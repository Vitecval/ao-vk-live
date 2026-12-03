# Bind portable payloads to the source timestamps in the install transaction.
function Write-AoMaterialBindings([string]$Catalog, [string]$Output, [string]$Client, $Sources, $Manifest, [scriptblock]$ProgressCallback) {
    if ((Get-Item -LiteralPath $Catalog).Length -gt 16MB) { throw 'Prepared-material catalogue is too large.' }
    $lines = [IO.File]::ReadAllLines($Catalog)
    $additional = @()
    if ($Manifest.PSObject.Properties['preparedMaterials'] -and $Manifest.preparedMaterials.PSObject.Properties['additionalCatalogs']) {
        $additional = @($Manifest.preparedMaterials.additionalCatalogs | Where-Object {$_})
    }
    foreach($relative in $additional) {
        if($relative -cne 'randy-vk/cache/materials/tree-recipes.tsv' -or !$Manifest.assets.$relative){throw 'Invalid additional prepared-material catalogue.'}
        $extraPath=if($Sources.ContainsKey($relative)){$Sources[$relative]}else{Join-Path $Client $relative}
        Assert-AoSetupPath $extraPath
        if((Get-Item -LiteralPath $extraPath).Length -gt 16MB){throw 'Additional prepared-material catalogue is too large.'}
        $extra=[IO.File]::ReadAllLines($extraPath)
        if($extra.Count -lt 2 -or $extra[0] -cne 'RVK-RECIPES-1'){throw 'Invalid additional prepared-material catalogue.'}
        $lines += $extra[1..($extra.Count-1)]
    }
    if ($lines.Count -lt 2 -or $lines.Count -gt 30001 -or $lines[0] -cne 'RVK-RECIPES-1') { throw 'Invalid prepared-material catalogue.' }
    $stamps = @{}
    $pinned = @{}
    foreach ($entry in $Manifest.assets.PSObject.Properties) { $pinned[$entry.Name] = [string]$entry.Value }
    $writer = New-Object IO.StreamWriter($Output, $false, (New-Object Text.UTF8Encoding($false)))
    $writer.NewLine = "`n"
    try {
        $writer.WriteLine('RVK-BINDINGS-1')
        $bound=0
        foreach ($line in $lines[1..($lines.Count-1)]) {
            if ($ProgressCallback -and $bound % 128 -eq 0) { & $ProgressCallback "Connecting prepared textures to this installation: $bound / $($lines.Count-1)" ([int](100.0*$bound/($lines.Count-1))) }; $bound++
            $fields = $line.Split([char]9)
            if ($fields.Count -ne 11 -or $fields[0] -cnotmatch '^[a-f0-9]{16}$') { throw 'Invalid prepared-material recipe.' }
            $cache = 'randy-vk/cache/materials/' + $fields[0] + '.rvkm'
            if (!$pinned[$cache]) { throw 'A prepared recipe has no pinned payload.' }
            $writer.Write($fields[0])
            foreach ($relative in $fields[1..10]) {
                if (!$relative) { $writer.Write("`t`t0`t0"); continue }
                if ($relative -cnotmatch '^randy-vk/packs/ao-((modern|cyber)-icc|icc-enhanced-original|cyber-characters|cyber-world|penumbra-078|reworked-characters|trees-083-preview)/[A-Za-z0-9_-]+\.png$' -or !$pinned[$relative]) { throw 'Invalid prepared source path.' }
                if (!$stamps.ContainsKey($relative)) {
                    $source = if ($Sources.ContainsKey($relative)) { $Sources[$relative] } else { Join-Path $Client $relative }
                    Assert-AoSetupPath $source
                    $item = Get-Item -LiteralPath $source -Force
                    if ($item.PSIsContainer) { throw 'Prepared source is a folder.' }
                    $stamps[$relative] = "`t" + $relative + "`t" + $item.Length.ToString([Globalization.CultureInfo]::InvariantCulture) + "`t" + $item.LastWriteTimeUtc.ToFileTimeUtc().ToString([Globalization.CultureInfo]::InvariantCulture)
                }
                $writer.Write($stamps[$relative])
            }
            $writer.WriteLine()
        }
    } finally { $writer.Dispose() }
}
