[CmdletBinding()]
param(
    [Parameter(Mandatory=$true)][string]$Card,
    [ValidateSet('Inspect','ExportCheck','Install','Verify')][string]$Action = 'Inspect',
    [string]$Address,
    [string]$Application,
    [switch]$InstallCompanion
)

$ErrorActionPreference = 'Stop'
if (!$Application) { $Application = Join-Path $PSScriptRoot 'build\SwitchWake.exe' }
$root = (Get-Item -LiteralPath $Card).FullName
$exe = (Get-Item -LiteralPath $Application).FullName
if ('WakePatch' -as [type]) { throw 'Run each action in a fresh Windows PowerShell process.' }
[Reflection.Assembly]::Load([IO.File]::ReadAllBytes($exe)) | Out-Null
if (!([WakePatch].GetMethod('NeedsCompanion'))) { throw 'Use the SwitchWake 0.2.1 wizard or a compatible source build.' }
[WakePatch]::CheckCard($root)
if ($Action -eq 'ExportCheck') {
    [WakePatch]::ExportCheck($root)
    Write-Output 'Checker verified. Run SwitchWake Check on the console before installing.'
    return
}
$id = [WakePatch]::ReadBuild($root)
$supported = [WakePatch]::Supported($id)
$needsCompanion = $null
if ($supported) {
    [WakePatch]::CheckInstallTarget($root)
    $needsCompanion = [WakePatch]::NeedsCompanion($root)
}
if ($Action -eq 'Inspect') {
    $count = 0
    $list = Join-Path $root 'config\MissionControl\ble_last_device.bin'
    if (Test-Path -LiteralPath $list -PathType Leaf) {
        if ((Get-Item -LiteralPath $list).Length -gt 24) { throw 'Invalid saved address list' }
        $count = [WakePatch]::Remembered([IO.File]::ReadAllBytes($list)).Length
    }
    [pscustomobject]@{ Card=$root; BluetoothBuild=$id; Supported=$supported; NeedsCompanion=$needsCompanion; SavedAddresses=$count } | ConvertTo-Json
    return
}
if (!$supported) { throw 'Missing or unsupported Bluetooth report. No installation attempted.' }
if (!$Address) { throw 'Specify the selected public BLE address.' }
if ($Action -eq 'Install') {
    if ($needsCompanion -ne $InstallCompanion.IsPresent) {
        throw 'Review the companion patch decision with Inspect before installing.'
    }
    $backup = [WakePatch]::Install($root, $Address, $InstallCompanion.IsPresent)
    Write-Output "Backup: $backup"
}
[WakePatch]::Verify($root, $Address)
Write-Output 'SD files verified. Hardware wake must be tested separately.'
