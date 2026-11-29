# Generates the seamless pixel-art tile library for the 3D pixel-look prototype with the local SDXL + pixel-art-xl
# LoRA, then snaps each result to a real 64 x 64 pixel grid with a small palette.
#   run:  D:\SD\venv\Scripts\python.exe -I D:\GameDev\UE5Game\Tools\pixel_tiles_gen.py [name ...]
# Output: Saved/PixelTexWork/gen/<name>_raw.png (1024 px) and <name>_snap.png (64 x 64). These are only detail
#         sources: the real tiles are drawn by pixelart/build_tiles.py with the shared palette.
# Seamless: every convolution in the UNet and VAE pads circularly, so the image wraps at its edges.
import os
import sys
import zlib

os.environ.setdefault("HF_HOME", "D:/SD/hf")
os.environ.setdefault("HF_HUB_OFFLINE", "1")
import numpy as np
import torch
from PIL import Image

ROOT = r"D:\GameDev\UE5Game"
OUT = os.path.join(ROOT, "Saved", "PixelTexWork", "gen")
RAW = os.path.join(ROOT, "Saved", "PixelTexWork", "gen")
GRID, COLORS = 64, 16

S = "pixel art, seamless tileable texture, flat orthographic view straight on, evenly lit, game tile, crisp pixels, "
TILES = {
    "brick": S + "red brick wall, large bricks with grey mortar lines",
    "siding": S + "white painted horizontal wooden siding boards on a house wall",
    "plaster": S + "beige stucco plaster wall, subtle texture",
    "paint": S + "smooth light grey painted interior wall, very subtle texture",
    "wood_floor": S + "wooden floor planks, warm brown hardwood boards",
    "tile_floor": S + "kitchen floor of large square cream ceramic tiles with thin grout lines",
    "bath_tile": S + "small white and pale blue square bathroom tiles",
    "carpet": S + "soft carpet, muted red brown woven fibres",
    "concrete": S + "grey concrete floor, slight stains",
    "grass": S + "lush green lawn grass seen from above",
    "dirt": S + "brown dirt ground with small pebbles seen from above",
    "asphalt": S + "dark grey asphalt road surface seen from above",
    "sidewalk": S + "light grey concrete sidewalk paving slabs seen from above",
    "shingle": S + "dark grey asphalt roof shingles in overlapping rows",
    "clayroof": S + "orange terracotta clay roof tiles in rows",
    "wood": S + "plain light wood grain of a furniture board",
    "metal": S + "painted metal panel, light grey, faint scratches",
    "steel": S + "brushed steel sheet, cool grey",
    "fabric": S + "woven upholstery fabric, plain beige",
    "leather": S + "brown leather surface with fine grain",
    "denim": S + "blue denim fabric weave",
    "foliage": S + "dense green leaves of a bush seen from above",
    "bark": S + "brown tree bark with vertical ridges",
    "plastic": S + "smooth matte off-white plastic surface",
    "cardboard": S + "brown corrugated cardboard surface",
    "rubber": S + "black rubber surface, tyre material",
    "tar": S + "black tar flat roof with fine gravel",
}
NEG = "photo, realistic, 3d render, blurry, smooth gradient, text, watermark, perspective, vignette, shadow, frame, border"


def circular(model):
    for m in model.modules():
        if isinstance(m, torch.nn.Conv2d):
            m.padding_mode = "circular"


def kmeans(px, k, iters=12):
    rng = np.random.default_rng(0)
    c = px[rng.choice(len(px), k, replace=False)].astype(np.float32)
    for _ in range(iters):
        d = ((px[:, None, :] - c[None]) ** 2).sum(-1)
        lab = d.argmin(1)
        for j in range(k):
            sel = px[lab == j]
            if len(sel):
                c[j] = sel.mean(0)
    return c, lab


def snap(img):
    """1024 px generation -> 64 x 64 grid (median of each block) -> 16-colour palette."""
    a = np.asarray(img.convert("RGB"), dtype=np.float32)
    b = a.shape[0] // GRID
    blocks = a[: b * GRID, : b * GRID].reshape(GRID, b, GRID, b, 3).transpose(0, 2, 1, 3, 4).reshape(GRID, GRID, b * b, 3)
    small = np.median(blocks, axis=2)
    c, lab = kmeans(small.reshape(-1, 3), COLORS)
    return Image.fromarray(np.clip(c[lab].reshape(GRID, GRID, 3), 0, 255).astype(np.uint8))


def main():
    os.makedirs(OUT, exist_ok=True)
    os.makedirs(RAW, exist_ok=True)
    want = sys.argv[1:] or list(TILES)
    todo = [n for n in want if not os.path.exists(os.path.join(OUT, n + "_raw.png"))]
    if not todo:
        print("nothing to do")
        return
    from diffusers import StableDiffusionXLPipeline
    pipe = StableDiffusionXLPipeline.from_pretrained("stabilityai/stable-diffusion-xl-base-1.0", torch_dtype=torch.float16, variant="fp16", use_safetensors=True)
    pipe.load_lora_weights("nerijs/pixel-art-xl", weight_name="pixel-art-xl.safetensors")
    pipe.fuse_lora(lora_scale=1.0)
    circular(pipe.unet)
    circular(pipe.vae)
    pipe.enable_model_cpu_offload()   # shared GPU: keep the footprint small
    for n in todo:
        g = torch.Generator("cpu").manual_seed(zlib.crc32(n.encode()) % 100000)
        img = pipe(TILES[n], negative_prompt=NEG, width=1024, height=1024, num_inference_steps=28, guidance_scale=6.5, generator=g).images[0]
        img.save(os.path.join(RAW, n + "_raw.png"))
        snap(img).save(os.path.join(OUT, n + "_snap.png"))
        print("tile", n, flush=True)


if __name__ == "__main__":
    main()
