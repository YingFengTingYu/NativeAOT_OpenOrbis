[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Runtime,
    [string]$Out = "$PSScriptRoot/../artifacts/system",
    [switch]$UnlinkControl,
    [string]$Toolchain = $env:OO_PS4_TOOLCHAIN
)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:OO_PS4_TOOLCHAIN = (Resolve-Path $Toolchain).Path
$lib = "$Toolchain/lib"
$native = "$PSScriptRoot/../native/system"
$common = @('--target=x86_64-ps4-elf', '-march=x86-64-v2', '-fPIC', '-O2', '-ffunction-sections',
    '-fdata-sections', '-std=c11', '-D_GNU_SOURCE', '-DNDEBUG', '-DTARGET_UNIX', '-isysroot',
    $Toolchain, '-isystem', "$Toolchain/include", "-I$Runtime/src/native", "-I$Runtime/src/native/libs/Common",
    "-I$Runtime/src/native/libs/System.Native", "-I$native", '-Wall', '-Wextra', '-Werror')
New-Item -ItemType Directory -Force $Out | Out-Null
Push-Location $Out
try {
    if ($UnlinkControl) {
        clang @common -c "$PSScriptRoot/../tests/native/unlink.c" -o unlink.o
        ld.lld -m elf_x86_64 -pie --script "$Toolchain/link.x" --eh-frame-hdr -L $lib -o unlink.elf unlink.o -lc -lkernel "$lib/crt1.o" "$lib/crti.o" "$lib/crtn.o"
        & "$Toolchain/bin/windows/create-fself.exe" "-in=unlink.elf" "-out=unlink.oelf" --eboot "eboot.bin" --paid 0x3800000000000011
        return
    }
    [void](New-Item -ItemType Directory -Force content)
    [IO.File]::WriteAllBytes((Join-Path (Get-Location) 'content/item.bin'), [byte[]](1, 2, 3, 4))
    clang @common -c "$native/io.c" -o io.o
    clang @common -c "$native/mapping.c" -o mapping.o
    clang @common -c "$PSScriptRoot/../tests/native/io.c" -o check_io.o
    clang @common -c "$native/system.c" -o system.o
    clang @common -c "$native/entropy.c" -o entropy.o
    clang @common -c "$PSScriptRoot/../tests/native/system.c" -o probe.o
    . "$PSScriptRoot/orbis-linker.ps1"
    Write-OrbisLinkerScript $Toolchain "$PWD/orbis.x"
    ld.lld -m elf_x86_64 -pie --script orbis.x --eh-frame-hdr -L $lib -o system.elf probe.o system.o entropy.o io.o mapping.o check_io.o -lSceRandom -lSceNet -lc -lkernel "$lib/crt1.o" "$lib/crti.o" "$lib/crtn.o"
    & "$Toolchain/bin/windows/create-fself.exe" "-in=system.elf" "-out=system.oelf" --eboot "eboot.bin" --paid 0x3800000000000011
}
finally {
    Pop-Location
}

