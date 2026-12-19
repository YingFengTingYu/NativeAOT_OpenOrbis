#requires -Version 7.3
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Out,
    [string]$Sdk,
    [string]$Runner = "$PSScriptRoot/../../eng/run-shadps4.ps1",
    [Parameter(Mandatory)][ValidateSet('Devices','Services')][string]$Name,
    [Parameter(Mandatory)][string]$TitleId,
    [Parameter(Mandatory)][string[]]$Libraries,
    [Parameter(Mandatory)][string[]]$Expected,
    [Parameter(Mandatory)][string[]]$Calls,
    [string[]]$Placeholders,
    [string[]]$ErrorOnly,
    [switch]$ControlOnly
)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
if ($Sdk) { . "$Sdk/activate.ps1" }
$toolchain = (Resolve-Path -LiteralPath $env:OO_PS4_TOOLCHAIN).Path
$lib = "$toolchain/lib"
$out = (New-Item -ItemType Directory -Path $Out).FullName
$native = (New-Item -ItemType Directory -Path "$out/native").FullName
$managed = "$out/$Name"
$id = $Name.ToUpperInvariant()
$flags = $Libraries | ForEach-Object { "-l$_" }

# The control runs first. Each emulator invocation gets its own portable profile.
clang --target=x86_64-ps4-elf -march=x86-64-v2 -fPIC -O2 -Wall -Wextra -Werror -std=c11 `
    -isysroot $toolchain -isystem "$toolchain/include" -I "$PSScriptRoot/../../eng/bindings/shadps4" `
    -c "$PSScriptRoot/$Name/native.c" -o "$native/control.o"
ld.lld -m elf_x86_64 -pie --script "$toolchain/link.x" --eh-frame-hdr -L $lib `
    -o "$native/control.elf" "$native/control.o" -lc -lkernel @flags "$lib/crt1.o" "$lib/crti.o" "$lib/crtn.o"
Push-Location $native
try {
    & "$toolchain/bin/windows/create-fself.exe" "-in=control.elf" "-out=control.oelf" --eboot "./eboot.bin" --paid 0x3800000000000011
    llvm-readelf -h -l -d --dyn-syms --wide control.elf | Set-Content readelf.txt
    $elf = Get-Content readelf.txt -Raw
    $needed = @([regex]::Matches($elf, '\(NEEDED\)[^\n]*?\[([^\]]+)\]') | ForEach-Object { $_.Groups[1].Value })
    $required = @('libkernel.so') + @($Libraries | ForEach-Object { "lib$_.so" })
    if ($elf -notmatch 'Machine:\s+Advanced Micro Devices X86-64' -or
        $elf -match '\b(INTERP|RPATH|RUNPATH)\b' -or
        (Compare-Object $required $needed -CaseSensitive)) {
        throw "Unexpected control ELF or dependencies: $needed"
    }
    $symbols = @([regex]::Matches($elf, '(?m)\bFUNC\s+GLOBAL\s+DEFAULT\s+UND\s+(\w+)') |
        ForEach-Object { $_.Groups[1].Value })
    foreach ($call in $Calls) {
        if ($call -cnotin $symbols) { throw "Control is missing import $call" }
    }
    [ordered]@{
        sha256 = (Get-FileHash control.elf).Hash.ToLowerInvariant()
        machine = 'x86_64'
        interpreter = $null
        needed = $needed
        checkedImports = $Calls
    } | ConvertTo-Json | Set-Content elf.json -Encoding utf8NoBOM
} finally { Pop-Location }
& $Runner -Eboot "$native/eboot.bin" -Output "$native/run" -Expect ($Expected + "$id C PASS exit=0")
if ($ControlOnly) { return }

dotnet new openorbis -n $Name -o $managed
Copy-Item -LiteralPath "$PSScriptRoot/$Name/Program.cs" -Destination $managed -Force
dotnet publish "$managed/$Name.csproj" -c Release -p:AllowUnsafeBlocks=true "-p:OpenOrbisTitleId=$TitleId" `
    -p:TreatWarningsAsErrors=true --nologo | Tee-Object "$managed/publish.log"
$pkg = "$managed/bin/Release/net11.0-openorbis/publish/$Name.pkg"
& $Runner -Package $pkg -Output "$managed/run" -Expect ($Expected + "$id C# PASS exit=0")
. "$PSScriptRoot/export-probe.ps1"
Export-BindingProbe -Native $native -Managed $managed -Target "$out/evidence" -Calls $Calls `
    -Placeholders $Placeholders -ErrorOnly $ErrorOnly
Write-Host "PASS C and C# $Name under isolated shadPS4 profiles. Logs under $out"
