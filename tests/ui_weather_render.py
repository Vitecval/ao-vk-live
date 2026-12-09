"""Keep native atlas controls and the pointer unchanged by night/storm shading.

Exercises AO's 0x144 UI format, ARGB4444 atlas, depth-tested text/shadow
ordering, premultiplied interface layer, cached redraws and a direct pointer.
Requires Pillow and NumPy; accepts an already built rvk_demo executable.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess

import numpy as np
from PIL import Image


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--demo", type=Path, required=True)
    parser.add_argument("--work", type=Path, required=True)
    parser.add_argument("--cyberpunk", action="store_true")
    args = parser.parse_args()
    demo, work = args.demo.resolve(), args.work.resolve()
    work.mkdir(parents=True, exist_ok=True)
    env = dict(os.environ)
    env.setdefault("RANDYVK_PIPELINE_CACHE", str(work / "pipelines.cache"))
    cases = [("day-clear", -.7, 0, False, 1),
             ("night-clear", .2, 0, False, 1),
             ("night-storm", .2, .5, False, 1),
             ("night-heavy", .2, 1, False, 1),
             ("night-cached", .2, .5, True, 1),
             ("night-exposure", .2, .5, True, 0)]
    rows, images = [], []
    for name, sun_y, storm, cached, knee in cases:
        folder = work / name
        folder.mkdir(exist_ok=True)
        command = [str(demo), "--shadow-test", "--ui-atlas-cached" if cached else "--ui-atlas",
                   "--hdr", "--soft-sky", "--sky-zone", "705", "--sun-dir", "0", str(sun_y), "1",
                   "--aniso", "16", "--storm", str(storm), "--tonemap-knee", str(knee),
                   "--frames", "180", "--fixed-clock", "1000", "--size", "960", "640",
                   "--shot", "result.bmp", "--dump", "frame.txt"]
        if args.cyberpunk:
            command += ["--cyberpunk-style", "1"]
        with (folder / "run.log").open("w") as log:
            subprocess.run(command, cwd=folder, env=env, stdout=log, stderr=subprocess.STDOUT,
                           check=True, timeout=600)
        log = (folder / "run.log").read_text(errors="replace")
        assert "Validation Error" not in log and "VUID-" not in log, name
        image = np.asarray(Image.open(folder / "result.bmp").convert("RGB"))
        assert np.all(image[230:270, 325:345] == [128, 233, 243]), (name, "atlas dimmed")
        assert np.all(image[310:330, 490:510] == [255, 32, 32]), (name, "pointer dimmed")
        if sun_y > 0:
            assert "moon: opposite the sun" in log, (name, "night fixture inactive")
        images.append(image.astype(float))
        rows.append(dict(case=name, atlas=image[235, 330].tolist(), pointer=image[315, 495].tolist()))
        print(name + ": passed", flush=True)
    world_difference = float(np.abs(images[0][460:600, 50:850] - images[3][460:600, 50:850]).mean())
    assert world_difference > 2, "World weather no longer affects the scene"
    dll = demo.with_name("ao-vk.dll")
    result = dict(result="passed", rendererSha256=hashlib.sha256(dll.read_bytes()).hexdigest(),
                  worldMeanDifference=world_difference, scenes=rows)
    (work / "RESULTS.json").write_text(json.dumps(result, indent=2) + "\n")
    print(json.dumps(result), flush=True)


if __name__ == "__main__":
    main()
