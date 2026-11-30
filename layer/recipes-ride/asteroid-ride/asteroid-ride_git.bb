SUMMARY = "Cycling computer for AsteroidOS"
DESCRIPTION = "Records rides from GPS, heart rate and the barometer into FIT \
files: a QML application, a daemon for the user and a small root helper that \
holds a wake lock. Nothing of it starts by itself."
HOMEPAGE = "https://github.com/NoszonyLab/asteroid-ride"
LICENSE = "GPL-3.0-or-later"
LIC_FILES_CHKSUM = "file://COPYING;md5=84dcc94da3adb52b53ae4fa38fe49e5d"

SRC_URI = "${RIDE_SRC_URI}"
SRCREV = "${AUTOREV}"
PV = "0.2.0+git"

require recipes-asteroid/asteroid-apps/asteroid-app.inc

DEPENDS += "qtbase qtdeclarative qtpositioning qtsensors sqlite3 systemd"
# Found at run time: sensorfw's backend of QtSensors, and whatever gives
# positions: fresh-gnss, QtPositioning with its plugins, or geoclue.
RDEPENDS:${PN} += "qtsensors-plugins"
RRECOMMENDS:${PN} += "fresh-gnss"

# Apart, as its library depends on QtPositioning
PACKAGES =+ "${PN}-qtpositioning"
RDEPENDS:${PN}-qtpositioning += "${PN}"
FILES:${PN}-qtpositioning = "${libexecdir}/asteroid-ride/libride-qtposition.so"

EXTRA_OECMAKE += "-DBUILD_TESTING=OFF \
                  -DSYSTEM_UNIT_DIR=${systemd_system_unitdir} \
                  -DUSER_UNIT_DIR=${systemd_user_unitdir}"

FILES:${PN} += "${systemd_user_unitdir} ${systemd_system_unitdir} ${datadir}/dbus-1"
