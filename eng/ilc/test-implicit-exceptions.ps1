#requires -Version 7.3
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Ilc,
    [Parameter(Mandatory)][string]$Pack,
    [Parameter(Mandatory)][string]$Runtime,
    [Parameter(Mandatory)][string]$Out,
    [string]$Eng = "$PSScriptRoot/..",
    [string]$NativeSource = "$PSScriptRoot/../../tests/native/faults.c",
    [string]$ReferenceIlc,
    [switch]$IncludeFaultControls
)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$Eng = (Resolve-Path -LiteralPath $Eng).Path
$Ilc = (Resolve-Path -LiteralPath $Ilc).Path
$Out = [IO.Path]::GetFullPath($Out, $PWD.ProviderPath)
if ((Test-Path -LiteralPath $Out) -and (Get-ChildItem -LiteralPath $Out -Force)) {
    throw "Use an empty output directory for this run: $Out"
}
New-Item -ItemType Directory -Force $Out | Out-Null
if ($ReferenceIlc -and !$IncludeFaultControls) {
    throw 'Pass -IncludeFaultControls to run the negative controls, which deliberately fault in shadPS4.'
}
$expectedNull = @('NULL entered','NULL non-null controls PASS','NULL loads and atomics PASS',
                  'NULL fields and arrays PASS','NULL dispatch and side effects PASS','NULL SSE2 memory operands PASS',
                  'NULL matrix and object references PASS','NULL PASS exit=0')
$expectedArithmetic = @('ARITH entered','ARITH valid integers and IEEE controls PASS','ARITH divide by zero PASS',
                        'ARITH signed division overflow PASS','ARITH checked overflow PASS','ARITH PASS exit=0')

function Invoke-OrbisCase([string]$Directory, [string[]]$Markers, [string]$ExpectedFault) {
    $log = "$Directory/logs"
    try {
        & "$Eng/run-shadps4.ps1" -Eboot "$Directory/image/eboot.bin" -Output $log -Expect $Markers
    } catch {
        if (!$ExpectedFault -or !(Test-Path -LiteralPath "$log/result.json")) { throw }
        $result = Get-Content -LiteralPath "$log/result.json" -Raw | ConvertFrom-Json
        $trace = Get-Content -LiteralPath "$log/user/log/shad_log.txt" -Raw
        if ($result.timedOut -or $result.passed -or $null -ne $result.guestExitCode -or
            $result.hostExitHex -ne $ExpectedFault -or $result.unexpectedCritical -ne 1 -or
            $result.missingMarkers.Count -or $trace -notmatch "SignalHandler: Unhandled Exception code $ExpectedFault\b") {
            throw
        }
        # Keep the runner's raw passed=false result. A classified negative
        # control is evidence of a hardware fault, never a guest success.
        Write-Host "Observed expected negative control $ExpectedFault"
        return
    }
    if ($ExpectedFault) { throw "Expected $ExpectedFault but guest exited normally." }
}

function Test-OrbisNativeFault([int]$Id, [string]$Marker, [string]$ExpectedFault) {
    $case = "$Out/native-$Id"
    $image = (New-Item -ItemType Directory -Path "$case/image").FullName
    $tc = (Resolve-Path -LiteralPath $env:OO_PS4_TOOLCHAIN).Path
    $lib = "$tc/lib"
    clang --target=x86_64-ps4-elf -march=x86-64-v2 -O2 -fPIC -Wall -Wextra -isysroot $tc -isystem "$tc/include" -std=c11 "-DFAULT=$Id" -c $NativeSource -o "$image/faults.o"
    ld.lld -m elf_x86_64 -pie --script "$tc/link.x" --eh-frame-hdr -L $lib "-Map=$image/app.map" -o "$image/app.elf" "$image/faults.o" -lc -lkernel "$lib/crt1.o" "$lib/crti.o" "$lib/crtn.o"
    Push-Location -LiteralPath $image
    try {
        & "$tc/bin/windows/create-fself.exe" "-in=app.elf" "-out=app.oelf" --eboot "./eboot.bin" --paid 0x3800000000000011 *> "$case/link.log"
    } finally { Pop-Location }
    Invoke-OrbisCase $case @('NATIVE non-faulting controls PASS',$Marker) $ExpectedFault
}

function Build-OrbisExceptionProbe([string]$Name, [string]$Variant, [switch]$OverflowFirst) {
    $build = "$Out/build/$Variant"
    $options = @()
    if ($OverflowFirst) { $options += '-p:DefineConstants=OVERFLOW_FIRST' }
    dotnet build "$PSScriptRoot/$Name/$Name.csproj" -c Release -p:NuGetAudit=false "-p:BaseIntermediateOutputPath=$build/obj/" -o "$build/bin" @options | Out-Host
    return "$build/bin/$Name.dll"
}

function Test-OrbisManagedFault([string]$Compiler, [string]$InputAssembly, [string]$Name, [string[]]$Markers, [string]$ExpectedFault) {
    $case = (New-Item -ItemType Directory -Path "$Out/$Name").FullName
    $obj = "$case/app.o"
    & "$Eng/compile.ps1" -Ilc $Compiler -Pack $Pack -InputAssembly $InputAssembly -Object $obj
    & "$Eng/link.ps1" -Runtime $Runtime -Object $obj -Out "$case/image" *> "$case/link.log"
    $inputs = @($InputAssembly,$Compiler,"$(Split-Path $Compiler)/ilc.dll",
                "$(Split-Path $Compiler)/clrjit_unix_x64_x64.dll",$obj,"$Runtime/libNativeAOT.OpenOrbis.a")
    $inputs += (Get-ChildItem -LiteralPath "$Pack/native" -Filter '*.dll' -File | Sort-Object Name).FullName
    Get-FileHash -LiteralPath $inputs |
        Select-Object @{Name='file';Expression={Split-Path $_.Path -Leaf}},Hash |
        ConvertTo-Json | Set-Content -LiteralPath "$case/inputs.json" -Encoding utf8NoBOM
    Invoke-OrbisCase $case $Markers $ExpectedFault
}

if ($IncludeFaultControls) {
    Test-OrbisNativeFault 0 'NATIVE PASS exit=0'
    Test-OrbisNativeFault 1 'NATIVE null load' '0xC0000005'
    Test-OrbisNativeFault 2 'NATIVE division by zero' '0xC0000094'
    Test-OrbisNativeFault 3 'NATIVE division overflow' '0xC0000095'
}
$nullProbe = Build-OrbisExceptionProbe NullChecks null
$mathProbe = Build-OrbisExceptionProbe Arithmetic arithmetic
if ($ReferenceIlc) {
    $ReferenceIlc = (Resolve-Path -LiteralPath $ReferenceIlc).Path
    $overflow = Build-OrbisExceptionProbe Arithmetic overflow -OverflowFirst
    Test-OrbisManagedFault $ReferenceIlc $nullProbe 'reference-null' $expectedNull[0..1] '0xC0000005'
    Test-OrbisManagedFault $ReferenceIlc $mathProbe 'reference-zero' $expectedArithmetic[0..1] '0xC0000094'
    Test-OrbisManagedFault $ReferenceIlc $overflow 'reference-overflow' $expectedArithmetic[0..1] '0xC0000095'
}
Test-OrbisManagedFault $Ilc $nullProbe 'managed-null' $expectedNull
Test-OrbisManagedFault $Ilc $mathProbe 'managed-arithmetic' $expectedArithmetic
