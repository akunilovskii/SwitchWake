[CmdletBinding()]
param([switch]$Versioned)

$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$output = Join-Path $root 'build'
$application = Join-Path $output 'SwitchWake.exe'
if ($Versioned) { $application = Join-Path $output 'SwitchWake-0.3.0.exe' }
[Reflection.Assembly]::Load([IO.File]::ReadAllBytes($application)) | Out-Null
foreach ($invalid in @('', '00:00:00:00:00:00', 'FFFFFFFFFFFF', '11:22-33:44:55:66', '0011223344', '00AA11BB22GG')) {
    try {
        [WakePatch]::Parse($invalid) | Out-Null
        throw "Accepted invalid address $invalid"
    } catch [FormatException] {}
}
$peers = [WakePatch]::Remembered([byte[]]([WakePatch]::Parse('A8:19:32:44:56:78') + [WakePatch]::Parse('10-af-00-ff-12-93')))
if (($peers -join ',') -ne 'A8:19:32:44:56:78,10:AF:00:FF:12:93') { throw 'Incorrect address order' }
foreach ($size in @(0, 5, 7, 25, 30)) {
    try {
        [WakePatch]::Remembered([byte[]]::new($size)) | Out-Null
        throw "Accepted invalid record length $size"
    } catch [FormatException] {}
}
$assembly = [WakePatch].Assembly
foreach ($item in @('template','module','check')) {
    $stream = $assembly.GetManifestResourceStream($item)
    try {
        $reader = [IO.BinaryReader]::new($stream)
        $data = $reader.ReadBytes($stream.Length)
        $expected = if ($item -eq 'template') { [WakePatch]::TemplateHash } elseif ($item -eq 'check') { '1acab467c40b4eb8eea0c9a9ada88b2a059d098b01e235e51845c905845c9f65' } else { [WakePatch]::ModuleHash }
        if ([WakePatch]::Digest($data) -ne $expected) { throw $item }
        if ($item -eq 'template') { $template = $data }
    } finally { $stream.Dispose() }
}
$encoded = [WakePatch]::Encode($template, [WakePatch]::Parse('A81932445678'))
if ([WakePatch]::Digest($encoded) -ne '5ec5fe720d4c50488680f860e31a30a985648aba1641e15b53a7b3959d2397cc') { throw 'Unexpected IPS' }
Write-Output 'Address validation, import, resources and IPS passed.'

$ini = [Text.Encoding]::UTF8.GetBytes("[ble]" + [Environment]::NewLine + "enable=false" + [Environment]::NewLine + "log=true")
$once = [WakePatch]::Configure($ini)
$twice = [WakePatch]::Configure($once)
if ([WakePatch]::Digest($once) -ne [WakePatch]::Digest($twice)) { throw 'Configuration drift' }
if (![Text.Encoding]::UTF8.GetString($once).Contains('log=true')) { throw 'Lost BLE option' }
if (![WakePatch]::Supported([WakePatch]::BuildId.PadRight(64,'0')) -or [WakePatch]::Supported('F'.PadRight(64,'0'))) { throw 'Bad build check' }
