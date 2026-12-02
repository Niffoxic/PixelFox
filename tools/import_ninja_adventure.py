"""Imports the art the game uses from the Ninja Adventure asset pack (CC0).

Usage:  python tools/import_ninja_adventure.py "<path to 'Ninja Adventure - Asset Pack'>"

Pack: https://pixel-boy.itch.io/ninja-adventure-asset-pack by Pixel-boy and AAA,
released under CC0 1.0. Attribution is not required, but the game credits them.

For each actor it copies the source PNGs into VulpesNoctis/assets/art/<name>/ and
writes our sheet description (<action>.json) next to them:
    { "frame_w": 16, "frame_h": 16, "animations": { "walk_down": { "col": 0, "row": 0, "count": 4, "vertical": true } } }
The pack's character sheets keep one direction per column (down, up, left, right)
with the frames running down the column, hence "vertical".
"""
import json
import shutil
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DEST = ROOT / "VulpesNoctis" / "assets" / "art"
DIRS = ["down", "up", "left", "right"]


def write_json(path: Path, data: dict) -> None:
    path.write_text(json.dumps(data, indent=2), encoding="utf-8")


def four_dir(action: str, fw: int, fh: int, frames: int, fps: float) -> dict:
    # one column per direction
    anims = {f"{action}_{d}": {"col": i, "row": 0, "count": frames, "vertical": True, "fps": fps} for i, d in enumerate(DIRS)}
    return {"frame_w": fw, "frame_h": fh, "pivot": {"x": fw / 2, "y": fh - 1}, "animations": anims, "source": "Ninja Adventure (CC0)"}


def strip(action: str, fw: int, fh: int, frames: int, fps: float) -> dict:
    # horizontal strip for all directions
    anims = {f"{action}_{d}": {"col": 0, "row": 0, "count": frames, "vertical": False, "fps": fps} for d in DIRS}
    return {"frame_w": fw, "frame_h": fh, "pivot": {"x": fw / 2, "y": fh - 2}, "animations": anims, "source": "Ninja Adventure (CC0)"}


def copy(src: Path, dst: Path) -> None:
    dst.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(src, dst)


def character(pack: Path, source: str, name: str) -> None:
    # characters ship separate anims
    sep = pack / "Actor" / "Character" / source / "SeparateAnim"
    out = DEST / name
    copy(sep / "Walk.png", out / "walk.png");     write_json(out / "walk.json", four_dir("walk", 16, 16, 4, 8))
    copy(sep / "Idle.png", out / "idle.png");     write_json(out / "idle.json", four_dir("idle", 16, 16, 1, 1))
    copy(sep / "Attack.png", out / "attack.png"); write_json(out / "attack.json", four_dir("attack", 16, 16, 1, 1))
    copy(sep / "Dead.png", out / "death.png")
    write_json(out / "death.json", {"frame_w": 16, "frame_h": 16, "pivot": {"x": 8, "y": 15},
                                    "animations": {"death_right": {"col": 0, "row": 0, "count": 1, "vertical": False}}})


def monster(pack: Path, source: str, file: str, name: str) -> None:
    # monsters ship one sheet
    out = DEST / name
    copy(pack / "Actor" / "Monster" / source / file, out / "walk.png")
    write_json(out / "walk.json", four_dir("walk", 16, 16, 4, 8))


def main() -> int:
    if len(sys.argv) < 2:
        print(__doc__)
        return 1
    pack = Path(sys.argv[1])
    if not (pack / "Actor").is_dir():
        print(f"not the pack folder: {pack}")
        return 1

    # copy characters
    character(pack, "NinjaMasked", "hero")
    character(pack, "Spirit", "npc/elder")
    character(pack, "MaskRacoon", "npc/merchant")
    character(pack, "Skeleton", "enemies/sentinel")

    # copy monsters
    monster(pack, "Beast2", "Beast2.png", "enemies/gloomkin")
    monster(pack, "Mushroom", "mushroom.png", "enemies/rotcap")
    monster(pack, "Mushroom2", "mushroom2.png", "enemies/rotcap_elite")
    monster(pack, "Skull", "SpriteSheet.png", "enemies/emberskull")

    # boss idle and hit
    boss = pack / "Actor" / "Boss" / "GiantFlam"
    out = DEST / "enemies" / "ashborn"
    copy(boss / "Idle.png", out / "idle.png"); write_json(out / "idle.json", strip("idle", 50, 50, 5, 8))
    copy(boss / "Hit.png", out / "hurt.png");  write_json(out / "hurt.json", strip("hurt", 50, 50, 3, 10))

    # dialogue box portraits
    for source, kind, name in [("NinjaMasked", "Character", "hero"), ("Spirit", "Character", "elder"),
                               ("MaskRacoon", "Character", "merchant")]:
        copy(pack / "Actor" / kind / source / "Faceset.png", DEST / "portraits" / f"{name}.png")
    copy(boss / "Faceset.png", DEST / "portraits" / "ashborn.png")

    # copy tilesets
    tiles = pack / "Backgrounds" / "Tilesets"
    for f, name in [("TilesetFloor.png", "floor"), ("TilesetNature.png", "nature"), ("TilesetWater.png", "water"),
                    ("TilesetRelief.png", "relief")]:
        copy(tiles / f, DEST / "tiles" / f"{name}.png")

    # item and skill icons
    ui = pack / "Ui" / "Skill Icon"
    copy(pack / "Items" / "Potion" / "LifePot.png", DEST / "ui" / "potion.png")
    copy(ui / "Meteo" / "Moon.png", DEST / "ui" / "shard.png")
    skill_icons = [  # in skill enum order
        "Spell/Cut", "Spell/AttackUpgrade", "Spell/Necromancy", "Spell/MagicWeapon", "Spell/Counter",
        "Spell/OrbDarkness", "Spell/OrbWater", "Spell/RockSpike", "Spell/Permutation", "Meteo/Moon",
        "Items & Weapon/Boot", "Spell/Mist", "Spell/Camouflage", "Items & Weapon/Kunai", "Spell/Vision",
    ]
    for i, icon in enumerate(skill_icons):
        copy(ui / f"{icon}.png", DEST / "ui" / "skills" / f"{i:02}.png")

    # licence and credits
    copy(pack / "LICENSE.txt", DEST / "LICENSE-NinjaAdventure.txt")
    (DEST / "CREDITS.txt").write_text(
        "Character, monster, boss, portrait and tile art:\n"
        "  Ninja Adventure Asset Pack by Pixel-boy and AAA\n"
        "  https://pixel-boy.itch.io/ninja-adventure-asset-pack\n"
        "  Released under CC0 1.0 (see LICENSE-NinjaAdventure.txt)\n", encoding="utf-8")
    print(f"imported into {DEST}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
