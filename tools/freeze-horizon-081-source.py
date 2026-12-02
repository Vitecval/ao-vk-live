"""Freeze release source, retaining the already-published artwork metadata."""
from pathlib import Path
import hashlib,json,subprocess
ROOT=Path(__file__).resolve().parents[1]
WORK=ROOT/'build/horizon-081'
REPO=WORK/'publish-source'
SNAPSHOT=WORK/'engine-source-ready'
MANIFEST=WORK/'ENGINE-SOURCE-FILES.json'

def sha(p):
    with p.open('rb') as f:return hashlib.file_digest(f,'sha256').hexdigest()

def main():
    # This checkout was created for this release; verify its current contents
    # against our earlier copy before advancing it. Preserve all user workspace
    # source and unfinished/private artwork metadata in place.
    previous=WORK/'engine-source-publish'
    for p in previous.rglob('*'):
        if p.is_file() and sha(p)!=sha(REPO/p.relative_to(previous)):
            raise RuntimeError('Publishing checkout changed outside the owned source staging step')
    excluded=['tools/character-rework.py','material-packs/ao-reworked-characters/worklist.json']
    command=['python',str(ROOT/'tools/prepare-release-source.py'),'--manifest',str(MANIFEST),'--export',str(SNAPSHOT)]
    for name in excluded:command+=['--exclude-prefix',name]
    subprocess.run(command,check=True,stdout=subprocess.DEVNULL)
    baseline=['material-packs/ao-penumbra-078/README.md','material-packs/ao-penumbra-078/manifest.json','material-packs/ao-penumbra-078/prompts.json','material-packs/ao-reworked-characters/README.md','material-packs/ao-reworked-characters/manifest.json']
    inventory=json.loads(MANIFEST.read_text(encoding='utf-8-sig'))
    for name in baseline:
        body=subprocess.check_output(['git','-C',str(REPO),'show','v0.8.0:'+name])
        (SNAPSHOT/name).write_bytes(body)
        row=next(x for x in inventory['files'] if x['path']==name);row['sha256']=sha(SNAPSHOT/name);row['bytes']=len(body)
    inventory['bytes']=sum(x['bytes'] for x in inventory['files'])
    inventory['publishedArtworkMetadataRetainedFrom']='v0.8.0'
    MANIFEST.write_text(json.dumps(inventory,indent=2),encoding='utf-8')
    for row in inventory['files']:
        source=SNAPSHOT/row['path'];target=REPO/row['path']
        if sha(source)!=row['sha256']:raise RuntimeError('Frozen source hash mismatch')
        target.parent.mkdir(parents=True,exist_ok=True);target.write_bytes(source.read_bytes())
    for name in excluded:
        target=REPO/name
        if target.exists():target.unlink() # only our verified, untracked source-stage copies
    print(json.dumps(dict(sourceFiles=len(inventory['files']),sourceBytes=inventory['bytes'],publishedArtworkMetadataPreserved=len(baseline),workspaceArtworkChanged=False)))

if __name__=='__main__':main()
