"""Build local Lite and Source Full HD bootstraps from the verified r83 packages."""

import argparse
import gzip
import hashlib
import json
import re
import shutil
import zipfile
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
TOOLS = ('install-live.ps1', 'setup-safety.ps1', 'asset-index.ps1', 'material-parts.ps1',
         'material-download.ps1', 'material-cache.ps1', 'setup-progress.ps1')


def sha(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def prepare(original, target, build, sources, revision, tag):
    with zipfile.ZipFile(original) as incoming:
        names = {item.filename.split('/', 1)[1]: item for item in incoming.infolist() if not item.is_dir()}
        root = names['manifest.json'].filename.split('/')[0]
        manifest = json.loads(incoming.read(names['manifest.json']).decode('utf-8-sig'))
        lite = manifest['edition'] == 'lite'
        skip = {name for name in manifest['assets'] if name.endswith('.rvkm') or name.startswith('randy-vk/cache/materials/')}
        skip.update(name for name in names if name.startswith('randy-vk/cache/materials/'))
        manifest['assets'] = {name: value for name, value in manifest['assets'].items() if name not in skip}
        manifest.pop('preparedMaterials', None)
        manifest.pop('materialSourceVersion', None)
        manifest['localMaterialCache'] = True
        manifest.pop('privateTest', None)
        manifest['candidateRevision'] = revision
        manifest['build'] = 'Rubi-Ka Horizon ' + tag.removeprefix('v')
        replacements = {file: ROOT / 'tools' / file for file in TOOLS}
        replacements.update({file: build / file for file in ('ao-vk.dll', 'ao-vk-cache-warm.exe')})
        previous = dict(manifest['addon'])
        if previous not in manifest['previousAddons']:
            manifest['previousAddons'].append(previous)
        manifest['addon']['ao-vk.dll'] = sha(build / 'ao-vk.dll')
        manifest['cacheWarmup']['sha256'] = sha(build / 'ao-vk-cache-warm.exe')
        manifest['cacheWarmup']['reuseFormat'] = 1
        if not lite:
            manifest.update(sources)
            actual = set(manifest['assets']) - names.keys()
            delivered = {asset for part in sources['materialParts'] for asset in part['files']}
            if actual != delivered:
                raise ValueError(f'Manifest/archive artwork mismatch: {len(actual - delivered)} missing and {len(delivered - actual)} unexpected')
        source_bytes = 0 if lite else sum(part['unpackedBytes'] for part in sources['materialParts'])
        manifest['installBytes'] = source_bytes + sum(names[name].file_size for name in manifest['assets'] if name in names) + (build / 'ao-vk.dll').stat().st_size + names['ddraw.dll'].file_size
        with zipfile.ZipFile(target, 'x', compression=zipfile.ZIP_DEFLATED, compresslevel=4) as out:
            for relative, old_entry in names.items():
                if relative in skip or relative == 'manifest.json' or relative in replacements:
                    continue
                with incoming.open(old_entry) as source, out.open(old_entry.filename, 'w') as destination:
                    shutil.copyfileobj(source, destination, 1024 * 1024)
            for name, file in replacements.items():
                out.write(file, root + '/' + name)
            out.writestr(root + '/manifest.json', json.dumps(manifest, separators=(',', ':'), ensure_ascii=False))
    print(f'{target.name}: {target.stat().st_size:,} bytes; install estimate {manifest["installBytes"]:,}', flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for argument in ('base-full', 'base-lite', 'renderer', 'materials', 'output'):
        parser.add_argument('--' + argument, type=Path, required=True)
    parser.add_argument('--release-tag', required=True)
    parser.add_argument('--revision', type=int, required=True)
    args = parser.parse_args()
    if not re.fullmatch(r'v\d+\.\d+\.\d+(?:\.\d+)?(?:-preview\.\d+)?', args.release_tag) or args.revision <= 0:
        raise ValueError('Invalid release tag or engine revision.')
    sources = json.loads(args.materials.read_text())
    sources['materialDownload']['tag'] = args.release_tag
    sources['materialDownload']['baseUrl'] = f'https://github.com/Vitecval/ao-vk-live/releases/download/{args.release_tag}/'
    args.output.mkdir(parents=True, exist_ok=False)
    assets = ROOT / 'apps/horizon/Assets'
    pin = json.loads((assets / 'engine.json').read_text(encoding='utf-8-sig'))
    full = args.output / args.base_full.name
    lite = args.output / args.base_lite.name
    prepare(args.base_full, full, args.renderer, sources, args.revision, args.release_tag)
    prepare(args.base_lite, lite, args.renderer, sources, args.revision, args.release_tag)
    for old_key in ('privateTest', 'sourceCommit', 'rendererSourceManifestSha256'):
        pin.pop(old_key, None)
    pin.update(revision=args.revision, version=args.release_tag.removeprefix('v'), fullSetupBytes=full.stat().st_size,
               fullSetupSha256=sha(full), rendererSha256=sha(args.renderer / 'ao-vk.dll'),
               cacheWarmSha256=sha(args.renderer / 'ao-vk-cache-warm.exe'))
    (assets / 'engine.json').write_text(json.dumps(pin, indent=2) + '\n')
    bundled = ROOT / f'build/preview24/release-r{args.revision}'
    bundled.mkdir(parents=True, exist_ok=True)
    # Same workspace/volume: keep one verified copy of the bootstrap.
    (bundled / full.name).hardlink_to(full)
    for package in (full, lite):
        with zipfile.ZipFile(package) as archive:
            entry, = [n for n in archive.namelist() if n.count('/') == 1 and n.endswith('/manifest.json')]
            destination = bundled / package.stem / 'manifest.json'
            destination.parent.mkdir(parents=True, exist_ok=True)
            destination.write_bytes(archive.read(entry))
    roles = json.loads((assets / 'graphics-versions.json').read_text(encoding='utf-8-sig'))
    roles[pin['rendererSha256']] = f'r{args.revision} (Horizon {args.release_tag.removeprefix("v")})'
    (assets / 'graphics-versions.json').write_text(json.dumps(roles, indent=2) + '\n')


if __name__ == '__main__':
    main()
