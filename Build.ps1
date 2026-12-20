[CmdletBinding()]
param([switch]$RebuildModule, [switch]$Versioned)

$ErrorActionPreference = 'Stop'
$src = Join-Path $PSScriptRoot 'src'
$output = Join-Path $PSScriptRoot 'build'
$checkout = Join-Path $output 'MissionControl'
$module = Join-Path $output 'mc-wake-buildid.nsp'
$template = Join-Path $output 'wake.template'
$application = Join-Path $output 'SwitchWake.exe'
if ($Versioned) { $application = Join-Path $output 'SwitchWake-0.3.0.exe' }
$compiler = Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319\csc.exe'
$core = Join-Path $src 'WakePatch.cs'
$form = Join-Path $src 'WakeForm.cs'
$image = 'devkitpro/devkita64@sha256:1fc388c3a0d34bd2045a6dadcb1020e069d5f876a187fd705de14b4440c00282'
$setup = Join-Path $src 'Setup.cs'
$art = Join-Path $src 'Artwork.cs'
$icon = Join-Path $output 'SwitchWake.ico'
$check = Join-Path $output 'SwitchWakeCheck.nro'
Add-Type -Path @($core, $setup)
Add-Type -Path $art -ReferencedAssemblies System.Drawing
[IO.Directory]::CreateDirectory($output) | Out-Null
if ($RebuildModule -or !(Test-Path -LiteralPath $module)) {
    if (!(Test-Path -LiteralPath $checkout)) {
        git clone --no-checkout https://github.com/Steklorez/MissionControl.git $checkout
        if ($LASTEXITCODE) { throw 'MissionControl clone failed' }
        git -C $checkout checkout --detach 152dd872986a048cc9fc2c7eb03ca34a897958e6
        if ($LASTEXITCODE) { throw 'MissionControl checkout failed' }
    }
    git -C $checkout submodule update --init -- lib/Atmosphere-libs lib/libnx
    if ($LASTEXITCODE) { throw 'Submodule checkout failed' }
    $encoded = docker run --rm --network none --read-only --tmpfs /work:exec --tmpfs /vol:exec --tmpfs /tmp:exec --mount "type=bind,source=$checkout,target=/inputs,readonly" --mount "type=bind,source=$src,target=/src,readonly" $image bash /src/build-module.sh
    if ($LASTEXITCODE) { throw 'Module build failed' }
    $bytes = [Convert]::FromBase64String($encoded)
    if ([WakePatch]::Digest($bytes) -ne [WakePatch]::ModuleHash) { throw 'Unrecognized MissionControl build' }
    [IO.File]::WriteAllBytes($module, $bytes)
}
if ([WakePatch]::Digest([IO.File]::ReadAllBytes($module)) -ne [WakePatch]::ModuleHash) { throw 'Unknown module' }
$encoded = docker run --rm --network none --mount "type=bind,source=$src,target=/src,readonly" $image bash /src/radio/assemble.sh
if ($LASTEXITCODE) { throw 'Assembly failed' }
$bytes = [Convert]::FromBase64String($encoded)
if ([WakePatch]::Digest($bytes) -ne [WakePatch]::TemplateHash) { throw 'Unexpected IPS layout' }
[IO.File]::WriteAllBytes($template, $bytes)
$encoded = docker run --rm --network none --mount "type=bind,source=$src,target=/src,readonly" $image bash /src/build-check.sh
if ($LASTEXITCODE) { throw 'Check build failed' }
$bytes = [Convert]::FromBase64String($encoded)
if ([WakePatch]::Digest($bytes) -ne '1acab467c40b4eb8eea0c9a9ada88b2a059d098b01e235e51845c905845c9f65') { throw 'Unknown checker' }
[IO.File]::WriteAllBytes($check, $bytes)
$companion = Join-Path $output 'companion.ips'
if (!(Test-Path -LiteralPath $companion)) {
    $url = 'https://raw.githubusercontent.com/ndeadly/MissionControl/ae377e662e4801b4c363a3fd696f23f7958c8ff1/exefs_patches/bluetooth_patches/532B667232B3992A0A3D007AA85E4944C4138D15.ips'
    $client = New-Object Net.WebClient
    try { $data = $client.DownloadData($url) } finally { $client.Dispose() }
    if ([WakePatch]::Digest($data) -ne [WakePatch]::BundledHash) { throw 'Wrong bundled patch' }
    [IO.File]::WriteAllBytes($companion, $data)
}
if ([WakePatch]::Digest([IO.File]::ReadAllBytes($companion)) -ne [WakePatch]::BundledHash) { throw 'Bad bundled patch' }
[Artwork]::WriteIcon($icon)
& $compiler /nologo /codepage:65001 /target:winexe /optimize+ /platform:anycpu /warnaserror+ "/out:$application" "/resource:$template,template" "/resource:$module,module" "/resource:$check,check" "/resource:$companion,companion" "/win32icon:$icon" $core $form $art $setup (Join-Path $src 'DbiFtp.cs') (Join-Path $src 'FtpSetup.cs')
if ($LASTEXITCODE) { throw 'Compilation failed' }
Get-FileHash -LiteralPath $application
