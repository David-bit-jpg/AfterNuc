# Builds M_TD_Atlas (texture x tint, plus emissive for hit flashes) and points every imported art mesh at it.
import unreal

MEL = unreal.MaterialEditingLibrary
EAL = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
ART = "/Game/TD/Art"


def expr(mat, cls, x, y, **props):
    e = MEL.create_material_expression(mat, cls, x, y)
    for k, v in props.items():
        e.set_editor_property(k, v)
    return e


def get_or_make(path, cls, factory):
    if EAL.does_asset_exist(path):
        return EAL.load_asset(path)
    folder, name = path.rsplit("/", 1)
    return tools.create_asset(name, folder, cls, factory)


# --- master material -----------------------------------------------------------------------
m = get_or_make("/Game/TD/Materials/M_TD_Atlas", unreal.Material, unreal.MaterialFactoryNew())
MEL.delete_all_material_expressions(m)
m.set_editor_property("used_with_skeletal_mesh", True)
m.set_editor_property("used_with_instanced_static_meshes", True)
tex = expr(m, unreal.MaterialExpressionTextureSampleParameter2D, -700, 0, parameter_name="Tex")
# FlipV = 1 samples (u, 1 - v): Kenney FBX files come in upside down through Interchange.
uv = expr(m, unreal.MaterialExpressionTextureCoordinate, -1500, 0)
mu = expr(m, unreal.MaterialExpressionComponentMask, -1300, -60, r=True, g=False, b=False, a=False)
mv = expr(m, unreal.MaterialExpressionComponentMask, -1300, 60, r=False, g=True, b=False, a=False)
MEL.connect_material_expressions(uv, "", mu, "")
MEL.connect_material_expressions(uv, "", mv, "")
inv = expr(m, unreal.MaterialExpressionOneMinus, -1150, 120)
MEL.connect_material_expressions(mv, "", inv, "")
flip = expr(m, unreal.MaterialExpressionScalarParameter, -1150, 220, parameter_name="FlipV", default_value=0.0)
lv = expr(m, unreal.MaterialExpressionLinearInterpolate, -1000, 60)
MEL.connect_material_expressions(mv, "", lv, "A")
MEL.connect_material_expressions(inv, "", lv, "B")
MEL.connect_material_expressions(flip, "", lv, "Alpha")
app = expr(m, unreal.MaterialExpressionAppendVector, -850, 0)
MEL.connect_material_expressions(mu, "", app, "A")
MEL.connect_material_expressions(lv, "", app, "B")
MEL.connect_material_expressions(app, "", tex, "UVs")
tint = expr(m, unreal.MaterialExpressionVectorParameter, -700, 250, parameter_name="Tint", default_value=unreal.LinearColor(1, 1, 1, 1))
mul = expr(m, unreal.MaterialExpressionMultiply, -400, 100)
MEL.connect_material_expressions(tex, "RGB", mul, "A")
MEL.connect_material_expressions(tint, "", mul, "B")
emis = expr(m, unreal.MaterialExpressionVectorParameter, -700, 400, parameter_name="EmissiveColor", default_value=unreal.LinearColor(0, 0, 0, 1))
MEL.connect_material_property(mul, "", unreal.MaterialProperty.MP_BASE_COLOR)
MEL.connect_material_property(emis, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
rough = expr(m, unreal.MaterialExpressionScalarParameter, -400, 300, parameter_name="Roughness", default_value=0.8)
MEL.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
spec = expr(m, unreal.MaterialExpressionConstant, -400, 400, r=0.3)
MEL.connect_material_property(spec, "", unreal.MaterialProperty.MP_SPECULAR)
MEL.recompile_material(m)
EAL.save_loaded_asset(m)

white = EAL.load_asset("/Engine/EngineResources/WhiteSquareTexture")


def make_mi(path, texture, tint=(1, 1, 1), emissive=(0, 0, 0), rough=0.8, flip=0.0):
    mi = get_or_make(path, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, m)
    MEL.set_material_instance_texture_parameter_value(mi, "Tex", texture or white)
    MEL.set_material_instance_vector_parameter_value(mi, "Tint", unreal.LinearColor(*tint, 1))
    MEL.set_material_instance_vector_parameter_value(mi, "EmissiveColor", unreal.LinearColor(*emissive, 1))
    MEL.set_material_instance_scalar_parameter_value(mi, "Roughness", rough)
    MEL.set_material_instance_scalar_parameter_value(mi, "FlipV", flip)
    EAL.save_loaded_asset(mi)
    return mi


def srgb_to_linear(c):
    return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4


def assign(folder, pick):
    n = 0
    for p in EAL.list_assets(folder, recursive=False):
        a = EAL.load_asset(p)
        if isinstance(a, unreal.StaticMesh):
            mats = a.static_materials
            for i, s in enumerate(mats):
                new = pick(s)
                if new:
                    a.set_material(i, new)
                    n += 1
            EAL.save_loaded_asset(a)
    print(folder, "slots reassigned:", n)


# Tower and castle kits: one shared palette texture each.
for kit in ["TowerKit", "CastleKit"]:
    mi = make_mi(f"{ART}/{kit}/MI_{kit}", EAL.load_asset(f"{ART}/{kit}/colormap"))
    assign(f"{ART}/{kit}", lambda s, mi=mi: mi)

# Nature kit: flat colours stored as sRGB; rebuild each as a proper linear tint.
nature_mis = {}
for p in EAL.list_assets(f"{ART}/NatureKit", recursive=False):
    a = EAL.load_asset(p)
    if isinstance(a, unreal.MaterialInstanceConstant) and not a.get_name().startswith("MI_"):
        c = None
        for v in a.vector_parameter_values:
            if str(v.parameter_info.name) == "DiffuseColor":
                c = v.parameter_value
        if c is None:
            continue
        lin = tuple(srgb_to_linear(x) for x in (c.r, c.g, c.b))
        nature_mis[a.get_name()] = make_mi(f"{ART}/NatureKit/MI_{a.get_name()}", None, lin, rough=0.9)
assign(f"{ART}/NatureKit", lambda s: nature_mis.get(s.material_interface.get_name()) if s.material_interface else None)

# Kenney's nature palette is teal; pull leaves, grass and stone toward a medieval meadow (sRGB hex).
NATURE_OVERRIDES = {
    "leafsGreen": 0x5DA147, "leafsDark": 0x3B7A36, "grass": 0x6BB04A,
    "stone": 0xB3AFA4, "stoneDark": 0x8A867C,
}
for name, hexv in NATURE_OVERRIDES.items():
    mi = EAL.load_asset(f"{ART}/NatureKit/MI_{name}")
    if mi:
        rgb = [srgb_to_linear(((hexv >> sh) & 255) / 255.0) for sh in (16, 8, 0)]
        MEL.set_material_instance_vector_parameter_value(mi, "Tint", unreal.LinearColor(*rgb, 1))
        EAL.save_loaded_asset(mi)

# Skeleton characters: import their texture and give them the atlas material (tint/emissive drive hit flash + frost).
skel_tex_path = f"{ART}/Skeletons/skeleton_texture"
if not EAL.does_asset_exist(skel_tex_path):
    t = unreal.AssetImportTask()
    t.filename = r"D:\GameDev\downloads\kaykit_skeletons\KayKit_Skeletons_1.1_FREE\characters\fbx\skeleton_texture.png"
    t.destination_path = f"{ART}/Skeletons"
    t.automated = True
    t.save = True
    t.replace_existing = True
    tools.import_asset_tasks([t])
skel_mi = make_mi(f"{ART}/Skeletons/MI_Skeleton", EAL.load_asset(skel_tex_path), rough=0.7, )
glow_mi = make_mi(f"{ART}/Skeletons/MI_SkeletonGlow", None, (0.2, 0.9, 1.0), (0.6, 3.0, 4.0))
for name in ["Skeleton_Minion", "Skeleton_Rogue", "Skeleton_Warrior", "Skeleton_Mage"]:
    sk = EAL.load_asset(f"{ART}/Skeletons/{name}")
    mats = []
    for s in sk.materials:
        mats.append(unreal.SkeletalMaterial(material_interface=glow_mi if str(s.material_slot_name) == "Glow" else skel_mi,
                                            material_slot_name=s.material_slot_name, uv_channel_data=s.uv_channel_data))
    sk.set_editor_property("materials", mats)
    print(name, [m.material_interface.get_name() for m in sk.materials])
    EAL.save_loaded_asset(sk)
# Interchange recomputes normals on these FBX files and gets them inverted; use the file's own normals.
sme = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
for kit in ["TowerKit", "CastleKit", "NatureKit"]:
    for p in EAL.list_assets(f"{ART}/{kit}", recursive=False):
        a = EAL.load_asset(p)
        if isinstance(a, unreal.StaticMesh):
            bs = sme.get_lod_build_settings(a, 0)
            if bs.recompute_normals:
                bs.recompute_normals = False
                sme.set_lod_build_settings(a, 0, bs)
                EAL.save_loaded_asset(a)
# --- Quaternius monsters: swap their flat colours for atlas instances (so hit flash / frost work) ---
for kit in ["Bat", "Dragon", "Skeleton", "Slime"]:
    folder = f"{ART}/Creatures/{kit}"
    if not EAL.does_directory_exist(folder):
        continue
    made = {}
    for p in EAL.list_assets(folder, recursive=False):
        a = EAL.load_asset(p)
        if isinstance(a, unreal.Material):
            n = MEL.get_material_property_input_node(a, unreal.MaterialProperty.MP_BASE_COLOR)
            c = n.get_editor_property("default_value") if isinstance(n, unreal.MaterialExpressionVectorParameter) else unreal.LinearColor(1, 1, 1, 1)
            glow = (c.r * 2, c.g * 2, c.b * 2) if a.get_name().startswith("Eyes") else (0, 0, 0)
            made[a.get_name()] = make_mi(f"{folder}/MI_{a.get_name()}", None, (c.r, c.g, c.b), glow, rough=0.75)
    for p in EAL.list_assets(folder, recursive=False):
        a = EAL.load_asset(p)
        if isinstance(a, unreal.SkeletalMesh):
            mats = []
            for sm in a.materials:
                src = sm.material_interface.get_name() if sm.material_interface else ""
                mats.append(unreal.SkeletalMaterial(material_interface=made.get(src, sm.material_interface),
                                                    material_slot_name=sm.material_slot_name, uv_channel_data=sm.uv_channel_data))
            a.set_editor_property("materials", mats)
            EAL.save_loaded_asset(a)
            print(kit, a.get_name(), [m.material_interface.get_name() for m in a.materials])


# --- Poly Haven ground + road ------------------------------------------------------------------
TEX = f"{ART}/Textures"
if EAL.does_asset_exist(f"{TEX}/T_leafy_grass_diff"):
    T = lambda n: EAL.load_asset(f"{TEX}/{n}")

    def world_uv(mat, tile, x, y):
        wp = expr(mat, unreal.MaterialExpressionWorldPosition, x - 400, y)
        mask = expr(mat, unreal.MaterialExpressionComponentMask, x - 250, y, r=True, g=True, b=False, a=False)
        MEL.connect_material_expressions(wp, "", mask, "")
        div = expr(mat, unreal.MaterialExpressionDivide, x - 100, y)
        MEL.connect_material_expressions(mask, "", div, "A")
        MEL.connect_material_expressions(expr(mat, unreal.MaterialExpressionConstant, x - 250, y + 100, r=tile), "", div, "B")
        return div, wp

    def sample(mat, tex, uv, x, y, normal=False):
        e = expr(mat, unreal.MaterialExpressionTextureSample, x, y, texture=tex,
                 sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL if normal else unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
        MEL.connect_material_expressions(uv, "", e, "UVs")
        return e

    # Ground: grass with large dirt patches, brightened toward the low-poly palette.
    g = get_or_make("/Game/TD/Materials/M_TD_Ground", unreal.Material, unreal.MaterialFactoryNew())
    MEL.delete_all_material_expressions(g)
    uv, wp = world_uv(g, 420.0, -1200, 0)
    uv2, _ = world_uv(g, 300.0, -1200, 500)
    grass = sample(g, T("T_leafy_grass_diff"), uv, -800, -200)
    grassn = sample(g, T("T_leafy_grass_nor_gl"), uv, -800, 50, True)
    dirt = sample(g, T("T_dirt_diff"), uv2, -800, 300)
    dirtn = sample(g, T("T_dirt_nor_gl"), uv2, -800, 550, True)
    noise = expr(g, unreal.MaterialExpressionNoise, -800, 800, scale=0.0009, levels=3, output_min=0.0, output_max=1.0)
    MEL.connect_material_expressions(wp, "", noise, "Position")
    # Sharpen the noise into patches: saturate((n - 0.62) * 6)
    sub = expr(g, unreal.MaterialExpressionSubtract, -600, 800)
    MEL.connect_material_expressions(noise, "", sub, "A")
    MEL.connect_material_expressions(expr(g, unreal.MaterialExpressionConstant, -700, 900, r=0.8), "", sub, "B")
    mul = expr(g, unreal.MaterialExpressionMultiply, -450, 800)
    MEL.connect_material_expressions(sub, "", mul, "A")
    MEL.connect_material_expressions(expr(g, unreal.MaterialExpressionConstant, -550, 900, r=6.0), "", mul, "B")
    sat = expr(g, unreal.MaterialExpressionSaturate, -300, 800)
    MEL.connect_material_expressions(mul, "", sat, "")
    tint = expr(g, unreal.MaterialExpressionConstant3Vector, -600, -350, constant=unreal.LinearColor(0.72, 1.0, 0.42, 1))
    gt = expr(g, unreal.MaterialExpressionMultiply, -450, -200)
    MEL.connect_material_expressions(grass, "RGB", gt, "A")
    MEL.connect_material_expressions(tint, "", gt, "B")
    col = expr(g, unreal.MaterialExpressionLinearInterpolate, -250, 0)
    MEL.connect_material_expressions(gt, "", col, "A")
    dirt_warm = expr(g, unreal.MaterialExpressionMultiply, -450, 300)
    MEL.connect_material_expressions(dirt, "RGB", dirt_warm, "A")
    MEL.connect_material_expressions(expr(g, unreal.MaterialExpressionConstant3Vector, -600, 420, constant=unreal.LinearColor(1.45, 1.2, 0.85, 1)), "", dirt_warm, "B")
    MEL.connect_material_expressions(dirt_warm, "", col, "B")
    MEL.connect_material_expressions(sat, "", col, "Alpha")
    nrm = expr(g, unreal.MaterialExpressionLinearInterpolate, -250, 300)
    MEL.connect_material_expressions(grassn, "RGB", nrm, "A")
    MEL.connect_material_expressions(dirtn, "RGB", nrm, "B")
    MEL.connect_material_expressions(sat, "", nrm, "Alpha")
    MEL.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(nrm, "", unreal.MaterialProperty.MP_NORMAL)
    MEL.connect_material_property(expr(g, unreal.MaterialExpressionConstant, -250, 500, r=0.95), "", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.connect_material_property(expr(g, unreal.MaterialExpressionConstant, -250, 600, r=0.15), "", unreal.MaterialProperty.MP_SPECULAR)
    MEL.recompile_material(g)
    EAL.save_loaded_asset(g)

    # Road: world-aligned cobblestones, so instanced road segments join without seams.
    r = get_or_make("/Game/TD/Materials/M_TD_Road", unreal.Material, unreal.MaterialFactoryNew())
    MEL.delete_all_material_expressions(r)
    r.set_editor_property("used_with_instanced_static_meshes", True)
    uv, _ = world_uv(r, 260.0, -900, 0)
    c = sample(r, T("T_cobblestone_floor_01_diff"), uv, -500, -100)
    n = sample(r, T("T_cobblestone_floor_01_nor_gl"), uv, -500, 200, True)
    warm = expr(r, unreal.MaterialExpressionMultiply, -250, -100)
    MEL.connect_material_expressions(c, "RGB", warm, "A")
    MEL.connect_material_expressions(expr(r, unreal.MaterialExpressionConstant3Vector, -400, -250, constant=unreal.LinearColor(1.25, 1.1, 0.9, 1)), "", warm, "B")
    MEL.connect_material_property(warm, "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(n, "RGB", unreal.MaterialProperty.MP_NORMAL)
    MEL.connect_material_property(expr(r, unreal.MaterialExpressionConstant, -250, 300, r=0.85), "", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.recompile_material(r)
    EAL.save_loaded_asset(r)
    print("ground + road materials ok")
print("done")
