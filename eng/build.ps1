#requires -Version 7.3
[CmdletBinding()]
param(
    [string]$Artifacts = "$PSScriptRoot/../artifacts",
    [string]$Runtime,
    [string]$ToolchainCache = "$env:LOCALAPPDATA/NativeAOT_OpenOrbis/tools",
    [ValidateRange(1,64)][int]$Jobs = 4,
    [switch]$Test
)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
if (!$IsWindows -or [Runtime.InteropServices.RuntimeInformation]::OSArchitecture -ne 'X64') { throw 'Use Windows x64.' }
$Artifacts = (New-Item -ItemType Directory -Force $Artifacts).FullName
$lock = Get-Content "$PSScriptRoot/versions.json" -Raw | ConvertFrom-Json
$compiler = Get-Content "$PSScriptRoot/ilc/ilc.lock.json" -Raw | ConvertFrom-Json
if ($lock.runtime -ne $compiler.runtimeCommit -or $lock.sdk -ne $compiler.sdk) { throw 'Inconsistent version locks.' }
if ((dotnet --version) -ne $lock.sdk) { throw "Expected .NET SDK $($lock.sdk)." }
python -c "import sys; sys.exit(0 if sys.version_info >= (3,10) else 1)"
if (!$Runtime) { $Runtime = "$Artifacts/runtime" }
if (!(Test-Path -LiteralPath $Runtime)) {
    git init -q $Runtime
    git -C $Runtime config core.autocrlf false
    git -C $Runtime config core.longpaths true
    git -C $Runtime remote add origin https://github.com/dotnet/runtime.git
    git -C $Runtime fetch --no-tags --depth=1 origin $lock.runtime
    git -C $Runtime checkout -q --detach FETCH_HEAD
}
$Runtime = (Resolve-Path -LiteralPath $Runtime).Path
if ((git -C $Runtime rev-parse HEAD) -ne $lock.runtime) { throw "Supply a clean checkout of $($lock.runtime)." }
& "$PSScriptRoot/setup.ps1" -Root $ToolchainCache -WithEmulator:$Test
python "$PSScriptRoot/build-icu.py" --runtime $Runtime --out "$Artifacts/icu" --jobs $Jobs
if ($Test) {
    & "$PSScriptRoot/test-native.ps1" -Runtime $Runtime -Icu "$Artifacts/icu" -Out "$Artifacts/tests/native"
    & "$PSScriptRoot/../tools/OrbisAudit/Test-OrbisAudit.ps1" -Out "$Artifacts/tests/audit"
}
# Build the target archive before entering the Windows host's VS developer shell.
$bindings = "$Artifacts/bindings"
$bin = Split-Path (Get-Command clang.exe -CommandType Application | Select-Object -First 1).Source
& "$PSScriptRoot/bindings/generate.ps1" -Output "$Artifacts/generated" -Jobs ([Math]::Min($Jobs, 16))
& "$PSScriptRoot/build-bindings.ps1" -Out $bindings -Generated "$Artifacts/generated"
if ($Test) {
    python -B "$PSScriptRoot/bindings-audit/selftest.py" --out "$Artifacts/tests/binding-checks" --llvm-bin $bin
}
python "$PSScriptRoot/build-runtime.py" --runtime $Runtime --out "$Artifacts/native" --jobs $Jobs
& "$PSScriptRoot/ilc/build-ilc.ps1" -Runtime $Runtime -Output "$Artifacts/ilc" -Jobs $Jobs
# VS may have added a second clang on PATH.
& "$PSScriptRoot/setup.ps1" -Root $ToolchainCache -WithEmulator:$Test
& "$PSScriptRoot/pack.ps1" -Runtime $Runtime -Artifacts $Artifacts
if ($Test) {
    & "$Artifacts/kit/install.ps1" -Root "$Artifacts/test-cli" -ToolchainCache $ToolchainCache -WithEmulator
    & "$PSScriptRoot/test-sdk.ps1" -Sdk "$Artifacts/test-cli" -Out "$Artifacts/tests/sdk"
    & "$PSScriptRoot/test-package.ps1" -Sdk "$Artifacts/test-cli" -Out "$Artifacts/tests/package"
    $gnm = @("$Artifacts/tests/native/logs/generated/guest.log", "$Artifacts/tests/sdk/logs/GeneratedProbe/guest.log") |
        ForEach-Object {
            $line = Select-String -LiteralPath $_ -Pattern 'GENERATED gnm words=\d+ first=[0-9a-f]{8}'
            if (@($line).Count -ne 1) { throw "Missing GNM command stream fingerprint in $_" }
            $line.Matches.Value
        }
    if ($gnm[0] -cne $gnm[1]) { throw "Native and managed GNM command results differ: $gnm" }
    . "$Artifacts/test-cli/activate.ps1"
    & "$PSScriptRoot/../tests/bindings/test-abi.ps1" -Out "$Artifacts/tests/abi"
    & "$PSScriptRoot/test-rejections.ps1" -Sdk "$Artifacts/test-cli" -Out "$Artifacts/tests/rejections"
}
Write-Host "OpenOrbis kit ready at $Artifacts/kit"
