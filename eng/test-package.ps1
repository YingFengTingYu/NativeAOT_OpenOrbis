#requires -Version 7.3
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Out,
    [string]$Sdk = $env:OPENORBIS_SDK,
    [string]$Emulator = $env:SHADPS4
)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
if ($Sdk) { . "$Sdk/activate.ps1" }
if (!$Emulator) { $Emulator = $env:SHADPS4 }
. "$PSScriptRoot/pkg-tools.ps1"
$tool = Get-OpenOrbisPkgTool $env:OO_PS4_TOOLCHAIN
if (Test-Path -LiteralPath $Out) { throw "Use a fresh test directory: $Out" }
$Out = (New-Item -ItemType Directory -Path $Out).FullName
$parent = [IO.Directory]::CreateDirectory("$Out/用户 [demo]").FullName
Push-Location -LiteralPath $parent
try {
    dotnet new openorbis -n PackageTest
    Set-Location -LiteralPath PackageTest
    $project = (Get-Content -LiteralPath PackageTest.csproj -Raw).Replace('</Project>',@'
  <PropertyGroup>
    <OpenOrbisTitle>Demo &amp; 演示</OpenOrbisTitle>
    <OpenOrbisTitleId>DEMO21001</OpenOrbisTitleId>
    <OpenOrbisContentId>IV0000-DEMO21001_00-OPENORBISDEMO001</OpenOrbisContentId>
    <OpenOrbisVersion>02.10</OpenOrbisVersion>
  </PropertyGroup>
  <ItemGroup>
    <OpenOrbisLocalizedTitle Include="zh" Text="演示" />
    <None Update="文本.txt" Link="data/A &amp; B/sample.txt" CopyToPublishDirectory="PreserveNewest" />
    <None Update="ignore.txt" CopyToPublishDirectory="Never" />
  </ItemGroup>
</Project>
'@)
    Set-Content -LiteralPath PackageTest.csproj -Value $project -Encoding utf8NoBOM
    Set-Content -LiteralPath '文本.txt' -Value 'round-trip' -Encoding utf8NoBOM
    Set-Content -LiteralPath ignore.txt -Value 'not for publication'
    $pub = 'bin/Release/net11.0-openorbis/publish'
    $obj = 'obj/Release/net11.0-openorbis/openorbis'
    $data = 'data/A & B/sample.txt'
    $app = "$pub/PackageTest.pkg"
    dotnet publish | Tee-Object -LiteralPath "$Out/pkg.log"
    $outputs = @(Get-ChildItem -LiteralPath $pub -Recurse -File)
    if ($outputs.Count -ne 1 -or $outputs[0].Name -cne 'PackageTest.pkg') { throw 'Expected a single PKG.' }
    & "$PSScriptRoot/run-shadps4.ps1" $app -Emulator $Emulator -Expect 'Hello from PackageTest!' -Output "$Out/pkg"
    $dir = "$Out/pkg/package/uroot"
    $record = Get-Content -Raw -LiteralPath "$obj/package.json" | ConvertFrom-Json
    $source = Get-Content -Raw -LiteralPath "$Out/pkg/result.json" | ConvertFrom-Json
    if ($record.pkgSha256 -ne $source.packageSha256 -or $record.ebootSha256 -ne $source.imageSha256 -or
        $record.iconSha256 -ne (Get-FileHash -LiteralPath "$dir/sce_sys/icon0.png").Hash -or
        (Test-Path -LiteralPath "$dir/ignore.txt") -or (Get-FileHash -LiteralPath "$dir/$data").Hash -ne
        (Get-FileHash -LiteralPath '文本.txt').Hash) { throw 'Unexpected data in the extracted package.' }
    $sfo = Invoke-OpenOrbisPkgTool $tool @('sfo_listentries',"$dir/sce_sys/param.sfo")
    $expected = @{ TITLE='Demo & 演示'; TITLE_11='演示'; CONTENT_ID='IV0000-DEMO21001_00-OPENORBISDEMO001';
        TITLE_ID='DEMO21001'; APP_VER='02.10'; VERSION='02.10' }
    foreach ($entry in $expected.GetEnumerator()) {
        if (!($sfo -cmatch ('^'+$entry.Key+' : .+ = '+[regex]::Escape($entry.Value)+'$'))) {
            throw "Missing or incorrect SFO field $($entry.Key)"
        }
    }
    $sfo | Set-Content -LiteralPath "$Out/metadata.log" -Encoding utf8NoBOM
    Copy-Item -LiteralPath "$obj/package.json" -Destination $Out
    Set-Content -LiteralPath "$pub/unrelated.txt" -Value 'preserve'
    dotnet publish -p:OpenOrbisFormat=Eboot | Tee-Object -LiteralPath "$Out/eboot.log"
    if ((Test-Path -LiteralPath $app) -or !(Test-Path -LiteralPath "$pub/$data") -or
        !(Test-Path -LiteralPath "$pub/unrelated.txt")) { throw 'Unexpected loose file set.' }
    & "$PSScriptRoot/run-shadps4.ps1" "$pub/eboot.bin" -Emulator $Emulator -Expect 'Hello from PackageTest!' -Output "$Out/eboot"
    dotnet publish | Tee-Object -LiteralPath "$Out/again.log"
    if ((Test-Path -LiteralPath "$pub/eboot.bin") -or (Test-Path -LiteralPath "$pub/$data") -or
        !(Test-Path -LiteralPath "$pub/unrelated.txt")) { throw 'Unexpected file set after changing back to PKG.' }
    $final = Expand-OpenOrbisPackage $tool (Resolve-Path -LiteralPath $app).Path "$Out/again"
    if ((Test-Path -LiteralPath "$final/unrelated.txt") -or !(Test-Path -LiteralPath "$final/$data")) {
        throw 'PublishDir leaked into the PKG or the linked resource is missing.'
    }
    Write-Host 'PASS PKG metadata, content and Pkg -> Eboot -> Pkg in one publish directory'
} finally { Pop-Location }
