param([switch]$Versioned)
$ErrorActionPreference = 'Stop'
$app = if ($Versioned) { 'SwitchWake-0.4.10.exe' } else { 'SwitchWake.exe' }
[Reflection.Assembly]::Load([IO.File]::ReadAllBytes((Join-Path $PSScriptRoot "build\$app"))) | Out-Null
Add-Type -Path (Join-Path $PSScriptRoot 'FakeDbi.cs')
# Exercise the compiled finder on loopback only, without touching any LAN devices.
$finder = [WakePatch].Assembly.GetType('DbiDiscovery', $true)
$peers = $finder.GetMethod('LocalPeers', [Reflection.BindingFlags]'NonPublic,Static')
foreach ($row in @(
    @('192.168.1.12','255.255.255.0',253),
    @('10.2.3.14','255.0.0.0',253),
    @('172.31.255.13','255.255.255.252',1),
    @('172.32.1.8','255.255.255.0',0),
    @('127.0.0.1','255.0.0.0',0),
    @('192.168.1.9','255.255.255.254',0)
)) {
    $hosts = @($peers.Invoke($null, @([Net.IPAddress]::Parse($row[0]),[Net.IPAddress]::Parse($row[1]))) | ForEach-Object { $_.ToString() })
    if ($hosts.Count -ne $row[2] -or $hosts -contains $row[0] -or $hosts -match '\.(0|255)$') { throw "Wrong LAN range for $($row[0])" }
    if ($row[2] -eq 1 -and $hosts[0] -ne '172.31.255.14') { throw 'Wrong subnet boundary' }
}
$probe = $finder.GetMethod('HasGreeting', [Reflection.BindingFlags]'NonPublic,Static')
$listener = [Net.Sockets.TcpListener]::new([Net.IPAddress]::Loopback,0)
$listener.Start()
try {
    foreach ($reply in @('220 FTP','220-Welcome','221 bye','2200','HTTP','timeout','cancel')) {
        $cancel = [Threading.CancellationTokenSource]::new()
        $task = $probe.Invoke($null,@($listener.LocalEndpoint,$cancel.Token))
        $client = $listener.AcceptTcpClient()
        try {
            if ($reply -eq 'cancel') { $cancel.Cancel() }
            elseif ($reply -ne 'timeout') {
                $bytes = [Text.Encoding]::ASCII.GetBytes($reply)
                $stream = $client.GetStream()
                $stream.Write($bytes,0,2)
                $stream.Write($bytes,2,$bytes.Length-2)
            }
            if (!$task.Wait(2500) -or $task.Result -ne ($reply -match '^220[ -]')) { throw "Unexpected response to $reply" }
            if ($client.Available -ne 0) { throw 'Discovery sent a command' }
        } finally { $client.Dispose(); $cancel.Dispose() }
    }
} finally { $listener.Stop() }
Write-Output 'LAN bounds, FTP greeting, timeout, cancellation and no-login tests passed.'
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
