#requires -Version 7.3
[CmdletBinding()]
param([Parameter(Mandatory)][string]$Inputs)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$root = (Resolve-Path "$PSScriptRoot/..").Path
$out = Split-Path -Parent (Resolve-Path -LiteralPath $Inputs).Path
$versions = Get-Content -Raw "$root/eng/versions.json" | ConvertFrom-Json
if (!$env:OO_PS4_TOOLCHAIN -or !(Test-Path "$env:OO_PS4_TOOLCHAIN/link.x")) {
    throw 'Activate the installed SDK with its activate.ps1 before publishing.'
}
$oo = (Resolve-Path -LiteralPath $env:OO_PS4_TOOLCHAIN).Path
if (!(Test-Path -LiteralPath "$oo/.openorbis-archive-sha256") -or
    (Get-Content -Raw -LiteralPath "$oo/.openorbis-archive-sha256").Trim() -ne $versions.openorbis.sha256) {
    throw 'Expected the pinned sysroot from the OpenOrbis SDK installer.'
}
$clang = (Get-Command clang.exe -CommandType Application | Select-Object -First 1).Source
$llvm = Split-Path $clang
if (!(Test-Path "$llvm/.openorbis-archive-sha256") -or
    (Get-Content "$llvm/.openorbis-archive-sha256" -Raw).Trim() -ne $versions.llvm.sha256 -or
    !((& $clang --version | Select-Object -First 1).Contains($versions.llvm.version))) {
    throw 'The pinned OpenOrbis LLVM toolchain must be first on PATH.'
}
$refs = @()
$direct = @()
$modules = @()
$sources = @()
foreach ($line in Get-Content -LiteralPath $Inputs) {
    if (!$line) { continue }
    $key, $value = $line.Split('=', 2)
    switch ($key) {
        Input { $assembly = $value }
        RegionMiB { $region = [int]$value }
        Reference { $refs += $value }
        Source { $sources += $value }
        Direct { $direct += $value }
        Module {
            if ($value -cnotmatch '^(Sce[A-Za-z0-9_]+|kernel)$' -or !(Test-Path -LiteralPath "$oo/lib/lib$value.so")) {
                throw "Unknown OpenOrbis import library: $value"
            }
            $modules += $value
        }
        default { throw "Unsupported publish input: $key" }
    }
}
$modules = @($modules | Sort-Object -Unique)
$native = @()
foreach ($file in ($sources | Sort-Object -Unique)) {
    if ([IO.Path]::GetExtension($file) -cnotin '.c','.S') { throw "Use OpenOrbisSource for C or assembly files: $file" }
    $target = "$out/native-$($native.Count).o"
    & $clang --target=x86_64-ps4-elf -march=x86-64-v2 -fPIC -O2 -ffunction-sections -fdata-sections -fno-omit-frame-pointer -D_GNU_SOURCE -isysroot $oo -isystem "$oo/include" -c $file -o $target
    $native += $target
}
Write-Host "OpenOrbis NativeAOT -> $assembly"
& "$root/eng/compile.ps1" -Ilc "$root/ilc/ilc.exe" -Pack "$root/framework" -InputAssembly $assembly -Object "$out/app.o" -References $refs -Direct ($direct + $modules) -RegionMiB $region
& "$root/eng/link.ps1" -Object "$out/app.o" -Native $native -Modules $modules -Runtime "$root/runtime" -Out $out
dotnet "$root/audit/OrbisAudit.dll" "$out/app.elf" "$out/app.oelf" "$out/eboot.bin" --map "$out/app.map" |
    Tee-Object -FilePath "$out/audit.log" | Where-Object { $_ -notmatch '^DISPATCH ' }
