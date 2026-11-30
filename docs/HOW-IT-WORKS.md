# How it works

## Buttons and gestures

Swipe between the screens; the controls are to the left of the first one. The
lower button is a lap. A swipe from the left border asks whether to leave; the
ride is recorded without the application, too, and when the launcher ends it.
On the track a tap changes between the whole ride and close, a long press
between north and heading up.

The launcher takes the lower button's key, F20. An application that overrides
system gestures gets a swipe of nine exact touch points instead, which no finger
makes; `app/src/backbutton.cpp` recognises it. During a ride it is a lap, in
the pages behind the first it goes back.

## Files

Rides are in `~/Rides`, one `YYYYMMDD-HHMMSS.fit` each, and a `.gpx` next to it
when exported:

    rsync -av ceres@<watch>:Rides/ rides/

A ride that is being recorded is a journal in `~/.local/share/asteroid-ride`,
written to every second and synced every ten. After a crash `rided` goes on with
it, after ten minutes or another boot it makes the FIT file of it.

Settings are in `~/.config/asteroid-ride/settings.ini`.

## Positions

A source is there when its service is on the bus or can be started; QtPositioning's,
when its plugin has such a service behind it. Its part of `rided` is a library
of its own, so that `rided` runs on images without QtPositioning. geoclue's
master is left out: its provider is asked directly, which also tells of
satellites before the first fix.

A source that fails is left at once, if there is another one. Without a position
good to 50 m, one that gives no sign is left after a minute, one that searches
after three, and one that sees satellites after ten. After the last comes the first. The
one that gave a position is the first until `rided` ends. A watch with one source
keeps it. The sources run one at a time, and only as described under Power.

What comes from QtPositioning and geoclue is looked at first: positions repeated
from earlier, older than 10 s by the watch's clock, count only if their times
have advanced for 3 s, as with a clock that is wrong; a time that stands still
never does. Values that cannot be are left out, and so is a speed that for a
minute or so does not fit the way between the positions: the distance then comes
from these.
Android's HAL gives heights above the ellipsoid, so the altitude from geoclue is
off by the geoid, some 40 m in Poland; climb and grade are not.

## Altitude and grade

Height differences come from the barometer, the height above the sea from GNSS:
a Kalman filter estimates the offset between them as a random walk of 10 m in an
hour, and takes the error of GNSS altitude, which lasts about a minute, as one
measurement in two minutes. That is a time constant of some ten minutes. The
climb follows that offset with another half an hour, so that it loses the
weather without gaining the errors of GNSS. Jumps that no road has at the
current speed are taken out. Rises count from 2 m, 8 m without a barometer.

The grade is the slope of a line through the last 80 m, at most 30 s. There is
none below 5.4 km/h, in the first 20 m, or without a barometer.

## Power

Only a ride, or the first page with the display on, runs the sensors. The wake
lock is a lease of 90 s that `rided` renews; it ends when `rided` does, and by a
timeout in the kernel if `ride-powerd` is gone as well.

With the display off the launcher ends applications after five seconds. During
a ride this one stays and shows time, speed and heart rate as the ambient
screen, updated once a minute, if ambient mode is on.
