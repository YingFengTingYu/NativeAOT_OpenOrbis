#requires -Version 7.3
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Runtime,
    [string]$Artifacts = "$PSScriptRoot/../artifacts"
)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$Runtime = (Resolve-Path -LiteralPath $Runtime).Path
$Artifacts = (Resolve-Path -LiteralPath $Artifacts).Path
$repo = (Resolve-Path "$PSScriptRoot/..").Path
$ilc = "$Artifacts/ilc"
$framework = "$ilc/pack/runtimes/linux-x64"
$stage = "$Artifacts/pack-$([Guid]::NewGuid().ToString('N').Substring(0,8))"
$pack = "$stage/sdk-pack"
$kit = "$Artifacts/kit"
$version = Get-Content -LiteralPath "$repo/workload/WorkloadManifest.json" -Raw | ConvertFrom-Json
$lock = Get-Content -LiteralPath "$PSScriptRoot/versions.json" -Raw | ConvertFrom-Json
# A different OpenOrbis release can be based on the same upstream commit.
# Reject stale inputs before dotnet pack can label them with the current version.
$product = "$($version.version)-openorbis"
$release = $version.packs.'NativeAOT.OpenOrbis.Sdk'.version
if ($release.Split('-')[0] -cne $version.version -or
    $version.packs.'NativeAOT.OpenOrbis.Templates'.version -cne $release -or
    (git -C $Runtime rev-parse HEAD) -cne $lock.runtime -or
    (& "$ilc/bin/ilc/ilc.exe" --version) -cne "$product+$($lock.runtime)") {
    throw 'Expected matching OpenOrbis manifest, packs, runtime and ILC.'
}
$stamp = Get-Content -LiteralPath "$Artifacts/native/obj/runtime_version.h" -Raw
if ($stamp.Trim() -cne "#define RuntimeProductVersion $product+$($lock.runtime.Substring(0,12))") {
    throw 'The native archive was built with a different product version.'
}
foreach ($file in 'System.Private.CoreLib','System.Private.Reflection.Execution','System.Private.TypeLoader',
                  'System.Private.StackTraceMetadata','System.Security.Cryptography') {
    $dll = if ($file -eq 'System.Security.Cryptography') { "$framework/lib/net11.0/$file.dll" }
           else { "$ilc/private/bin/$file.dll" }
    if ((Get-Item -LiteralPath $dll).VersionInfo.ProductVersion -cne "$product+$($lock.runtime)") {
        throw "Unexpected version for $file. Rebuild the private libraries."
    }
}
$bindingsVersion = (Get-Item -LiteralPath "$Artifacts/bindings/lib/OpenOrbis.Bindings.dll").VersionInfo.ProductVersion
if ($bindingsVersion.Split('+')[0] -cne $release) { throw "Unexpected bindings version $bindingsVersion." }
$auditor = "$repo/tools/OrbisAudit"
dotnet build "$auditor/OrbisAudit.csproj" -c Release -p:RestoreLockedMode=true -p:NuGetAudit=false
$nuget = $env:NUGET_PACKAGES ?? (Join-Path $HOME '.nuget/packages')
foreach ($dir in 'eng','ilc','audit','bindings','framework/native','framework/lib/net11.0','runtime','notices') {
    New-Item -ItemType Directory -Force "$pack/$dir" | Out-Null
}
Copy-Item "$repo/Sdk" -Recurse -Destination $pack
Copy-Item "$PSScriptRoot/pkg-tools.ps1" "$pack/eng"
Copy-Item "$Artifacts/bindings/lib/OpenOrbis.Bindings.dll","$Artifacts/bindings/lib/OpenOrbis.Bindings.xml" "$pack/bindings"
Copy-Item "$Artifacts/bindings/modules.json","$Artifacts/bindings/coverage.csv" "$pack/bindings"
# Audit the staged DLL itself. A stale generated source can add imports which
# aren't present in the current coverage or linker map.
$bin = Split-Path (Get-Command clang.exe -CommandType Application | Select-Object -First 1).Source
python -B "$PSScriptRoot/bindings-audit/audit.py" --assembly "$pack/bindings/OpenOrbis.Bindings.dll" `
    --coverage "$pack/bindings/coverage.csv" --modules "$pack/bindings/modules.json" --out "$stage/bindings-audit" --llvm-bin $bin
Copy-Item "$stage/bindings-audit/coverage.md","$stage/bindings-audit/imports.csv","$stage/bindings-audit/report.json" "$pack/bindings"
Copy-Item "$PSScriptRoot/compile.ps1","$PSScriptRoot/check-toolchain.ps1","$PSScriptRoot/link.ps1","$PSScriptRoot/orbis-linker.ps1","$PSScriptRoot/versions.json","$PSScriptRoot/ilc/ilc.lock.json" "$pack/eng"
Copy-Item "$ilc/bin/ilc/*.dll","$ilc/bin/ilc/ilc.exe","$ilc/bin/ilc/ilc.*.json" "$pack/ilc"
Copy-Item "$auditor/bin/Release/net11.0/*.dll","$auditor/bin/Release/net11.0/*.json" "$pack/audit"
Copy-Item "$Artifacts/native/libNativeAOT.OpenOrbis.a" "$pack/runtime"
Copy-Item "$Artifacts/icu/libGlobalization.OpenOrbis.a" "$pack/runtime"
Copy-Item "$Artifacts/icu/LICENSE-ICU.txt" "$pack/notices"
Copy-Item "$framework/lib/net11.0/*.dll" "$pack/framework/lib/net11.0"
foreach ($name in 'CoreLib','Reflection.Execution','TypeLoader','StackTraceMetadata') {
    Copy-Item "$ilc/private/bin/System.Private.$name.dll" "$pack/framework/native"
}
Copy-Item "$ilc/pack/*.TXT" "$pack/notices"
Copy-Item "$Runtime/src/native/external/llvm-libunwind/LICENSE.TXT" "$pack/notices/llvm-libunwind.txt"
Copy-Item "$Runtime/LICENSE.TXT" "$pack/notices/dotnet-runtime.txt"
Copy-Item "$repo/NOTICE.md" "$pack/notices/NOTICE.md"
Copy-Item "$env:OO_PS4_TOOLCHAIN/LICENSE" "$pack/notices/openorbis.txt"
Copy-Item "$repo/workload/README.md" $pack
Copy-Item "$nuget/iced/1.21.0/LICENSE.txt" "$pack/notices/iced.txt"
[xml]$spec = Get-Content -LiteralPath "$repo/workload/NativeAOT.OpenOrbis.Sdk.nuspec" -Raw
$files = $spec.DocumentElement.SelectSingleNode("*[local-name()='files']")
foreach ($entry in (Get-ChildItem -File -Recurse -LiteralPath $pack | Sort-Object FullName)) {
    $node = $spec.CreateElement('file', $spec.DocumentElement.NamespaceURI)
    $node.SetAttribute('src', $entry.FullName)
    $target = [IO.Path]::GetRelativePath($pack, $entry.DirectoryName)
    $node.SetAttribute('target', $(if ($target -eq '.') { '' } else { $target }))
    [void]$files.AppendChild($node)
}
$spec.Save("$stage/NativeAOT.OpenOrbis.Sdk.nuspec")
foreach ($dir in 'packages','workload','eng') { New-Item -ItemType Directory -Force "$kit/$dir" | Out-Null }
dotnet pack "$stage/NativeAOT.OpenOrbis.Sdk.nuspec" -o "$kit/packages"
dotnet pack "$repo/workload/NativeAOT.OpenOrbis.Templates.nuspec" -o "$kit/packages"
Copy-Item "$repo/workload/WorkloadManifest.*" "$kit/workload"
Copy-Item "$repo/workload/install.ps1","$repo/workload/activate.ps1","$repo/workload/README.md","$repo/NOTICE.md" $kit
foreach ($file in 'setup.ps1','check-toolchain.ps1','versions.json','shadps4.lock.json','install-shadps4.ps1','run-shadps4.ps1','pkg-tools.ps1') {
    Copy-Item "$PSScriptRoot/$file" "$kit/eng"
}
$hashes = [ordered]@{}
foreach ($item in $version.packs.PSObject.Properties) {
    $name = "$($item.Name).$($item.Value.version).nupkg"
    $archive = [IO.Compression.ZipFile]::OpenRead("$kit/packages/$name")
    try {
        $required = if ($item.Value.kind -eq 'sdk') {
            'Sdk/Sdk.props','Sdk/Publish.targets','Sdk/publish.ps1','Sdk/package.ps1','eng/pkg-tools.ps1',
            'ilc/ilc.exe','runtime/libNativeAOT.OpenOrbis.a','bindings/OpenOrbis.Bindings.dll','bindings/modules.json',
            'runtime/libGlobalization.OpenOrbis.a','notices/LICENSE-ICU.txt'
        } else { 'content/.template.config/template.json','content/OpenOrbisApp.csproj' }
        foreach ($path in $required) {
            if (!$archive.GetEntry($path)) { throw "Missing $path in $name" }
        }
    } finally { $archive.Dispose() }
    $hashes[$name] = (Get-FileHash -LiteralPath "$kit/packages/$name").Hash
}
$hashes | ConvertTo-Json | Set-Content -LiteralPath "$kit/packages/sha256.json" -Encoding utf8NoBOM
Write-Host "Install from $kit/install.ps1"
