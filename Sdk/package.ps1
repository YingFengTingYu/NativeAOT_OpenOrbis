#requires -Version 7.3
# Called by publish.ps1. Files and metadata come from the resolved project,
# never from a recursive scan of the project or a previously used PublishDir.
function Get-OpenOrbisPackagePlan($Assembly, $Options, $Files, $Locales) {
    $name = [IO.Path]::GetFileNameWithoutExtension($Assembly)
    $hash = [Security.Cryptography.SHA256]::HashData([Text.Encoding]::UTF8.GetBytes($name))
    $id = $Options.TitleId
    $content = $Options.ContentId
    if ($content) {
        if ($content -cnotmatch '^[A-Z]{2}[0-9]{4}-([A-Z]{4}[0-9]{5})_[0-9]{2}-[A-Z0-9]{16}$') {
            throw 'OpenOrbisContentId must use the form IV0000-DNET00001_00-EXAMPLE000000000.'
        }
        if (!$id) { $id = $Matches[1] }
        if ($id -cne $Matches[1]) { throw 'OpenOrbisContentId must contain the same OpenOrbisTitleId.' }
    }
    if (!$id) { $id = 'DNET{0:D5}' -f ([BitConverter]::ToUInt32($hash,0) % 100000) }
    if ($id -cnotmatch '^[A-Z]{4}[0-9]{5}$') { throw 'OpenOrbisTitleId needs four uppercase letters and five digits.' }
    if (!$content) { $content = 'IV0000-' + $id + '_00-' + [Convert]::ToHexString($hash,0,8) }
    if ($Options.Version -cnotmatch '^[0-9]{2}\.[0-9]{2}$') { throw 'Set OpenOrbisVersion in NN.NN format.' }

    # Language indices from OpenOrbis v0.5.4 include/orbis/_types/sys_service.h.
    $languages = 'ja','en','fr','es','de','it','nl','pt','ru','ko','zh-Hant','zh-Hans','fi','sv',
                 'da','no','pl','pt-BR','en-GB','tr','es-419','ar','fr-CA','cs','hu','el','ro','th','vi','id'
    $aliases = @{ 'zh'='zh-Hans'; 'zh-CN'='zh-Hans'; 'zh-TW'='zh-Hant'; 'en-US'='en'; 'pt-PT'='pt' }
    $titles = [ordered]@{ TITLE=$Options.Title }
    foreach ($record in $Locales) {
        $locale,$text = $record.Split('|',2)
        if ($aliases.ContainsKey($locale)) { $locale = $aliases[$locale] }
        $index = [Array]::FindIndex([string[]]$languages, [Predicate[string]]{ param($tag) $tag -eq $locale })
        if ($index -lt 0) { throw "Unsupported OpenOrbisLocalizedTitle language: $locale" }
        $field = 'TITLE_{0:D2}' -f $index
        if ($titles.Contains($field)) { throw "Duplicate OpenOrbisLocalizedTitle for $locale." }
        $titles[$field] = $text
    }
    foreach ($text in $titles.Values) {
        if ([string]::IsNullOrWhiteSpace($text) -or $text -match '[\x00-\x1f]' -or [Text.Encoding]::UTF8.GetByteCount($text) -gt 127) {
            throw 'An OpenOrbis title must be 1 to 127 UTF-8 bytes without control characters.'
        }
    }
    $icon = $Options.Icon
    if ($icon) {
        $icon = (Resolve-Path -LiteralPath $icon -ErrorAction Stop).Path
        $image = [Drawing.Image]::FromFile($icon)
        try {
            if ($image.Width -ne 512 -or $image.Height -ne 512 -or $image.RawFormat.Guid -ne [Drawing.Imaging.ImageFormat]::Png.Guid) {
                throw 'OpenOrbisIcon must be a 512x512 PNG.'
            }
        } finally { $image.Dispose() }
    }
    $items = [Collections.Generic.SortedDictionary[string,string]]::new([StringComparer]::OrdinalIgnoreCase)
    $seen = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
    foreach ($record in $Files) {
        # MSBuild may surface the same NuGet asset through several project
        # references. Only coalesce identical source/destination pairs.
        if (!$seen.Add($record)) { continue }
        $relative,$source = $record.Split('|',2)
        $relative = $relative.Replace('\','/')
        $parts = $relative.Split('/')
        if (!$source -or ![IO.Path]::IsPathFullyQualified($source) -or !(Test-Path -LiteralPath $source -PathType Leaf)) {
            throw "Invalid OpenOrbis package source: $source"
        }
        # The pinned LibOrbisPkg writes PFS names as ASCII, replacing other
        # characters with '?'. Its digest validation cannot detect this loss.
        if ($relative -cmatch '[^\x20-\x7e]') {
            throw "PkgTool 0.2.231 requires an ASCII package path. Set Link or TargetPath for: $relative"
        }
        if ($parts[0] -in 'eboot.bin','sce_sys','app.gp4',"$content.pkg") { throw "Reserved OpenOrbis package path: $relative" }
        foreach ($part in $parts) {
            if (!$part -or $part.EndsWith('.') -or $part.EndsWith(' ') -or
                $part.IndexOfAny([IO.Path]::GetInvalidFileNameChars()) -ge 0 -or
                $part -match '^(CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])(\.|$)') {
                throw "Unsafe OpenOrbis package path: $relative"
            }
        }
        if ($items.ContainsKey($relative)) { throw "Duplicate OpenOrbis package path: $relative" }
        $items.Add($relative,$source)
    }
    return @{ Name=$name; TitleId=$id; ContentId=$content; Version=$Options.Version; Titles=$titles; Icon=$icon; Files=$items }
}

function Write-OpenOrbisDefaultIcon([string]$Path) {
    # Original two-ring mark for applications without artwork. No font or
    # system theme dependency. The host pack targets Windows x64.
    $bitmap = [Drawing.Bitmap]::new(512,512,[Drawing.Imaging.PixelFormat]::Format24bppRgb)
    $canvas = [Drawing.Graphics]::FromImage($bitmap)
    $gradient = [Drawing.Drawing2D.LinearGradientBrush]::new([Drawing.Rectangle]::new(0,0,512,512),
        [Drawing.Color]::FromArgb(29,45,94), [Drawing.Color]::FromArgb(16,19,41), [single]55)
    $left = [Drawing.Pen]::new([Drawing.Color]::FromArgb(78,224,205),[single]36)
    $right = [Drawing.Pen]::new([Drawing.Color]::FromArgb(243,248,255),[single]36)
    try {
        $canvas.SmoothingMode = [Drawing.Drawing2D.SmoothingMode]::AntiAlias
        $canvas.FillRectangle($gradient,0,0,512,512)
        $canvas.DrawEllipse($left,85,151,210,210)
        $canvas.DrawEllipse($right,217,151,210,210)
        $canvas.DrawArc($left,85,151,210,210,0,90)
        $bitmap.Save($Path,[Drawing.Imaging.ImageFormat]::Png)
    } finally { $right.Dispose(); $left.Dispose(); $gradient.Dispose(); $canvas.Dispose(); $bitmap.Dispose() }
}

function Write-OpenOrbisSfo($Plan, [string]$Tool) {
    $path = 'sce_sys/param.sfo'
    $null = Invoke-OpenOrbisPkgTool $Tool @('sfo_new',$path)
    $fields = [ordered]@{ APP_TYPE=1; APP_VER=$Plan.Version; ATTRIBUTE=0; CATEGORY='gd';
        CONTENT_ID=$Plan.ContentId; DOWNLOAD_DATA_SIZE=0; SYSTEM_VER=0; TITLE_ID=$Plan.TitleId; VERSION=$Plan.Version }
    $sizes = @{ APP_VER=8; VERSION=8; CONTENT_ID=48; TITLE_ID=12; CATEGORY=4 }
    foreach ($name in $Plan.Titles.Keys) { $fields[$name]=$Plan.Titles[$name]; $sizes[$name]=128 }
    foreach ($name in $fields.Keys) {
        $type = if ($sizes[$name]) { 'Utf8' } else { 'Integer' }
        $size = $sizes[$name] ?? 4
        $null = Invoke-OpenOrbisPkgTool $Tool @('sfo_setentry',$path,$name,'--type',$type,'--maxsize',$size,'--value',$fields[$name])
    }
}

function Write-OpenOrbisProject($Plan, [string]$Directory, [string]$Tool) {
    $gp4 = "$Directory/app.gp4"
    # Use the pinned OpenOrbis skeleton. The generator splits --files on
    # whitespace and has a fixed sample directory tree. Build the actual
    # item list and directories with XML APIs so names are not shell syntax.
    & "$(Split-Path -Parent $Tool)/create-gp4.exe" -out app.gp4 "--content-id=$($Plan.ContentId)" --files 'eboot.bin sce_sys/param.sfo sce_sys/icon0.png'
    if ($LASTEXITCODE) { throw 'create-gp4 failed.' }
    [xml]$doc = Get-Content -LiteralPath $gp4 -Raw
    $tree = $doc.SelectSingleNode('/psproject/rootdir')
    $tree.RemoveAll()
    $dirs = @{ ''=$tree }
    $list = $doc.SelectSingleNode('/psproject/files')
    $list.RemoveAll()
    $list.SetAttribute('img_no','0')
    foreach ($relative in (@('eboot.bin','sce_sys/param.sfo','sce_sys/icon0.png') + @($Plan.Files.Keys))) {
        $parts = $relative.Split('/')
        $parent = ''
        for ($i=0; $i -lt $parts.Length-1; $i++) {
            $path = $parent + '/' + $parts[$i]
            if (!$dirs.ContainsKey($path)) {
                $dir = $doc.CreateElement('dir')
                $dir.SetAttribute('targ_name',$parts[$i])
                $dirs[$path] = $dirs[$parent].AppendChild($dir)
            } elseif ($dirs[$path].GetAttribute('targ_name') -cne $parts[$i]) {
                throw "Inconsistent directory case in OpenOrbis package path: $relative"
            }
            $parent = $path
        }
        $node = $doc.CreateElement('file')
        $node.SetAttribute('targ_path',$relative)
        $node.SetAttribute('orig_path',$relative)
        [void]$list.AppendChild($node)
    }
    $doc.Save($gp4)
}

function New-OpenOrbisPackage($Plan, [string]$Directory, [string]$Toolchain) {
    $tool = Get-OpenOrbisPkgTool $Toolchain
    $root = [IO.Path]::GetFullPath($Directory)
    $leaf = 'pkg-' + [Guid]::NewGuid().ToString('N').Substring(0,12)
    $stage = (New-Item -ItemType Directory -Path (Join-Path $root $leaf)).FullName
    Push-Location -LiteralPath $stage
    try {
        [void][IO.Directory]::CreateDirectory("$stage/sce_sys")
        [IO.File]::Copy("$root/eboot.bin","$stage/eboot.bin")
        if ($Plan.Icon) { [IO.File]::Copy($Plan.Icon,"$stage/sce_sys/icon0.png") }
        else { Write-OpenOrbisDefaultIcon "$stage/sce_sys/icon0.png" }
        foreach ($item in $Plan.Files.GetEnumerator()) {
            $dest = Join-Path $stage $item.Key
            [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($dest))
            [IO.File]::Copy($item.Value,$dest)
        }
        Write-OpenOrbisSfo $Plan $tool
        Write-OpenOrbisProject $Plan $stage $tool
        $null = Invoke-OpenOrbisPkgTool $tool @('pkg_build','app.gp4','.')
        $archive = "$stage/$($Plan.ContentId).pkg"
        if (!(Test-Path -LiteralPath $archive -PathType Leaf)) { throw 'PkgTool did not produce the expected PKG.' }
        $checks = Confirm-OpenOrbisPackage $tool $archive
        # Check the actual published file names and bytes, not just the
        # archive's internal consistency. Keep scratch files outside the GP4.
        $verify = Join-Path $stage ('verify-' + [Guid]::NewGuid().ToString('N'))
        $null = Invoke-OpenOrbisPkgTool $tool @('pkg_extract',$archive,$verify)
        foreach ($path in (@('eboot.bin') + @($Plan.Files.Keys))) {
            if ((Get-FileHash -LiteralPath "$stage/$path").Hash -ne (Get-FileHash -LiteralPath "$verify/uroot/$path").Hash) {
                throw "OpenOrbis PKG round-trip mismatch: $path"
            }
        }
        $info = [ordered]@{
            titleId=$Plan.TitleId; contentId=$Plan.ContentId; version=$Plan.Version; titles=$Plan.Titles
            files=@('eboot.bin','sce_sys/param.sfo','sce_sys/icon0.png') + @($Plan.Files.Keys)
            ebootSha256=(Get-FileHash -LiteralPath "$stage/eboot.bin").Hash.ToLowerInvariant()
            iconSha256=(Get-FileHash -LiteralPath "$stage/sce_sys/icon0.png").Hash.ToLowerInvariant()
            pkgSha256=(Get-FileHash -LiteralPath $archive).Hash.ToLowerInvariant()
            checks=$checks
        }
        $info | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath "$root/package.json" -Encoding utf8NoBOM
        [IO.File]::Move($archive,"$root/app.pkg",$true)
        Write-Host "PASS OpenOrbis PKG $($Plan.ContentId) ($checks checks, $($info.files.Count) files) -> $($Plan.Name).pkg"
    } finally {
        Pop-Location
        if ((Split-Path -Parent $stage) -ne $root -or (Split-Path -Leaf $stage) -cne $leaf) { throw 'Unexpected package staging directory.' }
        Remove-Item -LiteralPath $stage -Recurse -Force
    }
}
