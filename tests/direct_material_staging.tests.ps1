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
SaveManifest $old 'direct-stage-source-only' -SourceOnly
& $tool -ClientDir $client -PackageDir $package -Upgrade | Out-Null
$updated=Get-Content -LiteralPath $receipt -Raw|ConvertFrom-Json
if((FileHash $asset) -cne (BytesHash $old) -or (FileHash (Join-Path $client $cacheRelative)) -cne (FileHash $prepared) -or
    $updated.assets.$cacheRelative -cne (FileHash $prepared)){throw 'The source-only upgrade lost artwork or an existing prepared cache.'}
Write-Output 'PASS: direct art staging, corruption rollback, clean retry, and source-only upgrades that preserve the installed material cache.'
