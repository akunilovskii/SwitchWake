# SwitchWake

[Русская инструкция](README.ru.md) · [AI installation guide in Russian](INSTALL-WITH-AI.md) · [Build from source](BUILDING.md)

**Wake your Nintendo Switch with a Bluetooth LE controller.** SwitchWake 0.5.2 finds nearby controllers and sets up wake directly on the console. It includes the same wake module as the Windows 0.4.11 installer.

SwitchWake 0.5.2 fixes a problem that could prevent the controller from waking the console again after a disconnect. An 8BitDo Ultimate 2 Wireless woke a Switch running Horizon 20.1.0 and stock MissionControl 0.16.2 twice in a row with this module. The controller vibrated both times. First-time installation and rollback were tested on a simulated SD card. Other controllers and simultaneous BLE connections still need testing.

Back up the card first and make sure you can access it through a reader or Hekate if the console fails to start.

[Switch 0.5.2 (ZIP)](https://github.com/akunilovskii/SwitchWake/releases/download/v0.5.2/SwitchWake-0.5.2.zip) · [Switch 0.5.2 (NRO)](https://github.com/akunilovskii/SwitchWake/releases/download/v0.5.2/SwitchWake.nro) · [Release notes and SHA-256](https://github.com/akunilovskii/SwitchWake/releases/tag/v0.5.2) · [Windows 0.4.11](https://github.com/akunilovskii/SwitchWake/releases/download/v0.5.2/SwitchWake.exe)

You can set up wake directly on the console without a computer, phone or background FTP service. Neither version needs a Python runtime.

## Requirements

- Atmosphère with working stock [MissionControl](https://github.com/ndeadly/MissionControl). SwitchWake relies on its forwarded BLE events. The installer leaves the MissionControl module, settings and patches intact. A separate IPS modifies the running Bluetooth driver in memory.
- Bluetooth build `532B667232B3992A0A3D007AA85E4944C4138D15`, known from Horizon 20.1.0. There is no wake profile for 23.x yet. An incompatible or missing stock patch blocks installation.
- A controller that advertises with a stable public BLE address and accepts connections on power-up. A USB receiver alone cannot wake the console.
- If you used a version before 0.4, restore stock MissionControl and remove the earlier wake files using that version's instructions first.

## On the Switch

The [Homebrew App Store submission](https://github.com/fortheusers/switch-hbas-repo/pull/1226) is under review. Until SwitchWake appears in the catalog, download it from GitHub.

Extract the [ZIP](https://github.com/akunilovskii/SwitchWake/releases/download/v0.5.2/SwitchWake-0.5.2.zip) to the SD root or save the [NRO](https://github.com/akunilovskii/SwitchWake/releases/download/v0.5.2/SwitchWake.nro) to `sdmc:/switch/SwitchWake/SwitchWake.nro`. If Kefir Hub offers **Custom Link**, paste the NRO link there instead. Open **SwitchWake** in Sphaira or Kefir Hub. Adding the app alone leaves system startup unchanged.

1. Turn off the controller. Enable Bluetooth on the console and close the pairing screen. Launch **SwitchWake**. It checks the running Bluetooth build and MissionControl. An existing Windows setup appears automatically. You can leave it as is.
2. Select **Find controller** and turn the controller on in Bluetooth mode near the console. On the 8BitDo Ultimate 2 Wireless, press HOME. Wait up to 16 seconds or select **Show results** once the controller appears.
3. Select your controller, check its address and choose **Set up wake**. Only this last step writes files. The wizard verifies the installation and shows the backup location.
4. Save your game and restart with the controller off. Wait three minutes. Press POWER to put the console to sleep, wait for the dock light to go out and turn the controller on in Bluetooth mode.

Use the D-pad or stick to move, A to select, B to go back, X to change language and + to exit. You can tap the screen and swipe through long lists.

Only public BLE addresses appear in the list. An advertised name alone does not prove compatibility. For identical controllers, turn on only the one you want to use. If no device appears, disconnect it from other devices and try again. You can also select **Enter BLE address**. See the Android instructions below.

### Update the wake module

Replacing the NRO updates only the app. Open the new version, choose **Change controller** → **Start search**, turn on your current controller in Bluetooth mode and select it again. Confirm **Set up wake**, then restart the console with the controller off.

### Manage wake

- Choose **Change controller** and then **Start search** to find another controller. Back out before confirming to keep the existing setup.
- **Disable wake** takes the Bluetooth patch and boot flag out of service. The app keeps your address so you can re-enable wake without scanning. Re-enable wake before using the Windows wizard.
- **Remove SwitchWake** moves the module, its patch and recognized settings to a backup. Do this first, reboot, then remove the app itself. Deleting the NRO alone leaves the module active.

Restart after any change.

## Setup from Windows

[Windows release notes and SHA-256](https://github.com/akunilovskii/SwitchWake/releases/tag/v0.5.2)

The Windows 0.4.11 wizard can locate the SD card when the FTP server lists virtual volumes at the root. **Find Switch** checks for an FTP greeting on port 5000 without logging in. Discovery covers private IPv4 Wi-Fi and Ethernet connections with a gateway, limited to the local subnet and the first three octets of the PC's address. Enter the address manually if discovery misses the console or DBI uses another port.

1. Start the DBI FTP server on the Switch and select **Find Switch**. A single result fills the address field. If several servers respond, choose from the list. Match the address with DBI before clicking **Connect via FTP**. Use the same trusted network on both devices. Anonymous IPv4 FTP is unencrypted and must expose the SD root. After a successful connection, the wizard saves only the IP and port in `SwitchWake.ftp.txt` beside the executable. It fills in the address on startup without connecting automatically. Alternatively, choose the SD drive in a card reader.
2. Click **Continue**. The module checks the running Bluetooth build at boot. For an optional check over FTP, open **Diagnostics** in the sidebar. Close it at any time between transfers to return to setup without reading a result.
3. Choose an address saved on the SD card. If the list is empty, click **How to find the address**. On Android, [nRF Connect for Mobile](https://www.nordicsemi.com/Products/Development-tools/nRF-Connect-for-mobile) scans for nearby Bluetooth Low Energy devices. Tap Scan, turn on the controller in Bluetooth mode and enter its public address. A stable address alone cannot confirm its type. Review both addresses, confirm your backup and install. Keep the connection open until **Files verified** appears. If verification fails, check or restore the files before booting.
4. Stop FTP, exit DBI and reboot into Atmosphère. With a reader, eject the SD safely and put it back in the powered-off console first. Leave Bluetooth enabled, the controller off and pairing closed. Wait three minutes, put the console to sleep and wait for the dock light to go out. Turn the controller on in BLE mode with HOME. Test twice.

## Checking the module

File verification does not confirm hardware wake. Reconnect to view the last recorded status from `sdmc:/config/SwitchWake/status.txt`, which may be from a previous boot. A status of `ready` confirms client selection and power event subscription only.

Startup begins after 30 seconds. The module retries radio initialization every five seconds for up to two minutes. See `sdmc:/config/SwitchWake/startup.log` for each attempt, IPC result and Bluetooth state or busy connection count.

If the status stays at `no-btm-client` or `client-lost`, restart with Bluetooth enabled and the controller off. Wait three minutes and check again.

In 0.5.2, the sleep log records the last client event and its cycle. `confirmed` means a repeat registration and `recovered` means a successful registration after loss. After `invalidated` or `release-failed`, the module waits for the same client ID to register again. `event-read` indicates a missed callback.

SwitchWake selects the last confirmed GATT client from the current Bluetooth startup. It skips arming while a BLE connection is active. It checks Bluetooth as sleep starts and retries a rejected request at the final sleep stage.

After resume, `sdmc:/config/SwitchWake/sleep.log` records the last cycle. A connect value of 0x0 means the driver accepted the request. A connection entry records a callback for the selected controller. The cycle number resets on reboot. SwitchWake also keeps the four preceding cycles in `sdmc:/config/SwitchWake/sleep-history.log`, newest first. The history survives reboot.

Starting with `sleep-loop=4`, `cancel-after-close` records the attempt to cancel a background request after the controller disconnects. A result of `0x29e71` here can mean the request was already gone. If the next cycle shows `connect=0x29e71`, the driver refused the new wake request.

In version 0.5.2 with `sleep-loop=5`, the module can retry once after wake if the first link failed to establish (`reason=0x3e`). To test this, leave the controller in BT for six seconds after HOME. The driver reports an accepted retry as `resume-connect=0x0`. Look for a subsequent `connection status=0 result=0x0` to confirm a live link.

During sleep and for about four seconds after resume, MissionControl temporarily routes BLE events to SwitchWake. This can delay or interrupt other BLE activity. Keep your address and SD files private when reporting errors.

## Saved addresses

Both FTP and the card reader look for these files on the Switch SD card. One address fills the field automatically. Multiple addresses appear in the list. Use **Import file** for a backup on your PC.

- `sdmc:/config/SwitchWake/peer.bin` contains the address selected during SwitchWake installation. It is normally absent before first setup.
- `sdmc:/config/MissionControl/ble_last_device.bin` is saved by some BLE forks after a successful BLE connection with auto-connect enabled. Stock MissionControl 0.16.2 and a USB receiver do not create it.

## Recovery and updates

Before updating or if the console does not boot, use a card reader or Hekate. Disable both components by removing `sdmc:/atmosphere/contents/4200000000005357/flags/boot2.flag` and `sdmc:/atmosphere/exefs_patches/bluetooth_wake/532B667232B3992A0A3D007AA85E4944C4138D15.ips`. For full removal, also remove `sdmc:/atmosphere/contents/4200000000005357/exefs.nsp` and SwitchWake files under `sdmc:/config/SwitchWake/`. Leave MissionControl intact. Reboot.

To undo one change, open `manifest.txt` in the backup folder shown by the installer under `sdmc:/SwitchWake-backups/`. The console app creates a folder whose name starts with `native-`. Restore files marked `saved` from that folder and remove files marked `new`. This backup covers only the files involved in that change.

[GPL v2](LICENSE) · Thanks to [ndeadly](https://github.com/ndeadly/MissionControl) and [Steklorez](https://github.com/Steklorez/MissionControl).
