[CmdletBinding()]
param([switch]$Store)

$ErrorActionPreference = 'Stop'
$root = Join-Path $PSScriptRoot 'build\native'
$manifest = Join-Path $PSScriptRoot 'store\SwitchWake\pkgbuild.json'
$package = Get-Content -LiteralPath $manifest -Raw -Encoding UTF8 | ConvertFrom-Json
$version = $package.info.version
$target = 'switch/SwitchWake/SwitchWake.nro'
if ($package.package -ne 'SwitchWake' -or $package.info.binary -ne "/$target" -or $package.assets.Count -ne 2) { throw 'Store metadata' }
$base = "https://github.com/akunilovskii/SwitchWake/releases/download/v$version"
if ($package.assets[0].dest -ne "/$target" -or $package.assets[0].type -ne 'update' -or $package.assets[0].url -ne "$base/SwitchWake.nro") { throw 'Wrong NRO destination' }
if ($package.assets[1].type -ne 'icon' -or $package.assets[1].url -ne "$base/icon.png") { throw 'Missing store icon' }
$nro = [IO.File]::ReadAllBytes((Join-Path $root $target))
$aset = [BitConverter]::ToInt32($nro,24)
if ([Text.Encoding]::ASCII.GetString($nro,16,4) -ne 'NRO0' -or [Text.Encoding]::ASCII.GetString($nro,$aset,4) -ne 'ASET') { throw 'Invalid NRO' }
$nacp = $aset + [BitConverter]::ToUInt64($nro,$aset + 24)
if ([BitConverter]::ToUInt64($nro,$aset + 32) -ne 16384) { throw 'Invalid NACP' }
if ([Text.Encoding]::UTF8.GetString($nro,$nacp,512).Trim([char]0) -ne 'SwitchWake') { throw 'App name' }
if ([Text.Encoding]::UTF8.GetString($nro,($nacp+0x3060),16).Trim([char]0) -ne $version) { throw 'Version mismatch' }

Add-Type -AssemblyName System.Drawing
Add-Type -AssemblyName System.IO.Compression.FileSystem
$offset = $aset + [BitConverter]::ToUInt64($nro,$aset+8)
$length = [BitConverter]::ToUInt64($nro,$aset+16)
$stream = [IO.MemoryStream]::new($nro,$offset,$length,$false)
try {
    $icon = [Drawing.Image]::FromStream($stream)
    try {
        if ($icon.Width -ne 256 -or $icon.Height -ne 256 -or $icon.RawFormat.Guid -ne [Drawing.Imaging.ImageFormat]::Jpeg.Guid) { throw 'Invalid NRO icon' }
    } finally { $icon.Dispose() }
} finally { $stream.Dispose() }

$zip = [IO.Compression.ZipFile]::OpenRead((Join-Path $root "SwitchWake-$version.zip"))
try {
    if ($zip.Entries.Count -ne 1 -or $zip.Entries[0].FullName -cne $target) { throw 'Unexpected files in ZIP' }
    $stream = $zip.Entries[0].Open()
    try {
        $hash = (Get-FileHash -InputStream $stream -Algorithm SHA256).Hash
        if ($hash -ne (Get-FileHash -LiteralPath (Join-Path $root $target)).Hash) { throw 'ZIP payload mismatch' }
    } finally { $stream.Dispose() }
} finally { $zip.Dispose() }
Write-Output "Verified SwitchWake $version NRO, title, icon, store metadata and single-app ZIP. SHA-256 $hash"

if ($Store) {
    # Run the catalog's own pinned packager offline using the local release assets.
    $client = New-Object Net.WebClient
    try {
        $script = $client.DownloadData('https://raw.githubusercontent.com/fortheusers/spinarak/5c2497261d42dbac0ba64ee298a1ee6d1d7c0d0b/spinarak.py')
    } finally { $client.Dispose() }
    $stream = [IO.MemoryStream]::new($script)
    try {
        if ((Get-FileHash -InputStream $stream).Hash -ne '361B9A848FFB1DEBCE4FAD9BED91078372E363090CD3FC44BB8028C9019A4CA4') { throw 'Packager hash mismatch' }
    } finally { $stream.Dispose() }
    $image = (Select-String -LiteralPath (Join-Path $PSScriptRoot 'Build.ps1') -Pattern 'devkitpro/devkita64').Line.Split("'")[1]
    if ($image -notmatch '^devkitpro/devkita64@sha256:[a-f0-9]{64}$') { throw 'Unknown toolchain' }
    [Convert]::ToBase64String($script) | docker run --rm -i --network none --read-only --tmpfs /tmp:exec --mount "type=bind,source=$manifest,target=/recipe.json,readonly" --mount "type=bind,source=$root,target=/assets,readonly" --mount "type=bind,source=$PSScriptRoot/src/native/check-store.sh,target=/check-store.sh,readonly" $image bash /check-store.sh
    if ($LASTEXITCODE) { throw 'Store packaging check failed' }
}
