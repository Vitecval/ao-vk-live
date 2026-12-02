"""Prepare and install the private F: audio audition pack; never publishes."""
import argparse
import collections
import datetime
import hashlib
import html
import json
from pathlib import Path
import shutil
import struct
import subprocess

ROOT = Path(__file__).resolve().parents[1]
WORKSHOP = ROOT / 'SoundRework'
STAGE = ROOT / 'build/sound-local-test'
CLIENT = Path('F:/AO_SInstall/Anarchy Online')
LIBRARY = CLIENT / 'randy-vk/audio/sound-overhaul-test'
FFMPEG = WORKSHOP / 'vendor/imageio_ffmpeg/binaries/ffmpeg-win-x86_64-v9.0.2.exe'


def read(path):
    return json.loads(path.read_text(encoding='utf-8-sig'))


def write(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(data, ensure_ascii=False, indent=2), encoding='utf-8')


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def within(root, relative):
    path = (root / relative).resolve()
    if not path.is_relative_to(root.resolve()):
        raise ValueError(f'Path outside pack: {relative}')
    return path


def wav_format(path):
    with path.open('rb') as stream:
        header = stream.read(12)
        if header[:4] != b'RIFF' or header[8:] != b'WAVE':
            raise ValueError(f'Not a RIFF WAVE: {path}')
        while chunk := stream.read(8):
            kind, size = struct.unpack('<4sI', chunk)
            if kind == b'fmt ':
                code, channels, rate = struct.unpack('<HHI', stream.read(8))
                return {'code': code, 'channels': channels, 'rate': rate}
            stream.seek(size + (size & 1), 1)
    raise ValueError(f'Missing WAVE format: {path}')


def assert_idle():
    guard = ". './tools/setup-safety.ps1'; Assert-AoSetupFolderIdle 'F:\\AO_SInstall\\Anarchy Online'"
    result = subprocess.run(['powershell', '-NoProfile', '-ExecutionPolicy', 'Bypass', '-Command',
                             "$ErrorActionPreference='Stop'; " + guard],
                            capture_output=True, text=True, creationflags=subprocess.CREATE_NO_WINDOW)
    if result.returncode:
        raise RuntimeError('Client-idle check failed: ' + result.stdout + result.stderr)


def prepare():
    assets = read(WORKSHOP / 'catalog/asset_catalog.json')
    quality = {x['path']: x for x in read(WORKSHOP / 'catalog/quality_review_queue.json')}
    public = {x['path']: x for x in assets}
    for path in sorted((WORKSHOP / 'project_private').rglob('*')):
        if path.suffix.lower() not in {'.flac', '.wav', '.ogg', '.mp3'} or 'synthesis_holds' in path.parts:
            continue
        row = read(path.with_suffix('.json')) if path.with_suffix('.json').exists() else {}
        row.update(path=path.relative_to(WORKSHOP).as_posix(), sha256=digest(path), private_test_only=True)
        assets.append(row)
    rows = []
    for i, asset in enumerate(assets):
        source = within(WORKSHOP, asset['path'])
        current = digest(source)
        if current != asset['sha256']:
            raise ValueError(f'Catalog hash mismatch: {source}')
        q = quality.get(asset['path'], {})
        rows.append({**asset, 'bytes': source.stat().st_size, 'review': q})
        if (i + 1) % 500 == 0:
            print(f'Verified library {i + 1}/{len(assets)}', flush=True)
    write(STAGE / 'library-manifest.json', rows)
    routes = read(WORKSHOP / 'catalog/candidate_routes.json')
    counters = collections.Counter()
    plan, excluded = [], []
    for route in routes:
        choices = [p for p in route['candidate_paths'] if p in public and
                   quality.get(p, {}).get('technical_file_checks_passed') and
                   not quality.get(p, {}).get('eligibility', '').startswith('hold_')]
        if not choices:
            if route['candidate_paths']:
                excluded.append(route['original_path'])
            continue
        purpose = route['proposed_purpose']
        source = choices[counters[purpose] % len(choices)]
        counters[purpose] += 1
        target = within(CLIENT / 'cd_image/sound', route['original_path'])
        before = digest(target)
        if before != route['original_sha256']:
            raise ValueError(f'Original differs from inventory: {target}')
        fmt = wav_format(target)
        output = within(STAGE / 'gameplay', route['original_path'])
        output.parent.mkdir(parents=True, exist_ok=True)
        subprocess.run([str(FFMPEG), '-v', 'error', '-nostdin', '-y', '-i',
                        str(within(WORKSHOP, source)), '-map_metadata', '-1',
                        '-ar', str(fmt['rate']), '-ac', str(fmt['channels']),
                        '-c:a', 'pcm_s16le', str(output)], check=True,
                       creationflags=subprocess.CREATE_NO_WINDOW)
        delivered = wav_format(output)
        if delivered != {**fmt, 'code': 1}:
            raise ValueError(f'Conversion format mismatch: {output}')
        subprocess.run([str(FFMPEG), '-v', 'error', '-nostdin', '-i', str(output),
                        '-f', 'null', '-'], check=True, creationflags=subprocess.CREATE_NO_WINDOW)
        plan.append({'target': route['original_path'], 'purpose': purpose, 'source': source,
                     'source_sha256': public[source]['sha256'], 'before_sha256': before,
                     'after_sha256': digest(output), 'original_format': fmt,
                     'delivery_format': delivered, 'experimental': True,
                     'runtime_event_verified': False, 'listening_approved': False})
        if len(plan) % 100 == 0:
            print(f'Prepared gameplay sound {len(plan)}', flush=True)
    write(STAGE / 'gameplay-plan.json', plan)
    summary = {'public_library': len(public), 'private_library': len(rows) - len(public),
               'library_bytes': sum(x['bytes'] for x in rows), 'gameplay_files': len(plan),
               'gameplay_families': dict(counters), 'excluded_held_routes': excluded,
               'music_creature_dialogue_assignments': 0, 'backups': False,
               'release_published': False}
    write(STAGE / 'PREPARED.json', summary)
    print(json.dumps(summary), flush=True)


def library_page(rows):
    # Inline data also works from file://, without a server or browser privileges.
    data = json.dumps(rows, ensure_ascii=False).replace('<', '\\u003c')
    return '''<!doctype html><html lang="en"><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>Sound overhaul local test</title>
<style>body{font:17px system-ui;background:#101b24;color:#e8edf1;max-width:1000px;margin:40px auto;padding:20px}input,select,button{font:inherit;padding:10px;margin:4px}article{padding:18px 0;border-bottom:1px solid #385065}audio{width:100%}small{color:#b4c9d8}h2{font-size:20px}a{color:#97d8ff}</style>
<h1>Sound overhaul local test</h1><p>All workshop candidates, including private preparations. Use the search and category filter to listen. These are test candidates; game assignments and listening approval remain separate.</p>
<p id="installed"></p><input id="search" placeholder="Search title, surface, source or path" size="40"><select id="category"><option value="">All categories</option></select><p id="count"></p><main id="list"></main><button id="more">Show more</button>
<script>const rows=DATA;const $=id=>document.getElementById(id);let limit=40;
for(const category of [...new Set(rows.map(x=>x.category||'private preparation'))].sort()){const o=document.createElement('option');o.value=o.textContent=category;$('category').append(o)}
function render(){document.querySelectorAll('audio').forEach(x=>x.pause());const query=$('search').value.toLowerCase(),category=$('category').value;const found=rows.filter(x=>(!category||(x.category||'private preparation')===category)&&JSON.stringify(x).toLowerCase().includes(query));$('count').textContent=found.length+' candidates';$('list').replaceChildren();for(const x of found.slice(0,limit)){const article=document.createElement('article'),title=document.createElement('h2'),desc=document.createElement('p'),audio=document.createElement('audio'),detail=document.createElement('small');title.textContent=x.description||x.title||x.path;desc.textContent=x.path;audio.controls=true;audio.preload='none';audio.src=x.path;audio.addEventListener('play',()=>document.querySelectorAll('audio').forEach(other=>{if(other!==audio)other.pause()}));detail.textContent=[x.private_test_only?'Private test only':'',x.review?.eligibility,x.license,...(x.source_credits||[]),x.attribution||x.provenance||'',...(x.review?.notes||[])].filter(Boolean).join(' | ');article.append(title,desc,audio,detail);$('list').append(article)}$('more').hidden=found.length<=limit}
$('search').oninput=$('category').onchange=()=>{limit=40;render()};$('more').onclick=()=>{limit+=40;render()};$('installed').textContent='INSTALL_STATUS';render();</script></html>'''.replace('DATA', data)


def install(experimental):
    # Only the explicitly requested local client can be mutated.
    if CLIENT.resolve() != Path('F:/AO_SInstall/Anarchy Online').resolve() or not (CLIENT / 'AnarchyOnline.exe').is_file():
        raise ValueError('Expected F: test client is missing')
    rows = read(STAGE / 'library-manifest.json')
    plan = read(STAGE / 'gameplay-plan.json') if experimental else []
    # Existing repository guard checks process paths and modules for this client.
    assert_idle()
    for row in plan:
        if digest(within(CLIENT / 'cd_image/sound', row['target'])) != row['before_sha256']:
            raise ValueError(f"Client changed before install: {row['target']}")
        if digest(within(STAGE / 'gameplay', row['target'])) != row['after_sha256']:
            raise ValueError('Prepared gameplay delivery changed')
    LIBRARY.mkdir(parents=True, exist_ok=True)
    for i, row in enumerate(rows):
        source = within(WORKSHOP, row['path'])
        destination = within(LIBRARY, row['path'])
        destination.parent.mkdir(parents=True, exist_ok=True)
        if not destination.exists() or digest(destination) != row['sha256']:
            if digest(source) != row['sha256']:
                raise ValueError('Workshop changed after preparation')
            shutil.copyfile(source, destination)
        if digest(destination) != row['sha256']:
            raise ValueError(f'Installed library mismatch: {destination}')
        if (i + 1) % 500 == 0:
            print(f'Installed and verified library {i + 1}/{len(rows)}', flush=True)
    for name in ['licenses', 'Demos']:
        shutil.copytree(WORKSHOP / name, LIBRARY / name, dirs_exist_ok=True)
    # Recheck after the large library copy, immediately before changing game files.
    assert_idle()
    for row in plan:
        destination = within(CLIENT / 'cd_image/sound', row['target'])
        if digest(destination) != row['before_sha256']:
            raise ValueError(f'Client changed during installation: {destination}')
        pending = destination.with_name(destination.name + '.sound-test-installing')
        shutil.copyfile(within(STAGE / 'gameplay', row['target']), pending)
        if digest(pending) != row['after_sha256']:
            raise ValueError(f'Staged gameplay mismatch: {pending}')
        pending.replace(destination)
        if digest(destination) != row['after_sha256']:
            raise ValueError(f'Installed gameplay mismatch: {destination}')
    status = f'{len(plan)} experimental gameplay file replacements installed. These file replacements apply independently of the Reworked Sound ambience switch. Music, creatures and dialogue are available here for listening; their gameplay assignments are not implemented.'
    (LIBRARY / 'OPEN SOUND LIBRARY.html').write_text(library_page(rows).replace('INSTALL_STATUS', html.escape(status)), encoding='utf-8')
    write(LIBRARY / 'library-manifest.json', rows)
    write(LIBRARY / 'gameplay-manifest.json', plan)
    result = {'result': 'passed', 'client': str(CLIENT), 'library': str(LIBRARY),
              'library_files_verified': len(rows), 'gameplay_files_verified': len(plan),
              'experimental_gameplay': experimental, 'backups_created': False,
              'published': False, 'game_launched': False,
              'utc': datetime.datetime.now(datetime.timezone.utc).isoformat()}
    write(STAGE / 'INSTALL-RESULTS.json', result)
    write(LIBRARY / 'INSTALL-RESULTS.json', result)
    print(json.dumps(result), flush=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action', choices=['prepare', 'install'])
    parser.add_argument('--experimental-gameplay', action='store_true')
    args = parser.parse_args()
    prepare() if args.action == 'prepare' else install(args.experimental_gameplay)
