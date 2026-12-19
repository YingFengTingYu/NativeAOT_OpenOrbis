#requires -Version 7.3
# Pass a trusted, fast test application which exits with status 0 (e.g. a clean template).
[CmdletBinding()]
param(
    [Parameter(Mandatory)] [string] $Eboot,
    [Parameter(Mandatory)] [string] $Out,
    [string] $Emulator = $env:SHADPS4
)
$ErrorActionPreference = 'Stop'
if (Test-Path -LiteralPath $Out) { throw "Use a fresh test directory: $Out" }
$Out = [IO.Directory]::CreateDirectory($ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Out)).FullName
$runner = "$PSScriptRoot/run-shadps4.ps1"
$app = @{ Eboot = $Eboot; Emulator = $Emulator }
$source = "$Out/previous/user"
foreach ($folder in 'data/save', 'home/1000/savedata/DEMO00001', 'home/1000/inputs', 'patches', 'log') {
    [void][IO.Directory]::CreateDirectory("$source/$folder")
    [IO.File]::WriteAllText("$source/$folder/marker.dat", $folder)
}
[IO.File]::WriteAllText("$source/data/save/old.log", 'old')
& $runner @app -Output "$Out/import" -ProfileSource $source -Keyboard -Mouse -ProcessStarted {
    param($app, $directory)
    [IO.File]::WriteAllText("$directory/started.txt", $app.Id.ToString())
}
$record = Get-Content -Raw -LiteralPath "$Out/import/result.json" | ConvertFrom-Json
if (!$record.passed -or !$record.processStarted -or !$record.input.use_mice_as_mice -or !$record.input.use_keyboard_as_keyboard -or
    $record.saveFilesImported -ne 2 -or ![IO.File]::Exists("$Out/import/started.txt")) { throw 'Unexpected result.' }
foreach ($folder in 'data/save', 'home/1000/savedata/DEMO00001') {
    if ([IO.File]::ReadAllText("$Out/import/user/$folder/marker.dat") -cne $folder) { throw "Missing $folder" }
}
foreach ($excluded in 'data/save/old.log', 'log/marker.dat', 'patches/marker.dat', 'home/1000/inputs/marker.dat') {
    if ([IO.File]::Exists("$Out/import/user/$excluded")) { throw "Imported $excluded" }
}
function Confirm-Rejection([string]$Name, [hashtable]$Options, [string]$Expected) {
    try { & $runner @app -Output "$Out/$Name" @Options }
    catch {
        if ($_.Exception.Message.Contains($Expected)) { return }
        throw
    }
    throw "Expected failure for $Name"
}
Confirm-Rejection invalid @{ InputBindings = @("cross = x`ninvalid = y") } 'Expected an input binding'
[void](New-Item -Type Junction -Path "$source/data/link" -Target "$source/patches")
try { Confirm-Rejection link @{ ProfileSource = $source } 'Linked save path' }
finally { [IO.Directory]::Delete("$source/data/link") }
[IO.File]::WriteAllText("$source/data/save/eboot.bin", 'reject')
Confirm-Rejection program @{ ProfileSource = $source } 'Program file in save data'
Confirm-Rejection callback @{ ProcessStarted = { throw 'runner-callback-stop' } } 'runner-callback-stop'
Confirm-Rejection timeout @{ ProcessStarted = { Start-Sleep -Seconds 30 }; TimeoutSeconds = 1 } 'timeout True'
$timeout = Get-Content -Raw -LiteralPath "$Out/timeout/result.json" | ConvertFrom-Json
$callback = Get-Content -Raw -LiteralPath "$Out/callback/result.json" | ConvertFrom-Json
if ($timeout.passed -or !$timeout.timedOut -or $callback.passed -or !$callback.callbackError) { throw 'Failure was not recorded.' }
Write-Host 'PASS input options, isolated save data, rejections, callbacks and timeout'
