$setupModules = Join-Path $PSHOME 'Modules'
$env:PSModulePath = (@($setupModules) + @($env:PSModulePath -split ';' | Where-Object { $_ -and $_ -ine $setupModules })) -join ';'
# Companion archives are complete material packages, each independently hashed.
. (Join-Path $PSScriptRoot 'material-download.ps1')
. (Join-Path $PSScriptRoot 'setup-safety.ps1')
function Test-AoMaterialNeeded([string]$Relative,[string]$Package,$RequiredAssets,$PinnedHashes,$Absent) {
    if ($null -ne $RequiredAssets -and !$RequiredAssets.ContainsKey($Relative)) { return $false }
    if ($null -ne $Absent -and $Absent.Contains($Relative)) { return $true }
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
function Initialize-AoMaterialStaging {
    if ('AoVk.MaterialStaging' -as [type]) { return }
    Add-Type -TypeDefinition @'
using System;
using System.IO;
using System.Security.Cryptography;

namespace AoVk {
    public static class MaterialStaging {
        static readonly byte[] Empty = new byte[0];

        public static string Copy(Stream input, string path, byte[] buffer) {
            using (var digest = SHA256.Create())
            using (var output = new FileStream(path, FileMode.CreateNew, FileAccess.Write, FileShare.None)) {
                int bytes;
                while ((bytes = input.Read(buffer, 0, buffer.Length)) != 0) {
                    digest.TransformBlock(buffer, 0, bytes, buffer, 0);
                    output.Write(buffer, 0, bytes);
                }
                digest.TransformFinalBlock(Empty, 0, 0);
                return BitConverter.ToString(digest.Hash).Replace("-", "").ToLowerInvariant();
            }
        }
    }
}
'@
}
function Copy-AoMaterialEntry($Entry, [string]$Target, [byte[]]$Buffer) {
    $inputStream = $Entry.Open()
    try {
        $actual = [AoVk.MaterialStaging]::Copy($inputStream, $Target, $Buffer)
    } finally { $inputStream.Dispose() }
    [IO.File]::SetLastWriteTime($Target, $Entry.LastWriteTime.DateTime)
    return $actual
}
function Expand-AoMaterialParts($Package, $Manifest, [string]$Client, [scriptblock]$ProgressCallback, $Stages, $Completed, $AssetVerified, $Skipped) {
    if (!$Manifest.materialParts) { return }
    $sourceOnly=$Manifest.PSObject.Properties['materialDelivery'] -and $Manifest.materialDelivery -ceq 'source-png-v1'
    Assert-AoSetupPath $Package
    $pinnedHashes = @{}
    foreach ($entry in $Manifest.assets.PSObject.Properties) { $pinnedHashes[$entry.Name] = [string]$entry.Value }
    $absent = $null
    if ($sourceOnly -and $null -ne $Stages -and $Stages.Count -and ('AoVk.AssetIndexV1' -as [type])) {
        try { $absent = [AoVk.AssetIndexV1]::Inspect($Package, [string[]]@($Stages.Keys), $true).Missing }
        catch { } # Uncertain or linked paths still go through the guarded checks.
    }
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
    $checkedPacks = 0
    $packCount = @($Manifest.materialParts).Count
    foreach ($part in $Manifest.materialParts) {
        Write-AoMaterialProgress "Checking HD artwork packs: $checkedPacks / $packCount ($($part.name))" -1 $ProgressCallback
        $checkedPacks++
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
        # Source PNG archives are PNG-only. Their license is verified once in
        # the bootstrap above; only the older companions also carry a copy.
        if (!$sourceOnly -and !(Test-AoPublicMaterialPart $part) -and $Manifest.artworkLicense -and !$notices.ContainsKey('LICENSE-TEXTURES.md')) { throw 'Companion is missing the pinned artwork license.' }
        $allowed = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
        $needed = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
        foreach ($relative in $part.files) {
            if (!(Test-AoMaterialMember $part ([string]$relative) $sourceOnly) -or !$members.Add([string]$relative) -or $pinnedHashes[$relative] -notmatch '^[a-f0-9]{64}$') { throw 'Invalid or duplicate pinned material member.' }
            $null = $allowed.Add($relative)
            if (Test-AoMaterialNeeded $relative $Package $Stages $pinnedHashes $absent) { $null = $needed.Add($relative) }
        }
        if (!$needed.Count) { continue }
        foreach ($name in $notices.Keys) { $null = $allowed.Add($name) }
        $pending.Add(@{ part=$part; allowed=$allowed; needed=$needed; notices=$notices })
        $unpackedBytes += [long]$part.unpackedBytes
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
    $missingArchives = [Collections.Generic.List[object]]::new()
    foreach ($plan in $pending) {
        $part = $plan.part
        $index++
        if (!$archives.ContainsKey($part.name)) { $missingArchives.Add(@{part=$part;label="Downloading HD $index of $($pending.Count)"}) }
    }
    $downloadFailures = if ($null -ne $Skipped) { @{} } else { $null }
    $received = Receive-AoMaterialDownloads $cache $Manifest $missingArchives.ToArray() $ProgressCallback $downloadFailures
    foreach ($name in $received.Keys) { $archives[$name] = $received[$name] }
    Initialize-AoMaterialStaging
    # A reusable buffer avoids one large-object allocation for each of the tens
    # of thousands of source PNGs. Every staged file still gets its own SHA-256.
    $stagingBuffer = [byte[]]::new(262144)
    $prepared = 0
    $totalEntries = ($pending | ForEach-Object { $_.allowed.Count } | Measure-Object -Sum).Sum
    # No game file is changed until every required archive has passed its pin.
    foreach ($plan in $pending) {
        $part = $plan.part
        $allowed = $plan.allowed
        $neededSet = $plan.needed
        $notices = $plan.notices
        $archive = $archives[$part.name]
        if ($null -ne $downloadFailures -and $downloadFailures.ContainsKey($part.name)) {
            foreach ($relative in $neededSet) { $Skipped[$relative] = $true }
            Write-Warning "Skipped $($neededSet.Count) optional textures from $($part.name): $($downloadFailures[$part.name])"
            $prepared += $allowed.Count
            continue
        }
        $zip = [IO.Compression.ZipFile]::OpenRead($archive)
        try {
            $found = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
            foreach ($entry in $zip.Entries) {
                if ($prepared % 64 -eq 0) { Write-AoMaterialProgress "Staging HD textures: $prepared / $totalEntries" -1 $ProgressCallback }
                $prepared++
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
                    try { $actual=Copy-AoMaterialEntry $entry $target $stagingBuffer }
                    catch {
                        $cause=$_.Exception
                        while ($cause.InnerException) { $cause=$cause.InnerException }
                        if ($null -eq $Skipped -or ($cause -isnot [IO.IOException] -and
                            $cause -isnot [IO.InvalidDataException] -and $cause -isnot [UnauthorizedAccessException])) { throw }
                        $Skipped[$relative]=$true
                        Write-Warning "Skipped optional texture $relative because its contents could not be staged."
                        continue
                    }
                } else { continue }
                if ($actual -cne $expectedHash) {
                    if ($null -eq $Skipped -or $isNotice) { throw "Decoded material integrity check failed: $relative" }
                    $Skipped[$relative]=$true
                    Write-Warning "Skipped optional texture $relative because its contents failed verification."
                    continue
                }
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
    Write-AoMaterialProgress "Staging HD textures: $prepared / $totalEntries" 100 $ProgressCallback
    Write-Progress -Activity 'AO-VK Full HD Setup' -Completed
    } finally { if ($lock) { $lock.Dispose() } }
}
