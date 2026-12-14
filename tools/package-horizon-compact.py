"""Create a verified app update carrying only the changed bootstrap files."""

import argparse
import hashlib
import json
import re
import shutil
import zipfile
from pathlib import Path


def sha(path):
    with Path(path).open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def inventory(archive):
    files = {}
    for entry in archive.infolist():
        if entry.is_dir():
            continue
        components = entry.filename.split('/')[1:]
        if not components or any(not re.fullmatch(r'[A-Za-z0-9_. -]+', part) or part.endswith(('.', ' ')) for part in components):
            raise ValueError(f'Invalid bootstrap path: {entry.filename}')
        relative = '/'.join(components)
        if relative.lower() in files:
            raise ValueError(f'Duplicate bootstrap path: {relative}')
        with archive.open(entry) as source:
            files[relative.lower()] = (relative, hashlib.file_digest(source, 'sha256').hexdigest(), entry)
    return files


def package(base, target, app, output):
    source_hash, target_hash = sha(base), sha(target)
    with app.open('rb') as executable:
        if executable.read(2) != b'MZ':
            raise ValueError('Supply the locally built Horizon application executable.')
        executable.seek(-56, 2)
        if executable.read(8) == b'RKHCORE1':
            raise ValueError('Use the app executable before bundling the offline installer.')
    output.mkdir(parents=True, exist_ok=True)
    path = output / f'Rubi-Ka-Horizon-Update-{source_hash}.zip'
    with zipfile.ZipFile(base) as base_zip, zipfile.ZipFile(target) as target_zip:
        old, new = inventory(base_zip), inventory(target_zip)
        manifest = dict(format=1, **{'from': source_hash, 'to': target_hash}, app=sha(app),
                        files={relative: digest for relative, digest, _ in new.values()})
        changes = 0
        with zipfile.ZipFile(path, 'x', compression=zipfile.ZIP_DEFLATED, compresslevel=5) as delta:
            delta.write(app, 'Rubi-Ka Horizon.exe')
            delta.writestr('update.json', json.dumps(manifest, separators=(',', ':')))
            for key, (relative, digest, entry) in new.items():
                if key in old and old[key][:2] == (relative, digest):
                    continue
                with target_zip.open(entry) as source, delta.open('engine/' + relative, 'w') as destination:
                    shutil.copyfileobj(source, destination, 1024 * 1024)
                changes += 1
    print(f'{path} ({path.stat().st_size:,} bytes; {changes} changed bootstrap files)')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for argument in ('base', 'target', 'app', 'output'):
        parser.add_argument('--' + argument, type=Path, required=True)
    args = parser.parse_args()
    package(args.base, args.target, args.app, args.output)
