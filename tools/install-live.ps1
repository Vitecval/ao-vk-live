param(
    [Parameter(Mandatory=$true)][string]$ClientDir,
    [string]$PackageDir = $PSScriptRoot,
    [string]$LoaderDir = '',
    [switch]$Upgrade,
    [switch]$RequireExisting,
    [switch]$Uninstall,
    [switch]$VerifyAllAssets,
    [switch]$AllowPartialArtwork,
    [switch]$DisableLargeAddressAware,
    [scriptblock]$ProgressCallback
)
$ErrorActionPreference = 'Stop'
# Prefer this PowerShell host's built-in modules when launched from another host.
$setupModules = Join-Path $PSHOME 'Modules'
$env:PSModulePath = (@($setupModules) + @($env:PSModulePath -split ';' | Where-Object { $_ -and $_ -ine $setupModules })) -join ';'

# Match the 32-bit game: 64-bit Windows PowerShell can return only the WOW64
# loader modules, hiding randy31.dll and falsely identifying another client.
if ([IntPtr]::Size -eq 8 -and $PSVersionTable.PSEdition -ne 'Core') {
    $host32 = Join-Path $env:WINDIR 'SysWOW64\WindowsPowerShell\v1.0\powershell.exe'
    if (!(Test-Path -LiteralPath $host32)) { throw 'Cannot find 32-bit Windows PowerShell for safe AO process inspection.' }
    $hostArgs = @('-NoLogo', '-NoProfile', '-STA', '-ExecutionPolicy', 'Bypass', '-File', $PSCommandPath)
    foreach ($key in $PSBoundParameters.Keys) {
        if ($key -eq 'ProgressCallback') { continue }
        $value = $PSBoundParameters[$key]
        if ($value -is [Management.Automation.SwitchParameter]) {
            if ($value.IsPresent) { $hostArgs += "-$key" }
        } else { $hostArgs += @("-$key", [string]$value) }
    }
    if ($ProgressCallback) { & $ProgressCallback 'Running setup in the game-compatible PowerShell host...' -1 }
    & $host32 @hostArgs
    if ($LASTEXITCODE -ne 0) { throw "AO-VK installer failed in 32-bit PowerShell (exit $LASTEXITCODE)." }
    return
}
 . (Join-Path $PSScriptRoot 'setup-safety.ps1')
$setupLocks = @()
try {
$client = Get-AoSetupDirectory $ClientDir 'AO installation folder'
$package = Get-AoSetupDirectory $PackageDir 'Setup package folder'
if ($client -ieq $package) { throw 'Extract Setup into its own folder, separate from the AO installation.' }
$setupLocks += Enter-AoSetupLock $client
if (Test-Path -LiteralPath (Join-Path $client '.ao-vk-setup-transaction.json')) {
    Assert-AoSetupFolderIdle $client
    if ($ProgressCallback) { & $ProgressCallback 'Recovering the interrupted setup safely...' -1 }
    Recover-AoSetupTransaction $client $ProgressCallback
}
Assert-AoSetupPath (Join-Path $package 'manifest.json')
if ($ProgressCallback) { & $ProgressCallback 'Reading setup manifest...' -1 }
$manifest = Read-AoSetupJson (Join-Path $package 'manifest.json')
Assert-AoSetupManifest $manifest
if (!$Uninstall) {
    if (!(Test-Path -LiteralPath (Join-Path $client 'AnarchyOnline.exe') -PathType Leaf)) { throw 'Select the classic live AO folder containing AnarchyOnline.exe.' }
    foreach ($item in $manifest.client.PSObject.Properties) {
        $target = Join-Path $client $item.Name
        if ((Get-AoSetupHash $target) -ine $item.Value) {
            throw "Unsupported or modified $($item.Name). Select the original classic live Anarchy Online folder. If this is the correct folder, restore the original game files with the official AO launcher, then retry."
        }
    }
}
$allowPartial = $AllowPartialArtwork -and $manifest.edition -ceq 'full' -and
    $manifest.materialDelivery -ceq 'source-png-v1' -and !$manifest.preparedMaterials
if (!$Uninstall -and $manifest.version -ceq '0.6.0-preview.24' -and $manifest.edition -ceq 'lite') {
    $treeCache = $manifest.preparedMaterials -and $manifest.preparedMaterials.catalog -ceq 'randy-vk/cache/materials/tree-recipes.tsv'
    $otherAssets = @($manifest.assets.PSObject.Properties | Where-Object {
        if ($_.Name -match '^randy-vk/(packs|materials|cache)/') {
            $bundledPack = $_.Name -cmatch '^randy-vk/packs/(ao-trees-083-preview|tree-bark-preview|fractured-rocks-preview)/'
            $preparedTree = $treeCache -and $_.Name -cmatch '^randy-vk/cache/materials/([a-f0-9]{16}\.rvkm|tree-recipes\.tsv)$'
            !((Test-AoSetupAssetPath $_.Name) -and ($bundledPack -or $preparedTree))
        }
    })
    if ($manifest.materialParts -or $manifest.materialDownload -or $manifest.optionalTexturePack -or
        ($manifest.preparedMaterials -and !$treeCache) -or $otherAssets.Count) {
        throw 'Lite permits only bundled tree and rock artwork and the prepared tree cache, without separate texture downloads.'
    }
}
if (!$Uninstall -and $manifest.assets) {
    foreach ($item in $manifest.assets.PSObject.Properties) {
        if ($item.Name -match '^randy-vk[\\/]living[\\/]') {
            throw 'Living is a separate add-on and is not included in this renderer package.'
        }
    }
}
if (!$Uninstall -and $manifest.livingAssets) { throw 'Living is a separate add-on and is not included in this renderer package.' }
$receiptPath = Join-Path $client 'ao-vk-live.install.json'
Assert-AoSetupPath $receiptPath
$receiptObserved = Get-AoSetupHash $receiptPath
$receipt = $null
if (Test-Path -LiteralPath $receiptPath) {
    if ($ProgressCallback) { & $ProgressCallback 'Reading the existing installation record...' -1 }
    $receipt = Read-AoSetupJson $receiptPath
    if ($receipt.product -ne 'AO-VK Live' -or $receipt.clientDirectory -ine $client) {
        throw 'The existing AO-VK install record does not belong to this folder.'
    }
    if (!$LoaderDir -and $receipt.loaderDirectory) { $LoaderDir = [string]$receipt.loaderDirectory }
    if ($receipt.assets) { $receipt.assets = Read-AoInstalledAssetHashes $receipt.assets }
}
function Assert-ExistingGraphicsForUpdate {
    if (!$RequireExisting) { return }
    if (!$Upgrade -or $Uninstall -or !$receipt -or $receipt.edition -cne $manifest.edition -or (Get-AoSetupHash $receiptPath) -ine $receiptObserved) {
        throw 'The installed graphics changed or were removed. Nothing was installed.'
    }
    $existingLoader = if ($LoaderDir) { Get-AoSetupDirectory $LoaderDir 'Existing graphics loader folder' } else { $client }
    foreach ($name in @('ao-vk.dll','ddraw.dll')) {
        $base = if ($name -eq 'ddraw.dll') { $existingLoader } else { $client }
        $expected = [string]$receipt.addon.$name
        if (!$expected -or (Get-AoSetupHash (Join-Path $base $name)) -ine $expected) { throw 'The installed graphics changed or were removed. Nothing was installed.' }
    }
}
Assert-ExistingGraphicsForUpdate
$meshRelative = 'randy-vk/mesh-ids.bin'
$preserveMeshIndex = $false
if ($manifest.meshIndex -or $manifest.setupRevision -ge 4 -or
    $manifest.assets.$meshRelative -or $receipt.assets.$meshRelative) {
    if ($ProgressCallback) { & $ProgressCallback 'Checking compatibility of the existing model index...' -1 }
    . (Join-Path $PSScriptRoot 'mesh-index.ps1')
    $preserveMeshIndex = Test-AoPreserveMeshIndex $client $package $manifest $receipt ([bool]$Uninstall)
}
$targets = New-Object 'Collections.Generic.List[string]'
$targets.Add((Join-Path $client 'ao-vk.dll'))
$targets.Add((Join-Path $client 'ddraw.dll'))
if (!$LoaderDir -and !$receipt -and (Test-Path -LiteralPath (Join-Path $client 'MSWSOCK.dll'))) {
    $appData = if ($env:APPDATA) { $env:APPDATA } else { [Environment]::GetFolderPath('ApplicationData') }
    $candidate = if ($appData) { Join-Path $appData 'AOPP' } else { $null }
    if ($candidate -and (Test-Path -LiteralPath (Join-Path $candidate 'AnarchyOnline.exe'))) { $LoaderDir = $candidate }
}
$loader = ''
if ($LoaderDir) {
    $loader = if ($Uninstall -and !(Test-Path -LiteralPath $LoaderDir)) { [IO.Path]::GetFullPath($LoaderDir).TrimEnd('\') } else { Get-AoSetupDirectory $LoaderDir 'Shared loader folder' }
    Assert-AoSetupPath $loader
    if ($loader -ine $client) { $setupLocks += Enter-AoSetupLock $loader }
    if (!$Uninstall -and !(Test-Path -LiteralPath (Join-Path $loader 'AnarchyOnline.exe'))) { throw 'The extra loader folder must contain AnarchyOnline.exe.' }
    if ($loader -ine $client) { $targets.Add((Join-Path $loader 'ddraw.dll')) }
}
$fileSpecs = @{}
foreach ($target in $targets) {
    $name = Split-Path -Leaf $target
    $fileSpecs[$target] = @{ relative = $name; hash = $manifest.addon.$name; oldHash = $(if ($receipt) { $receipt.addon.$name }) }
}
# Asset paths are restricted to the reserved packs and the exact model-index file.
# Never trust a manifest or install record to write/remove an arbitrary path.
# OrderedDictionary updates scan its key array. Replacing tens of thousands of
# existing receipt entries made Full HD repair quadratic before hashing began.
# No transaction depends on asset iteration order; keyed hashes stay identical.
$assetHashes = @{}
$newAssetHashes = @{}
$oldAssetHashes = @{}
$keptPreparedAssets = @{}
if ($receipt -and $receipt.assets) {
    foreach ($relative in $receipt.assets.Keys) {
        $oldAssetHashes[$relative] = $receipt.assets[$relative]
        $assetHashes[$relative] = $receipt.assets[$relative]
    }
}
if ($manifest.assets -and !($Uninstall -and $receipt -and $receipt.assets -is [Collections.IDictionary])) {
    # A managed uninstall uses the installed artwork record. The bundled list
    # is only a fallback for legacy folders without an artwork receipt.
    if ($ProgressCallback) { & $ProgressCallback 'Building the list of files to check...' -1 }
    $listedAssets = 0
    foreach ($item in $manifest.assets.PSObject.Properties) {
        $newAssetHashes[$item.Name] = [string]$item.Value
        $assetHashes[$item.Name] = [string]$item.Value
        $listedAssets++
        if ($ProgressCallback -and $listedAssets % 5000 -eq 0) { & $ProgressCallback "Listing installed assets: $listedAssets" -1 }
    }
}
$absentOnUninstall = $null
$installedArtwork = $null
if ($Uninstall -and $assetHashes.Count) {
    try {
        if ($ProgressCallback) { & $ProgressCallback 'Finding the artwork installed in this folder...' -1 }
        . (Join-Path $PSScriptRoot 'asset-index.ps1')
        Initialize-AoAssetIndex
        $inventory = [AoVk.AssetIndexV1]::Inspect($client, [string[]]@($assetHashes.Keys), $true)
        $absentOnUninstall = $inventory.Missing
        $installedArtwork = $inventory.Files
    } catch {
        # Invalid, blocked or linked folders use the existing per-file guards.
        Write-Warning 'The artwork inventory was unavailable. Setup will check individual paths.'
    }
}
foreach ($relative in $assetHashes.Keys) {
    if ($null -ne $absentOnUninstall -and $absentOnUninstall.Contains($relative)) { continue }
    if ((!$script:AoCommonAssetPath.IsMatch($relative) -and !(Test-AoSetupAssetPath $relative)) -or $assetHashes[$relative] -notmatch '^[a-fA-F0-9]{64}$') {
        if ($Uninstall) { continue }
        throw 'Setup contains an invalid artwork path or checksum. Download a fresh copy of Horizon Setup.'
    }
    if ($preserveMeshIndex -and $relative -ceq $meshRelative) { continue }
    $target = [IO.Path]::Combine($client, $relative.Replace('/', '\'))
    $newHash = $newAssetHashes[$relative]
    $oldHash = $oldAssetHashes[$relative]
    if (!$Uninstall -and !$newHash -and $manifest.PSObject.Properties['localMaterialCache'] -and $manifest.localMaterialCache -eq $true -and
        $relative -cmatch '^randy-vk/cache/materials/(?:[a-f0-9]{16}\.rvkm|(?:bindings|recipes|tree-recipes)\.tsv)$') {
        $keptPreparedAssets[$relative]=$oldHash
        continue
    }
    $fileSpecs[$target] = @{ relative = $relative; hash = $newHash; oldHash = $oldHash; asset = $true; retire = (!$newHash -and !$Uninstall) }
    $targets.Add($target)
}
$bindingsRelative = 'randy-vk/cache/materials/bindings.tsv'
$bindingsTarget = Join-Path $client $bindingsRelative
if (!$Uninstall -and $manifest.preparedMaterials) {
    $primaryCatalog=[string]$manifest.preparedMaterials.catalog
    $validCatalog=($manifest.edition -ceq 'full' -and $primaryCatalog -ceq 'randy-vk/cache/materials/recipes.tsv') -or
        ($manifest.edition -ceq 'lite' -and $primaryCatalog -ceq 'randy-vk/cache/materials/tree-recipes.tsv')
    if ($manifest.version -cne '0.6.0-preview.24' -or !$validCatalog -or
        $manifest.preparedMaterials.format -ne 1 -or !$manifest.assets.$primaryCatalog -or $manifest.assets.$bindingsRelative) { throw 'Invalid portable material-cache descriptor.' }
    if($manifest.preparedMaterials.additionalCatalogs){
        $extraCatalogs=@($manifest.preparedMaterials.additionalCatalogs)
        if($manifest.edition -cne 'full' -or $extraCatalogs.Count -ne 1 -or $extraCatalogs[0] -cne 'randy-vk/cache/materials/tree-recipes.tsv' -or !$manifest.assets.$($extraCatalogs[0])){throw 'Invalid additional portable material-cache descriptor.'}
    }
    if (!$fileSpecs.ContainsKey($bindingsTarget)) { $targets.Add($bindingsTarget) }
    $fileSpecs[$bindingsTarget] = @{ relative=$bindingsRelative; hash=('0'*64); oldHash=$oldAssetHashes[$bindingsRelative]; asset=$true; generated=$true }
}
$memoryPlan = @{ records=@(); changes=@(); warnings=@(); status='Left unchanged' }
if ($manifest.largeAddressAware -or $receipt.largeAddressAware) {
    . (Join-Path $PSScriptRoot 'large-address-aware.ps1')
    $memoryPlan = Get-AoLaaPlan $client $loader $manifest.largeAddressAware $receipt (!$DisableLargeAddressAware) ([bool]$Uninstall)
    foreach ($change in $memoryPlan.changes) {
        if ($fileSpecs.ContainsKey($change.target)) { throw 'Duplicate executable memory-patch target.' }
        $fileSpecs[$change.target] = $change
        $targets.Add($change.target)
    }
}
function Test-OwnedHash($Target, $Hash) {
    $spec = $fileSpecs[$Target]
    if ($Hash -ieq $spec.hash -or ($spec.oldHash -and $Hash -ieq $spec.oldHash)) { return $true }
    if (!$spec.asset) {
        $name = Split-Path -Leaf $Target
        foreach ($previous in $manifest.previousAddons) { if ($Hash -ieq $previous.$name) { return $true } }
    }
    return $false
}
$nativeAudioPlan=@{records=@();changes=@()}
if($manifest.nativeAudio -or $receipt.nativeAudio){
    if((Get-AoSetupHash (Join-Path $package 'native-audio.ps1')) -cne $manifest.payload.'native-audio.ps1'){throw 'Enhanced sound setup helper integrity failed.'}
    . (Join-Path $package 'native-audio.ps1')
    $nativeAudioPlan=Get-AoNativeAudioPlan $client $package $manifest $receipt ([bool]$Uninstall)
    foreach($change in $nativeAudioPlan.changes){
        if($fileSpecs.ContainsKey($change.target)){throw 'Duplicate enhanced sound target.'}
        $fileSpecs[$change.target]=$change;$targets.Add($change.target)
    }
}
$firstInstallPreset=''
if(!$Uninstall -and !$receipt -and !(Test-Path -LiteralPath (Join-Path $client 'randy-vk.ini')) -and $manifest.firstInstallPreset){
    $seed=$manifest.firstInstallPreset
    if($seed.name -cne 'Ultra' -or $seed.file -cne 'first-install-ultra.ini' -or
       $seed.sha256 -cnotmatch '^[a-f0-9]{64}$' -or (Get-AoSetupHash (Join-Path $package $seed.file)) -cne $seed.sha256){throw 'Fresh-install preset integrity failed.'}
    $target=Join-Path $client 'randy-vk.ini'
    $fileSpecs[$target]=@{relative='randy-vk.ini';hash=[string]$seed.sha256;oldHash=$null;special=$true;bytes=[IO.File]::ReadAllBytes((Join-Path $package $seed.file))}
    $targets.Add($target);$firstInstallPreset='Ultra'
}
$unchangedTargets = New-Object 'Collections.Generic.List[string]'
$changingTargets = New-Object 'Collections.Generic.List[string]'
$preservedTargets = New-Object 'Collections.Generic.List[string]'
$assetIndex = $null
$assetVerified = $null
$assetSnapshot = $null
$missingArtwork = $null
$uninstallHashes = $null
$indexHits = 0
$presenceHits = 0
$assetReads = 0
if ($Uninstall) {
    try {
        . (Join-Path $PSScriptRoot 'asset-index.ps1')
        Initialize-AoAssetIndex
        $artworkPaths = [Collections.Generic.List[string]]::new()
        foreach ($target in $targets) {
            if ($fileSpecs[$target].asset) { $artworkPaths.Add($fileSpecs[$target].relative) }
        }
        $onCheck = $null
        if ($ProgressCallback) {
            & $ProgressCallback 'Checking artwork before removal...' -1
            $onCheck = [Action[int,int]]{ param($checked,$total)
                & $ProgressCallback "Checking artwork before removal: $checked / $total" ([int](100.0*$checked/$total))
            }
        }
        $uninstallHashes = [AoVk.AssetIndexV1]::ReadUninstallHashes($client, $artworkPaths.ToArray(), $installedArtwork, $onCheck)
    } catch {
        Write-Warning 'The bulk artwork check was unavailable. Setup will check files individually.'
    }
} else {
    try {
        if ($ProgressCallback) { & $ProgressCallback 'Reading the asset verification index...' -1 }
        . (Join-Path $PSScriptRoot 'asset-index.ps1')
        Initialize-AoAssetIndex
        $assetVerified = [AoVk.AssetIndexV1]::Empty()
        if ($ProgressCallback) { & $ProgressCallback 'Checking which artwork files are present...' -1 }
        $inventory = [AoVk.AssetIndexV1]::Inspect($client, [string[]]@($assetHashes.Keys), $true)
        $missingArtwork = $inventory.Missing
        if ($Upgrade -and !$VerifyAllAssets -and $receiptObserved) {
            $assetIndex = [AoVk.AssetIndexV1]::Load($client, $receiptObserved)
            $assetSnapshot = $inventory.Files
        }
    } catch {
        # Missing, unreadable, or unsupported indexes only lose acceleration.
        $assetIndex = $null
        $assetVerified = $null
        $assetSnapshot = $null
        $missingArtwork = $null
        Write-Warning 'The asset index is unavailable. Files will be checked in full.'
    }
}
$checkedTargets = 0
foreach ($target in $targets) {
    $checkedTargets++
    if ($ProgressCallback -and $checkedTargets % 250 -eq 0) { & $ProgressCallback "Checking existing files: $checkedTargets / $($targets.Count) ($($indexHits+$presenceHits) unchanged artwork files kept)" ([int](100.0*$checkedTargets/$targets.Count)) }
    try {
        $spec = $fileSpecs[$target]
        if ($null -ne $assetSnapshot -and $spec.asset -and !$spec.generated -and $spec.hash -and
            $spec.oldHash -ieq $spec.hash -and $assetSnapshot.ContainsKey($spec.relative)) {
            # The same artwork is listed in both receipts and setup will leave it alone.
            # A presence check never authorizes replacement, removal, or a verified index entry.
            $observed = $spec.hash
            $cached = if ($null -ne $assetIndex) { $assetIndex[$spec.relative] } else { $null }
            if ($cached -and $cached.Matches($spec.hash, $assetSnapshot[$spec.relative])) {
                $assetVerified[$spec.relative] = $cached
                $indexHits++
            } else { $presenceHits++ }
        } elseif ($spec.asset -and $null -ne $missingArtwork -and $missingArtwork.Contains($spec.relative)) {
            # The commit still checks for a file appearing at the destination after preflight.
            $observed = $null
        } elseif ($spec.asset -and $null -ne $uninstallHashes -and $uninstallHashes.ContainsKey($spec.relative)) {
            $observed = $uninstallHashes[$spec.relative]
        } elseif ($spec.asset -and $null -ne $assetVerified) {
            $observed = Get-AoIndexedAssetHash $target $spec.relative $assetVerified
            $assetReads++
        } else { $observed = Get-AoSetupHash $target }
    }
    catch {
        if (!$Uninstall) { throw }
        # An unreadable/replaced path is not proof of ownership. Leave it alone.
        $preservedTargets.Add($target)
        Write-Warning "Left unchanged because it could not be verified: $target"
        continue
    }
    $fileSpecs[$target].observedHash = $observed
    if (!$Uninstall -and $observed -and $observed -ieq $fileSpecs[$target].hash) {
        $fileSpecs[$target].unchanged = $true
        $unchangedTargets.Add($target)
    } else { $changingTargets.Add($target) }
}
if ($ProgressCallback -and $null -ne $assetVerified) { & $ProgressCallback "Asset check: $indexHits reused from the index, $presenceHits existing artwork files kept, $assetReads paths checked in full." -1 }
$changingTargetSet = New-Object 'Collections.Generic.HashSet[string]' ([StringComparer]::OrdinalIgnoreCase)
foreach ($target in $changingTargets) { $null=$changingTargetSet.Add($target) }
function Assert-AoClientClosed {
foreach ($name in @('AnarchyOnline', 'Anarchy', 'AnarchyPatcher', 'randy_harness')) {
    # Windows can keep terminated processes in its list while another program holds a handle.
    foreach ($running in @(Get-Process -Name $name -ErrorAction SilentlyContinue)) {
        if (Test-AoExitedProcess $running) { continue }
        # Other AO installations may stay open, provided none of their loaded files are being changed.
        # The renderer's path also identifies clients relaunched from a shared AppData executable.
        try {
            $processPath = $running.Path
            $modulePaths = @($running.Modules | ForEach-Object { $_.FileName })
        } catch { if (Test-AoExitedProcess $running) { continue }; throw 'Close the game, launcher and patcher first; a running client could not be inspected.' }
        $usesClient = !$processPath -or $processPath.StartsWith($client + '\', [StringComparison]::OrdinalIgnoreCase)
        $knownRenderer = $false
        foreach ($modulePath in $modulePaths) {
            if (!$modulePath) { continue }
            if ($modulePath.StartsWith($client + '\', [StringComparison]::OrdinalIgnoreCase)) { $usesClient = $true }
            elseif ($changingTargetSet.Contains($modulePath)) {
                if ($Uninstall) {
                    if (!$preservedTargets.Contains($modulePath)) {
                        $preservedTargets.Add($modulePath)
                        Write-Warning "Left shared loader in use by another AO installation unchanged: $modulePath"
                    }
                } else { $usesClient = $true }
            }
            if ([IO.Path]::GetFileName($modulePath) -ieq 'randy31.dll') { $knownRenderer = $true }
        }
        if ($usesClient -or (($name -eq 'AnarchyOnline' -or $name -eq 'randy_harness') -and !$knownRenderer)) {
            throw 'Close the game, launcher and patcher first; a running process uses this installation or its loader, or is still starting.'
        }
    }
}
}
Assert-AoClientClosed
if ($Uninstall) {
    foreach ($target in $targets) {
        if ($preservedTargets.Contains($target)) { continue }
        $actual = $fileSpecs[$target].observedHash
        # The transaction rechecks these bytes immediately before moving an owned file.
        if ($actual -and !(Test-OwnedHash $target $actual)) {
            $preservedTargets.Add($target)
            Write-Warning "Left unrecognized or modified file unchanged: $target"
        }
    }
    $restoreStages = @{}
    $verifiedArtwork = $null
    $verifiedRemovals = 0
    try {
        $entries = New-Object 'Collections.Generic.List[object]'
        $lockEligible = [Collections.Generic.List[string]]::new()
        foreach ($target in $targets) {
            if ($preservedTargets.Contains($target)) { continue }
            $stage=$null;$after=$null
            if ($fileSpecs[$target].restore) {
                $stage=$target+'.restoring-'+[guid]::NewGuid().ToString('N')
                $restoreStages[$target]=$stage
                [IO.File]::WriteAllBytes($stage,$fileSpecs[$target].bytes)
                $after=Get-AoSetupHash $stage
                if ($after -ine $fileSpecs[$target].hash) { throw 'Executable restoration staging failed.' }
            }
            if ($fileSpecs[$target].observedHash -or $stage) {
                $entries.Add(@{target=$target;stage=$stage;before=$fileSpecs[$target].observedHash;after=$after})
                if (!$stage -and $null -ne $installedArtwork -and $fileSpecs[$target].asset) {
                    $art = $installedArtwork[$fileSpecs[$target].relative]
                    if ($art -and $art.Length -ge 256KB) { $lockEligible.Add($target) }
                }
            }
        }
        if ($receiptObserved) { $entries.Add(@{target=$receiptPath;stage=$null;before=$receiptObserved;after=$null}) }
        Assert-AoClientClosed
        if ($lockEligible.Count) { $verifiedArtwork=[AoVk.VerifiedArtworkRemoval]::new($lockEligible.ToArray()) }
        if ($entries.Count) { Invoke-AoSetupTransaction $client $loader ($entries.ToArray()) $ProgressCallback $verifiedArtwork -Uninstall }
        if ($null -ne $verifiedArtwork) { $verifiedRemovals=$verifiedArtwork.Deleted }
    } finally {
        if ($null -ne $verifiedArtwork) { $verifiedArtwork.Dispose() }
        if (!(Test-Path -LiteralPath (Join-Path $client '.ao-vk-setup-transaction.json'))) {
            foreach ($temp in $restoreStages.Values) { if (Test-Path -LiteralPath $temp) { try { Remove-Item -LiteralPath $temp } catch { Write-Warning "Temporary setup file retained: $temp" } } }
        }
    }
    Write-Output 'Recognized AO-VK files removed. Unrecognized files and settings were left unchanged.'
    Write-Output ([pscustomobject]@{ AoVkSetupResult=$true; preservedFiles=@($preservedTargets.ToArray()); memoryStatus=$memoryPlan.status; memoryWarnings=@($memoryPlan.warnings); checkedAssetsInBulk=$(if ($null -ne $uninstallHashes) { $uninstallHashes.Count } else { 0 }); closedVerifiedArtworkBackups=$verifiedRemovals })
    return
}
foreach ($name in @('ddraw.dll', 'ao-vk.dll')) {
    $source = Join-Path $package $name
    if ((Get-AoSetupHash $source) -ine $manifest.addon.$name) {
        throw "Package integrity check failed for $name."
    }
}
foreach ($target in $targets) {
    if ($Upgrade -and $fileSpecs[$target].unchanged) { continue }
    if ($null -ne $missingArtwork -and $fileSpecs[$target].asset -and $missingArtwork.Contains($fileSpecs[$target].relative)) { continue }
    if (Test-Path -LiteralPath $target) {
        $spec = $fileSpecs[$target]
        $name = Split-Path -Leaf $target
        $owned = Test-OwnedHash $target $spec.observedHash
        if (!$owned) {
            if ($spec.retire) {
                $spec.preserve=$true
                Write-Warning "Left modified retired asset unchanged: $target"
                continue
            }
            if ($spec.asset) { throw "Refusing to replace an unrecognized existing asset: $target. Its contents were preserved." }
            if ($name -ieq 'ddraw.dll') {
                throw "An unrecognized graphics wrapper already exists at $target. dgVoodoo2 and other third-party DirectDraw wrappers are not supported with Horizon. Please uninstall the existing wrapper from this Anarchy Online folder and try again, or choose a separate game folder to keep using both mods."
            }
            throw "Refusing to replace unrecognized graphics wrapper $target. Choose a separate Anarchy Online folder."
        }
        if (!$Upgrade -and !$spec.special) {
            # A manually installed wrapper can be adopted only when its bytes
            # match the current package or one of its pinned earlier builds.
            $canAdopt = !$receipt -and (!$spec.asset -or $spec.unchanged)
            if (!$canAdopt) { throw "$target already exists. Use -Upgrade for a recognized earlier AO-VK package." }
        }
    }
}
# Prepare mandatory pipelines explicitly during installation, never in the first
# populated scene. Only source-built code is shipped; the cache stays on this GPU.
if ($manifest.cacheWarmup) {
    $warm = $manifest.cacheWarmup
    $expectedCache = if ($manifest.version -in @('0.6.0-preview.23','0.6.0-preview.24')) { 'auto' } elseif ($manifest.version -eq '0.6.0-preview.22') { 'randy-vk-preview22-v9-living.cache' } else { 'randy-vk-preview21-v9-living.cache' }
    if ($warm.helper -ne 'ao-vk-cache-warm.exe' -or $warm.relativeCache -ne $expectedCache) { throw 'Invalid cache preparation descriptor.' }
    $helper = Join-Path $package $warm.helper
    if ((Get-AoSetupHash $helper) -ine $warm.sha256) { throw 'Cache preparation helper integrity failed.' }
    Write-Output 'Preparing this release on your graphics card. The first run can take several minutes.'
    if ($ProgressCallback) { & $ProgressCallback 'Preparing your graphics card. The first run can take several minutes.' -1 }
    Assert-AoClientClosed
    $cacheArgument = if ($warm.relativeCache -eq 'auto') { 'auto' } else { Join-Path $client $warm.relativeCache }
    . (Join-Path $PSScriptRoot 'setup-progress.ps1')
    $warmToken=[guid]::NewGuid().ToString('N')
    $warmFolder=Join-Path ([IO.Path]::GetTempPath()) 'AO-VK-Setup-Logs'
    Assert-AoSetupPath $warmFolder
    New-Item -ItemType Directory -Path $warmFolder -Force | Out-Null
    $warmLog=Join-Path $warmFolder ('gpu-'+$warmToken+'.log')
    $warmError=Join-Path $warmFolder ('gpu-'+$warmToken+'.error.log')
    $warmArgs='--cache "'+($cacheArgument -replace '(\\+)$','$1$1')+'"'
    if ($warm.PSObject.Properties['reuseFormat'] -and $warm.reuseFormat -eq 1) {
        $rendererHash = [string]$manifest.addon.'ao-vk.dll'
        if ($rendererHash -cnotmatch '^[a-f0-9]{64}$') { throw 'Invalid renderer hash for GPU preparation.' }
        $warmArgs += ' --renderer ' + $rendererHash
        $settings = Join-Path $client 'randy-vk.ini'
        if (Test-Path -LiteralPath $settings -PathType Leaf) {
            Assert-AoSetupPath $settings
            $display = [regex]::Match([IO.File]::ReadAllText($settings),'(?im)^\[Display\][^\r\n]*\r?\n(?<body>[^\[]*)')
            $gpu = [regex]::Match($display.Groups['body'].Value,'(?im)^[ \t]*GPU[ \t]*=[ \t]*(?<id>[a-z0-9:-]{1,63})[ \t]*\r?$').Groups['id'].Value
            if ($gpu) { $warmArgs += ' --gpu ' + $gpu }
        }
    }
    $warmProcess=Start-AoSetupHelper $helper $warmArgs $warmLog $warmError $ProgressCallback
    Wait-AoSetupHelper $warmProcess $warmLog $warmError 'Preparing graphics pipelines on this GPU' $ProgressCallback
}
# Leave byte-identical DLLs in place, including a shared loader used by an unrelated installation.
foreach ($target in $unchangedTargets) {
    if ($fileSpecs[$target].asset) { continue } # No write is made to verified unchanged artwork.
    $name = Split-Path -Leaf $target
    if ((Get-AoSetupHash $target) -ine $fileSpecs[$target].hash) {
        throw 'A graphics file changed during the preflight checks. Try the update again.'
    }
}
Assert-AoClientClosed
if ($ProgressCallback) { & $ProgressCallback 'Installing verified files safely...' -1 }
$targets = @($changingTargets | Where-Object { !$fileSpecs[$_].preserve })
$staged = New-Object 'Collections.Generic.List[object]'
$stageHashes = @{}
$stageSources = @{}
$record = [ordered]@{
    product = 'AO-VK Live'
    build = $manifest.build
    clientDirectory = $client
    loaderDirectory = $(if ($LoaderDir) { $loader } else { '' })
    addon = $manifest.addon
    assets = $newAssetHashes.Clone()
    edition = $manifest.edition
    largeAddressAware = @($memoryPlan.records)
    nativeAudio = @($nativeAudioPlan.records)
}
if($firstInstallPreset){$record.firstInstallPreset=$firstInstallPreset}
if ($preserveMeshIndex) {
    # Do not claim ownership of a pre-existing compatible index or remove it on uninstall.
    $record.assets.Remove($meshRelative)
}
foreach ($relative in $keptPreparedAssets.Keys) { $record.assets[$relative]=$keptPreparedAssets[$relative] }
$skippedArtwork = @{}
$targets += $receiptPath
try {
    $directStages=@{}
    $completedAssets=@{}
    foreach ($target in $targets) {
        $spec=$fileSpecs[$target]
        if ($spec.retire) { $staged.Add($null); continue }
        $name=[IO.Path]::GetFileName($target)
        $parent=[IO.Path]::GetDirectoryName($target)
        $temp=[IO.Path]::Combine($parent, '.'+$name+'.installing-'+[guid]::NewGuid().ToString('N'))
        $staged.Add($temp)
        if($spec.asset -and !$spec.generated){$directStages[$spec.relative]=$temp}
    }
    if ($manifest.materialParts -and $directStages.Count) {
        . (Join-Path $PSScriptRoot 'material-parts.ps1')
        Expand-AoMaterialParts $package $manifest $client $ProgressCallback $directStages $completedAssets $assetVerified $(if($allowPartial){$skippedArtwork})
    }
    for ($i=0;$i -lt $targets.Count;$i++) {
        $target=$targets[$i]
        if ($ProgressCallback -and $i % 128 -eq 0) { & $ProgressCallback "Preparing installation: $($i+1) / $($targets.Count)" -1 }
        $temp=$staged[$i]
        if (!$temp) { continue }
        $spec=$fileSpecs[$target]
        if ($spec.asset -and $skippedArtwork.ContainsKey($spec.relative)) {
            $record.assets.Remove($spec.relative)
            if ($spec.oldHash -and $spec.observedHash -ieq $spec.oldHash) { $record.assets[$spec.relative]=$spec.oldHash }
            continue
        }
        $preparedHash = $null
        $direct = $completedAssets.ContainsKey([string]$fileSpecs[$target].relative)
        if (!$direct) {
            $parent=[IO.Path]::GetDirectoryName($target)
            Assert-AoSetupPath $parent
            [IO.Directory]::CreateDirectory($parent) | Out-Null
        }
        if ($target -ieq $receiptPath) {
            if ($skippedArtwork.Count) { $record.missingOptionalArtwork=$skippedArtwork.Count }
            [IO.File]::WriteAllText($temp, ($record | ConvertTo-Json -Depth 5), (New-Object Text.UTF8Encoding($false)))
        } elseif ($fileSpecs[$target].generated) {
            [IO.File]::WriteAllText($temp, '') # Filled after all source stages exist.
        } elseif ($fileSpecs[$target].special) {
            [IO.File]::WriteAllBytes($temp, $fileSpecs[$target].bytes)
            $preparedHash = (Get-AoSetupHash $temp)
            if ($preparedHash -ine $fileSpecs[$target].hash) { throw 'Executable memory-patch staging verification failed.' }
        } elseif ($direct) {
            $preparedHash=$completedAssets[$fileSpecs[$target].relative]
        } else {
            Copy-Item -LiteralPath (Join-Path $package $fileSpecs[$target].relative) -Destination $temp
            $preparedHash = if ($fileSpecs[$target].asset -and $null -ne $assetVerified) {
                Get-AoIndexedAssetHash $temp $fileSpecs[$target].relative $assetVerified
            } else { (Get-AoSetupHash $temp) }
            if ($preparedHash -ine $fileSpecs[$target].hash) { throw 'Copy verification failed.' }
        }
        # Reuse this just-verified staged hash instead of rereading the entire
        # Full HD artwork a second time. Commit still rechecks original files.
        $stageHashes[$target] = if ($preparedHash) { $preparedHash } else { (Get-AoSetupHash $temp) }
        if ($fileSpecs[$target].relative) { $stageSources[$fileSpecs[$target].relative] = $temp }
    }
    if ($manifest.preparedMaterials) {
        . (Join-Path $PSScriptRoot 'material-cache.ps1')
        $catalogRelative = [string]$manifest.preparedMaterials.catalog
        $catalogPath = if ($stageSources.ContainsKey($catalogRelative)) { $stageSources[$catalogRelative] } else { Join-Path $client $catalogRelative }
        Write-AoMaterialBindings $catalogPath $stageSources[$bindingsRelative] $client $stageSources $manifest $ProgressCallback
        $stageHashes[$bindingsTarget] = if ($null -ne $assetVerified) {
            Get-AoIndexedAssetHash $stageSources[$bindingsRelative] $bindingsRelative $assetVerified
        } else { Get-AoSetupHash $stageSources[$bindingsRelative] }
        $record.assets[$bindingsRelative] = $stageHashes[$bindingsTarget]
        $receiptStage = $staged[$targets.Count-1]
        [IO.File]::WriteAllText($receiptStage, ($record | ConvertTo-Json -Depth 5), (New-Object Text.UTF8Encoding($false)))
        $stageHashes[$receiptPath] = Get-AoSetupHash $receiptStage
    }
    Assert-AoClientClosed
    $entries=New-Object 'Collections.Generic.List[object]'
    for ($i=0;$i -lt $targets.Count;$i++) {
        $target=$targets[$i]
        if ($target -ine $receiptPath -and $fileSpecs[$target].asset -and $skippedArtwork.ContainsKey($fileSpecs[$target].relative)) { continue }
        $before=if ($target -ieq $receiptPath) { $receiptObserved } else { $fileSpecs[$target].observedHash }
        $entries.Add(@{target=$target;stage=$staged[$i];before=$before;after=$stageHashes[$target]})
    }
    Assert-ExistingGraphicsForUpdate
    Invoke-AoSetupTransaction $client $loader ($entries.ToArray()) $ProgressCallback
    if ($null -ne $assetVerified) {
        try {
            if ($ProgressCallback) { & $ProgressCallback 'Updating the asset index for the next quick update...' -1 }
            Save-AoAssetIndex $client (Get-AoSetupHash $receiptPath) $record.assets $assetVerified
        }
        catch { Write-Warning 'Installation completed. The asset verification index could not be saved.' }
    }
} finally {
    if (!(Test-Path -LiteralPath (Join-Path $client '.ao-vk-setup-transaction.json'))) {
        foreach ($temp in $staged) { if ($temp -and [IO.File]::Exists($temp)) { try { Remove-Item -LiteralPath $temp } catch { Write-Warning "Temporary setup file retained: $temp" } } }
    }
}
Write-Output 'Installed the classic live addon. Start AO with the normal launcher; randy31.dll is unchanged.'
Write-Output ([pscustomobject]@{ AoVkSetupResult=$true; memoryStatus=$memoryPlan.status; memoryWarnings=@($memoryPlan.warnings); indexedAssetsReused=$indexHits; existingArtworkKept=$presenceHits; assetsReadInFull=$assetReads; missingOptionalArtwork=$skippedArtwork.Count })

} catch {
    $failureLog = Write-AoSetupFailure $_
    if ($failureLog) { Write-Warning ("Setup details saved to " + $failureLog) }
    throw
} finally {
    foreach ($setupLock in $setupLocks) { try { $setupLock.ReleaseMutex() } finally { $setupLock.Dispose() } }
}
