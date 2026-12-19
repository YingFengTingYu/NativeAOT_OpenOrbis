#requires -Version 7
param(
    [Parameter(Mandatory)][string]$Root,
    [ValidateSet("Smoke","GcStress","SystemProbe","NullChecks","Arithmetic","Delegates","PlatformProbe","ExtraProbe","TailDispatch","HashProbe")][string]$Probe = "Smoke",
    [string]$Ilc,
    [string]$Pack,
    [string]$Object
)
$ErrorActionPreference = 'Stop'
$Root = [IO.Path]::GetFullPath($Root, $PWD.ProviderPath)
if (!$Ilc) { $Ilc = "$Root/bin/ilc/ilc.exe" }
if (!$Pack) { $Pack = "$Root/pack/runtimes/linux-x64" }
if (!$Object) { $Object = "$Root/$Probe.o" }
$Object = [IO.Path]::GetFullPath($Object, $PWD.ProviderPath)
dotnet build "$PSScriptRoot/$Probe/$Probe.csproj" -c Release -p:NuGetAudit=false "-p:BaseIntermediateOutputPath=$Root/obj/$Probe/" -o "$Root/bin/$Probe"
if ($LASTEXITCODE) { throw 'Managed probe build failed' }
& "$PSScriptRoot/../compile.ps1" -Ilc $Ilc -Pack $Pack -InputAssembly "$Root/bin/$Probe/$Probe.dll" -Object $Object
Get-FileHash -LiteralPath $Object
