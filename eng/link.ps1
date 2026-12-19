#requires -Version 7.3
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Object,
    [Parameter(Mandatory)][string]$Out,
    [string]$Runtime = "$PSScriptRoot/../artifacts/native",
    [string]$Toolchain = $env:OO_PS4_TOOLCHAIN,
    [string[]]$Native = @(),
    [string[]]$Modules = @()
)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:OO_PS4_TOOLCHAIN = (Resolve-Path -LiteralPath $Toolchain).Path
$lib = "$env:OO_PS4_TOOLCHAIN/lib"
$Out = (New-Item -Force -ItemType Directory $Out).FullName
$libs = @($Modules | ForEach-Object { "-l$_" })
. "$PSScriptRoot/orbis-linker.ps1"
Write-OrbisLinkerScript $env:OO_PS4_TOOLCHAIN "$Out/orbis.x"
ld.lld -m elf_x86_64 -pie --script "$Out/orbis.x" --eh-frame-hdr --gc-sections -z nostart-stop-gc --error-limit=0 -L $lib "-Map=$Out/app.map" -o "$Out/app.elf" $Object @Native "$Runtime/libNativeAOT.OpenOrbis.a" @libs --as-needed -lSceNet --no-as-needed -lSceRandom -lc "$lib/libclang_rt.builtins-x86_64.a" -lkernel "$lib/crt1.o" "$lib/crti.o" "$lib/crtn.o"
Push-Location -LiteralPath $Out
try {
    & "$env:OO_PS4_TOOLCHAIN/bin/windows/create-fself.exe" "-in=app.elf" "-out=app.oelf" --eboot "./eboot.bin" --paid 0x3800000000000011
} finally { Pop-Location }
