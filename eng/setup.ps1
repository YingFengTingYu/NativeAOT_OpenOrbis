#requires -Version 7.3
[CmdletBinding()]
param([string]$Root = "$PSScriptRoot/../.tools", [switch]$WithEmulator)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$lock = Get-Content "$PSScriptRoot/versions.json" -Raw | ConvertFrom-Json
$Root = (New-Item -Force -ItemType Directory $Root).FullName
foreach ($item in $lock.openorbis, $lock.llvm) {
    $path = Join-Path $Root $item.path
    $marker = Join-Path $path '.openorbis-archive-sha256'
    if ((Test-Path $marker) -and (Get-Content $marker -Raw).Trim() -eq $item.sha256) { continue }
    $archive = Join-Path $Root ($item.url.Split('/')[-1])
    if (!(Test-Path $archive)) {
        curl.exe -fL --retry 4 -o "$archive.partial" $item.url
        Move-Item -LiteralPath "$archive.partial" -Destination $archive
    }
    if ((Get-FileHash $archive).Hash -ne $item.sha256) { throw "Wrong SHA256 for $archive" }
    tar.exe -xf $archive -C $Root
    Set-Content $marker $item.sha256
}
$env:OO_PS4_TOOLCHAIN = (Resolve-Path "$Root/$($lock.openorbis.path)").Path
$llvmBin = (Resolve-Path "$Root/$($lock.llvm.path)").Path
if (($env:Path -split ';')[0] -ne $llvmBin) { $env:Path = "$llvmBin;$env:Path" }
. "$PSScriptRoot/check-toolchain.ps1"
Assert-OrbisToolchain $lock $env:OO_PS4_TOOLCHAIN $llvmBin
if ($WithEmulator) { $env:SHADPS4 = & "$PSScriptRoot/install-shadps4.ps1" -Directory "$Root/shadps4" }
Write-Host "OpenOrbis $($lock.openorbis.version) / $(& clang --version | Select-Object -First 1)"
