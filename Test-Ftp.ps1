param([switch]$Versioned)
$ErrorActionPreference = 'Stop'
$app = if ($Versioned) { 'SwitchWake-0.3.0.exe' } else { 'SwitchWake.exe' }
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
    $server.DropAfter = $module
    try { [WakePatch]::InstallFtp($info,$peer); throw 'Expected connection loss' } catch [IO.IOException] { if ($server.DropAfter) { throw } }
    if (($files[$module] -join ',') -ne '1,2,3' -or $files.ContainsKey('config/MissionControl/ble_wake_peer.bin') -or $files[$settings].Length -ne 7) { throw 'Rollback failed' }
    $backup = [WakePatch]::InstallFtp($info,$peer)
    if (($files["$backup/$module"] -join ',') -ne '1,2,3' -or ![Text.Encoding]::UTF8.GetString($files[$settings]).StartsWith('[other]')) { throw 'Backup or settings mismatch' }
    [WakePatch]::VerifyFtp($server.Endpoint,$peer)
    $info = [WakePatch]::InspectFtp($server.Endpoint)
    if ($info.Addresses[0] -ne $peer -or [WakePatch]::InstallFtp($info,$peer)) { throw 'Repeat installation failed' }
    'FTP checker, build gate, rollback, backup, install, verification and repeat passed.'
} finally { $server.Dispose() }
