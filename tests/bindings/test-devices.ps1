#requires -Version 7.3
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Out,
    [string]$Sdk,
    [string]$Runner = "$PSScriptRoot/../../eng/run-shadps4.ps1"
)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
if ($Sdk) { . "$Sdk/activate.ps1" }
$toolchain = (Resolve-Path -LiteralPath $env:OO_PS4_TOOLCHAIN).Path
$lib = "$toolchain/lib"
$out = (New-Item -ItemType Directory -Path $Out).FullName
$native = (New-Item -ItemType Directory -Path "$out/native").FullName
$managed = "$out/Devices"
$expected = @(
    'DEVICE keyboard disabled=1 invalid-handle=rejected',
    'DEVICE mouse disconnected=1 invalid-count=rejected',
    'DEVICE save blocks=96 invalid-request=rejected unmounted=rejected'
)

# The native control and C# consumer run under separate portable profiles.
clang --target=x86_64-ps4-elf -march=x86-64-v2 -fPIC -O2 -Wall -Wextra -Werror -std=c11 `
    -isysroot $toolchain -isystem "$toolchain/include" -I "$PSScriptRoot/../../eng/bindings/shadps4" `
    -c "$PSScriptRoot/Devices/native.c" -o "$native/devices.o"
ld.lld -m elf_x86_64 -pie --script "$toolchain/link.x" --eh-frame-hdr -L $lib `
    -o "$native/devices.elf" "$native/devices.o" -lc -lkernel -lSceUserService -lSceKeyboard `
    -lSceMouse -lSceSaveData "$lib/crt1.o" "$lib/crti.o" "$lib/crtn.o"
Push-Location $native
try {
    & "$toolchain/bin/windows/create-fself.exe" "-in=devices.elf" "-out=devices.oelf" --eboot "./eboot.bin" --paid 0x3800000000000011
    llvm-readelf -h -l -d devices.elf | Set-Content readelf.txt
} finally { Pop-Location }
& $Runner -Eboot "$native/eboot.bin" -Output "$native/run" -Expect ($expected + 'DEVICES C PASS exit=0')

dotnet new openorbis -n Devices -o $managed
Copy-Item -LiteralPath "$PSScriptRoot/Devices/Program.cs" -Destination $managed -Force
dotnet publish "$managed/Devices.csproj" -c Release -p:AllowUnsafeBlocks=true -p:OpenOrbisTitleId=BIND00001 `
    -p:TreatWarningsAsErrors=true --nologo | Tee-Object "$managed/publish.log"
$pkg = "$managed/bin/Release/net11.0-openorbis/publish/Devices.pkg"
& $Runner -Package $pkg -Output "$managed/run" -Expect ($expected + 'DEVICES C# PASS exit=0')
. "$PSScriptRoot/export-probe.ps1"
$calls = @('sceKeyboardInit','sceKeyboardOpen','sceKeyboardReadState','sceKeyboardClose','sceMouseInit',
           'sceMouseOpen','sceMouseRead','sceMouseClose','sceSaveDataInitialize3','sceSaveDataMount2',
           'sceSaveDataGetMountInfo','sceSaveDataUmount','sceSaveDataUmountWithBackup','sceSaveDataTerminate',
           'sceUserServiceInitialize','sceUserServiceGetInitialUser','sceUserServiceTerminate')
# Include DUMMY annotations from the locked source even when filtered at the default log level.
$placeholders = @('sceKeyboardInit','sceKeyboardOpen','sceKeyboardReadState','sceKeyboardClose',
                  'sceMouseOpen','sceMouseRead','sceMouseClose','sceUserServiceInitialize','sceUserServiceTerminate')
Export-BindingProbe -Native $native -Managed $managed -Target "$out/evidence" -Calls $calls `
    -Placeholders $placeholders -ErrorOnly 'sceSaveDataUmountWithBackup'
Write-Host "PASS C and C# devices under isolated shadPS4 profiles. Logs under $out"
