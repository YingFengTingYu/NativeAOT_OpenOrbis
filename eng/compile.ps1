#requires -Version 7.3
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Ilc,
    [Parameter(Mandatory)][string]$Pack,
    [Parameter(Mandatory)][string]$InputAssembly,
    [Parameter(Mandatory)][string]$Object,
    [string[]]$References = @(),
    [string[]]$Direct = @(),
    [switch]$ConcurrentGC,
    [switch]$UseIcu,
    [ValidateRange(64,4096)][int]$RegionMiB = 512
)
$ErrorActionPreference = 'Stop'
if (($RegionMiB -band ($RegionMiB-1)) -ne 0) { throw 'The OpenOrbis GC region size must be a power of two in MiB.' }
$InputAssembly = (Resolve-Path -LiteralPath $InputAssembly).Path
$Object = [IO.Path]::GetFullPath($Object, $PWD.ProviderPath)
$Pack = (Resolve-Path -LiteralPath $Pack).Path
$arguments = @(
    $InputAssembly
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
    "--runtimeknob:System.GC.RegionRange=$([long]$RegionMiB*1MB)"
    "--runtimeknob:System.GC.Concurrent=$($ConcurrentGC.ToString().ToLowerInvariant())"
    '--runtimeknob:System.GC.Server=false'
    '--runtimeknob:RUNTIME_IDENTIFIER=openorbis-x64'
    '--stacktracedata:frames'
    '--scanreflection'
    '--methodbodyfolding:generic'
)
foreach ($ref in ($References | Sort-Object -Unique)) {
    $ref = (Resolve-Path -LiteralPath $ref).Path
    if ($ref -eq $InputAssembly) { continue }
    $filename = [IO.Path]::GetFileName($ref)
    if ((Test-Path -LiteralPath "$Pack/lib/net11.0/$filename") -or (Test-Path -LiteralPath "$Pack/native/$filename")) {
        throw "Application reference would override an OpenOrbis framework assembly: $filename"
    }
    try { [void][Reflection.AssemblyName]::GetAssemblyName($ref) }
    catch { throw "Cannot use a desktop native binary in an OpenOrbis publish: $ref" }
    $arguments += "-r:$ref"
}
foreach ($name in ($Direct | Sort-Object -Unique)) {
    if ($name -notmatch '^[a-zA-Z0-9_.-]+(![a-zA-Z0-9_]+)?$') { throw "Invalid direct P/Invoke name: $name" }
    $arguments += "--directpinvoke:$name"
}
if ($UseIcu) { $arguments += '--directpinvoke:System.Globalization.Native' }
foreach ($setting in 'System.Diagnostics.Tracing.EventSource.IsSupported=false',"System.Globalization.Invariant=$((!$UseIcu).ToString().ToLowerInvariant())",
        'System.Globalization.PredefinedCulturesOnly=true','System.Diagnostics.Debugger.IsSupported=false',
        'System.Runtime.CompilerServices.RuntimeFeature.IsDynamicCodeSupported=false',
        'System.ComponentModel.TypeDescriptor.IsComObjectDescriptorSupported=false',
        'System.Runtime.InteropServices.BuiltInComInterop.IsSupported=false',
        'System.Runtime.InteropServices.EnableConsumingManagedCodeFromNativeHosting=false',
        'System.Reflection.Metadata.MetadataUpdater.IsSupported=false','System.StartupHookProvider.IsSupported=false') {
    $arguments += "--feature:$setting"
    $arguments += "--runtimeknob:$setting"
}
$arguments | Set-Content -LiteralPath "$Object.rsp" -Encoding utf8NoBOM
& $Ilc "@$Object.rsp"
if ($LASTEXITCODE) { throw 'OpenOrbis NativeAOT compilation failed.' }
