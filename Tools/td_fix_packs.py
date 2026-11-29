# Normalises freshly imported packs: file normals instead of recomputed ones, and every material slot mapped
# onto an M_TD_Atlas instance (one per source texture or flat colour) so lighting and hit effects are consistent.
# Set FIX_PACKS = ["Resources", ...] before running; default is every pack from the second and third waves.
import unreal

EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
sme = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
atlas = EAL.load_asset("/Game/TD/Materials/M_TD_Atlas")
white = EAL.load_asset("/Engine/EngineResources/WhiteSquareTexture")
PACKS = globals().get("FIX_PACKS", ["Resources", "Forest", "Builder", "Hexagon", "Survival", "Town", "Suburban", "Commercial", "Industrial", "Roads", "Vehicles"])


def srgb_to_linear(c):
    return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4


def source_of(mat):
    """(texture, colour) the imported material actually uses."""
    tex, col = None, None
    if isinstance(mat, unreal.MaterialInstanceConstant):
        for p in mat.texture_parameter_values:
            if p.parameter_value and "Diffuse" in str(p.parameter_info.name) or (p.parameter_value and "Base" in str(p.parameter_info.name)):
                tex = p.parameter_value
        for p in mat.vector_parameter_values:
            if "Diffuse" in str(p.parameter_info.name) or "Base" in str(p.parameter_info.name):
                col = p.parameter_value
    elif isinstance(mat, unreal.Material):
        n = MEL.get_material_property_input_node(mat, unreal.MaterialProperty.MP_BASE_COLOR)
        if isinstance(n, unreal.MaterialExpressionTextureSample):
            tex = n.get_editor_property("texture")
        elif isinstance(n, unreal.MaterialExpressionVectorParameter):
            col = n.get_editor_property("default_value")
        elif isinstance(n, unreal.MaterialExpressionConstant3Vector):
            col = n.get_editor_property("constant")
    return tex, col


def make_mi(folder, name, tex, tint):
    path = f"{folder}/{name}"
    mi = EAL.load_asset(path) if EAL.does_asset_exist(path) else tools.create_asset(name, folder, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, atlas)
    MEL.set_material_instance_texture_parameter_value(mi, "Tex", tex or white)
    MEL.set_material_instance_vector_parameter_value(mi, "Tint", unreal.LinearColor(*tint, 1))
    MEL.set_material_instance_scalar_parameter_value(mi, "Roughness", 0.75)
    EAL.save_loaded_asset(mi)
    return mi


for pack in PACKS:
    folder = f"/Game/TD/Art/{pack}"
    if not EAL.does_directory_exist(folder):
        continue
    cache = {}
    meshes = 0
    for p in EAL.list_assets(folder, recursive=False):
        a = EAL.load_asset(p)
        if not isinstance(a, unreal.StaticMesh):
            continue
        meshes += 1
        bs = sme.get_lod_build_settings(a, 0)
        changed = False
        if bs.recompute_normals:
            bs.recompute_normals = False
            sme.set_lod_build_settings(a, 0, bs)
            changed = True
        for i, slot in enumerate(a.static_materials):
            m = slot.material_interface
            if not m or m.get_name().startswith("MI_A_"):
                continue
            tex, col = source_of(m)
            if tex:
                key = ("t", tex.get_name())
                if key not in cache:
                    cache[key] = make_mi(folder, f"MI_A_{tex.get_name()}", tex, (1, 1, 1))
            else:
                c = col or unreal.LinearColor(0.8, 0.8, 0.8, 1)
                rgb = tuple(round(srgb_to_linear(x), 4) for x in (c.r, c.g, c.b))
                key = ("c",) + rgb
                if key not in cache:
                    cache[key] = make_mi(folder, f"MI_A_{m.get_name()}", None, rgb)
            a.set_material(i, cache[key])
            changed = True
        if changed:
            EAL.save_loaded_asset(a)
    print(pack, meshes, "meshes,", len(cache), "atlas materials")
