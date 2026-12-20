[CmdletBinding()]
param([Parameter(Mandatory=$true)][string]$Companion)
$ErrorActionPreference = 'Stop'
[Reflection.Assembly]::Load([IO.File]::ReadAllBytes((Join-Path $PSScriptRoot 'build\SwitchWake.exe'))) | Out-Null
if ([WakePatch]::Digest([IO.File]::ReadAllBytes($Companion)) -ne [WakePatch]::CompanionHash) { throw 'Wrong companion' }
$root = Join-Path $PSScriptRoot ('build\card-test-' + [guid]::NewGuid().ToString('N'))
Write-Output $root
$module = Join-Path $root 'atmosphere\contents\010000000000bd00'
$patches = Join-Path $root 'atmosphere\exefs_patches\bluetooth_patches'
$config = Join-Path $root 'config\MissionControl'
foreach ($dir in @("$module\flags",$patches,$config)) { [IO.Directory]::CreateDirectory($dir) | Out-Null }
[IO.File]::WriteAllText("$module\flags\boot2.flag", '')
[IO.File]::WriteAllText("$module\exefs.nsp", 'original')
[IO.File]::WriteAllText("$config\missioncontrol.ini", "[ble]" + [Environment]::NewLine + "enable=false" + [Environment]::NewLine + "[other]" + [Environment]::NewLine + "setting=42")
Copy-Item -LiteralPath $Companion -Destination "$patches\$([WakePatch]::BuildId).ips"
$address = 'A81932445678'
[WakePatch]::ExportCheck($root)
[WakePatch]::ExportCheck($root)
$report = Join-Path $root 'switch\SwitchWake.build'
foreach ($id in @('', 'bad', '064521C83399E09105D9A190688BF8B8C2C7F17C'.PadRight(64,'0'))) {
    if ($id) { [IO.File]::WriteAllText($report, $id) }
    try { [WakePatch]::Install($root, $address); throw 'Unsupported build accepted' } catch [IO.InvalidDataException] {}
    if ([IO.File]::ReadAllText("$module\exefs.nsp") -ne 'original' -or (Test-Path -LiteralPath "$config\ble_wake_peer.bin")) { throw 'Unexpected installation' }
}
[IO.File]::WriteAllText($report, [WakePatch]::BuildId.PadRight(64,'0'))
$backup = [WakePatch]::Install($root, $address)
if ([IO.File]::ReadAllText("$backup\atmosphere\contents\010000000000bd00\exefs.nsp") -ne 'original') { throw 'Bad backup' }
if (![IO.File]::ReadAllText("$config\missioncontrol.ini").Contains('setting=42')) { throw 'Lost setting' }
[WakePatch]::Verify($root, $address)
try { [WakePatch]::Verify($root,'A81932445679'); throw 'Wrong peer accepted' } catch [IO.InvalidDataException] {}
Write-Output 'Card checks, compatibility gates, backup, installation and verification passed.'
