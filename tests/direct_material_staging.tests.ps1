param([Parameter(Mandatory=$true)][string]$Output)
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$client=Join-Path $Output 'client'
$package=Join-Path $Output 'package'
$relative='randy-vk/packs/ao-cyber-world/1010006_123_d.png'
$name='ao-vk-live-0.6.0-preview.24-windows-x86-full-materials-1.zip'
$asset=Join-Path $client $relative
$archive=Join-Path $package $name
function BytesHash([byte[]]$Bytes){
    $hasher=[Security.Cryptography.SHA256]::Create()
    try { [BitConverter]::ToString($hasher.ComputeHash($Bytes)).Replace('-','').ToLowerInvariant() }
    finally { $hasher.Dispose() }
}
function FileHash([string]$File){(Get-FileHash -LiteralPath $File -Algorithm SHA256).Hash.ToLowerInvariant()}
function MakeArchive([byte[]]$Bytes){
    if(Test-Path -LiteralPath $archive){Remove-Item -LiteralPath $archive}
    $z=[IO.Compression.ZipFile]::Open($archive,[IO.Compression.ZipArchiveMode]::Create)
    try {
        $entry=$z.CreateEntry($relative)
        $stream=$entry.Open()
        try{$stream.Write($Bytes,0,$Bytes.Length)}finally{$stream.Dispose()}
    } finally {$z.Dispose()}
}
function SaveManifest([byte[]]$Expected,[string]$Build,[switch]$WithCache,[switch]$SourceOnly){
    $manifest=@{version='0.6.0-preview.24';build=$Build;edition='full';installBytes=1048576;
        client=@{'randy31.dll'=(FileHash (Join-Path $client 'randy31.dll'))};
        addon=@{'ao-vk.dll'=(FileHash (Join-Path $package 'ao-vk.dll'));'ddraw.dll'=(FileHash (Join-Path $package 'ddraw.dll'))};
        assets=@{$relative=(BytesHash $Expected)};
        materialParts=@(@{name=$name;sha256=(FileHash $archive);bytes=(Get-Item -LiteralPath $archive).Length;unpackedBytes=$Expected.Length;files=@($relative)})}
    if($WithCache){$manifest.assets[$cacheRelative]=FileHash (Join-Path $package $cacheRelative)}
    if($SourceOnly){
        $manifest.materialDelivery='source-png-v1'
        $manifest.localMaterialCache=$true
        $manifest.materialDownload=@{repository='Vitecval/ao-vk-live';tag='v0.8.13-preview.1';baseUrl='https://github.com/Vitecval/ao-vk-live/releases/download/v0.8.13-preview.1/'}
        $manifest.artworkLicense=@{file='LICENSE-TEXTURES.md';sha256=(FileHash (Join-Path $package 'LICENSE-TEXTURES.md'))}
    }
    $manifest|ConvertTo-Json -Depth 8|Set-Content -LiteralPath (Join-Path $package 'manifest.json')
}
if(Test-Path -LiteralPath $Output){throw 'Choose a new fixture directory.'}
New-Item -ItemType Directory $client,$package -Force|Out-Null
Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem
function global:Get-Process {param($Name,$ErrorAction)}
foreach($nameOfDll in 'AnarchyOnline.exe','randy31.dll') { [IO.File]::WriteAllText((Join-Path $client $nameOfDll),$nameOfDll) }
foreach($nameOfDll in 'ao-vk.dll','ddraw.dll') { [IO.File]::WriteAllText((Join-Path $package $nameOfDll),$nameOfDll) }
$old=[byte[]](1,2,3,4)
MakeArchive $old
SaveManifest $old 'direct-stage-first'
$tool=Join-Path $root 'tools/install-live.ps1'
& $tool -ClientDir $client -PackageDir $package | Out-Null
if((FileHash $asset) -cne (BytesHash $old) -or (Test-Path -LiteralPath (Join-Path $package $relative))){throw 'The artwork did not stage directly in the client.'}
$receipt=Join-Path $client 'ao-vk-live.install.json'
$record=FileHash $receipt
$changed=[byte[]](8,9,10)
MakeArchive $changed
SaveManifest ([byte[]](9,9,9)) 'direct-stage-bad'
try { & $tool -ClientDir $client -PackageDir $package -Upgrade | Out-Null; throw 'Invalid staged artwork was accepted.' }
catch { if($_.Exception.Message -notlike '*Decoded material integrity check failed*'){throw} }
if((FileHash $asset) -cne (BytesHash $old) -or (FileHash $receipt) -cne $record){throw 'A failed extraction changed the installed client.'}
if(Get-ChildItem -LiteralPath $client -Recurse -File -Filter '*.installing-*' -Force){throw 'A failed extraction left temporary files.'}
SaveManifest $changed 'direct-stage-good'
& $tool -ClientDir $client -PackageDir $package -Upgrade | Out-Null
if((FileHash $asset) -cne (BytesHash $changed) -or (Test-Path -LiteralPath (Join-Path $package $relative))){throw 'The verified update did not commit directly.'}
$cacheRelative='randy-vk/cache/materials/0123456789abcdef.rvkm'
$prepared=Join-Path $package $cacheRelative
[IO.Directory]::CreateDirectory((Split-Path -Parent $prepared))|Out-Null
[IO.File]::WriteAllText($prepared,'fixture prepared material')
SaveManifest $changed 'direct-stage-legacy-cache' -WithCache
& $tool -ClientDir $client -PackageDir $package -Upgrade | Out-Null
$name='horizon-source-textures-001.zip';$archive=Join-Path $package $name
MakeArchive $old
$license=Join-Path $package 'LICENSE-TEXTURES.md'
[IO.File]::WriteAllText($license,'fixture artwork license')
SaveManifest $old 'direct-stage-source-only' -SourceOnly
$unchangedReceipt=FileHash $receipt
[IO.File]::WriteAllText($license,'modified artwork license')
try{& $tool -ClientDir $client -PackageDir $package -Upgrade | Out-Null;throw 'A modified bootstrap license was accepted.'}
catch{if($_.Exception.Message -notlike '*HD artwork license is missing or modified*'){throw}}
if ((FileHash $asset) -cne (BytesHash $changed) -or (FileHash $receipt) -cne $unchangedReceipt){throw 'A license failure altered the installation.'}
[IO.File]::WriteAllText($license,'fixture artwork license')
& $tool -ClientDir $client -PackageDir $package -Upgrade | Out-Null
$updated=Get-Content -LiteralPath $receipt -Raw|ConvertFrom-Json
if((FileHash $asset) -cne (BytesHash $old) -or (FileHash (Join-Path $client $cacheRelative)) -cne (FileHash $prepared) -or
    $updated.assets.$cacheRelative -cne (FileHash $prepared)){throw 'The source-only upgrade lost artwork or an existing prepared cache.'}

# Reproduce the 0.8.17 receipt written when keeping both a player model index
# and old prepared materials. The legacy arrays must restore path/hash pairs.
$known = [ordered]@{}
$known[$relative] = BytesHash $old
$wrapped = @{}
foreach ($property in $known.PSObject.Properties) { $wrapped[$property.Name] = $property.Value }
$wrapped[$cacheRelative] = FileHash $prepared
$updated.assets = $wrapped
$updated | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath $receipt

# A pinned archive can still contain a member whose bytes disagree with the
# artwork manifest. Horizon completes the core update, retaining the old art.
MakeArchive $changed
SaveManifest ([byte[]](9,9,9)) 'direct-stage-partial' -SourceOnly
$result = & $tool -ClientDir $client -PackageDir $package -Upgrade -RequireExisting -AllowPartialArtwork |
    Where-Object { $_.AoVkSetupResult }
$partial = Get-Content -LiteralPath $receipt -Raw | ConvertFrom-Json
if ($result.missingOptionalArtwork -ne 1 -or $partial.missingOptionalArtwork -ne 1 -or
    $partial.build -ne 'direct-stage-partial' -or $partial.assets.$relative -cne (BytesHash $old) -or
    $partial.assets.$cacheRelative -cne (FileHash $prepared) -or (FileHash $asset) -cne (BytesHash $old) -or
    $partial.assets.PSObject.Properties['Keys']) { throw 'Partial installation lost ownership, accepted bad art or failed to update the core.' }
if (Get-ChildItem -LiteralPath $client -Recurse -File -Filter '*.installing-*' -Force) { throw 'Partial installation left staging files.' }
SaveManifest $changed 'direct-stage-repaired' -SourceOnly
& $tool -ClientDir $client -PackageDir $package -Upgrade -VerifyAllAssets -AllowPartialArtwork | Out-Null
$repaired = Get-Content -LiteralPath $receipt -Raw | ConvertFrom-Json
if ($repaired.PSObject.Properties['missingOptionalArtwork'] -or
    $repaired.assets.$relative -cne (BytesHash $changed) -or (FileHash $asset) -cne (BytesHash $changed)) {
    throw 'Repair did not install the verified replacement and clear the partial receipt.'
}

. (Join-Path $root 'tools/material-download.ps1')
$script:downloadBytes=[byte[]]::new(524291)
[Random]::new(37).NextBytes($script:downloadBytes)
$manifest=Get-Content -LiteralPath (Join-Path $package 'manifest.json') -Raw | ConvertFrom-Json
$part=$manifest.materialParts[0]
$part.bytes=$script:downloadBytes.Length
$part.sha256=BytesHash $script:downloadBytes
$script:checkedArchives=[Collections.Generic.List[string]]::new()
$script:archiveCheck=(Get-Command Test-AoMaterialArchive).ScriptBlock
function Test-AoMaterialArchive([string]$Path,$Part) {
    if ([IO.File]::Exists($Path)) { $script:checkedArchives.Add($Path) }
    & $script:archiveCheck $Path $Part
}
function Open-AoMaterialResponse([string]$Url,[long]$Offset) {
    $left=[byte[]]::new($script:downloadBytes.Length-$Offset)
    [Array]::Copy($script:downloadBytes,$Offset,$left,0,$left.Length)
    $status=if ($Offset) { 206 } else { 200 }
    $response=[pscustomobject]@{StatusCode=$status;Headers=@{'Content-Range'="bytes $Offset-$($script:downloadBytes.Length-1)/$($script:downloadBytes.Length)"};Body=$left}
    $response | Add-Member ScriptMethod GetResponseStream { [IO.MemoryStream]::new($this.Body) }
    $response | Add-Member ScriptMethod Dispose {}
    return $response
}
$downloadCache=Join-Path $Output 'downloads'
[IO.Directory]::CreateDirectory($downloadCache)|Out-Null
$file=Receive-AoMaterialArchiveUnderLock $downloadCache $manifest $part 'Fresh download' $null
if ((FileHash $file) -cne $part.sha256 -or $script:checkedArchives.Count) { throw 'Fresh download was not verified in the original download pass.' }
Remove-Item -LiteralPath $file
$prefix=[byte[]]::new(100003)
[Array]::Copy($script:downloadBytes,$prefix,$prefix.Length)
[IO.File]::WriteAllBytes(($file+'.partial'),$prefix)
$url=Get-AoMaterialDownloadUrl $manifest $part
[IO.File]::WriteAllText(($file+'.partial.json'),"$url|$($part.sha256)|$($part.bytes)")
$file=Receive-AoMaterialArchiveUnderLock $downloadCache $manifest $part 'Resumed download' $null
if ((FileHash $file) -cne $part.sha256 -or $script:checkedArchives.Count -ne 1 -or $script:checkedArchives[0] -cne ($file+'.partial')) { throw 'Resumed download did not verify the complete archive.' }
Remove-Item -LiteralPath $file
$script:downloadBytes[0]=$script:downloadBytes[0] -bxor 1
$rejected=$false
try { $null=Receive-AoMaterialArchiveUnderLock $downloadCache $manifest $part 'Corrupt download' $null }
catch { $rejected=$_.Exception.Message -like '*failed its pinned SHA256 checksum*' }
if (!$rejected -or (Test-Path -LiteralPath $file)) { throw 'Streaming verification accepted a corrupted download.' }

$script:downloadBytes[0]=$script:downloadBytes[0] -bxor 1
$other=[pscustomobject]@{name='horizon-source-textures-002.zip';bytes=$part.bytes;unpackedBytes=$part.unpackedBytes;sha256=$part.sha256}
foreach($item in @($part,$other)){
    [IO.File]::WriteAllBytes((Join-Path $downloadCache $item.name),$script:downloadBytes)
}
$requests=@(@{part=$part;label='First worker'},@{part=$other;label='Second worker'})
$downloadProgress=[Collections.Generic.List[object]]::new()
$onDownload={param($message,$percent) $downloadProgress.Add(@{message=$message;percent=$percent})}.GetNewClosure()
$reused=Receive-AoMaterialDownloads $downloadCache $manifest $requests $onDownload
if($reused.Count -ne 2 -or $reused[$part.name] -ne (Join-Path $downloadCache $part.name) -or $reused[$other.name] -ne (Join-Path $downloadCache $other.name)){
    throw 'The parallel workers did not return both verified cached archives.'
}
if ($downloadProgress[0].percent -ne 0 -or $downloadProgress[$downloadProgress.Count-1].percent -ne 100 -or
    $downloadProgress[$downloadProgress.Count-1].message -notlike 'Downloading HD artwork:*') {
    throw 'Parallel downloads did not report a combined progress range.'
}
Write-Output 'PASS: transactional staging, streamed archive checks and two independent archive workers.'
