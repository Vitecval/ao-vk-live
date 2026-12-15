$setupModules = Join-Path $PSHOME 'Modules'
$env:PSModulePath = (@($setupModules) + @($env:PSModulePath -split ';' | Where-Object { $_ -and $_ -ine $setupModules })) -join ';'
$script:AoSetupCheckedFolders = @{}
# Shared installer filesystem and ownership guards. No game process is started.
function Get-AoSetupDirectory([string]$Path, [string]$Label) {
    if ([string]::IsNullOrWhiteSpace($Path)) { throw "$Label is empty. Choose an extracted setup folder and an existing AO folder." }
    $item = Get-Item -LiteralPath $Path -Force
    if (!$item.PSIsContainer -or $item.PSProvider.Name -ne 'FileSystem') { throw "$Label must be a filesystem folder." }
    $full = [IO.Path]::GetFullPath($item.FullName)
    if ($full.Length -gt [IO.Path]::GetPathRoot($full).Length) { $full = $full.TrimEnd('\') }
    Assert-AoSetupPath $full
    return $full
}
function Assert-AoSetupPath([string]$Path) {
    if ([string]::IsNullOrWhiteSpace($Path)) { throw 'An installer path is empty.' }
    $full=[IO.Path]::GetFullPath($Path)
    $current=$full
    $checkedParents=@()
    while ($current) {
        if ($script:AoSetupCheckedFolders.ContainsKey($current)) { break }
        if ($current -ine $full) { $checkedParents += $current }
        if ([IO.File]::Exists($current) -or [IO.Directory]::Exists($current)) {
            $attributes=[IO.File]::GetAttributes($current)
            if ($attributes -band [IO.FileAttributes]::ReparsePoint) { throw "An installer path is a link or junction: $current. Choose its real folder; nothing was changed." }
            $directory=($attributes -band [IO.FileAttributes]::Directory) -ne 0
            if ($directory) { $script:AoSetupCheckedFolders[$current]=$true }
            if ($current -ine $full -and !$directory) { throw "A required folder is occupied by a file: $current." }
        }
        $parent=[IO.Directory]::GetParent($current)
        $current=if ($parent) { $parent.FullName } else { $null }
    }
    foreach ($checked in $checkedParents) { $script:AoSetupCheckedFolders[$checked]=$true }
}
function Get-AoSetupHash([string]$Path) {
    Assert-AoSetupPath $Path
    if ([IO.Directory]::Exists($Path)) { throw "An installer file path is occupied by a folder: $Path." }
    if (![IO.File]::Exists($Path)) { return $null }
    # Full setup checks tens of thousands of files. Stream the same SHA-256
    # directly, avoiding a PowerShell provider/cmdlet invocation for each one.
    # Read sharing still excludes writers/removal while a file is verified;
    # path/link guards and every transaction/backup hash check remain intact.
    $hash=$null;$stream=$null
    try {
        $hash=[Security.Cryptography.SHA256]::Create()
        $stream=[IO.File]::Open($Path,[IO.FileMode]::Open,[IO.FileAccess]::Read,[IO.FileShare]::Read)
        return [BitConverter]::ToString($hash.ComputeHash($stream)).Replace('-','').ToLowerInvariant()
    } finally {
        if ($stream) { $stream.Dispose() }
        if ($hash) { $hash.Dispose() }
    }
}
function Test-AoExitedProcess([Diagnostics.Process]$Process) {
    try {
        if ($Process.HasExited) { return $true }
    } catch {
        # Windows can retain a terminated process entry after denying access
        # to the process object. Confirm that the leftover entry has no threads.
    }
    try {
        if ($Process.Path -or $Process.HandleCount -ne 0 -or $Process.Threads.Count -ne 0) { return $false }
        $processId = $Process.Id
        $status = Get-CimInstance Win32_Process -Filter "ProcessId=$processId" -ErrorAction Stop
        if (!$status) { return $true }
        # A launcher can create a fresh entry before its threads appear.
        if (!$status.CreationDate -or $status.CreationDate -gt (Get-Date).AddSeconds(-10) -or
            $status.ExecutablePath -or $status.ThreadCount -ne 0 -or $status.HandleCount -ne 0) { return $false }
        if (Get-CimInstance Win32_Thread -Filter "ProcessHandle='$processId'" -ErrorAction Stop) { return $false }
        $Process.Refresh()
        return !$Process.Path -and $Process.HandleCount -eq 0 -and $Process.Threads.Count -eq 0
    } catch {
        return $false
    }
}
function Assert-AoSetupFolderIdle([string]$Directory) {
    # Recovery runs before the package can be read. It must still respect a
    # client using these files, including a process started from a shared loader.
    foreach($name in @('AnarchyOnline','Anarchy','AnarchyPatcher','randy_harness')) {
        foreach($process in @(Get-Process -Name $name -ErrorAction SilentlyContinue)) {
            if (Test-AoExitedProcess $process) { continue }
            try { $path=$process.Path; $modules=@($process.Modules | ForEach-Object { $_.FileName }) }
            catch { if (Test-AoExitedProcess $process) { continue }; throw 'Close AO and its launcher before recovering the interrupted setup.' }
            if (!$path -or $path.StartsWith($Directory+'\',[StringComparison]::OrdinalIgnoreCase)) {
                throw 'Close this AO client and its launcher before recovering the interrupted setup.'
            }
            foreach($module in $modules) {
                if ($module -and $module.StartsWith($Directory+'\',[StringComparison]::OrdinalIgnoreCase)) {
                    throw 'Close this AO client and its launcher before recovering the interrupted setup.'
                }
            }
        }
    }
}
function Get-AoMaterialSearchFolders([string]$Package, [string]$Cache) {
    $current = [IO.Path]::GetFullPath($Package)
    $seen = @{}
    for ($i=0; $current -and $i -lt 3; $i++) {
        if (!$seen.ContainsKey($current)) { $seen[$current]=$true; $current }
        $parent = [IO.Directory]::GetParent($current)
        $current = if ($parent) { $parent.FullName } else { $null }
    }
    if ($Cache -and !$seen.ContainsKey($Cache)) { $Cache }
}
function Enter-AoSetupLock([string]$Directory) {
    $sha = [Security.Cryptography.SHA256]::Create()
    try { $key = ([BitConverter]::ToString($sha.ComputeHash([Text.Encoding]::UTF8.GetBytes($Directory.TrimEnd('\').ToUpperInvariant())))).Replace('-','') }
    finally { $sha.Dispose() }
    $mutex = New-Object Threading.Mutex($false, ('Global\AO-VK-Setup-' + $key))
    $owned = $false
    try {
        try { $owned = $mutex.WaitOne(0) } catch [Threading.AbandonedMutexException] { $owned = $true }
        if (!$owned) { throw 'Another AO-VK setup is using this game or shared loader folder. Wait for it to finish, then retry.' }
        return $mutex
    } finally { if (!$owned) { $mutex.Dispose() } }
}
function Write-AoSetupFailure($ErrorRecord) {
    try {
        $folder = Join-Path ([IO.Path]::GetTempPath()) 'AO-VK-Setup-Logs'
        New-Item -ItemType Directory -Path $folder -Force | Out-Null
        $log = Join-Path $folder ((Get-Date -Format 'yyyyMMdd-HHmmss') + '-' + [guid]::NewGuid().ToString('N') + '.log')
        $text = $ErrorRecord.ToString() + "`r`n" + $ErrorRecord.InvocationInfo.PositionMessage + "`r`n" + $ErrorRecord.ScriptStackTrace + "`r`n" + $ErrorRecord.Exception.ToString()
        [IO.File]::WriteAllText($log, $text, (New-Object Text.UTF8Encoding($false)))
        return $log
    } catch { return '' } # Diagnostic logging must never replace the original error.
}

# The most common artwork paths are checked in bulk at install and recovery.
# Exceptional asset families below keep their narrower path checks.
$script:AoCommonAssetPath = [regex]::new('^randy-vk/(mesh-ids\.bin|cache/materials/([a-f0-9]{16}\.rvkm|(tree-)?recipes\.tsv|bindings\.tsv)|loading/[A-Za-z0-9_-]+\.png|packs/ao-((modern|cyber)-icc|icc-enhanced-original|cyber-characters|cyber-world|penumbra-078)/(source-art/)?[A-Za-z0-9_-]+\.(png|json|md)|living/[A-Za-z0-9_.-]+\.(lrs|lrm|lrg|ini|txt|json))$', [Text.RegularExpressions.RegexOptions]::Compiled)
function Test-AoSetupAssetPath([string]$Relative) {
    if($script:AoCommonAssetPath.IsMatch($Relative)){return $true}
    if($Relative -cmatch '^randy-vk/packs/fractured-rocks-preview/(fractured-rocks\.json|manifest\.json|SOURCE\.json|rock-(albedo|normal|orm)\.jpg)$'){return $true}
    if($Relative -cmatch '^randy-vk/packs/tree-bark-preview/(bark-ids\.bin|moss-ids\.bin|manifest\.json|moss/[a-f0-9]{16}\.rvt)$'){return $true}
    if($Relative -cmatch '^randy-vk/packs/ao-trees-083-preview/(1010004_[0-9]+_(d|leaves)\.png|oak-wood\.rvt|tree-library\.bin|manifest\.json|tree-library\.json|trunks/[a-f0-9]{16}\.rvt)$'){return $true}
    if($Relative -cin @('randy-vk/audio/effects/manifest.json','randy-vk/audio/effects/CREDITS.txt')){return $true}
    if($Relative -cmatch '^randy-vk/audio/effects/sfx/(env|foots|spells|weapons)/[A-Za-z0-9_./-]+\.wav$' -and
       !(@($Relative.Split('/')|Where-Object {$_ -in @('','.', '..')}).Count)){return $true}
    if($Relative -cmatch '^randy-vk/audio/ambience/((grid|city|desert|forest|cold|inferno|underwater)\.wav|manifest\.json|CREDITS\.txt)$'){return $true}
    if($Relative -cmatch '^randy-vk/packs/EnhancedRocks/(rock_face_03_(diff_2k|nor_gl_2k|arm_1k)\.jpg|rock-face-03-source\.json)$'){return $true}
    if($Relative -ceq 'randy-vk/packs/ao-penumbra-078/CREDITS.txt'){return $true}
    # Published078 character PNGs and the exact bootstrap metadata only. Keep
    # decoded native references, arbitrary subfolders and other file types out.
    if($Relative -cmatch '^randy-vk/packs/ao-reworked-characters/([A-Za-z0-9_-]+\.png|CREDITS\.txt|LICENSE-TEXTURES\.md|manifest\.json|prompts\.json|README\.md|SOURCE-ART-INVENTORY\.json)$'){return $true}
    return $false
}
function Read-AoInstalledAssetHashes($Assets) {
    $hashes = @{}
    if (!$Assets) { return $hashes }
    $legacyFields = @('Count','IsReadOnly','Keys','Values','IsFixedSize','SyncRoot','IsSynchronized')
    $properties = @($Assets.PSObject.Properties)
    $hasLegacyFields = !@($legacyFields | Where-Object { !$Assets.PSObject.Properties[$_] }).Count
    if ($hasLegacyFields -and
        $Assets.Keys -is [array] -and $Assets.Values -is [array] -and
        $Assets.Keys.Length -eq $Assets.Values.Length -and $Assets.Count -eq $Assets.Keys.Length) {
        # Earlier Setup could serialize the dictionary's metadata after carrying
        # forward a prepared cache. Its Keys and Values arrays are parallel.
        for ($i=0; $i -lt $Assets.Keys.Length; $i++) {
            $path = $Assets.Keys[$i]; $hash = $Assets.Values[$i]
            if ($path -is [string] -and $hash -is [string] -and
                (Test-AoSetupAssetPath $path) -and $hash -match '^[a-fA-F0-9]{64}$') {
                $hashes[$path] = $hash
            }
        }
        Write-Warning "Recovered $($hashes.Count) artwork ownership entries from an earlier Setup receipt."
    }
    $ignored = 0
    foreach ($item in $properties) {
        if ($hasLegacyFields -and $item.Name -cin $legacyFields) { continue }
        if ($item.Value -is [string] -and (Test-AoSetupAssetPath $item.Name) -and
            $item.Value -match '^[a-fA-F0-9]{64}$') { $hashes[$item.Name] = $item.Value }
        else { $ignored++ }
    }
    if ($ignored) { Write-Warning "Ignored $ignored invalid artwork entries in the existing receipt; those entries do not authorize changes." }
    return $hashes
}
function Assert-AoTransaction($Journal, [string]$Client, [scriptblock]$ProgressCallback) {
    if ($Journal.version -ne 1 -or $Journal.client -ine $Client -or $Journal.token -cnotmatch '^[a-f0-9]{32}$' -or !@($Journal.entries).Count) { throw 'Invalid interrupted setup record. Preserve it for diagnosis.' }
    $seen=@{}
    $checked=0
    foreach ($entry in $Journal.entries) {
        if ($ProgressCallback -and $checked % 128 -eq 0) { & $ProgressCallback "Checking recovery file records: $checked / $($Journal.entries.Count)" -1 };$checked++
        $target=[IO.Path]::GetFullPath([string]$entry.target)
        $prefix=$Client.TrimEnd('\')+'\'
        if ($target.StartsWith($prefix,[StringComparison]::OrdinalIgnoreCase)) {
            $relative=$target.Substring($prefix.Length).Replace('\','/')
            $valid=$relative -cin @('ao-vk.dll','ddraw.dll','ao-vk-live.install.json','randy-vk.ini','AnarchyOnline.exe','Anarchy.exe') -or
                $script:AoCommonAssetPath.IsMatch($relative) -or (Test-AoSetupAssetPath $relative) -or $relative -cmatch '^\.ao-vk-laa/(client|loader)-Anarchy(Online)?\.exe\.[a-f0-9]{64}\.bak$' -or
                ($relative -cmatch '^(cd_image/sound|randy-vk/audio/originals)/sfx/(env|foots|spells|weapons)/[A-Za-z0-9_./-]+\.wav$' -and
                 !(@($relative.Split('/')|Where-Object {$_ -in @('','.', '..')}).Count))
        } else {
            $valid=$Journal.loader -and ([IO.Path]::GetDirectoryName($target) -ieq [string]$Journal.loader) -and
                ([IO.Path]::GetFileName($target) -cin @('ddraw.dll','AnarchyOnline.exe'))
        }
        if (!$valid -or $seen.ContainsKey($target) -or $entry.backup -cne ($target+'.upgrade-'+$Journal.token) -or
            ($entry.before -and $entry.before -cnotmatch '^[a-f0-9]{64}$') -or ($entry.after -and $entry.after -cnotmatch '^[a-f0-9]{64}$')) { throw 'Unsafe interrupted setup record; no recovery files were changed.' }
        if ($entry.stage) {
            $leaf=[IO.Path]::GetFileName($target)
            $stageLeaf=[IO.Path]::GetFileName([string]$entry.stage)
            if ([IO.Path]::GetDirectoryName([string]$entry.stage) -ine [IO.Path]::GetDirectoryName($target) -or
                ($stageLeaf -cnotmatch ('^\.'+[regex]::Escape($leaf)+'\.installing-[a-f0-9]{32}$') -and
                 $stageLeaf -cnotmatch ('^'+[regex]::Escape($leaf)+'\.restoring-[a-f0-9]{32}$')) -or !$entry.after) { throw 'Unsafe setup staging record.' }
            Assert-AoSetupPath $entry.stage
        } elseif ($entry.after) { throw 'Missing setup staging record.' }
        Assert-AoSetupPath $target
        Assert-AoSetupPath $entry.backup
        $seen[$target]=$true
    }
}
function Save-AoTransaction([string]$Path, $Journal) {
    $temp=$Path+'.writing-'+$Journal.token
    try {
        [IO.File]::WriteAllText($temp,($Journal|ConvertTo-Json -Depth 6),(New-Object Text.UTF8Encoding($false)))
        if (Test-Path -LiteralPath $Path) {
            for ($attempt=0; ; $attempt++) {
                try { [IO.File]::Replace($temp,$Path,[System.Management.Automation.Language.NullString]::Value); break }
                catch {
                    $failure=$_.Exception
                    while ($failure.InnerException) { $failure=$failure.InnerException }
                    # Short-lived file scanners can deny replacement of the
                    # journal. Keep its atomic write and bounded failure path.
                    if ($attempt -ge 4 -or $failure -isnot [IO.IOException] -or ![IO.File]::Exists($temp)) { throw }
                    Start-Sleep -Milliseconds (50*($attempt+1))
                }
            }
        }
        else { Move-Item -LiteralPath $temp -Destination $Path }
    } finally { if (Test-Path -LiteralPath $temp) { Remove-Item -LiteralPath $temp } }
}
function Repair-AoTransaction($Journal, [string]$Path, [scriptblock]$ProgressCallback, $VerifiedArtwork, [switch]$Uninstall) {
    $errors=New-Object 'Collections.Generic.List[string]'
    $entries=@($Journal.entries)
    $label=if (!$Journal.committed) { 'Restoring previous installation' } elseif ($Uninstall) { 'Cleaning up removal backups' } else { 'Finishing setup safely' }
    for ($i=$entries.Count-1;$i -ge 0;$i--) {
        $entry=$entries[$i]
        if ($ProgressCallback -and $i % 128 -eq 0) { & $ProgressCallback ($label+": $($entries.Count-$i) / $($entries.Count)") -1 }
        try {
            $actual=Get-AoSetupHash $entry.target
            if ($Journal.committed -and $null -ne $VerifiedArtwork -and !$actual -and !$entry.after -and
                !$entry.stage -and $VerifiedArtwork.DeleteBackup($entry.backup)) { continue }
            $backup=Get-AoSetupHash $entry.backup
            if ($Journal.committed) {
                if ([string]$actual -cne [string]$entry.after) { throw "Completed setup file changed: $($entry.target)" }
                if ($backup) {
                    if ($backup -cne $entry.before) { throw "Backup changed: $($entry.backup)" }
                    [IO.File]::Delete($entry.backup)
                }
            } elseif ($backup) {
                if ($backup -cne $entry.before) { throw "Backup changed: $($entry.backup)" }
                if ($actual) {
                    if ($actual -cne $entry.after) { throw "File changed during interrupted setup: $($entry.target)" }
                    Remove-Item -LiteralPath $entry.target
                }
                Move-Item -LiteralPath $entry.backup -Destination $entry.target
            } elseif ([string]$actual -cne [string]$entry.before) {
                if (!$entry.before -and $actual -ceq $entry.after) { Remove-Item -LiteralPath $entry.target }
                else { throw "Original file or backup missing/changed: $($entry.target)" }
            }
            if ($entry.stage -and (Test-Path -LiteralPath $entry.stage)) {
                if ((Get-AoSetupHash $entry.stage) -cne $entry.after) { throw "Staged file changed: $($entry.stage)" }
                Remove-Item -LiteralPath $entry.stage
            }
        } catch { $errors.Add($_.Exception.Message) }
    }
    if ($errors.Count) { throw ("Setup recovery files were preserved at $Path. " + ($errors -join '; ')) }
    Remove-Item -LiteralPath $Path
}
function Recover-AoSetupTransaction([string]$Client, [scriptblock]$ProgressCallback) {
    $path=Join-Path $Client '.ao-vk-setup-transaction.json'
    Assert-AoSetupPath $path
    if (!(Test-Path -LiteralPath $path)) { return }
    if ($ProgressCallback) { & $ProgressCallback 'Reading the interrupted update record before recovery...' -1 }
    $journal=Read-AoSetupJson $path 134217728
    Assert-AoTransaction $journal $Client $ProgressCallback
    $loaderLock=$null
    try {
        if ($journal.loader -and $journal.loader -ine $Client) { $loaderLock=Enter-AoSetupLock $journal.loader }
        Repair-AoTransaction $journal $path $ProgressCallback
        if ($ProgressCallback) { & $ProgressCallback 'Interrupted update recovered. Continuing with the requested operation...' -1 }
    } finally { if ($loaderLock) { $loaderLock.ReleaseMutex();$loaderLock.Dispose() } }
}
function Invoke-AoSetupTransaction([string]$Client,[string]$Loader,$Entries,[scriptblock]$ProgressCallback,$VerifiedArtwork,[switch]$Uninstall) {
    $path=Join-Path $Client '.ao-vk-setup-transaction.json'
    $journal=[pscustomobject]@{version=1;client=$Client;loader=$Loader;token=[guid]::NewGuid().ToString('N');committed=$false;entries=@($Entries)}
    foreach ($entry in $journal.entries) { $entry.backup=$entry.target+'.upgrade-'+$journal.token; $entry.before=([string]$entry.before).ToLowerInvariant(); $entry.after=([string]$entry.after).ToLowerInvariant() }
    $script:AoSetupCheckedFolders=@{}
    Assert-AoTransaction $journal $Client $ProgressCallback
    if (Test-Path -LiteralPath $path) { throw 'An interrupted setup needs recovery before continuing.' }
    Save-AoTransaction $path $journal
    try {
        $label=if ($Uninstall) { 'Removing verified files' } else { 'Installing verified files' }
        $i=0
        foreach ($entry in $journal.entries) {
            if ($ProgressCallback -and $i % 128 -eq 0) { & $ProgressCallback "${label}: $i / $($journal.entries.Count)" -1 };$i++
            if ($null -ne $VerifiedArtwork -and $entry.before -and !$entry.after -and !$entry.stage -and
                $VerifiedArtwork.Move($entry.target,$entry.backup,$entry.before)) { continue }
            if ([string](Get-AoSetupHash $entry.target) -cne [string]$entry.before) { throw 'An installation file changed after preflight; the previous installation was preserved.' }
            if ($entry.before) { [IO.File]::Move($entry.target, $entry.backup) }
            if ($entry.stage) { [IO.File]::Move($entry.stage, $entry.target) }
        }
        $journal.committed=$true
        Save-AoTransaction $path $journal
    } catch {
        $original=$_
        $journal.committed=$false
        if ($null -ne $VerifiedArtwork) { $VerifiedArtwork.Dispose() }
        try { Repair-AoTransaction $journal $path $ProgressCallback } catch { throw ($original.Exception.Message + "`r`n" + $_.Exception.Message) }
        throw $original
    }
    try { Repair-AoTransaction $journal $path $ProgressCallback $VerifiedArtwork -Uninstall:$Uninstall } catch { Write-Warning ("Setup finished. Temporary backup cleanup will be retried next time. " + $_.Exception.Message) }
}

function Assert-AoSetupManifest($Manifest) {
    if (!$Manifest -or !$Manifest.client -or !$Manifest.addon -or
        ($Manifest.product -and $Manifest.product -cne 'AO-VK Live')) { throw 'Incomplete or unrecognized setup manifest. Extract a fresh setup ZIP.' }
    foreach ($name in @('ao-vk.dll','ddraw.dll')) {
        if ([string]$Manifest.addon.$name -cnotmatch '^[a-fA-F0-9]{64}$') { throw "Invalid setup file hash: $name." }
    }
    $count=0
    foreach ($item in $Manifest.client.PSObject.Properties) {
        $count++
        if ($item.Name -cnotin @('randy31.dll','DisplaySystem.dll','Gamecode.dll','GUI.dll','N3.dll','FXS.dll') -or
            [string]$item.Value -cnotmatch '^[a-fA-F0-9]{64}$') { throw 'Invalid classic client validation manifest.' }
    }
    if (!$count) { throw 'The setup manifest has no classic client validation files.' }
}

function Read-AoSetupJson([string]$Path,[long]$MaximumBytes=33554432) {
    Assert-AoSetupPath $Path
    $file=Get-Item -LiteralPath $Path -Force
    if ($file.PSIsContainer -or !$file.Length -or $file.Length -gt $MaximumBytes) { throw "Invalid or oversized setup metadata: $Path. Extract a fresh setup ZIP; existing game files were preserved." }
    return ConvertFrom-Json -InputObject ([IO.File]::ReadAllText($Path,[Text.Encoding]::UTF8))
}
