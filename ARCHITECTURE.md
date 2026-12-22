# Sofle firmware architecture

The two nice!nano v2 halves scan switches and encoders. Each sends events over its own Bluetooth Low Energy (BLE) connection to the XIAO BLE dongle. The dongle runs the keymap, sends USB HID reports to the computer and drives the Prospector display. Either half can sleep while the other keeps working.

For flashing, pairing, calibration and physical checks, start with the [operator guide](README.md). This guide explains where to change the firmware and what to verify.

## Follow one input

1. A key closes a switch on a half. ZMK's Sofle shield converts its row and column into a position. A knob turn produces a sensor event with an index instead.
2. The half advertises and connects using the peripheral transport. The dongle discovers the split service and subscribes to position and sensor notifications separately.
3. The dongle uses the shared layout and active layer to interpret the position or sensor index. The layer roller follows changes to the active layer.
4. The selected behavior generates a keyboard, consumer or mouse report. The endpoint selector always chooses USB. Unplugging the dongle does not turn either half into a standalone Bluetooth keyboard.

Three numbering systems matter here. A **position** indexes one of 60 bindings per layer. A **sensor index** selects the left or right encoder. A **connection slot** identifies a paired half for BLE and battery updates. Changing battery column order must leave positions, sensor indices and bond assignments intact.

## Build inputs and outputs

| File | Responsibility and dependencies |
| --- | --- |
| [build.yaml](build.yaml) | Defines five board and shield combinations. The two half entries also supply the role and sleep flags. A local build must pass those flags as well. |
| [.github/workflows/build.yml](.github/workflows/build.yml) | Runs on pushes, pull requests and manual dispatch. Delegates the matrix to ZMK's reusable workflow on main. That workflow revision can change independently of the pinned firmware. |
| [config/west.yml](config/west.yml) | Pins ZMK v0.3.0 and Prospector to commit IDs. Imports ZMK's own west manifest for Zephyr and modules. Keep these pins in sync with the patch inputs. |
| [zephyr/module.yml](zephyr/module.yml) | Exposes the repository as a board root and registers its CMake directory. Declares the Prospector dependency so its targets exist before this module edits them. |
| [zephyr/CMakeLists.txt](zephyr/CMakeLists.txt) | Selects patches by shield and role. Replaces selected source files in the application and display library while leaving shared dependencies untouched. |

| Board | Shield selection | Result |
| --- | --- | --- |
| `seeeduino_xiao_ble` | `sofle_dongle prospector_adapter` | BLE central, USB output, battery and layer widgets, ambient light |
| `nice_nano_v2` | `sofle_left` | Left peripheral with one-hour idle sleep |
| `nice_nano_v2` | `sofle_right` | Right peripheral with the same power policy |
| Either board, built separately | `settings_reset` | ZMK's settings erase image for that controller. Flashing it clears saved settings and bonds. Keep it out of normal updates. |

### How the patched sources are compiled

The build passes the repository root as `ZMK_EXTRA_MODULES` and its config directory as `ZMK_CONFIG`. ZMK discovers the shield and keymap. Zephyr resolves devicetree and Kconfig before CMake selects the applicable C sources.

`sofle_patch(target, source)` derives a patch filename from the C basename. It tracks both files as configure dependencies and runs patch with zero fuzz into the module's build directory. A failed patch halts configuration. CMake marks the original source as header-only for the target, adds the generated copy and preserves the original include directory. Each build directory therefore needs its own generated files. Use distinct basenames for new patches.

On the dongle, CMake patches three ZMK files. With Prospector enabled it also locates the library containing the battery widget, patches two display files and adds the ambient light implementation. It excludes Prospector's separate connection observer and brightness controller so each state has a single owner. A missing widget triggers a configuration error. On a peripheral, only the advertising patch applies. Neither reset build takes these paths.

## Hardware configuration

The files below live in [boards/shields/sofle](boards/shields/sofle/).

| File | What it controls |
| --- | --- |
| [Kconfig.shield](boards/shields/sofle/Kconfig.shield) | Recognizes the dongle shield name and enables the conditional defaults and CMake path. |
| [Kconfig.defconfig](boards/shields/sofle/Kconfig.defconfig) | Names the keyboard Sofle and selects the central role. Derives the live connection limit from the peripheral count. Retains six bond slots for the existing profile storage layout. |
| [sofle_dongle.conf](boards/shields/sofle/sofle_dongle.conf) | Sets two peripherals, USB, transmit power, whole-step pointing, always-awake operation and the light sensor. Allocates ten transmit buffers, a 16-entry position queue, a 4096-byte display stack and a 24576-byte LVGL pool. |
| [sofle_dongle.overlay](boards/shields/sofle/sofle_dongle.overlay) | Selects the Sofle physical layout and a mock scanner because the dongle has no switches. The transform matches the halves. Two disabled local encoder nodes preserve remote sensor ordering and the 20-trigger rotation scale. |

[config/sofle_nice_nano_v2.conf](config/sofle_nice_nano_v2.conf) enables the EC11 driver and global-thread trigger on the Sofle halves. ZMK selects it by shield family and board. If you change controller models, review this filename and verify the resulting driver settings. The dongle receives encoder events without a local EC11 driver.

## Keymap and knobs

[config/sofle.keymap](config/sofle.keymap) is the source of truth for switch positions. Read each bindings block from left to right, including both encoder presses. The base thumb keys put Space on the left and Enter on the right. Transparent bindings fall through to a lower active layer. A binding of `&none` consumes the key.

| Layer | Activation | Main controls |
| --- | --- | --- |
| Default, 0 | Always available | Typing, modifiers, left knob press for mute |
| Lower, 1 | Hold Lower | Number pad, function keys and symbols |
| Raise, 2 | Hold Raise | Navigation, arrows and symbols |
| Adjust, 3 | Hold Lower and Raise together | Bluetooth profile, power and RGB bindings, plus right knob zoom and reset |

The conditional layer rule activates Adjust while both momentary layers are active. Profile bindings cannot override the USB transport policy. RGB bindings depend on support in the build. Preserve the number and order of bindings when changing a layer.

`VOLUME_AND_SCROLL` supplies the two sensor bindings on the first three layers. The left encoder emits volume keys. The right invokes `wheel`, which requests vertical movement at ±100 steps per second with a 10 ms tick and a 15 ms tap. Adjust keeps volume and changes the right encoder to Ctrl+= and Ctrl+−. Pressing the right knob on Adjust sends Ctrl+0.

## Bluetooth and USB functions

### A half reconnects

[peripheral.c.patch](zephyr/peripheral.c.patch) modifies ZMK's peripheral transport on both halves.

- `split_peripheral_bt_set_enabled()` schedules advertising immediately when enabled and cancels pending work when disabled.
- `advertising_cb()` checks that the transport is still enabled and disconnected before calling `start_advertising()`. It retries after 500 ms when the previous link still holds resources. An already-running advertisement needs no retry.
- `connected()` reschedules a failed attempt and selects low duty after an advertising timeout. `disconnected()` resets the duty mode and starts advertising again if enabled.

The one-hour sleep setting comes from the matrix. The retry timer only controls how quickly an awake half tries to reconnect.

### The dongle finds both halves

[central.c.patch](zephyr/central.c.patch) changes ZMK's central transport. It also supplies the events used by the battery display.

| Phase | Functions and state |
| --- | --- |
| Startup | `zmk_split_bt_central_init()` registers settings after Bluetooth initialization. A build assertion enforces the priority order so saved links are available on reboot. |
| Scan | `start_scanning()` waits during an active connection attempt and scans when a slot is open. An already-running scan counts as success. Other scan failures clear the scanning flag and schedule `retry_scan()` after 500 ms. Disabling the transport cancels the retry in `split_central_bt_set_enabled()`. |
| Reserve | `split_central_eir_found()` reserves a slot for a discovered address. If scanning fails to stop, it calls `release_peripheral_slot()` and schedules a retry. Slot release also clears cached subscription handles. |
| Connect | `split_central_connected()` confirms the slot, publishes a connected event for Prospector and calls `split_central_process_connection()`. Both this function and `split_central_service_discovery_func()` disconnect if discovery cannot start. |
| Subscribe | `split_central_chrc_discovery_func()` uses distinct discovery state for keys, sensors and battery in each slot. `split_central_subscribe()` starts the subscriptions. A failed key or sensor subscription triggers reconnection unless it already exists. |
| Receive | `split_central_notify_func()` receives switch data. `split_central_sensor_notify_func()` receives encoder data. A null notification can mean that subscription setup failed. `reconnect_if_connected()` disconnects only a live link, avoiding a second disconnect during teardown. |
| Disconnect | `split_central_disconnected()` looks up the slot before releasing it. Unknown connections are ignored. Prospector receives the disconnected event with the original slot number. |

A working mute button confirms the switch path. Test rotation separately because its notifications use a different subscription.

### The dongle talks to the computer

[ble.c.patch](zephyr/ble.c.patch) makes `update_advertising()` return success without advertising to hosts. `pairing_allowed_for_current_profile()` rejects host pairing. The split central continues scanning for the two halves.

[endpoints.c.patch](zephyr/endpoints.c.patch) makes `get_selected_transport()` return USB even during enumeration or when settings contain an old Bluetooth preference. Both patches matter. One controls host discovery and pairing, the other controls report routing.

## Display and concurrency

### Connection and battery updates

[battery_bar.c.patch](zephyr/battery_bar.c.patch) replaces separate widget listeners with one listener named `sofle_bars`.

1. `bar_event()` distinguishes connection events from battery events, checks the slot or source index, and updates the corresponding entry in `pending[]`. Each entry has independent dirty flags for connection and level.
2. `zmk_widget_battery_bar_init()` registers the widget, marks it initialized under the spinlock and calls `refresh_bars()` to consume events that arrived before screen creation.
3. After initialization, the listener submits `refresh_work` to the display queue. `refresh_bars()` snapshots one entry and clears its dirty flags under the lock. Drawing happens after unlocking. `battery_bar_battery_update_cb()` updates the level and `set_battery_bar_connected()` updates the connection indicator.

The display uses column `count - 1 - slot` because the first paired half is expected on the right. If columns appear swapped, check pairing order before changing the keymap.

### Ambient light

[custom_status_screen.c.patch](zephyr/custom_status_screen.c.patch) calls `ambient_light_init()` from Prospector's `zmk_display_status_screen()` after the other widgets exist. The Caps Word widget has static storage only when its feature is enabled. [ambient_light.h](zephyr/ambient_light.h) exposes the initializer. [ambient_light.c](zephyr/ambient_light.c) owns the following functions and state.

| Function | Execution and effect |
| --- | --- |
| `ambient_light_init(screen)` | Installs the LVGL filter, sets daytime brightness, creates the top label and starts a 250 ms timer. |
| `read_light()` | Runs in a dedicated low-priority Zephyr thread. It checks sensor readiness, fetches the APDS9960 clear channel, stores successful readings atomically and sleeps 400 ms between attempts. Waiting on the interrupt cannot stall the display queue. |
| `refresh_light(timer)` | Exchanges the latest sample for −1. Zero is a valid dark reading. A missing sample leaves the screen unchanged for up to two seconds. Once stale, the label shows “Light --” and daytime mode resumes. A brightness change must succeed before the filter changes. |
| `warm_color()` | Preserves red, halves green and divides blue by eight for the night filter. The parent screen applies the filter to later redraws too. |

Two successive valid readings below 5 select 8% brightness. One reading of 5 or above restores 20%. Tune `NIGHT_BELOW`, `NIGHT_PERCENT` and `DAY_PERCENT` together. The build checks that the night percentage is positive and lower than the day percentage, which cannot exceed 100. The sensor reports raw counts, so calibrate with readings from the actual enclosure.

## Rebuild and verify a change

Run from an initialized west workspace with ZMK, Zephyr, the pinned Prospector module and the ARM toolchain available. Set `REPO` to the absolute path of this checkout. Use a separate build directory for each target. This example builds the dongle and both halves.

```sh
west build -s zmk/app -d build/dongle -b seeeduino_xiao_ble -- \
  -DZMK_CONFIG="$REPO/config" -DZMK_EXTRA_MODULES="$REPO" \
  -DSHIELD="sofle_dongle prospector_adapter"

for side in left right
do
  west build -s zmk/app -d "build/$side" -b nice_nano_v2 -- \
    -DZMK_CONFIG="$REPO/config" -DZMK_EXTRA_MODULES="$REPO" \
    -DSHIELD="sofle_$side" -DCONFIG_ZMK_SPLIT=y \
    -DCONFIG_ZMK_SPLIT_ROLE_CENTRAL=n -DCONFIG_ZMK_SLEEP=y \
    -DCONFIG_ZMK_IDLE_SLEEP_TIMEOUT=3600000
done
```

- Inspect each build's `zephyr/.config` for the effective role, sleep timeout and driver selection. Check `zephyr/zephyr.dts` for the resolved keymap, sensor order and transform.
- Find generated C copies under the build's `modules` directory. When changing a dependency pin, compare them with the new upstream sources and review every patch. Rebuild all five matrix entries in fresh directories.
- Compare `zephyr/zmk.uf2` with a known build using the same dependency revisions and toolchain. A byte-for-byte match is useful for source cleanup. For intentional behavior changes, run the [hardware checks](README.md#check-reconnection-and-display) and test sleep, USB routing and the light threshold separately.
