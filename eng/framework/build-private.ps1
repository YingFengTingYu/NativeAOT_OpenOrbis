#requires -Version 7.3
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Runtime,
    [Parameter(Mandatory)][string]$Output,
    [string]$Destination,
    [ValidateRange(1,64)][int]$Jobs = 3
)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$lock = Get-Content "$PSScriptRoot/../versions.json" -Raw | ConvertFrom-Json
$Runtime = (Resolve-Path -LiteralPath $Runtime).Path
$Output = (New-Item -ItemType Directory -Path $Output -Force).FullName
if ($Destination) { $Destination = [IO.Path]::GetFullPath($Destination, $PWD.ProviderPath) }
$gen = (New-Item -ItemType Directory -Path "$Output/generated" -Force).FullName
$commit = git -C $Runtime rev-parse HEAD
if ($commit -ne $lock.runtime) { throw "Unexpected dotnet/runtime commit $commit" }
git -C $Runtime diff --quiet HEAD -- src/coreclr/nativeaot src/coreclr/tools/Common src/coreclr/System.Private.CoreLib src/libraries/Common src/libraries/System.Private.CoreLib src/libraries/System.Reflection.Metadata
$native = "$Runtime/src/coreclr/nativeaot"
$libs = "$Runtime/src/libraries"
$shared = "$libs/System.Private.CoreLib/src"
Push-Location $Output
try {
    if ((dotnet --version) -ne $lock.sdk) { throw "Expected .NET SDK $($lock.sdk)" }
    if ((clang --version | Select-Object -First 1) -notlike "*$($lock.llvm.version)*") { throw "Expected clang $($lock.llvm.version)" }
    $dotnet = Split-Path -Parent (Get-Command dotnet).Source
    $interop = "$dotnet/packs/Microsoft.NETCore.App.Ref/11.0.1/analyzers/dotnet/cs"
    # /publicsign keeps the strong-name identity required by framework references.
    # No signing secret is used. The output identifies this community build.
    $corelib = "$dotnet/shared/Microsoft.NETCore.App/11.0.1/System.Private.CoreLib.dll"
    $identity = [Reflection.AssemblyName]::GetAssemblyName($corelib)
    if ([Convert]::ToHexString($identity.GetPublicKeyToken()) -ne '7CEC85D7BEA7798E') { throw 'Unexpected CoreLib token' }
    [IO.File]::WriteAllBytes("$gen/public.snk",$identity.GetPublicKey())

    clang -x c++ -E -P -DHOST_64BIT -DUNIX_AMD64_ABI -DHOST_AMD64 -DTARGET_AMD64 "-I$native/Runtime/amd64" "$native/Runtime.Base/src/AsmOffsets.cspp" -o "$gen/AsmOffsets.cs"
    $offsets = Get-Content "$gen/AsmOffsets.cs" -Raw
    if ($offsets -notmatch 'SIZEOF__ExInfo = 0x190;' -or $offsets -notmatch 'SIZEOF__StackFrameIterator = 0x168;') { throw 'Unexpected NativeAOT x64 Unix assembly offsets' }

    # Only generated copies are edited. No Linux/FreeBSD TARGET_* macro is set.
    $os = Get-Content "$shared/System/OperatingSystem.cs" -Raw
    if (!$os.Contains('#elif TARGET_LINUX')) { throw 'Unexpected OperatingSystem.cs platform declarations' }
    $os.Replace('#elif TARGET_LINUX', "#elif TARGET_OPENORBIS`n        `"OPENORBIS`"`n#elif TARGET_LINUX") | Set-Content "$gen/OperatingSystem.cs"
    $rng = Get-Content "$libs/Common/src/Interop/Unix/System.Native/Interop.GetRandomBytes.cs" -Raw
    if (!$rng.Contains('throw new CryptographicException();')) { throw 'Unexpected secure random contract' }
    $rng.Replace('throw new CryptographicException();', 'throw new System.PlatformNotSupportedException("A secure random source is unavailable on OpenOrbis.");') | Set-Content "$gen/Interop.GetRandomBytes.cs"

    # Materialize the NativeAOT/x64 subset of the runtime's ILLink and SR build tasks.
    function Get-LinkBody([string]$Path) { ([xml](Get-Content -LiteralPath $Path -Raw)).linker.InnerXml }
    $attrs = (Get-LinkBody "$native/System.Private.CoreLib/src/ILLink/ILLink.LinkAttributes.xml") + (Get-LinkBody "$shared/ILLink/ILLink.LinkAttributes.Shared.xml")
    "<linker>$attrs</linker>" | Set-Content "$gen/ILLink.LinkAttributes.xml"
    $subs = Get-LinkBody "$native/System.Private.CoreLib/src/ILLink/ILLink.Substitutions.Unix.xml"
    foreach ($part in 'Shared','LittleEndian','64bit','NoArmIntrinsics','NoWasmIntrinsics') {
        $subs += Get-LinkBody "$shared/ILLink/ILLink.Substitutions.$part.xml"
    }
    foreach ($name in 'System.Private.CoreLib','System.Private.TypeLoader','System.Private.Reflection.Execution') {
        $core = $name -eq 'System.Private.CoreLib'
        $resource = if ($core) { "$name.Strings" } else { "FxResources.$name.SR" }
        $source = if ($core) { $shared } else { "$native/$name/src" }
        $keys = ([xml](Get-Content "$source/Resources/Strings.resx" -Raw)).root.data.name
        $members = foreach ($key in $keys) {
            if ($key -notmatch '^\w+$') { throw "Invalid resource key $key" }
            '        internal static string {0} => GetResourceString("{0}");' -f $key
        }
        @"
#nullable enable
namespace System
{
    internal static partial class SR
    {
        private static global::System.Resources.ResourceManager? s_resourceManager;
        internal static global::System.Resources.ResourceManager ResourceManager =>
            s_resourceManager ??= new global::System.Resources.ResourceManager("$resource", typeof(SR).Assembly);
$($members -join "`n")
    }
}
"@ | Set-Content "$gen/$name.SR.cs"
        $body = if ($core) { $subs } else { '' }
        $xml = foreach ($value in 'true','false') {
            $remove = if ($value -eq 'true') { '<resource name="' + $resource + '.resources" action="remove" />' } else { '' }
            @"
<assembly fullname="$name" feature="System.Resources.UseSystemResourceKeys" featurevalue="$value">
  $remove
  <type fullname="System.SR">
    <method signature="System.Boolean UsingResourceKeys()" body="stub" value="$value" />
    <method signature="System.Boolean GetUsingResourceKeysSwitchValue()" body="stub" value="$value" />
  </type>
</assembly>
"@
        }
        "<linker>$body$xml</linker>" | Set-Content "$gen/$name.Substitutions.xml"
    }

    $options = @('-c','Release',"-m:$Jobs","-p:RuntimeSource=$Runtime","-p:FrameworkRoot=$Output","-p:RestorePackagesPath=$Output/packages",'--source',$gen)
    dotnet build "$PSScriptRoot/Generators.csproj" @options "-p:BaseIntermediateOutputPath=$Output/obj/generators/"
    $project = "$native/System.Private.StackTraceMetadata/src/System.Private.StackTraceMetadata.csproj"
    dotnet build $project @options "-p:DirectoryBuildPropsPath=$PSScriptRoot/Private.props" "-p:DirectoryBuildTargetsPath=$PSScriptRoot/Private.targets" "-p:RuntimeCommit=$commit" "-p:InteropDir=$interop"
    $files = foreach ($suffix in 'CoreLib','TypeLoader','Reflection.Execution','StackTraceMetadata') {
        $name = "System.Private.$suffix"
        $path = "$Output/bin/$name.dll"
        $id = [Reflection.AssemblyName]::GetAssemblyName($path)
        if ($id.FullName -ne "$name, Version=11.0.0.0, Culture=neutral, PublicKeyToken=7cec85d7bea7798e") {
            throw "Unexpected framework identity $($id.FullName)"
        }
        $path
    }
    if ($Destination) {
        New-Item -ItemType Directory -Path $Destination -Force | Out-Null
        Copy-Item -LiteralPath $files -Destination $Destination -Force
    }
    Get-FileHash -LiteralPath $files
} finally { Pop-Location }
