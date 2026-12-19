#requires -Version 7
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Runtime,
    [Parameter(Mandatory)][string]$Output,
    [ValidateRange(1,64)][int]$Jobs = 4
)
$ErrorActionPreference = 'Stop'
$Runtime = (Resolve-Path -LiteralPath $Runtime).Path
$Output = [IO.Path]::GetFullPath($Output, $PWD.ProviderPath)
$jit = Join-Path $Output 'obj/jit'
$tools = Join-Path $Output 'host'
if (!$IsWindows -or [Runtime.InteropServices.RuntimeInformation]::OSArchitecture -ne 'X64') {
    throw 'The OpenOrbis cross compiler currently builds on Windows x64.'
}
$vswhere = Join-Path ([Environment]::GetFolderPath('ProgramFilesX86')) 'Microsoft Visual Studio/Installer/vswhere.exe'
$vs = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 Microsoft.VisualStudio.Component.VC.CMake.Project -property installationPath
if (!$vs) { throw 'Install Visual Studio C++ x64 tools and the CMake component.' }
Import-Module "$vs/Common7/Tools/Microsoft.VisualStudio.DevShell.dll"
Enter-VsDevShell -VsInstallPath $vs -SkipAutomaticLocation -DevCmdArguments '-arch=x64 -host_arch=x64'
# Bare CMake expects Arcade's version inputs, including when only building the JIT.
$versionObj = "$Runtime/artifacts/obj"
New-Item -ItemType Directory -Force $versionObj | Out-Null
foreach ($file in '_version.h','_version.c','runtime_version.h') {
    if (!(Test-Path -LiteralPath "$versionObj/$file")) {
        Copy-Item -LiteralPath "$Runtime/eng/native/version/$file" -Destination $versionObj
    }
}
cmake -S "$Runtime/src/coreclr" -B $jit -G Ninja "-DCMAKE_PROJECT_INCLUDE=$PSScriptRoot/OpenOrbisJit.cmake" -DCMAKE_BUILD_TYPE=Release -DCLR_CMAKE_HOST_ARCH=x64 -DCLR_CMAKE_TARGET_ARCH=x64 -DCLR_CMAKE_TARGET_OS=windows -DCLI_CMAKE_FALLBACK_OS=win10
if ($LASTEXITCODE) { throw 'CMake failed to configure the host JIT.' }
cmake --build $jit --parallel $Jobs --target clrjit_unix_x64_x64 jitinterface_x64
if ($LASTEXITCODE) { throw 'Failed to build the Unix x64 JIT or jitinterface.' }
New-Item -ItemType Directory -Force $tools | Out-Null
Copy-Item -LiteralPath "$jit/jit/clrjit_unix_x64_x64.dll","$jit/tools/aot/jitinterface/jitinterface_x64.dll" -Destination $tools -Force


