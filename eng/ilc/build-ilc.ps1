#requires -Version 7
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Runtime,
    [Parameter(Mandatory)][string]$Output,
    [ValidateRange(1,64)][int]$Jobs = 4
)
$ErrorActionPreference = 'Stop'
$Runtime = (Resolve-Path -LiteralPath $Runtime).Path
$Output = [IO.Path]::GetFullPath($Output, $PWD.ProviderPath)
$versions = Get-Content -Raw -LiteralPath "$PSScriptRoot/ilc.lock.json" | ConvertFrom-Json
$revision = git -C $Runtime rev-parse HEAD
if ($LASTEXITCODE -or $revision -ne $versions.runtimeCommit) {
    throw "Expected dotnet/runtime $($versions.runtimeCommit) at $Runtime, saw '$revision'."
}
git -C $Runtime diff --quiet HEAD -- src/coreclr/tools src/coreclr/jit src/tools/illink/src/ILLink.Shared
if ($LASTEXITCODE) { throw 'Use an unmodified runtime checkout for ILC and the cross JIT.' }
$cache = Join-Path $Output 'packages'
New-Item -ItemType Directory -Force $cache | Out-Null
function Get-PinnedPackage($Package) {
    $id = $Package.id.ToLowerInvariant()
    $name = "$id.$($Package.version).nupkg"
    $path = Join-Path $cache $name
    if (!(Test-Path -LiteralPath $path)) {
        $nugetRoot = $env:NUGET_PACKAGES ?? (Join-Path $HOME '.nuget/packages')
        $local = Join-Path $nugetRoot "$id/$($Package.version)/$name"
        if (Test-Path -LiteralPath $local) {
            Copy-Item -LiteralPath $local -Destination $path
        } else {
            $url = "https://api.nuget.org/v3-flatcontainer/$id/$($Package.version)/$name"
            curl.exe --fail --location --retry 3 --silent --show-error --output "$path.part" $url
            if ($LASTEXITCODE) { throw "Download failed: $url" }
            Move-Item -LiteralPath "$path.part" -Destination $path -Force
        }
    }
    if ((Get-FileHash -LiteralPath $path).Hash -ne $Package.sha256) {
        throw "SHA-256 mismatch: $path"
    }
    return $path
}
Push-Location -LiteralPath $Output
try {
    $sdk = dotnet --version
    if ($LASTEXITCODE -or $sdk -ne $versions.sdk) {
        throw "Expected .NET SDK $($versions.sdk), got '$sdk'."
    }
    [void](Get-PinnedPackage $versions.commandLine)
    $framework = Get-PinnedPackage $versions.framework

    # Cross-target only the managed DLLs. Never stage the Linux toolchain's
    # bootstrapper, archives or dynamic libraries in the linker's search path.
    $pack = "$Output/pack"
    New-Item -ItemType Directory -Force $pack | Out-Null
    tar.exe -xf $framework -C $pack 'runtimes/linux-x64/lib/net11.0/*.dll' 'Microsoft.NETCore.App.versions.txt' 'LICENSE.TXT' 'THIRD-PARTY-NOTICES.TXT'
    if ($LASTEXITCODE) { throw 'Failed to extract managed framework DLLs.' }
    $info = Get-Content -LiteralPath "$pack/Microsoft.NETCore.App.versions.txt"
    if ($info[0] -ne $versions.framework.dotnetCommit -or $info[1] -ne $versions.framework.version) {
        throw 'Unexpected managed framework version.'
    }

    & "$PSScriptRoot/../framework/build-private.ps1" -Runtime $Runtime -Output "$Output/private" -Destination "$pack/runtimes/linux-x64/native" -LibraryDestination "$pack/runtimes/linux-x64/lib/net11.0" -Jobs $Jobs
    & "$PSScriptRoot/build-host-jit.ps1" -Runtime $Runtime -Output $Output -Jobs $Jobs
    & "$PSScriptRoot/generate-target.ps1" -Runtime $Runtime -Output $Output
    $project = "$Runtime/src/coreclr/tools/aot/ILCompiler/ILCompiler.csproj"
    $options = @(
        "-p:DirectoryBuildPropsPath=$PSScriptRoot/HostILC.props"
        "-p:DirectoryBuildTargetsPath=$PSScriptRoot/HostILC.targets"
        "-p:RuntimeSource=$Runtime"
        "-p:RuntimeCommit=$revision"
        "-p:HostRoot=$Output"
        "-p:RestorePackagesPath=$Output/obj/packages"
        "-p:SystemCommandLineVersion=$($versions.commandLine.version)"
        '-p:IsTrimmable=false'
        '-p:NuGetAudit=false'
    )
    dotnet build $project -c Release -m:$Jobs --source $cache @options
    if ($LASTEXITCODE) { throw 'Failed to build the Windows ILC host.' }
    $tools = "$Output/bin/ilc"
    $compiler = & "$tools/ilc.exe" --version
    if ($LASTEXITCODE -or !$compiler.EndsWith("+$revision")) {
        throw "Unexpected compiler version '$compiler'."
    }
    Write-Host "ILC $compiler"
    Get-FileHash -LiteralPath "$tools/ilc.dll","$tools/clrjit_unix_x64_x64.dll","$tools/jitinterface_x64.dll"
} finally {
    Pop-Location
}
