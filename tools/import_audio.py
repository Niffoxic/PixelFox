# copies generated game audio
import argparse
import shutil
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DEST = ROOT / "VulpesNoctis" / "assets" / "audio"

# job to sound event
SFX = {
    786: "hit", 787: "dash", 788: "spell", 789: "hurt", 790: "death",
    791: "pickup", 792: "step", 793: "ui_move", 794: "ui_confirm", 795: "slam",
}
MUSIC = {796: "forest", 797: "boss", 798: "title"}


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--hub", default="C:/AI/niffoxic-gens/gen-hub/outputs")
    hub = Path(parser.parse_args().hub)
    missing = 0

    for job, event in SFX.items():
        out = DEST / "sfx" / event
        out.mkdir(parents=True, exist_ok=True)
        files = sorted((hub / str(job)).glob("*.ogg"))
        if not files:
            print(f"missing sfx job {job}", file=sys.stderr); missing += 1
        for i, f in enumerate(files):
            shutil.copyfile(f, out / f"{event}_{i}.ogg")
            shutil.copyfile(f.with_suffix(".json"), out / f"{event}_{i}.json")
        print(f"{job:>5}  {len(files)} x {event}")

    for job, name in MUSIC.items():
        out = DEST / "music"
        out.mkdir(parents=True, exist_ok=True)
        files = sorted((hub / str(job)).glob("*.ogg"))
        if not files:
            print(f"missing music job {job}", file=sys.stderr); missing += 1; continue
        shutil.copyfile(files[0], out / f"{name}.ogg")
        shutil.copyfile(files[0].with_suffix(".json"), out / f"{name}.json")
        print(f"{job:>5}  music {name}")

    (DEST / "CREDITS.txt").write_text(
        "Sound effects: generated with gen-hub's retro synthesiser (original code, no model).\n"
        "Music: generated locally with ACE-Step 1.5 (MIT licence).\n"
        "Each file's .json sidecar records its seed, settings and licence.\n", encoding="utf-8")
    return 1 if missing else 0


if __name__ == "__main__":
    sys.exit(main())
