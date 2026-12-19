#requires -Version 7.3
# PkgTool 0.2.231 is supplied by OpenOrbis. Limit this integration to homebrew
# built by this SDK. Do not install a separate .NET Core 3 runtime.
function Get-OpenOrbisPkgTool([string]$Toolchain) {
    $lock = Get-Content -LiteralPath "$PSScriptRoot/versions.json" -Raw | ConvertFrom-Json
    if (!$Toolchain -and (Test-Path -LiteralPath "$PSScriptRoot/openorbis.json")) {
        $Toolchain = (Get-Content -LiteralPath "$PSScriptRoot/openorbis.json" -Raw | ConvertFrom-Json).sysroot
    }
    if (!$Toolchain) {
        $dotnet = Split-Path -Parent (Get-Command dotnet.exe -CommandType Application | Select-Object -First 1).Source
        $manifest = "$dotnet/sdk-manifests/11.0.100/nativeaot.openorbis/11.0.1/WorkloadManifest.json"
        if (!(Test-Path -LiteralPath $manifest)) { throw 'Install the OpenOrbis workload or pass -Toolchain for PKG input.' }
        $version = (Get-Content -LiteralPath $manifest -Raw | ConvertFrom-Json).packs.'NativeAOT.OpenOrbis.Sdk'.version
        $Toolchain = "$dotnet/packs/NativeAOT.OpenOrbis.Sdk/$version/tools/$($lock.openorbis.path)"
    }
    $bin = Join-Path $Toolchain 'bin/windows'
    foreach ($file in 'PkgTool.Core.dll','PkgTool.Core.runtimeconfig.json','LibOrbisPkg.Core.dll','create-gp4.exe') {
        $hash = $lock.openorbis.files."bin/windows/$file"
        if (!$hash -or !(Test-Path -LiteralPath "$bin/$file" -PathType Leaf) -or
            (Get-FileHash -LiteralPath "$bin/$file").Hash -ne $hash) {
            throw "Missing or modified OpenOrbis packaging tool: $file"
        }
    }
    return (Resolve-Path -LiteralPath "$bin/PkgTool.Core.dll").Path
}

function Invoke-OpenOrbisPkgTool([string]$Tool, [string[]]$Arguments) {
    # This version sometimes prints "Error" with exit code zero.
    $PSNativeCommandUseErrorActionPreference = $false
    $outputLines = @(dotnet --fx-version 11.0.1 $Tool @Arguments 2>&1 | ForEach-Object ToString)
    if ($LASTEXITCODE -or ($outputLines -match '^\s*(Error:|Exception:|\[FAIL|\[ERROR)')) {
        throw "PkgTool $($Arguments[0]) failed ($LASTEXITCODE): $($outputLines -join ' ')"
    }
    return $outputLines
}

function Confirm-OpenOrbisPackage([string]$Tool, [string]$Package) {
    $result = @(Invoke-OpenOrbisPkgTool $Tool @('pkg_validate', $Package))
    $checks = @($result -match '^\[OK\]')
    if (($result -match '^\s*\[(?!OK\])') -or !($checks -match 'PARAM_SFO digest') -or
        !($checks -match 'ICON0_PNG digest') -or !($checks -match 'PFS Image Digest') -or
        !($checks -match 'Body Digest') -or !($checks -match 'PKG Header Signature')) {
        throw "OpenOrbis PKG validation failed: $($result -join ' ')"
    }
    return $checks.Count
}

function Expand-OpenOrbisPackage([string]$Tool, [string]$Package, [string]$Destination) {
    # The SDL emulator takes a directory entry point. Use only a new location
    # and the actual archive, never a sibling eboot from a previous publish.
    if (Test-Path -LiteralPath $Destination) { throw "Choose a new extraction directory: $Destination" }
    $checks = Confirm-OpenOrbisPackage $Tool $Package
    $entries = @(Invoke-OpenOrbisPkgTool $Tool @('pkg_listentries',$Package))
    [void][IO.Directory]::CreateDirectory($Destination)
    $null = Invoke-OpenOrbisPkgTool $Tool @('pkg_extract',$Package,$Destination)
    $app = "$Destination/uroot"
    if (!(Test-Path -LiteralPath "$app/eboot.bin" -PathType Leaf)) { throw 'PKG contains no eboot.bin.' }
    [void][IO.Directory]::CreateDirectory("$app/sce_sys")
    # pkg_extract unpacks the application filesystem. Shell metadata is in
    # the PKG entry table. PkgTool takes an entry index, not an entry ID.
    foreach ($name in 'PARAM_SFO','ICON0_PNG') {
        $rows = @($entries -cmatch "\s$name\s*$")
        if ($rows.Count -ne 1 -or $rows[0] -notmatch '^\s*\S+\s+\S+\s+\S+\s+(\d+)\s+') {
            throw "Missing or ambiguous PKG entry $name"
        }
        $path = "$app/sce_sys/" + $name.ToLowerInvariant().Replace('_','.')
        $null = Invoke-OpenOrbisPkgTool $Tool @('pkg_extractentry',$Package,$Matches[1],$path)
        if (!(Test-Path -LiteralPath $path -PathType Leaf)) { throw "PkgTool did not extract $name" }
    }
    Write-Host "PASS OpenOrbis PKG ($checks checks), extracted eboot.bin and shell metadata"
    return $app
}
