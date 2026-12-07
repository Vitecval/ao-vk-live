"""Compare identical 36-cliff native benchmark runs before and after optimization."""
from pathlib import Path
import argparse,hashlib,json,re
p=argparse.ArgumentParser(description=__doc__);p.add_argument('--work',type=Path,required=True);p.add_argument('--build',type=Path,required=True)
a=p.parse_args();work=a.work.resolve();build=a.build.resolve()
def result(name):
    folder=work/name;log=(folder/'run.log').read_text(errors='replace');dump=(folder/'frame.txt').read_text(errors='replace')
    gpu=float(re.search(r'gpu ms:.*?\| total ([\d.]+)',log).group(1))
    frame=float(re.search(r'cpu ms \(frame recording\): render thread frame ([\d.]+)',log).group(1))
    triangles=[int(n) for n in re.findall(r'^# Fractured rock:.*?triangles (\d+);',dump,re.M)]
    assert len(triangles)>=20,'The benchmark must exercise many visible enhanced cliff pieces'
    assert not re.search(r'VUID-|Validation Error|VK_ERROR|device lost',log,re.I)
    return dict(gpuMs=gpu,frameMs=frame,cliffDraws=len(triangles),submittedTriangles=sum(triangles),maximumMeshTriangles=max(triangles)),log,dump
before,_,_=result('baseline-stress');after,log,dump=result('optimized-stress')
assert after['gpuMs']<before['gpuMs']*.6,(before,after)
assert after['frameMs']<before['frameMs']*.6,(before,after)
assert after['maximumMeshTriangles']<=6000
assert 'static geometry kept on the GPU (arena)' in log
uploads=re.findall(r'^# Fractured rock uploads:.*new colours (\d+); builds this frame (\d+) \(([\d.]+) ms\)',dump,re.M)
assert len(uploads)==after['cliffDraws'] and all(int(colour)==0 and int(builds)==0 for colour,builds,_ in uploads),'Steady rocks must reuse snapshots without rebuilding'
report=dict(result='passed',rendererSha256=hashlib.sha256((build/'ao-vk.dll').read_bytes()).hexdigest(),baseline=before,optimized=after,
            gpuTimeReductionPercent=100*(1-after['gpuMs']/before['gpuMs']),steadyGeometryBuilds=0,steadySnapshotChanges=0,
            caveat='Controlled native cliff stress scene, not a live game FPS guarantee.')
(work/'PERFORMANCE.json').write_text(json.dumps(report,indent=2)+'\n');print(json.dumps(report,indent=2))
