#requires -Version 7.3
# Add the independent file and system workload runs to collect-results.ps1 output.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Artifacts,
    [Parameter(Mandatory)][string]$Destination,
    [switch]$FileOnly
)
$ErrorActionPreference = 'Stop'
$tests = (Resolve-Path -LiteralPath "$Artifacts/tests").Path
$Destination = (Resolve-Path -LiteralPath $Destination).Path
$baseline = @(Get-Content "$Destination/summary.json" -Raw | ConvertFrom-Json | Where-Object suite -eq 'sdk')
if (!$baseline.Count) { throw 'Run collect-results.ps1 first.' }
$manifest = Get-Content "$Artifacts/kit/workload/WorkloadManifest.json" -Raw | ConvertFrom-Json
$version = $manifest.packs.'NativeAOT.OpenOrbis.Sdk'.version
$expectedPackages = Get-Content "$Destination/packages.json" -Raw | ConvertFrom-Json -AsHashtable
foreach ($file in $expectedPackages.Keys) {
    if ((Get-FileHash -LiteralPath "$Artifacts/kit/packages/$file").Hash -ne $expectedPackages[$file]) {
        throw "Kit package changed after the baseline run: $file"
    }
}

function Copy-RunRecord([string]$From, [string]$To) {
    $path = Join-Path $Destination $To
    if (Select-String -LiteralPath $From -Pattern '(?:[a-z]:[\\/]|/Users/|/home/[^0-9])') {
        throw "Review local paths before exporting $To"
    }
    [void][IO.Directory]::CreateDirectory((Split-Path -Parent $path))
    Copy-Item -LiteralPath $From -Destination $path
}

function Copy-PassedRun([string]$From, [string]$To) {
    $run = Get-Content -LiteralPath "$From/result.json" -Raw | ConvertFrom-Json
    if (!$run.passed -or $run.guestExitCode -ne 0 -or $run.timedOut -or $run.unexpectedCritical) {
        throw "Expected a clean emulator run for $To"
    }
    foreach ($file in 'result.json','guest.log') { Copy-RunRecord "$From/$file" "$To/$file" }
}

$modes = @('file-installed')
if (!$FileOnly) { $modes += 'system-installed' }
$records = foreach ($mode in $modes) {
    $root = "$tests/$mode"
    $record = Get-Content -LiteralPath "$root/installed.json" -Raw | ConvertFrom-Json
    if ($record.activated -ne $false -or !$record.workload.StartsWith("openorbis $($manifest.version)/")) {
        throw "Expected a registered workload in $mode."
    }
    & "$PSScriptRoot/compare-workloads.ps1" -Isolated "$tests/sdk" -Installed $root -Out "$tests/$mode.comparison.json"
    Copy-RunRecord "$root/installed.json" "$mode/installed.json"
    Copy-RunRecord "$tests/$mode.comparison.json" "$mode/comparison.json"
    foreach ($item in $baseline) {
        $name = $item.name
        $run = Get-Content -LiteralPath "$root/logs/$name/result.json" -Raw | ConvertFrom-Json
        $pkg = Get-Content -LiteralPath "$root/logs/$name/package.json" -Raw | ConvertFrom-Json
        $path = "$root/$name/bin/Release/net11.0-openorbis/publish/$name.pkg"
        if ($pkg.pkgSha256 -cne $run.packageSha256 -or $pkg.ebootSha256 -cne $run.imageSha256 -or
            $pkg.checks -lt 28 -or (Get-FileHash -LiteralPath $path).Hash -ne $pkg.pkgSha256) {
            throw "Executed image or package mismatch: $mode/$name"
        }
        [ordered]@{ mode=$mode; probe=$name; guest=$run.guestExitCode; host=$run.hostExitHex
            passed=$run.passed; checks=$pkg.checks; ebootSha256=$run.imageSha256; pkgSha256=$run.packageSha256 }
    }
}
$records | ConvertTo-Json -AsArray | Set-Content -LiteralPath "$Destination/installed-runs.json" -Encoding utf8NoBOM
$life = Get-Content "$tests/lifecycle/lifecycle.json" -Raw | ConvertFrom-Json
if ($life.installerSha256 -ne (Get-FileHash "$Artifacts/release/install-openorbis.ps1").Hash) { throw 'Mismatched installer.' }
Copy-RunRecord "$tests/lifecycle/lifecycle.json" 'lifecycle.json'
foreach ($asset in "NativeAOT_OpenOrbis-$version-win-x64.zip",'install-openorbis.ps1') {
    if ((Get-Content "$Artifacts/release/$asset.sha256").Split()[0] -ne (Get-FileHash "$Artifacts/release/$asset").Hash) {
        throw "Release digest mismatch: $asset"
    }
    Copy-RunRecord "$Artifacts/release/$asset.sha256" "zip/$asset.sha256"
}
foreach ($format in 'pkg','eboot') { Copy-PassedRun "$tests/package/$format" "switch/$format" }
foreach ($file in 'metadata.log','package.json') { Copy-RunRecord "$tests/package/$file" "switch/$file" }
foreach ($probe in 'hello','timed') { Copy-PassedRun "$tests/release/$probe" "zip/$probe" }
foreach ($kind in 'native','managed') { Copy-PassedRun "$tests/abi/$kind/run" "abi/$kind" }
foreach ($file in 'audit.log','package.json') {
    Copy-RunRecord "$tests/abi/managed/obj/Release/net11.0-openorbis/openorbis/$file" "abi/managed/$file"
}
Write-Host "Verified $($records.Count) additional template builds for $version."
