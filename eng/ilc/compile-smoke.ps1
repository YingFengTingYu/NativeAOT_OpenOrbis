#requires -Version 7
param(
    [Parameter(Mandatory)][string]$Root,
    [ValidateSet("Smoke","GcStress","SystemProbe")][string]$Probe = "Smoke",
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
$arguments = @(
    "$Root/bin/$Probe/$Probe.dll"
    "-o:$Object"
    "-r:$Pack/native/*.dll"
    "-r:$Pack/lib/net11.0/*.dll"
    '--targetos:openorbis'
    '--targetarch:x64'
    '--instruction-set:base,-optimistic'
    '--max-vectort-bitwidth:128'
    '--noinlinetls'
    '--parallelism:4'
    '--dehydrate'
    '-O'
    '--generateunmanagedentrypoints:System.Private.CoreLib,HIDDEN'
    '--initassembly:System.Private.CoreLib'
    '--initassembly:System.Private.StackTraceMetadata'
    '--initassembly:System.Private.TypeLoader'
    '--initassembly:System.Private.Reflection.Execution'
    '--directpinvoke:System.Native'
    '--directpinvoke:__Internal'
    '--runtimeknob:System.GC.RegionRange=536870912'
    '--runtimeknob:System.GC.Concurrent=false'
    '--runtimeknob:System.GC.Server=false'
    '--runtimeknob:RUNTIME_IDENTIFIER=openorbis-x64'
    '--stacktracedata:frames'
    '--scanreflection'
    '--methodbodyfolding:generic'
)
foreach ($setting in 'System.Diagnostics.Tracing.EventSource.IsSupported=false','System.Globalization.Invariant=true',
        'System.Globalization.PredefinedCulturesOnly=true','System.Diagnostics.Debugger.IsSupported=false',
        'System.Runtime.CompilerServices.RuntimeFeature.IsDynamicCodeSupported=false',
        'System.Runtime.InteropServices.BuiltInComInterop.IsSupported=false',
        'System.Runtime.InteropServices.EnableConsumingManagedCodeFromNativeHosting=false',
        'System.Reflection.Metadata.MetadataUpdater.IsSupported=false','System.StartupHookProvider.IsSupported=false') {
    $arguments += "--feature:$setting"
    $arguments += "--runtimeknob:$setting"
}
$arguments | Set-Content "$Object.rsp" -Encoding utf8NoBOM
& $Ilc "@$Object.rsp"
if ($LASTEXITCODE) { throw 'Managed probe ILC failed' }
Get-FileHash -LiteralPath $Object



