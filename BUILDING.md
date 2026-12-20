# Building SwitchWake

The Windows executable contains SwitchWake Check, a MissionControl module and a neutral IPS32 template. The app inserts the selected address into the host driver instructions and BCM4356A3 radio code. The same six bytes in display order go into the MissionControl wake file. The host requests a background connection before sleep. The radio checks a successful LE Connection Complete event, central role, public address type and all six address bytes.

The template is specific to Bluetooth build `532B667232B3992A0A3D007AA85E4944C4138D15`. The host instruction offsets, HCD download layout, and radio handlers depend on that build. Changing the filename does not port the patch.

## Build on Windows

Install Git, Docker Desktop with Linux containers, and .NET Framework 4.8 with the 64-bit C# compiler. Run from the repository root in Windows PowerShell.

```powershell
powershell.exe -NoProfile -File .\Build.ps1
powershell.exe -NoProfile -File .\Test.ps1
```

The first build downloads the pinned sources and toolchain. Compilation runs in disposable containers with networking disabled. Allow several minutes for libstratosphere. The executable is written to `build/SwitchWake.exe`. Use `-RebuildModule` to rebuild the cached module. The script checks the assembled template and module against the expected hashes before embedding them. The Windows compiler can produce different executable hashes across builds.

## Sources

- [MissionControl BLE fork](https://github.com/Steklorez/MissionControl/tree/152dd872986a048cc9fc2c7eb03ca34a897958e6) with the two patches in `src`, applied in release then portable order. The second patch separates the wake address from controller pairing history.
- [Atmosphere-libs](https://github.com/Atmosphere-NX/Atmosphere-libs/tree/d3083af1827cd6ca2a96feb9316eb85cd01bae1f) and [libnx](https://github.com/switchbrew/libnx/tree/dbcc1beafc6b47b5ffbeb8ba82463a7d45da40bb) from the pinned submodules.
- The toolchain digest is in `Build.ps1`. The IPS layout in `src/radio/layout.txt` lists the code image, hexadecimal NSO destination before the header adjustment, hexadecimal source offset and decimal byte count. The assembler fills the address fields with zeros. Only the configured IPS belongs on the SD card.
- The bundled fallback IPS comes from [MissionControl 0.16.2](https://github.com/ndeadly/MissionControl/releases/tag/v0.16.2). The build verifies this resource only. Installed files are checked by IPS32 write ranges, including fill records. The bundled SHA-256 is `f89c62b5a1998048e3b1df4ccc918e4a82670393b753f0bbad2796257bd3a570`.

The checker queries pm:dmnt and ldr:dmnt for Bluetooth program 010000000000000B. The module independently checks the loaded build ID before allowing wake. The saved report is a snapshot. Repeat the check after system updates and do not reuse a report from another console.

The smoke tests cover parsing, address import, configuration, build selection, template encoding and embedded resources. Test-Card.ps1 uses the bundled companion by default and creates a synthetic SD tree under build. Use -CheckLegacy to test replacement and backup of the conflicting 0.14.0 patch. Pass -Versioned to the build and both tests to target SwitchWake-0.3.0.exe while another copy is running. The optional -Check23 switch fetches the stock 23.x companion from a pinned MissionControl commit and checks its SHA-256 before testing a card without the 20.1.0 patch. The test exercises the missing, malformed and unsupported build cases, backup, installation, readback and mismatched addresses. It never targets a real SD card. Neither test runs on console.

To add a new build, compare its Bluetooth main NSO against the supported build, verify the GATT background request path and radio download, and assemble a separate layout and template with independently verified offsets. Extend both build checks and test the emitted instructions before enabling installation. The [23.x companion](https://github.com/ndeadly/MissionControl/commit/71bbe2d4e) alone does not contain the wake logic.

For a hardware report, note the controller model and firmware, check two consecutive cycles, and confirm that a different nearby controller leaves the console asleep.

Run `powershell.exe -NoProfile -File .\Test-Ftp.ps1 -Versioned` for a versioned build. Omit `-Versioned` for the default build. This test serves an in-memory SD tree on loopback and drops the connection after module activation to exercise recovery. It does not connect to a console.
