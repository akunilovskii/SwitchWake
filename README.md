# SwitchWake

[Русская инструкция](README.ru.md) · [Download SwitchWake.exe](https://github.com/akunilovskii/SwitchWake/releases/latest/download/SwitchWake.exe)

Wake a sleeping Nintendo Switch with a third-party Bluetooth LE controller. SwitchWake creates three files for your SD card on a Windows PC. It works offline. You can keep playing through a USB receiver after the console wakes.

**Experimental. Only for the original Switch family running Horizon 20.1.0 with Atmosphère.** You need a working [MissionControl 0.16.2 installation](https://github.com/ndeadly/MissionControl/releases/tag/v0.16.2). SwitchWake replaces its module with a modified build based on [Steklorez's BLE fork](https://github.com/Steklorez/MissionControl/tree/152dd872986a048cc9fc2c7eb03ca34a897958e6). Controller support can differ from the standard release.

## Will my controller work?

The original wake method was tested on a docked Switch with an **8BitDo Ultimate 2 Wireless**. This configurable build has passed emulator tests. It still needs hardware testing. Other models are unconfirmed.

Your controller must advertise over Bluetooth Low Energy with a **stable public address** when you turn it on. It must accept a connection from the Switch. Random addresses, Bluetooth Classic alone and 2.4 GHz receivers cannot trigger this feature. Only one controller can wake the console at a time. Wake support does not add support for playing with that controller.

## Set up once

1. Check the system version on your Switch. Stop if it differs from **20.1.0**. Make sure you can access the SD card with a card reader or Hekate if the console fails to boot.
2. Back up the SD card to your PC, especially the MissionControl module and settings listed below. Keep the backup outside the SD card.
3. [Download SwitchWake.exe](https://github.com/akunilovskii/SwitchWake/releases/latest/download/SwitchWake.exe) and open it on Windows 10 or 11. No installer or Python required. The executable is unsigned.
4. Enter the controller's public BLE address. If MissionControl has already saved it, click **Load from MissionControl** and open `sdmc:/config/MissionControl/ble_last_device.bin`. Select the right address if several appear. Otherwise use a BLE scanner that shows the address type. Switch the controller off and on twice to identify it. Use the address marked **Public** in the mode you will use for waking. The app cannot tell the address type from the digits alone.
5. Click **Create files** and choose a folder on your PC. Open the new SwitchWake folder. Copy both folders inside it, `atmosphere` and `config`, to the root of the SD card. Merge folders and replace the MissionControl module. Keep the original `bluetooth_patches` folder. Remove any previous experimental wake patch for this Bluetooth build after backing it up.
6. On the SD card, open `sdmc:/config/MissionControl/missioncontrol.ini` or create it as plain text. Update the existing `[ble]` section or add it once. Keep other sections. The settings below disable automatic BLE reconnection for play.

```ini
[ble]
enable=true
sleep_connect_wake=true
auto_connect=false
log=false
```

7. Click **Check SD card** and select the root of the SD card. The check reads the three files, MissionControl's Bluetooth patch, startup flag and two required BLE options. It also checks for conflicting patches with the same filename. It cannot check your system version. Fix any reported mismatch before rebooting.
8. Safely eject the card. Boot Atmosphère and give Bluetooth about a minute to start.

## Try it

Turn the controller off, disconnect other BLE controllers and close the pairing screen. Put the Switch to sleep. Wait until the dock light goes out. Turn the controller on in BLE mode, usually with HOME. Watch the screen or dock light. The controller may not vibrate.

With the 8BitDo Ultimate 2 Wireless, switch back to 2.4G after waking. Leaving BLE active can wake the console again as soon as you put it to sleep. If nothing happens, press POWER and check the address and SD files. A controller that reconnects to a phone or PC may stop advertising.

To change controllers, create and copy the files again, then reboot. Keep the address file and patch together. **Share the app, not your generated files.** The generated patch and address file contain your controller address. The feature only works from sleep.

## Undo or update

Before updating Horizon or MissionControl, restore the original files. With the console off, access the SD card using a card reader or Hekate. Restore these two files from your backup. If the settings file did not exist, remove the one you created.

- `sdmc:/atmosphere/contents/010000000000bd00/exefs.nsp`
- `sdmc:/config/MissionControl/missioncontrol.ini`

Remove these two SwitchWake files or restore their previous versions if you had them. Leave MissionControl's standard patches in place. Reboot.

- `sdmc:/config/MissionControl/ble_wake_peer.bin`
- `sdmc:/atmosphere/exefs_patches/bluetooth_wake/532B667232B3992A0A3D007AA85E4944C4138D15.ips`

## Feedback and source

[Report a controller](https://github.com/akunilovskii/SwitchWake/issues) with its exact model, firmware, connection mode, and whether it woke the console twice in a row. Omit your address and SD files.

[Build from source](BUILDING.md) · [GPL v2](LICENSE) · Thanks to [ndeadly](https://github.com/ndeadly/MissionControl) and [Steklorez](https://github.com/Steklorez/MissionControl).
