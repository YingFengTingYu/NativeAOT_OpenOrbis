#requires -Version 7.3
[CmdletBinding()]
param(
    [string]$Runner = "$PSScriptRoot/../../eng/run-shadps4.ps1",
    [string]$Toolchain = $env:OO_PS4_TOOLCHAIN,
    [string]$Out = "$PSScriptRoot/artifacts/abi-$(Get-Date -Format yyyyMMdd-HHmmss-fff)"
)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$Runner = (Resolve-Path -LiteralPath $Runner).Path
$env:OO_PS4_TOOLCHAIN = $Toolchain = (Resolve-Path -LiteralPath $Toolchain).Path
$inc = "$Toolchain/include/orbis"
$lib = "$Toolchain/lib"
$Out = (New-Item -ItemType Directory $Out).FullName
$native = (New-Item -ItemType Directory "$Out/native").FullName
$managed = (New-Item -ItemType Directory "$Out/managed").FullName

# Both compilers evaluate the same questions independently on the target ABI.
$c = [Collections.Generic.List[string]]::new()
$cs = [Collections.Generic.List[string]]::new()
function Add-AbiCheck([string]$key, [string]$cExpression, [string]$csExpression) {
    $c.Add(('ABI("{0}", {1});' -f $key, $cExpression))
    $cs.Add(('        Emit("{0}", unchecked((uint)({1})));' -f $key, $csExpression))
}

$cs.Add('using OpenOrbis;')
$cs.Add('internal static unsafe partial class Abi { private static void EmitChecks() {')
foreach ($line in Get-Content "$PSScriptRoot/layout.txt") {
    if (!$line.Trim() -or $line.StartsWith('#')) { continue }
    $type, $fields = $line.Split(' ', [StringSplitOptions]::RemoveEmptyEntries)
    Add-AbiCheck "sizeof.$type" "sizeof($type)" "sizeof($type)"
    Add-AbiCheck "align.$type" "_Alignof($type)" "Align<$type>()"
    $cs.Add("    { $type item = default;")
    foreach ($field in $fields) {
        $name = if ($field -ceq 'event') { '@event' } else { $field }
        Add-AbiCheck "$type.$field" "offsetof($type, $field)" "(byte*)&item.$name - (byte*)&item"
    }
    $cs.Add('    }')
}
$modules = [ordered]@{
    Pad = 'pad'; AudioOut = 'audio_out'; UserService = 'user'
    SystemService = 'sys_service'; VideoOut = 'video'
}
$errors = Get-Content -Raw "$inc/_types/errors.h"
foreach ($entry in $modules.GetEnumerator()) {
    $module = $entry.Key
    $header = Get-Content -Raw "$inc/_types/$($entry.Value).h"
    $header = $header -replace '//[^\r\n]*', ''
    foreach ($enum in [regex]::Matches($header, 'enum\s+(\w+)[^{]*\{([^}]+)\}')) {
        $type = $enum.Groups[1].Value
        Add-AbiCheck "sizeof.$type" "sizeof(enum $type)" "sizeof($type)"
        Add-AbiCheck "unsigned.$type" "__builtin_types_compatible_p(enum $type, unsigned int)" "((long)($type)(-1) < 0 ? 0 : 1)"
        foreach ($v in [regex]::Matches($enum.Groups[2].Value, '(\w+)\s*=')) {
            $name = $v.Groups[1].Value
            Add-AbiCheck "$type.$name" $name "$type.$name"
        }
    }
    foreach ($macro in [regex]::Matches($header, '(?m)^#define\s+(ORBIS_\w+)')) {
        $name = $macro.Groups[1].Value
        Add-AbiCheck "$module.$name" $name "$module.$name"
    }
    $prefix = $entry.Value.ToUpperInvariant() -replace '^USER$', 'USER_SERVICE' -replace '^SYS_SERVICE$', 'SYSTEM_SERVICE' -replace '^VIDEO$', 'VIDEO_OUT'
    foreach ($macro in [regex]::Matches($errors, "(?m)^#define\s+(ORBIS_$($prefix)_ERROR_\w+)")) {
        $name = $macro.Groups[1].Value
        Add-AbiCheck "$module.$name" $name "$module.$name"
    }
}
$cs.Add('} }')
$c | Set-Content "$native/checks.inc"
$cs | Set-Content "$managed/Checks.cs"

clang --target=x86_64-ps4-elf -march=x86-64-v2 -fPIC -O2 -Wall -Wextra -Werror -std=c11 -isysroot $Toolchain -isystem "$Toolchain/include" -I $native -c "$PSScriptRoot/abi.c" -o "$native/abi.o"
ld.lld -m elf_x86_64 -pie --script "$Toolchain/link.x" --eh-frame-hdr -L $lib -o "$native/abi.elf" "$native/abi.o" -lc -lkernel -lSceSystemService -lSceUserService -lScePad "$lib/crt1.o" "$lib/crti.o" "$lib/crtn.o"
Push-Location $native
try {
    & "$Toolchain/bin/windows/create-fself.exe" "-in=abi.elf" "-out=abi.oelf" --eboot "./eboot.bin" --paid 0x3800000000000011
    llvm-readelf -h -l -d abi.elf | Set-Content readelf.txt
} finally { Pop-Location }
& $Runner -Eboot "$native/eboot.bin" -Output "$native/run" -Expect 'BINDINGS ABI C PASS exit=0' 6> "$native/runner.log"

Copy-Item -LiteralPath "$PSScriptRoot/Abi.cs" -Destination $managed
@"
<Project Sdk="Microsoft.NET.Sdk">
  <PropertyGroup>
    <TargetFramework>net11.0-openorbis</TargetFramework>
    <OutputType>Exe</OutputType>
    <AllowUnsafeBlocks>true</AllowUnsafeBlocks>
    <TreatWarningsAsErrors>true</TreatWarningsAsErrors>
  </PropertyGroup>
</Project>
"@ | Set-Content "$managed/Abi.csproj"
dotnet publish "$managed/Abi.csproj" -c Release --nologo | Tee-Object "$managed/publish.log"
$pkg = "$managed/bin/Release/net11.0-openorbis/publish/Abi.pkg"
& $Runner -Package $pkg -Output "$managed/run" -Expect 'BINDINGS ABI C# PASS exit=0' 6> "$managed/runner.log"
$manifest = Get-Content -LiteralPath "$managed/obj/Release/net11.0-openorbis/openorbis/package.json" -Raw | ConvertFrom-Json
$run = Get-Content -LiteralPath "$managed/run/result.json" -Raw | ConvertFrom-Json
if ($manifest.pkgSha256 -cne $run.packageSha256 -or $manifest.ebootSha256 -cne $run.imageSha256) {
    throw 'The managed ABI comparison ran a different image or package.'
}

foreach ($dir in $native,$managed) {
    $records = @(Get-Content "$dir/run/guest.log" | ForEach-Object {
        if ($_ -match '\[stdout\] ABI (\S+) (\d+)$') { "$($Matches[1])=$($Matches[2])" }
    })
    $records | Set-Content "$dir/values.txt"
    if ($records.Count -ne $c.Count -or @($records | Sort-Object -Unique).Count -ne $c.Count) {
        throw "Expected $($c.Count) unique ABI records from $dir, found $($records.Count)"
    }
}
$diff = Compare-Object (Get-Content "$native/values.txt") (Get-Content "$managed/values.txt") -CaseSensitive -SyncWindow 0
if ($diff) {
    $diff | Format-Table | Out-String | Tee-Object "$Out/differences.log" | Write-Host
    throw "C and C# disagree. See $Out/differences.log."
}
"PASS $($c.Count) ABI checks on x86_64-ps4-elf and net11.0-openorbis" | Tee-Object "$Out/result.log"
Write-Host "Evidence under $Out"
