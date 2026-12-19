#requires -Version 7.3
[CmdletBinding()]
param([string]$Toolchain = $env:OO_PS4_TOOLCHAIN,
      [string]$Out = "$PSScriptRoot/obj/audit-fixtures")

# These deliberately incompatible images are inputs for the static scanner only.
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:OO_PS4_TOOLCHAIN = (Resolve-Path $Toolchain).Path
$lib = "$env:OO_PS4_TOOLCHAIN/lib"
$Out = (New-Item -ItemType Directory -Force $Out).FullName
dotnet build "$PSScriptRoot/OrbisAudit.csproj" -c Release -p:RestoreLockedMode=true
$auditor = "$PSScriptRoot/bin/Release/net11.0/OrbisAudit.dll"

function Build-Fixture([string]$Code, [int]$Required = 0) {
    @"
.text
.globl main
.type main,@function
main:
    leaq message(%rip), %rdi
    jmp puts@PLT
.size main, .-main
.section __managedcode,"ax",@progbits
.type test_entry,@function
test_entry:
    $Code
    retq
.size test_entry, .-test_entry
.type constant_in_text,@object
constant_in_text:
    .byte 0xc5,0xfd,0xfe,0xc0
.size constant_in_text, .-constant_in_text
.section .rodata,"a"
message: .asciz "static test only"
.globl g_requiredCpuFeatures
.type g_requiredCpuFeatures,@object
g_requiredCpuFeatures: .long $Required
.size g_requiredCpuFeatures, 4
.section .tdata.audit,"awT",@progbits
.p2align 3
.quad 42
.section .tbss.audit,"awT",@nobits
.p2align 4
.space 17
.bss
.p2align 4
.space 0x9000
"@ | Set-Content fixture.S -Encoding ascii
    clang --target=x86_64-ps4-elf -march=x86-64-v2 -fPIC -c fixture.S -o fixture.o
    ld.lld @link "-Map=fixture.map" -o fixture.elf
    & "$env:OO_PS4_TOOLCHAIN/bin/windows/create-fself.exe" "-in=fixture.elf" "-out=fixture.oelf" --eboot ./eboot.bin --paid 0x3800000000000011 | Out-Null
}

function Assert-Audit([string]$Case, [string]$Match, [string]$Raw='fixture.elf', [string]$Orbis='fixture.oelf',
                      [string]$Self='eboot.bin', [string]$Map='fixture.map', [switch]$ObjectOnly) {
    $PSNativeCommandUseErrorActionPreference = $false
    $options = if ($ObjectOnly) { '--object', 'fixture.o' } else { $Raw, $Orbis, $Self, '--map', $Map }
    $log = & dotnet $auditor @options 2>&1 | Out-String
    $exit = $LASTEXITCODE
    $expected = if ($Match.StartsWith('PASS')) { 0 } else { 1 }
    if ($exit -ne $expected -or $log -notmatch $Match) { throw "$Case expected '$Match', exit $exit$([Environment]::NewLine)$log" }
    Write-Output "ok $Case exit=$exit"
}

Push-Location $Out
try {
    . "$PSScriptRoot/../../eng/orbis-linker.ps1"
    Write-OrbisLinkerScript $env:OO_PS4_TOOLCHAIN "$Out/orbis.x"
    $link = @('-m', 'elf_x86_64', '-pie', '--script', "$Out/orbis.x", '--eh-frame-hdr', '-L', $lib,
              'fixture.o', '-lc', '-lkernel', '-lSceVideoOut', '-lSceGnmDriver', "$lib/crt1.o", "$lib/crti.o", "$lib/crtn.o")
    Build-Fixture "vaddps %ymm0,%ymm1,%ymm2; andn %eax,%ebx,%ecx; vcvtph2ps %xmm1,%xmm2"
    Assert-Audit 'Jaguar AVX/BMI1/F16C plus AVX2 byte pattern in a data symbol' 'PASS OpenOrbis'
    $oelf = [IO.File]::ReadAllBytes("$Out/fixture.oelf")
    $self = [IO.File]::ReadAllBytes("$Out/eboot.bin")
    $embedded = 32 + [BitConverter]::ToUInt16($self, 24) * 32
    # Change both copies of each program header. SELF header equality alone cannot
    # detect a bad create-fself image that omits the last page of .bss.
    function Set-TestMapping([int]$Header, [int]$Field, [byte[]]$Value) {
        $copy = $oelf.Clone()
        $container = $self.Clone()
        $Value.CopyTo($copy, $Header + $Field)
        $Value.CopyTo($container, $embedded + $Header + $Field)
        [IO.File]::WriteAllBytes("$Out/mapping.oelf", $copy)
        [IO.File]::WriteAllBytes("$Out/mapping.bin", $container)
    }
    for ($i = 0; $i -lt [BitConverter]::ToUInt16($oelf,56); ++$i) {
        $p = 64 + 56 * $i
        $type = [BitConverter]::ToUInt32($oelf,$p)
        $flags = [BitConverter]::ToUInt32($oelf,$p + 4)
        if ($type -eq 1 -and ($flags -band 2)) { $data = $p }
        if ($type -eq 1 -and ($flags -band 1)) { $code = $p }
        if ($type -eq 7) { $tls = $p }
        if ($type -eq 0x61000010) { $relro = $p }
    }
    $raw = [IO.File]::ReadAllBytes("$Out/fixture.elf")
    for ($i = 0; $i -lt [BitConverter]::ToUInt16($raw,56); ++$i) {
        $p = 64 + 56 * $i
        if ([BitConverter]::ToUInt32($raw,$p) -eq 7) { $inputTls = $p }
    }
    foreach ($field in 16,40,48) {
        $copy = $raw.Clone()
        $copy[$inputTls + $field] = $copy[$inputTls + $field] -bxor 8
        [IO.File]::WriteAllBytes("$Out/tls.elf", $copy)
        Assert-Audit "misaligned raw PT_TLS field $field" 'invalid raw PT_TLS layout' -Raw tls.elf
    }
    $copy = $raw.Clone()
    [BitConverter]::GetBytes([long]32).CopyTo($copy, $inputTls + 48)
    [IO.File]::WriteAllBytes("$Out/tls.elf", $copy)
    Assert-Audit 'unsupported non-primary thread TLS alignment' 'TLS alignment <= 16' -Raw tls.elf
    Set-TestMapping $tls 48 ([BitConverter]::GetBytes([long]16))
    Assert-Audit 'OELF PT_TLS alignment' 'changed OELF PT_TLS' -Orbis mapping.oelf -Self mapping.bin
    Set-TestMapping $tls 32 ([BitConverter]::GetBytes([long]0))
    Assert-Audit 'missing OELF PT_TLS initialization' 'changed OELF PT_TLS' -Orbis mapping.oelf -Self mapping.bin
    $memory = [BitConverter]::ToInt64($oelf, $data + 40)
    Set-TestMapping $data 40 ([BitConverter]::GetBytes([long]($memory - 0x4000)))
    Assert-Audit 'missing last .bss page' 'OELF mapping ends at .* before end of \.bss' -Orbis mapping.oelf -Self mapping.bin
    Set-TestMapping $code 4 ([BitConverter]::GetBytes([int]4))
    Assert-Audit 'missing executable permission' 'non-executable OELF mapping for \.text' -Orbis mapping.oelf -Self mapping.bin
    Set-TestMapping $relro 32 ([BitConverter]::GetBytes([long]0))
    Assert-Audit 'truncated SCE RELRO' 'missing OELF file data for \.data\.rel\.ro' -Orbis mapping.oelf -Self mapping.bin
    foreach ($i in ((40..47) + (58..63))) {
        $oelf[$i] = 0
        $self[$embedded + $i] = 0
    }
    [IO.File]::WriteAllBytes("$Out/sectionless.oelf", $oelf)
    [IO.File]::WriteAllBytes("$Out/sectionless.bin", $self)
    Assert-Audit 'OELF without section headers' 'PASS OpenOrbis' -Orbis sectionless.oelf -Self sectionless.bin
    ld.lld @link '--dynamic-linker=/lib64/ld-linux-x86-64.so.2' -o loader.elf
    Assert-Audit 'Linux interpreter' 'unexpected PT_INTERP' -Raw loader.elf
    '.text' | Set-Content empty.S -Encoding ascii
    clang --target=x86_64-ps4-elf -c empty.S -o empty.o
    ld.lld -m elf_x86_64 -shared --soname libc.so.6 -o fake.so empty.o
    ld.lld @link --no-as-needed fake.so -o foreign.elf
    Assert-Audit 'Linux DT_NEEDED' 'unexpected DT_NEEDED libc\.so\.6' -Raw foreign.elf
    (Get-Content fixture.map -Raw).Replace("$lib/libc.a", '/usr/lib/libc.a') | Set-Content foreign.map
    Assert-Audit 'foreign static C library' 'non-OpenOrbis C runtime input' -Map foreign.map
    $text = [Text.Encoding]::Latin1.GetString([IO.File]::ReadAllBytes("$Out/fixture.oelf"))
    [IO.File]::WriteAllBytes("$Out/bad.oelf", [Text.Encoding]::Latin1.GetBytes($text.Replace('libkernel.prx','libbadxxx.prx')))
    Assert-Audit 'SCE import string' 'missing OpenOrbis stub|unexpected import' -Orbis bad.oelf
    $bytes = [IO.File]::ReadAllBytes("$Out/eboot.bin")
    $offset = [BitConverter]::ToInt64($bytes, 0x48) + 32
    $bytes[$offset] = $bytes[$offset] -bxor 1
    [IO.File]::WriteAllBytes("$Out/bad.bin", $bytes)
    Assert-Audit 'modified SELF code' 'SELF segment 0 differs' -Self bad.bin
    Build-Fixture 'vpaddd %ymm1,%ymm1,%ymm1'
    Assert-Audit 'AVX2' 'FORBIDDEN AVX2'
    Assert-Audit 'AVX2 in a relocatable object' 'FORBIDDEN AVX2' -ObjectOnly
    Build-Fixture 'vfmadd132ps %xmm1,%xmm2,%xmm3'
    Assert-Audit 'FMA' 'FORBIDDEN FMA'
    Build-Fixture 'bzhi %eax,%ecx,%edx'
    Assert-Audit 'BMI2' 'FORBIDDEN BMI2'
    Build-Fixture 'vmovaps %zmm1,%zmm2'
    Assert-Audit 'AVX512' 'FORBIDDEN AVX512F'
    Build-Fixture 'jmp 1f; vpaddd %ymm1,%ymm1,%ymm1; 1: nop'
    Assert-Audit 'unconfirmed code or data requires review' 'REVIEW AVX2'
    Build-Fixture 'nop' 2
    Assert-Audit 'ILC required mask' 'ILC requires non-Jaguar CPU features'
} finally { Pop-Location }
