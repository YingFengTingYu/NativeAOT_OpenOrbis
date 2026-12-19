#requires -Version 7.3
param(
    [Parameter(Mandatory)][string]$Runtime,
    [string]$Toolchain = $env:OO_PS4_TOOLCHAIN,
    [string]$Out = "$PSScriptRoot/../artifacts/system-extra",
    [string]$Pal = "$PSScriptRoot/../native/system",
    [string]$Extra = $Pal
)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:OO_PS4_TOOLCHAIN = (Resolve-Path $Toolchain).Path
$lib = "$env:OO_PS4_TOOLCHAIN/lib"
$Pal = (Resolve-Path $Pal).Path
$Extra = (Resolve-Path $Extra).Path
$Runtime = (Resolve-Path $Runtime).Path
$common = @('--target=x86_64-ps4-elf', '-march=x86-64-v2', '-fPIC', '-O2', '-ffunction-sections',
    '-fdata-sections', '-std=c11', '-D_GNU_SOURCE', '-DNDEBUG', '-DTARGET_UNIX', '-isysroot',
    $Toolchain, '-isystem', "$Toolchain/include", "-I$Runtime/src/native", "-I$Runtime/src/native/libs/Common",
    "-I$Runtime/src/native/libs/System.Native", "-I$Pal", '-Wall', '-Wextra', '-Werror')
[void](New-Item -ItemType Directory -Force $Out)
Push-Location $Out
try {
    clang @common -c "$Pal/io.c" -o io.o
    clang @common -c "$Pal/mapping.c" -o mapping.o
    clang @common -c "$Pal/system.c" -o system.o
    clang @common -c "$Extra/extras.c" -o extras.o
    clang @common -c "$Extra/network.c" -o network.o
    clang @common -c "$PSScriptRoot/../tests/native/extra.c" -o probe.o
    . "$PSScriptRoot/orbis-linker.ps1"
    Write-OrbisLinkerScript $Toolchain "$PWD/orbis.x"
    ld.lld -m elf_x86_64 -pie --script orbis.x --eh-frame-hdr -L $lib -o extra.elf probe.o system.o io.o mapping.o extras.o network.o -lSceNet -lSceRandom -lc -lkernel "$lib/crt1.o" "$lib/crti.o" "$lib/crtn.o"
    & "$Toolchain/bin/windows/create-fself.exe" "-in=extra.elf" "-out=extra.oelf" --eboot "eboot.bin" --paid 0x3800000000000011
} finally { Pop-Location }
