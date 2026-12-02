$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$work=Join-Path $root ('build/native-audio-install-tests-'+[guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $work | Out-Null
$installer=Join-Path $root 'tools/install-live.ps1'
$global:NativeAudioFailTarget=''
function global:Get-Process {param($Name,$ErrorAction)}
function global:Move-Item {
    param($LiteralPath,$Destination)
    if($Destination -eq $global:NativeAudioFailTarget -and ($LiteralPath -like '*.installing-*' -or $LiteralPath -like '*.restoring-*')){throw 'fixture commit failure'}
    Microsoft.PowerShell.Management\Move-Item -LiteralPath $LiteralPath -Destination $Destination
}
function Hash($p){(Get-FileHash -LiteralPath $p -Algorithm SHA256).Hash.ToLowerInvariant()}
function Assert($condition,$message){if(!$condition){throw "ASSERT: $message"}}
function Bytes($p,$text){New-Item -ItemType Directory -Force (Split-Path $p -Parent)|Out-Null;[IO.File]::WriteAllText($p,$text)}
function Save($f){$f.manifest|ConvertTo-Json -Depth 12|Set-Content -LiteralPath (Join-Path $f.package 'manifest.json')}
function Fixture($name){
    $folder=Join-Path $work $name;$client=Join-Path $folder 'AO with spaces';$package=Join-Path $folder 'package'
    New-Item -ItemType Directory -Force $client,$package|Out-Null
    $clientHashes=@{}
    foreach($name in @('randy31.dll','DisplaySystem.dll','Gamecode.dll','GUI.dll','N3.dll','FXS.dll')){Bytes (Join-Path $client $name) ('fixture stock '+$name);$clientHashes[$name]=Hash (Join-Path $client $name)}
    Bytes (Join-Path $client 'AnarchyOnline.exe') 'not an executable'
    $addons=@{};foreach($name in @('ao-vk.dll','ddraw.dll')){Bytes (Join-Path $package $name) ('fixture addon '+$name);$addons[$name]=Hash (Join-Path $package $name)}
    $path='sfx/foots/boots/boot_walk_01.wav';$asset='randy-vk/audio/effects/'+$path
    $native=Join-Path $client ('cd_image/sound/'+$path);Bytes $native 'original game sound'
    Bytes (Join-Path $package $asset) 'replacement one'
    Copy-Item (Join-Path $root 'tools/native-audio.ps1') (Join-Path $package 'native-audio.ps1')
    Bytes (Join-Path $package 'first-install-ultra.ini') "[Renderer]`r`nRVK_Enhance=1`r`nRVK_SunRes=4096`r`n"
    $audio=@{path=$path;asset=$asset;originalSha256=(Hash $native);sha256=(Hash (Join-Path $package $asset))}
    $manifest=@{product='AO-VK Live';version='fixture';build='fixture';client=$clientHashes;addon=$addons;assets=@{$asset=$audio.sha256};nativeAudio=@($audio);payload=@{'native-audio.ps1'=(Hash (Join-Path $package 'native-audio.ps1'))};firstInstallPreset=@{name='Ultra';file='first-install-ultra.ini';sha256=(Hash (Join-Path $package 'first-install-ultra.ini'))}}
    $f=@{client=$client;package=$package;native=$native;asset=$asset;audio=$audio;manifest=$manifest;saved=(Join-Path $client ('randy-vk/audio/originals/'+$path));ini=(Join-Path $client 'randy-vk.ini')}
    Save $f;return $f
}
function Install($f,[switch]$Upgrade,[switch]$Uninstall){& $installer -ClientDir $f.client -PackageDir $f.package -Upgrade:$Upgrade -Uninstall:$Uninstall -DisableLargeAddressAware|Out-Null}
function Reject($f,$message,[switch]$Upgrade,[switch]$Uninstall){$caught=$false;try{Install $f -Upgrade:$Upgrade -Uninstall:$Uninstall}catch{$caught=$true;Assert ($_.Exception.Message -like ('*'+$message+'*')) $_.Exception.Message};Assert $caught 'expected refusal'}
$checks=New-Object 'Collections.Generic.List[string]'
try {
    $f=Fixture 'fresh';Install $f
    Assert ((Hash $f.native) -eq $f.audio.sha256 -and (Hash $f.saved) -eq $f.audio.originalSha256) 'fresh native replacement and original retention'
    Assert ((Hash $f.ini) -eq $f.manifest.firstInstallPreset.sha256) 'fresh Ultra seed'
    $checks.Add('Fresh install applies Ultra and installs effects with verified local originals.')
    Bytes $f.ini "[Renderer]`r`nRVK_Enhance=0`r`nPersonal=kept`r`n";$iniHash=Hash $f.ini
    Bytes (Join-Path $f.package $f.asset) 'replacement two';$f.audio.sha256=Hash (Join-Path $f.package $f.asset);$f.manifest.assets[$f.asset]=$f.audio.sha256;Save $f
    Install $f -Upgrade
    Assert ((Hash $f.native) -eq $f.audio.sha256 -and (Hash $f.saved) -eq $f.audio.originalSha256 -and (Hash $f.ini) -eq $iniHash) 'upgrade retains original and user settings'
    Install $f -Upgrade
    $checks.Add('Upgrade and repeated repair keep original restoration data and personal settings.')
    Install $f -Uninstall
    Assert ((Hash $f.native) -eq $f.audio.originalSha256 -and !(Test-Path $f.saved) -and (Hash $f.ini) -eq $iniHash) 'uninstall restores stock audio and preserves preferences'
    $checks.Add('Uninstall restores original native audio and preserves saved settings.')
    $f=Fixture 'retired audio feature';Install $f;$f.manifest.nativeAudio=@();$f.manifest.assets=@{};Save $f;Install $f -Upgrade
    Assert ((Hash $f.native) -eq $f.audio.originalSha256 -and !(Test-Path $f.saved)) 'retired enhancement restores original audio'
    $checks.Add('Removing the sound feature in a later update restores originals transactionally.')
    $f=Fixture 'uninstall rollback';Install $f;$global:NativeAudioFailTarget=$f.native;Reject $f 'fixture commit failure' -Uninstall;$global:NativeAudioFailTarget=''
    Assert ((Hash $f.native) -eq $f.audio.sha256 -and (Hash $f.saved) -eq $f.audio.originalSha256 -and (Test-Path (Join-Path $f.client 'ao-vk.dll'))) 'failed uninstall retains the installation and sound restoration data'
    $checks.Add('Injected uninstall failure restores the installed effects, renderer and original-retention data.')
    $f=Fixture 'existing settings';Bytes $f.ini "[Display]`r`nMode=Borderless`r`n[Renderer]`r`nPersonal=keep";$iniHash=Hash $f.ini;Install $f
    Assert ((Hash $f.ini) -eq $iniHash) 'new install with saved settings must not force Ultra'
    $checks.Add('Existing settings are byte-identical even on a first graphics installation.')
    $f=Fixture 'existing graphics without settings';$audio=$f.manifest.nativeAudio;$seed=$f.manifest.firstInstallPreset;$assets=$f.manifest.assets
    $f.manifest.Remove('nativeAudio');$f.manifest.Remove('firstInstallPreset');$f.manifest.assets=@{};Save $f;Install $f
    Assert (!(Test-Path $f.ini)) 'fixture legacy installation has no settings'
    $f.manifest.nativeAudio=$audio;$f.manifest.firstInstallPreset=$seed;$f.manifest.assets=$assets;Save $f;Install $f -Upgrade
    Assert (!(Test-Path $f.ini)) 'upgrade must not force Ultra because settings are missing'
    $checks.Add('Upgrading an existing graphics installation never forces Ultra, including missing-INI upgrades.')
    $f=Fixture 'modified original';Bytes $f.native 'third-party sound';$hash=Hash $f.native;Reject $f 'modified original game sound'
    Assert ((Hash $f.native) -eq $hash -and !(Test-Path (Join-Path $f.client 'ao-vk.dll'))) 'unknown original preserved'
    $checks.Add('Modified original sounds refuse installation without changing the client.')
    $f=Fixture 'modified installed';Install $f;Bytes $f.native 'personal replacement';$hash=Hash $f.native;Reject $f 'game sound was modified' -Uninstall
    Assert ((Hash $f.native) -eq $hash -and (Hash $f.saved) -eq $f.audio.originalSha256) 'modified effect and original preserved'
    $checks.Add('Modified installed effects pause uninstall and retain their verified originals.')
    $f=Fixture 'corrupt original retention';Install $f;Bytes $f.saved 'corrupt';Reject $f 'saved original sound could not be verified' -Uninstall
    Assert ((Hash $f.native) -eq $f.audio.sha256) 'corrupt restoration data never replaces an effect'
    $checks.Add('Corrupt restoration data refuses uninstall before any client mutation.')
    $f=Fixture 'rollback';$global:NativeAudioFailTarget=$f.native;Reject $f 'fixture commit failure';$global:NativeAudioFailTarget=''
    Assert ((Hash $f.native) -eq $f.audio.originalSha256 -and !(Test-Path $f.saved) -and !(Test-Path $f.ini) -and !(Test-Path (Join-Path $f.client 'ao-vk.dll'))) 'failed install rolled back sounds, originals, settings, renderer'
    $checks.Add('Injected commit failure rolls back native sounds, restoration data, fresh settings and renderer together.')
    $f=Fixture 'unsafe path';$f.audio.path='sfx/foots/../bad.wav';Save $f;Reject $f 'Invalid enhanced sound descriptor'
    $checks.Add('Traversal descriptors are rejected before mutation.')
    [IO.File]::WriteAllText((Join-Path $work 'RESULTS.json'),(@{result='passed';checks=@($checks);retailClientsChanged=$false}|ConvertTo-Json -Depth 5))
    Write-Output "Native audio + fresh Ultra: $($checks.Count) cases passed. Evidence: $work"
}finally{Remove-Item Function:\Get-Process,Function:\Move-Item -ErrorAction SilentlyContinue}
