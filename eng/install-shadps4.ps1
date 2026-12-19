[CmdletBinding()]
param(
    [string] $Directory = (Join-Path (Split-Path $PSScriptRoot) 'shadps4'),
    [string] $Archive
)
$ErrorActionPreference = 'Stop'
$lock = Get-Content -LiteralPath (Join-Path $PSScriptRoot 'shadps4.lock.json') -Raw | ConvertFrom-Json
$exe = Join-Path $Directory 'shadPS4.exe'
if (!(Test-Path -LiteralPath $exe -PathType Leaf)) {
    $download = !$Archive
    if ($download) {
        $Archive = Join-Path ([IO.Path]::GetTempPath()) ("shadps4-" + [Guid]::NewGuid() + ".zip")
    }
    try {
        if ($download) {
            & curl.exe --fail --location --show-error --retry 3 --output $Archive $lock.url
            if ($LASTEXITCODE) { throw "Download failed ($LASTEXITCODE)" }
        }
        if ((Get-FileHash -LiteralPath $Archive).Hash -ne $lock.sha256) {
            throw "Invalid shadPS4 archive SHA-256: $Archive"
        }
        Expand-Archive -LiteralPath $Archive -DestinationPath $Directory
    }
    finally {
        if ($download -and (Test-Path -LiteralPath $Archive)) {
            Remove-Item -LiteralPath $Archive
        }
    }
}
if ((Get-FileHash -LiteralPath $exe).Hash -ne $lock.exeSha256) {
    throw "Unexpected shadPS4 binary at $exe. Select an empty directory with -Directory."
}
(Resolve-Path -LiteralPath $exe).Path
