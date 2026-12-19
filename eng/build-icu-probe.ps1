#requires -Version 7.3
param(
    [Parameter(Mandatory)][string]$Runtime,
    [Parameter(Mandatory)][string]$Icu,
    [Parameter(Mandatory)][string]$Out,
    [string]$Toolchain = $env:OO_PS4_TOOLCHAIN
)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$Out = (New-Item -ItemType Directory -Force $Out).FullName
$lib = "$Toolchain/lib"
$source = "$Icu/icu/source"
$native = "$Runtime/src/native"
$flags = @('--target=x86_64-ps4-elf','-march=x86-64-v2','-fPIC','-O2','-std=c11','-D_GNU_SOURCE',
           '-DTARGET_UNIX','-DLOCAL_BUILD','-DSTATIC_ICU','-DU_PLATFORM=U_PF_BSD','-isysroot',
           $Toolchain,'-isystem',"$Toolchain/include","-I$native","-I$native/libs/Common",
           "-I$native/libs/System.Globalization.Native","-I$Icu/obj","-I$source/common","-I$source/i18n")
clang @flags -c "$PSScriptRoot/../tests/native/globalization.c" -o "$Out/probe.o"
. "$PSScriptRoot/orbis-linker.ps1"
Write-OrbisLinkerScript $Toolchain "$Out/orbis.x"
ld.lld -m elf_x86_64 -pie --script "$Out/orbis.x" --eh-frame-hdr --gc-sections --error-limit=0 -L $lib "-Map=$Out/icu.map" -o "$Out/icu.elf" "$Out/probe.o" "$Icu/libGlobalization.OpenOrbis.a" -lc++ -lc++abi -lc "$lib/libclang_rt.builtins-x86_64.a" -lkernel "$lib/crt1.o" "$lib/crti.o" "$lib/crtn.o"
Push-Location $Out
try {
    & "$Toolchain/bin/windows/create-fself.exe" "-in=icu.elf" "-out=icu.oelf" --eboot "./eboot.bin" --paid 0x3800000000000011
} finally { Pop-Location }
