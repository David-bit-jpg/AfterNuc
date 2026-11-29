# Imports finished sprites (Saved/Sprites/out) as pixel-art textures under /Game/Sprites/Tex and writes the runtime
# manifest Content/Sprites/sprites.txt: "name pivotX pivotY width height [minX minY minZ maxX maxY maxZ]".
import os
import unreal

EAL = unreal.EditorAssetLibrary
OUT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir() + "Sprites/out")
DST = "/Game/Sprites/Tex"
at = unreal.AssetToolsHelpers.get_asset_tools()

names = sorted(f[:-4] for f in os.listdir(OUT) if f.endswith(".png"))
tasks = []
for n in names:
    t = unreal.AssetImportTask()
    t.filename = os.path.join(OUT, n + ".png")
    t.destination_path = DST
    t.destination_name = "S_" + n
    t.automated = True
    t.save = False
    t.replace_existing = True
    tasks.append(t)
at.import_asset_tasks(tasks)
lines = []
for n in names:
    tex = EAL.load_asset(f"{DST}/S_{n}")
    tex.set_editor_property("filter", unreal.TextureFilter.TF_NEAREST)
    tex.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)  # lossless RGBA
    tex.set_editor_property("srgb", False)        # colours pass straight through the sprite post (no tonemapping)
    tex.set_editor_property("never_stream", True)
    tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_PIXELS2D)
    tex.set_editor_property("address_x", unreal.TextureAddress.TA_CLAMP)
    tex.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)
    EAL.save_loaded_asset(tex)
    with open(os.path.join(OUT, n + ".txt")) as f:
        lines.append(n + " " + f.read().strip())
man = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir() + "Sprites/sprites.txt")
os.makedirs(os.path.dirname(man), exist_ok=True)
with open(man, "w") as f:
    f.write("\n".join(lines) + "\n")
print("imported", len(names), "->", man)
