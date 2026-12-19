#requires -Version 7.3
[CmdletBinding()]
param([Parameter(Mandatory)][string]$Inputs)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$root = (Resolve-Path -LiteralPath "$PSScriptRoot/..").Path
$out = Split-Path -Parent (Resolve-Path -LiteralPath $Inputs).Path
$versions = Get-Content -Raw -LiteralPath "$root/eng/versions.json" | ConvertFrom-Json
if (!$env:OO_PS4_TOOLCHAIN -or !(Test-Path -LiteralPath "$env:OO_PS4_TOOLCHAIN/link.x")) {
    throw 'Activate the installed SDK with its activate.ps1 before publishing.'
}
$oo = (Resolve-Path -LiteralPath $env:OO_PS4_TOOLCHAIN).Path
$clang = (Get-Command clang.exe -CommandType Application | Select-Object -First 1).Source
$llvm = Split-Path $clang
. "$root/eng/check-toolchain.ps1"
Assert-OrbisToolchain $versions $oo $llvm
$bindings = Get-Content -LiteralPath "$root/bindings/modules.json" -Raw | ConvertFrom-Json -AsHashtable
$refs = @("$root/bindings/OpenOrbis.Bindings.dll")
$direct = @()
$modules = @()
$sources = @()
$package = [ordered]@{}
$files = [Collections.Generic.List[string]]::new()
$locales = [Collections.Generic.List[string]]::new()
$concurrentGC = $false
$useIcu = $false
foreach ($line in Get-Content -LiteralPath $Inputs) {
    if (!$line) { continue }
    $key, $value = $line.Split('=', 2)
    switch ($key) {
        Input { $assembly = $value }
        Format { $format = $value }
        { $_ -in 'Title','TitleId','ContentId','Version','Icon' } { $package[$key] = $value }
        File { $files.Add($value) }
        Locale { $locales.Add($value) }
        RegionMiB { $region = [int]$value }
        ConcurrentGC { $concurrentGC = [bool]::Parse($value) }
        Invariant { $useIcu = ![bool]::Parse($value) }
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
if ($format -notin 'Pkg','Eboot','eboot.bin') { throw 'Set OpenOrbisFormat to Pkg (default) or Eboot.' }
if ($format -eq 'Pkg') {
    . "$root/eng/pkg-tools.ps1"
    . "$PSScriptRoot/package.ps1"
    $plan = Get-OpenOrbisPackagePlan $assembly $package $files $locales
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
& "$root/eng/compile.ps1" -Ilc "$root/ilc/ilc.exe" -Pack "$root/framework" -InputAssembly $assembly -Object "$out/app.o" -References $refs -Direct ($direct + $modules + @($bindings.Keys)) -RegionMiB $region -ConcurrentGC:$concurrentGC -UseIcu:$useIcu
# Mark all binding libraries as direct calls, but only link a module if one
# of its imports survived NativeAOT trimming. Native companions can share them.
$undefined = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
& "$llvm/llvm-nm.exe" -u -j "$out/app.o" @native | ForEach-Object { [void]$undefined.Add($_) }
$imports = [ordered]@{}
foreach ($module in $bindings.Keys) {
    $entry = $bindings[$module]
    $used = @($entry.symbols | Where-Object { $undefined.Contains($_) })
    if (!$used.Count -and $module -cnotin $modules) { continue }
    if ($entry.sha256 -ne (Get-FileHash -LiteralPath "$oo/lib/lib$module.so").Hash) {
        throw "Unexpected import library for $module"
    }
    if ($used.Count) {
        $imports[$module] = $used
        if ($module -cnotin 'kernel','SceRandom') { $modules += $module }
    }
}
$imports | ConvertTo-Json -Depth 3 | Set-Content -LiteralPath "$out/bindings.json" -Encoding utf8NoBOM
$modules = @($modules | Sort-Object -Unique)
if ($imports.Count) { Write-Host "OpenOrbis.Bindings -> $($imports.Keys -join ', ')" }
& "$root/eng/link.ps1" -Object "$out/app.o" -Native $native -Modules $modules -Runtime "$root/runtime" -Out $out -UseIcu:$useIcu
dotnet "$root/audit/OrbisAudit.dll" "$out/app.elf" "$out/app.oelf" "$out/eboot.bin" --map "$out/app.map" |
    Tee-Object -LiteralPath "$out/audit.log" | Where-Object { $_ -notmatch '^DISPATCH ' }
if ($format -eq 'Pkg') {
    New-OpenOrbisPackage -Plan $plan -Directory $out -Toolchain $oo
}
