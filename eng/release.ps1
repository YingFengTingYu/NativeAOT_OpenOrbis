#requires -Version 7.3
[CmdletBinding()]
param(
    [string] $Artifacts = "$PSScriptRoot/../artifacts",
    [string] $Destination
)
$ErrorActionPreference = 'Stop'
$Artifacts = (Resolve-Path -LiteralPath $Artifacts).Path
$kit = "$Artifacts/kit"
$manifest = Get-Content "$kit/workload/WorkloadManifest.json" -Raw | ConvertFrom-Json
$hashes = Get-Content "$kit/packages/sha256.json" -Raw | ConvertFrom-Json -AsHashtable
$version = $manifest.packs.'NativeAOT.OpenOrbis.Sdk'.version
$paths = @('install.ps1','activate.ps1','README.md','NOTICE.md','packages/sha256.json',
    'eng/check-toolchain.ps1','eng/setup.ps1','eng/install-shadps4.ps1','eng/shadps4.lock.json',
    'eng/versions.json','eng/run-shadps4.ps1','eng/pkg-tools.ps1','workload/WorkloadManifest.json','workload/WorkloadManifest.targets')
foreach ($pack in $manifest.packs.PSObject.Properties) {
    $name = "$($pack.Name).$($pack.Value.version).nupkg"
    if ($hashes[$name] -ne (Get-FileHash -LiteralPath "$kit/packages/$name").Hash) {
        throw "Mismatched kit package: $name"
    }
    $paths += "packages/$name"
}
if (!$Destination) { $Destination = "$Artifacts/release" }
$Destination = (New-Item -ItemType Directory -Force $Destination).FullName
$filename = "NativeAOT_OpenOrbis-$version-win-x64.zip"
$file = "$Destination/$filename"
$partial = "$file.$([Guid]::NewGuid().ToString('N')).partial"
$zip = [IO.Compression.ZipFile]::Open($partial, [IO.Compression.ZipArchiveMode]::Create)
try {
    foreach ($relative in ($paths | Sort-Object)) {
        $entry = $zip.CreateEntry($relative)
        $entry.LastWriteTime = [DateTimeOffset]::new(2000,1,1,0,0,0,[TimeSpan]::Zero)
        $inputFile = [IO.File]::OpenRead("$kit/$relative")
        try {
            $outputFile = $entry.Open()
            try { $inputFile.CopyTo($outputFile) } finally { $outputFile.Dispose() }
        } finally { $inputFile.Dispose() }
    }
} finally { $zip.Dispose() }
[IO.File]::Move($partial, $file, $false)
$hash = (Get-FileHash -LiteralPath $file).Hash.ToLowerInvariant()
"$hash  $filename" | Set-Content -LiteralPath "$file.sha256" -Encoding ascii
# Build both installer pins from this archive. Never edit the checkout when
# reproducing a kit, since locally rebuilt NuGet packages can have new hashes.
$bootstrap = [IO.File]::ReadAllText("$PSScriptRoot/../install-openorbis.ps1").Replace([string][char]13,'')
if (!$bootstrap.Contains(('$version = ''{0}''' -f $version))) { throw 'Installer and pack versions differ.' }
$pins = @{ zipDigest=$hash; templateDigest=$hashes["NativeAOT.OpenOrbis.Templates.$version.nupkg"] }
foreach ($key in $pins.Keys) {
    $pattern = '(?m)^\$' + $key + " = '[0-9a-fA-F]{64}'$"
    if ([regex]::Matches($bootstrap,$pattern).Count -ne 1) { throw "Expected one installer pin for $key." }
    $bootstrap = [regex]::Replace($bootstrap,$pattern,('$$' + $key + " = '$($pins[$key])'"))
}
$installer = "$Destination/install-openorbis.ps1"
[IO.File]::WriteAllText($installer,$bootstrap,[Text.UTF8Encoding]::new($false))
$digest = (Get-FileHash -LiteralPath $installer).Hash.ToLowerInvariant()
"$digest  install-openorbis.ps1" | Set-Content -LiteralPath "$installer.sha256" -Encoding ascii
Write-Host "Release archive $file"
Get-Content "$file.sha256"
