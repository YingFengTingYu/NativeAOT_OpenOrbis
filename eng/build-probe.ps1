[CmdletBinding()]
param([string]$Out = "$PSScriptRoot/../artifacts/control",
      [string]$Toolchain = $env:OO_PS4_TOOLCHAIN)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:OO_PS4_TOOLCHAIN = (Resolve-Path $Toolchain).Path
$lib = "$Toolchain/lib"
New-Item -ItemType Directory -Force $Out | Out-Null
$source = "$PSScriptRoot/../tests/native/control.c"
clang --target=x86_64-ps4-elf -march=x86-64-v2 -fPIC -O2 -g -Wall -Wextra -std=c11 -isysroot $Toolchain -isystem "$Toolchain/include" -c $source -o "$Out/control.o"
ld.lld -m elf_x86_64 -pie --script "$Toolchain/link.x" --eh-frame-hdr -L $lib "-Map=$Out/control.map" -o "$Out/control.elf" "$Out/control.o" -lc -lkernel "$lib/crt1.o" "$lib/crti.o" "$lib/crtn.o"
Push-Location $Out
try {
    & "$env:OO_PS4_TOOLCHAIN/bin/windows/create-fself.exe" "-in=control.elf" "-out=control.oelf" --eboot "./eboot.bin" --paid 0x3800000000000011
} finally { Pop-Location }
llvm-readelf -h -l -d "$Out/control.elf" | Set-Content "$Out/readelf.txt"
