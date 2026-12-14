import hashlib
import json
from pathlib import Path
import shutil
import struct
import sys
import zipfile
import zlib


def sha(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def reconstruct(base, output, plan, delta, lite_manifest):
    original = base / plan["name"]
    target = output / plan["name"]
    if sha(original) != plan["base_sha"]:
        raise ValueError(f"Unrecognized published bootstrap: {original}")
    with zipfile.ZipFile(original) as source, zipfile.ZipFile(target, "x") as dest:
        replacements = set(delta.namelist())
        for name, stamp, attr, system in plan["entries"]:
            relative = name.split("/", 1)[1]
            update = "engine/" + relative
            entry = zipfile.ZipInfo(name, tuple(stamp))
            entry.create_system = system
            entry.external_attr = attr
            entry._compresslevel = 4
            entry.compress_type = zipfile.ZIP_DEFLATED
            with dest.open(entry, "w") as out:
                if relative == "manifest.json" and plan["edition"] == "lite":
                    out.write(lite_manifest)
                else:
                    data = delta.open(update) if update in replacements else source.open(name)
                    with data:
                        shutil.copyfileobj(data, out, 1024 * 1024)
    if sha(target) != plan["target_sha"]:
        raise ValueError(f"{target.name} differs from the locally verified bytes (zlib {zlib.ZLIB_VERSION})")
    print(f"Verified {target.name}", flush=True)
    return target


def main(path, base, compact, output):
    metadata = json.loads(path.read_text())
    if sha(compact) != metadata["transfer_sha"]:
        raise ValueError("The uploaded compact archive failed verification")
    output.mkdir(exist_ok=False)
    with zipfile.ZipFile(compact) as delta:
        full = None
        for plan in metadata["bootstraps"]:
            target = reconstruct(base, output, plan, delta, path.with_name("horizon-0813-lite-manifest.json").read_bytes())
            if plan["edition"] == "full":
                full = target
        if full is None:
            raise ValueError("Missing Full bootstrap")
        app = output / metadata["setup_name"]
        with app.open("xb") as out, delta.open("Rubi-Ka Horizon.exe") as body, full.open("rb") as core:
            shutil.copyfileobj(body, out)
            offset = out.tell()
            shutil.copyfileobj(core, out)
            out.write(struct.pack("<8sqq32s", b"RKHCORE1", offset, full.stat().st_size, bytes.fromhex(sha(full))))
        if sha(app) != metadata["setup_sha"]:
            raise ValueError("The reconstructed Setup EXE differs from the locally verified bytes")
        print(f"Verified {app.name}", flush=True)


if __name__ == "__main__":
    main(*(Path(p) for p in sys.argv[1:]))
