param([switch]$Versioned)
$ErrorActionPreference = 'Stop'
$app = if ($Versioned) { 'SwitchWake-0.4.6.exe' } else { 'SwitchWake.exe' }
[Reflection.Assembly]::Load([IO.File]::ReadAllBytes((Join-Path $PSScriptRoot "build\$app"))) | Out-Null
Add-Type -Path (Join-Path $PSScriptRoot 'FakeDbi.cs')
$server = [FakeDbi]::new()
try {
    $module = 'atmosphere/contents/010000000000bd00/exefs.nsp'
    $settings = 'config/MissionControl/missioncontrol.ini'
    $files = $server.Files
    $files[$module] = @(1,2,3)
    $files['atmosphere/contents/010000000000bd00/flags/boot2.flag'] = @()
    $files[$settings] = [Text.Encoding]::UTF8.GetBytes("[other]")
    $peer = 'A8:19:32:44:56:78'
    $info = [WakePatch]::InspectFtp($server.Endpoint)
    if ($info.Build -or $files.Count -ne 3) { throw 'Unexpected initial state' }
    [WakePatch]::ExportCheckFtp($info)
    if (!$files.ContainsKey('switch/SwitchWakeCheck.nro')) { throw 'Missing checker' }
    $files['switch/SwitchWake.build'] = [Text.Encoding]::ASCII.GetBytes([WakePatch]::Bluetooth23.PadRight(64,'0'))
    $info = [WakePatch]::InspectFtp($server.Endpoint)
    try { [WakePatch]::InstallFtp($info,$peer); throw 'Unsupported build accepted' } catch [IO.InvalidDataException] {}
    $files['switch/SwitchWake.build'] = [Text.Encoding]::ASCII.GetBytes([WakePatch]::BuildId.PadRight(64,'0'))
    $info = [WakePatch]::InspectFtp($server.Endpoint)
    $files.Remove('switch/SwitchWake.build') | Out-Null
    $companion = 'atmosphere/exefs_patches/bluetooth_patches/' + [WakePatch]::BuildId + '.ips'
    $files[$companion] = [IO.File]::ReadAllBytes((Join-Path $PSScriptRoot 'build\companion.ips'))
    $info = [WakePatch]::InspectFtp($server.Endpoint)
    if ($info.Build -or $info.InstallCompanion) { throw 'Expected optional build check' }
    $wake = 'atmosphere/contents/4200000000005357/exefs.nsp'
    $server.DropAfter = $wake
    try { [WakePatch]::InstallFtp($info,$peer); throw 'Expected connection loss' } catch [IO.IOException] { if ($server.DropAfter) { throw } }
    if (($files[$module] -join ',') -ne '1,2,3' -or $files.ContainsKey('config/SwitchWake/peer.bin') -or $files.ContainsKey($wake) -or $files[$settings].Length -ne 7) { throw 'Rollback failed' }
    $backup = [WakePatch]::InstallFtp($info,$peer)
    if (!$files.ContainsKey("$backup/manifest.txt") -or [WakePatch]::Digest($files[$wake]) -ne [WakePatch]::ModuleHash) { throw 'Missing module or manifest' }
    if (($files[$module] -join ',') -ne '1,2,3' -or [Text.Encoding]::UTF8.GetString($files[$settings]) -ne '[other]' -or [WakePatch]::Digest($files[$companion]) -ne [WakePatch]::BundledHash) { throw 'Changed stock installation' }
    [WakePatch]::VerifyFtp($server.Endpoint,$peer)
    $info = [WakePatch]::InspectFtp($server.Endpoint)
    if ($info.Addresses[0] -ne $peer -or [WakePatch]::InstallFtp($info,$peer)) { throw 'Repeat installation failed' }
    $second = [WakePatch]::InstallFtp($info,'A81932445679')
    if ([WakePatch]::Remembered($files["$second/config/SwitchWake/peer.bin"])[0] -ne $peer) { throw 'Missing original peer' }
    $files[$wake] = @(2,3,4)
    try { [WakePatch]::InstallFtp($info,$peer); throw 'Overwrote foreign module' } catch [IO.InvalidDataException] {}
    'FTP checker, build gate, rollback, backup, install, verification and repeat passed.'
} finally { $server.Dispose() }
