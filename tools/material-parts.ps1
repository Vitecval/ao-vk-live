$setupModules = Join-Path $PSHOME 'Modules'
$env:PSModulePath = (@($setupModules) + @($env:PSModulePath -split ';' | Where-Object { $_ -and $_ -ine $setupModules })) -join ';'
# Companion archives are complete material packages, each independently hashed.
. (Join-Path $PSScriptRoot 'material-download.ps1')
. (Join-Path $PSScriptRoot 'setup-safety.ps1')
function Test-AoMaterialNeeded([string]$Relative,[string]$Package,$RequiredAssets,$PinnedHashes) {
    if ($null -ne $RequiredAssets -and !$RequiredAssets.ContainsKey($Relative)) { return $false }
    return (Get-AoSetupHash (Join-Path $Package $Relative)) -ine $PinnedHashes[$Relative]
}
function Test-AoMaterialMember($Part, [string]$Relative, [bool]$SourceOnly) {
    if ($SourceOnly) {
        return ($Relative -cmatch '^randy-vk/packs/ao-(modern-icc|icc-enhanced-original|cyber-icc|cyber-characters|cyber-world|penumbra-078|reworked-characters)/[A-Za-z0-9_-]+\.png$')
    }
    if (Test-AoPublicMaterialPart $Part) {
        # Public overlays contain PNGs only. Manifests/licenses remain in the
        # small bootstrap; neither another pack nor a cache payload is allowed.
        if ($Part.name -cmatch '^ao-vk-live-0\.7\.8-materials-environment-[0-9]{3}\.zip$') {
            return ($Relative -cmatch '^randy-vk/packs/ao-penumbra-078/[A-Za-z0-9_-]+\.png$')
        }
        if ($Part.name -cmatch '^ao-vk-live-0\.7\.8-materials-characters-[0-9]{3}\.zip$') {
            return ($Relative -cmatch '^randy-vk/packs/ao-reworked-characters/[A-Za-z0-9_-]+\.png$')
        }
        return $false
    }
    return ($Relative -match '^randy-vk/(packs/ao-((modern|cyber)-icc|icc-enhanced-original|cyber-characters|cyber-world)/[A-Za-z0-9_-]+\.png|cache/materials/[a-f0-9]{16}\.rvkm)$')
}
function Copy-AoMaterialEntry($Entry, [string]$Target) {
    $digest = [Security.Cryptography.SHA256]::Create()
    try {
        $inputStream = $Entry.Open()
        try {
            $hashingStream = [Security.Cryptography.CryptoStream]::new($inputStream, $digest, [Security.Cryptography.CryptoStreamMode]::Read)
            try {
                $output = [IO.File]::Open($Target, [IO.FileMode]::CreateNew, [IO.FileAccess]::Write, [IO.FileShare]::None)
                try { $hashingStream.CopyTo($output, 262144) }
                finally { $output.Dispose() }
                $actual = [BitConverter]::ToString($digest.Hash).Replace('-', '').ToLowerInvariant()
            } finally { $hashingStream.Dispose() }
        } finally { $inputStream.Dispose() }
    } finally { $digest.Dispose() }
    [IO.File]::SetLastWriteTime($Target, $Entry.LastWriteTime.DateTime)
    return $actual
}
function Expand-AoMaterialParts($Package, $Manifest, [string]$Client, [scriptblock]$ProgressCallback, $Stages, $Completed, $AssetVerified) {
    if (!$Manifest.materialParts) { return }
    $sourceOnly=$Manifest.PSObject.Properties['materialDelivery'] -and $Manifest.materialDelivery -ceq 'source-png-v1'
    Assert-AoSetupPath $Package
    $pinnedHashes = @{}
    foreach ($entry in $Manifest.assets.PSObject.Properties) { $pinnedHashes[$entry.Name] = [string]$entry.Value }
    if ($Manifest.artworkLicense) {
        if ($Manifest.artworkLicense.file -cne 'LICENSE-TEXTURES.md' -or $Manifest.artworkLicense.sha256 -cnotmatch '^[a-f0-9]{64}$' -or
            !(Test-Path -LiteralPath (Join-Path $Package 'LICENSE-TEXTURES.md')) -or
            (Get-FileHash -LiteralPath (Join-Path $Package 'LICENSE-TEXTURES.md') -Algorithm SHA256).Hash -ine $Manifest.artworkLicense.sha256) { throw 'The HD artwork license is missing or modified. Extract a fresh Full HD Setup.' }
    }
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $cache = Join-Path $Package '.ao-vk-downloads'
    if ((Test-Path -LiteralPath $cache) -and ((Get-Item -LiteralPath $cache -Force).Attributes -band [IO.FileAttributes]::ReparsePoint)) { throw 'Unsafe download cache link; extract Setup to a new folder.' }
    New-Item -ItemType Directory -Force -Path $cache | Out-Null
    $lock = $null
    try { $lock = [IO.File]::Open((Join-Path $cache 'setup.lock'), [IO.FileMode]::OpenOrCreate, [IO.FileAccess]::ReadWrite, [IO.FileShare]::None) }
    catch { throw 'Another Full HD setup is using this folder. Close it before retrying.' }
    try {
    $archives = @{}; $pending = [Collections.Generic.List[object]]::new(); [long]$downloadBytes = 0; [long]$unpackedBytes = 0
    $identities = New-Object 'System.Collections.Generic.HashSet[string]' ([StringComparer]::Ordinal)
    $members = New-Object 'System.Collections.Generic.HashSet[string]' ([StringComparer]::Ordinal)
    $checkedMembers = 0
    foreach ($part in $Manifest.materialParts) {
        if ($part.sha256 -notmatch '^[a-f0-9]{64}$') { throw 'Invalid material package descriptor.' }
        Assert-AoMaterialRelease $Manifest $part
        if ((Test-AoPublicMaterialPart $part) -and !$Manifest.artworkLicense) { throw 'Public material overlays require the pinned Setup artwork license.' }
        if (!$sourceOnly -and !(Test-AoPublicMaterialPart $part) -and $part.name -notmatch '^ao-vk-live-[A-Za-z0-9.-]+-materials-[0-9]+\.zip$') { throw 'Invalid material package descriptor.' }
        if (!$identities.Add([string]$part.name)) { throw 'Duplicate material package descriptor.' }
        if ((Test-AoPublicMaterialPart $part) -and @($part.notices.PSObject.Properties | Where-Object { $null -ne $_ }).Count) { throw 'Public material archives contain PNG files only; their license belongs in Setup.' }
        $notices = @{}
        foreach ($notice in @($part.notices.PSObject.Properties)) {
            if (!$notice) { continue }
            if ($notice.Name -cne 'LICENSE-TEXTURES.md' -or $notice.Value -cnotmatch '^[a-f0-9]{64}$' -or $notice.Value -cne $Manifest.artworkLicense.sha256) { throw 'Invalid companion artwork-license descriptor.' }
            $notices[$notice.Name] = [string]$notice.Value
        }
        if (!$sourceOnly -and !(Test-AoPublicMaterialPart $part) -and $Manifest.artworkLicense -and !$notices.ContainsKey('LICENSE-TEXTURES.md')) { throw 'Companion is missing the pinned artwork license.' }
        $allowed = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
        $needed = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
        foreach ($relative in $part.files) {
            $checkedMembers++
            if ($checkedMembers % 256 -eq 1) { Write-AoMaterialProgress "Checking HD texture list: $checkedMembers files ($($part.name))" -1 $ProgressCallback }
            if (!(Test-AoMaterialMember $part ([string]$relative) $sourceOnly) -or !$members.Add([string]$relative) -or $pinnedHashes[$relative] -notmatch '^[a-f0-9]{64}$') { throw 'Invalid or duplicate pinned material member.' }
            $null = $allowed.Add($relative)
            if (Test-AoMaterialNeeded $relative $Package $Stages $pinnedHashes) { $null = $needed.Add($relative) }
        }
        if (!$needed.Count) { continue }
        foreach ($name in $notices.Keys) { $null = $allowed.Add($name) }
        $pending.Add(@{ part=$part; allowed=$allowed; needed=$needed; notices=$notices })
        $unpackedBytes += [long]$part.unpackedBytes
        Write-AoMaterialProgress 'Checking saved Full HD packs...' -1 $ProgressCallback
        foreach ($directory in @(Get-AoMaterialSearchFolders $Package $cache)) {
            $candidate = Join-Path $directory $part.name
            Assert-AoSetupPath $candidate
            if (Test-AoMaterialArchive $candidate $part) { $archives[$part.name] = $candidate; Write-Host "Reusing verified $($part.name)."; break }
            if (Test-Path -LiteralPath $candidate) { Write-Host "Checksum/size mismatch: ignoring $candidate and seeking the pinned release copy." }
        }
        if (!$archives.ContainsKey($part.name)) { $downloadBytes += [long]$part.bytes }
    }
    if (!$pending.Count) {
        Write-AoMaterialProgress 'Existing HD textures verified; no material download or unpacking is needed.' -1 $ProgressCallback
        return
    }
    Assert-AoMaterialSpace $Package $Client ($downloadBytes) ([long]$Manifest.installBytes)
    Write-Host ('Full HD: {0} material packs; {1:N2} GiB to download; {2:N2} GiB to prepare.' -f $pending.Count, ($downloadBytes / 1GB), ($unpackedBytes / 1GB))
    $index = 0
    foreach ($plan in $pending) {
        $part = $plan.part
        $index++
        if (!$archives.ContainsKey($part.name)) { $archives[$part.name] = Receive-AoMaterialArchive $cache $Manifest $part "Downloading HD $index of $($pending.Count)" $ProgressCallback }
    }
    # No game file is changed until every required archive has passed its pin.
    foreach ($plan in $pending) {
        $part = $plan.part
        $allowed = $plan.allowed
        $neededSet = $plan.needed
        $notices = $plan.notices
        $archive = $archives[$part.name]
        Write-AoMaterialProgress "Preparing verified HD textures: $($part.name)" -1 $ProgressCallback
        $zip = [IO.Compression.ZipFile]::OpenRead($archive)
        try {
            $found = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
            $prepared = 0
            foreach ($entry in $zip.Entries) {
                $prepared++
                if ($prepared % 64 -eq 1) { Write-AoMaterialProgress "Staging HD textures: $prepared / $($allowed.Count)" -1 $ProgressCallback }
                $relative = $entry.FullName.Replace('\','/')
                $isNotice = $notices.ContainsKey($relative)
                $expectedHash = if ($isNotice) { $notices[$relative] } else { $pinnedHashes[$relative] }
                if (!$allowed.Contains($relative) -or !$expectedHash -or !$found.Add($relative)) { throw 'Unexpected or duplicate companion archive entry.' }
                if ($isNotice) {
                    $inputStream=$entry.Open()
                    try { $actual=(Get-FileHash -InputStream $inputStream -Algorithm SHA256).Hash.ToLowerInvariant() }
                    finally { $inputStream.Dispose() }
                } elseif ($neededSet.Contains($relative)) {
                    $target=[string]$Stages[$relative]
                    $parent=[IO.Path]::GetDirectoryName($target)
                    Assert-AoSetupPath $parent
                    [IO.Directory]::CreateDirectory($parent) | Out-Null
                    Assert-AoSetupPath $target
                    $actual=Copy-AoMaterialEntry $entry $target
                } else { continue }
                if ($actual -cne $expectedHash) { throw "Decoded material integrity check failed: $relative" }
                if ($neededSet.Contains($relative)) {
                    $Completed[$relative]=$actual
                    if ($null -ne $AssetVerified) {
                        $stamp = [AoVk.AssetIndexV1]::Stamp($target)
                        if ($stamp) { $AssetVerified[$relative] = [AoVk.AssetEntryV1]::new($actual, $stamp) }
                    }
                }
            }
            if ($found.Count -ne $allowed.Count) { throw 'Incomplete companion material package.' }
        } finally { $zip.Dispose() }
    }
    Write-Progress -Activity 'AO-VK Full HD Setup' -Completed
    } finally { if ($lock) { $lock.Dispose() } }
}
