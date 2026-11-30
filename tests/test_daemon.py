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
RIDED_NOW = RIDED
QT = os.path.exists(f"{BUILD}/daemon/libride-qtposition.so")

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


class Geoclue(dbus.service.Object):
    """A provider of geoclue 0.12, as geoclue-providers-hybris is one"""
    NAME, PATH = "org.freedesktop.Geoclue.Providers.Hybris", "/org/freedesktop/Geoclue/Providers/Hybris"

    def __init__(self, bus):
        self.name = dbus.service.BusName(self.NAME, bus, do_not_queue=True)
        super().__init__(bus, self.PATH)
        self.bus, self.references, self.options, self.status = bus, {}, {}, 1
        self.mode, self.speed, self.north, self.adds = "good", 6.0, 0.0, 0
        self.timer = GLib.timeout_add(1000, self.position)

    @dbus.service.method("org.freedesktop.Geoclue", sender_keyword="sender")
    def AddReference(self, sender=None):
        self.adds += 1
        if self.mode == "refuse":
            raise dbus.DBusException("no", name="org.freedesktop.Geoclue.Error")
        self.references[sender] = self.references.get(sender, 0) + 1
        self.status = 0 if self.mode == "broken" else 2
        self.StatusChanged(self.status)

    @dbus.service.method("org.freedesktop.Geoclue", sender_keyword="sender")
    def RemoveReference(self, sender=None):
        self.references[sender] = self.references.get(sender, 0) - 1
        if self.references[sender] <= 0:
            del self.references[sender]
            self.status = 1

    @dbus.service.method("org.freedesktop.Geoclue", in_signature="a{sv}", sender_keyword="sender")
    def SetOptions(self, options, sender=None):
        self.options[sender] = dict(options)

    @dbus.service.method("org.freedesktop.Geoclue", out_signature="i")
    def GetStatus(self):
        return self.status

    @dbus.service.signal("org.freedesktop.Geoclue", signature="i")
    def StatusChanged(self, status):
        pass

    @dbus.service.signal("org.freedesktop.Geoclue.Position", signature="iiddd(idd)")
    def PositionChanged(self, fields, time, latitude, longitude, altitude, accuracy):
        pass

    @dbus.service.signal("org.freedesktop.Geoclue.Velocity", signature="iiddd")
    def VelocityChanged(self, fields, time, speed, direction, climb):
        pass

    @dbus.service.signal("org.freedesktop.Geoclue.Satellite", signature="iiiaia(iiii)")
    def SatelliteChanged(self, time, used, visible, used_prn, satellites):
        pass

    def position(self):
        if not self.references or self.mode in ("silent", "broken", "refuse"):
            return True
        now, nan = int(time.time()), float("nan")
        satellites = dbus.Array([(i, 30, 100, 35) for i in range(8)], signature="(iiii)")
        self.SatelliteChanged(now, 5, 8, dbus.Array(range(5), signature="i"), satellites)
        if self.mode == "satellites":
            return True
        self.north += self.speed
        accuracy = (6, 5.0, 8.0)
        if self.mode == "coarse":  # of a network
            accuracy = (3, 3000.0, 0.0)
        if self.mode == "old":
            now -= 3600
        if self.mode == "frozen":
            now = 1790000000
        if self.mode == "bare":  # HALs may give no more than where
            accuracy = (6, 0.0, 0.0)
            self.VelocityChanged(0, now, nan, nan, nan)
        elif self.mode != "no velocity":
            knots = self.speed * 3600 / 1852
            self.VelocityChanged(3, now - (5 if self.mode == "old velocity" else 0), knots, 0.0, nan)
        fields, lat, altitude = 7, 48 + self.north / 111195.0, 150.0
        if self.mode == "nan":
            lat, altitude = nan, nan
        if self.mode == "no fields":
            fields = 0
        if self.status != 3:
            self.status = 3
            self.StatusChanged(3)
        self.PositionChanged(fields, now, lat, 17.0, altitude, accuracy)
        return True

    def close(self):
        GLib.source_remove(self.timer)
        self.remove_from_connection()
        del self.name
        self.bus.release_name(self.NAME)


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


class Base(unittest.TestCase):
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
        self.env = dict(os.environ, DBUS_SESSION_BUS_ADDRESS=self.address, HOME=self.dir, XDG_DATA_DIRS=f"{self.dir}/data",
                        QT_PLUGIN_PATH=f"{BUILD}/tests/plugins", RIDE_TEST_POSITION=f"{self.dir}/position")
        self.bus = dbus.bus.BusConnection(self.address)
        self.bus.set_exit_on_disconnect(False)
        self.mce, self.gnss, self.rided = Mce(self.bus), Gnss(self.bus), None
        self.geoclue = None
        self.log = open(f"{self.dir}/log", "w")

    def tearDown(self):
        if self.rided:
            self.rided.kill()
            self.rided.wait()
        for mock in (self.gnss, self.geoclue):
            if mock:
                GLib.source_remove(mock.timer)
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
            [RIDED_NOW, "--session", "--rides", f"{self.dir}/rides", "--state", f"{self.dir}/state", "--settings",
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


class Daemon(Base):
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


class Sources(Base):
    """Positions of somewhere else than org.fresh.Gnss"""

    def setUp(self):
        super().setUp()
        self.gnss.close()
        self.gnss = None

    def qt(self, mode):
        with open(f"{self.dir}/position.new", "w") as f:
            f.write(mode)
        os.rename(f"{self.dir}/position.new", f"{self.dir}/position")

    def qt_log(self):
        try:
            with open(f"{self.dir}/position.log") as f:
                return f.read().split()
        except FileNotFoundError:
            return []

    def provider(self, mode="good", requires="RequiresGPS", mock=True):
        os.makedirs(f"{self.dir}/data/geoclue-providers", exist_ok=True)
        with open(f"{self.dir}/data/geoclue-providers/geoclue-hybris.provider", "w") as f:
            f.write(f"""[Geoclue Provider]
Name=Hybris Provider
Service={Geoclue.NAME}
Path={Geoclue.PATH}
Interfaces=org.freedesktop.Geoclue.Position;org.freedesktop.Geoclue.Velocity;org.freedesktop.Geoclue.Satellite
Provides=ProvidesUpdates
Accuracy=Detailed
Requires={requires}
""")
        if mock:
            self.geoclue = Geoclue(self.bus)
            self.geoclue.mode = mode

    def prepare(self, *args):
        self.launch(*args)
        self.call("Attach")
        self.call("Prepare", True)

    def test_none(self):
        self.prepare()
        s = self.state()
        self.assertEqual((s["gnss"], s["source"], s["fix"], s["satellites"]), ("none", "", False, 0))
        self.assertEqual(self.call("Start"), "")
        spin(4)
        self.assertEqual(self.call("Lap"), "")
        s = self.state()
        self.assertEqual((s["state"], s["autoPaused"], s["distance"]), ("recording", False, 0))
        self.assertGreaterEqual(s["timer"], 3)
        self.assertNotIn("lat", s)
        self.assertEqual(json.loads(self.call("GetTrack", 0)), {})
        self.assertEqual(self.call("Finish"), "")
        rides = self.rides()
        self.assertEqual((len(rides), rides[0]["valid"], rides[0]["distance"]), (1, True, 0))
        self.assertTrue(json.loads(self.call("GetRide", rides[0]["file"]))["valid"])
        self.assertEqual(self.state()["gnss"], "none")

    def test_comes_later(self):
        self.prepare()
        self.call("Start")
        self.assertEqual(self.state()["gnss"], "none")
        self.provider()
        self.assertTrue(until(lambda: self.state()["fix"], 20))
        self.assertEqual(self.state()["source"], "geoclue")

    def test_geoclue(self):
        self.provider()
        self.launch()
        self.call("Attach")
        spin(1.5)
        self.assertEqual(self.geoclue.adds, 0)
        self.call("Prepare", True)
        self.assertTrue(until(lambda: self.state()["fix"]))
        s = self.state()
        self.assertEqual((s["source"], s["gnss"], s["satellites"], s["used"]), ("geoclue", "fix", 8, 5))
        self.assertAlmostEqual(s["speed"], 6.0, 3)  # it says knots
        self.assertEqual(s["accuracy"], 5)
        self.assertEqual(s["altitude"], 150)
        self.assertEqual([dict(o) for o in self.geoclue.options.values()], [{"UpdateInterval": 1000}])
        self.call("Start")
        spin(6)
        s = self.state()
        self.assertGreater(s["distance"], 20)
        self.assertLess(s["distance"], 60)
        self.assertEqual(self.call("Finish"), "")
        self.assertEqual(self.geoclue.adds, 1)
        self.assertEqual(list(self.geoclue.references.values()), [1])
        self.mce.set_display("off")
        self.assertTrue(until(lambda: not self.geoclue.references))
        self.assertEqual(self.state()["gnss"], "off")

    def test_stopped_while_the_provider_starts(self):
        """Its reference is on the way: the receiver must not be left running"""
        for again in (False, True):
            begin = f"{self.dir}/begin{again}"
            self.provider(mock=False)
            self.service(Geoclue.NAME, f"/bin/sh -c 'touch {begin}; exec sleep 30'")
            self.bus.call_blocking("org.freedesktop.DBus", "/", "org.freedesktop.DBus", "ReloadConfig", "", ())
            self.prepare()
            self.assertTrue(until(lambda: os.path.exists(begin)))
            self.call("Prepare", False)
            self.assertEqual(self.state()["gnss"], "off")
            if again:
                self.call("Prepare", True)
            spin(0.5)
            self.geoclue = Geoclue(self.bus)  # only now it has its name
            self.assertTrue(until(lambda: self.geoclue.adds == 1 + again))
            spin(1)
            self.assertEqual(list(self.geoclue.references.values()), [1] if again else [])
            self.call("Prepare", False)
            self.assertTrue(until(lambda: not self.geoclue.references))
            self.kill()
            self.geoclue.close()
            os.unlink(f"{self.services}/{Geoclue.NAME}.service")

    def test_stopped_while_org_fresh_gnss_starts(self):
        begin = f"{self.dir}/begin"
        self.service("org.fresh.Gnss", f"/bin/sh -c 'touch {begin}; exec sleep 30'")
        self.bus.call_blocking("org.freedesktop.DBus", "/", "org.freedesktop.DBus", "ReloadConfig", "", ())
        self.prepare()
        self.assertTrue(until(lambda: os.path.exists(begin)))
        self.call("Prepare", False)
        spin(0.5)
        self.gnss = Gnss(self.bus)
        self.assertTrue(until(lambda: self.gnss.starts))
        self.assertTrue(until(lambda: not self.gnss.clients, 3))

    @unittest.skipUnless(QT, "without QtPositioning")
    def test_coarse_is_left_for_the_next(self):
        self.qt("silent")
        self.provider("coarse")
        self.prepare("--patience", "0.02")
        self.assertTrue(until(lambda: self.state()["source"] == "geoclue", 8))
        self.qt("good")
        self.assertTrue(until(lambda: self.state()["fix"], 20))
        self.assertEqual(self.state()["source"], "QtPositioning test")

    def test_another_source_comes_later(self):
        self.provider("silent")
        self.prepare("--patience", "0.02")
        self.assertEqual(self.state()["source"], "geoclue")
        self.gnss = Gnss(self.bus)
        self.assertTrue(until(lambda: self.state()["fix"], 10))
        self.assertEqual(self.state()["source"], "org.fresh.Gnss")

    def test_geoclue_without_a_gps(self):
        for requires in ("RequiresNetwork", "RequiresCell", "RequiresNetwork;RequiresCell", ""):
            self.provider(requires=requires, mock=False)
            self.prepare()
            self.assertEqual(self.state()["gnss"], "none", requires)
            self.kill()
        self.provider(mock=False)  # a file, and nothing behind it
        self.prepare()
        self.assertEqual(self.state()["gnss"], "none")

    def test_geoclue_says_little(self):
        self.provider("bare")
        self.prepare()
        self.assertTrue(until(lambda: self.state()["fix"]))
        self.assertIsNone(self.state()["accuracy"])
        self.assertTrue(until(lambda: abs((self.state()["speed"] or 0) - 6) < 1))  # by the distance
        for mode in ("no velocity", "old velocity"):
            self.geoclue.mode = mode
            spin(3)
            self.assertAlmostEqual(self.state()["speed"], 6.0, delta=1.5)

    def test_geoclue_says_nonsense(self):
        for mode in ("nan", "no fields", "old", "frozen"):
            if self.geoclue:
                self.geoclue.close()
            self.provider(mode)
            self.prepare()
            spin(3.4 if mode == "old" else 5)  # an hour off, and steady, is a wrong clock
            s = self.state()
            self.assertFalse(s["fix"], mode)
            self.assertNotIn("lat", s, mode)
            self.geoclue.mode = "good"
            self.assertTrue(until(lambda: self.state()["fix"]), mode)
            self.kill()

    def test_geoclue_fails(self):
        self.provider("broken")
        self.prepare()
        self.assertTrue(until(lambda: self.state()["gnss"] == "failed"))
        self.assertTrue(until(lambda: self.geoclue.adds >= 3, 15))
        self.assertEqual(sum(self.geoclue.references.values()), 1)
        self.geoclue.mode = "refuse"
        n = self.geoclue.adds
        self.assertTrue(until(lambda: self.geoclue.adds > n, 15))
        self.geoclue.mode = "good"
        self.assertTrue(until(lambda: self.state()["fix"], 20))
        self.geoclue.close()
        self.assertTrue(until(lambda: self.state()["gnss"] == "failed"))
        self.provider()
        self.assertTrue(until(lambda: self.geoclue.status == 3 and self.state()["gnss"] == "fix", 20))
        self.assertEqual(list(self.geoclue.references.values()), [1])

    @unittest.skipUnless(QT, "without QtPositioning")
    def test_qt(self):
        self.qt("good")
        self.provider()
        self.prepare()
        self.assertTrue(until(lambda: self.state()["fix"]))
        s = self.state()
        self.assertEqual((s["source"], s["satellites"], s["used"]), ("QtPositioning test", 7, 5))
        self.assertEqual((s["speed"], s["accuracy"], s["altitude"]), (5, 4, 100))
        self.assertEqual(self.geoclue.adds, 0)
        self.mce.set_display("off")
        self.assertTrue(until(lambda: self.qt_log() == ["start", "stop"]))
        self.mce.set_display("on")
        self.assertTrue(until(lambda: self.qt_log() == ["start", "stop", "start"]))

    @unittest.skipUnless(QT, "without QtPositioning")
    def test_qt_says_nonsense(self):
        for mode in ("stale only", "nan", "frozen"):
            self.qt(mode)
            self.prepare()
            spin(4)
            if mode != "frozen":  # it was right once
                self.assertNotIn("lat", self.state(), mode)
            self.qt("stale")
            self.assertTrue(until(lambda: self.state()["fix"]), mode)
            self.assertGreater(self.state()["lat"], 49)
            self.kill()
        self.qt("bare")
        self.prepare()
        self.assertTrue(until(lambda: self.state()["speed"]))
        self.assertAlmostEqual(self.state()["speed"], 5, delta=1)

    @unittest.skipUnless(QT, "without QtPositioning")
    def test_a_stale_position_does_not_begin_a_ride(self):
        self.qt("stale only")
        self.prepare()
        self.call("Start")
        spin(3)
        s = self.state()
        self.assertEqual((s["fix"], s["distance"]), (False, 0))
        self.assertNotIn("startDistance", s)
        self.qt("stale")
        self.assertTrue(until(lambda: self.state()["fix"]))
        self.assertLess(self.state()["startDistance"], 100)
        self.call("Finish")
        self.assertLess(self.rides()[0]["distance"], 100)

    @unittest.skipUnless(QT, "without QtPositioning")
    def test_order(self):
        self.qt("good")
        self.provider()
        self.gnss = Gnss(self.bus)
        self.prepare()
        self.assertTrue(until(lambda: self.state()["fix"]))
        self.assertEqual(self.state()["source"], "org.fresh.Gnss")
        self.assertEqual((self.qt_log(), self.geoclue.adds), ([], 0))

    @unittest.skipUnless(QT, "without QtPositioning")
    def test_silent_is_left_for_the_next(self):
        self.qt("silent")
        self.provider()
        self.prepare("--patience", "0.02")  # 3.6 s searching
        self.assertEqual(self.state()["source"], "QtPositioning test")
        self.assertTrue(until(lambda: self.state()["source"] == "geoclue", 6))
        self.assertTrue(until(lambda: self.state()["fix"]))
        self.assertEqual(self.qt_log(), ["start", "stop"])
        # The one that worked is the first from now on
        self.mce.set_display("off")
        self.assertTrue(until(lambda: self.state()["gnss"] == "off"))
        self.mce.set_display("on")
        self.assertTrue(until(lambda: self.state()["source"] == "geoclue"))
        self.assertEqual(self.qt_log(), ["start", "stop"])

    @unittest.skipUnless(QT, "without QtPositioning")
    def test_silent_all_around(self):
        self.qt("silent")
        self.provider("silent")
        self.prepare("--patience", "0.02")
        self.call("Start")
        self.assertTrue(until(lambda: self.state()["source"] == "geoclue", 8))
        self.assertTrue(until(lambda: self.state()["source"] == "QtPositioning test", 8))
        self.assertTrue(until(lambda: not self.geoclue.references))
        self.qt("good")
        self.assertTrue(until(lambda: self.state()["fix"]))
        self.assertEqual(self.state()["state"], "recording")

    @unittest.skipUnless(QT, "without QtPositioning")
    def test_hangs_during_a_ride(self):
        self.qt("good")
        self.provider()
        self.prepare("--patience", "0.02")  # 3.6 s
        self.call("Start")
        self.assertTrue(until(lambda: self.state()["distance"] > 10))
        self.qt("frozen")
        self.assertTrue(until(lambda: self.state()["source"] == "geoclue", 15))
        self.assertTrue(until(lambda: self.state()["fix"]))
        self.assertEqual(self.state()["state"], "recording")

    @unittest.skipUnless(QT, "without QtPositioning")
    def test_satellites_are_waited_for(self):
        self.qt("satellites")
        self.provider()
        self.prepare("--patience", "0.02")  # 3.6 s, and 12 s with satellites
        spin(7)
        self.assertEqual(self.state()["source"], "QtPositioning test")
        self.qt("good")
        self.assertTrue(until(lambda: self.state()["fix"]))

    @unittest.skipUnless(QT, "without QtPositioning")
    def test_one_that_fails_is_left_at_once(self):
        self.qt("denied")
        self.provider()
        self.prepare()
        self.assertTrue(until(lambda: self.state()["fix"]))
        self.assertEqual(self.state()["source"], "geoclue")
        # and all of them
        self.geoclue.mode = "broken"
        self.geoclue.StatusChanged(0)
        self.assertTrue(until(lambda: self.qt_log().count("start") >= 2, 15))
        self.qt("good")
        self.assertTrue(until(lambda: self.state()["fix"], 30))

    @unittest.skipUnless(QT, "without QtPositioning")
    def test_qt_closes(self):
        self.qt("good")
        self.prepare()
        self.assertTrue(until(lambda: self.state()["fix"]))
        self.qt("closed")
        self.assertTrue(until(lambda: self.state()["gnss"] == "failed"))
        self.qt("good")
        self.assertTrue(until(lambda: self.state()["gnss"] == "fix", 20))
        self.qt("timeout")
        self.assertTrue(until(lambda: self.state()["gnss"] == "searching"))

    def test_without_qtpositioning(self):
        """As on an image without it: the library does not load"""
        alone = f"{self.dir}/alone"
        os.mkdir(alone)
        shutil.copy(RIDED, alone)
        self.qt("good")
        self.provider()
        global RIDED_NOW
        RIDED_NOW = f"{alone}/rided"
        try:
            self.prepare()
        finally:
            RIDED_NOW = RIDED
        self.assertTrue(until(lambda: self.state()["fix"]))
        self.assertEqual(self.state()["source"], "geoclue")


if __name__ == "__main__":
    unittest.main(verbosity=2)
