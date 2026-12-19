#requires -Version 7.3
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Out,
    [Parameter(Mandatory)][string]$Destination
)
$ErrorActionPreference = 'Stop'
$Out = (Resolve-Path -LiteralPath $Out).Path
if (Test-Path -LiteralPath $Destination) { throw 'Choose a fresh evidence directory.' }

$files = [ordered]@{}
$cases = [ordered]@{ raw = 41; pal = 0; mount = 0; LockProbe = 0; DriveProbe = 0; QuotaProbe = 0 }
foreach ($name in $cases.Keys) {
    $logs = "$Out/logs/$name"
    $result = Get-Content -LiteralPath "$logs/result.json" -Raw | ConvertFrom-Json
    if (!$result.passed -or $result.timedOut -or $result.unexpectedCritical -or
        $result.guestExitCode -ne $cases[$name] -or $result.expectedGuestExitCode -ne $cases[$name]) {
        throw "Unexpected emulator result for $name."
    }
    $files["$name/result.json"] = "$logs/result.json"
    $files["$name/guest.log"] = "$logs/guest.log"
    if ($name -eq 'raw') { $files["$name/stubs.log"] = "$logs/stubs.log" }
    if ($name.EndsWith('Probe')) {
        $audit = Get-Content -LiteralPath "$logs/audit.log" -Raw
        $package = Get-Content -LiteralPath "$logs/package.json" -Raw | ConvertFrom-Json
        if (!$audit.Contains("SELF sha256=$($result.imageSha256)") -or
            !$audit.Contains('PASS OpenOrbis ELF, SELF and static Jaguar ISA checks') -or
            $result.packageSha256 -cne $package.pkgSha256 -or $result.imageSha256 -cne $package.ebootSha256 -or
            $result.packageSha256 -ne (Get-FileHash -LiteralPath "$Out/$name/publish/$name.pkg").Hash) {
            throw "Inconsistent published and executed package for $name."
        }
        $files["$name/audit.log"] = "$logs/audit.log"
        $files["$name/package.json"] = "$logs/package.json"
        $files["$name/bindings.json"] = "$Out/$name/obj/Release/net11.0-openorbis/openorbis/bindings.json"
    } elseif ($result.imageSha256 -ne (Get-FileHash -LiteralPath "$Out/$name/eboot.bin").Hash) {
        throw "Unexpected control executable for $name."
    }
}
foreach ($file in $files.Values) {
    if (Select-String -LiteralPath $file -Pattern '(?:[a-z]:[\\/]|/Users/|/home/[^0-9])') {
        throw "Review local paths in $file before exporting."
    }
}
foreach ($name in $cases.Keys) { [void](New-Item -ItemType Directory -Path "$Destination/$name") }
foreach ($key in $files.Keys) { Copy-Item -LiteralPath $files[$key] -Destination "$Destination/$key" }
