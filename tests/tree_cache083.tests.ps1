param([Parameter(Mandatory=$true)][string]$Fixture)
$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot '../tools/setup-safety.ps1')
. (Join-Path $PSScriptRoot '../tools/material-cache.ps1')
$manifest=Get-Content -LiteralPath (Join-Path $Fixture 'manifest.json') -Raw | ConvertFrom-Json
$cache=Join-Path $Fixture 'randy-vk/cache/materials'
$catalog=Join-Path $cache 'tree-recipes.tsv'
$bindings=Join-Path $cache 'bindings.tsv'
Write-AoMaterialBindings $catalog $bindings $Fixture @{} $manifest $null
$expected=[IO.File]::ReadAllText($bindings)
$lines=[IO.File]::ReadAllLines($catalog)
$primary=Join-Path $cache 'recipes.tsv'
[IO.File]::WriteAllLines($primary,@($lines[0],$lines[1]))
[IO.File]::WriteAllLines($catalog,@($lines[0])+$lines[2..($lines.Count-1)])
$manifest | Add-Member preparedMaterials ([pscustomobject]@{additionalCatalogs=@('randy-vk/cache/materials/tree-recipes.tsv')})
Write-AoMaterialBindings $primary $bindings $Fixture @{} $manifest $null
if([IO.File]::ReadAllText($bindings) -cne $expected){throw 'Primary and additional catalogues produced different bindings.'}
[IO.File]::WriteAllLines($catalog,$lines)
foreach($path in @('randy-vk/packs/ao-trees-083-preview/trunks/9aa0c7957278a98e.rvt','randy-vk/packs/ao-trees-083-preview/tree-library.bin','randy-vk/cache/materials/tree-recipes.tsv')) {
 if(!(Test-AoSetupAssetPath $path $manifest)){throw "Rejected tree path: $path"}
}
foreach($path in @('randy-vk/packs/ao-trees-083-preview/../evil.rvt','randy-vk/packs/ao-trees-083-preview/trunks/not-a-hash.rvt','randy-vk/packs/ao-trees-083-preview/run.exe')) {
 if(Test-AoSetupAssetPath $path $manifest){throw "Accepted invalid tree path: $path"}
}
'PASS: primary and additional portable catalogues, identical bindings, and restricted tree asset paths'
