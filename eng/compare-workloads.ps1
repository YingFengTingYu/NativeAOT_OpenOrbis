#requires -Version 7.3
# Compare eng/test-sdk.ps1 outputs from two distinct build directories.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Isolated,
    [Parameter(Mandatory)][string]$Installed,
    [Parameter(Mandatory)][string]$Out
)
$ErrorActionPreference = 'Stop'

function Get-ModuleId([string]$File) {
    $stream = [IO.File]::OpenRead($File)
    try {
        $pe = [System.Reflection.PortableExecutable.PEReader]::new($stream)
        try {
            $metadata = [System.Reflection.Metadata.PEReaderExtensions]::GetMetadataReader($pe)
            return $metadata.GetGuid($metadata.GetModuleDefinition().Mvid)
        } finally { $pe.Dispose() }
    } finally { $stream.Dispose() }
}

function Read-Build([string]$Root, [string]$Name) {
    $run = Get-Content -LiteralPath "$Root/logs/$Name/result.json" -Raw | ConvertFrom-Json
    $obj = "$Root/$Name/obj/Release/net11.0-openorbis"
    $elf = "$obj/openorbis/app.elf"
    $hash = (Get-FileHash -LiteralPath $elf).Hash.ToLowerInvariant()
    $self = (Get-FileHash -LiteralPath "$obj/openorbis/eboot.bin").Hash.ToLowerInvariant()
    $audit = Get-Content -LiteralPath "$Root/logs/$Name/audit.log"
    if (!$run.passed -or $run.guestExitCode -ne 0 -or $run.unexpectedCritical -or $run.timedOut -or
        $run.imageSha256 -cne $self -or !($audit -cmatch "^RAW sha256=$hash ") -or
        !($audit -cmatch "^SELF sha256=$self ") -or !($audit -cmatch '^PASS OpenOrbis ELF')) {
        throw "Unverified result for $Name in $Root"
    }
    return @{
        mvid = Get-ModuleId "$obj/$Name.dll"
        bytes = [Convert]::ToHexString([IO.File]::ReadAllBytes($elf))
        sha256 = $hash
        run = $run
    }
}

$names = @(Get-ChildItem -LiteralPath "$Installed/logs" -Directory | Sort-Object Name | ForEach-Object Name)
$baseline = @(Get-ChildItem -LiteralPath "$Isolated/logs" -Directory | ForEach-Object Name)
if (!$names.Count -or !$baseline.Count -or (Compare-Object $names $baseline -CaseSensitive)) {
    throw 'The two test suites must contain the same nonempty set of probes.'
}
$rows = foreach ($name in $names) {
    $a = Read-Build $Isolated $name
    $b = Read-Build $Installed $name
    $offset = $null
    if ($a.bytes -cne $b.bytes) {
        # Roslyn's deterministic MVID can differ when the project directory changes.
        # Both values come from PE metadata. Only that exact field may differ, once.
        $before = [Convert]::ToHexString($a.mvid.ToByteArray())
        $after = [Convert]::ToHexString($b.mvid.ToByteArray())
        $position = $a.bytes.IndexOf($before, [StringComparison]::Ordinal)
        if ($position -lt 0 -or $position % 2 -or
            $a.bytes.Remove($position, 32).Insert($position, $after) -cne $b.bytes) {
            throw "ELF differences outside the application MVID in $name"
        }
        $offset = [int]($position / 2)
    }
    [ordered]@{
        probe = $name
        guest = $b.run.guestExitCode
        host = $b.run.hostExitHex
        passed = $b.run.passed
        installedSelf = $b.run.imageSha256
        isolatedRawElf = $a.sha256
        installedRawElf = $b.sha256
        soleDifferenceMvidOffset = $offset
        isolatedMvid = $a.mvid
        installedMvid = $b.mvid
    }
}
$rows | ConvertTo-Json -AsArray | Set-Content -LiteralPath $Out -Encoding utf8NoBOM
Write-Host "Compared $($names.Count) audited ELF pairs with no differences outside the application MVID."
