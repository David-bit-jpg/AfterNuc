# Retro Diffusion client for the pixel tile library (true grid-aligned pixel art, seamless).
#   python rd_tiles.py --cost [name ...]   free dry run: price of generating those tiles
#   python rd_tiles.py [name ...]          generate (skips tiles that already exist in Art/PixelTex/tiles_rd)
# Key: user environment variable RD_API_KEY (never stored in the project).
import base64
import json
import os
import sys
import urllib.request

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
ROOT = r"D:\GameDev\UE5Game"
OUT = os.path.join(ROOT, "Art", "PixelTex", "tiles_rd")
API = "https://api.retrodiffusion.ai/v1/inferences"
STYLE = os.environ.get("RD_STYLE", "rd_fast__texture")
SIZE = 64   # one tile = 1 m at 64 px per metre

# Same tile set as the local generator, short subject-only prompts (RD expands them itself).
TILES = {
    "brick": "red brick wall, bricks with grey mortar",
    "siding": "white painted horizontal wooden house siding",
    "plaster": "beige stucco plaster wall",
    "paint": "smooth light grey painted wall",
    "wood_floor": "warm brown hardwood floor planks",
    "tile_floor": "large cream square ceramic floor tiles",
    "bath_tile": "small white and pale blue bathroom tiles",
    "carpet": "muted red brown carpet",
    "concrete": "grey concrete floor",
    "grass": "green lawn grass",
    "dirt": "brown dirt ground with pebbles",
    "asphalt": "dark grey asphalt road",
    "sidewalk": "light grey concrete sidewalk slabs",
    "shingle": "dark grey asphalt roof shingles",
    "clayroof": "orange terracotta roof tiles",
    "wood": "light wood grain board",
    "metal": "light grey painted metal panel",
    "steel": "brushed steel sheet",
    "fabric": "plain beige woven upholstery fabric",
    "leather": "brown leather",
    "denim": "blue denim fabric",
    "foliage": "dense green bush leaves",
    "bark": "brown tree bark",
    "plastic": "smooth off-white plastic",
    "cardboard": "brown cardboard",
    "rubber": "black rubber",
    "tar": "black tar roof with fine gravel",
}


def call(body):
    req = urllib.request.Request(API, data=json.dumps(body).encode(), method="POST",
                                 headers={"X-RD-Token": os.environ["RD_API_KEY"], "Content-Type": "application/json", "User-Agent": "pixel-tiles/1.0"})
    with urllib.request.urlopen(req, timeout=180) as r:
        return json.loads(r.read())


def body(name, cost=False):
    return {"prompt": TILES[name], "prompt_style": STYLE, "width": SIZE, "height": SIZE, "num_images": 1,
            "tile_x": True, "tile_y": True, "check_cost": cost}


def main():
    args = sys.argv[1:]
    cost = "--cost" in args
    names = [a for a in args if not a.startswith("--")] or list(TILES)
    os.makedirs(OUT, exist_ok=True)
    total = 0.0
    for n in names:
        dst = os.path.join(OUT, n + ".png")
        if not cost and os.path.exists(dst):
            continue
        r = call(body(n, cost))
        total += r.get("balance_cost", 0.0)
        if not cost:
            img = r.get("base64_images") or []
            if img:
                open(dst, "wb").write(base64.b64decode(img[0]))
            print(f"{n}: ${r.get('balance_cost')} left ${r.get('remaining_balance')}", flush=True)
        else:
            last = r
    if cost:
        print(f"{len(names)} tiles with {STYLE}: ${total:.2f} (balance ${last.get('remaining_balance')})")


if __name__ == "__main__":
    main()
