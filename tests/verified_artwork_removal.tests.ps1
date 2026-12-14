param([Parameter(Mandatory=$true)][string]$Output)

$ErrorActionPreference='Stop'
$tools=Join-Path (Split-Path -Parent $PSScriptRoot) 'tools'
. (Join-Path $tools 'setup-safety.ps1')
. (Join-Path $tools 'asset-index.ps1')
Initialize-AoAssetIndex
function Assert($Condition,[string]$Message) { if(!$Condition){throw $Message} }
function New-Artwork([string]$Name,[int]$Color) {
    $path=Join-Path $art ($Name+'.png')
    $content=[byte[]]::new(384KB)
    $content[0]=$Color
    [IO.File]::WriteAllBytes($path,$content)
    return $path
}
function Get-Hash([string]$File) { (Get-FileHash -LiteralPath $File -Algorithm SHA256).Hash.ToLowerInvariant() }

$fixture=[IO.Path]::GetFullPath($Output)
if(Test-Path -LiteralPath $fixture){throw 'Choose a new fixture directory.'}
$client=Join-Path $fixture 'client'
$package=Join-Path $fixture 'package'
$art=Join-Path $client 'randy-vk/packs/ao-modern-icc'
$null=[IO.Directory]::CreateDirectory($art)
$null=[IO.Directory]::CreateDirectory($package)

$known=New-Artwork 'known' 11
$saved=$known+'.backup'
$hash=Get-Hash $known
$held=[AoVk.VerifiedArtworkRemoval]::new([string[]]@($known))
try {
    Assert ($held.Move($known,$saved,$hash)) 'The verified file was not renamed by its open handle.'
    Assert (!(Test-Path -LiteralPath $known) -and (Test-Path -LiteralPath $saved)) 'The rename did not move just the known file.'
    $denied=$false
    try {[IO.File]::WriteAllBytes($saved,[byte[]]@(5))} catch [IO.IOException] {$denied=$true}
    Assert $denied 'A writer could change the verified backup before cleanup.'
    Assert ($held.DeleteBackup($saved)) 'Verified backup removal failed.'
    Assert ($held.Deleted -eq 1 -and !(Test-Path -LiteralPath $saved)) 'The verified backup was not deleted.'
} finally { $held.Dispose() }

$edited=New-Artwork 'edited' 12
$oldHash=Get-Hash $edited
$oldTime=[IO.File]::GetLastWriteTimeUtc($edited)
$null=New-Artwork 'edited' 13
[IO.File]::SetLastWriteTimeUtc($edited,$oldTime)
$editedHash=Get-Hash $edited
$held=[AoVk.VerifiedArtworkRemoval]::new([string[]]@($edited))
try {
    $refused=$false
    try {$null=$held.Move($edited,$edited+'.backup',$oldHash)} catch {
        if($_.Exception.Message -notmatch 'changed after preflight'){throw}
        $refused=$true
    }
    Assert $refused 'A same-size edit with the original timestamp was accepted.'
    Assert ((Get-Hash $edited) -ceq $editedHash) 'The edited file was lost.'
} finally { $held.Dispose() }

$source=New-Artwork 'collision' 22
$collision=New-Artwork 'already-here' 23
$sourceHash=Get-Hash $source
$collisionHash=Get-Hash $collision
$held=[AoVk.VerifiedArtworkRemoval]::new([string[]]@($source))
try {
    Assert (!$held.Move($source,$collision,$sourceHash)) 'A native rename replaced an existing backup path.'
    Assert ((Get-Hash $source) -ceq $sourceHash -and (Get-Hash $collision) -ceq $collisionHash) 'The rename changed an unrelated file.'
} finally { $held.Dispose() }

$normal=New-Artwork 'receipt-owned' 32
$personal=New-Artwork 'receipt-edited' 33
$normalHash=Get-Hash $normal
$beforeEdit=Get-Hash $personal
$null=New-Artwork 'receipt-edited' 34
$personalHash=Get-Hash $personal
$manifestOnly=New-Artwork 'manifest-only' 35
$manifestOnlyHash=Get-Hash $manifestOnly
$knownDdraw=Join-Path $client 'ddraw.dll'
$knownRenderer=Join-Path $client 'ao-vk.dll'
[IO.File]::WriteAllText($knownDdraw,'Offline fixture wrapper')
[IO.File]::WriteAllText($knownRenderer,'Offline fixture renderer')
[IO.File]::WriteAllText((Join-Path $client 'AnarchyOnline.exe'),'Offline fixture. Never start.')
[IO.File]::WriteAllText((Join-Path $client 'randy31.dll'),'Offline fixture. Never load.')
[IO.File]::WriteAllText((Join-Path $client 'randy-vk.ini'),'Keep=True')
$record=@{
    product='AO-VK Live';version='0.6.0-preview.24';clientDirectory=$client;edition='full'
    addon=@{'ddraw.dll'=(Get-Hash $knownDdraw);'ao-vk.dll'=(Get-Hash $knownRenderer)}
    assets=@{
        'randy-vk/packs/ao-modern-icc/receipt-owned.png'=$normalHash
        'randy-vk/packs/ao-modern-icc/receipt-edited.png'=$beforeEdit
        'randy-vk/packs/ao-modern-icc/receipt-already-missing.png'=$normalHash
    }
}
$receipt=Join-Path $client 'ao-vk-live.install.json'
$record | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath $receipt -Encoding ASCII
@{product=$record.product;edition=$record.edition;addon=$record.addon;
    assets=@{'randy-vk/packs/ao-modern-icc/manifest-only.png'=$manifestOnlyHash};
    client=@{'randy31.dll'=(Get-Hash (Join-Path $client 'randy31.dll'))}} |
    ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $package 'manifest.json') -Encoding ASCII
function global:Get-Process { param($Name,$ErrorAction) } # Synthetic fixture has no retail processes.
$messages=[Collections.Generic.List[string]]::new()
$onProgress={param($message,$percent) $messages.Add($message)}.GetNewClosure()
$result=@(& (Join-Path $tools 'install-live.ps1') -ClientDir $client -PackageDir $package -Uninstall -ProgressCallback $onProgress |
    Where-Object {$_.AoVkSetupResult})[0]
Assert ($result.closedVerifiedArtworkBackups -eq 1) 'Uninstall bypassed the verified artwork removal path.'
Assert ($result.checkedAssetsInBulk -eq 2) 'Uninstall scanned an absent or unrecorded artwork file.'
Assert ((@($messages -like 'Removing verified files:*')).Count -gt 0 -and (@($messages -like 'Installing verified files:*')).Count -eq 0) 'Uninstall used installation progress wording.'
Assert ((@($messages -like 'Cleaning up removal backups:*')).Count -gt 0) 'Uninstall did not identify its backup cleanup stage.'
Assert (!(Test-Path -LiteralPath $normal) -and !(Test-Path -LiteralPath $receipt) -and
    !(Test-Path -LiteralPath $knownDdraw) -and !(Test-Path -LiteralPath $knownRenderer)) 'Uninstall left verified files or its receipt.'
Assert ((Get-Hash $personal) -ceq $personalHash -and (Get-Hash $collision) -ceq $collisionHash -and
    [IO.File]::ReadAllText((Join-Path $client 'randy-vk.ini')) -ceq 'Keep=True') 'Uninstall changed a player file.'
Assert ((Get-Hash $manifestOnly) -ceq $manifestOnlyHash) 'Uninstall removed artwork absent from the installed receipt.'

$interrupted=New-Artwork 'interrupted' 35
$interruptedHash=Get-Hash $interrupted
$token=[Guid]::NewGuid().ToString('N')
$interruptedBackup=$interrupted+'.upgrade-'+$token
$journalPath=Join-Path $client '.ao-vk-setup-transaction.json'
$journal=[pscustomobject]@{version=1;client=$client;loader='';token=$token;committed=$true;entries=@(
    @{target=$interrupted;backup=$interruptedBackup;stage=$null;before=$interruptedHash;after=''}
)}
$held=[AoVk.VerifiedArtworkRemoval]::new([string[]]@($interrupted))
try {
    Assert ($held.Move($interrupted,$interruptedBackup,$interruptedHash)) 'Restart fixture could not stage its backup.'
    Save-AoTransaction $journalPath $journal
} finally { $held.Dispose() }
Recover-AoSetupTransaction $client $null
Assert (!(Test-Path -LiteralPath $interruptedBackup) -and !(Test-Path -LiteralPath $journalPath)) 'Recovery depended on an in-memory handle.'

$first=New-Artwork 'rollback-first' 41
$second=New-Artwork 'rollback-second' 42
$firstHash=Get-Hash $first
$secondBefore=Get-Hash $second
$null=New-Artwork 'rollback-second' 43
$secondAfter=Get-Hash $second
$held=[AoVk.VerifiedArtworkRemoval]::new([string[]]@($first,$second))
try {
    $failure=$false
    try {
        Invoke-AoSetupTransaction $client '' @(
            @{target=$first;stage=$null;before=$firstHash;after=$null}
            @{target=$second;stage=$null;before=$secondBefore;after=$null}
        ) $null $held
    } catch {
        if($_.Exception.Message -notmatch 'changed after preflight'){throw}
        $failure=$true
    }
    Assert $failure 'Uninstall accepted an edit made after preflight.'
    Assert ((Get-Hash $first) -ceq $firstHash -and (Get-Hash $second) -ceq $secondAfter) 'The failed transaction did not restore the verified file.'
} finally { $held.Dispose() }
Write-Output 'PASS: native ownership, sharing guard, modified files, backup collision, uninstall, and transaction rollback.'
