# Building SwitchWake

The Windows executable contains SwitchWake Check, a standalone SwitchWake sysmodule and a neutral IPS32 template. The app inserts the selected address into the host driver instructions and BCM4356A3 radio code. The same six bytes in display order go into the SwitchWake peer file. The host requests a background connection before sleep. The radio checks a successful LE Connection Complete event, central role, public address type and all six address bytes.

The template is specific to Bluetooth build `532B667232B3992A0A3D007AA85E4944C4138D15`. The host instruction offsets, HCD download layout, and radio handlers depend on that build. Changing the filename does not port the patch.

## Build the Switch app on Windows

Install Git and Docker Desktop with Linux containers. Use Windows PowerShell with .NET Framework 4.8 for the icon and archive. No console firmware, keys or controller address go into the build.

```powershell
powershell.exe -NoProfile -File .\Build-Switch.ps1
powershell.exe -NoProfile -File .\Test-Switch.ps1 -Store
```

The build uses the same pinned image as the Windows project. It rebuilds the boot module and neutral IPS, checks both SHA-256 hashes, runs the native tests with address and undefined-behavior sanitizers and links the resources into the NRO. The UI uses FreeType with the console's shared font. The controller and touchscreen operate the same setup flow. The Windows installer is independent.

The release files are `build/native/switch/SwitchWake/SwitchWake.nro`, `build/native/SwitchWake-0.5.1.zip` and `build/native/icon.png`. The archive contains only the NRO. The boot module, address and patch are deployed through the app after confirmation.

For a store update, check the asset URLs and version in [pkgbuild.json](store/SwitchWake/pkgbuild.json). The optional `-Store` check fetches [Spinarak](https://github.com/fortheusers/spinarak/tree/5c2497261d42dbac0ba64ee298a1ee6d1d7c0d0b) by commit, verifies its SHA-256, then packages local assets in an isolated container without network access. Check the uploaded files before submitting the metadata to [Homebrew App Store](https://hb-app.store/submit-or-request). Store updates do not touch user configuration.

The scanner reads MissionControl's forwarded scan reports and keeps only public addresses. It never pairs devices or changes the system's list of scan conditions. Scanning temporarily turns off filtering and requests that it be restored on exit. Other BLE activity can interfere. Test discovery both before first installation and with a running module, including cancellation and HOME. Use a spare SD or a verified backup for installation and removal tests. On a fresh boot, verify two wake cycles and that other controllers cannot wake the console.

## Build the Windows app

Install Git, Docker Desktop with Linux containers, and .NET Framework 4.8 with the 64-bit C# compiler. Run from the repository root in Windows PowerShell.

```powershell
powershell.exe -NoProfile -File .\Build.ps1
powershell.exe -NoProfile -File .\Test.ps1
```

Use -Versioned for the build and all tests to target SwitchWake-0.4.10.exe. Pass -RebuildModule to compile the module again and rerun the sleep-loop tests. The pinned Docker image supplies libnx, the compiler and Python for build-time syscall validation. The wizard and sysmodule need no Python runtime.

## Sources

The module uses the [BLE event forwarding interface](https://github.com/ndeadly/MissionControl/blob/ae377e662e4801b4c363a3fd696f23f7958c8ff1/mc_mitm/source/bluetooth_mitm/bluetooth/bluetooth_ble.cpp) in stock MissionControl. It observes BTM startup, selects the last successfully registered client and subscribes to PSC. It never registers or unregisters GATT clients. The shared client is not reserved. During the wake request MissionControl command 65005 redirects all BLE events until cleanup after resume. Concurrent BLE activity requires hardware validation.

- The toolchain digest is in `Build.ps1`. The IPS layout in `src/radio/layout.txt` lists the code image, hexadecimal NSO destination before the header adjustment, hexadecimal source offset and decimal byte count. The assembler fills the address fields with zeros. Only the configured IPS belongs on the SD card.
- The reference IPS in Build.ps1 is a verified test fixture only. The wizard cannot replace the installed MissionControl patch.

## How the controller wakes the console

1. [Discovery](src/native/radio.cpp) runs only while the setup app scans. If a system service has no free sessions, the app can read the Bluetooth setting through `setsys` and query active links through `btm:u`. The scanner temporarily disables filtering and restores it on exit. [Device selection](src/native/model.cpp) accepts only public BLE addresses.
2. [Installation](src/native/storage.cpp) checks the running driver build, MissionControl and patch compatibility. It stages the peer address, personalized IPS and module, then enables startup last. Updating the NRO alone leaves the boot configuration unchanged.
3. [Client selection](src/registration.h) runs during boot. SwitchWake needs a confirmed system GATT client. If the client is lost, it skips new connection requests.
4. [Sleep handling](src/wake_loop.h) checks radio state and active links. At `ReadySleep` the module redirects BLE events and requests a background connection. A failed attempt can be retried at `ReadySleepCritical`. The module acknowledges power transitions without waiting for BLE callbacks or writing to the SD card.
5. The [radio patch](src/radio/) checks the incoming connection. The module accepts connection events only for the selected client and peer. Four seconds after full resume it starts cleanup, releases its request, restores event routing and saves the sleep log. A successful connection request alone does not establish what woke the console.

### Background request cleanup

The module with `sleep-loop=4` tracks the background request separately from the physical link. A matching `status=2` can arrive without a preceding connected event. On cleanup or re-entry into sleep the module requests cancellation for the same client and address. It only sends a disconnect command for a live link with a known connection ID.

The driver's [connect and cancel guards](src/radio/bluetooth-background-20.1.0.s) both return `0x29e71`. On connect this means the driver refused to start the request. After a matching disconnect the driver may already have cleared the request. The module logs the raw `cancel-after-close` result and keeps the client registered on that refusal. Check the next cycle for `connect=0x0` and test HOME again.

On Horizon 20.1.0 an 8BitDo Ultimate 2 Wireless woke the console three times in one boot with this build. The first cycle reported a live link followed by local disconnect (`0x16`). The second and third reported only a disconnect (`0x3e`) and no vibration. Both logged `cancel-after-close=0x0`. In all three cycles the driver accepted the first request. The sleep-loop tests replay this sequence.

### Testing the link after wake

With `sleep-loop=5`, a matching disconnect with reason `0x3e` before the first live link can trigger one more connection attempt. The module waits for the full Awake acknowledgement, cancels the original request, allows 250 ms for callbacks, then checks that Bluetooth is on and idle. The retry uses the same public address and client. A new power transition or client loss cancels the scheduled attempt. The four-second cleanup deadline stays fixed.

Check `resume-connect` for the driver result and a subsequent `connection status=0 result=0x0` for a live link. Record the controller LED and vibration separately. A successful wake, an accepted request and a live connection are distinct observations. Test at least two sleeps in one boot with the controller in BT for six seconds after HOME, then switch to the 2.4 GHz receiver for gameplay.

## Tests

Run Test-Card.ps1 -Check23 -CheckLegacy for local installation and conflict refusal. Test-Ftp.ps1 uses loopback, checks a no-report install, disconnect recovery and address changes. The module build simulates both retained and automatically cleared background requests after a disconnect, checks five-cycle log rotation and validates both compiled NPDM syscall masks. None of these tests runs on a console.

To add a new build, compare its Bluetooth main NSO against the supported build, verify the GATT background request path and radio download, and assemble a separate layout and template with independently verified offsets. Extend both build checks and test the emitted instructions before enabling installation. The [23.x companion](https://github.com/ndeadly/MissionControl/commit/71bbe2d4e) alone does not contain the wake logic.

For a hardware report, note the controller model and firmware, check two consecutive cycles, and confirm that a different nearby controller leaves the console asleep.
