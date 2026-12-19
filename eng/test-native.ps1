#requires -Version 7.3
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Runtime,
    [string]$Icu = "$PSScriptRoot/../artifacts/icu",
    [string]$Out = "$PSScriptRoot/../artifacts/native-tests/$(Get-Date -Format yyyyMMdd-HHmmssfff)"
)
$ErrorActionPreference = 'Stop'
$Runtime = (Resolve-Path -LiteralPath $Runtime).Path
$Out = (New-Item -ItemType Directory -Force $Out).FullName
$tests = [ordered]@{
    control = 'NATIVE PASS exit=0'
    net = 'NET C PASS exit=0'
    signals = 'SIGNALS C PASS exit=0'
    globalization = 'ICU C PASS'
    generated = 'GENERATED C PASS exit=0'
    bss = 'BSS PASS exit=0'
    tls = 'TLS PASS exit=0'
    mutex = 'MUTEX recursive PASS exit=0'
    'constructors-stock' = 'CTOR sequence=0'
    constructors = 'CTOR PASS exit=0'
    vm = 'VM PASS exit=0'
    'vm-stress' = 'VM STRESS PASS exit=0'
    system = 'SYSTEM PASS exit=0'
    extra = 'EXTRA PASS exit=0'
    unlink = 'UNLINK FAIL file still exists exit=40'
}
foreach ($probe in $tests.Keys) {
    $case = "$Out/$probe"
    $expected = 0
    switch ($probe) {
        globalization { & "$PSScriptRoot/build-icu-probe.ps1" -Runtime $Runtime -Icu $Icu -Out $case }
        extra { & "$PSScriptRoot/build-system-extra-probe.ps1" -Runtime $Runtime -Out $case }
        system { & "$PSScriptRoot/build-system-probe.ps1" -Runtime $Runtime -Out $case }
        unlink {
            & "$PSScriptRoot/build-system-probe.ps1" -Runtime $Runtime -Out $case -UnlinkControl
            $expected = 40
        }
        constructors-stock {
            & "$PSScriptRoot/build-probe.ps1" -Probe constructors -Out $case -StockScript
            $expected = 51
        }
        default { & "$PSScriptRoot/build-probe.ps1" -Probe $probe -Out $case }
    }
    & "$PSScriptRoot/run-shadps4.ps1" "$case/eboot.bin" -Output "$Out/logs/$probe" -Expect $tests[$probe] -ExpectedExitCode $expected
}
Write-Host "Native results in $Out/logs (stock constructors and unlink are pinned failure controls)."
