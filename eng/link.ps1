#requires -Version 7.3
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Object,
    [Parameter(Mandatory)][string]$Out,
    [string]$Runtime = "$PSScriptRoot/../artifacts/native",
    [string]$Toolchain = $env:OO_PS4_TOOLCHAIN,
    [string[]]$Native = @(),
    [switch]$UseIcu,
    [string[]]$Modules = @()
)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:OO_PS4_TOOLCHAIN = (Resolve-Path -LiteralPath $Toolchain).Path
$lib = "$env:OO_PS4_TOOLCHAIN/lib"
$Out = (New-Item -Force -ItemType Directory $Out).FullName
$libs = @($Modules | ForEach-Object { "-l$_" })
if ($UseIcu) {
    $icu = (Resolve-Path -LiteralPath "$Runtime/libGlobalization.OpenOrbis.a").Path
    # The toolchain libc++ includes a second libunwind. Keep the runtime's
    # unwinder for both managed frames and the C++ ABI. Never edit the sysroot.
    $cxx = "$Out/orbis-cxx.a"
    Copy-Item -LiteralPath "$lib/libc++.a" -Destination $cxx -Force
    llvm-ar d $cxx libunwind.cpp.o Unwind-EHABI.cpp.o Unwind-seh.cpp.o UnwindLevel1.c.o UnwindLevel1-gcc-ext.c.o Unwind-sjlj.c.o UnwindRegistersRestore.S.o UnwindRegistersSave.S.o
    $libs += @($icu, $cxx, '-lc++abi')
}
. "$PSScriptRoot/orbis-linker.ps1"
Write-OrbisLinkerScript $env:OO_PS4_TOOLCHAIN "$Out/orbis.x"
# DriveInfo and sockets can use these modules without direct application imports.
ld.lld -m elf_x86_64 -pie --script "$Out/orbis.x" --eh-frame-hdr --gc-sections -z nostart-stop-gc --error-limit=0 -L $lib "-Map=$Out/app.map" -o "$Out/app.elf" $Object @Native "$Runtime/libNativeAOT.OpenOrbis.a" @libs --as-needed -lSceNet -lSceSaveData --no-as-needed -lSceRandom -lc "$lib/libclang_rt.builtins-x86_64.a" -lkernel "$lib/crt1.o" "$lib/crti.o" "$lib/crtn.o"
Push-Location -LiteralPath $Out
try {
    & "$env:OO_PS4_TOOLCHAIN/bin/windows/create-fself.exe" "-in=app.elf" "-out=app.oelf" --eboot "./eboot.bin" --paid 0x3800000000000011
} finally { Pop-Location }
