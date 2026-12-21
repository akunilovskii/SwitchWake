[CmdletBinding()]
param([string]$Companion, [switch]$Check23, [switch]$CheckLegacy, [switch]$Versioned)
$ErrorActionPreference = 'Stop'
if (!$Companion) { $Companion = Join-Path $PSScriptRoot 'build\companion.ips' }
$application = Join-Path $PSScriptRoot 'build\SwitchWake.exe'
if ($Versioned) { $application = Join-Path $PSScriptRoot 'build\SwitchWake-0.4.10.exe' }
[Reflection.Assembly]::Load([IO.File]::ReadAllBytes($application)) | Out-Null
if ([WakePatch]::Digest([IO.File]::ReadAllBytes($Companion)) -ne [WakePatch]::BundledHash) { throw 'Wrong reference patch' }
$root = Join-Path $PSScriptRoot ('build\card-test-' + [guid]::NewGuid().ToString('N'))
Write-Output $root
$module = Join-Path $root 'atmosphere\contents\010000000000bd00'
$patches = Join-Path $root 'atmosphere\exefs_patches\bluetooth_patches'
$config = Join-Path $root 'config\MissionControl'
foreach ($dir in @("$module\flags",$patches,$config)) { [IO.Directory]::CreateDirectory($dir) | Out-Null }
[IO.File]::WriteAllText("$module\flags\boot2.flag", '')
[IO.File]::WriteAllText("$module\exefs.nsp", 'original')
[IO.File]::WriteAllText("$config\missioncontrol.ini", "[ble]" + [Environment]::NewLine + "enable=false" + [Environment]::NewLine + "[other]" + [Environment]::NewLine + "setting=42")
if ($Check23) {
    $path = Join-Path $patches ($([WakePatch]::Bluetooth23) + '.ips')
    $url = 'https://raw.githubusercontent.com/ndeadly/MissionControl/ae377e662e4801b4c363a3fd696f23f7958c8ff1/exefs_patches/bluetooth_patches/064521C83399E09105D9A190688BF8B8C2C7F17C.ips'
    $client = New-Object Net.WebClient
    try { $data = $client.DownloadData($url) } finally { $client.Dispose() }
    if ([WakePatch]::Digest($data) -ne '6e047055435c0f48991b50beeeaf652c748a5104ea557fd3222b44e4b414ffec') { throw 'Wrong 23.x IPS' }
    [IO.File]::WriteAllBytes($path, $data)
    if (![WakePatch]::HasCompanion23($root)) { throw 'Missing 23.x IPS' }
    if ([WakePatch]::Supported([WakePatch]::ReadBuild($root))) { throw 'Detected active build from files alone' }
}
$initialConfig = (Get-FileHash -LiteralPath "$config\missioncontrol.ini").Hash
$address = 'A81932445678'
[WakePatch]::ExportCheck($root)
[WakePatch]::ExportCheck($root)
$report = Join-Path $root 'switch\SwitchWake.build'
foreach ($id in @('', 'bad', '064521C83399E09105D9A190688BF8B8C2C7F17C'.PadRight(64,'0'))) {
    if ($id) { [IO.File]::WriteAllText($report, $id) }
    try { [WakePatch]::Install($root, $address, $true); throw 'Unsupported build accepted' } catch [IO.InvalidDataException] {}
    if ([IO.File]::ReadAllText("$module\exefs.nsp") -ne 'original' -or (Test-Path -LiteralPath "$config\ble_wake_peer.bin")) { throw 'Unexpected installation' }
}
if (![WakePatch]::IsBluetooth23([WakePatch]::ReadBuild($root))) { throw '23.x detection failed' }
$file = "$patches\$([WakePatch]::BuildId).ips"
if (![WakePatch]::NeedsCompanion($root)) { throw 'Missing patch not detected' }
[IO.File]::WriteAllBytes($file, [byte[]](73,80,83,51,50,0,0,1,196,0,0,0,4,1,69,69,79,70))
if (![WakePatch]::NeedsCompanion($root)) { throw 'Fill conflict missed' }
[IO.File]::WriteAllBytes($file, [byte[]](73,80,83,51,50,0,0,1,196,0,5,1,69,69,79,70))
try { [WakePatch]::NeedsCompanion($root); throw 'Truncated IPS accepted' } catch [IO.InvalidDataException] {}
Copy-Item -LiteralPath $Companion -Destination $file
[IO.File]::WriteAllText($report, [WakePatch]::BuildId.PadRight(64,'0'))
if ([WakePatch]::NeedsCompanion($root)) { throw 'Unexpected replacement' }
if ([WakePatch]::CardAddresses($root).Length) { throw 'Unexpected saved address' }
$backup = [WakePatch]::Install($root, $address, $false)
if (!(Test-Path -LiteralPath "$backup\manifest.txt")) { throw 'Missing manifest' }
if ([IO.File]::ReadAllText("$module\exefs.nsp") -ne 'original' -or (Get-FileHash -LiteralPath "$config\missioncontrol.ini").Hash -ne $initialConfig) { throw 'Changed MissionControl' }
if (!(Test-Path -LiteralPath "$root\atmosphere\contents\4200000000005357\flags\boot2.flag")) { throw 'Missing boot flag' }
[WakePatch]::Verify($root, $address)
if (([WakePatch]::CardAddresses($root) -join ',') -ne 'A8:19:32:44:56:78') { throw 'Missing SwitchWake peer' }
$history = "$config\ble_last_device.bin"
[IO.File]::WriteAllBytes($history,[byte[]]([WakePatch]::Parse($address) + [WakePatch]::Parse('102030405060')))
if (([WakePatch]::CardAddresses($root) -join ',') -ne 'A8:19:32:44:56:78,10:20:30:40:50:60') { throw 'Address merge failed' }
[IO.File]::WriteAllBytes($history,[byte[]](1,2))
if ([WakePatch]::CardAddresses($root).Length -ne 1) { throw 'Bad history hid SwitchWake peer' }
try { [WakePatch]::Verify($root,'A81932445679'); throw 'Wrong peer accepted' } catch [IO.InvalidDataException] {}
if ($CheckLegacy) {
    $url = 'https://raw.githubusercontent.com/ndeadly/MissionControl/41606c08cfe784ac3eb02f80800a5f92cd3496f5/exefs_patches/bluetooth_patches/532B667232B3992A0A3D007AA85E4944C4138D15.ips'
    $client = New-Object Net.WebClient
    try { $old = $client.DownloadData($url) } finally { $client.Dispose() }
    $hash = '94231a1c3025dc84b77b4796cadbd8f0fecba36da73108160131479fafb89efb'
    if ([WakePatch]::Digest($old) -ne $hash) { throw 'Unexpected test input' }
    [IO.File]::WriteAllBytes($file, $old)
    if (![WakePatch]::NeedsCompanion($root)) { throw 'Legacy overlap missed' }
    foreach ($force in @($true,$false)) {
        try { [WakePatch]::Install($root,$address,$force); throw 'Silent replacement' } catch [IO.InvalidDataException] {}
    }
    if ([WakePatch]::Digest([IO.File]::ReadAllBytes($file)) -ne $hash) { throw 'Stock patch changed' }
}
Write-Output 'Card checks, compatibility gates, backup, installation and verification passed.'
