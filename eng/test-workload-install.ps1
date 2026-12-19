#requires -Version 7.3
# Run in a new, non-elevated pwsh process. All modifications are inside a fresh test directory.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Out,
    [string]$Archive,
    [string]$ToolchainCache,
    [string]$PreviousInstaller,
    [string]$PreviousArchive,
    [string]$Installer = "$PSScriptRoot/../install-openorbis.ps1"
)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
if ($env:OPENORBIS_SDK -or $env:OO_PS4_TOOLCHAIN) { throw 'Test without activate.ps1.' }
if (Test-Path -LiteralPath $Out) { throw 'Choose a new test directory.' }
$Out = (New-Item -ItemType Directory -Path $Out).FullName
$Installer = (Resolve-Path -LiteralPath $Installer).Path
$from = Split-Path -Parent (Get-Command dotnet.exe -CommandType Application | Select-Object -First 1).Source
$root = "$Out/Program Files/dotnet"
[void][IO.Directory]::CreateDirectory($root)
foreach ($name in 'dotnet.exe','LICENSE.txt','ThirdPartyNotices.txt','sdk/11.0.101','host/fxr/11.0.1',
    'shared/Microsoft.NETCore.App/11.0.1','shared/Microsoft.AspNetCore.App/11.0.1',
    'packs/Microsoft.NETCore.App.Host.win-x64/11.0.1','packs/Microsoft.NETCore.App.Ref/11.0.1',
    'packs/Microsoft.AspNetCore.App.Ref/11.0.1') {
    [void][IO.Directory]::CreateDirectory((Split-Path -Parent "$root/$name"))
    Copy-Item -LiteralPath "$from/$name" -Destination "$root/$name" -Recurse
}
# Do not import any other workload's installation records or packs.
$manifests = 'sdk-manifests/11.0.100'
[void][IO.Directory]::CreateDirectory("$root/$manifests")
Get-ChildItem -LiteralPath "$from/$manifests" -Directory -Filter 'microsoft.*' |
    Copy-Item -Destination "$root/$manifests" -Recurse
$env:DOTNET_ROOT = $env:DOTNET_ROOT_X64 = $root
$env:DOTNET_CLI_HOME = "$Out/home"
$env:DOTNET_CLI_WORKLOAD_UPDATE_NOTIFY_DISABLE = 'true'
$env:DOTNET_GENERATE_ASPNET_CERTIFICATE = 'false'
$env:DOTNET_NOLOGO = 'true'
$env:Path = "$root;$env:Path"
$manifestInfo = Get-Content "$PSScriptRoot/../workload/WorkloadManifest.json" -Raw | ConvertFrom-Json
$pack = "$root/packs/NativeAOT.OpenOrbis.Sdk/$($manifestInfo.packs.'NativeAOT.OpenOrbis.Sdk'.version)"
$template = "$root/template-packs/nativeaot.openorbis.templates.$($manifestInfo.packs.'NativeAOT.OpenOrbis.Templates'.version).nupkg"
$manifest = "$root/$manifests/nativeaot.openorbis/$($manifestInfo.version)"
$options = @{ DotNetRoot = $root; Archive = $Archive; ToolchainCache = $ToolchainCache }
$checks = [Collections.Generic.List[string]]::new()

function Confirm-Workload([bool]$Expected) {
    $row = @(dotnet workload list | Where-Object { $_ -match '^\s*openorbis\s+' })
    if ($row.Count -ne [int]$Expected) { throw 'Unexpected registration count.' }
    if ($Expected -and ($row[0].Trim() -split '\s+')[1] -cne "$($manifestInfo.version)/11.0.100") {
        throw "Unexpected workload manifest version: $($row[0])"
    }
    foreach ($file in $pack,$template,$manifest) {
        if ((Test-Path -LiteralPath $file) -ne $Expected) { throw "Unexpected state: $file" }
    }
    if (Get-ChildItem -LiteralPath $root -Force -Filter '.openorbis-*') { throw 'Orphaned staging directory.' }
}

Confirm-Workload $false
Set-Content -LiteralPath "$Out/wrong.zip" -Value 'corrupted archive'
try {
    & $Installer -DotNetRoot $root -Archive "$Out/wrong.zip"
    throw 'Accepted a corrupt archive.'
} catch {
    if ($_ -notmatch 'SHA-256 mismatch') { throw }
}
Confirm-Workload $false
$checks.Add('Rejected corrupt ZIP before registration')
if ($PreviousInstaller) {
    if ((Get-FileHash -LiteralPath $PreviousInstaller).Hash -ne '121fd866a36a33cb606ef664be5981c0ddc710036a9351f5c483b766e9d64a89') {
        throw 'Use the published preview.2 installer.'
    }
    & $PreviousInstaller -DotNetRoot $root -Archive $PreviousArchive -ToolchainCache $ToolchainCache
    $oldPack = "$root/packs/NativeAOT.OpenOrbis.Sdk/11.0.1-preview.2"
    $oldTemplate = "$root/template-packs/nativeaot.openorbis.templates.11.0.1-preview.2.nupkg"
    $locked = [IO.File]::Open($oldTemplate, 'Open', 'Read', 'Read')
    try {
        & $Installer @options -Upgrade
        throw 'Unexpected upgrade while old template was in use.'
    } catch {
        if ($_.InvocationInfo.Line -notmatch 'Move-Item' -or $_.Exception -isnot [IO.IOException]) { throw }
    } finally { $locked.Dispose() }
    if (!(Test-Path -LiteralPath "$oldPack/ilc/ilc.exe") -or (Test-Path -LiteralPath $pack) -or
        (Get-Content "$manifest/WorkloadManifest.json" -Raw | ConvertFrom-Json).packs.'NativeAOT.OpenOrbis.Sdk'.version -ne '11.0.1-preview.2') {
        throw 'Upgrade did not restore the previous installation.'
    }
    $checks.Add('Restored previous SDK after locked template interrupted upgrade')
    & $Installer @options -Upgrade
    Confirm-Workload $true
    if ((Test-Path -LiteralPath $oldPack) -or (Test-Path -LiteralPath $oldTemplate)) {
        throw 'Upgrade left the previous release installed.'
    }
    $checks.Add('Upgraded published preview.2 and removed previous payload')
}
& $Installer @options
& $Installer @options
Confirm-Workload $true
$checks.Add('Installed twice without duplicate registration')
# Deny moves of the template while allowing its integrity check. The already
# moved SDK has to be restored to its original path by the failure handler.
$locked = [IO.File]::Open($template, 'Open', 'Read', 'Read')
try {
    & $Installer -DotNetRoot $root -Uninstall
    throw 'Unexpected uninstall while template was in use.'
} catch {
    if ($_.InvocationInfo.Line -notmatch 'Move-Item' -or $_.Exception -isnot [IO.IOException]) { throw }
} finally { $locked.Dispose() }
Confirm-Workload $true
$checks.Add('Restored SDK after locked template interrupted uninstall')
& $Installer -DotNetRoot $root -Uninstall
Confirm-Workload $false
$checks.Add('Removed owned pack, template, manifest and registration')
& $Installer @options
Confirm-Workload $true
$checks.Add('Reinstalled into a path containing spaces')
Push-Location -LiteralPath $Out
try {
    dotnet new openorbis -n CleanApp
    Set-Location CleanApp
    dotnet publish | Tee-Object -FilePath "$Out/publish.log"
    if (!(Test-Path 'bin/Release/net11.0-openorbis/publish/CleanApp.pkg') -or
        (Test-Path 'bin/Release/net11.0-openorbis/publish/eboot.bin') -or
        !(Select-String -LiteralPath "$Out/publish.log" -SimpleMatch 'PASS OpenOrbis PKG') -or
        !(Select-String -LiteralPath "$Out/publish.log" -SimpleMatch 'PASS OpenOrbis ELF, SELF and static Jaguar ISA checks')) {
        throw 'Missing PKG or failed audit.'
    }
    $checks.Add('Published clean template as a PKG with dotnet publish')
} finally { Pop-Location }
[ordered]@{
    installerSha256 = (Get-FileHash -LiteralPath $Installer).Hash.ToLowerInvariant()
    mode = 'file'
    sdk = (dotnet --version)
    checks = $checks
} | ConvertTo-Json -Depth 3 | Set-Content -LiteralPath "$Out/lifecycle.json" -Encoding utf8NoBOM
Write-Host "Workload lifecycle passed. See $Out/lifecycle.json"
