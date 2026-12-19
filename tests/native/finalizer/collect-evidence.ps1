#requires -Version 7.3
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$RunRoot,
    [string]$Evidence = "$PSScriptRoot/evidence"
)
$ErrorActionPreference = 'Stop'
$RunRoot = (Resolve-Path -LiteralPath $RunRoot).Path
$Evidence = (New-Item -ItemType Directory $Evidence).FullName
Copy-Item -LiteralPath "$RunRoot/summary.csv" -Destination $Evidence
foreach ($row in Import-Csv "$RunRoot/summary.csv") {
    $dir = Join-Path $RunRoot $row.Case
    $run = "$dir/run-$($row.Round)"
    $result = Get-Content -Raw "$run/result.json" | ConvertFrom-Json
    if ($result.imageSha256 -ne (Get-FileHash "$dir/eboot.bin").Hash -or
        $result.hostExitHex -ne $row.Host -or [string]$result.guestExitCode -ne $row.Guest -or
        [string]$result.passed -ne $row.Passed) {
        throw "Result does not match the image and summary for $run."
    }
    $log = Get-Content "$run/user/log/shad_log.txt"
    if ($log -match 'stubs\.cpp:\d+ .* Stub: .* called') { throw "Called an unresolved import in $run." }
    $dst = (New-Item -ItemType Directory "$Evidence/$($row.Case)/run-$($row.Round)").FullName
    Copy-Item -LiteralPath "$run/result.json","$run/guest.log","$run/order.log" -Destination $dst
    if ($row.Round -eq '1') {
        $elf = Get-Content "$dir/readelf.txt"
        if ($elf -match 'INTERP|ld-linux|libc\.so') { throw "Unexpected ELF dependency in $dir." }
        $elf -match 'Machine:| NEEDED |\(NEEDED\)|^\s+TLS\s+' | Set-Content "$dst/../elf.log"
        if ($row.Case -ne 'renameOnly') {
            $instructions = Select-String -Path "$dir/disasm.txt" -Pattern '<local_state>' -Context 0,6
            if (!(($instructions.Context.PostContext) -match 'movq\s+%fs:0x0')) { throw "Missing FS load in $dir." }
            $instructions | ForEach-Object {
                $_.Line
                $_.Context.PostContext
            } | Set-Content "$dst/../tls.log"
        }
    }
}
