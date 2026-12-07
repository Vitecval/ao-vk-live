param([string]$Output='')
$ErrorActionPreference='Stop'
if([IntPtr]::Size -eq 8 -and $PSVersionTable.PSEdition -ne 'Core'){
 & "$env:WINDIR\SysWOW64\WindowsPowerShell\v1.0\powershell.exe" -NoProfile -ExecutionPolicy Bypass -File $PSCommandPath -Output $Output
 if($LASTEXITCODE){throw 'Preview update tests failed in the installer host'};return
}
$root=Split-Path $PSScriptRoot -Parent
if(!$Output){$Output=Join-Path $root ('build/preview-update-test-'+[guid]::NewGuid().ToString('N'))}
$Output=[IO.Path]::GetFullPath($Output);$client=Join-Path $Output 'AO fixture';$package=Join-Path $Output 'release';$sources=Join-Path $Output 'preview'
New-Item -ItemType Directory -Force $client,$package,$sources|Out-Null
function global:Get-Process {param($Name,$ErrorAction)}
function Hash($p){(Get-FileHash -LiteralPath $p -Algorithm SHA256).Hash.ToLowerInvariant()}
function WriteFixture($p,$body){New-Item -ItemType Directory -Force (Split-Path $p -Parent)|Out-Null;[IO.File]::WriteAllText($p,$body)}
function Assert($condition,$message){if(!$condition){throw "ASSERT: $message"}}
$install=Join-Path $root 'tools/install-live.ps1';$register=Join-Path $root 'tools/register-local-preview.ps1';$receiptPath=Join-Path $client 'ao-vk-live.install.json'
$rel='randy-vk/packs/tree-bark-preview/manifest.json';$stable='randy-vk/packs/ao-cyber-world/1010004_1_d.png';$checks=New-Object 'Collections.Generic.List[string]'
WriteFixture (Join-Path $client 'AnarchyOnline.exe') 'fixture, never launched';WriteFixture (Join-Path $client 'randy31.dll') 'stock';WriteFixture (Join-Path $client 'randy-vk.ini') '[Personal] keep=yes'
foreach($n in @('ao-vk.dll','ddraw.dll')){WriteFixture (Join-Path $package $n) ('fixture '+$n)}
WriteFixture (Join-Path $package $rel) 'original release';WriteFixture (Join-Path $package $stable) 'unchanged artwork'
$manifest=@{build='preview-update-fixture';edition='full';client=@{'randy31.dll'=(Hash (Join-Path $client 'randy31.dll'))};addon=@{'ao-vk.dll'=(Hash (Join-Path $package 'ao-vk.dll'));'ddraw.dll'=(Hash (Join-Path $package 'ddraw.dll'))};assets=@{}}
function SaveManifest{$manifest.assets[$rel]=Hash (Join-Path $package $rel);$manifest.assets[$stable]=Hash (Join-Path $package $stable);$manifest|ConvertTo-Json -Depth 8|Set-Content (Join-Path $package 'manifest.json')}
function Update{ @(& $install -ClientDir $client -PackageDir $package -Upgrade)|Where-Object {$_.AoVkSetupResult} }
SaveManifest;$null=Update;$ini=Hash (Join-Path $client 'randy-vk.ini')
WriteFixture (Join-Path $sources 'asset.json') 'local preview';Copy-Item (Join-Path $sources 'asset.json') (Join-Path $client $rel) -Force
WriteFixture (Join-Path $package $rel) 'next published release';SaveManifest
$refused=$false;try{$null=Update}catch{$refused=$_.Exception.Message -like '*unrecognized existing asset*'}
Assert $refused 'Unregistered preview did not reproduce the screenshot failure';$checks.Add('Reproduced the exact unrecognized preview-asset failure')
$descriptor=Join-Path $Output 'preview.json';$spec=@{format=1;version='verified local preview';files=@(@{path=$rel;source=(Join-Path $sources 'asset.json');sha256=(Hash (Join-Path $sources 'asset.json'))})}
function SaveSpec{$spec|ConvertTo-Json -Depth 8|Set-Content $descriptor}
SaveSpec;$before=Hash $receiptPath;$null=& $register -ClientDir $client -DescriptorFile $descriptor -VerifyOnly
Assert ((Hash $receiptPath) -eq $before) 'VerifyOnly modified the receipt';$checks.Add('Read-only preview verification preserves the receipt')
$null=& $register -ClientDir $client -DescriptorFile $descriptor
$updated=Update;Assert ((Hash (Join-Path $client $rel)) -eq $manifest.assets[$rel]) 'Registered preview could not update';Assert ($updated.indexedAssetsReused -eq 1) 'Preview registration discarded the unchanged asset index'
$checks.Add('Registered preview updates through the production installer while reusing unchanged artwork')
WriteFixture (Join-Path $sources 'asset.json') 'next local preview';$spec.files[0].sha256=Hash (Join-Path $sources 'asset.json');SaveSpec
$null=& $register -ClientDir $client -DescriptorFile $descriptor -Install
Assert ((Hash (Join-Path $client $rel)) -eq $spec.files[0].sha256) 'Atomic preview install lost its payload';$checks.Add('Preview installation commits both the file and its ownership record')
$updated=Update;Assert ($updated.indexedAssetsReused -eq 1) 'Installed preview invalidated unrelated indexed artwork'
$checks.Add('The next stable update works after a second preview and preserves index acceleration')
WriteFixture (Join-Path $client $rel) 'player modification';$before=Hash $receiptPath;$edited=Hash (Join-Path $client $rel)
$refused=$false;try{$null=& $register -ClientDir $client -DescriptorFile $descriptor -Install}catch{$refused=$_.Exception.Message -like '*Unrecognized existing preview file preserved*'}
Assert ($refused -and (Hash $receiptPath) -eq $before -and (Hash (Join-Path $client $rel)) -eq $edited) 'Preview installation overwrote a personal edit';$checks.Add('Unknown player edits stay protected')
$refused=$false;try{$null=& $register -ClientDir $client -DescriptorFile $descriptor}catch{$refused=$_.Exception.Message -like '*Installed preview differs*'}
Assert $refused 'Registration adopted an unverified existing file';$checks.Add('Registration cannot claim bytes that differ from the independent source')
$spec.files[0].path='../personal.txt';SaveSpec;$refused=$false;try{$null=& $register -ClientDir $client -DescriptorFile $descriptor}catch{$refused=$_.Exception.Message -like '*Invalid or duplicate preview path*'}
Assert $refused 'Path traversal accepted';$checks.Add('Unsafe preview paths are rejected before any changes')
$spec.files[0].path=$rel;$spec.files[0].source=Join-Path $client $rel;$spec.files[0].sha256=$edited;SaveSpec;$refused=$false;try{$null=& $register -ClientDir $client -DescriptorFile $descriptor}catch{$refused=$_.Exception.Message -like '*independent source*'}
Assert $refused 'Client file accepted as its own ownership evidence';$checks.Add('The game folder cannot serve as its own ownership evidence')
. (Join-Path $root 'tools/asset-index.ps1');Initialize-AoAssetIndex
$receiptHash=Hash $receiptPath;$verified=[AoVk.AssetIndexV1]::Load($client,$receiptHash)
$large=@{};$large[$stable]=$manifest.assets[$stable]
foreach($i in 900000..963999){$large["randy-vk/packs/ao-cyber-world/1010004_${i}_d.png"]=$manifest.assets[$stable]}
$timer=[Diagnostics.Stopwatch]::StartNew()
Save-AoAssetIndex $client $receiptHash ([pscustomobject]$large) $verified
$seconds=$timer.Elapsed.TotalSeconds;$indexed=[AoVk.AssetIndexV1]::Load($client,$receiptHash)
Assert ($indexed.Count -eq 1 -and $indexed.ContainsKey($stable)) 'Large receipt invented verification for nonexistent assets'
Assert ($seconds -lt 30) 'Full-sized receipt index processing is excessively slow'
$checks.Add("Full HD-sized receipt index saves in $([Math]::Round($seconds,2)) seconds and retains only verified existing files")
Assert ((Hash (Join-Path $client 'randy-vk.ini')) -eq $ini) 'Preview updates changed personal settings'
@{result='passed';checks=@($checks.ToArray());retailClientsChanged=$false;settingsPreserved=$true}|ConvertTo-Json -Depth 6|Set-Content (Join-Path $Output 'RESULTS.json')
Write-Output "PASS: $($checks.Count) preview-to-release checks; personal settings preserved."
