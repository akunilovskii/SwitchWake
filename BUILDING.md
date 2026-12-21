# Building SwitchWake

The Windows executable contains SwitchWake Check, a standalone SwitchWake sysmodule and a neutral IPS32 template. The app inserts the selected address into the host driver instructions and BCM4356A3 radio code. The same six bytes in display order go into the SwitchWake peer file. The host requests a background connection before sleep. The radio checks a successful LE Connection Complete event, central role, public address type and all six address bytes.

The template is specific to Bluetooth build `532B667232B3992A0A3D007AA85E4944C4138D15`. The host instruction offsets, HCD download layout, and radio handlers depend on that build. Changing the filename does not port the patch.

## Build on Windows

Install Git, Docker Desktop with Linux containers, and .NET Framework 4.8 with the 64-bit C# compiler. Run from the repository root in Windows PowerShell.

```powershell
powershell.exe -NoProfile -File .\Build.ps1
powershell.exe -NoProfile -File .\Test.ps1
```

Use -Versioned for the build and all tests to target SwitchWake-0.4.8.exe. Pass -RebuildModule to compile the module again and rerun the sleep-loop tests. The pinned Docker image supplies libnx, the compiler and Python for build-time syscall validation. The wizard and sysmodule need no Python runtime.

## Sources

The module uses the [BLE event forwarding interface](https://github.com/ndeadly/MissionControl/blob/ae377e662e4801b4c363a3fd696f23f7958c8ff1/mc_mitm/source/bluetooth_mitm/bluetooth/bluetooth_ble.cpp) in stock MissionControl. It observes BTM startup, selects the last successfully registered client and subscribes to PSC. It never registers or unregisters GATT clients. The shared client is not reserved. During the wake request MissionControl command 65005 redirects all BLE events until cleanup after resume. Concurrent BLE activity requires hardware validation. The two legacy MissionControl patches are retained as source references only.

- The toolchain digest is in `Build.ps1`. The IPS layout in `src/radio/layout.txt` lists the code image, hexadecimal NSO destination before the header adjustment, hexadecimal source offset and decimal byte count. The assembler fills the address fields with zeros. Only the configured IPS belongs on the SD card.
- The reference IPS in Build.ps1 is a verified test fixture only. The wizard cannot replace the installed MissionControl patch.

## Tests

Run Test-Card.ps1 -Check23 -CheckLegacy for local installation and conflict refusal. Test-Ftp.ps1 uses loopback, checks a no-report install, disconnect recovery and address changes. The module build runs the sleep loop with simulated events, then checks both compiled NPDM syscall masks. None of these tests runs on a console.

To add a new build, compare its Bluetooth main NSO against the supported build, verify the GATT background request path and radio download, and assemble a separate layout and template with independently verified offsets. Extend both build checks and test the emitted instructions before enabling installation. The [23.x companion](https://github.com/ndeadly/MissionControl/commit/71bbe2d4e) alone does not contain the wake logic.

For a hardware report, note the controller model and firmware, check two consecutive cycles, and confirm that a different nearby controller leaves the console asleep.
