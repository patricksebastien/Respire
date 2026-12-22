# Respire

Wireless breath controller: an ESP32 reads a pressure sensor (blow / suck through a tube) and an
accelerometer (tilt and taps), and sends MIDI control changes over WiFi to
[TouchOSC Bridge](https://hexler.net/touchosc) running on a computer.

It is set up from a browser: the device serves its own [settings page](#settings-page), with live
values, calibration and the MIDI numbers. A [visualizer](#visualizer) for the computer plots what
the device measures and what it sends.

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/overview-dark.png">
    <img src="docs/overview-light.png" alt="The Respire settings page on a phone, showing live blow, suck and tilt values, next to the visualizer with its plots of pressure, blow, suck, acceleration and tilt">
  </picture>
</p>
<p align="center"><em>The settings page (left) and the visualizer (right). The values in the pictures are simulated.</em></p>

## What it sends

Out of the box Respire is a controller: all messages are MIDI control changes, on channel 1,
with these numbers. (It can also play notes by itself, see [Playing modes](#playing-modes).)

| Gesture | MIDI |
|---|---|
| Blow | CC 2 (breath controller) |
| Suck | CC 1 (mod wheel) |
| Tilt A | CC 3 |
| Tilt B | CC 4 |
| Tilt A, low side (only when A is [split](#a-tilt-split-in-two)) | CC 14 |
| Tilt B, low side (only when B is split) | CC 15 |

A value is only sent when it changes, and blow / suck go back to 0 when you stop.

The CC numbers and the channel can be changed without uploading, see "Settings page" below. So
can the [response curve](#response-curves) of each gesture, and values can be sent in
[finer steps](#fine-steps) than the usual 128.

## Tilt

There are two tilts, A and B. Each one is a movement between two positions that you choose: for
example tipping the device forward and back for A, and leaning it left and right for B.

To set one up, open the [settings page](#settings-page). Hold the device at the position that
should give 0, keep it still and press **Use where it is now**. Do the same at the position that
should give 127. From then on the value follows the angle between the two positions:

- the two positions give exactly 0 and 127, and every degree in between counts the same
- before the first position the value stays at 0, and past the second at 127
- it does not matter how the accelerometer is mounted in the device

A tilt stays at 0 until both of its positions are set, so tilt does nothing on a new device. The
two positions have to be between 10 and 170 degrees apart: further than that they are almost
opposite, and a tilt has to be less than half a turn.

Two tilts is all an accelerometer can tell apart. At rest it measures which way is down, and a
device can be tipped two ways. Turning it around the vertical, like a compass needle, changes
nothing in what it measures. And because it is gravity that is measured, shaking the device or
walking with it disturbs the tilt values; the smoothing only takes out the small part of that.

### A tilt split in two

A tilt can be split, the way breath is split in blow and suck. It then has a rest position, where
nothing is sent, and two controllers: one rises from 0 to 127 from rest towards the highest
position, and the other from rest towards the lowest. Tick **Split in two** for that tilt in the
settings page.

The rest position is half way between the two positions, unless you take one yourself: hold the
device the way you hold it when playing and press **Use where it is now** for the rest position.
Within a few degrees of rest (3 unless you change it) both controllers stay at 0.

## Response curves

Blow, suck and each tilt have a response curve, set with a slider in the settings page; a small
drawing shows its shape. With the slider in the middle, the value follows the pressure or the
angle in a straight line. To the right, high values are reached sooner: the first part of the
breath or of the movement does most of the work. To the left the start is softer, and the top
only comes at the very end. The two ends, 0 and 127, stay where they are. A split tilt uses its
curve on each of its two sides.

## Fine steps

A MIDI controller has 128 steps, and on a slow change of volume or of a filter those can be
heard. With **Fine steps** ticked (settings page, under MIDI) each value is sent in 16384 steps
instead, as a "14 bit" controller: the coarse part on the CC number, as before, and the fine part
on that number + 32, which is how MIDI defines it for CC 0 to 31.

- What receives the values has to know 14 bit controllers. Something that does not still follows
  the coarse part, in 128 steps, but it may take the fine part for another controller: leave the
  CC numbers 32 higher free (34 and 33 for blow and suck as they come).
- A CC number from 32 up keeps its 128 steps.
- More messages are sent: up to two for every breath reading while a value moves.
- A program that learns a controller ("MIDI learn") may learn the fine part instead. Use the
  [MIDI learn](#midi-learn) buttons, which never send it.

## MIDI learn

Most programs can learn a controller: you point at a knob, the program waits, and the first
controller it hears is the one it takes. With several controllers coming from one device it
easily hears the wrong one. So the settings page, under MIDI, has a button for each controller
that sends it alone: a sweep from 0 to 127 and back, with nobody blowing or tilting.

- Everything else is then paused, so that nothing gets in the way while you go on to the next
  knob. Press **Resume**, or tap the device, when you are done.
- If tilt is on, press **Pause** before the program starts to listen. The buttons work while
  paused.
- A button uses the CC number that was last saved, and the page says which one it sent.
- Pressing a button again later is a quick way to see what a controller is connected to.
- TouchOSC Bridge has to be found first: the sweep goes the same way as everything else.

## Playing modes

What breath and tilt are turned into is the playing mode. It is chosen with the four buttons of
"Playing mode" in the settings page: press one, and its settings appear under the buttons; press
**Save** to switch to it.

| Mode | What it does | For |
|---|---|---|
| Classic: controllers | Blow, suck and the two tilts are each a MIDI controller: everything described above. This is the mode Respire starts in | Shaping a sound that something else plays |
| MPE notes | Blowing plays a note. Tilt A chooses it and then bends it, blow is its pressure, tilt B its slide | Instruments that know MPE |
| MIDI notes | Blowing plays a note, chosen with tilt A. The controllers are sent as in the classic mode | Any instrument that plays MIDI notes |
| Arpeggio | While you blow, the notes of a chord are played one after the other, in time. Tilt A chooses the chord | Any instrument that plays MIDI notes |

### Choosing a note

In the modes that play notes, the notes lie along tilt A: the lowest note at its lowest
position, the highest at its highest, and between them the notes of a scale that starts on the
lowest note. When you start blowing, the note nearest to where tilt A is starts.

- The lowest and highest note and the scale (every semitone, major, minor, or their five note
  versions) are in the settings page. Fewer notes between the two ends are easier to hit.
- The velocity of a note is how hard its blow starts. The first reading of any blow is a small
  one, so the start of the blow is watched for a moment, 20 ms unless you change it, and the
  note then starts with the highest value reached as its velocity. Watching longer tells soft
  and hard starts apart better, but every note comes that much later. The velocity is never
  more than the blow reached in that time, so a gentle blow cannot give a loud note. The page
  shows the velocity of the last note, next to the blow, which helps to find a good time. You
  can also switch this off: every note then starts at once, with a fixed velocity.
- If every note is as loud as the next while the page shows different velocities, the
  instrument takes no notice of velocity: many pads, organs and wind sounds do not. Let the
  blow itself set how loud it is: see [MIDI notes](#midi-notes).
- A note ends when you stop blowing. Or, if you choose so, only with a suck: until then the note
  stays, and blowing again shapes the same note.
- A full blow can hold the note, if you switch that on ("A full blow holds the note"). Blow
  until the Blow bar of the settings page is full and stay there for 2 seconds: from then on the
  note, or the arpeggio, goes on by itself. You can stop blowing and put the device down:
  nothing you blow or tilt is sent, so the note stays exactly as it was. To take it back, let
  go, then give it a full blow for 2 seconds again: breath and tilt are listened to again, and
  the note ends when you stop blowing. One long blow only does one of the two. A single tap
  (pause) ends a held note too, and so does saving the settings.
- Set the two positions of tilt A (see [Tilt](#tilt)). Without them every note is the lowest note.
- Pausing (a single tap, or the page) ends the note that is sounding, and so does saving the
  settings or changing the mode: no note is left hanging.
- The dead band, the pressures for the highest value, the response curves and the smoothing work
  in every mode.

### MPE notes

MPE (MIDI Polyphonic Expression) gives each note a MIDI channel of its own, so that pitch bend,
pressure and timbre belong to that note alone. Respire plays one note at a time:

| Gesture | What it does | MIDI |
|---|---|---|
| Start blowing | A note starts, see [Choosing a note](#choosing-a-note) | Note on |
| Blow | How hard you blow is the pressure of the note | Channel aftertouch |
| Tilt A | Moving it while the note sounds slides the pitch, by as many semitones as it moved along the notes. So every note starts in tune | Pitch bend |
| Tilt B | The slide of the note. A [split](#a-tilt-split-in-two) tilt B gives 64 at rest | CC 74 |
| Stop blowing | The note ends | Note off |

- Set what receives the notes to MPE, and the pitch bend range of its notes to the one in the
  settings page (48 semitones unless you change it). If the two differ, slides land on the
  wrong pitch. Set the range to 0 in the page and tilt A only chooses notes.
- Everything is on one channel, 2 unless you change it: the first note channel of an MPE
  instrument whose main channel is 1.
- Both tilts are used whatever the tilt mode, and a double tap only switches sending back on.
  Without positions for tilt B no slide is sent.
- The CC numbers, fine steps and MIDI learn are not used in this mode.

### MIDI notes

For instruments that do not know MPE. It is the classic mode with notes added:

| Gesture | What it does | MIDI |
|---|---|---|
| Start blowing | A note starts, see [Choosing a note](#choosing-a-note) | Note on |
| Blow, suck | Their controllers, as in the classic mode. The blow controller is CC 2, breath, unless you changed it: what wind sounds listen to for how loud they are | Control change |
| Blow, while a note sounds | Also the aftertouch of the note, unless you switch that off | Channel aftertouch |
| Tilt A | Moving it to another note while blowing plays that note, tied to the one before: the new note starts before the old one ends. Its velocity is how hard you are blowing at that moment | Note on, note off |
| Tilt A, tilt B | Their controllers as in the classic mode, while switched on with double taps | Control change |
| Stop blowing | The note ends | Note off |

- The notes are on the MIDI channel of the controllers.
- Velocity only says how a note starts. While it sounds, the blow goes on shaping it in two
  ways: as the blow controller and as aftertouch. What that does is up to the instrument: many
  follow aftertouch, wind sounds follow CC 2 (breath). To change how loud a note is while it
  sounds on almost any instrument, set the CC number of blow to 11 (expression) in the settings
  page.
- Tilt A has to be clearly nearer to the next note before that note plays, so a tilt held at the
  border between two notes does not flutter between them.
- CC numbers, fine steps, the tilt mode and MIDI learn work as in the classic mode.

### Arpeggio

While you blow, the notes of a chord are played one after the other, at a tempo you type in the
settings page.

| Gesture | What it does | MIDI |
|---|---|---|
| Start blowing | The arpeggio starts, with its first note | Note on |
| Tilt A | The note the chord is built on, see [Choosing a note](#choosing-a-note). Moving it while the arpeggio runs moves the chord, from the next note on | |
| Blow | The velocity of each note is how hard you are blowing when it starts. Also the blow controller and aftertouch, as in the MIDI notes mode | Note on, control change, channel aftertouch |
| Stop blowing | The arpeggio stops. Or, with "a note ends with a suck", it runs on until you suck, as loud as the last note you blew | Note off |

- **Tempo**: 20 to 300 beats a minute, with 1 to 4 notes to the beat (quarter notes, eighth
  notes, triplets, sixteenth notes). It is Respire's own clock. Nothing keeps it in step with
  another program: type the same tempo there, and expect the two to drift apart over time.
- **The chord** is made of notes of the scale: from the note tilt A chooses, every second note
  of the scale upwards, three of them, unless you change those two numbers. With the major or
  minor scale that is a triad, and which triad follows the scale as tilt A moves: C major on C,
  D minor on D. One note of the scale between them instead of two gives a run of neighbouring
  notes. The chord can reach above the highest note.
- **Order**: up, down, up and down, or any.
- **Length of each note**: a share of the time to the next one. At 100 % each note lasts until
  the next one starts.
- The notes are on the MIDI channel of the controllers, and CC numbers, fine steps, the tilt
  mode and MIDI learn work as in the classic mode.

### Adding a mode

A mode is one file, `mode_name.h`, with five functions: what to do with a new breath reading,
with a new tilt value, how to end what is sounding, how to forget what was sent, and what to do
by the clock on every pass of `loop()` (nothing, for most). `modes.h`
explains them and holds the table of modes; a new mode gets a line there and a button in the
settings page. The sensors, the smoothing and the settings page are shared by all modes,
and `notes.h` has what the modes that play notes share: how a note is chosen, and when it ends.

## Taps

- **Double tap**: next tilt mode (off, A, B, A and B, off again). Tilt is off after power-up,
  unless the settings page says otherwise. A double tap also switches sending back on. (In the
  MPE mode, which uses both tilts anyway, that is all it does.)
- **Single tap**: pause / resume everything, which freezes the current values. It takes effect
  0.4 s after the tap, so that the first tap of a double tap is not mistaken for it.

## Hardware

- ESP32 dev board
- XGZP6897D pressure sensor, I2C address `0x6D`
- ADXL345 accelerometer, I2C address `0x53` (optional: tilt and taps switch off if it is not found)

Both sensors are on the board's default I2C pins (GPIO 21 = SDA, GPIO 22 = SCL on a standard
ESP32 dev board). The accelerometer's interrupt pins are not used.

It can run on a battery. If the board brings the battery to an analog pin, the settings page
shows how full it is, see [Battery](#battery).

## Building

Open `respire/respire.ino` in the Arduino IDE. The folder has to keep the name `respire`.

Last compiled with:

- ESP32 Arduino core 1.0.6
- [WiFiManager](https://github.com/tzapu/WiFiManager) 2.0.17
- [MicroOsc](https://github.com/thomasfredericks/MicroOsc) 0.1.7
- Accelerometer ADXL345 (Seeed Studio) 1.0.0

Newer versions of the ESP32 core (2.x, 3.x) have not been tried.

What is where:

| Path | What |
|---|---|
| `respire/respire.ino` | The sketch: settings at the top, start-up, the main loop, WiFi and TouchOSC Bridge |
| `respire/blowsuck.h` | Blow and suck: the pressure sensor |
| `respire/accel.h` | Tilt and taps: the accelerometer |
| `respire/respire_util.h` | Smoothing filter, scaling, sending one MIDI control change |
| `respire/modes.h` | Playing modes: what breath and tilt are turned into, see [Playing modes](#playing-modes) |
| `respire/mode_controller.h` | The controller mode: breath and tilt as MIDI controllers |
| `respire/mode_mpe.h` | The MPE mode: blowing plays notes, for instruments that know MPE |
| `respire/mode_notes.h` | The MIDI notes mode: the controllers plus notes, for any instrument |
| `respire/mode_arp.h` | The arpeggio mode: the notes of a chord, in time |
| `respire/notes.h` | What the modes that play notes share: how a note is chosen |
| `respire/battery.h` | Battery level, on boards that bring the battery to an analog pin |
| `respire/settings.h` | Which settings the settings page can change, and how they are remembered |
| `respire/hardware_check.h` | A look at the board, at `http://respire.local/hardware`: what is on its analog pins and on the I2C bus |
| `respire/web.h`, `respire/web_page.h` | The settings page: its web server, and the page itself |
| `respire/visualizer.h` | Live data for the visualizer |
| `tools/visualizer/` | The visualizer, a Python program for the computer |
| `docs/` | The pictures in this README |

## Using it

1. Power it up and leave the tube alone for a second: the rest pressure is measured at start-up.
2. The first time, it opens a WiFi access point called `Respire`. Connect to it and choose your
   network in the page that opens.
3. Start TouchOSC Bridge on a computer on the same network. The device finds it by itself, also
   when the bridge is started later: it keeps looking, and sends nothing until then.
4. Blow.
5. To change how it plays, open the settings page: `http://respire.local/` (see below).

To choose another WiFi network, press **Choose another WiFi network** in the settings page
(below), or hold the BOOT button on the ESP32 for 3 seconds while the device is running. It
restarts and opens the `Respire` access point again. Nothing is forgotten: if you leave the page
alone, it closes after 3 minutes and the device goes back to the network it had.

If the device cannot reach its network at start-up, it opens the `Respire` access point by
itself, so a new network can always be chosen without the BOOT button.

## Settings page

While the device is on your network it has a settings page. Open `http://respire.local/` in a
browser, on a computer or phone on the same network. If that name is not found, use the device's
address instead: it is printed on the serial port at start-up, and your router lists it.

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/settings-page-dark.png">
    <img src="docs/settings-page-light.png" alt="Three views of the settings page on a phone: live values and breath calibration, tilt calibration, and the MIDI and device settings">
  </picture>
</p>
<p align="center"><em>The settings page on a phone: live values and breath, tilt, MIDI and device.</em></p>

The page shows what the device is doing right now (blow, suck, tilt, the pressure, the battery
if the board can measure it) and changes these without uploading:

| Part | What can be set |
|---|---|
| Playing mode | Classic, MPE notes, MIDI notes or arpeggio (see [Playing modes](#playing-modes)). For the arpeggio: the tempo, the notes to the beat, the order of the notes, how many notes the chord has, how far apart they are in the scale, and how long each lasts. For those that play notes: the lowest and highest note, the scale, when a note ends, whether a full blow holds the note, and whether the velocity follows the blow (and for how long the blow is measured) or is fixed. For MIDI notes and the arpeggio also whether blow is sent as aftertouch. For MPE also the pitch bend range and the channel of the notes |
| Breath | Measure the rest pressure again. The dead band around rest. The pressure that gives the highest blow value, and the one for suck: blow as hard as you will when playing, then press **Use the strongest blow so far**. The response curves of blow and suck |
| Tilt | The tilt mode after power-up. For tilt A and for tilt B: its two positions, the ones that give 0 and 127 (hold the device at one end of the movement and press **Use where it is now**), its response curve, whether it is split in two, and its rest position (see [Tilt](#tilt)) |
| Smoothing | The filter on or off, its two values, and the step hysteresis |
| MIDI | The channel (1 to 16), the CC numbers (0 to 127), and fine steps. Send one controller alone, for a program that is learning it (see [MIDI learn](#midi-learn)) |
| Device | Let the visualizer connect, where the battery is measured (see [Battery](#battery)), choose another WiFi network, restart, go back to the defaults |

Press **Save**: the changes act at once and are remembered. A field that is empty or out of range
is marked in red and keeps its earlier value.

The buttons that measure do not wait for Save. A tilt position is taken over half a second, acts
at once and is remembered; if the device moved meanwhile it is refused, and the earlier position
stays. The rest pressure is not remembered, it is measured at every power-up.

Good to know:

- The page does not need TouchOSC Bridge. While the device is still looking for the bridge, the
  live values move and everything can be set and calibrated; only the MIDI is not sent yet.
- While the page is open the device does a little more work: it answers the page about four times
  a second and reads the accelerometer even when tilt is off. Saving holds everything up for a
  moment. For playing, close the page or switch to another browser tab.
- There is no password: anyone on the same network can open the page.
- `useWebInterface = false` in `respire.ino` leaves the page out. What was saved earlier still
  applies, but tilt positions can only be taken with the page.

## Battery

An ESP32 cannot see its battery by itself. Many boards with a battery connector and a charger
bring the battery to an analog pin for that, through two resistors that halve its voltage, most
often to GPIO 35. On such a board the settings page shows the battery's voltage and about how
full it is, and says so when it is time to charge.

To find out whether your board is one of them, open `http://respire.local/hardware` with the
battery connected. It lists the voltage on each analog pin that can be used (GPIO 32 to 39). A
battery shows as a steady 1.5 to 2.1 V. A pin with nothing on it sits near 0 or wanders. It also
lists what answers on the I2C bus.

- The pin and the ratio are set in the settings page, under Device. GPIO 35 and 2 are the
  defaults. When there is no battery on the pin, none is shown.
- How full it is comes from the voltage alone, so it is a rough guide. On the charger it reads
  full or nearly, whatever is in the battery: look at it on battery power.
- The ESP32 measures a voltage to within a few percent, and in the middle of a battery's range a
  few percent of voltage is a large part of its charge. If a voltmeter on the battery shows another
  voltage than the page, change the ratio in proportion.
- The battery is only measured while the settings page is open.
- A board without this needs two equal resistors (100 kΩ each will do) in a row from the battery's
  plus to ground, with the point between them wired to one of GPIO 32 to 39.

## Settings

At the top of `respire.ino`. The ones marked with (*) are defaults: the settings page can change
them, and what was saved there wins.

| Setting | Default | Meaning |
|---|---|---|
| `useAccelerometerSensor` | `true` | Tilt and taps |
| `usePressureSensor` | `true` | Blow and suck |
| `useFiltering` (*) | `true` | Smooth the breath and tilt values with an adaptive ("One Euro") filter: strong smoothing while a value is held, almost none while it moves fast, so attacks are not delayed |
| `filterMinCutoff` (*) | `1.0` | Smoothing while a value is held, in Hz. Lower is steadier, but slow small changes follow later |
| `filterBeta` (*) | `0.03` | How quickly the smoothing lets go when the value moves. Higher responds faster but is less steady while moving |
| `sendHysteresis` (*) | `0.3` | How far a value has to move past the next MIDI step before it is sent, so it does not flicker between two steps. Adds no delay. `0` switches it off. With fine steps a small fixed one is used instead |
| `useFineSteps` (*) | `false` | Send each value in 16384 steps instead of 128, see [Fine steps](#fine-steps) |
| `useVisualizer` (*) | `false` | Set to `true` to let the visualizer (below) ask for live data over WiFi. Nothing is sent while the visualizer is closed |
| `useWebInterface` | `true` | The settings page |
| `debugSerial` | `false` | Print the values that are sent on the serial port (115200 baud). Slows everything down |
| `forcePortal` | `false` | Forget the WiFi network and open the WiFi setup page at every start |

Breath thresholds are at the top of `blowsuck.h`, the limits for tilt and the tap timing at the
top of `accel.h`. The dead bands, the full-scale pressures, the response curves and the tilt mode
after power-up written there are defaults too, and so are the battery's pin and ratio at the top of `battery.h`.
The playing mode is a default at the top of `modes.h`, the notes at the top of `notes.h`, and what only one mode has at the top of its file (`mode_mpe.h`, `mode_notes.h`, `mode_arp.h`).
The tilt positions have no default: they are taken in the settings page.
`settings.h` lists everything the page can change.

## Speed

Nothing in the main loop waits. Breath is read as fast as the pressure sensor delivers readings
and a changed value is sent at once. Tilt and taps are read every 10 ms, which is how often the
ADXL345 has new data.

| Setting | Default | Meaning |
|---|---|---|
| `pressureOversamplingMax` | `1024` | Most averaging the pressure sensor may do per reading (256, 512, 1024, 2048, 4096...). Lower gives faster readings but more noise. `0` keeps the sensor's factory setting |
| `i2cClock` | `400000` | I2C bus speed in Hz. Use `100000` if the wiring is long or unreliable |
| `wifiLowLatency` | `true` | Keep the WiFi radio always awake: less delay and jitter, more power |
| `accelPeriod` | `10` | Time between tilt / tap reads, in ms |
| `debugTiming` | `false` | Print the measured speed on the serial port once a second |

To see how fast it really runs, set `debugTiming = true` and open the serial monitor. At start-up it
prints the sensor's oversampling, the time one reading takes and the noise at rest. Then, once a
second, it prints the readings per second, the messages per second, the sensor errors and whether
the visualizer is connected. If the
noise at rest stays small, try a lower `pressureOversamplingMax`. If errors show up, go back to
`i2cClock = 100000`.

## WiFi

The device looks for TouchOSC Bridge in the background, one search of 3 seconds after the other,
until it finds it. Meanwhile the sensors are read as usual, for the settings page and the
visualizer, and no MIDI is sent. Once the bridge is found, the current values are sent at once.

The settings below only act when something goes wrong with the network after that. While WiFi and
TouchOSC Bridge stay where they are, they change nothing: the playing loop, the mapping and the
messages are the same.

| Setting | Default | Meaning |
|---|---|---|
| `portalTimeout` | `180` | Seconds the WiFi setup page stays open when the saved network cannot be reached at start-up. Then the device restarts and tries the network again, so it recovers by itself once the router is back. Each visit to the page restarts the count. `0` waits forever |
| `wifiRetryPeriod` | `10` | WiFi lost while running: ask to reconnect every this many seconds until it is back. `0` leaves it to the ESP32, which only retries after some kinds of loss |
| `bridgeCheckPeriod` | `30` | Seconds between checks that TouchOSC Bridge is still at the address it was found at. `0` never checks again |
| `portalButtonHold` | `3000` | How long the BOOT button has to be held, in ms, to restart into the WiFi setup page. `0` switches the button off |

The search and the checks run in the background, beside the playing loop, and never make it wait.

The bridge check is cautious. If the bridge still answers from its address, or if nothing answers
at all (the bridge is closed, or an answer got lost), nothing changes. Only when the bridge is gone
from its address and one answers from another address, twice in a row, do the messages go to the
new address. That takes up to about 40 seconds after the computer's address changed. The bridge is
also checked right after WiFi comes back.

## Visualizer

`tools/visualizer/respire_visualizer.py` shows live what the device measures and what it sends:
the pressure, blow and suck before the filter, after it and as sent, the acceleration, tilt, taps,
and how fast everything runs. It is the easy way to tune the filter and the thresholds.

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/visualizer-dark.png">
    <img src="docs/visualizer-light.png" alt="The visualizer window: plots of pressure, blow, suck, acceleration and tilt over the last 10 seconds, and a panel with the device's state and speed">
  </picture>
</p>
<p align="center"><em>The visualizer started with <code>--demo</code>: made-up data, no device needed.</em></p>

The device only answers it when **Answer the visualizer app** is ticked in the settings page (or
the sketch is built with `useVisualizer = true`). It is off by default: switch it on when you want
to look, switch it off again for playing.

It needs Python 3 and three packages:

```
pip install -r tools/visualizer/requirements.txt
```

```
python tools/visualizer/respire_visualizer.py                    find the device on the network
                                                                 (by its name, Respire.local, or by asking around)
python tools/visualizer/respire_visualizer.py --ip 192.168.0.42  if it is not found by itself
python tools/visualizer/respire_visualizer.py --demo             made-up data, no device needed
```

- The computer has to be on the same network as the device. Nothing is plugged in.
- **Zoom in** fits the height of Blow, Suck and Tilt to what is on screen. Hold a note and pick
  "Last 2 seconds" to see what the filter does to the noise.
- **Pause** (space bar) freezes the picture. Move the mouse over a plot to read the values at
  that moment.
- **Save as CSV** writes everything recorded so far (the last few minutes) to a spreadsheet file.
- Dots on the pressure plot are readings the flip guard skipped. Lines on the acceleration plot
  are taps, at the moment the device acted on them.

How it works: the visualizer sends a small "hello" to the device once a second (UDP port 9750).
While the hellos keep coming, the device sends one packet back per breath reading. Closing the
visualizer stops the stream. While it is open, each reading takes a little longer to handle
(one more packet to send), and the accelerometer is read even when tilt is off.

The visualizer works next to TouchOSC Bridge and changes nothing about it: the MIDI keeps going
to the bridge as usual. It does not need the bridge either: while the device is still looking for
it, the plots move all the same, the "sent" values stay empty, and the visualizer says that the
device is looking for the bridge.

## Known limitations

- The device restarts to open the WiFi setup page, so choosing another network is not for use
  while playing. The settings page needs no restart.
- The settings page is not there while the device is in the WiFi setup page, only once it is on a
  network.
- Nothing is protected by a password. The settings page is open to everyone on the same network.
  The `Respire` access point of the WiFi setup page is open to everyone nearby while it is up, and
  that page can also upload new firmware.
- All controllers share one MIDI channel.
- The modes that play notes play one note at a time, and have not been tried with real
  instruments yet: how easy the notes are to hit, and how steady a held pitch is in the MPE mode,
  is still to be found out. The visualizer does not show notes.
- The arpeggio keeps its own time. It cannot follow the tempo of another program, and it sends
  no clock for one to follow. Its notes travel over WiFi, so they arrive a few milliseconds
  apart from where they were sent, not exactly on the beat.
