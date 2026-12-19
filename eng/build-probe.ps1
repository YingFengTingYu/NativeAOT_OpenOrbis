#requires -Version 7.3
[CmdletBinding()]
param(
    [ValidateSet('control','generated','bss','mutex','tls','constructors','vm','vm-stress','net','signals')]
    [string]$Probe = 'control',
    [string]$Out = "$PSScriptRoot/../artifacts/$Probe",
    [string]$Toolchain = $env:OO_PS4_TOOLCHAIN,
    [switch]$StockScript
)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:OO_PS4_TOOLCHAIN = $Toolchain = (Resolve-Path $Toolchain).Path
$lib = "$Toolchain/lib"
$Out = (New-Item -ItemType Directory -Force $Out).FullName
$root = "$PSScriptRoot/.."
$flags = @('--target=x86_64-ps4-elf', '-march=x86-64-v2', '-fPIC', '-O2', '-Wall', '-Wextra',
           '-isysroot', $Toolchain, '-isystem', "$Toolchain/include", "-I$root/native")
$link = "$Toolchain/link.x"
if ($Probe -in 'bss','constructors','tls' -and !$StockScript) {
    . "$PSScriptRoot/orbis-linker.ps1"
    $link = "$Out/orbis.x"
    Write-OrbisLinkerScript $Toolchain $link
}
$objects = @("$Out/$Probe.o")
if ($Probe -eq 'tls') { $flags += '-fdata-sections' }
if ($Probe -in 'tls', 'constructors') {
    clang++ @flags -std=c++17 -fno-exceptions -nostdinc++ -isystem "$Toolchain/include/c++/v1" -c "$root/tests/native/$Probe.cpp" -o $objects[0]
} else {
    clang @flags -std=c11 -c "$root/tests/native/$Probe.c" -o $objects[0]
    if ($Probe -like 'vm*') {
        clang @flags -std=c11 -c "$root/native/orbis_vm.c" -o "$Out/backing.o"
        $objects += "$Out/backing.o"
    }
}
$modules = @()
if ($Probe -eq 'generated') { $modules += '-lSceGnmDriver' }
if ($Probe -eq 'net') { $modules += '-lSceNet' }
ld.lld -m elf_x86_64 -pie --script $link --eh-frame-hdr -L $lib "-Map=$Out/$Probe.map" -o "$Out/$Probe.elf" @objects @modules -lc -lkernel "$lib/crt1.o" "$lib/crti.o" "$lib/crtn.o"
Push-Location $Out
try {
    & "$Toolchain/bin/windows/create-fself.exe" "-in=$Probe.elf" "-out=$Probe.oelf" --eboot "./eboot.bin" --paid 0x3800000000000011
    llvm-readelf -h -l -d "$Probe.elf" | Set-Content "readelf.txt"
} finally { Pop-Location }
