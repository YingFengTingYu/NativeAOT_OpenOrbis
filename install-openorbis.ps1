#requires -Version 7.3
# Installs the verified preview.2 SDK in an existing .NET 11 installation.
[CmdletBinding(DefaultParameterSetName='Machine')]
param(
    [Parameter(Mandatory,ParameterSetName='Machine')][switch]$System,
    [Parameter(Mandatory,ParameterSetName='File')][string]$DotNetRoot,
    [string]$Archive,
    [string]$ToolchainCache,
    [switch]$Uninstall
)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
if (!$IsWindows -or [Runtime.InteropServices.RuntimeInformation]::ProcessArchitecture -ne 'X64') {
    throw 'Use PowerShell 7.3 or newer for Windows x64.'
}
$version = '11.0.1-preview.2'
$featureBand = '11.0.100'
$manifestVersion = '11.0.1'
$zipName = "NativeAOT_OpenOrbis-$version-win-x64.zip"
$zipDigest = '63f070f2963a137f17678503e3dec29bd6ac23c4bd251cb378e285716557fe5c'
$templateDigest = 'A1A4FD94C2DCBCDD3A58B82135F3547E3848675C3443F02296C316033FD48CF4'
$owner = 'NativeAOT.OpenOrbis.Installer'
$registration = "HKLM:\SOFTWARE\Microsoft\dotnet\InstalledWorkloads\Standalone\x64\$featureBand\openorbis"
if ($System) {
    $DotNetRoot = Join-Path ([Environment]::GetFolderPath('ProgramFiles')) 'dotnet'
    $principal = [Security.Principal.WindowsPrincipal]::new([Security.Principal.WindowsIdentity]::GetCurrent())
    if (!$principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
        throw 'Run -System in an administrator PowerShell to install in Program Files.'
    }
}
$root = (Resolve-Path -LiteralPath $DotNetRoot).Path.TrimEnd('\')
if ($root.Length -lt 3 -or !(Test-Path -LiteralPath $root -PathType Container)) {
    throw 'Select a directory containing the .NET SDK, not a drive root.'
}
$metadata = "$root/metadata/workloads"
$msi = Test-Path -LiteralPath "$metadata/$featureBand/installertype/msi"
if ($msi -and !$System) { throw 'Use -System for a Windows MSI installation.' }
if (Test-Path -LiteralPath "$metadata/$featureBand/userlocal") { throw 'User-local workload redirection is not supported.' }
if (!$Uninstall) {
    foreach ($file in 'dotnet.exe','sdk/11.0.101/dotnet.dll','shared/Microsoft.NETCore.App/11.0.1/coreclr.dll') {
        if (!(Test-Path -LiteralPath "$root/$file" -PathType Leaf)) { throw 'Install .NET SDK 11.0.101 x64 first.' }
    }
}
$packName = 'NativeAOT.OpenOrbis.Sdk'
$templateName = 'NativeAOT.OpenOrbis.Templates'
$pack = "$root/packs/$packName/$version"
$template = "$root/template-packs/$($templateName.ToLowerInvariant()).$version.nupkg"
$manifestParent = "$root/sdk-manifests/$featureBand/nativeaot.openorbis"
$manifest = "$manifestParent/$manifestVersion"
$fileRegistration = "$metadata/$featureBand/InstalledWorkloads/openorbis"
$locations = [ordered]@{ sdk=$pack; template=$template; manifest=$manifest }
if (!$msi) {
    $locations.sdkRecord = "$metadata/InstalledPacks/v1/$packName/$version/$featureBand"
    $locations.templateRecord = "$metadata/InstalledPacks/v1/$templateName/$version/$featureBand"
    $locations.installed = $fileRegistration
}

function Assert-LocalTarget([string]$Path) {
    $abs = [IO.Path]::GetFullPath($Path)
    if (!$abs.StartsWith("$root\", [StringComparison]::OrdinalIgnoreCase)) { throw "Unexpected destination: $abs" }
    while ($abs -ne $root) {
        if ((Test-Path -LiteralPath $abs) -and ((Get-Item -LiteralPath $abs -Force).Attributes -band [IO.FileAttributes]::ReparsePoint)) {
            throw "Workload install path contains a reparse point: $abs"
        }
        $abs = Split-Path -Parent $abs
    }
}

function Read-Archive([string]$LocalPath, [string]$Url, [string]$Hash, [string]$Dest) {
    if ($LocalPath -and (Test-Path -LiteralPath $LocalPath -PathType Leaf)) {
        Copy-Item -LiteralPath $LocalPath -Destination $Dest
    } else {
        Write-Host "Downloading $Url"
        Invoke-WebRequest -Uri $Url -OutFile $Dest -MaximumRetryCount 3
    }
    if ((Get-FileHash -LiteralPath $Dest -Algorithm SHA256).Hash -ne $Hash) {
        throw "SHA-256 mismatch for $([IO.Path]::GetFileName($Dest))"
    }
}

function Add-Tools([string]$Kit, [string]$Dest) {
    $versions = Get-Content -LiteralPath "$Kit/eng/versions.json" -Raw | ConvertFrom-Json
    [void][IO.Directory]::CreateDirectory($Dest)
    $tar = Join-Path ([Environment]::SystemDirectory) 'tar.exe'
    foreach ($name in 'openorbis','llvm') {
        $info = $versions.$name
        $filename = $info.url.Split('/')[-1]
        $cache = if ($ToolchainCache) { Join-Path $ToolchainCache $filename }
        $source = "$stage/$filename"
        Read-Archive $cache $info.url $info.sha256 $source
        # Install only the public target inputs and the Windows cross tools used by publish.
        if ($name -eq 'openorbis') {
            $parts = @('LICENSE','include','lib','link.x','bin/windows/create-fself.exe',
                'bin/windows/create-gp4.exe','bin/windows/PkgTool.Core.dll','bin/windows/PkgTool.Core.runtimeconfig.json',
                'bin/windows/LibOrbisPkg.Core.dll','bin/windows/LICENSE.txt') |
                ForEach-Object { "$($info.path)/$_" }
        } else {
            $dist = $info.path.Split('/')[0]
            $parts = @("$dist/LICENSE.TXT","$dist/lib/clang/18/include")
            $parts += @('clang.exe','clang-18.exe','ld.lld.exe','llvm-nm.exe','libLLVM-18.dll',
                'libclang-cpp.dll','libc++.dll','libunwind.dll') | ForEach-Object { "$dist/bin/$_" }
        }
        & $tar -xf $source -C $Dest @parts
        $folder = Join-Path $Dest $info.path
        foreach ($file in $info.files.PSObject.Properties) {
            if ((Get-FileHash -LiteralPath "$folder/$($file.Name)").Hash -ne $file.Value) {
                throw "Toolchain file mismatch: $($file.Name)"
            }
        }
        Set-Content -LiteralPath "$folder/.openorbis-archive-sha256" -Value $info.sha256 -Encoding ascii
    }
}

function Write-PackRecord([string]$Path,[string]$Id,[int]$Kind,[string]$InstalledPath) {
    [ordered]@{ Id=$Id; Version=$version; Kind=$Kind; ResolvedPackageId=$Id;
        Path=[IO.Path]::GetFullPath($InstalledPath); IsStillPacked=($Kind -eq 0) } |
        ConvertTo-Json -Compress | Set-Content -LiteralPath $Path -Encoding utf8NoBOM
}

function New-InstallFiles {
    $zip = "$stage/$zipName"
    if ($Archive -and !(Test-Path -LiteralPath $Archive -PathType Leaf)) { throw "Missing -Archive: $Archive" }
    $inputZip = if ($Archive) { $Archive } else { Join-Path $PSScriptRoot $zipName }
    Read-Archive $inputZip "https://github.com/YingFengTingYu/NativeAOT_OpenOrbis/releases/download/v$version/$zipName" $zipDigest $zip
    $kit = "$stage/kit"
    [IO.Compression.ZipFile]::ExtractToDirectory($zip, $kit)
    $packages = Get-Content -LiteralPath "$kit/packages/sha256.json" -Raw | ConvertFrom-Json -AsHashtable
    $manifestData = Get-Content -LiteralPath "$kit/workload/WorkloadManifest.json" -Raw | ConvertFrom-Json
    if ($manifestData.version -ne $manifestVersion) { throw 'Unexpected workload manifest.' }
    foreach ($id in $packName,$templateName) {
        $file = "$id.$version.nupkg"
        if ($manifestData.packs.$id.version -ne $version -or (Get-FileHash -LiteralPath "$kit/packages/$file").Hash -ne $packages[$file]) {
            throw "Unexpected package $file"
        }
    }
    $sdk = "$stage/sdk"
    [IO.Compression.ZipFile]::ExtractToDirectory("$kit/packages/$packName.$version.nupkg", $sdk)
    Copy-Item -LiteralPath "$kit/packages/$templateName.$version.nupkg" -Destination "$stage/template"
    Copy-Item -LiteralPath "$kit/workload" -Destination "$stage/manifest" -Recurse
    Add-Tools $kit "$sdk/tools"
    # The packaged publisher expects a pre-activated shell. Supply the same paths only in
    # its MSBuild child process. Neither system PATH nor any other workload is changed.
    Rename-Item -LiteralPath "$sdk/Sdk/publish.ps1" -NewName 'publish-pack.ps1'
    @'
#requires -Version 7.3
[CmdletBinding()]
param([Parameter(Mandatory)][string]$Inputs)
$ErrorActionPreference = 'Stop'
$pack = (Resolve-Path -LiteralPath "$PSScriptRoot/..").Path
$versions = Get-Content -LiteralPath "$pack/eng/versions.json" -Raw | ConvertFrom-Json
$env:OO_PS4_TOOLCHAIN = (Resolve-Path -LiteralPath "$pack/tools/$($versions.openorbis.path)").Path
$llvm = (Resolve-Path -LiteralPath "$pack/tools/$($versions.llvm.path)").Path
$env:Path = "$llvm;$env:Path"
& "$PSScriptRoot/publish-pack.ps1" -Inputs $Inputs
'@ | Set-Content -LiteralPath "$sdk/Sdk/publish.ps1" -Encoding utf8NoBOM
    if (!$msi) {
        Write-PackRecord "$stage/sdkRecord" $packName 0 $pack
        Write-PackRecord "$stage/templateRecord" $templateName 3 $template
        [IO.File]::WriteAllBytes("$stage/installed", [byte[]]::new(0))
    }
    [ordered]@{installer=$owner; version=$version; zipSha256=$zipDigest; msi=$msi} |
        ConvertTo-Json | Set-Content -LiteralPath "$sdk/openorbis-install.json" -Encoding utf8NoBOM
}

# Never replace an unrelated installation, even if its directory name is identical.
foreach ($path in $locations.Values) { Assert-LocalTarget $path }
if ((Test-Path -LiteralPath $manifestParent) -and
    (Get-ChildItem -LiteralPath $manifestParent -Force | Where-Object Name -ne $manifestVersion)) {
    throw 'Another OpenOrbis workload manifest already exists in this feature band.'
}
$owned = $false
$stamp = "$pack/openorbis-install.json"
if (Test-Path -LiteralPath $stamp -PathType Leaf) {
    $item = Get-Content -LiteralPath $stamp -Raw | ConvertFrom-Json
    $owned = $item.installer -ceq $owner -and $item.version -ceq $version -and $item.msi -eq $msi -and $item.zipSha256 -ceq $zipDigest
}
if ($msi -and (Test-Path -LiteralPath $registration)) {
    $key = Get-Item -LiteralPath $registration
    if (!$owned -or $key.GetValue($owner) -ne $version -or $key.GetValueNames().Count -ne 1 -or $key.SubKeyCount) {
        throw 'Refusing to replace an existing OpenOrbis workload registration.'
    }
} elseif ($msi -and $owned) { throw 'Missing OpenOrbis registration. Review the existing installation.' }
foreach ($path in $locations.Values) {
    if ((Test-Path -LiteralPath $path) -ne $owned) { throw "Unexpected or incomplete installation: $path" }
}
if ($owned -and !$Uninstall) {
    Write-Host "OpenOrbis $version is already installed in $root"
    return
}
if (!$owned -and $Uninstall) { throw 'No matching OpenOrbis workload installed by this script.' }
if ($owned -and $Uninstall -and (Get-FileHash -LiteralPath $template).Hash -ne $templateDigest) {
    throw 'The template package has changed. Review it before removing this workload.'
}

# Stage on the same volume. Register last so failed moves can be rolled back.
$token = '.openorbis-' + [Guid]::NewGuid().ToString('N')
$stage = Join-Path $root $token
Assert-LocalTarget $stage
[void](New-Item -ItemType Directory -Path $stage)
$restore = [Collections.Generic.Stack[object]]::new()
$dropStage = $true
try {
    if (!$Uninstall) { New-InstallFiles }
    foreach ($entry in $locations.GetEnumerator()) {
        $from = Join-Path $stage $entry.Key
        $to = [IO.Path]::GetFullPath($entry.Value)
        if ($Uninstall) { $from,$to = $to,$from }
        Assert-LocalTarget $from
        Assert-LocalTarget $to
        if (Test-Path -LiteralPath $to) { throw "Refusing to overwrite $to" }
        [void][IO.Directory]::CreateDirectory((Split-Path -Parent $to))
        Move-Item -LiteralPath $from -Destination $to -ErrorAction Stop
        $restore.Push(@{current=$to; original=$from})
    }
    if ($msi) {
        if ($Uninstall) {
            Remove-Item -LiteralPath $registration -ErrorAction Stop
        } else {
            # On a fresh Windows SDK there might be no standalone workloads yet.
            $parent = Split-Path -Parent $registration
            if (!(Test-Path -LiteralPath $parent)) {
                $relative = $parent.Substring('HKLM:\'.Length)
                [Microsoft.Win32.Registry]::LocalMachine.CreateSubKey($relative).Dispose()
            }
            [void](New-Item -Path $registration -ErrorAction Stop)
            try { [void](New-ItemProperty -LiteralPath $registration -Name $owner -PropertyType String -Value $version) }
            catch { Remove-Item -LiteralPath $registration; throw }
        }
    }
} catch {
    while ($restore.Count) {
        $move = $restore.Pop()
        try { Move-Item -LiteralPath $move.current -Destination $move.original -ErrorAction Stop }
        catch { $dropStage = $false; Write-Warning "Recover $($move.current) to $($move.original) manually." }
    }
    throw
} finally {
    if ($dropStage -and (Test-Path -LiteralPath $stage)) {
        $resolved = (Resolve-Path -LiteralPath $stage).Path
        Assert-LocalTarget $resolved
        if ((Split-Path -Parent $resolved) -ne $root -or (Split-Path -Leaf $resolved) -cne $token) {
            throw 'Unexpected staging directory. Cleanup stopped.'
        }
        Remove-Item -LiteralPath $resolved -Recurse -Force -ErrorAction Continue
    }
}
if ($Uninstall) { Write-Host "Removed OpenOrbis $version from $root" }
else { Write-Host "Installed OpenOrbis $version in $root. Use dotnet new openorbis and dotnet publish." }
