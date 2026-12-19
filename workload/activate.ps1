#requires -Version 7.3
# Dot source this file. All changes are local to this PowerShell session.
$orbisSettings = Get-Content "$PSScriptRoot/openorbis.json" -Raw | ConvertFrom-Json
$env:DOTNET_ROOT = "$PSScriptRoot\dotnet"
$env:DOTNET_ROOT_X64 = $env:DOTNET_ROOT
$env:DOTNET_CLI_HOME = "$PSScriptRoot\.cli-home"
$env:DOTNET_CLI_WORKLOAD_UPDATE_NOTIFY_DISABLE = 'true'
$env:DOTNET_GENERATE_ASPNET_CERTIFICATE = 'false'
$env:DOTNET_NOLOGO = 'true'
if (!$env:DOTNET_ROLL_FORWARD) { $env:DOTNET_ROLL_FORWARD = 'Major' }
$env:OO_PS4_TOOLCHAIN = $orbisSettings.sysroot
$env:OPENORBIS_SDK = $PSScriptRoot
if ($orbisSettings.emulator) { $env:SHADPS4 = $orbisSettings.emulator }
$env:PATH = "$env:DOTNET_ROOT;$($orbisSettings.llvm);$env:PATH"
Remove-Variable orbisSettings
