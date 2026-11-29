# Imports the CC0 art packs (Kenney kits and KayKit skeletons) into /Game/TD/Art.
# Set PART to "static" or "chars" beforehand to import only one half.
import os
import unreal

DL = r"D:\GameDev\downloads"
at = unreal.AssetToolsHelpers.get_asset_tools()
PART = globals().get("PART", "all")


def fbx_tasks(folder, dest, keep):
    tasks = []
    for f in sorted(os.listdir(folder)):
        if not f.lower().endswith(".fbx"):
            continue
        name = f[:-4]
        if not keep(name):
            continue
        t = unreal.AssetImportTask()
        t.filename = os.path.join(folder, f)
        t.destination_path = dest
        t.automated = True
        t.save = True
        t.replace_existing = True
        tasks.append(t)
    return tasks


def import_static():
    kits = [
        (os.path.join(DL, r"kenney_td\Models\FBX format"), "/Game/TD/Art/TowerKit",
         lambda n: not n.startswith("snow-") and not n.startswith("tile") and not n.startswith("enemy-")),
        (os.path.join(DL, r"kenney_castle\Models\FBX format"), "/Game/TD/Art/CastleKit", lambda n: True),
        (os.path.join(DL, r"kenney_nature\Models\FBX format"), "/Game/TD/Art/NatureKit",
         lambda n: not any(n.startswith(p) for p in ("cactus", "tree_palm", "cliff_", "bed", "canoe", "ground_", "platform_", "bridge_", "crop_", "crops_"))),
    ]
    for folder, dest, keep in kits:
        tasks = fbx_tasks(folder, dest, keep)
        at.import_asset_tasks(tasks)
        print(dest, len(tasks), "files ->", len(unreal.EditorAssetLibrary.list_assets(dest)), "assets")


def import_chars():
    # The legacy FBX importer lets us share one skeleton across meshes and animations.
    unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
    chars = os.path.join(DL, r"kaykit_skeletons\KayKit_Skeletons_1.1_FREE\characters\fbx")
    anims = os.path.join(DL, r"kaykit_anims\KayKit_Character_Animations_1.1\Animations\fbx\Rig_Medium")
    dest = "/Game/TD/Art/Skeletons"
    skel = None
    for name in ["Skeleton_Minion", "Skeleton_Rogue", "Skeleton_Warrior", "Skeleton_Mage"]:
        ui = unreal.FbxImportUI()
        ui.import_mesh = True
        ui.import_as_skeletal = True
        ui.mesh_type_to_import = unreal.FBXImportType.FBXIT_SKELETAL_MESH
        ui.import_animations = False
        ui.import_materials = True
        ui.import_textures = True
        ui.create_physics_asset = False
        if skel:
            ui.skeleton = skel
        t = unreal.AssetImportTask()
        t.filename = os.path.join(chars, name + ".fbx")
        t.destination_path = dest
        t.destination_name = name
        t.automated = True
        t.save = True
        t.replace_existing = True
        t.options = ui
        at.import_asset_tasks([t])
        print(name, list(t.imported_object_paths))
        unreal.EditorAssetLibrary.save_directory(dest, only_if_is_dirty=False, recursive=True)
        if not skel:
            m = unreal.load_asset(dest + "/" + name)
            skel = m.skeleton
    for file in ["Rig_Medium_MovementBasic", "Rig_Medium_General", "Rig_Medium_CombatMelee"]:
        ui = unreal.FbxImportUI()
        ui.import_mesh = False
        ui.import_animations = True
        ui.import_as_skeletal = True
        ui.mesh_type_to_import = unreal.FBXImportType.FBXIT_ANIMATION
        ui.skeleton = skel
        t = unreal.AssetImportTask()
        t.filename = os.path.join(anims, file + ".fbx")
        t.destination_path = dest + "/Anims"
        t.automated = True
        t.save = True
        t.replace_existing = True
        t.options = ui
        at.import_asset_tasks([t])
        print(file, len(t.imported_object_paths), "anims")
    unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 1")


if PART in ("all", "static"):
    import_static()
def import_monsters():
    # Quaternius "Lowpoly Animated Monsters": every file has its own skeleton with the clips embedded.
    unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
    src = os.path.join(DL, r"quaternius_itch\FBX")
    for name in ["Bat", "Dragon", "Skeleton", "Slime"]:
        ui = unreal.FbxImportUI()
        ui.import_mesh = True
        ui.import_as_skeletal = True
        ui.mesh_type_to_import = unreal.FBXImportType.FBXIT_SKELETAL_MESH
        ui.import_animations = True
        ui.import_materials = True
        ui.import_textures = True
        ui.create_physics_asset = False
        t = unreal.AssetImportTask()
        t.filename = os.path.join(src, name + ".fbx")
        t.destination_path = "/Game/TD/Art/Creatures/" + name
        t.destination_name = name
        t.automated = True
        t.save = True
        t.replace_existing = True
        t.options = ui
        at.import_asset_tasks([t])
        print(name, [p.split("/")[-1] for p in t.imported_object_paths])
    # The legacy importer does not always write skeletons and clips to disk; save the folder explicitly.
    unreal.EditorAssetLibrary.save_directory("/Game/TD/Art/Creatures", only_if_is_dirty=False, recursive=True)
    unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 1")


def import_textures():
    # Poly Haven CC0 ground textures (1K). The normal maps are OpenGL-style, so flip green for UE.
    src = os.path.join(DL, "polyhaven")
    tasks = []
    for f in sorted(os.listdir(src)):
        if f.lower().endswith(".jpg"):
            t = unreal.AssetImportTask()
            t.filename = os.path.join(src, f)
            t.destination_path = "/Game/TD/Art/Textures"
            t.destination_name = "T_" + f[:-4].replace("_1k", "")
            t.automated = True
            t.save = False
            t.replace_existing = True
            tasks.append(t)
    at.import_asset_tasks(tasks)
    for t in tasks:
        tex = unreal.load_asset("/Game/TD/Art/Textures/" + t.destination_name)
        if "_nor_" in t.destination_name:
            tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
            tex.set_editor_property("srgb", False)
            tex.set_editor_property("flip_green_channel", True)
        unreal.EditorAssetLibrary.save_loaded_asset(tex)
        print(t.destination_name)


if PART in ("all", "chars"):
    import_chars()
if PART in ("all", "monsters"):
    import_monsters()
if PART in ("all", "textures"):
    import_textures()


DETAIL_PACKS = {
    "Resources": r"kaykit_resources\KayKit_ResourceBits_1.0_FREE\Assets\fbx",
    "Forest": r"kaykit_forest\KayKit_Forest_Nature_Pack_1.0_FREE\Assets\fbx",
    "Builder": r"kaykit_builder\Models\objects\fbx",
    "Hexagon": r"kaykit_hexagon\KayKit_Medieval_Hexagon_Pack_1.0_FREE\Assets\fbx",
    "Survival": r"kenney_survival\Models\FBX format",
    "Town": r"kenney_town\Models\FBX format",
    # Modern kits for the crossover setting (medieval monsters x modern ruins).
    "Suburban": r"kenney_suburban\Models\FBX format",
    "Commercial": r"kenney_commercial\Models\FBX format",
    "Industrial": r"kenney_industrial\Models\FBX format",
    "Roads": r"kenney_roads\Models\FBX format",
    "Cars": r"kenney_cars\Models\FBX format",
    "Furniture": r"kenney_furniture\Models\FBX format",
    "Building": r"kenney_building\Models\FBX format",
    "Modular": r"kenney_modular\Models\FBX format",
}


def import_detail(pack):
    """Second wave of CC0 packs (KayKit Resource Bits / Forest / Medieval Builder / Medieval Hexagon, Kenney Survival / Fantasy Town)."""
    src = os.path.join(DL, DETAIL_PACKS[pack])
    tasks = []
    for root, _, files in os.walk(src):
        for f in sorted(files):
            if f.lower().endswith(".fbx"):
                t = unreal.AssetImportTask()
                t.filename = os.path.join(root, f)
                t.destination_path = "/Game/TD/Art/" + pack
                t.automated = True
                t.save = True
                t.replace_existing = True
                tasks.append(t)
    at.import_asset_tasks(tasks)
    unreal.EditorAssetLibrary.save_directory("/Game/TD/Art/" + pack, only_if_is_dirty=False, recursive=True)
    print(pack, len(tasks), "files ->", len(unreal.EditorAssetLibrary.list_assets("/Game/TD/Art/" + pack)), "assets")


if PART in DETAIL_PACKS:
    import_detail(PART)
