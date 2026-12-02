#requires -Version 7.0
# Local F: trial only. The user requested no backups and no public release.
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
. (Join-Path $root 'tools/setup-safety.ps1')
$work=Join-Path $root 'build/reports-080-followup'
$client=Get-AoSetupDirectory 'F:\AO_SInstall\Anarchy Online' 'F: test client'
if($client -ine 'F:\AO_SInstall\Anarchy Online'){throw 'This trial only targets the F: test client.'}
$verified=Read-AoSetupJson (Join-Path $work 'VERIFIED.json')
$candidate=Join-Path $work 'candidate/ao-vk.dll'
$candidateHash=Get-AoSetupHash $candidate
if($verified.result -ne 'passed' -or !$candidateHash -or $candidateHash -cne $verified.rendererSha256){throw 'The candidate does not match completed checks.'}
foreach($source in $verified.sources.PSObject.Properties){
    if((Get-AoSetupHash (Join-Path $root $source.Name)) -cne $source.Value){throw "Source changed since verification: $($source.Name)"}
}
foreach($launcher in $verified.launchers.PSObject.Properties){
    if((Get-AoSetupHash (Join-Path $work ('candidate/'+$launcher.Name))) -cne $launcher.Value){throw 'A prepared launcher changed.'}
}
$lock=Enter-AoSetupLock $client
$stages=@()
try {
    Assert-AoSetupFolderIdle $client
    if(Test-Path -LiteralPath (Join-Path $client '.ao-vk-setup-transaction.json')){throw 'Finish the existing interrupted setup before installing this trial.'}
    $renderer=Join-Path $client 'ao-vk.dll'
    $receiptPath=Join-Path $client 'ao-vk-live.install.json'
    $receipt=Read-AoSetupJson $receiptPath
    $oldHash=Get-AoSetupHash $renderer
    if($receipt.product -cne 'AO-VK Live' -or $receipt.clientDirectory -ine $client -or !$oldHash -or
       ($receipt.addon.'ao-vk.dll' -cne $oldHash -and $oldHash -cne $candidateHash)){
        throw 'The installed renderer and receipt differ from the expected local installation.'
    }
    $protected=@{}
    foreach($name in @('randy-vk.ini','Anarchy.exe','AnarchyOnline.exe','ddraw.dll','randy31.dll',
        'randy-vk/audio/sound-overhaul-test/gameplay-manifest.json','randy-vk/audio/sound-overhaul-test/library-manifest.json')){
        $protected[$name]=Get-AoSetupHash (Join-Path $client $name)
    }
    $soundManifest=Join-Path $client 'randy-vk/audio/sound-overhaul-test/gameplay-manifest.json'
    if(Test-Path -LiteralPath $soundManifest){
        foreach($sound in (Read-AoSetupJson $soundManifest)){
            if($sound.target -notmatch '^sfx/[A-Za-z0-9_ /().-]+\.wav$'){throw 'Unexpected sound-test path.'}
            $name='cd_image/sound/'+$sound.target
            $protected[$name]=Get-AoSetupHash (Join-Path $client $name)
        }
    }
    $receipt.addon.'ao-vk.dll'=$candidateHash
    $receiptText=$receipt|ConvertTo-Json -Depth 40
    foreach($target in @($renderer,$receiptPath)){
        $stage=Join-Path $client ('.'+[IO.Path]::GetFileName($target)+'.installing-'+[guid]::NewGuid().ToString('N'))
        $stages+=$stage
        if($target -eq $renderer){Copy-Item -LiteralPath $candidate -Destination $stage}
        else{[IO.File]::WriteAllText($stage,$receiptText,(New-Object Text.UTF8Encoding($false)))}
    }
    if((Get-AoSetupHash $stages[0]) -cne $candidateHash){throw 'The staged renderer failed verification.'}
    $receiptHash=Get-AoSetupHash $stages[1]
    Assert-AoSetupFolderIdle $client
    if((Get-AoSetupHash $renderer) -cne $oldHash){throw 'The client renderer changed during staging.'}
    # Atomic replacement per file, with no backup destination. A retry also
    # accepts this exact verified renderer if receipt replacement was interrupted.
    if($oldHash -cne $candidateHash){[IO.File]::Move($stages[0],$renderer,$true)}
    [IO.File]::Move($stages[1],$receiptPath,$true)
    if((Get-AoSetupHash $renderer) -cne $candidateHash -or (Get-AoSetupHash $receiptPath) -cne $receiptHash){throw 'Installed renderer/receipt verification failed.'}
    foreach($name in $protected.Keys){
        if((Get-AoSetupHash (Join-Path $client $name)) -cne $protected[$name]){throw "A protected file changed: $name"}
    }
    foreach($name in @('Test graphics - normal delivery.cmd','Test graphics - alternate delivery.cmd')){
        Copy-Item -LiteralPath (Join-Path $work ('candidate/'+$name)) -Destination (Join-Path $client $name) -Force
    }
    $result=[ordered]@{result='passed';client=$client;rendererSha256=$candidateHash;previousRendererSha256=$oldHash;
        receiptSha256=$receiptHash;protectedFilesVerified=$protected.Count;backupsCreated=$false;published=$false;
        gameLaunched=$false;verifiedUtc=[DateTime]::UtcNow.ToString('o')}
    [IO.File]::WriteAllText((Join-Path $work 'INSTALL-RESULTS.json'),($result|ConvertTo-Json -Depth 8),(New-Object Text.UTF8Encoding($false)))
    Write-Output "Local graphics trial installed on F:. Verified $($protected.Count) preserved files, including the existing sound test. No backups or public release."
} finally {
    foreach($stage in $stages){if(Test-Path -LiteralPath $stage){Remove-Item -LiteralPath $stage -Force}}
    if($lock){$lock.ReleaseMutex();$lock.Dispose()}
}
