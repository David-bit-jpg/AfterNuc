# Underground materials: M_PixelRock_v1 (world-projected pixel tile x per-instance brightness, custom data 0) and one
# instance per tile, MI_PxR_<tile>. The underground layers set brightness per rock block / floor cell for darkness.
import os
import unreal

EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
TILES = os.path.join(ROOT, "Art", "PixelTex", "tiles")
F = "/Game/Pixel3D"
NAMES = ["rock", "deeprock", "ore", "radrock", "crystal", "dirt", "concrete", "metal", "steel"]

unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level("/Game/Sprites/Maps/SpriteBake")   # nothing using them on screen


def tile(name):
    t = unreal.AssetImportTask()
    t.filename = os.path.join(TILES, name + ".png")
    t.destination_path = f"{F}/Tex"
    t.destination_name = "T_Tile_" + name
    t.automated, t.replace_existing, t.save = True, True, False
    tools.import_asset_tasks([t])
    tex = EAL.load_asset(f"{F}/Tex/T_Tile_{name}")
    tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)
    tex.set_editor_property("srgb", True)
    tex.set_editor_property("filter", unreal.TextureFilter.TF_BILINEAR)
    tex.set_editor_property("never_stream", True)
    EAL.save_loaded_asset(tex)
    return tex


p = f"{F}/Mat/M_PixelRock_v1"
if EAL.does_asset_exist(p):
    m = EAL.load_asset(p)
else:
    m = tools.create_asset("M_PixelRock_v1", f"{F}/Mat", unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property("used_with_instanced_static_meshes", True)

    def node(cls, x, y, **kw):
        e = MEL.create_material_expression(m, cls, x, y)
        for k, v in kw.items():
            e.set_editor_property(k, v)
        return e
    tex = node(unreal.MaterialExpressionTextureObjectParameter, -1200, -200, parameter_name="Tex", texture=EAL.load_asset("/Engine/EngineResources/WhiteSquareTexture"))
    size = node(unreal.MaterialExpressionScalarParameter, -1200, 0, parameter_name="TexSize", default_value=128.0)
    tint = node(unreal.MaterialExpressionVectorParameter, -1200, 100, parameter_name="Tint", default_value=unreal.LinearColor(1, 1, 1, 1))
    wp = node(unreal.MaterialExpressionWorldPosition, -1200, 220)
    nw = node(unreal.MaterialExpressionVertexNormalWS, -1200, 300)
    br = node(unreal.MaterialExpressionPerInstanceCustomData, -1200, 380, data_index=0)
    c = node(unreal.MaterialExpressionCustom, -600, 0, output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT3, code="""
float3 an = abs(N);
float2 p = (an.z >= an.x && an.z >= an.y) ? WP.xy : (an.x >= an.y ? float2(WP.y, -WP.z) : float2(WP.x, -WP.z));
float2 uv = p / 100.0;
float2 sz = float2(TexSize, TexSize);
float2 px = uv * sz;
float2 fw = max(abs(ddx(px)) + abs(ddy(px)), 1e-4);
float2 seam = floor(px + 0.5);
px = seam + clamp((px - seam) / fw, -0.5, 0.5);
float3 c = Texture2DSampleGrad(Tex, TexSampler, px / sz, ddx(uv) * 0.5, ddy(uv) * 0.5).rgb * Tint;
// Side faces a touch darker than tops, so blocks read as raised rock from above.
if (an.z < 0.5) c *= 0.62;
return c * Bright;""")
    ins = []
    for n in ["Tex", "TexSize", "Tint", "WP", "N", "Bright"]:
        ci = unreal.CustomInput(); ci.set_editor_property("input_name", n); ins.append(ci)
    c.set_editor_property("inputs", ins)
    for n, e in [("Tex", tex), ("TexSize", size), ("Tint", tint), ("WP", wp), ("N", nw), ("Bright", br)]:
        MEL.connect_material_expressions(e, "", c, n)
    MEL.connect_material_property(c, "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(node(unreal.MaterialExpressionConstant, -300, 200, r=0.9), "", unreal.MaterialProperty.MP_ROUGHNESS)
    sp = node(unreal.MaterialExpressionMultiply, -300, 300)
    MEL.connect_material_expressions(node(unreal.MaterialExpressionConstant, -500, 300, r=0.2), "", sp, "A")
    MEL.connect_material_expressions(br, "", sp, "B")
    MEL.connect_material_property(sp, "", unreal.MaterialProperty.MP_SPECULAR)
    MEL.recompile_material(m)
    EAL.save_loaded_asset(m)

for n in NAMES:
    t = tile(n)
    ip = f"{F}/Mat/MI_PxR_{n}"
    mi = EAL.load_asset(ip) if EAL.does_asset_exist(ip) else tools.create_asset(f"MI_PxR_{n}", f"{F}/Mat", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, m)
    MEL.set_material_instance_texture_parameter_value(mi, "Tex", t)
    MEL.set_material_instance_scalar_parameter_value(mi, "TexSize", float(t.blueprint_get_size_x()))
    EAL.save_loaded_asset(mi)
print("rock materials ok:", len(NAMES))
