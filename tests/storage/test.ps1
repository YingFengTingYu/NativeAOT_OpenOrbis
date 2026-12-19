#requires -Version 7.3
[CmdletBinding()]
param(
    [string]$Sdk = $env:OPENORBIS_SDK,
    [string]$Out = "$PSScriptRoot/../../artifacts/storage/$(Get-Date -Format yyyyMMdd-HHmmssfff)"
)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
if (!$Sdk) { throw 'Pass the installed standalone SDK with -Sdk.' }
$Sdk = (Resolve-Path -LiteralPath $Sdk).Path
. "$Sdk/activate.ps1"
$tool = $env:OO_PS4_TOOLCHAIN
$lib = "$tool/lib"
if (Test-Path -LiteralPath $Out) { throw "Choose a fresh output directory: $Out" }
$Out = (New-Item -ItemType Directory -Path $Out).FullName
$native = (New-Item -ItemType Directory -Path "$Out/native").FullName
$runner = "$Sdk/run-shadps4.ps1"
Push-Location -LiteralPath $native
try {
    [void](New-Item -ItemType Directory -Path plugins)
    $flags = @('--target=x86_64-ps4-elf', '-march=x86-64-v2', '-O2', '-fPIC', '-funwind-tables',
        '-std=c11', '-D_GNU_SOURCE', '-isysroot', $tool, '-isystem', "$tool/include", '-Wall', '-Wextra', '-Werror')
    $link = @('-m', 'elf_x86_64', '-pie', '--script', "$tool/link.x", '--eh-frame-hdr', '-L', $lib)
    # Clang hides PS4 definitions by default. Export only the test function.
    clang @flags -fvisibility-nodllstorageclass=default -c "$PSScriptRoot/module.c" -o module.o
    ld.lld @link -e module_start --export-dynamic-symbol=storage_add -o storage.elf module.o -lc -lkernel "$lib/crtlib.o"
    & "$tool/bin/windows/create-fself.exe" "-in=storage.elf" "-out=storage.oelf" --lib "storage.prx" --paid 0x3800000000000011
    Move-Item -LiteralPath storage.prx -Destination plugins
    clang @flags -c "$PSScriptRoot/control.c" -o control.o
    ld.lld @link -o control.elf control.o -lc -lkernel "$lib/crt1.o" "$lib/crti.o" "$lib/crtn.o"
    & "$tool/bin/windows/create-fself.exe" "-in=control.elf" "-out=control.oelf" --eboot "eboot.bin" --paid 0x3800000000000011
    [void](New-Item -ItemType Directory -Path unlink)
    clang @flags -c "$PSScriptRoot/unlink.c" -o unlink/unlink.o
    ld.lld @link -o unlink/unlink.elf unlink/unlink.o -lc -lkernel "$lib/crt1.o" "$lib/crti.o" "$lib/crtn.o"
    & "$tool/bin/windows/create-fself.exe" "-in=unlink/unlink.elf" "-out=unlink/unlink.oelf" --eboot "unlink/eboot.bin" --paid 0x3800000000000011
} finally { Pop-Location }
& $runner "$native/eboot.bin" -Output "$Out/logs/native" -Expect 'STORAGE C PASS exit=0'
# Pinned shadPS4 for Windows acknowledges these requests but leaves the files.
& $runner "$native/unlink/eboot.bin" -Output "$Out/logs/unlink" -ExpectedExitCode 40 -Expect 'UNLINK FAIL all four calls retained the file exit=40'
$app = "$Out/StorageProbe"
dotnet new openorbis -n StorageProbe -o $app
Copy-Item -LiteralPath "$PSScriptRoot/Program.cs" -Destination $app -Force
Copy-Item -LiteralPath "$native/plugins" -Destination $app -Recurse
Set-Content -LiteralPath "$app/plugins/invalid.prx" -Value 'plain text' -Encoding ascii
$file = "$app/StorageProbe.csproj"
$project = (Get-Content -LiteralPath $file -Raw).Replace('</Project>', @'
  <PropertyGroup><AllowUnsafeBlocks>true</AllowUnsafeBlocks></PropertyGroup>
  <ItemGroup>
    <None Update="plugins/*.prx" CopyToPublishDirectory="Always" />
  </ItemGroup>
</Project>
'@)
Set-Content -LiteralPath $file -Value $project -Encoding utf8NoBOM
dotnet publish $file -c Release -o "$Out/publish" -p:NuGetAudit=false -m:2 | Tee-Object "$Out/publish.log"
$object = "$app/obj/Release/net11.0-openorbis/openorbis"
if (!(Select-String -LiteralPath "$object/audit.log" -SimpleMatch 'PASS OpenOrbis')) { throw 'No ELF audit.' }
if (Select-String -LiteralPath "$object/audit.log" -SimpleMatch 'storage.prx') { throw 'PRX was linked statically.' }
$auditor = (dotnet msbuild $file -getProperty:OpenOrbisSdkRoot).Trim()
Write-Host "Using $auditor"
dotnet "$auditor/audit/OrbisAudit.dll" --object "$native/module.o" | Tee-Object -FilePath "$Out/module-audit.log"
# The Unix MemoryMappedFile implementation creates a GUID for anonymous
# memory. Supply host entropy only to this locally built, trusted test.
& $runner "$Out/publish/StorageProbe.pkg" -HostEntropy -Output "$Out/logs/managed" -Expect 'STORAGE C# PASS exit=0'
$prx = "$Out/logs/managed/package/uroot/plugins/storage.prx"
if ((Get-FileHash -LiteralPath "$native/plugins/storage.prx").Hash -ne (Get-FileHash -LiteralPath $prx).Hash) {
    throw 'The packaged PRX differs from the native control.'
}
foreach ($test in 'native','managed') {
    $log = "$Out/logs/$test/user/log/shad_log.txt"
    $events = @(Select-String -LiteralPath $log -Pattern 'sceKernelLoadStartModule: .*storage\.prx|Module started : storage\.prx|sceKernelStopUnloadModule:' |
        ForEach-Object { $_.Line })
    if (!($events -match 'Module started : storage\.prx')) { throw "Missing PRX start event for $test" }
    $events | Set-Content -LiteralPath "$Out/logs/$test/module.log" -Encoding utf8NoBOM
}
$log = Get-Content -LiteralPath "$Out/logs/managed/user/log/shad_log.txt" -Raw
$begin = $log.IndexOf('STORAGE C# memory reuse begin', [StringComparison]::Ordinal)
$end = $log.IndexOf('STORAGE C# 32 memory map reuse cycles PASS', [StringComparison]::Ordinal)
if ($begin -lt 0 -or $end -le $begin) { throw 'Missing memory reuse markers.' }
$section = $log.Substring($begin, $end - $begin)
$allocated = [regex]::Matches($section, 'sceKernelAllocateDirectMemory: [^\r\n]*len = 0x8000, [^\r\n]*physAddrOut = (0x[0-9a-f]+)')
$released = [regex]::Matches($section, 'sceKernelReleaseDirectMemory: called start = (0x[0-9a-f]+), len = 0x8000\b')
$allocatedAddresses = @($allocated | ForEach-Object { $_.Groups[1].Value } | Sort-Object)
$releasedAddresses = @($released | ForEach-Object { $_.Groups[1].Value } | Sort-Object)
if ($released.Count -lt 32 -or $allocated.Count -ne $released.Count -or
    ($allocatedAddresses -join ',') -ne ($releasedAddresses -join ',')) {
    throw "Expected 32 matching direct memory allocations and releases, saw $($allocated.Count) allocations and $($released.Count) releases."
}
[ordered]@{
    cycles = 32; regionBytes = 32768
    allocations = $allocated.Count; releases = $released.Count
    releasedAddressesMatch = $true
} | ConvertTo-Json | Set-Content -LiteralPath "$Out/logs/managed/reuse.json" -Encoding utf8NoBOM
Write-Host "Storage test logs in $Out/logs"
