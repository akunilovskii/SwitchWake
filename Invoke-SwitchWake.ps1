[CmdletBinding()]
param(
    [Parameter(Mandatory=$true)][string]$Card,
    [ValidateSet('Inspect','ExportCheck','Install','Verify')][string]$Action = 'Inspect',
    [string]$Address,
    [string]$Application
)

$ErrorActionPreference = 'Stop'
if (!$Application) { $Application = Join-Path $PSScriptRoot 'build\SwitchWake.exe' }
$root = (Get-Item -LiteralPath $Card).FullName
$exe = (Get-Item -LiteralPath $Application).FullName
if ('WakePatch' -as [type]) { throw 'Run each action in a fresh Windows PowerShell process.' }
[Reflection.Assembly]::Load([IO.File]::ReadAllBytes($exe)) | Out-Null
if (!([WakePatch].GetMethod('Allowed'))) { throw 'Use the SwitchWake 0.4.0 wizard or a compatible source build.' }
[WakePatch]::CheckCard($root)
if ($Action -eq 'ExportCheck') {
    [WakePatch]::ExportCheck($root)
    Write-Output 'Checker verified. Run SwitchWake Check on the console before installing.'
    return
}
$id = [WakePatch]::ReadBuild($root)
$supported = [WakePatch]::Supported($id)
$needsCompanion = $null
if ([WakePatch]::Allowed($id)) {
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
    [pscustomobject]@{ Card=$root; BluetoothBuild=$id; Supported=$supported; CheckAtBoot=(!$id); LastStatus=[WakePatch]::CardStatus($root); NeedsCompanion=$needsCompanion; SavedAddresses=$count } | ConvertTo-Json
    return
}
if (![WakePatch]::Allowed($id) -or $needsCompanion) { throw 'Unsupported build or incompatible stock patch.' }
if (!$Address) { throw 'Specify the selected public BLE address.' }
if ($Action -eq 'Install') {
    $backup = [WakePatch]::Install($root, $Address, $false)
    Write-Output "Backup: $backup"
}
[WakePatch]::Verify($root, $Address)
Write-Output 'SD files verified. Hardware wake must be tested separately.'
