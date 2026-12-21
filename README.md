# Sofle with a Prospector dongle

## Battery positions in v3

Flash only the XIAO BLE dongle when updating from v2. The display places the first paired half on the right and the second on the left. Percentages, bars and connection crosses move together. Keep the existing bonds. Pairing again in a different order can reverse the indicators.

To check the mapping, switch off the left half and wait for the left cross. Turn it back on and repeat on the right.

## Update from the build that showed two red crosses

If you already flashed both halves from the previous package, update **only the XIAO BLE dongle**. Leave the halves on. Double-tap the dongle reset button and copy the dongle UF2 to its bootloader drive. Wait for reboot, then try typing with each half and switching layers. Keep the existing bonds. The half firmware is unchanged.

This update starts Bluetooth before registering the split settings handler. In the previous build Bluetooth startup cleared that handler, preventing the dongle from starting its scan.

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

## Check reconnection and display

- Leave the halves on, unplug the dongle for at least 30 seconds, then reconnect it. Type with both halves and check that both battery indicators update. Repeat several times without resetting the halves.
- Start the dongle first. Turn the halves on in either order, then try both at once. Check that the display shows both connections and that holding Lower, Raise and then both changes the displayed layer.
- Turn off one half. After the disconnect timeout, only its indicator should show a cross. Keep typing on the other half. Turn the first half on and verify that both work again. Repeat for the other side.
- Check the volume and page encoders and repeat the layer test after an idle period and a PC cold boot.

## Build notes

The GitHub Actions matrix is in `build.yaml`. Local west builds need this repository in `ZMK_EXTRA_MODULES` and its `config` directory in `ZMK_CONFIG`. Use the revisions pinned in `config/west.yml` and GNU patch. The CMake module applies the patches to build-directory copies, leaving the west sources untouched.

## Why these changes are needed

- **Reconnection.** Each half retries advertising if the previous link still holds its connection object. The dongle retries a failed scan and releases any slot reserved for a failed attempt. Both retries wait 500 ms to avoid a busy loop.
- **Bluetooth discovery.** Each half has separate discovery state for keys, encoders and battery notifications. A failed key subscription triggers a fresh connection attempt. Extra transmit buffers and queue space accommodate simultaneous startup.
- **Display.** ZMK supplies the connection slot directly, so Prospector no longer tracks a second list. The widget keeps pending changes for each half until the display thread can draw them. A larger display stack and LVGL memory pool leave room for overlapping animations.
- **Encoders.** The dongle declares both remote encoder positions in the same order as the halves. The local devices stay disabled because the encoders are wired to the halves.

When upgrading ZMK or Prospector, review the patches against the new sources, rebuild all targets and rerun the hardware checks above.
