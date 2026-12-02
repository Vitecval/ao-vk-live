# Native sound replacements retain verified local originals for uninstall.
# No original game audio is distributed in the package.
function Test-AoNativeSoundPath([string]$Path) {
    if($Path.Length -gt 240 -or $Path -cnotmatch '^sfx/(env|foots|spells|weapons)/[A-Za-z0-9_./-]+\.wav$'){return $false}
    foreach($part in $Path.Split('/')){if($part -in @('','.', '..')){return $false}}
    return $true
}
function Get-AoNativeAudioPlan([string]$Client,[string]$Package,$Manifest,$Receipt,[bool]$Uninstall) {
    $old=@{};$new=@{};$records=@();$changes=@()
    foreach($item in @($Receipt.nativeAudio)){
        if(!$item){continue}
        $path=[string]$item.path
        if(!(Test-AoNativeSoundPath $path) -or $old.ContainsKey($path) -or
           $item.savedOriginal -cne ('randy-vk/audio/originals/'+$path) -or
           $item.originalSha256 -cnotmatch '^[a-f0-9]{64}$' -or $item.sha256 -cnotmatch '^[a-f0-9]{64}$'){
            throw 'Invalid original-sound restoration record. Existing files were preserved.'
        }
        $old[$path]=$item
    }
    if(!$Uninstall){foreach($item in @($Manifest.nativeAudio)){
        if(!$item){continue}
        $path=[string]$item.path
        if(!(Test-AoNativeSoundPath $path) -or $new.ContainsKey($path) -or
           $item.asset -cne ('randy-vk/audio/effects/'+$path) -or
           $item.originalSha256 -cnotmatch '^[a-f0-9]{64}$' -or $item.sha256 -cnotmatch '^[a-f0-9]{64}$' -or
           [string]$Manifest.assets.($item.asset) -cne [string]$item.sha256){throw 'Invalid enhanced sound descriptor.'}
        $new[$path]=$item
    }}
    if($old.Count -gt 2000 -or $new.Count -gt 2000){throw 'The enhanced sound inventory is too large.'}
    $paths=@(@($old.Keys)+@($new.Keys)|Sort-Object -Unique)
    foreach($path in $paths){
        $previous=$old[$path];$next=$new[$path]
        $target=Join-Path $Client ('cd_image/sound/'+$path)
        $savedRelative='randy-vk/audio/originals/'+$path
        $saved=Join-Path $Client $savedRelative
        $observed=Get-AoSetupHash $target
        if($previous){
            if((Get-AoSetupHash $saved) -cne $previous.originalSha256){throw "The saved original sound could not be verified: $path. Existing files were preserved."}
            if($observed -cne $previous.sha256 -and $observed -cne $previous.originalSha256){throw "A game sound was modified: $path. Existing files were preserved."}
            if($next -and $next.originalSha256 -cne $previous.originalSha256){throw 'The enhanced sound update refers to a different original.'}
            $original=[IO.File]::ReadAllBytes($saved);$originalHash=[string]$previous.originalSha256
        }else{
            if(!$next -or $observed -cne $next.originalSha256){throw "Unsupported or modified original game sound: $path. Existing files were preserved."}
            $original=[IO.File]::ReadAllBytes($target);$originalHash=[string]$next.originalSha256
            if(Test-Path -LiteralPath $saved){throw "An unrecognized saved sound already exists: $path. Existing files were preserved."}
        }
        if($next){
            $source=Join-Path $Package $next.asset
            if((Get-AoSetupHash $source) -cne $next.sha256){throw "Enhanced sound package integrity failed: $path"}
            $records+=[pscustomobject]@{path=$path;savedOriginal=$savedRelative;originalSha256=$originalHash;sha256=[string]$next.sha256}
            # Restore data and native effects participate in the SAME transaction
            # as the renderer and receipt, including interrupted-install recovery.
            $changes+=@{target=$saved;relative=$savedRelative;hash=$originalHash;oldHash=$(if($previous){$originalHash});special=$true;bytes=$original}
            $changes+=@{target=$target;relative=('cd_image/sound/'+$path);hash=[string]$next.sha256;oldHash=$observed;special=$true;bytes=[IO.File]::ReadAllBytes($source)}
        }else{
            $changes+=@{target=$target;relative=('cd_image/sound/'+$path);hash=$originalHash;oldHash=$observed;special=$true;restore=$true;bytes=$original}
            $changes+=@{target=$saved;relative=$savedRelative;hash=$null;oldHash=$originalHash;special=$true;retire=$true}
        }
    }
    return @{records=@($records);changes=@($changes)}
}
