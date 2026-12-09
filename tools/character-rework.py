"""Inventory, reference extraction and reviewed image export for Reworked artwork.

Generation uses the built-in image tool. This script never generates paintings.
Original game pixels stay in build/; only newly generated artwork is exported.
"""
import argparse
from collections import Counter
from datetime import datetime, timezone, timedelta
import hashlib
import io
import json
from pathlib import Path
import re
import shutil
import struct
from functools import lru_cache

import numpy as np
from PIL import Image, ImageFilter
from rdb_records import read_record_at

ROOT = Path(__file__).resolve().parents[1]
PACK = ROOT / 'material-packs/ao-reworked-characters'
WORK = ROOT / 'build/character-rework'
LIBRARY = ROOT / 'build/preview23/artwork-completion-r32/full-library'
META = WORK / 'references/modern-icc'
QUEUE = PACK / 'worklist.json'


def read(p):
    return json.loads(p.read_text(encoding='utf-8-sig'))


def write(p, value):
    p.parent.mkdir(parents=True, exist_ok=True)
    p.write_text(json.dumps(value, indent=2) + '\n', encoding='utf-8')


def sha(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()


@lru_cache(maxsize=1)
def database_metadata():
    return read(META / 'rdb-index.json'), read(META / 'rdb-format.json')


def record(key, database):
    kind, identity = map(int, key.split(':'))
    index, fmt = database_metadata()
    return read_record_at(database, index[key], kind, identity,
                          fmt['dataFileSize'], fmt['blockOffset'])


def inventory(database):
    if QUEUE.exists():
        raise RuntimeError('Keep the existing worklist and its production state')
    names, index = read(META / 'rdb-names.json'), read(META / 'rdb-index.json')
    dims = read(ROOT / 'material-packs/native-texture-dimensions.json')['sizes']
    catalog = read(ROOT / 'material-packs/ao-character-materials/catalog.json')
    skin = {f"{x['type']}:{x['id']}" for x in catalog if x['profile'] in ('skin', 'hair')}
    entries = {}
    for x in catalog:
        key = f"{x['type']}:{x['id']}"
        if key not in skin and key in index:
            family = re.sub(r'^(body|arms|legs|hands|feet|head|helmet|shoulderpads?)_', '', Path(x['name']).stem)
            entries[key] = dict(identity=key, name=x['name'], family=family, category='equipment',
                                material_profile=x['profile'], status='pending-review', native_size=dims.get(key))
    models, errors, retained = 0, [], set()
    for key, name in names.items():
        if not key.startswith('1010002:') or key not in index:
            continue
        if re.search(r'solitus|opifex|nanomage|athrox|atrox', name, re.I):
            continue
        try:
            data = record(key, database)
            encoded = struct.unpack_from('<I', data, 44)[0]
            if encoded % 1009 or not 1009 <= encoded <= 1009 * 257:
                raise ValueError('Unrecognized character material table')
            count = encoded // 1009 - 1
            if len(data) < 48 + count * 44:
                raise ValueError('Truncated material table')
            models += 1
            for slot in range(count):
                identity = struct.unpack_from('<I', data, 80 + slot * 44)[0]
                if not identity:
                    continue
                tex = next((f'{t}:{identity}' for t in (1010011, 1010004) if f'{t}:{identity}' in index), None)
                if tex is None:
                    errors.append(dict(model=key, slot=slot, texture_id=identity, reason='No full-quality texture'))
                    continue
                if tex in skin:
                    retained.add(tex)
                    continue
                entry = entries.setdefault(tex, dict(identity=tex, name=names.get(tex, ''), family=Path(name).stem,
                    category='creature', material_profile='organic', status='pending-review', native_size=dims.get(tex)))
                entry.setdefault('models', []).append(dict(identity=key, name=name, slot=slot))
        except (ValueError, OSError, struct.error) as error:
            errors.append(dict(model=key, reason=str(error)))
    started = datetime.now(timezone.utc)
    write(QUEUE, dict(scope='Indexed named equipment and exact texture-slot dependencies of non-player-race character models. '
        'Candidates require visual review; shared skin, effects and utility inputs are not repaints. '
        'Unnamed/unindexed and dynamically assembled gear can require further discovery.',
        tool='built-in image_gen', started_utc=started.isoformat(), deadline_utc=(started + timedelta(hours=72)).isoformat(),
        stop_conditions=['72 hours elapsed', 'image generation limit reached', 'eligible texture list exhausted'],
        state='rendering', creature_models_read=models, discovery_errors=errors,
        retained_shared_player_skin=sorted(retained), textures=sorted(entries.values(), key=lambda x:(x['category'],x['family'],x['identity']))))
    print(json.dumps(dict(candidates=len(entries), by_category=dict(Counter(x['category'] for x in entries.values())),
                         models=models, discovery_errors=len(errors))))


def reference(identity, database, color_only=False):
    # Export RGB independently for authoring when AO stores a material mask in
    # alpha. The renderer retains the original game's alpha; it is not a cutout
    # to apply to the albedo painting or to hide from the generation reference.
    dest = WORK / ('originals-rgb' if color_only else 'originals') / (identity.replace(':', '_') + '.png')
    if not dest.exists():
        data = record(identity, database)
        # The resource wrapper is 12 bytes. Pillow validates the image format;
        # unsupported AO-specific encodings stay held instead of being guessed.
        picture = Image.open(io.BytesIO(data[12:]))
        picture.load()
        if color_only:
            picture = picture.convert('RGB')
        dest.parent.mkdir(parents=True, exist_ok=True)
        picture.save(dest)
    print(str(dest))


def accept(identity, generated, prompt_file):
    queue = read(QUEUE)
    item = next(x for x in queue['textures'] if x['identity'] == identity)
    source = PACK / 'source-art' / (identity.replace(':', '_') + '-v1.png')
    if source.exists() and sha(source) != sha(generated):
        raise RuntimeError('Use a new version instead of overwriting generated artwork')
    source.parent.mkdir(parents=True, exist_ok=True)
    if not source.exists():
        shutil.copy2(generated, source)
    art = Image.open(source).convert('RGB')
    native = item['native_size']
    if not native:
        raise RuntimeError('Audit native dimensions first')
    if abs(art.width / art.height - native[0] / native[1]) > .025:
        raise RuntimeError('Generated atlas aspect ratio does not match the native UV layout')
    size = tuple(max(1, round(1024 * n / max(native))) for n in native)
    if art.width < size[0] or art.height < size[1]:
        raise RuntimeError('Re-render at sufficient resolution; never upscale a small generation')
    art = art.resize(size, Image.Resampling.LANCZOS)
    maps = PACK / 'maps'
    maps.mkdir(exist_ok=True)
    stem = identity.replace(':', '_')
    art.save(maps / (stem + '_d.png'), optimize=True)
    grey = art.convert('L')
    detail = np.clip((np.asarray(grey, dtype=float) - np.asarray(grey.filter(ImageFilter.GaussianBlur(2)), dtype=float)) / 255, -.1, .1)
    dy, dx = np.gradient(detail)
    normal = np.stack((-dx * .7, dy * .7, np.ones_like(dx)), axis=2)
    normal /= np.linalg.norm(normal, axis=2, keepdims=True)
    aux_size = (max(1, size[0] // 2), max(1, size[1] // 2))
    Image.fromarray(np.uint8((normal * .5 + .5) * 255 + .5)).resize(aux_size, Image.Resampling.BOX).save(maps / (stem + '_n.png'), optimize=True)
    # Preserve the reviewed material zoning, not its old albedo painting. This
    # keeps metal, fabric, rubber and creature skin distinct on unchanged UVs.
    prior = LIBRARY / 'randy-vk/packs/ao-cyber-characters' / (stem + '_orm.png')
    if not prior.exists():
        prior = LIBRARY / 'randy-vk/packs/ao-cyber-world' / (stem + '_orm.png')
    if prior.exists():
        orm = Image.open(prior).convert('RGB').resize(aux_size, Image.Resampling.BILINEAR)
    else:
        # Organic/unresolved references get no inferred metal or glow.
        orm = Image.new('RGB', aux_size, (250, 194, 0))
    dry_bronto = item['family'] == 'bronto_mama'
    if dry_bronto:
        # These four sheets share dry hide. Some old world-library fallbacks
        # used a generic roughness while the reviewed neck used dry skin.
        zones = np.asarray(orm).copy()
        zones[:, :, 1] = np.maximum(zones[:, :, 1], 240)
        zones[:, :, 2] = 0
        orm = Image.fromarray(zones)
    orm.save(maps / (stem + '_orm.png'), optimize=True)
    Image.new('RGB', aux_size, (0, 0, 0)).save(maps / (stem + '_e.png'), optimize=True)
    material = dict(type=int(identity.split(':')[0]), id=int(identity.split(':')[1]), name=item['name'],
        family=item['family'], category=item['category'], source=source.stem, source_sha256=sha(source),
        size=list(size), material_map_size=list(aux_size), maps=['d', 'n', 'orm', 'e'], preserve_original_alpha=True,
        review='Generated atlas candidate visually reviewed. Live mesh alignment and in-game material fit remain unverified.',
        material_response='Existing reviewed material regions retained; normals derived from generated fine detail; no new emission.')
    if dry_bronto:
        material['material_response'] = 'Dry Bronto hide: non-metallic, roughness at least 240/255 consistently across all four sheets; original occlusion retained; fine-detail normals; no new emission.'
    path = PACK / 'manifest.json'
    manifest = read(path) if path.exists() else dict(name='ao-reworked-characters', version=1,
        setting='RVK_AutoMat=1; RVK_CharacterStyle=1; RVK_MatStrength>0; RVK_Enhance=1', materials=[], files={})
    manifest['materials'] = [x for x in manifest['materials'] if (x['type'], x['id']) != (material['type'], material['id'])] + [material]
    manifest['new_art_surfaces'] = len(manifest['materials'])
    for suffix in material['maps']:
        name = stem + '_' + suffix + '.png'
        manifest['files'][name] = sha(maps / name)
    write(path, manifest)
    prompts = read(PACK / 'prompts.json')
    prompts['prompts'][source.stem] = prompt_file.read_text(encoding='utf-8').strip()
    write(PACK / 'prompts.json', prompts)
    item['status'] = 'atlas-reviewed-live-fit-pending'
    item.pop('hold', None)
    item['source'] = source.stem
    write(QUEUE, queue)
    print(json.dumps(dict(identity=identity, exported=size, pack_total=len(manifest['materials']))))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action', choices=['inventory', 'reference', 'accept', 'status'])
    parser.add_argument('--identity')
    parser.add_argument('--identities', nargs='+')
    parser.add_argument('--color-only', action='store_true')
    parser.add_argument('--database', type=Path, default=Path('F:/AO_SInstall/Anarchy Online/cd_image/data/db'))
    parser.add_argument('--generated', type=Path)
    parser.add_argument('--prompt', type=Path)
    args = parser.parse_args()
    if args.action == 'inventory': inventory(args.database)
    elif args.action == 'reference':
        for identity in (args.identities or [args.identity]):
            reference(identity, args.database, args.color_only)
    elif args.action == 'accept': accept(args.identity, args.generated, args.prompt)
    else:
        q = read(QUEUE)
        print(json.dumps(dict(state=q['state'], deadline_utc=q['deadline_utc'],
            counts=dict(Counter(x['status'] for x in q['textures']))), indent=2))


if __name__ == '__main__':
    main()
