# Sofle with a Prospector dongle

See the [firmware architecture guide](ARCHITECTURE.md) for the file map, function descriptions and local build commands.

## Light sensor calibration

If both halves already run v4, flash just the Prospector dongle UF2 from this branch. Keep the existing bonds. For earlier versions, follow the full v4 installation below.

The top line shows the APDS9960's raw clear-channel count (0–65535). This is an uncalibrated reading, not lux. It updates roughly twice a second. Cover the sensor and then shine light on it to check that the number falls and rises. Zero is a valid dark reading. `Light --` means there is no fresh reading. If it persists, check whether the optional sensor is installed and its interrupt pin is connected.

| Reading | Screen |
| --- | --- |
| 0–4 twice in a row | Warm colours and 8% backlight |
| 5 or more on the first reading | Original colours and 20% backlight |
| Startup or two seconds without data | Original colours and 20% backlight |

Record the counts in your usual dark and bright conditions. In [ambient_light.c](zephyr/ambient_light.c), set `NIGHT_BELOW` just above your dark readings and at or below your usual daytime readings. Adjust `NIGHT_PERCENT` and `DAY_PERCENT` as needed. Rebuild and flash the dongle to apply changes.

## v4 · USB output and one-hour sleep

**Flash all three devices for this update.** Keep your existing Bluetooth bonds. The previous dongle-only update instructions do not apply to v4.

- The dongle uses USB for keyboard, media and mouse output. Bluetooth stays on for both wireless halves. The dongle does not advertise to hosts or accept host pairing. Saved host preferences and Bluetooth profile keys cannot enable wireless output.
- The dongle stays awake and supports two simultaneous BLE links. It continues scanning when a half sleeps. The display shows a cross for each disconnected half. The first paired half is displayed on the right, matching v3.
- Each half enters deep sleep independently after 60 minutes without local activity on battery. USB power detected by ZMK prevents sleep. Press a key on each sleeping half and wait for reconnection before typing. The wake-up keystroke may be lost.

## Right knob scrolling and zoom

On Base, Lower and Raise, turn the right knob clockwise to scroll up or counterclockwise to scroll down. Each click sends one mouse wheel step. The operating system controls how far a step scrolls.

Hold **Lower + Raise** together to activate Adjust. Turn the right knob clockwise to zoom in (`Ctrl+=`) or counterclockwise to zoom out (`Ctrl+-`). Press it to reset zoom (`Ctrl+0`). These shortcuts work in Windows and Linux browsers and other apps that support them. Release either layer key to return to scrolling.

## Install the matching set

Use the three normal UF2 files from the same build. Keep the existing bonds. The separate `settings_reset` targets erase saved settings and are unnecessary for a normal update.

| Device | Board | Shield |
| --- | --- | --- |
| Left half | nice!nano v2 | `sofle_left` |
| Right half | nice!nano v2 | `sofle_right` |
| Prospector dongle | Seeed XIAO BLE | `sofle_dongle prospector_adapter` |

1. Unplug the dongle. Connect one half by USB using a data cable.
2. Double-tap reset to enter the UF2 bootloader. Copy that half's UF2 to the drive that appears. Wait for it to reboot and the drive to disappear.
3. Repeat with the other half, then the dongle. Leave both halves powered on.

## Check sleep and USB output

1. Confirm that both halves type over the dongle and that a phone searching for new devices does not see a new Sofle keyboard. Old saved pairings may still be listed.
2. Disconnect the halves from USB power. Leave one untouched for just over an hour while using the other. Only the idle half should show a cross. Wake it with a key and verify its battery indicator and keys recover.
3. Leave both on battery overnight. Wake both together, then check typing from each side, layer changes and battery positions.

## Check reconnection and display

- Leave the halves on, unplug the dongle for at least 30 seconds, then reconnect it. Type with both halves and check that both battery indicators update. Repeat several times without resetting the halves.
- Start the dongle first. Turn the halves on in either order, then try both at once. Check that the display shows both connections and that holding Lower, Raise and then both changes the displayed layer.
- Turn off one half. After the disconnect timeout, only its indicator should show a cross. Keep typing on the other half. Turn the first half on and verify that both work again. Repeat for the other side.
- With audio at a safe level, turn the left knob both ways and check volume up and down. Press twice to mute and unmute. In a long document, turn the right knob both ways to check vertical scrolling. Repeat after reconnecting each half, waking it with a key and cold booting the PC.

## Configuration

- In `build.yaml`, the two nice!nano targets set `CONFIG_ZMK_SLEEP=y` and `CONFIG_ZMK_IDLE_SLEEP_TIMEOUT=3600000` in milliseconds. Use those CMake arguments for local builds.
- In `boards/shields/sofle/sofle_dongle.conf`, `CONFIG_ZMK_SPLIT_BLE_CENTRAL_PERIPHERALS=2` sets the split count. The shield defaults `BT_MAX_CONN` to that count. For future expansion, review display ordering and capacity too. The six stored bond slots preserve ZMK's profile allocation and existing settings. They do not allow six simultaneous links.
- The dongle patches in `zephyr/ble.c.patch` and `zephyr/endpoints.c.patch` keep host advertising and pairing off and select USB unconditionally. ZMK requires BLE for split communication.

## Build notes

The GitHub Actions matrix is in `build.yaml`. Local west builds need this repository in `ZMK_EXTRA_MODULES` and its `config` directory in `ZMK_CONFIG`. Use the revisions pinned in `config/west.yml` and GNU patch. The CMake module applies the patches to build-directory copies, leaving the west sources untouched.

## Why these changes are needed

- **Reconnection.** Each half retries advertising if the previous link still holds its connection object. The dongle retries a failed scan and releases any slot reserved for a failed attempt. Both retries wait 500 ms to avoid a busy loop.
- **Bluetooth discovery.** Each half has separate discovery state for keys, encoders and battery notifications. A failed key or encoder subscription triggers a fresh connection attempt for that half. A working mute button only confirms the key connection. Rotation uses a separate Bluetooth subscription. Extra transmit buffers and queue space accommodate simultaneous startup.
- **Display.** ZMK supplies the connection slot directly, so Prospector no longer tracks a second list. The widget keeps pending changes for each half until the display thread can draw them. A larger display stack and LVGL memory pool leave room for overlapping animations.
- **Encoders.** The dongle declares both remote encoder positions in the same order as the halves. The local devices stay disabled because the encoders are wired to the halves.

When upgrading ZMK or Prospector, review the patches against the new sources, rebuild all targets and rerun the hardware checks above.
