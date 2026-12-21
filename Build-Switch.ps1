[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'
$src = Join-Path $PSScriptRoot 'src'
$build = Join-Path $PSScriptRoot 'build\native'
$folder = Join-Path $build 'switch\SwitchWake'
[IO.Directory]::CreateDirectory($folder) | Out-Null
$image = (Select-String -LiteralPath (Join-Path $PSScriptRoot 'Build.ps1') -Pattern 'devkitpro/devkita64').Line.Split("'")[1]
if ($image -notmatch '^devkitpro/devkita64@sha256:[a-f0-9]{64}$') { throw 'Unknown toolchain' }
$icon = Join-Path $build 'icon.jpg'
Add-Type -Path (Join-Path $src 'Artwork.cs') -ReferencedAssemblies System.Drawing
$logo = [Artwork]::Logo(256)
$tile = [Drawing.Bitmap]::new(256,256)
$g = [Drawing.Graphics]::FromImage($tile)
try {
    $g.Clear([Drawing.Color]::FromArgb(16,31,52))
    $g.DrawImageUnscaled($logo,0,0)
    $tile.Save($icon,[Drawing.Imaging.ImageFormat]::Jpeg)
    $tile.Save((Join-Path $build 'icon.png'),[Drawing.Imaging.ImageFormat]::Png)
} finally {
    $g.Dispose()
    $tile.Dispose()
    $logo.Dispose()
}
$encoded = docker run --rm --network none --read-only --tmpfs /tmp:exec --mount "type=bind,source=$src,target=/src,readonly" --mount "type=bind,source=$icon,target=/icon.jpg,readonly" $image bash /src/build-native.sh
if ($LASTEXITCODE) { throw 'Native build failed' }
$bytes = [Convert]::FromBase64String($encoded)
if ([Text.Encoding]::ASCII.GetString($bytes,16,4) -ne 'NRO0') { throw 'Not an NRO' }
$nro = Join-Path $folder 'SwitchWake.nro'
[IO.File]::WriteAllBytes($nro,$bytes)
Add-Type -AssemblyName System.IO.Compression
$zip = Join-Path $build 'SwitchWake-0.5.0.zip'
$file = [IO.File]::Open($zip,[IO.FileMode]::Create)
try {
    $archive = [IO.Compression.ZipArchive]::new($file,[IO.Compression.ZipArchiveMode]::Create)
    try {
        $entry = $archive.CreateEntry('switch/SwitchWake/SwitchWake.nro')
        $entry.LastWriteTime = [DateTimeOffset]::new(2026,12,21,0,0,0,[TimeSpan]::Zero)
        $stream = $entry.Open()
        try { $stream.Write($bytes,0,$bytes.Length) } finally { $stream.Dispose() }
    } finally { $archive.Dispose() }
} finally { $file.Dispose() }
Get-FileHash -LiteralPath $nro,$zip | Format-List Hash,Path
