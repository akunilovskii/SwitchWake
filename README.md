# SwitchWake 0.4.9

[Русская инструкция](README.ru.md) · [AI installation guide in Russian](INSTALL-WITH-AI.md) · [Build from source](BUILDING.md)

**Experimental.** The Windows wizard installs a separate sysmodule for waking an original-generation Nintendo Switch with a BLE controller. SwitchWake 0.4.9 woke one console three times in a row with an 8BitDo Ultimate 2 Wireless in BLE mode, Horizon 20.1.0 and stock MissionControl 0.16.2. Other controllers and simultaneous BLE connections still need testing.

Back up the card first and make sure you can access it through a reader or Hekate if the console fails to start.

[Download SwitchWake 0.4.9 for Windows](https://github.com/akunilovskii/SwitchWake/releases/download/v0.4.9/SwitchWake.exe) · [Release notes and SHA-256](https://github.com/akunilovskii/SwitchWake/releases/tag/v0.4.9)

Run the single executable on Windows. You only need FTP during setup if you choose Wi-Fi. The console can wake without a background FTP server. No Python installation is required.

## Requirements

- Atmosphère with working stock [MissionControl](https://github.com/ndeadly/MissionControl). SwitchWake relies on its forwarded BLE events. The installer leaves the MissionControl module, settings and patches intact. A separate IPS modifies the running Bluetooth driver in memory.
- Bluetooth build `532B667232B3992A0A3D007AA85E4944C4138D15`, known from Horizon 20.1.0. There is no wake profile for 23.x yet. An incompatible or missing stock patch blocks installation.
- A controller that advertises with a stable public BLE address and accepts connections on power-up. A USB receiver alone cannot wake the console.
- If you used a version before 0.4, restore stock MissionControl and remove the earlier wake files using that version's instructions first.

## Setup

1. Start the DBI FTP server on the Switch. Enter its IP and port in the **0.4.9** wizard and click **Connect via FTP**. Use the same trusted network on both devices. Anonymous IPv4 FTP is unencrypted and must expose the SD root. After a successful connection, the wizard saves only the IP and port in `SwitchWake.ftp.txt` beside the executable. It fills in the address on startup without connecting automatically. Alternatively, choose the SD drive in a card reader.
2. Click **Continue**. The module checks the running Bluetooth build at boot. For an optional check over FTP, open **Diagnostics** in the sidebar. Close it at any time between transfers to return to setup without reading a result.
3. Choose an address saved on the SD card. If the list is empty, click **How to find the address**. On Android, [nRF Connect for Mobile](https://www.nordicsemi.com/Products/Development-tools/nRF-Connect-for-mobile) scans for nearby Bluetooth Low Energy devices. Tap Scan, turn on the controller in Bluetooth mode and enter its public address. A stable address alone cannot confirm its type. Review both addresses, confirm your backup and install. Keep the connection open until **Files verified** appears. If verification fails, check or restore the files before booting.
4. Stop FTP, exit DBI and reboot into Atmosphère. With a reader, eject the SD safely and put it back in the powered-off console first. Leave Bluetooth enabled, the controller off and pairing closed. Wait three minutes, put the console to sleep and wait for the dock light to go out. Turn the controller on in BLE mode with HOME. Test twice.

## Checking the module

File verification does not confirm hardware wake. Reconnect to view the last recorded status from `sdmc:/config/SwitchWake/status.txt`, which may be from a previous boot. A status of `ready` confirms client selection and power event subscription only.

Startup begins after 30 seconds. The module retries radio initialization every five seconds for up to two minutes. See `sdmc:/config/SwitchWake/startup.log` for each attempt, IPC result and Bluetooth state or busy connection count.

SwitchWake selects the last confirmed GATT client from the current Bluetooth startup. It skips arming while a BLE connection is active. It checks Bluetooth as sleep starts and retries a rejected request at the final sleep stage.

After resume, `sdmc:/config/SwitchWake/sleep.log` records the last cycle. A connect value of 0x0 means the driver accepted the request. A connection entry records a callback for the selected controller. The cycle number resets on reboot. Both logs are overwritten.

During sleep and for about four seconds after resume, MissionControl temporarily routes BLE events to SwitchWake. This can delay or interrupt other BLE activity. Keep your address and SD files private when reporting errors.

## Saved addresses

Both FTP and the card reader look for these files on the Switch SD card. One address fills the field automatically. Multiple addresses appear in the list. Use **Import file** for a backup on your PC.

- `sdmc:/config/SwitchWake/peer.bin` contains the address selected during SwitchWake installation. It is normally absent before first setup.
- `sdmc:/config/MissionControl/ble_last_device.bin` is saved by some BLE forks after a successful BLE connection with auto-connect enabled. Stock MissionControl 0.16.2 and a USB receiver do not create it.

## Recovery and updates

Before updating or if the console does not boot, use a card reader or Hekate. Disable both components by removing `sdmc:/atmosphere/contents/4200000000005357/flags/boot2.flag` and `sdmc:/atmosphere/exefs_patches/bluetooth_wake/532B667232B3992A0A3D007AA85E4944C4138D15.ips`. For full removal, also remove `sdmc:/atmosphere/contents/4200000000005357/exefs.nsp` and SwitchWake files under `sdmc:/config/SwitchWake/`. Leave MissionControl intact. Reboot.

To undo one installation, use `sdmc:/SwitchWake-backups/<timestamp>/manifest.txt`. Restore entries marked `saved` from that directory and remove entries marked `new`. This backup covers only installation files.

[GPL v2](LICENSE) · Thanks to [ndeadly](https://github.com/ndeadly/MissionControl) and [Steklorez](https://github.com/Steklorez/MissionControl).
