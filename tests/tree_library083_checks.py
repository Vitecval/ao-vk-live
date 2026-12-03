"""Audit complete tree coverage, original roots, colour references and LOD files."""
import hashlib,json,struct
from pathlib import Path
import numpy as np

ROOT=Path(__file__).resolve().parents[1]
work=ROOT/'build/horizon-083/forest'
pack=work/'payload/randy-vk/packs/ao-trees-083-preview'
library=json.loads((work/'TREE-LIBRARY.json').read_text())
sources=json.loads((work/'TREE-LIBRARY-SOURCES.json').read_text())
assert not sources['errors'] and not library['sourceErrors']
assert {int(m['identity'].split(':')[1]) for m in sources['models']}=={m['id'] for m in library['models']}
parts={p['source_geometry_hash']:p for m in sources['models'] for p in m['parts']}
index=(pack/'tree-library.bin').read_bytes();assert index[:8]==b'RVT083I1'
count=struct.unpack_from('<I',index,8)[0];assert len(index)==12+24*count
entries=[struct.unpack_from('<QIIII',index,12+24*i) for i in range(count)]
assert sum(e[3]==0 for e in entries)==len(library['assets'])
assert sum(e[3]==1 for e in entries)==len(library['canopyGeometries'])
checks=0;total_bytes=0;branch_models=set()
for asset in library['assets']:
    p=parts[asset['geometry']];source=np.load(work/'tree-library-originals'/p['file'])['local_vertices'];blob=(pack/asset['file']).read_bytes()
    assert blob[:8]==b'RVT083W2' and hashlib.sha256(blob).hexdigest()==asset['sha256'];off=8;counts=[]
    for level in range(3):
        nv,ni=struct.unpack_from('<II',blob,off);off+=8
        assert 0<nv<65536 and 3<=ni<=48000 and ni%3==0
        vertices=np.frombuffer(blob,'<f4',nv*9,off).reshape(-1,9);off+=nv*36
        indices=np.frombuffer(blob,'<u2',ni,off);off+=ni*2
        assert indices.max()<nv and np.isfinite(vertices[:,[0,1,2,3,4,5,7,8]]).all()
        assert np.all(abs(np.linalg.norm(vertices[:,3:6],axis=1)-1)<.01)
        refs=vertices.view('<u4')[:,6];assert refs.max()<len(source)
        if asset['geometry']!='cc6369a9b33cf527':
            # Every original wood/root position is still present at every LOD.
            assert nv>=len(source) and np.array_equal(vertices[:len(source),:3],source[:,:3])
        counts.append(ni//3);checks+=7
    assert off==len(blob) and counts==asset['triangles'] and counts[0]>=counts[1]>=counts[2]
    assert all(e[4]==len(source) for e in entries if e[0]==int(asset['geometry'],16) and e[3]==0)
    if asset['extendedBranches']:branch_models.update(asset['models'])
    total_bytes+=len(blob);checks+=3
no_wood=[m for m in library['models'] if not m['wood']]
assert {m['id'] for m in no_wood}=={206494,206495}
assert all(m['canopies'] for m in no_wood) # half-unit billboard plant clusters
report=dict(result='passed',checks=checks,treeModels=len(library['models']),modelsWithOriginal3DWood=len(library['models'])-len(no_wood),
    enhancedWoodGeometries=len(library['assets']),canopyGeometries=len(library['canopyGeometries']),
    modelsWithCanopyContainedBranchExtensions=len(branch_models),rootPositionsPreservedInEveryGenericLOD=True,
    approvedOakRootFootprintCheckedSeparately=True,assetBytes=total_bytes,sourceErrors=0,
    nameOnlyObsoleteResources=len(sources.get('absentArchiveNames',[])),excludedNonTreeProps=len(sources['excludedProps']),
    originalReferenceMeshesRemainInBuild=True,retailPlaytest=False)
(work/'TREE-LIBRARY-CHECKS.json').write_text(json.dumps(report,indent=2)+'\n');print(json.dumps(report,indent=2))
