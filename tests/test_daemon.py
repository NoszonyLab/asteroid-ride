#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""rided and ride-powerd on a bus of their own, with GNSS and mce made up, and
every kind of unexpected end.  test_daemon.py BUILD_DIR [unittest arguments]"""
import json
import math
import os
import random
import shutil
import signal
import subprocess
import sys
import tempfile
import threading
import time
import unittest

import dbus
import dbus.lowlevel
import dbus.mainloop.glib
import dbus.service
from gi.repository import GLib

BUILD = os.path.abspath(sys.argv.pop(1))
RIDED = f"{BUILD}/daemon/rided"
POWERD = f"{BUILD}/powerd/ride-powerd"
TOOL = f"{BUILD}/tests/ride-tool"
LEASE = 4

dbus.mainloop.glib.DBusGMainLoop(set_as_default=True)


def spin(seconds):
    loop = GLib.MainLoop()
    GLib.timeout_add(int(seconds * 1000), loop.quit)
    loop.run()


def until(condition, seconds=10):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        if condition():
            return True
        spin(0.05)
    return False


class Gnss(dbus.service.Object):
    """org.fresh.Gnss, as far as a client sees it"""

    def __init__(self, bus):
        self.name = dbus.service.BusName("org.fresh.Gnss", bus, do_not_queue=True)
        super().__init__(bus, "/org/fresh/Gnss")
        self.bus, self.clients, self.starts, self.fail = bus, set(), 0, False
        self.speed, self.fix, self.north = 6.0, True, 0.0
        self.timer = GLib.timeout_add(1000, self.position)

    def emit(self, signal_name, signature, *args):
        for c in list(self.clients):
            m = dbus.lowlevel.SignalMessage("/org/fresh/Gnss", "org.fresh.Gnss", signal_name)
            m.set_destination(c)
            m.append(signature=signature, *args)
            self.bus.send_message(m)

    @dbus.service.method("org.fresh.Gnss", in_signature="a{sv}", sender_keyword="sender")
    def Start(self, options, sender=None):
        self.starts += 1
        if self.fail:
            GLib.timeout_add(100, lambda: self.clients.add(sender) or
                             self.emit("StateChanged", "ss", "failed", "gpsd did not start"))
            return
        self.clients.add(sender)
        self.emit("StateChanged", "ss", "searching", "")

    @dbus.service.method("org.fresh.Gnss", sender_keyword="sender")
    def Stop(self, sender=None):
        self.clients.discard(sender)

    def position(self):
        self.emit("Satellites", "a(ynddddb)",
                  dbus.Array([(dbus.Byte(1), dbus.Int16(i), 30.0, 40.0, 50.0, 0.0, i < 6) for i in range(9)],
                             signature="(ynddddb)"))
        if self.fix and not self.fail:
            self.north += self.speed
            self.emit("Position", "a{sv}", dbus.Dictionary({
                "time": dbus.Int64(time.time() * 1000), "latitude": 52.0 + self.north / 111195.0,
                "longitude": 17.0, "altitude": 80.0, "altitude-ellipsoid": 115.0, "speed": self.speed,
                "bearing": 0.0, "horizontal-accuracy": 4.0, "vertical-accuracy": 6.0, "speed-accuracy": 0.4},
                signature="sv"))
        return True

    def close(self):
        GLib.source_remove(self.timer)
        self.remove_from_connection()
        del self.name
        self.bus.release_name("org.fresh.Gnss")


class Mce(dbus.service.Object):
    def __init__(self, bus):
        self.name = dbus.service.BusName("com.nokia.mce", bus)
        super().__init__(bus, "/com/nokia/mce/request")
        self.bus, self.display = bus, "on"

    @dbus.service.method("com.nokia.mce.request", out_signature="s")
    def get_display_status(self):
        return self.display

    @dbus.service.method("com.nokia.mce.request", out_signature="i")
    def get_battery_level(self):
        return 77

    @dbus.service.method("com.nokia.mce.request", out_signature="s")
    def get_charger_state(self):
        return "off"

    def signal(self, name, value):
        m = dbus.lowlevel.SignalMessage("/com/nokia/mce/signal", "com.nokia.mce.signal", name)
        m.append(value)
        self.bus.send_message(m)

    def set_display(self, state):
        self.display = state
        self.signal("display_status_ind", state)


class Locks:
    """What is written to /sys/power, in order"""

    def __init__(self, path):
        self.lines = []
        os.mkdir(path)
        for name in ("wake_lock", "wake_unlock"):
            os.mkfifo(f"{path}/{name}")
            threading.Thread(target=self.read, args=(f"{path}/{name}", name), daemon=True).start()

    def read(self, path, name):
        fd = os.open(path, os.O_RDWR)
        while True:
            self.lines.append((name, os.read(fd, 1000).decode()))

    def held(self):
        return bool(self.lines) and self.lines[-1][0] == "wake_lock"


class Daemon(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.mkdtemp(prefix="ride-")
        self.services = f"{self.dir}/services"
        os.mkdir(self.services)
        for d in ("rides", "state"):
            os.mkdir(f"{self.dir}/{d}")
        self.locks = Locks(f"{self.dir}/power")
        self.service("org.asteroidos.RidePower", f"{POWERD} --session --power {self.dir}/power --lease {LEASE}")
        with open(f"{self.dir}/bus.conf", "w") as f:
            f.write(f"""<!DOCTYPE busconfig PUBLIC "-//freedesktop//DTD D-Bus Bus Configuration 1.0//EN"
 "http://www.freedesktop.org/standards/dbus/1.0/busconfig.dtd">
<busconfig><type>session</type><listen>unix:path={self.dir}/bus</listen>
<servicedir>{self.services}</servicedir><policy context="default"><allow send_destination="*" eavesdrop="true"/>
<allow eavesdrop="true"/><allow own="*"/></policy></busconfig>""")
        self.bus_process = subprocess.Popen(["dbus-daemon", f"--config-file={self.dir}/bus.conf", "--nofork"],
                                            stderr=subprocess.DEVNULL)
        self.address = f"unix:path={self.dir}/bus"
        while not os.path.exists(f"{self.dir}/bus"):
            time.sleep(0.01)
        self.env = dict(os.environ, DBUS_SESSION_BUS_ADDRESS=self.address, HOME=self.dir)
        self.bus = dbus.bus.BusConnection(self.address)
        self.bus.set_exit_on_disconnect(False)
        self.mce, self.gnss, self.rided = Mce(self.bus), Gnss(self.bus), None
        self.log = open(f"{self.dir}/log", "w")

    def tearDown(self):
        if self.rided:
            self.rided.kill()
            self.rided.wait()
        GLib.source_remove(self.gnss.timer)
        self.bus.close()
        self.bus_process.kill()
        self.bus_process.wait()
        self.log.close()
        shutil.rmtree(self.dir)

    def service(self, name, command):
        with open(f"{self.services}/{name}.service", "w") as f:
            f.write(f"[D-BUS Service]\nName={name}\nExec={command}\n")

    def launch(self, *args):
        self.rided = subprocess.Popen(
            [RIDED, "--session", "--rides", f"{self.dir}/rides", "--state", f"{self.dir}/state", "--settings",
             f"{self.dir}/settings.ini", *args], env=self.env, stderr=self.log)
        self.assertTrue(until(lambda: self.bus.name_has_owner("org.asteroidos.Ride")))

    def call(self, method, *args):
        # Not blocking: the services made up here are in this process
        done = []
        self.bus.call_async("org.asteroidos.Ride", "/org/asteroidos/Ride", "org.asteroidos.Ride1", method,
                            None, args, lambda *a: done.append(a[0] if a else None),
                            lambda e: done.append(e), timeout=20)
        self.assertTrue(until(lambda: done, 20))
        if isinstance(done[0], Exception):
            raise done[0]
        return done[0]

    def state(self):
        return json.loads(self.call("GetState"))

    def rides(self):
        return json.loads(self.call("GetRides", 0, 50))

    def files(self, sub):
        return sorted(os.listdir(f"{self.dir}/{sub}"))

    def kill(self, sig=signal.SIGKILL):
        self.rided.send_signal(sig)
        self.rided.wait()
        self.assertTrue(until(lambda: not self.bus.name_has_owner("org.asteroidos.Ride")))

    def test_ride(self):
        self.launch()
        self.assertEqual(json.loads(self.call("Attach"))["state"], "idle")
        self.assertEqual(self.gnss.starts, 0)
        self.call("Prepare", True)
        self.assertTrue(until(lambda: self.state()["gnss"] == "fix"))
        s = self.state()
        self.assertEqual((s["satellites"], s["used"], s["battery"]), (9, 6, 77))
        self.assertFalse(self.locks.held())
        self.assertEqual(self.call("Start"), "")
        self.assertTrue(until(self.locks.held))
        self.assertEqual(self.locks.lines[-1][1], f"asteroid-ride {(LEASE + 30) * 1000000000}")
        spin(6)
        self.assertEqual(self.call("Lap"), "")
        spin(3)
        s = self.state()
        self.assertEqual(s["state"], "recording")
        self.assertAlmostEqual(s["speed"], 6.0, 2)
        self.assertGreater(s["distance"], 35)
        self.assertEqual(s["lap"]["number"], 2)
        self.assertTrue(self.locks.held())
        self.gnss.speed = 0.0
        self.assertTrue(until(lambda: self.state()["autoPaused"]))
        self.gnss.speed = 5.0
        self.assertTrue(until(lambda: not self.state()["autoPaused"]))
        self.call("Pause")
        self.assertEqual(self.state()["state"], "paused")
        self.call("Resume")
        track = json.loads(self.call("GetTrack", 0))
        self.assertGreater(track["count"], 5)
        self.assertEqual(self.call("Finish"), "")
        self.assertTrue(until(lambda: not self.locks.held()))
        rides = self.rides()
        self.assertEqual(len(rides), 1)
        self.assertEqual(rides[0]["laps"], 2)
        self.assertEqual(self.files("state"), [])
        gpx = self.call("ExportGpx", rides[0]["file"])
        self.assertTrue(os.path.getsize(gpx) > 1000)
        self.assertTrue(json.loads(self.call("GetRide", rides[0]["file"]))["gpx"])
        self.assertEqual(self.call("DeleteRide", "../state"), "file")
        self.assertEqual(self.call("DeleteRide", rides[0]["file"]), "")
        self.assertEqual(self.files("rides"), [])

    def test_discard(self):
        self.launch()
        self.call("Start")
        spin(2)
        self.call("Discard")
        self.assertEqual((self.files("rides"), self.files("state")), ([], []))
        self.assertTrue(until(lambda: not self.locks.held()))

    def test_display_off(self):
        self.launch()
        seen = []
        self.bus.add_signal_receiver(lambda s: seen.append(s), "StateChanged", "org.asteroidos.Ride1")
        self.call("Attach")
        self.call("Prepare", True)
        spin(2.5)
        self.assertTrue(len(seen) >= 2)
        self.assertEqual(len(self.gnss.clients), 1)
        # No ride: nothing runs in the dark
        self.mce.set_display("off")
        self.assertTrue(until(lambda: not self.gnss.clients))
        self.mce.set_display("on")
        self.assertTrue(until(lambda: self.gnss.clients))
        # A ride: it is recorded, and the state comes once a minute
        self.call("Start")
        self.mce.set_display("off")
        spin(0.5)
        while time.localtime().tm_sec in range(40, 59):
            spin(1)
        before, distance = len(seen), self.state()["distance"]
        spin(5)
        self.assertEqual(len(seen), before)
        self.assertGreater(self.state()["distance"], distance + 20)

    def test_app_leaves(self):
        self.launch()
        app = dbus.bus.BusConnection(self.address, mainloop=dbus.mainloop.glib.DBusGMainLoop())
        app.set_exit_on_disconnect(False)
        app.call_blocking("org.asteroidos.Ride", "/org/asteroidos/Ride", "org.asteroidos.Ride1", "Attach", None, ())
        self.call("Prepare", True)
        self.assertTrue(until(lambda: self.gnss.clients))
        app.close()
        self.assertTrue(until(lambda: not self.gnss.clients))

    def test_gnss_fails_and_restarts(self):
        self.gnss.fail = True
        self.launch()
        self.call("Start")
        self.assertTrue(until(lambda: self.state()["gnss"] == "failed"))
        self.assertEqual(self.state()["gnssError"], "gpsd did not start")
        self.assertTrue(until(lambda: self.gnss.starts >= 3, 15))
        self.gnss.fail = False
        self.assertTrue(until(lambda: self.state()["fix"], 20))
        # The service dies
        starts = self.gnss.starts
        old = self.gnss
        old.close()
        self.assertTrue(until(lambda: self.state()["gnss"] == "failed"))
        spin(1)
        self.assertEqual(self.state()["state"], "recording")
        self.gnss = Gnss(self.bus)
        self.gnss.north = old.north + 12
        self.assertTrue(until(lambda: self.state()["fix"], 20))
        self.assertEqual(self.gnss.starts, 1)
        self.assertGreaterEqual(starts, 3)

    def test_power_helper_dies(self):
        self.launch()
        self.call("Start")
        self.assertTrue(until(self.locks.held))
        subprocess.run(["pkill", "-9", "-f", f"ride-powerd --session --power {self.dir}/power"])
        n = len(self.locks.lines)
        self.assertTrue(until(lambda: len(self.locks.lines) > n, 10))
        self.assertTrue(self.locks.held())

    def test_lock_ends_with_the_daemon(self):
        self.launch()
        for sig in (signal.SIGKILL, signal.SIGTERM, signal.SIGSEGV, signal.SIGABRT):
            if not self.rided or self.rided.poll() is not None:
                self.launch()
            if self.state()["state"] == "idle":
                self.call("Start")
            self.assertTrue(until(self.locks.held))
            self.kill(sig)
            self.assertTrue(until(lambda: not self.locks.held(), 3), sig)
        self.assertEqual(len(self.files("state")), 1)

    def test_lock_ends_with_a_daemon_that_hangs(self):
        self.launch()
        self.call("Start")
        self.assertTrue(until(self.locks.held))
        self.rided.send_signal(signal.SIGSTOP)
        self.assertTrue(until(lambda: not self.locks.held(), LEASE + 3))
        self.rided.send_signal(signal.SIGCONT)
        self.assertTrue(until(self.locks.held, 5))
        self.assertEqual(self.call("Finish"), "")

    def test_lock_is_renewed(self):
        self.launch()
        self.call("Start")
        spin(2 * LEASE + 1)
        self.assertTrue(self.locks.held())
        self.assertGreaterEqual(len(self.locks.lines), 2 * LEASE)
        self.assertTrue(all(name == "wake_lock" for name, _ in self.locks.lines))

    def test_battery_empty(self):
        self.launch()
        self.call("Start")
        spin(3)
        self.mce.signal("battery_status_ind", "empty")
        self.assertTrue(until(lambda: self.state()["state"] == "idle"))
        self.assertTrue(until(lambda: not self.locks.held()))
        self.assertEqual(len(self.rides()), 1)
        self.assertEqual(len(self.gnss.clients), 0)

    def test_killed_again_and_again(self):
        rng = random.Random(7)
        self.launch()
        self.call("Start")
        self.assertTrue(until(lambda: self.state()["distance"] > 10, 15))
        begin = self.gnss.north - 12
        for _ in range(8):
            spin(rng.uniform(0.3, 4))
            self.kill()
            spin(rng.uniform(0, 1.5))
            self.launch()
            s = self.state()
            self.assertEqual(s["state"], "recording")
        spin(2)
        ridden = self.gnss.north - begin
        self.assertEqual(self.call("Finish"), "")
        rides = self.rides()
        self.assertEqual(len(rides), 1)
        self.assertAlmostEqual(rides[0]["distance"], ridden, delta=20)
        self.assertEqual(self.files("state"), [])

    def test_after_a_reboot(self):
        journal = f"{self.dir}/state/ride-1.journal"  # of a boot that is not this one
        subprocess.run([TOOL, "sim", "day", journal, "1800"], check=True, stdout=subprocess.DEVNULL)
        with open(journal, "r+b") as f:
            f.truncate(os.path.getsize(journal) - 5000)
        self.launch()
        self.assertEqual(self.state()["state"], "idle")
        self.assertEqual(len(self.rides()), 1)
        self.assertEqual(self.files("state"), [])

    def test_killed_while_the_file_is_made(self):
        rng = random.Random(3)
        source = f"{self.dir}/source"
        subprocess.run([TOOL, "sim", "rough", source, str(5 * 3600)], check=True, stdout=subprocess.DEVNULL)
        shutil.copy(source, f"{self.dir}/reference")
        os.mkdir(f"{self.dir}/ref")
        subprocess.run([TOOL, "finish", f"{self.dir}/reference", f"{self.dir}/ref"], check=True,
                       stdout=subprocess.DEVNULL)
        with open(f"{self.dir}/ref/{self.files('ref')[0]}", "rb") as f:
            reference = f.read()
        ended = []
        for _ in range(40):
            for name in self.files("rides"):
                os.unlink(f"{self.dir}/rides/{name}")
            shutil.copy(source, f"{self.dir}/state/ride-1.journal")
            p = subprocess.Popen([RIDED, "--session", "--rides", f"{self.dir}/rides", "--state", f"{self.dir}/state",
                                  "--settings", f"{self.dir}/settings.ini"], env=self.env, stderr=self.log)
            time.sleep(rng.uniform(0.0, 0.25))
            p.kill()
            p.wait()
            ended.append((self.files("state"), self.files("rides")))
            until(lambda: not self.bus.name_has_owner("org.asteroidos.Ride"))
            self.launch()
            self.state()
            self.assertEqual(self.files("state"), [])
            names = self.files("rides")
            self.assertEqual(len(names), 1, names)
            with open(f"{self.dir}/rides/{names[0]}", "rb") as f:
                self.assertEqual(f.read(), reference)
            self.kill()
        stages = {(bool(s), any(n.endswith(".part") for n in r), any(n.endswith(".fit") for n in r)) for s, r in ended}
        print("killed with (journal, half a file, file):", sorted(stages))
        self.assertGreaterEqual(len(stages), 2)

    def test_settings(self):
        self.launch()
        s = json.loads(self.call("SetSettings", json.dumps({
            "maxHr": 200, "imperial": True, "autoPauseKmh": 99, "screens": ["track", "nonsense", "main"]})))
        self.assertEqual(s["zones"], [100, 120, 140, 160, 180])
        self.assertEqual((s["imperial"], s["autoPauseKmh"], s["screens"]), (True, 10, ["track", "main"]))
        s = json.loads(self.call("SetSettings", json.dumps({"zones": [100, 110, 105, 160, 180]})))
        self.assertEqual(s["zones"], [100, 120, 140, 160, 180])
        s = json.loads(self.call("SetSettings", "not json"))
        self.kill()
        self.launch()
        self.assertEqual(json.loads(self.call("GetSettings")), s)

    def test_leaves_when_idle(self):
        self.launch()
        self.assertTrue(until(lambda: self.rided.poll() is not None, 40))
        self.assertEqual(self.rided.returncode, 0)
        self.assertEqual(self.gnss.starts, 0)


if __name__ == "__main__":
    unittest.main(verbosity=2)
