#requires -Version 7.3
# Only copy deterministic guest output, package metadata and the audited import set.
# Raw shadPS4 logs contain host paths, device identifiers and account information.
function Export-BindingProbe {
    param(
        [string]$Native, [string]$Managed, [string]$Target,
        [string[]]$Calls, [string[]]$Placeholders, [string[]]$ErrorOnly
    )
    $obj = "$Managed/obj/Release/net11.0-openorbis/openorbis"
    # Check the actual ILC input, including SDK installations with spaces in the path.
    $refs = @(Get-Content -LiteralPath "$obj/app.o.rsp" | ForEach-Object {
        if ($_ -match '^-r:"?([^"]+[\\/]OpenOrbis\.Bindings\.dll)"?$') { $Matches[1] }
    })
    if ($refs.Count -ne 1) { throw 'Expected a single OpenOrbis.Bindings assembly in the ILC inputs.' }
    $assembly = Get-Item -LiteralPath $refs[0]
    $report = Get-Content -LiteralPath "$($assembly.DirectoryName)/report.json" -Raw | ConvertFrom-Json
    if (!$report.passed -or $report.assembly.sha256 -ne (Get-FileHash -LiteralPath $assembly.FullName).Hash) {
        throw 'A different binding assembly was passed to ILC than the one audited.'
    }
    $manifest = Get-Content -LiteralPath "$obj/package.json" -Raw | ConvertFrom-Json
    $run = Get-Content -LiteralPath "$Managed/run/result.json" -Raw | ConvertFrom-Json
    $audit = Get-Content -LiteralPath "$obj/audit.log" -Raw
    if (!$run.passed -or !$run.packageSha256 -or $manifest.pkgSha256 -cne $run.packageSha256 -or
        $manifest.ebootSha256 -cne $run.imageSha256 -or !$audit.Contains("SELF sha256=$($run.imageSha256)") -or
        !$audit.Contains('PASS OpenOrbis ELF, SELF and static Jaguar ISA checks')) {
        throw 'The executed package, image and ELF audit must agree.'
    }
    $control = Get-Content -LiteralPath "$Native/run/result.json" -Raw | ConvertFrom-Json
    if (!$control.passed -or $control.imageSha256 -ne (Get-FileHash -LiteralPath "$Native/eboot.bin").Hash -or
        $control.emulatorSha256 -cne $run.emulatorSha256 -or $run.commit -cne $report.shadPS4.commit) {
        throw 'Native control not verified.'
    }
    $imports = Get-Content -LiteralPath "$obj/bindings.json" -Raw | ConvertFrom-Json -AsHashtable
    $actual = @($imports.Values | ForEach-Object { $_ })
    if (Compare-Object -ReferenceObject $Calls -DifferenceObject $actual -CaseSensitive) {
        throw "Expected only the checked calls, got $actual"
    }
    foreach ($name in @($Placeholders) + @($ErrorOnly)) {
        if ($name -and $name -cnotin $Calls) { throw "Missing call $name" }
    }
    $results = foreach ($module in $imports.Keys) {
        foreach ($name in $imports[$module]) {
            $status = if ($name -cin $Placeholders) { 'called-emulator-placeholder' }
                      elseif ($name -cin $ErrorOnly) { 'called-error-path-only' }
                      else { 'called' }
            [pscustomobject]@{module=$module; symbol=$name; simulator=$status; hardware='unverified'}
        }
    }
    $nativeDir = (New-Item -ItemType Directory -Path "$Target/native").FullName
    $managedDir = (New-Item -ItemType Directory -Path "$Target/managed").FullName
    Copy-Item -LiteralPath "$Native/run/guest.log","$Native/run/result.json","$Native/elf.json" -Destination $nativeDir
    [ordered]@{
        sdk = $assembly.Directory.Parent.Name
        assemblySha256 = $report.assembly.sha256
        coverageSha256 = $report.manifests[0].sha256
    } | ConvertTo-Json | Set-Content "$managedDir/assembly.json" -Encoding utf8NoBOM
    Copy-Item -LiteralPath "$Managed/run/guest.log","$Managed/run/result.json","$obj/package.json","$obj/bindings.json" -Destination $managedDir
    $audit -split '\r?\n' | Where-Object { $_ -and $_ -notmatch '^DISPATCH ' } |
        Set-Content "$managedDir/audit.log" -Encoding utf8NoBOM
    $results | Export-Csv "$Target/calls.csv" -Encoding utf8NoBOM
    Get-ChildItem -LiteralPath $Target -File -Recurse | ForEach-Object {
        if (Select-String -LiteralPath $_.FullName -Pattern '(?:[a-z]:[\\/]|/Users/|/home/[^0-9])') {
            throw "Review local paths in $($_.Name) before exporting."
        }
    }
}
