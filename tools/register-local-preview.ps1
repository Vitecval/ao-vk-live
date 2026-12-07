param(
    [Parameter(Mandatory=$true)][string]$ClientDir,
    [Parameter(Mandatory=$true)][string]$DescriptorFile,
    [switch]$Install,
    [switch]$VerifyOnly
)
$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot 'setup-safety.ps1')
. (Join-Path $PSScriptRoot 'asset-index.ps1')
$client=Get-AoSetupDirectory $ClientDir 'Preview client'
Assert-AoSetupPath $DescriptorFile
$descriptor=Read-AoSetupJson $DescriptorFile
if($descriptor.format -ne 1 -or !$descriptor.version -or !@($descriptor.files).Count){throw 'Invalid local-preview descriptor.'}
$mutex=Enter-AoSetupLock $client
$stages=New-Object 'Collections.Generic.List[string]'
try {
    if(Test-Path -LiteralPath (Join-Path $client '.ao-vk-setup-transaction.json')){throw 'Finish or recover the interrupted installation before installing a preview.'}
    $receiptPath=Join-Path $client 'ao-vk-live.install.json'
    $before=Get-AoSetupHash $receiptPath
    $receipt=Read-AoSetupJson $receiptPath
    if($receipt.product -cne 'AO-VK Live' -or $receipt.clientDirectory -ine $client){throw 'The preview client has no matching installation record.'}
    if($Install){Assert-AoSetupFolderIdle $client}
    Initialize-AoAssetIndex
    $verified=[AoVk.AssetIndexV1]::Load($client,$before)
    if($null -eq $verified){$verified=[AoVk.AssetIndexV1]::Empty()}
    $seen=New-Object 'Collections.Generic.HashSet[string]' ([StringComparer]::OrdinalIgnoreCase)
    $plans=New-Object 'Collections.Generic.List[object]'
    foreach($file in $descriptor.files){
        $rel=[string]$file.path
        if($rel.Contains('\') -or ($rel -cne 'ao-vk.dll' -and !(Test-AoSetupAssetPath $rel)) -or !$seen.Add($rel) -or $file.sha256 -cnotmatch '^[a-f0-9]{64}$'){throw "Invalid or duplicate preview path: $rel"}
        $source=[IO.Path]::GetFullPath([string]$file.source)
        if($source.StartsWith($client+'\',[StringComparison]::OrdinalIgnoreCase)){throw 'Preview ownership requires an independent source outside the game folder.'}
        if((Get-AoSetupHash $source) -cne $file.sha256){throw "Preview source differs from its verified hash: $rel"}
        $target=Join-Path $client $rel
        $actual=if($rel -ceq 'ao-vk.dll'){Get-AoSetupHash $target}else{Get-AoIndexedAssetHash $target $rel $verified}
        $old=if($rel -ceq 'ao-vk.dll'){$receipt.addon.'ao-vk.dll'}else{$receipt.assets.$rel}
        if(!$Install -and $actual -cne $file.sha256){throw "Installed preview differs from its verified source: $rel"}
        if($Install -and $actual -and $actual -cne $old -and $actual -cne $file.sha256){throw "Unrecognized existing preview file preserved: $rel"}
        $plans.Add(@{relative=$rel;source=$source;target=$target;before=$actual;after=[string]$file.sha256})
        if($rel -ceq 'ao-vk.dll'){$receipt.addon.'ao-vk.dll'=$file.sha256}
        else {
            if(!$receipt.assets){$receipt|Add-Member -NotePropertyName assets -NotePropertyValue ([pscustomobject]@{}) -Force}
            $receipt.assets|Add-Member -NotePropertyName $rel -NotePropertyValue ([string]$file.sha256) -Force
        }
    }
    if($VerifyOnly){[pscustomobject]@{result='passed';verifiedFiles=$plans.Count;written=$false};return}
    $receipt|Add-Member -NotePropertyName localPreview -NotePropertyValue @{version=[string]$descriptor.version;installedAtUtc=[DateTime]::UtcNow.ToString('o');published=$false;ownershipRecorded=$true} -Force
    $entries=New-Object 'Collections.Generic.List[object]'
    foreach($plan in $plans){
        if(!$Install -or $plan.before -ceq $plan.after){continue}
        $directory=Split-Path -Parent $plan.target;Assert-AoSetupPath $directory
        New-Item -ItemType Directory -Force -Path $directory|Out-Null
        $stage=Join-Path $directory ('.'+[IO.Path]::GetFileName($plan.target)+'.installing-'+[guid]::NewGuid().ToString('N'));$stages.Add($stage)
        [IO.File]::Copy($plan.source,$stage,$false)
        $hash=if($plan.relative -ceq 'ao-vk.dll'){Get-AoSetupHash $stage}else{Get-AoIndexedAssetHash $stage $plan.relative $verified}
        if($hash -cne $plan.after){throw 'Staged preview integrity failed.'}
        $entries.Add(@{target=$plan.target;stage=$stage;before=$plan.before;after=$plan.after})
    }
    $receiptStage=Join-Path $client ('.ao-vk-live.install.json.installing-'+[guid]::NewGuid().ToString('N'));$stages.Add($receiptStage)
    [IO.File]::WriteAllText($receiptStage,($receipt|ConvertTo-Json -Depth 60),(New-Object Text.UTF8Encoding($false)))
    $entries.Add(@{target=$receiptPath;stage=$receiptStage;before=$before;after=(Get-AoSetupHash $receiptStage)})
    if($Install){Assert-AoSetupFolderIdle $client}
    Invoke-AoSetupTransaction $client '' ($entries.ToArray()) $null
    Save-AoAssetIndex $client (Get-AoSetupHash $receiptPath) $receipt.assets $verified
    [pscustomobject]@{result='passed';registeredFiles=$plans.Count;installed=[bool]$Install;settingsChanged=$false}
} finally {
    if(!(Test-Path -LiteralPath (Join-Path $client '.ao-vk-setup-transaction.json'))){foreach($stage in $stages){if(Test-Path -LiteralPath $stage){Remove-Item -LiteralPath $stage}}}
    $mutex.ReleaseMutex();$mutex.Dispose()
}
