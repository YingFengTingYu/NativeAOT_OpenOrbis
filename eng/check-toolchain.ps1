#requires -Version 7.3

function Assert-OrbisToolchain($Versions, [string]$Sysroot, [string]$Llvm) {
    # The marker identifies the archive. Check the files we actually use as well:
    # a local edit, a partially deleted toolchain or another linker on PATH must fail.
    foreach ($item in $Versions.openorbis, $Versions.llvm) {
        $root = if ($item -eq $Versions.openorbis) { $Sysroot } else { $Llvm }
        $marker = Join-Path $root '.openorbis-archive-sha256'
        if (!(Test-Path -LiteralPath $marker) -or (Get-Content -LiteralPath $marker -Raw).Trim() -ne $item.sha256) {
            throw "Expected OpenOrbis SDK toolchain $($item.version) at $root"
        }
        foreach ($file in $item.files.PSObject.Properties) {
            $path = Join-Path $root $file.Name
            if (!(Test-Path -LiteralPath $path -PathType Leaf) -or (Get-FileHash -LiteralPath $path).Hash -ne $file.Value) {
                throw "Missing or modified toolchain file: $path"
            }
        }
    }
    foreach ($name in 'clang','ld.lld','llvm-nm','llvm-ar') {
        $program = (Get-Command "$name.exe" -CommandType Application | Select-Object -First 1).Source
        if ($program -ne (Join-Path $Llvm "$name.exe")) { throw "Expected $name from $Llvm first on PATH." }
    }
}
