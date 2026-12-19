[CmdletBinding()]
param(
    [Parameter(Mandatory, Position=0)] [Alias('Package')] [string] $Eboot,
    [string] $Toolchain = $env:OO_PS4_TOOLCHAIN,
    [string] $Output = (Join-Path (Get-Location) ('artifacts\shadps4\' + (Get-Date -Format 'yyyyMMdd-HHmmss-fff'))),
    [string] $Emulator = $env:SHADPS4,
    [string[]] $Expect = @(),
    [ValidateCount(0,31)] [string[]] $GameArguments = @(),
    [int] $ExpectedExitCode = 0,
    [ValidateRange(1,3600)] [int] $TimeoutSeconds = 45,
    [switch] $Readback,
    # Test only. Use Windows' RNG over an exclusive, per-process loopback
    # connection. Enable only for trusted applications on a trusted host.
    [switch] $HostEntropy,
    # A previous test's user directory. Import game saves only.
    [string] $ProfileSource,
    [switch] $Keyboard,
    [switch] $Mouse,
    [string[]] $InputBindings = @(),
    # Self-contained test callback in a separate runspace: param($process, $outputDirectory).
    [scriptblock] $ProcessStarted
)
$ErrorActionPreference = 'Stop'

function Copy-OpenOrbisTestSaves([string]$Source, [string]$Destination) {
    $profileRoot = Get-Item -LiteralPath $Source -Force
    if ($profileRoot -isnot [IO.DirectoryInfo]) { throw 'ProfileSource must be a test user directory.' }
    $prefix = [IO.Path]::TrimEndingDirectorySeparator($profileRoot.FullName) + [IO.Path]::DirectorySeparatorChar
    if ($Destination.StartsWith($prefix, [StringComparison]::OrdinalIgnoreCase)) {
        throw 'The new profile cannot be inside the old profile.'
    }
    foreach ($path in $profileRoot, [IO.DirectoryInfo]::new($Destination).Parent) {
        for ($dir = $path; $dir; $dir = $dir.Parent) {
            if ($dir.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw "Linked profile path: $dir" }
        }
    }
    $pending = [Collections.Generic.Queue[IO.DirectoryInfo]]::new()
    $pending.Enqueue($profileRoot)
    $copied = 0
    while ($pending.Count) {
        $dir = $pending.Dequeue()
        foreach ($entry in $dir.EnumerateFileSystemInfos()) {
            $relative = [IO.Path]::GetRelativePath($profileRoot.FullName, $entry.FullName).Replace('\', '/')
            # Never import a configuration, plugin, patch or output log from the previous run.
            if ($relative -notmatch '^(data(/|$)|home(/[0-9]+(/savedata(/|$)|$)|$))') { continue }
            if ($entry.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw "Linked save path: $entry" }
            if ($entry -is [IO.DirectoryInfo]) {
                $pending.Enqueue($entry)
                continue
            }
            if ($relative -notmatch '^(data|home/[0-9]+/savedata)/') { continue }
            if ($relative -match '(^|/)(plugins?|patches|cheats|logs?)/|\.log$') { continue }
            if ($entry.Name -match '^eboot\.bin$|\.(exe|dll|so|elf|oelf|self|prx|sprx|pkg|ps1|bat|cmd|sh|js|vbs|lnk)$') {
                throw "Program file in save data: $relative"
            }
            $target = [IO.Path]::Combine($Destination, $relative)
            [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($target))
            [IO.File]::Copy($entry.FullName, $target, $false)
            ++$copied
        }
    }
    if (!$copied) { throw 'No data or home/<user>/savedata files in ProfileSource.' }
    return $copied
}

$lock = Get-Content -LiteralPath (Join-Path $PSScriptRoot 'shadps4.lock.json') -Raw | ConvertFrom-Json
if (!$Emulator) { $Emulator = Join-Path (Split-Path $PSScriptRoot) 'shadps4\shadPS4.exe' }
$Emulator = (Resolve-Path -LiteralPath $Emulator).Path
$Eboot = (Resolve-Path -LiteralPath $Eboot).Path
if ((Get-FileHash -LiteralPath $Emulator).Hash -ne $lock.exeSha256) {
    throw "Expected the pinned Windows shadPS4 $($lock.version). Run install-shadps4.ps1."
}
# A new working directory both isolates shadPS4's portable profile and precludes stale logs.
if ((Test-Path -LiteralPath $Output) -and (Get-ChildItem -LiteralPath $Output -Force)) {
    throw "Please choose an empty -Output directory: $Output"
}
$Output = [IO.Directory]::CreateDirectory($ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Output)).FullName
$packageHash = $null
if ([IO.Path]::GetExtension($Eboot) -eq '.pkg') {
    . "$PSScriptRoot/pkg-tools.ps1"
    $tool = Get-OpenOrbisPkgTool $Toolchain
    $packageHash = (Get-FileHash -LiteralPath $Eboot).Hash.ToLowerInvariant()
    $app = Expand-OpenOrbisPackage $tool $Eboot "$Output/package"
    $Eboot = "$app/eboot.bin"
}
$imageHash = (Get-FileHash -LiteralPath $Eboot).Hash
$user = Join-Path $Output 'user'
if ($ProfileSource) { $copiedSaves = Copy-OpenOrbisTestSaves $ProfileSource $user }
foreach ($subdir in 'savedata', 'inputs', 'trophy') {
    [void][IO.Directory]::CreateDirectory((Join-Path $user "home\1000\$subdir"))
}
$config = @{
    Log = @{ sync = $true; skip_duplicate = $false; flush_level = 'info'; separate = $false }
}
if ($Readback) { $config.GPU = @{ readbacks_mode = 2; readback_linear_images_enabled = $true } }
if ($Keyboard -or $Mouse) {
    $config.Input = @{ use_keyboard_as_keyboard = [bool]$Keyboard; use_mice_as_mice = [bool]$Mouse }
}
$utf8 = [Text.UTF8Encoding]::new($false)
if ($InputBindings.Count) {
    foreach ($line in $InputBindings) {
        if ($line -cnotmatch '\A[a-z_0-9]+(:[1-4])? *= *[a-z_0-9]+\z') { throw "Expected an input binding: $line" }
    }
    [void][IO.Directory]::CreateDirectory("$user/input_config")
    [IO.File]::WriteAllLines("$user/input_config/default.ini", $InputBindings, $utf8)
}
[IO.File]::WriteAllText((Join-Path $user 'config.json'), ($config | ConvertTo-Json), $utf8)
$startInfo = [Diagnostics.ProcessStartInfo]::new()
$startInfo.FileName = $Emulator
foreach ($value in '-g',$Eboot,'--ignore-game-patch','-f','false') {
    $startInfo.ArgumentList.Add($value)
}
if ($GameArguments.Count -or $HostEntropy) {
    # shadPS4 0.21 supplies argv[0] only when no arguments follow "--".
    # Give the CRT the same executable name so Main(string[]) sees all the arguments.
    $startInfo.ArgumentList.Add('--')
    $programIndex = $startInfo.ArgumentList.Count
    $startInfo.ArgumentList.Add('/app0/' + [IO.Path]::GetFileName($Eboot))
    foreach ($value in $GameArguments) { $startInfo.ArgumentList.Add($value) }
}
$startInfo.WorkingDirectory = $Output
$startInfo.UseShellExecute = $false
$startInfo.CreateNoWindow = $true
$startInfo.WindowStyle = 'Hidden'
$startInfo.RedirectStandardOutput = $true
$startInfo.RedirectStandardError = $true
# Each instance commits a console-sized memory region before starting the guest.
# Serialize runs even when MSBuild/test processes use different output directories.
$gate = [Threading.Mutex]::new($false, 'Local\OpenOrbis.ShadPS4.Test')
$owned = $false
$listener = $null
$provider = $null
$entropy = [hashtable]::Synchronized(@{ Client = $null; Blocks = 0 })
try {
    try { $owned = $gate.WaitOne([TimeSpan]::FromHours(1)) }
    catch [Threading.AbandonedMutexException] { $owned = $true }
    if (!$owned) { throw 'Timed out waiting for the emulator test slot.' }
    # The pinned SDL binary calls CreateFileMapping2(SEC_COMMIT) for 8448 MiB
    # before loading the image. Build processes can briefly consume this budget.
    $until = [DateTime]::UtcNow.AddSeconds(45)
    while ($IsWindows) {
        try { $mem = Get-CimInstance Win32_PerfRawData_PerfOS_Memory -ErrorAction Stop }
        catch { break } # Performance counters may be disabled.
        $free = [long]$mem.CommitLimit - [long]$mem.CommittedBytes
        if (!$mem -or $free -ge 9GB) { break }
        if ([DateTime]::UtcNow -ge $until) {
            Write-Warning "Only $([int]($free/1MB)) MiB of commit available. shadPS4 may fail before guest startup."
            break
        }
        Start-Sleep -Milliseconds 750
    }
    if ($HostEntropy) {
        # Keep the endpoint reserved until the guest exits. Only the first
        # connection is serviced. No entropy in argv, the profile or results.
        $listener = [Net.Sockets.TcpListener]::new([Net.IPAddress]::Loopback, 0)
        $listener.ExclusiveAddressUse = $true
        $listener.Start(1)
        $port = $listener.LocalEndpoint.Port
        $tag = [Guid]::NewGuid().ToString('N')
        $startInfo.ArgumentList[$programIndex] = "openorbis-host-v1:${port}:${tag}:" + $startInfo.ArgumentList[$programIndex]
        $provider = [PowerShell]::Create()
        [void]$provider.AddScript({
            param($listener, $tag, $state)
            $ErrorActionPreference = 'Stop'
            $client = $null
            try {
                $client = $listener.AcceptTcpClient()
                $state.Client = $client
                $client.NoDelay = $true
                $client.SendTimeout = 5000
                $stream = $client.GetStream()
                $id = [Text.Encoding]::ASCII.GetBytes($tag)
                $stream.Write($id, 0, $id.Length)
                while ($stream.ReadByte() -eq 1) {
                    $block = [Security.Cryptography.RandomNumberGenerator]::GetBytes(16384)
                    try { $stream.Write($block, 0, $block.Length); $state.Blocks++ }
                    finally { [Array]::Clear($block, 0, $block.Length) }
                }
            } finally {
                if ($client) { $client.Dispose() }
            }
        }.ToString()).AddArgument($listener).AddArgument($tag).AddArgument($entropy)
        $providerTask = $provider.BeginInvoke()
    }
    $process = [Diagnostics.Process]::Start($startInfo)
    try {
        $stdout = $process.StandardOutput.ReadToEndAsync()
        $stderr = $process.StandardError.ReadToEndAsync()
        $clock = [Diagnostics.Stopwatch]::StartNew()
        $timedOut = $false
        $callbackError = $null
        $callback = $null
        try {
            if ($ProcessStarted) {
                $callback = [PowerShell]::Create()
                $callback.Runspace.SessionStateProxy.SetVariable('ErrorActionPreference', 'Stop')
                [void]$callback.AddScript($ProcessStarted.ToString()).AddArgument($process).AddArgument($Output)
                $task = $callback.BeginInvoke()
                $timedOut = !$task.AsyncWaitHandle.WaitOne([Math]::Max(0L, $TimeoutSeconds * 1000 - $clock.ElapsedMilliseconds))
                if (!$timedOut) {
                    [void]$callback.EndInvoke($task)
                    if ($callback.HadErrors) { throw $callback.Streams.Error[0] }
                }
            }
            if (!$timedOut) {
                $timedOut = !$process.WaitForExit([Math]::Max(0L, $TimeoutSeconds * 1000 - $clock.ElapsedMilliseconds))
            }
        } catch {
            $callbackError = $_.Exception.Message
        } finally {
            if (!$process.HasExited) {
                $process.Kill()
                $process.WaitForExit()
            }
            if ($callback) {
                try { $callback.Stop() }
                finally { $callback.Dispose() }
            }
        }
        $hostCode = $process.ExitCode
        [IO.File]::WriteAllText((Join-Path $Output 'stdout.log'), $stdout.Result, $utf8)
        [IO.File]::WriteAllText((Join-Path $Output 'stderr.log'), $stderr.Result, $utf8)
    }
    finally { $process.Dispose() }
} finally {
    if ($listener) { $listener.Stop() }
    if ($entropy.Client) { $entropy.Client.Dispose() }
    if ($provider) { $provider.Dispose() }
    if ($owned) { $gate.ReleaseMutex() }
    $gate.Dispose()
}

$path = Join-Path $user 'log\shad_log.txt'
$log = if (Test-Path -LiteralPath $path) { [IO.File]::ReadAllText($path) } else { '' }
$tty = @([regex]::Matches($log, '(?m)^\[Tty\] [^\r\n]+') | ForEach-Object { $_.Value })
[IO.File]::WriteAllLines((Join-Path $Output 'guest.log'), [string[]]$tty, $utf8)
$tty | Write-Host
# This build's libkernel exit(int) logs an assertion and calls int3 (STATUS_BREAKPOINT).
# Match the specific source location and require the following line to contain the status.
$exitPattern = '(?m)^\[Debug\] <Critical> \([^\r\n]*\) process\.cpp:326 exit: Unreachable code!\r?\nExiting with status code (-?\d+)\r?$'
$exits = [regex]::Matches($log, $exitPattern)
$guestCode = if ($exits.Count -eq 1) { [int]$exits[0].Groups[1].Value } else { $null }
$unexpected = [regex]::Matches([regex]::Replace($log, $exitPattern, ''), '(?m)^\[[^\r\n]+\] <Critical> ').Count
$missing = @($Expect | Where-Object { !([string]::Join("`n", $tty)).Contains($_) })
$hostHex = '0x{0:X8}' -f $hostCode
$passed = !$callbackError -and !$timedOut -and $hostHex -eq '0x80000003' -and $guestCode -eq $ExpectedExitCode -and !$unexpected -and !$missing.Count
$result = [ordered]@{
    emulator = $lock.version
    commit = $lock.commit
    emulatorSha256 = $lock.exeSha256
    image = [IO.Path]::GetFileName($Eboot)
    imageSha256 = $imageHash.ToLowerInvariant()
    readback = [bool]$Readback
    gameArguments = @($GameArguments)
    timeoutSeconds = $TimeoutSeconds
    timedOut = $timedOut
    hostExitCode = $hostCode
    hostExitHex = $hostHex
    guestExitCode = $guestCode
    expectedGuestExitCode = $ExpectedExitCode
    unexpectedCritical = $unexpected
    expectedMarkers = @($Expect)
    missingMarkers = $missing
    passed = $passed
}
if ($packageHash) { $result.packageSha256 = $packageHash }
if ($HostEntropy) { $result.hostRandomBlocks = $entropy.Blocks }
if ($ProfileSource) { $result.saveFilesImported = $copiedSaves }
if ($Keyboard -or $Mouse) { $result.input = $config.Input }
if ($InputBindings.Count) { $result.inputBindings = $InputBindings }
if ($ProcessStarted) { $result.processStarted = $true }
if ($callbackError) { $result.callbackError = $callbackError }
[IO.File]::WriteAllText((Join-Path $Output 'result.json'), ($result | ConvertTo-Json), $utf8)
Write-Host "shadPS4 $hostHex, guest exit '$guestCode', timeout $timedOut, unexpected critical $unexpected"
Write-Host "Logs: $Output"
if ($callbackError) { throw "shadPS4 test callback failed: $callbackError. See $Output/result.json" }
if (!$passed) {
    throw "shadPS4 failed (host $hostHex, guest '$guestCode', expected $ExpectedExitCode, timeout $timedOut, critical $unexpected, missing markers [$($missing -join ', ')]). See $Output/result.json"
}
