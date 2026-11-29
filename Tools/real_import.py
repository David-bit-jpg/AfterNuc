# Imports the Poly Haven town set (D:\GameDev\downloads\polyhaven_town) into /Game/TD/Art/Real.
import os
import unreal

SRC = r"D:\GameDev\downloads\polyhaven_town"
DST = "/Game/TD/Art/Real"
at = unreal.AssetToolsHelpers.get_asset_tools()
EAL = unreal.EditorAssetLibrary
PART = globals().get("RPART", "all")
ONLYN = globals().get("RONLY", None)   # optional list of asset names (model folders / texture base names) to import

if PART in ("all", "textures"):
    tasks = []
    for f in sorted(os.listdir(os.path.join(SRC, "textures"))):
        if ONLYN and not any(f.startswith(n + "_") for n in ONLYN):
            continue
        t = unreal.AssetImportTask()
        t.filename = os.path.join(SRC, "textures", f)
        t.destination_path = DST + "/Textures"
        t.destination_name = "T_" + f[:-4].replace("_1k", "")
        t.automated = True; t.save = False; t.replace_existing = True
        tasks.append(t)
    at.import_asset_tasks(tasks)
    for t in tasks:
        tex = EAL.load_asset(f"{DST}/Textures/{t.destination_name}")
        n = t.destination_name
        if "_nor_" in n:
            tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
            tex.set_editor_property("srgb", False)
            tex.set_editor_property("flip_green_channel", True)   # Poly Haven nor_gl is OpenGL style
        elif "_rough" in n:
            tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_GRAYSCALE)
            tex.set_editor_property("srgb", False)
        EAL.save_loaded_asset(tex)
    print("textures", len(tasks))

if PART in ("all", "models"):
    for name in sorted(os.listdir(os.path.join(SRC, "models"))):
        if ONLYN and name not in ONLYN:
            continue
        folder = os.path.join(SRC, "models", name)
        gltf = [f for f in os.listdir(folder) if f.endswith(".gltf")]
        if not gltf:
            continue
        t = unreal.AssetImportTask()
        t.filename = os.path.join(folder, gltf[0])
        t.destination_path = f"{DST}/Models/{name}"
        t.automated = True; t.save = True; t.replace_existing = True
        at.import_asset_tasks([t])
        EAL.save_directory(f"{DST}/Models/{name}", only_if_is_dirty=False, recursive=True)
        meshes = [p for p in EAL.list_assets(f"{DST}/Models/{name}", recursive=True) if isinstance(EAL.load_asset(p), unreal.StaticMesh)]
        info = []
        for p in meshes[:6]:
            b = EAL.load_asset(p).get_bounding_box()
            info.append((p.split("/")[-1].split(".")[0], [round(v) for v in (b.max.x - b.min.x, b.max.y - b.min.y, b.max.z - b.min.z)]))
        print(name, len(meshes), info)
