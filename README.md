# SwitchWake

[AI-assisted installation guide (Russian)](INSTALL-WITH-AI.md)

[Русская инструкция](README.ru.md) · [Releases](https://github.com/akunilovskii/SwitchWake/releases) · [Build from source](BUILDING.md)

Wake a sleeping Nintendo Switch with a compatible Bluetooth LE controller. The Windows wizard works offline and includes a small Homebrew Menu app that checks your console's Bluetooth build.

This guide covers the 0.3 wizard. If you downloaded 0.1.0, follow [its own setup guide](https://github.com/akunilovskii/SwitchWake/blob/v0.1.0/README.md).

## Compatibility

You need an original-generation Switch with Atmosphère, Homebrew Menu and a working [MissionControl installation](https://github.com/ndeadly/MissionControl). SwitchWake replaces its module with a modified build of [Steklorez's fork](https://github.com/Steklorez/MissionControl/tree/152dd872986a048cc9fc2c7eb03ca34a897958e6). Controller support may differ.

The app checks the running Bluetooth module. There is one wake profile for build `532B667232B3992A0A3D007AA85E4944C4138D15`, known from Horizon 20.1.0. The checker recognizes the 23.x Bluetooth build and verifies its stock MissionControl patch independently of the 20.1.0 files. **Horizon 23.6.0 has no supported wake profile yet.** Stock MissionControl includes patches for multiple versions, so a matching file on the SD card cannot identify the running build.

The original method worked on a docked Switch with an 8BitDo Ultimate 2 Wireless. The wizard and console checks still need hardware testing. Choose one controller that advertises over BLE with a stable public address and accepts connections from the Switch. A USB receiver, random addresses and Bluetooth Classic alone cannot wake the console with this method. In-game support is separate.

No specific MissionControl release is required. The wizard checks the installed IPS32 file for overlap with the wake patch. If it is missing or overlaps, the wizard tells you before installation, backs up any existing file and installs the bundled companion. It leaves other builds alone. A layout check cannot guarantee every controller feature works.

## Wi-Fi setup with DBI

1. Back up your SD card on your PC. Connect both devices to the same trusted network. Start the FTP server in DBI on the Switch. Enter the IP and port shown in DBI and click **Connect via FTP**. This check is read-only.
2. If prompted, click **Send checker**. After a system update, use **Send checker again** even if a result exists. Wait for the transfer to finish. Stop FTP, exit DBI, run SwitchWake Check from Homebrew Menu, wait for Saved and press +. Restart FTP in DBI and click **Read result**. Reconnect if the address changed.
3. Continue, select or enter the public BLE address, check both addresses and confirm your backup. Click **Install via FTP**. The wizard backs up existing files under `sdmc:/SwitchWake-backups/`, replaces MissionControl and disables automatic BLE reconnection for play. Identical files are left alone.
4. Keep DBI open until **Files verified** appears. Stop FTP, exit DBI and reboot into Atmosphère. Follow the final screen to test waking the console.

Use anonymous IPv4 FTP with the SD root exposed. FTP is unencrypted. If activation fails, the wizard attempts to reconnect and restore the previous files. If verification fails, check or restore the files before rebooting.

## Card reader or Hekate setup

1. **SD card.** Back up the card on your PC. Open SwitchWake.exe. Select the drive containing the atmosphere folder and click **Save checker to SD**. Eject the card safely and boot the Switch. Run SwitchWake Check in Homebrew Menu, wait for Saved, press + and power off. Reconnect the card to the PC. Click **Read result** or select the drive again if its letter changed. Run the checker again after every system update.
2. **Controller.** Choose a saved MissionControl address or type one in. If unsure, turn the controller off and on twice in Bluetooth mode. Use a BLE scanner to confirm that the same address appears each time and the type is Public.
3. **Install.** Confirm your backup and check the target drive and address. Click **Install on SD**. SwitchWake saves existing files under `sdmc:/SwitchWake-backups/`, replaces the module, adds the wake patch and address, and updates the BLE settings. Automatic BLE reconnection for play is disabled. Keep the card connected.
4. **Verify.** Wait for **Files verified**. Eject the card and boot Atmosphère. Give Bluetooth a minute to start. Turn the controller off, disconnect other BLE controllers, close the pairing screen and put the console to sleep. When the dock light goes out, turn the controller on in BLE mode with HOME.

If the console stays asleep, use POWER and check whether the controller reconnected to a phone or PC. With the 8BitDo Ultimate 2 Wireless, switch back to 2.4G after waking to avoid waking the console again immediately after sleep.

## Restore before updating

Before updating Horizon or MissionControl, or if installation fails, access the card with a card reader or Hekate. Restore the files below from your PC backup or the dated directory from before your first installation. Preserve the directory structure. Remove any of these files that did not exist before installation. Restore the companion file below only if the wizard replaced it. If the wizard added it, remove that file during rollback. Keep the rest of the folder intact. Reboot.

- `sdmc:/atmosphere/contents/010000000000bd00/exefs.nsp`
- `sdmc:/config/MissionControl/missioncontrol.ini`
- `sdmc:/config/MissionControl/ble_wake_peer.bin`
- `sdmc:/atmosphere/exefs_patches/bluetooth_wake/532B667232B3992A0A3D007AA85E4944C4138D15.ips`
- `sdmc:/atmosphere/exefs_patches/bluetooth_patches/532B667232B3992A0A3D007AA85E4944C4138D15.ips` (only if changed)

SwitchWake Check writes only a build ID to `sdmc:/switch/SwitchWake.build`. [Report an unsupported build](https://github.com/akunilovskii/SwitchWake/issues) with the ID and system version. Keep your SD files, controller address and keys private.

[GPL v2](LICENSE) · Thanks to [ndeadly](https://github.com/ndeadly/MissionControl) and [Steklorez](https://github.com/Steklorez/MissionControl).
