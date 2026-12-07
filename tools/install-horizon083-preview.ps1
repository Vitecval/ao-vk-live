param(
    [string]$Client='F:\AO_SInstall\Anarchy Online',
    [string]$AppDirectory="$env:LOCALAPPDATA\Programs\Rubi-Ka Horizon"
)
$ErrorActionPreference='Stop'
$workspace=Split-Path $PSScriptRoot -Parent
$candidate=Join-Path $workspace 'build\horizon-083'
$clientPath=[IO.Path]::GetFullPath($Client).TrimEnd('\')
if($clientPath -ne 'F:\AO_SInstall\Anarchy Online'){throw 'This private preview is restricted to the requested F: client.'}
if(!(Test-Path -LiteralPath (Join-Path $clientPath 'AnarchyOnline.exe'))){throw 'The requested AO client was not found.'}
$appPath=[IO.Path]::GetFullPath($AppDirectory).TrimEnd('\')
if($appPath -ne [IO.Path]::GetFullPath("$env:LOCALAPPDATA\Programs\Rubi-Ka Horizon")){throw 'Unexpected Horizon application folder.'}
foreach($process in Get-Process -ErrorAction SilentlyContinue){
    if($process.ProcessName -eq 'AnarchyOnline' -and $process.Path -and [IO.Path]::GetFullPath($process.Path).StartsWith($clientPath+'\',[StringComparison]::OrdinalIgnoreCase)){throw 'Close the F: AO client before installing this preview.'}
    if($process.Path -and [IO.Path]::GetFullPath($process.Path) -eq (Join-Path $appPath 'Rubi-Ka Horizon.exe')){throw 'Close Horizon before installing this preview.'}
}
function Hash([string]$path){(Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash.ToLowerInvariant()}
function CopyChecked([string]$source,[string]$destination){
    [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($destination)) | Out-Null
    $expected=Hash $source
    if((Test-Path -LiteralPath $destination) -and (Hash $destination) -eq $expected){return $expected}
    $temporary=$destination+'.preview083-new'
    [IO.File]::Copy($source,$temporary,$true)
    if((Hash $temporary) -ne $expected){throw "Copy verification failed: $destination"}
    Move-Item -LiteralPath $temporary -Destination $destination -Force
    if((Hash $destination) -ne $expected){throw "Installed verification failed: $destination"}
    return $expected
}
function WriteJson([string]$path,$value){
    $temporary=$path+'.preview083-new'
    [IO.File]::WriteAllText($temporary,($value | ConvertTo-Json -Depth 60),[Text.UTF8Encoding]::new($false))
    Move-Item -LiteralPath $temporary -Destination $path -Force
}
$packSource=Join-Path $candidate 'forest\payload\randy-vk\packs\ao-trees-083-preview'
$manifest=Get-Content -LiteralPath (Join-Path $packSource 'manifest.json') -Raw | ConvertFrom-Json
foreach($asset in $manifest.artwork){if((Hash (Join-Path $packSource $asset.file)) -ne $asset.sha256){throw "Unverified foliage asset: $($asset.file)"}}
if((Hash (Join-Path $packSource 'oak-wood.rvt')) -ne $manifest.trunkSha256){throw 'Unverified trunk mesh.'}
if($manifest.treeLibraryIndexSha256){
    if((Hash (Join-Path $packSource 'tree-library.bin')) -ne $manifest.treeLibraryIndexSha256){throw 'Unverified tree index.'}
    foreach($asset in $manifest.treeLibraryAssets){if((Hash (Join-Path $packSource $asset.file)) -ne $asset.sha256){throw "Unverified tree mesh: $($asset.file)"}}
}
$receiptPath=Join-Path $clientPath 'ao-vk-live.install.json'
$receipt=Get-Content -LiteralPath $receiptPath -Raw | ConvertFrom-Json
if($receipt.product -ne 'AO-VK Live'){throw 'Unexpected client ownership receipt.'}
$cache=Join-Path $clientPath 'randy-vk\cache\materials'
$bindings=Join-Path $cache 'bindings.tsv'
$beforeBindings=Hash $bindings
$beforeCache=@(Get-ChildItem -LiteralPath $cache -Filter '*.rvkm' -File).Count
$sourceDll=Join-Path $workspace 'build\windows-live\ao-vk.dll'
$dllHash=Hash $sourceDll
$installed=@()
$previewFiles=@(@{path='ao-vk.dll';source=$sourceDll;sha256=$dllHash})
foreach($file in Get-ChildItem -LiteralPath $packSource -File -Recurse){
    $relative='randy-vk\packs\ao-trees-083-preview\'+$file.FullName.Substring($packSource.Length).TrimStart('\')
    $digest=Hash $file.FullName
    $installed+=@{path=$relative;sha256=$digest;bytes=$file.Length}
    $previewFiles+=@{path=$relative.Replace('\','/');source=$file.FullName;sha256=$digest}
}
$descriptorPath=Join-Path $candidate 'local-preview-descriptor.json'
WriteJson $descriptorPath @{format=1;version='0.8.3-local-preview';files=$previewFiles}
$null=& (Join-Path $workspace 'tools/register-local-preview.ps1') -ClientDir $clientPath -DescriptorFile $descriptorPath -Install
$appSource=Join-Path $candidate 'app-preview\Rubi-Ka Horizon.exe'
$appReceiptPath=Join-Path $appPath 'horizon-install.json'
$appReceipt=Get-Content -LiteralPath $appReceiptPath -Raw | ConvertFrom-Json
if($appReceipt.product -ne 'Rubi-Ka Horizon'){throw 'Unexpected app ownership receipt.'}
$appHash=CopyChecked $appSource (Join-Path $appPath 'Rubi-Ka Horizon.exe')
$preview=@{version='0.8.3-local-preview';installedAtUtc=[DateTime]::UtcNow.ToString('o');published=$false;manifest='randy-vk\preview-083.json'}
$appReceipt.sha256=$appHash
$appReceipt | Add-Member -NotePropertyName localPreview -NotePropertyValue $preview -Force
WriteJson $appReceiptPath $appReceipt
if((Hash $bindings) -ne $beforeBindings){throw 'Existing texture cache bindings changed unexpectedly.'}
$record=@{version='0.8.3-local-preview';published=$false;client=$clientPath;installedAtUtc=$preview.installedAtUtc;
    rendererSha256=$dllHash;appSha256=$appHash;assets=$installed;newArtworkTextures=$manifest.artwork.Count;
    coveredVegetationModels=$manifest.coveredModels.Count;extendedTrunkModels=$manifest.extendedTrunkModels;
    treeModels=$manifest.treeModels.Count;enhancedWoodGeometries=$manifest.treeLibraryAssets.Count;
    existingPreparedCacheFiles=$beforeCache;existingBindingsSha256=$beforeBindings;
    settingsPreserved=$true;soundReworkIncluded=$false;backupsCreated=$false}
WriteJson (Join-Path $clientPath 'randy-vk\preview-083.json') $record
WriteJson (Join-Path $candidate 'INSTALL.json') $record
$record | Select-Object version,client,newArtworkTextures,coveredVegetationModels,existingPreparedCacheFiles,rendererSha256
