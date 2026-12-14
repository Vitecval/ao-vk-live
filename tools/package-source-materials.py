"""Repack verified Full HD artwork as source PNG companions, without prepared caches."""

import argparse
import hashlib
import json
import re
import zipfile
from pathlib import Path


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--bootstrap', type=Path, required=True)
    parser.add_argument('--archives', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--tag', required=True)
    args = parser.parse_args()
    if not re.fullmatch(r'v\d+\.\d+\.\d+(?:\.\d+)?(?:-preview\.\d+)?', args.tag):
        raise ValueError('Supply the matching distribution tag.')

    with zipfile.ZipFile(args.bootstrap) as archive:
        name, = [n for n in archive.namelist() if n.count('/') == 1 and n.endswith('/manifest.json')]
        base = json.loads(archive.read(name).decode('utf-8-sig'))
    if base['edition'] != 'full':
        raise ValueError('Supply a Full HD bootstrap.')

    parts, seen = [], set()
    args.output.mkdir(parents=True, exist_ok=False)
    for original in base['materialParts']:
        expected = [name for name in original['files'] if name.endswith('.png')]
        for name in original['files']:
            if not name.endswith(('.png', '.rvkm')):
                raise ValueError(f'Unexpected material format: {name}')
        if not expected:
            continue
        source = args.archives / original['name']
        if source.stat().st_size != original['bytes'] or digest(source) != original['sha256']:
            raise ValueError(f'Companion archive integrity check failed: {source}')
        item = args.output / f'horizon-source-textures-{len(parts) + 1:03}.zip'
        unpacked = 0
        print(f'Writing {item.name} from {source.name} ({len(expected):,} textures)', flush=True)
        with zipfile.ZipFile(source) as old, zipfile.ZipFile(item, 'x', compression=zipfile.ZIP_STORED) as new:
            for name in expected:
                if name in seen or not re.fullmatch(r'randy-vk/packs/ao-(?:modern-icc|icc-enhanced-original|cyber-icc|cyber-characters|cyber-world|penumbra-078|reworked-characters)/[A-Za-z0-9_-]+\.png', name):
                    raise ValueError(f'Duplicate or unexpected source texture: {name}')
                seen.add(name)
                check = hashlib.sha256()
                with old.open(name) as texture, new.open(name, 'w') as destination:
                    while chunk := texture.read(1024 * 1024):
                        destination.write(chunk)
                        check.update(chunk)
                        unpacked += len(chunk)
                if check.hexdigest() != base['assets'][name]:
                    raise ValueError(f'Source texture integrity check failed: {name}')
        parts.append(dict(name=item.name, sha256=digest(item), bytes=item.stat().st_size,
                          unpackedBytes=unpacked, files=expected))

    descriptor = dict(materialDelivery='source-png-v1', localMaterialCache=True, materialParts=parts,
                      materialDownload=dict(repository='Vitecval/ao-vk-live', tag=args.tag,
                                            baseUrl=f'https://github.com/Vitecval/ao-vk-live/releases/download/{args.tag}/'))
    (args.output / 'source-materials.json').write_text(json.dumps(descriptor, indent=2) + '\n', encoding='utf-8')
    total = sum(part['bytes'] for part in parts)
    print(f'{len(parts)} archives, {len(seen):,} verified PNG files, {total:,} download bytes', flush=True)


if __name__ == '__main__':
    main()
