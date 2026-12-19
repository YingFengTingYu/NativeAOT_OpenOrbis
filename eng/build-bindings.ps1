#requires -Version 7.3
[CmdletBinding()]
param(
    [string] $Out = "$PSScriptRoot/../artifacts/bindings",
    [string] $Toolchain = $env:OO_PS4_TOOLCHAIN,
    [string] $Generated
)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$repo = (Resolve-Path "$PSScriptRoot/..").Path
$Out = (New-Item -ItemType Directory -Force $Out).FullName
$Toolchain = (Resolve-Path -LiteralPath $Toolchain).Path
$coverage = @("$repo/bindings/First/coverage.csv")
$options = @()
if ($Generated) {
    $Generated = (Resolve-Path -LiteralPath $Generated).Path
    $options += "-p:GeneratedBindingsRoot=$Generated"
    $coverage += "$Generated/coverage.csv"
}
dotnet build "$repo/bindings/OpenOrbis.Bindings.csproj" -c Release -p:NuGetAudit=false -p:ArtifactsPath="$Out/build" -o "$Out/lib" @options
$modules = [ordered]@{}
$byName = [Collections.Generic.Dictionary[string,string]]::new([StringComparer]::Ordinal)
$entries = Import-Csv -LiteralPath $coverage
foreach ($group in ($entries | Where-Object { !$_.reason } | Group-Object module -CaseSensitive | Sort-Object Name)) {
    $module = $group.Name
    if ($module -cnotmatch '^(Sce[A-Za-z0-9_]+|kernel)$') { throw "Invalid binding module: $module" }
    $so = "$Toolchain/lib/lib$module.so"
    $symbols = @($group.Group.symbol | Sort-Object -CaseSensitive -Unique)
    foreach ($name in $symbols) {
        if ($name -cnotmatch '^[A-Za-z_][A-Za-z0-9_]*$') { throw "Invalid imported symbol: $name" }
        if (!$byName.TryAdd($name, $module)) { throw "Ambiguous import $name in $module and $($byName[$name])." }
    }
    $modules[$module] = [ordered]@{ sha256=(Get-FileHash -LiteralPath $so).Hash; symbols=$symbols }
}
if (!$modules.Count) { throw 'Empty native import map.' }
$modules | ConvertTo-Json -Depth 4 | Set-Content "$Out/modules.json" -Encoding utf8NoBOM
$csv = (($entries | Select-Object module,header,symbol,reason,
    @{n='profile';e={if ($_.profile) { $_.profile } else { 'OpenOrbis-v0.5.4' }}},headerRejection |
    ConvertTo-Csv) -join "`n") + "`n"
[IO.File]::WriteAllText("$Out/coverage.csv", $csv, [Text.UTF8Encoding]::new($false))
Write-Host "OpenOrbis.Bindings contains $($byName.Count) imports from $($modules.Count) libraries."
