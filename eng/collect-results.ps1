#requires -Version 7.3
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Artifacts,
    [Parameter(Mandatory)][string]$Destination
)
$ErrorActionPreference = 'Stop'
$Artifacts = (Resolve-Path -LiteralPath $Artifacts).Path
if (Test-Path $Destination) { throw 'Choose a new evidence directory.' }
$Destination = (New-Item -ItemType Directory $Destination).FullName
$summary = @()
foreach ($suite in 'native','sdk') {
    $logs = "$Artifacts/tests/$suite/logs"
    $expected = if ($suite -eq 'native') { 15 } else { 19 }
    $cases = @(Get-ChildItem -LiteralPath $logs -Directory | Sort-Object Name)
    if ($cases.Count -ne $expected) { throw "Incomplete suite $suite, expected $expected, got $($cases.Count)." }
    foreach ($case in $cases) {
        $name = $case.Name
        $src = $case.FullName
        $result = Get-Content -LiteralPath "$src/result.json" -Raw | ConvertFrom-Json
        if (!$result.passed -or $result.timedOut -or $result.guestExitCode -ne $result.expectedGuestExitCode) {
            throw "Failed assertion in $suite/$name"
        }
        $target = (New-Item -ItemType Directory "$Destination/$suite/$name").FullName
        $files = @('guest.log','result.json')
        if ($suite -eq 'sdk') {
            $files += 'audit.log','bindings.json','package.json'
            $pkg = Get-Content -LiteralPath "$src/package.json" -Raw | ConvertFrom-Json
            if (!$result.packageSha256 -or $pkg.pkgSha256 -cne $result.packageSha256 -or
                $pkg.ebootSha256 -cne $result.imageSha256) {
                throw "The published package and executed image disagree for $name."
            }
            $audit = Get-Content -LiteralPath "$src/audit.log" -Raw
            if (!$audit.Contains("SELF sha256=$($result.imageSha256)") -or
                !$audit.Contains('PASS OpenOrbis ELF, SELF and static Jaguar ISA checks')) {
                throw "Audit and executed image disagree for $name."
            }
        }
        foreach ($file in $files) {
            if (Select-String -LiteralPath "$src/$file" -Pattern '(?:[a-z]:[\\/]|/Users/|/home/[^0-9])') {
                throw "Review local paths in $suite/$name/$file before exporting."
            }
            Copy-Item -LiteralPath "$src/$file" -Destination $target
        }
        $summary += [ordered]@{
            suite=$suite; name=$name; expectedGuest=$result.expectedGuestExitCode
            guest=$result.guestExitCode; host=$result.hostExitHex; unexpectedCritical=$result.unexpectedCritical
            imageSha256=$result.imageSha256; packageSha256=$result.packageSha256
        }
    }
}
Copy-Item "$Artifacts/tests/rejections/result.json" "$Destination/rejections.json"
Copy-Item "$Artifacts/tests/abi/result.log" "$Destination/abi.log"
Copy-Item "$Artifacts/tests/binding-checks/selftest.json" "$Destination/import-selftest.json"
Copy-Item "$Artifacts/kit/packages/sha256.json" "$Destination/packages.json"
$summary | ConvertTo-Json | Set-Content "$Destination/summary.json" -Encoding utf8NoBOM
# Only name calls reached on the checked success path of each dedicated probe.
# A linked symbol alone cannot establish that it was called.
$calls = [ordered]@{
    BindingsProbe = @('sceAudioOutClose','sceAudioOutGetLastOutputTime','sceAudioOutInit','sceAudioOutOpen',
        'sceAudioOutOutput','scePadClose','scePadInit','scePadOpen','scePadReadState','sceSystemServiceGetStatus',
        'sceSystemServiceParamGetInt','sceUserServiceGetInitialUser','sceUserServiceGetLoginUserIdList',
        'sceUserServiceInitialize','sceUserServiceTerminate','sceVideoOutClose','sceVideoOutGetResolutionStatus',
        'sceVideoOutOpen','sceVideoOutSetBufferAttribute')
    GeneratedProbe = @('sceKernelGetProcessTime','sceKernelUsleep','sceGnmDrawInitDefaultHardwareState350')
}
$runBySymbol = @{}
$placeholders = @{}
foreach ($name in $calls.Keys) {
    $trace = "$Artifacts/tests/sdk/logs/$name/user/log/shad_log.txt"
    $api = Get-Content "$Destination/sdk/$name/bindings.json" -Raw | ConvertFrom-Json -AsHashtable
    $labels = @()
    foreach ($method in $calls[$name]) {
        if ($method -cnotin @($api.Values | ForEach-Object { $_ })) { throw "$name no longer references $method" }
        $runBySymbol[$method] = $name
        $lines = @(Select-String -LiteralPath $trace -SimpleMatch "$($method): " | ForEach-Object Line)
        if ($method -eq 'sceUserServiceTerminate' -and !$lines) { throw 'Missing conditional termination evidence.' }
        if ($lines -match '\((stubbed|dummy)\)') { $placeholders[$method] = $true }
        if ($lines.Count) { $labels += $lines[0] }
    }
    if ($labels.Count) { $labels | Set-Content "$Destination/sdk/$name/calls.log" -Encoding utf8NoBOM }
}
$pack = Get-ChildItem "$Artifacts/test-cli/dotnet/packs/NativeAOT.OpenOrbis.Sdk" -Directory | Select-Object -First 1
$report = Get-Content "$($pack.FullName)/bindings/report.json" -Raw | ConvertFrom-Json
if (!$report.passed -or $report.assembly.sha256 -ne (Get-FileHash "$($pack.FullName)/bindings/OpenOrbis.Bindings.dll").Hash) {
    throw 'Installed binding assembly differs from the audit.'
}
Import-Csv "$($pack.FullName)/bindings/imports.csv" | ForEach-Object {
    $symbol = $_.symbol
    $test = $runBySymbol[$symbol]
    $status = if ($placeholders[$symbol]) { 'called-emulator-placeholder' }
              elseif ($test) { 'called' } else { 'link-only' }
    [pscustomobject]@{module=$_.module; symbol=$symbol; source=$_.header; link=$_.linkVerified
        simulator=$status; test=$test; hardware='unverified'}
} | Export-Csv "$Destination/binding-status.csv" -Encoding utf8NoBOM
Write-Host "Exported $($summary.Count) runs to $Destination."
