#requires -Version 7.3
[CmdletBinding()]
param(
    [Parameter(Mandatory)] [string]$Zip,
    [Parameter(Mandatory)] [string]$Out,
    [string]$ToolchainCache = "$env:LOCALAPPDATA/NativeAOT_OpenOrbis/tools"
)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$Zip = (Resolve-Path -LiteralPath $Zip).Path
$hash = (Get-Content -LiteralPath "$Zip.sha256").Split()[0]
if ($hash -ne (Get-FileHash -LiteralPath $Zip).Hash) { throw 'Release ZIP checksum mismatch.' }
if (Test-Path -LiteralPath $Out) { throw "Choose a new directory: $Out" }
$Out = (New-Item -ItemType Directory $Out).FullName
Expand-Archive -LiteralPath $Zip -DestinationPath "$Out/kit"
& "$Out/kit/install.ps1" -Root "$Out/sdk" -ToolchainCache $ToolchainCache -WithEmulator
. "$Out/sdk/activate.ps1"
$work = (New-Item -ItemType Directory "$Out/用户 工程").FullName
Push-Location -LiteralPath $work
try {
    dotnet workload list
    dotnet new openorbis -n HelloPS4
    dotnet publish ./HelloPS4 -c Release -o ./out
    & "$Out/sdk/run-shadps4.ps1" ./out/HelloPS4.pkg -Expect 'Hello from HelloPS4!' -Output "$Out/hello"
    dotnet new openorbis -n Timed
    @"
using OpenOrbis;

if (args is not ["--frames", "180", "test with spaces"]) return 2;
Console.WriteLine("Arguments preserved");
var start = Kernel.sceKernelGetProcessTime();
if (Kernel.sceKernelUsleep(2000) != 0) return 1;
var elapsed = Kernel.sceKernelGetProcessTime() - start;
Console.WriteLine(`$"Elapsed {elapsed} us");
return elapsed > 0 ? 0 : 3;
"@ | Set-Content -LiteralPath Timed/Program.cs -Encoding utf8NoBOM
    Set-Location Timed
    dotnet publish -p:OpenOrbisFormat=Eboot
    & "$Out/sdk/run-shadps4.ps1" ./bin/Release/net11.0-openorbis/publish/eboot.bin `
        -GameArguments @('--frames','180','test with spaces') -Expect @('Arguments preserved','Elapsed ') -Output "$Out/timed"
} finally { Pop-Location }
Write-Host "Release verification passed. See $Out"
