#requires -Version 7.3
[CmdletBinding()]
param(
    [string]$Sdk = $env:OPENORBIS_SDK,
    [switch]$Installed,
    [string]$Out = "$PSScriptRoot/../artifacts/rejections/$(Get-Date -Format yyyyMMdd-HHmmssfff)"
)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
if ($Installed) {
    if ($Sdk -or $env:OO_PS4_TOOLCHAIN) { throw 'Run -Installed in a fresh shell without activate.ps1.' }
} else {
    if (!$Sdk) { throw 'Pass -Installed for the current dotnet, or -Sdk for the isolated SDK.' }
    . "$Sdk/activate.ps1"
}
$root = Split-Path -Parent (Get-Command dotnet -CommandType Application | Select-Object -First 1).Source
if (Test-Path -LiteralPath $Out) { throw "Use a new test directory: $Out" }
$Out = (New-Item -ItemType Directory $Out).FullName
$project = "$Out/Test"
dotnet new openorbis -o $project -n Test
Push-Location $project
try {
    dotnet build -c Release -p:NuGetAudit=false
    $template = Get-Content Test.csproj -Raw
    $results = [Collections.Generic.List[object]]::new()
    function Test-RejectedCommand([string]$Name, [string]$Expected, [string]$Command, [string[]]$Options) {
        $PSNativeCommandUseErrorActionPreference = $false
        & $Command @Options *>&1 | Out-File "$Out/$Name.log" -Encoding utf8NoBOM
        $code = $LASTEXITCODE
        if (!$code -or !(Select-String -SimpleMatch $Expected -LiteralPath "$Out/$Name.log")) {
            throw "Expected '$Expected' from $Name. See $Out/$Name.log (exit $code)."
        }
        if ((Test-Path "$Out/publish/eboot.bin") -or (Test-Path "$Out/publish/*.pkg") -or (Test-Path "$Out/invalid.o")) {
            throw "Invalid configuration produced an output: $Name"
        }
        $results.Add([ordered]@{ test=$Name; exit=$code; diagnostic=$Expected })
        $results | ConvertTo-Json -AsArray | Set-Content "$Out/result.json" -Encoding utf8NoBOM
        Write-Host "PASS $Name rejected with exit $code"
    }
    $publish = @('publish','-c','Release','-o',"$Out/publish", '--no-restore')
    Test-RejectedCommand 'format' 'Set OpenOrbisFormat to Pkg' dotnet ($publish + '-p:OpenOrbisFormat=Zip')
    Test-RejectedCommand 'title-id' 'OpenOrbisTitleId needs' dotnet ($publish + '-p:OpenOrbisTitleId=short')
    Test-RejectedCommand 'content-id' 'must contain the same OpenOrbisTitleId' dotnet ($publish + @(
        '-p:OpenOrbisTitleId=DEMO00001','-p:OpenOrbisContentId=IV0000-DEMO00002_00-EXAMPLE000000000'))
    Test-RejectedCommand 'package-version' 'OpenOrbisVersion in NN.NN format' dotnet ($publish + '-p:OpenOrbisVersion=1.2.3')
    Test-RejectedCommand 'title-length' '127 UTF-8 bytes' dotnet ($publish + ('-p:OpenOrbisTitle=' + '测' * 43))
    Set-Content -LiteralPath 'asset.txt' -Value 'fixture'
    foreach ($case in @(
        @('non-ascii','images/图.png','ASCII package path'),
        @('escape','../escape.txt','Unsafe OpenOrbis package path'),
        @('reserved','sce_sys/param.sfo','Reserved OpenOrbis package path'))) {
        $item = '<ItemGroup><None Update="asset.txt" TargetPath="' + $case[1] + '" CopyToPublishDirectory="Always" /></ItemGroup>'
        $template.Replace('</Project>',"$item</Project>") | Set-Content -LiteralPath Test.csproj
        Test-RejectedCommand $case[0] $case[2] dotnet $publish
    }
    $template | Set-Content -LiteralPath Test.csproj
    $nonconcurrent = 'OpenOrbis supports non-concurrent workstation GC only.'
    Test-RejectedCommand 'server' $nonconcurrent dotnet ($publish + '-p:ServerGarbageCollection=true')
    Test-RejectedCommand 'concurrent' $nonconcurrent dotnet ($publish + '-p:ConcurrentGarbageCollection=true')
    Test-RejectedCommand 'globalization' 'only supports invariant globalization' dotnet ($publish + '-p:InvariantGlobalization=false')
    Test-RejectedCommand 'platform' 'OpenOrbis supports only x64' dotnet ($publish + '-p:PlatformTarget=x86')
    Test-RejectedCommand 'rid' 'Omit RID' dotnet ($publish + @('-r','linux-x64'))
    Test-RejectedCommand 'region' 'power of two in MiB' dotnet ($publish + '-p:OpenOrbisGcRegionSizeMiB=96')
    $template.Replace('</Project>','<ItemGroup><OpenOrbisModule Include="SceMissingLibraryForTest" /></ItemGroup></Project>') | Set-Content Test.csproj
    Test-RejectedCommand 'module' 'Unknown OpenOrbis import library' dotnet $publish
    $template | Set-Content Test.csproj
    $manifest = Get-Content -LiteralPath "$PSScriptRoot/../workload/WorkloadManifest.json" -Raw | ConvertFrom-Json
    $version = $manifest.packs.'NativeAOT.OpenOrbis.Sdk'.version
    $ilc = "$root/packs/NativeAOT.OpenOrbis.Sdk/$version/ilc/ilc.exe"
    $common = @("$project/bin/Release/net11.0-openorbis/Test.dll","-o:$Out/invalid.o",'--targetos:openorbis','--noinlinetls','--max-vectort-bitwidth:128')
    Test-RejectedCommand 'arm64' 'OpenOrbis requires --targetarch:x64' $ilc ($common + @('--targetarch:arm64','--instruction-set:base,-optimistic'))
    Test-RejectedCommand 'native-isa' 'OpenOrbis requires --instruction-set:base,-optimistic' $ilc ($common + @('--targetarch:x64','--instruction-set:native'))
    @(
        'using System.Runtime.InteropServices;'
        '[DllImport("__Internal")] static extern int absent_test_symbol();'
        'return absent_test_symbol();'
    ) | Set-Content Program.cs
    Test-RejectedCommand 'unresolved' 'undefined symbol: absent_test_symbol' dotnet $publish
} finally { Pop-Location }
