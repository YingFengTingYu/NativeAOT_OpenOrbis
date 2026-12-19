#requires -Version 7.3
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Runtime,
    [string]$Sdk = $env:OPENORBIS_SDK,
    [string]$Out = "$PSScriptRoot/../../artifacts/file-services-tests/$(Get-Date -Format yyyyMMdd-HHmmssfff)"
)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
if (!$Sdk) { throw 'Pass the installed standalone SDK with -Sdk.' }
$Sdk = (Resolve-Path -LiteralPath $Sdk).Path
$Runtime = (Resolve-Path -LiteralPath $Runtime).Path
# Keep an existing activation's private CLI home when testing an SDK overlay.
if ($env:OPENORBIS_SDK -ne $Sdk) { . "$Sdk/activate.ps1" }
$tool = $env:OO_PS4_TOOLCHAIN
$lib = "$tool/lib"
$runner = "$Sdk/run-shadps4.ps1"
$root = (Resolve-Path -LiteralPath "$PSScriptRoot/../..").Path
if (Test-Path -LiteralPath $Out) { throw "Choose a fresh output directory: $Out" }
$Out = (New-Item -ItemType Directory -Path $Out).FullName
$native = "$root/native/system"
$common = @('--target=x86_64-ps4-elf', '-march=x86-64-v2', '-O2', '-fPIC', '-funwind-tables',
    '-ffunction-sections', '-fdata-sections', '-std=c11', '-D_GNU_SOURCE', '-DNDEBUG', '-DTARGET_UNIX',
    '-isysroot', $tool, '-isystem', "$tool/include", '-Wall', '-Wextra', '-Werror', "-I$Runtime/src/native",
    "-I$Runtime/src/native/libs/Common", "-I$Runtime/src/native/libs/System.Native", "-I$native")
. "$root/eng/orbis-linker.ps1"

function Build-FileControl([string]$Name, [string[]]$Sources, [string[]]$Libraries = @()) {
    $folder = (New-Item -ItemType Directory -Path "$Out/$Name").FullName
    Push-Location -LiteralPath $folder
    try {
        Write-OrbisLinkerScript $tool "$folder/orbis.x"
        $objects = @()
        foreach ($source in $Sources) {
            $object = [IO.Path]::GetFileNameWithoutExtension($source) + '.o'
            clang @common -c $source -o $object
            $objects += $object
        }
        ld.lld -m elf_x86_64 -pie --script orbis.x --gc-sections --eh-frame-hdr -L $lib -o app.elf @objects @Libraries -lc -lkernel "$lib/crt1.o" "$lib/crti.o" "$lib/crtn.o"
        & "$tool/bin/windows/create-fself.exe" "-in=app.elf" "-out=app.oelf" --eboot eboot.bin --paid 0x3800000000000011
    } finally { Pop-Location }
}

function Test-FileProgram([string]$Name, [string]$Source, [string]$Marker) {
    $app = "$Out/$Name"
    dotnet new openorbis -n $Name -o $app
    Copy-Item -LiteralPath "$PSScriptRoot/$Source" -Destination "$app/Program.cs" -Force
    $file = "$app/$Name.csproj"
    dotnet msbuild $file -getProperty:OpenOrbisSdkRoot
    dotnet publish $file -c Release -o "$app/publish" -p:AllowUnsafeBlocks=true -p:NuGetAudit=false -m:2 | Tee-Object -FilePath "$app/publish.log"
    $logs = "$Out/logs/$Name"
    & $runner "$app/publish/$Name.pkg" -Output $logs -Expect $Marker
    $obj = "$app/obj/Release/net11.0-openorbis/openorbis"
    $result = Get-Content "$logs/result.json" -Raw | ConvertFrom-Json
    $pkg = Get-Content "$obj/package.json" -Raw | ConvertFrom-Json
    $audit = Get-Content "$obj/audit.log" -Raw
    if (!$audit.Contains('PASS OpenOrbis ELF, SELF and static Jaguar ISA checks') -or
        !$audit.Contains("SELF sha256=$($result.imageSha256)") -or $result.packageSha256 -cne $pkg.pkgSha256 -or
        $pkg.ebootSha256 -cne $result.imageSha256) { throw "$Name package, audit and guest image disagree." }
    Copy-Item -LiteralPath "$obj/audit.log","$obj/package.json" -Destination $logs
}

Build-FileControl raw @("$PSScriptRoot/raw.c")
& $runner "$Out/raw/eboot.bin" -Output "$Out/logs/raw" -ExpectedExitCode 41 -Expect 'RAW unimplemented calls returned success exit=41'
$stubs = @(Select-String -LiteralPath "$Out/logs/raw/user/log/shad_log.txt" -Pattern 'CommonStub: Stub: (sceKernelFcntl|_fcntl|_fstatfs|pipe) ' | ForEach-Object Line)
foreach ($name in 'sceKernelFcntl','_fcntl','_fstatfs','pipe') {
    if (!($stubs -match "Stub: $name ")) { throw "Recheck native support for $name on this emulator." }
}
$stubs | Set-Content -LiteralPath "$Out/logs/raw/stubs.log" -Encoding utf8NoBOM
Build-FileControl pal @("$PSScriptRoot/pal.c", "$native/io.c", "$native/mapping.c")
& $runner "$Out/pal/eboot.bin" -Output "$Out/logs/pal" -Expect 'LOCK PAL PASS exit=0'
Build-FileControl mount @("$PSScriptRoot/mount.c") @('-lSceUserService', '-lSceSaveData')
& $runner "$Out/mount/eboot.bin" -Output "$Out/logs/mount" -Expect 'QUOTA C PASS exit=0'
Test-FileProgram LockProbe Program.cs 'FILE C# PASS exit=0'
Test-FileProgram DriveProbe Drives.cs 'DRIVE C# PASS exit=0'
Test-FileProgram QuotaProbe Quota.cs 'QUOTA C# PASS exit=0'
foreach ($name in 'LockProbe','DriveProbe','QuotaProbe') {
    $needed = Get-Content -LiteralPath "$Out/logs/$name/audit.log" -Head 1
    if (($needed.Contains('libSceSaveData.so')) -ne ($name -ne 'LockProbe')) {
        throw "Unexpected SaveData imports for $name."
    }
}
Write-Host "File service results in $Out/logs"
