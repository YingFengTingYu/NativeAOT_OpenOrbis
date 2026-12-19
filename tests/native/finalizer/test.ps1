#requires -Version 7.3
[CmdletBinding()]
param(
    [ValidateSet('handshake','early','renameOnly','waitRename','prewarm')]
    [string[]]$Cases = @('handshake','early','renameOnly','waitRename','prewarm'),
    [ValidateRange(0,500000)][int]$DelayUs = 2000,
    [ValidateRange(1,50)][int]$Rounds = 1,
    [string]$Toolchain = $env:OO_PS4_TOOLCHAIN,
    [string]$Runner = "$PSScriptRoot/../../../eng/run-shadps4.ps1",
    [string]$Out = "$PSScriptRoot/../../../artifacts/race/$(Get-Date -Format yyyyMMdd-HHmmss-fff)"
)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$Runner = (Resolve-Path -LiteralPath $Runner).Path
$env:OO_PS4_TOOLCHAIN = $Toolchain = (Resolve-Path $Toolchain).Path
$lib = "$Toolchain/lib"
$Out = (New-Item -ItemType Directory $Out).FullName
$results = @()
foreach ($case in $Cases) {
    $wait = [int]($case -eq 'handshake')
    $tls = [int]($case -ne 'renameOnly')
    $named = [int]($case -eq 'waitRename')
    $prewarm = [int]($case -eq 'prewarm')
    $dir = (New-Item -ItemType Directory "$Out/$case").FullName
    $defines = @("-DWAIT_FOR_TLS=$wait","-DUSE_TLS=$tls","-DDELAY_US=$DelayUs","-DWAIT_RENAME_ONLY=$named","-DPREWARM=$prewarm")
    clang --target=x86_64-ps4-elf -march=x86-64-v2 -fPIC -O2 -Wall -Wextra -Werror -std=c11 -isysroot $Toolchain -isystem "$Toolchain/include" @defines -c "$PSScriptRoot/race.c" -o "$dir/race.o"
    ld.lld -m elf_x86_64 -pie --script "$Toolchain/link.x" --eh-frame-hdr -L $lib "-Map=$dir/race.map" -o "$dir/race.elf" "$dir/race.o" -lc -lkernel "$lib/crt1.o" "$lib/crti.o" "$lib/crtn.o"
    Push-Location $dir
    try {
        & "$Toolchain/bin/windows/create-fself.exe" "-in=race.elf" "-out=race.oelf" --eboot "./eboot.bin" --paid 0x3800000000000011
        llvm-readelf -h -l -d race.elf | Set-Content readelf.txt
        llvm-objdump -d race.elf | Set-Content disasm.txt
    } finally { Pop-Location }
    for ($i = 1; $i -le $Rounds; $i++) {
        $run = "$dir/run-$i"
        $marker = "FINALIZER wait=$wait tls=$tls delay_us=$DelayUs named_wait=$named prewarm=$prewarm ready="
        if ($wait) { $marker += '1 exit=0' }
        try { & $Runner -Eboot "$dir/eboot.bin" -Output $run -Expect $marker }
        catch {
            if (!(Test-Path "$run/result.json")) { throw }
            Write-Warning $_
        }
        $r = Get-Content -Raw "$run/result.json" | ConvertFrom-Json
        Select-String -Path "$run/user/log/shad_log.txt" -Pattern 'FINALIZER wait=|posix_pthread_rename_np: name = .NET Finalizer|<Critical>|Exiting with status code' |
            ForEach-Object Line | Set-Content "$run/order.log"
        $results += [pscustomobject]@{
            Case = $case; DelayUs = $DelayUs; Round = $i; Guest = $r.guestExitCode
            Host = $r.hostExitHex; Passed = $r.passed
        }
        $results | Export-Csv "$Out/summary.csv"
    }
}
$results | Format-Table
if ($results | Where-Object { !$_.Passed }) { throw "Runner failures recorded in $Out/summary.csv" }
