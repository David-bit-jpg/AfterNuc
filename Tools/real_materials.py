# M_OW_Real: world-aligned photo textures (Poly Haven) on procedural boxes, with per-instance tint and the
# Zomboid cutaway. One material instance per surface type: MI_Real_<Surface>.
import unreal

MEL = unreal.MaterialEditingLibrary
EAL = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
F = "/Game/TD/Art/Real"
TEX = F + "/Textures"
mpc = EAL.load_asset("/Game/World/Materials/MPC_Cutaway")


def expr(m, cls, x, y, **props):
    e = MEL.create_material_expression(m, cls, x, y)
    for k, v in props.items():
        e.set_editor_property(k, v)
    return e


def custom(m, x, y, code, inputs, out):
    c = expr(m, unreal.MaterialExpressionCustom, x, y, code=code, output_type=out)
    ins = []
    for n in inputs:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", n)
        ins.append(ci)
    c.set_editor_property("inputs", ins)
    return c


path = "/Game/World/Materials/M_OW_Real"
m = EAL.load_asset(path) if EAL.does_asset_exist(path) else tools.create_asset("M_OW_Real", "/Game/World/Materials", unreal.Material, unreal.MaterialFactoryNew())
MEL.delete_all_material_expressions(m)
m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
m.set_editor_property("used_with_instanced_static_meshes", True)
m.set_editor_property("tangent_space_normal", False)

white = EAL.load_asset("/Engine/EngineResources/WhiteSquareTexture")
flatn = EAL.load_asset("/Engine/EngineMaterials/DefaultNormal")
base = expr(m, unreal.MaterialExpressionTextureObjectParameter, -1600, -300, parameter_name="BaseTex", texture=white)
nor = expr(m, unreal.MaterialExpressionTextureObjectParameter, -1600, -100, parameter_name="NormalTex", texture=flatn,
           sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
rough = expr(m, unreal.MaterialExpressionTextureObjectParameter, -1600, 100, parameter_name="RoughTex", texture=white,
             sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE)
tile = expr(m, unreal.MaterialExpressionScalarParameter, -1600, 300, parameter_name="TileCm", default_value=200.0)
wp = expr(m, unreal.MaterialExpressionWorldPosition, -1600, 400)
vn = expr(m, unreal.MaterialExpressionVertexNormalWS, -1600, 500)

# Dominant-axis box projection: crisp on walls and floors, no triplanar smearing.
PROJ = """
float3 a = abs(N);
float2 uv; float3 T; float3 B;
if (a.z >= a.x && a.z >= a.y) { uv = P.xy; T = float3(1,0,0); B = float3(0,1,0); }
else if (a.x >= a.y)          { uv = float2(P.y, -P.z); T = float3(0,1,0); B = float3(0,0,-1); }
else                          { uv = float2(P.x, -P.z); T = float3(1,0,0); B = float3(0,0,-1); }
uv /= Tile;
"""
col = custom(m, -1200, -300, PROJ + "return Texture2DSample(Tex, TexSampler, uv).rgb;", ["Tex", "P", "N", "Tile"], unreal.CustomMaterialOutputType.CMOT_FLOAT3)
nrm = custom(m, -1200, -100, PROJ + """
float2 t = Texture2DSample(Tex, TexSampler, uv).xy * 2.0 - 1.0;
float tz = sqrt(saturate(1.0 - dot(t, t)));
return normalize(N * tz + T * t.x * Strength - B * t.y * Strength);""", ["Tex", "P", "N", "Tile", "Strength"], unreal.CustomMaterialOutputType.CMOT_FLOAT3)
rgh = custom(m, -1200, 100, PROJ + "return Texture2DSample(Tex, TexSampler, uv).r;", ["Tex", "P", "N", "Tile"], unreal.CustomMaterialOutputType.CMOT_FLOAT1)
for node, tex in ((col, base), (nrm, nor), (rgh, rough)):
    MEL.connect_material_expressions(tex, "", node, "Tex")
    MEL.connect_material_expressions(wp, "", node, "P")
    MEL.connect_material_expressions(vn, "", node, "N")
    MEL.connect_material_expressions(tile, "", node, "Tile")
MEL.connect_material_expressions(expr(m, unreal.MaterialExpressionScalarParameter, -1600, 600, parameter_name="NormalStrength", default_value=1.0), "", nrm, "Strength")

# Per-instance tint (custom data 0..2) times the surface's base tint.
cd = [expr(m, unreal.MaterialExpressionPerInstanceCustomData, -1600, 700 + i * 80, data_index=i) for i in range(3)]
rg = expr(m, unreal.MaterialExpressionAppendVector, -1400, 720)
MEL.connect_material_expressions(cd[0], "", rg, "A")
MEL.connect_material_expressions(cd[1], "", rg, "B")
rgb = expr(m, unreal.MaterialExpressionAppendVector, -1300, 760)
MEL.connect_material_expressions(rg, "", rgb, "A")
MEL.connect_material_expressions(cd[2], "", rgb, "B")
basetint = expr(m, unreal.MaterialExpressionVectorParameter, -1300, 860, parameter_name="SurfaceTint", default_value=unreal.LinearColor(1, 1, 1, 1))
# UseInstanceTint = 0 for plain mesh actors (sprite baking), where per-instance custom data reads as zero.
use_it = expr(m, unreal.MaterialExpressionScalarParameter, -1300, 960, parameter_name="UseInstanceTint", default_value=1.0)
it = expr(m, unreal.MaterialExpressionLinearInterpolate, -1100, 800)
MEL.connect_material_expressions(expr(m, unreal.MaterialExpressionConstant3Vector, -1300, 1040, constant=unreal.LinearColor(1, 1, 1, 1)), "", it, "A")
MEL.connect_material_expressions(rgb, "", it, "B")
MEL.connect_material_expressions(use_it, "", it, "Alpha")
t1 = expr(m, unreal.MaterialExpressionMultiply, -900, -300)
MEL.connect_material_expressions(col, "", t1, "A")
MEL.connect_material_expressions(it, "", t1, "B")
t2 = expr(m, unreal.MaterialExpressionMultiply, -750, -280)
MEL.connect_material_expressions(t1, "", t2, "A")
MEL.connect_material_expressions(basetint, "", t2, "B")
MEL.connect_material_property(t2, "", unreal.MaterialProperty.MP_BASE_COLOR)
MEL.connect_material_property(nrm, "", unreal.MaterialProperty.MP_NORMAL)
rmul = expr(m, unreal.MaterialExpressionMultiply, -900, 100)
MEL.connect_material_expressions(rgh, "", rmul, "A")
MEL.connect_material_expressions(expr(m, unreal.MaterialExpressionScalarParameter, -1100, 200, parameter_name="RoughMul", default_value=1.0), "", rmul, "B")
MEL.connect_material_property(rmul, "", unreal.MaterialProperty.MP_ROUGHNESS)
MEL.connect_material_property(expr(m, unreal.MaterialExpressionConstant, -900, 200, r=0.25), "", unreal.MaterialProperty.MP_SPECULAR)

# Cutaway (same as M_OW_Cutaway).
op = custom(m, -1200, 1000, """
float3 v = P - Player.xyz;
float d = dot(v, -Fwd.xyz);
float L = length(v + Fwd.xyz * d);
float cut = saturate((R - L) / 140.0) * saturate(d / 40.0) * saturate((P.z - Player.z - 70.0) / 30.0);
float inside = HMin.w * step(HMin.x, P.x) * step(P.x, HMax.x) * step(HMin.y, P.y) * step(P.y, HMax.y) * step(Player.z + 290.0, P.z);
float a = 1.0 - max(cut, inside);
float2 sp = Parameters.SvPosition.xy;
float n = frac(52.9829189 * frac(dot(sp, float2(0.06711056, 0.00583715))));
return a + 0.5 - n;""", ["P", "Player", "Fwd", "R", "HMin", "HMax"], unreal.CustomMaterialOutputType.CMOT_FLOAT1)
MEL.connect_material_expressions(wp, "", op, "P")
for i, (pin, name) in enumerate([("Player", "PlayerPos"), ("Fwd", "CamFwd"), ("R", "CutRadius"), ("HMin", "HideMin"), ("HMax", "HideMax")]):
    MEL.connect_material_expressions(expr(m, unreal.MaterialExpressionCollectionParameter, -1600, 1000 + i * 80, collection=mpc, parameter_name=name), "", op, pin)
MEL.connect_material_property(op, "", unreal.MaterialProperty.MP_OPACITY_MASK)
MEL.recompile_material(m)
EAL.save_loaded_asset(m)

# Surface instances. Index order must match ERealSurface in OWTown.cpp.
SURF = [
    ("Paint", "painted_plaster_wall", 260.0, (1.15, 1.15, 1.15), 1.0),
    ("Siding", "weathered_plank_siding", 220.0, (2.6, 2.6, 2.6), 1.0),
    ("Brick", "brick_wall_001", 240.0, (1.0, 1.0, 1.0), 1.0),
    ("Wood", "wood_floor_worn", 220.0, (1.0, 1.0, 1.0), 1.0),
    ("Tile", "floor_tiles_02", 160.0, (1.0, 1.0, 1.0), 1.0),
    ("Carpet", "dirty_carpet", 220.0, (2.2, 2.2, 2.2), 1.0),
    ("Shingle", "grey_roof_tiles", 260.0, (1.0, 1.0, 1.0), 1.0),
    ("Concrete", "brushed_concrete", 320.0, (1.0, 1.0, 1.0), 1.0),
    ("Flat", None, 100.0, (1.0, 1.0, 1.0), 0.6),
    ("Planks", "brown_planks_05", 220.0, (1.0, 1.0, 1.0), 1.0),
    ("BathTile", "floor_tiles_02", 120.0, (0.85, 0.92, 1.0), 1.0),
    ("ClayRoof", "clay_roof_tiles", 260.0, (1.0, 1.0, 1.0), 1.0),
    ("Block", "concrete_block_wall", 260.0, (1.0, 1.0, 1.0), 1.0),
    ("Plaster", "grey_plaster", 300.0, (1.1, 1.1, 1.1), 1.0),
    ("Asphalt", "asphalt_02", 300.0, (0.9, 0.9, 0.9), 1.0),
    ("Sidewalk", "concrete_pavement", 240.0, (1.0, 1.0, 1.0), 1.0),
    ("Grass", "/Game/TD/Art/Textures/T_leafy_grass", 300.0, (0.75, 0.9, 0.5), 1.0),
    ("Dirt", "/Game/TD/Art/Textures/T_dirt", 260.0, (1.1, 1.0, 0.85), 1.0),
    # 11-29 textured-everything pass (tints chosen from each texture's measured average colour)
    ("Enamel", "metal_plate_02", 120.0, (2.6, 2.9, 3.5), 0.7),        # white painted metal (appliances)
    ("Steel", "metal_plate_02", 120.0, (1.6, 1.75, 2.05), 0.8),
    ("EnamelDark", "metal_plate_02", 120.0, (0.36, 0.41, 0.5), 0.8),
    ("RustPaint", "rusty_painted_metal", 160.0, (1.0, 1.0, 1.0), 1.0),
    ("GreenRust", "green_metal_rust", 160.0, (1.0, 1.0, 1.0), 1.0),
    ("Corrugated", "corrugated_iron", 200.0, (1.0, 1.0, 1.0), 1.0),
    ("MetalPlate", "metal_plate", 160.0, (1.6, 1.8, 2.4), 1.0),
    ("Fabric", "fabric_pattern_07", 80.0, (1.0, 1.0, 1.0), 1.0),
    ("Leather", "brown_leather", 100.0, (1.0, 1.0, 1.0), 1.0),
    ("Denim", "denim_fabric", 60.0, (1.0, 1.0, 1.0), 1.0),
]
for name, asset, tile_cm, tint, rmul in SURF:
    p = f"{F}/MI_Real_{name}"
    mi = EAL.load_asset(p) if EAL.does_asset_exist(p) else tools.create_asset(f"MI_Real_{name}", F, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, m)
    if asset:
        base = asset if asset.startswith("/") else f"{TEX}/T_{asset}"
        MEL.set_material_instance_texture_parameter_value(mi, "BaseTex", EAL.load_asset(base + "_diff") or EAL.load_asset(base + "_diffuse") or EAL.load_asset(base + "_albedo"))
        MEL.set_material_instance_texture_parameter_value(mi, "NormalTex", EAL.load_asset(base + "_nor_gl"))
        if EAL.does_asset_exist(base + "_rough"):
            MEL.set_material_instance_texture_parameter_value(mi, "RoughTex", EAL.load_asset(base + "_rough"))
    MEL.set_material_instance_scalar_parameter_value(mi, "TileCm", tile_cm)
    MEL.set_material_instance_scalar_parameter_value(mi, "RoughMul", rmul)
    MEL.set_material_instance_vector_parameter_value(mi, "SurfaceTint", unreal.LinearColor(*tint, 1))
    EAL.save_loaded_asset(mi)
    # Bake variant for the sprite baker.
    bp = f"{F}/MI_Real_{name}_Bake"
    bmi = EAL.load_asset(bp) if EAL.does_asset_exist(bp) else tools.create_asset(f"MI_Real_{name}_Bake", F, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(bmi, mi)
    MEL.set_material_instance_scalar_parameter_value(bmi, "UseInstanceTint", 0.0)
    EAL.save_loaded_asset(bmi)
print("real materials:", len(SURF))
