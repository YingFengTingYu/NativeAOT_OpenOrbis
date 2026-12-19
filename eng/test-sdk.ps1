#requires -Version 7.3
[CmdletBinding()]
param(
    [string]$Sdk = $env:OPENORBIS_SDK,
    [string]$Out = "$PSScriptRoot/../artifacts/sdk-tests/$(Get-Date -Format yyyyMMdd-HHmmssfff)",
    [string[]]$Probe,
    [switch]$Installed,
    [string]$Emulator,
    [string]$Objdump = 'llvm-objdump'
)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
if ($Installed) {
    if ($Sdk -or $env:OO_PS4_TOOLCHAIN) { throw 'Run -Installed in a fresh shell without activate.ps1.' }
    $runner = "$PSScriptRoot/run-shadps4.ps1"
} else {
    if (!$Sdk) { throw 'Pass -Installed for the current dotnet, or -Sdk for the isolated SDK.' }
    $Sdk = (Resolve-Path -LiteralPath $Sdk).Path
    . "$Sdk/activate.ps1"
    $runner = "$Sdk/run-shadps4.ps1"
}
$manifest = Get-Content -LiteralPath "$PSScriptRoot/../workload/WorkloadManifest.json" -Raw | ConvertFrom-Json
$run = @{}
if ($Emulator) { $run.Emulator = (Resolve-Path -LiteralPath $Emulator).Path }
$Out = (New-Item -ItemType Directory -Force $Out).FullName
if ($Installed) {
    $expected = [regex]::Escape("$($manifest.version)/11.0.100")
    $workload = @(dotnet workload list | Where-Object { $_ -match "^\s*openorbis\s+$expected\s+" })
    $template = @(dotnet new list openorbis | Where-Object { $_ -match '\sopenorbis\s+\[C#\]' })
    if ($workload.Count -ne 1 -or $template.Count -ne 1) { throw 'Missing OpenOrbis registration or template.' }
    [ordered]@{
        sdk = (dotnet --version)
        workload = ($workload[0].Trim() -replace '\s+', ' ')
        template = ($template[0].Trim() -replace '\s+', ' ')
        activated = $false
    } | ConvertTo-Json | Set-Content -LiteralPath "$Out/installed.json" -Encoding utf8NoBOM
}
$cases = [ordered]@{
    HelloPS4 = @("Hello from HelloPS4! .NET $($manifest.version)-openorbis", 'openorbis-x64', '16384 byte pages')
    GeneratedProbe = @('GENERATED kernel clock advanced','GENERATED gnm words=','GENERATED C# PASS exit=0')
    OneModule = @('SYSTEM SERVICE overlaid=', 'ONE MODULE PASS exit=0')
    BindingsProbe = @('BINDINGS UserService initial user is signed in','BINDINGS Pad connected=1',
        'BINDINGS SystemService language=', 'BINDINGS VideoOut resolution=1280x720',
        'BINDINGS AudioOut silent frames=512', 'BINDINGS PASS exit=0')
    Smoke = @('MANAGED entered','MANAGED methods PASS','MANAGED gc PASS','MANAGED thread tls PASS',
              'MANAGED exception PASS','MANAGED generic PASS','MANAGED callback PASS','MANAGED PASS exit=0')
    GcStress = @('POLL recursion PASS','POLL busy spin 8 GC PASS','POLL multi-entry 8 GC PASS','POLL PASS exit=0')
    BackgroundGC = @('BGC concurrent Gen2 collections and write barriers PASS','BGC PASS exit=0')
    HardwareArithmetic = @('HW.CS 28 integer faults caught, finally, thread and GC PASS','HW.CS PASS exit=0')
    Globalization = @('ICU.CS time zone ID, managed catch and finally PASS','ICU.CS locale data, normalization, collation, casing and parallel cultures PASS','ICU.CS PASS exit=0')
    Arithmetic = @('ARITH divide by zero PASS','ARITH signed division overflow PASS','ARITH checked overflow PASS','ARITH PASS exit=0')
    NullChecks = @('NULL SSE2 memory operands PASS','NULL matrix and object references PASS','NULL PASS exit=0')
    TailDispatch = @('TAIL direct and indirect PASS','TAIL generic virtual dispatch and delegates PASS','TAIL null receivers PASS','TAIL PASS exit=0')
    SystemProbe = @('SYSTEM.CS thread pool, timer and UTC PASS','SYSTEM.CS async file write, rename, copy and readback PASS','SYSTEM.CS PASS exit=0')
    Delegates = @('DELEGATES 1100 captured delegates and GC PASS','DELEGATES foreign thread, TLS and nested reverse call PASS','DELEGATES finalizer PASS','DELEGATES PASS exit=0')
    ExtraProbe = @('EXTRA.CS PASS exit=0')
    NetProbe = @('NET.CS IPv4 localhost and family detection PASS','NET.CS TCP cancellation, 64 round trips, polling and EOF PASS','NET.CS UDP datagram and sender endpoint PASS','NET.CS connection refused PASS','NET.CS PASS exit=0')
    HashProbe = @('HASH.CS PASS exit=0')
    EntropyProbe = @('ENTROPY.CS arguments preserved','ENTROPY.CS Guid v4, two 65539-byte reads and 8192 parallel GUIDs PASS','ENTROPY.CS PASS exit=0')
    PlatformProbe = @('PLATFORM rid=openorbis-x64','PLATFORM RandomNumberGenerator.Fill unsupported PASS','PLATFORM unsupported native cryptography PASS','PLATFORM PASS exit=0')
}
if (!$Probe) { $Probe = @($cases.Keys) }
foreach ($name in $Probe) {
    if (!$cases.Contains($name)) { throw "Unknown test: $name" }
    $project = "$Out/$name"
    if (Test-Path -LiteralPath $project) { throw "Choose a fresh output directory for $name" }
    dotnet new openorbis -n $name -o $project
    if ($name -ne 'HelloPS4') {
        Copy-Item -LiteralPath "$PSScriptRoot/ilc/$name/Program.cs" -Destination $project -Force
    }
    if ($name -notin 'OneModule','HelloPS4') {
        $file = "$project/$name.csproj"
        (Get-Content -Raw -LiteralPath $file).Replace('</PropertyGroup>','  <AllowUnsafeBlocks>true</AllowUnsafeBlocks></PropertyGroup>') |
            Set-Content -LiteralPath $file -Encoding utf8NoBOM
        if ($name -eq 'BackgroundGC') {
            (Get-Content -Raw -LiteralPath $file).Replace('</PropertyGroup>','<ConcurrentGarbageCollection>true</ConcurrentGarbageCollection></PropertyGroup>') |
                Set-Content -LiteralPath $file -Encoding utf8NoBOM
        }
        if ($name -eq 'Globalization') {
            (Get-Content -Raw -LiteralPath $file).Replace('</PropertyGroup>','<InvariantGlobalization>false</InvariantGlobalization></PropertyGroup>') |
                Set-Content -LiteralPath $file -Encoding utf8NoBOM
        }
    }
    Push-Location -LiteralPath $project
    try {
        if ($Installed) {
            dotnet publish | Tee-Object -FilePath publish.log
            $publish = 'bin/Release/net11.0-openorbis/publish'
        } else {
            dotnet publish -c Release -o publish -p:NuGetAudit=false | Tee-Object -FilePath publish.log
            $publish = 'publish'
        }
        $published = @(Get-ChildItem $publish -File -Recurse)
        if ($published.Count -ne 1 -or $published[0].Name -cne "$name.pkg") { throw "Unexpected published file set for $name" }
        $obj = 'obj/Release/net11.0-openorbis/openorbis'
        if (!(Test-Path "$obj/audit.log") -or !(Select-String -LiteralPath "$obj/audit.log" -SimpleMatch 'PASS OpenOrbis')) {
            throw "Missing audit for $name"
        }
        if ($name -in 'HelloPS4','OneModule','BindingsProbe') {
            $bindings = Get-Content "$obj/bindings.json" -Raw | ConvertFrom-Json -AsHashtable
            $wanted = switch ($name) {
                HelloPS4 { '' }
                OneModule { 'SceSystemService' }
                BindingsProbe { 'SceAudioOut,ScePad,SceSystemService,SceUserService,SceVideoOut' }
            }
            if (($bindings.Keys -join ',') -cne $wanted) { throw "Unexpected reachable bindings in $name" }
            $raw = Get-Content "$obj/audit.log" -First 1
            $needed = @((($raw -split ' needed=')[1] -split ',') | Sort-Object)
            $expected = @(('libkernel.so','libSceRandom.so') + @($bindings.Keys | ForEach-Object { "lib$_.so" }) | Sort-Object)
            if (Compare-Object $needed $expected -CaseSensitive) { throw "Unexpected ELF dependencies for $name ($raw)." }
        }
        if ($name -eq 'TailDispatch') { python "$PSScriptRoot/ilc/check-tail-dispatch.py" "$obj/app.o" --objdump $Objdump }
        if ($name -eq 'GcStress') { python "$PSScriptRoot/ilc/check-polls.py" "$obj/app.o" --objdump $Objdump }
        $options = @{}
        if ($name -eq 'EntropyProbe') { $options = @{ HostEntropy = $true; GameArguments = @('keep','two words') } }
        & $runner @run @options "$publish/$name.pkg" -Output "$Out/logs/$name" -Expect $cases[$name]
        $pkg = Get-Content -LiteralPath "$obj/package.json" -Raw | ConvertFrom-Json
        $result = Get-Content -LiteralPath "$Out/logs/$name/result.json" -Raw | ConvertFrom-Json
        if ($name -eq 'EntropyProbe' -and $result.hostRandomBlocks -lt 17) { throw 'Missing or incomplete host RNG exchange.' }
        if ($pkg.pkgSha256 -cne $result.packageSha256 -or $pkg.ebootSha256 -cne $result.imageSha256 -or
            (Get-FileHash -LiteralPath "$obj/eboot.bin").Hash -ne $result.imageSha256 -or
            (Get-FileHash -LiteralPath "$Out/logs/$name/package/uroot/sce_sys/icon0.png").Hash -ne $pkg.iconSha256) {
            throw "The executed image, icon or package differs from the audited build of $name"
        }
        Copy-Item -LiteralPath "$obj/audit.log","$obj/bindings.json","$obj/package.json" -Destination "$Out/logs/$name"
    } finally { Pop-Location }
}
Write-Host "SDK verification complete. Logs: $Out/logs"
