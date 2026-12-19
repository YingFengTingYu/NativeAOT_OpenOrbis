#requires -Version 7.3
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Out,
    [Parameter(Mandatory)][string]$Destination
)
$ErrorActionPreference = 'Stop'
$Out = (Resolve-Path -LiteralPath $Out).Path
if (Test-Path -LiteralPath $Destination) { throw 'Choose a new evidence directory.' }
$obj = "$Out/StorageProbe/obj/Release/net11.0-openorbis/openorbis"
$logs = "$Out/logs"
function Get-StorageHash([string]$File) {
    return (Get-FileHash -LiteralPath $File -Algorithm SHA256).Hash.ToLowerInvariant()
}

$cases = [ordered]@{ native = 0; unlink = 40; managed = 0 }
$files = [ordered]@{}
foreach ($case in $cases.Keys) {
    $result = Get-Content -LiteralPath "$logs/$case/result.json" -Raw | ConvertFrom-Json
    if (!$result.passed -or $result.timedOut -or $result.unexpectedCritical -or
        $result.guestExitCode -ne $cases[$case] -or $result.expectedGuestExitCode -ne $cases[$case]) {
        throw "Run did not meet the pinned expectations for $case."
    }
    $files["$case/guest.log"] = "$logs/$case/guest.log"
    $files["$case/result.json"] = "$logs/$case/result.json"
    if ($case -ne 'unlink') { $files["$case/module.log"] = "$logs/$case/module.log" }
}
$files['managed/reuse.json'] = "$logs/managed/reuse.json"
$files['managed/audit.log'] = "$obj/audit.log"
$files['managed/package.json'] = "$obj/package.json"
$files['native/module-audit.log'] = "$Out/module-audit.log"
$pkg = Get-Content -LiteralPath "$obj/package.json" -Raw | ConvertFrom-Json
$managed = Get-Content -LiteralPath "$logs/managed/result.json" -Raw | ConvertFrom-Json
$audit = Get-Content -LiteralPath "$obj/audit.log" -Raw
if ($managed.imageSha256 -cne $pkg.ebootSha256 -or $managed.packageSha256 -cne $pkg.pkgSha256 -or
    $pkg.pkgSha256 -cne (Get-StorageHash "$Out/publish/StorageProbe.pkg") -or
    !$audit.Contains("SELF sha256=$($managed.imageSha256)") -or
    !$audit.Contains('PASS OpenOrbis ELF, SELF and static Jaguar ISA checks')) {
    throw 'The ELF audit, published package and executed image do not agree.'
}
$module = Get-StorageHash "$Out/native/plugins/storage.prx"
if ($module -cne (Get-StorageHash "$logs/managed/package/uroot/plugins/storage.prx")) {
    throw 'Native and managed runs used different modules.'
}
foreach ($file in $files.Values) {
    if (Select-String -LiteralPath $file -Pattern '(?:[a-z]:[\\/]|/Users/|/home/[^0-9])') {
        throw "Local path in $file."
    }
}
foreach ($case in $cases.Keys) { [void](New-Item -ItemType Directory -Path "$Destination/$case") }
foreach ($key in $files.Keys) { Copy-Item -LiteralPath $files[$key] -Destination "$Destination/$key" }
[ordered]@{
    test = 'StorageProbe'
    module = 'plugins/storage.prx'
    nativeAndPackagedModuleSha256 = $module
    guestExitCodes = $cases
    emulator = $managed.emulator
    hardware = 'unverified'
} | ConvertTo-Json | Set-Content -LiteralPath "$Destination/summary.json" -Encoding utf8NoBOM
