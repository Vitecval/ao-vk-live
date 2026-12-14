import hashlib
from pathlib import Path
import shutil
import sys
import zipfile

def hash_file(path):
    with Path(path).open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()

def assemble(source, target, source_hash, target_hash, target_bytes):
    if hash_file(source) != source_hash:
        raise ValueError("Public source archive has a different checksum")
    with zipfile.ZipFile(source) as old, zipfile.ZipFile(target, "x", compression=zipfile.ZIP_STORED) as new:
        for entry in old.infolist():
            if not entry.filename.endswith(".png"):
                continue
            info = zipfile.ZipInfo(entry.filename)
            # This is the ZIP metadata emitted by the tested Windows packager.
            info.create_system = 0
            with old.open(entry) as image, new.open(info, "w") as output:
                shutil.copyfileobj(image, output, 1024 * 1024)
    if Path(target).stat().st_size != int(target_bytes) or hash_file(target) != target_hash:
        raise ValueError("Rebuilt archive differs from the verified Windows release")
    print(f"Verified {target}", flush=True)

if __name__ == "__main__":
    assemble(*sys.argv[1:])
