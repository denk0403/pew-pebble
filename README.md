# Pew

A motion-triggered ray gun for Pebble Time 2 (Emery). Open Pew, hold still for a moment and give your wrist a quick, small flick in any direction. Let it settle before firing again. Press Back to exit.

![Pew firing on the Emery emulator](preview_emery.gif)

The speaker plays a 240 ms synthesized laser sweep. Pew respects the watch's mute setting, so a muted shot still animates. The clock follows the watch's 12/24-hour preference. The energy meter is decorative. All processing runs on the watch while Pew is open.

## Build and install

Built with Pebble SDK 4.44 and pebble-tool 5.3.0. Use watch firmware with support for the Speaker API.

```sh
pebble build
pebble install --emulator emery
```

To load the build onto a paired watch with a CloudPebble developer connection, run `pebble install --cloudpebble` from this directory.

## Test motion

Run the detector tests with a C11 compiler.

```sh
cc -std=c11 -Wall -Wextra src/c/motion.c tests/motion_test.c -o /tmp/pew-motion-test
/tmp/pew-motion-test
```

With Pew open in the emulator, send a single jolt and its rebound. Expect one shot and a return to READY.

```sh
awk 'BEGIN {for (i=0; i<40; i++) print (i==10 ? 330 : i==11 ? -300 : 0) ",0,-1000"}' > /tmp/pew-jolt.csv
pebble emu-accel custom /tmp/pew-jolt.csv --emulator emery
```

The detector in `src/c/motion.c` compares all three axes at 50 Hz. Initial thresholds are a 250 milli-g change over 20 ms or 360 milli-g over 40 ms. Lower the thresholds for gentler flicks or raise them if everyday movement triggers shots. A 280 ms cooldown and three quiet samples prevent repeated shots from a single gesture. These values were tested with simulated motion and may need adjustment on a physical watch.
