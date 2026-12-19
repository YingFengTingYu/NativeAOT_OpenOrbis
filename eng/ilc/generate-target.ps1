#requires -Version 7
param([Parameter(Mandatory)][string]$Runtime,[Parameter(Mandatory)][string]$Output)
$ErrorActionPreference = 'Stop'
$tools = "$Runtime/src/coreclr/tools"
$dst = "$Output/obj/target"
New-Item -ItemType Directory -Force $dst | Out-Null
function Replace-Once([string]$Text, [string]$Anchor, [string]$Replacement) {
    if ($Text.IndexOf($Anchor) -lt 0 -or $Text.IndexOf($Anchor) -ne $Text.LastIndexOf($Anchor)) {
        throw "Expected a single compiler source anchor: $Anchor"
    }
    return $Text.Replace($Anchor, $Replacement)
}
# The code generator's FreeBSD target has the required System V x64 ELF ABI.
# OS functionality is implemented by the statically linked OpenOrbis PAL.
$helpers = Get-Content -LiteralPath "$tools/Common/CommandLineHelpers.cs" -Raw
$helpers = Replace-Once $helpers '"freebsd", "openbsd"' '"freebsd", "openorbis", "openbsd"'
$helpers = Replace-Once $helpers '"freebsd" => TargetOS.FreeBSD,' '"freebsd" or "openorbis" => TargetOS.FreeBSD,'
Set-Content -LiteralPath "$dst/CommandLineHelpers.cs" -Value $helpers -Encoding utf8NoBOM
$program = Get-Content -LiteralPath "$tools/aot/ILCompiler/Program.cs" -Raw
$marker = '            InstructionSetSupport instructionSetSupport = Helpers.ConfigureInstructionSetSupport('
$checks = Get-Content -LiteralPath "$PSScriptRoot/TargetChecks.inc" -Raw
$program = Replace-Once $program $marker ($checks + [Environment]::NewLine + $marker)
Set-Content -LiteralPath "$dst/Program.cs" -Value $program -Encoding utf8NoBOM
