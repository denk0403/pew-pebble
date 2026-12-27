# Pew

Five motion-triggered ray guns for Pebble Time 2 (Emery). Wear the watch on the back of your wrist, extend your arm with your thumb pointing up, and flick your wrist up or down like a finger gun kicking back. Each distinct flick can fire, including the downward stroke.

![Pew firing on the Emery emulator](preview_emery.gif)

## Controls

- **Up** selects the next gun. **Down** selects the previous one. Both wrap around.
- **Select** fires immediately. Hold for 150 ms to start automatic fire, then release to stop. Flicks are ignored while Select is held.
- **Back** exits Pew.

Pew starts on Photon. Each gun has a distinct sprite, HUD palette, muzzle flash, recoil, and sound.

| Gun | Sound | Cooldown | Sound duration | Recoil pulse |
| --- | --- | ---: | ---: | ---: |
| Photon | Classic cartoon pew | 100 ms | 240 ms | 92 ms |
| Plasma | Low bubbling zap | 150 ms | 330 ms | 133 ms |
| Ion | High sliding whistle | 80 ms | 160 ms | 50 ms |
| Tesla | Crackling electric buzz | 120 ms | 210 ms | 75 ms |
| Void | Distorted pulse with echo | 140 ms | 360 ms | 108 ms |

With vibration enabled, each shot gives a vibration unless Quiet Time is active. The watch controls motor strength, so heavier guns use longer pulses to make recoil feel stronger. During recoil, the motion detector ignores samples flagged as vibration and keeps the previous wrist orientation as a reference for the next flick.

The clock follows the watch's 12/24-hour preference. The energy meter is decorative. Motion detection, graphics and sound run on the watch.

## Phone settings

In the Pebble phone app, open the settings gear for **Pew**. Switch **Sound effects** and **Vibration** on or off independently, then tap **Save**. Both start on and apply to all five guns. Turn both off for visual effects alone.

Pew saves the choices on the watch and the phone. If Pew was closed or disconnected when you saved, open it on the watch with the phone connected to sync the changes. If sound is enabled but silent, check the watch's speaker volume, mute setting and Quiet Time.

## Build and install

Built with Pebble SDK 4.44 and pebble-tool 5.3.0. Use watch firmware with support for the Speaker API.

```sh
npm ci
pebble build
pebble install --emulator emery
```

To update a paired watch with a CloudPebble developer connection, run `pebble install --cloudpebble` from this directory.

## Motion and sound

The detector samples at 100 Hz. In a thumb-up grip, gravity is mostly along the strap (the watch's Y axis). The detector accepts either sign of Y and looks for a change of at least 250 milli-g over 20 ms or 360 milli-g over 40 ms. It rejects changes dominated by thrusting along the forearm or swinging sideways. An abrupt whole-arm movement in the same direction can look like a wrist flick to the accelerometer.

The detector re-arms during each cooldown. The app synthesizes all five sounds once at launch and mixes up to five overlapping shots into one signed 16-bit PCM stream at 16 kHz. Switching guns lets the previous sound finish. The mixer soft-limits peaks to avoid clipping. When starting a burst, Pew gives the speaker 80 ms to start before writing the first batch. Audible latency also depends on the firmware and audio hardware.

## Tests

After building, run `node tests/settings_test.js` to check the bundled phone settings, cancellation, and startup sync.

Run the motion and mixer tests with a C11 compiler.

```sh
cc -std=c11 -Wall -Wextra src/c/motion.c tests/motion_test.c -o /tmp/pew-motion-test
/tmp/pew-motion-test
cc -std=c11 -Wall -Wextra src/c/mixer.c tests/mixer_test.c -o /tmp/pew-mixer-test
/tmp/pew-mixer-test
```

With Photon selected in the emulator, inject five alternating flicks 100 ms apart. Expect five shots with overlapping tails and a refilled energy meter.

```sh
awk 'BEGIN {
  for (i = 0; i < 20; ++i) print "0,1000,0"
  for (i = 0; i < 5; ++i) {
    d = i % 2 ? 1 : -1
    print "0," (1000 + 330*d) ",0"
    print "0," (1000 + 420*d) ",0"
    print "0," (1000 - 310*d) ",0"
    print "0," (1000 - 80*d) ",0"
    for (j = 0; j < 6; ++j) print "0,1000,0"
  }
}' > /tmp/pew-recoil.csv
pebble emu-accel custom /tmp/pew-recoil.csv --emulator emery
```

The thresholds in `src/c/motion.c` were tested with simulated motion and may need adjustment on a physical watch.
