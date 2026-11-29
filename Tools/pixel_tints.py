# Chooses a pixel tile for every material of the 3D models and a tint that keeps the material's original average
# colour (tile average x tint = original average). Reads Saved/PixelTexWork/slots.json, writes map.json.
#   D:\SD\venv\Scripts\python.exe -I D:\GameDev\UE5Game\Tools\pixel_tints.py
import json
import os

import numpy as np
from PIL import Image

ROOT = r"D:\GameDev\UE5Game"
WORK = os.path.join(ROOT, "Saved", "PixelTexWork")
TILES = os.path.join(ROOT, "Art", "PixelTex", "tiles")

# Surfaces of the box-built geometry (MI_Real_<surface>) -> tile.
SURF = {"Wood": "wood_floor", "Tile": "tile_floor", "Carpet": "carpet", "BathTile": "bath_tile", "Concrete": "concrete",
        "Grass": "grass", "Dirt": "dirt", "Asphalt": "asphalt", "Sidewalk": "sidewalk", "Brick": "brick", "Siding": "siding",
        "Plaster": "plaster", "Paint": "paint", "Shingle": "shingle", "ClayRoof": "clayroof", "Enamel": "metal",
        "EnamelDark": "metal", "Steel": "steel", "MetalPlate": "metal", "RustPaint": "metal", "GreenRust": "metal",
        "Corrugated": "metal", "Planks": "wood", "Fabric": "fabric", "Leather": "leather", "Denim": "denim"}
# Downloaded models: first keyword found in "<material> <mesh>" wins.
WORDS = [("trunk", "bark"), ("branches", "foliage"), ("leaves", "foliage"), ("twigs", "foliage"), ("shrub", "foliage"),
         ("fern", "foliage"), ("grass", "foliage"), ("weed", "foliage"), ("bush", "foliage"), ("hedge", "foliage"),
         ("tire", "rubber"), ("Tire", "rubber"), ("Wheel", "rubber"), ("wheel", "rubber"), ("Seats", "leather"),
         ("Suspension", "steel"), ("Paint", "plastic"), ("Chasis", "plastic"), ("Main", "plastic"),
         ("trashbag", "rubber"), ("cardboard", "cardboard"), ("pillow", "fabric"), ("sofa", "fabric"), ("day_bed", "fabric"),
         ("lounge", "leather"), ("arm_chair", "fabric"), ("covered_car", "fabric"), ("Tar", "tar"),
         ("trash_can", "metal"), ("utility", "metal"), ("aircon", "metal"), ("hydrant", "metal"), ("lamp", "metal"),
         ("stove", "metal"), ("microwave", "metal"), ("laptop", "plastic"), ("television", "plastic"), ("Register", "plastic"),
         ("office_desk", "metal"), ("barrel", "metal"), ("pot", "clayroof"),
         ("Wood", "wood"), ("wood", "wood"), ("table", "wood"), ("shelf", "wood"), ("shelves", "wood"), ("cabinet", "wood"),
         ("chair", "wood"), ("nightstand", "wood"), ("bed", "wood"), ("crate", "wood"), ("drawer", "wood"), ("Post", "wood")]


def avg(path, mask_alpha=True):
    a = np.asarray(Image.open(path).convert("RGBA").resize((128, 128), Image.BOX), np.float64) / 255.0
    rgb, al = a[..., :3], a[..., 3]
    lin = np.where(rgb <= 0.04045, rgb / 12.92, ((rgb + 0.055) / 1.055) ** 2.4)
    m = al > 0.5 if mask_alpha and (al > 0.5).any() else np.ones(al.shape, bool)
    return lin[m].mean(0)


def main():
    slots = json.load(open(os.path.join(WORK, "slots.json")))
    tile_avg = {}
    out = {}
    for key, s in slots.items():
        text = f"{key} {s['mesh']}"
        tile = SURF.get(s["surf"]) if s["surf"] else None
        if key == "Char0": tile = "denim"
        if key == "Char1": tile = "leather"
        if tile is None or s["surf"] == "Enamel":
            for w, t in WORDS:          # names say more than the generic painted-metal surface
                if w in text:
                    tile = t
                    break
        tile = tile or "metal"
        if tile not in tile_avg:
            tile_avg[tile] = avg(os.path.join(TILES, tile + ".png"))
        # Original average colour: base texture average x tint x factor (or the tint alone for untextured ones).
        orig = avg(s["src"]) if s.get("src") and os.path.exists(s["src"]) else np.array([0.5, 0.5, 0.5])
        if s.get("tint"): orig = orig * np.array(s["tint"]) if s.get("src") else np.array(s["tint"])
        if s.get("factor"): orig = orig * np.array(s["factor"]) / max(1e-3, max(s["factor"]))
        tint = np.clip(orig / np.maximum(tile_avg[tile], 1e-3), 0.15, 4.0)
        out[key] = {"tile": tile, "tint": [round(float(v), 3) for v in tint], "masked": bool(s["masked"] and tile == "foliage")}
    json.dump(out, open(os.path.join(WORK, "map.json"), "w"), indent=1)
    from collections import Counter
    print(len(out), "materials ->", dict(Counter(e["tile"] for e in out.values())))


if __name__ == "__main__":
    main()
