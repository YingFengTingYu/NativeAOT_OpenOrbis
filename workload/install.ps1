#requires -Version 7.3
[CmdletBinding()]
param(
    [string]$Root = "$env:LOCALAPPDATA/NativeAOT_OpenOrbis/11.0.1-preview.3",
    [string]$ToolchainCache = "$env:LOCALAPPDATA/NativeAOT_OpenOrbis/tools",
    [string]$SourceDotnet = (Split-Path (Get-Command dotnet.exe -CommandType Application | Select-Object -First 1).Source),
    [switch]$WithEmulator
)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
if (!$IsWindows -or [Runtime.InteropServices.RuntimeInformation]::OSArchitecture -ne 'X64') {
    throw 'Install on Windows x64.'
}
$Root = [IO.Path]::GetFullPath($Root, $PWD.ProviderPath)
$SourceDotnet = (Resolve-Path -LiteralPath $SourceDotnet).Path
$feed = (Resolve-Path "$PSScriptRoot/packages").Path
$versions = Get-Content "$PSScriptRoot/eng/versions.json" -Raw | ConvertFrom-Json
$manifest = Get-Content "$PSScriptRoot/workload/WorkloadManifest.json" -Raw | ConvertFrom-Json
$checksums = Get-Content "$feed/sha256.json" -Raw | ConvertFrom-Json
$sdk = $versions.sdk
$runtime = '11.0.1'
$band = '11.0.100'
if (!(Test-Path -LiteralPath "$SourceDotnet/sdk/$sdk/dotnet.dll") -or
    !(Test-Path -LiteralPath "$SourceDotnet/shared/Microsoft.NETCore.App/$runtime/coreclr.dll")) {
    throw "Install the .NET SDK $sdk x64 first or pass its location in -SourceDotnet."
}
foreach ($item in $manifest.packs.PSObject.Properties) {
    $name = "$($item.Name).$($item.Value.version).nupkg"
    if ($checksums.$name -ne (Get-FileHash -LiteralPath "$feed/$name").Hash) { throw "Invalid local package: $name" }
}
if ((Test-Path -LiteralPath $Root) -and (Get-ChildItem -LiteralPath $Root -Force | Select-Object -First 1)) {
    throw "Select an empty directory for this isolated CLI with -Root. Existing directory: $Root"
}
& "$PSScriptRoot/eng/setup.ps1" -Root $ToolchainCache -WithEmulator:$WithEmulator
$cli = "$Root/dotnet"
New-Item -ItemType Directory -Force $cli | Out-Null
foreach ($file in 'dotnet.exe','LICENSE.txt','ThirdPartyNotices.txt') {
    Copy-Item -LiteralPath "$SourceDotnet/$file" -Destination $cli
}
foreach ($path in "sdk/$sdk","host/fxr/$runtime","templates/$runtime",'packs/NETStandard.Library.Ref/2.1.0',
    "shared/Microsoft.NETCore.App/$runtime","shared/Microsoft.AspNetCore.App/$runtime","shared/Microsoft.WindowsDesktop.App/$runtime",
    "packs/Microsoft.NETCore.App.Host.win-x64/$runtime","packs/Microsoft.NETCore.App.Ref/$runtime",
    "packs/Microsoft.AspNetCore.App.Ref/$runtime","packs/Microsoft.WindowsDesktop.App.Ref/$runtime") {
    if (Test-Path -LiteralPath "$SourceDotnet/$path") {
        New-Item -ItemType Directory -Force (Split-Path "$cli/$path") | Out-Null
        Copy-Item -LiteralPath "$SourceDotnet/$path" -Destination "$cli/$path" -Recurse
    }
}
# Reuse installed reference packs for projects targeting older frameworks
# without inheriting workload registration from the global SDK.
foreach ($family in 'Microsoft.NETCore.App.Ref','Microsoft.AspNetCore.App.Ref',
        'Microsoft.WindowsDesktop.App.Ref','Microsoft.NETCore.App.Host.win-x64') {
    if (!(Test-Path "$SourceDotnet/packs/$family")) { continue }
    [void][IO.Directory]::CreateDirectory("$cli/packs/$family")
    Get-ChildItem -LiteralPath "$SourceDotnet/packs/$family" -Directory |
        Where-Object Name -Match '^(8|10)\.0\.\d+$' |
        Copy-Item -Destination "$cli/packs/$family" -Recurse
}
$manifests = "sdk-manifests/$band"
$dest = "$cli/$manifests/nativeaot.openorbis/$($manifest.version)"
New-Item -ItemType Directory -Force $dest | Out-Null
Get-ChildItem -LiteralPath "$SourceDotnet/$manifests" -Directory -Filter 'microsoft.*' |
    Copy-Item -Destination "$cli/$manifests" -Recurse
Copy-Item "$PSScriptRoot/workload/WorkloadManifest.*" $dest
Copy-Item "$PSScriptRoot/eng/run-shadps4.ps1","$PSScriptRoot/eng/shadps4.lock.json","$PSScriptRoot/activate.ps1","$PSScriptRoot/eng/pkg-tools.ps1","$PSScriptRoot/eng/versions.json" $Root
@{
    sysroot = $env:OO_PS4_TOOLCHAIN
    llvm = (Resolve-Path "$ToolchainCache/$($versions.llvm.path)").Path
    emulator = if ($WithEmulator) { $env:SHADPS4 } else { $null }
} | ConvertTo-Json | Set-Content -LiteralPath "$Root/openorbis.json" -Encoding utf8NoBOM
. "$Root/activate.ps1"
Push-Location -LiteralPath $Root
try {
    & "$cli/dotnet.exe" workload install openorbis --skip-manifest-update --source $feed
    $pack = "$cli/packs/NativeAOT.OpenOrbis.Sdk/$($manifest.packs.'NativeAOT.OpenOrbis.Sdk'.version)"
    if (!(Test-Path "$pack/Sdk/Sdk.props")) { throw 'OpenOrbis SDK registration failed.' }
} finally { Pop-Location }
Write-Host "Activate in another PowerShell session with . '$Root/activate.ps1'"
