# Open-world materials: M_OW_Ground (5 ground layers blended by a mask texture) and M_OW_Water.
import unreal

MEL = unreal.MaterialEditingLibrary
EAL = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
FOLDER = "/Game/World/Materials"
TEX = "/Game/TD/Art/Textures"


def get_mat(name):
    path = f"{FOLDER}/{name}"
    if EAL.does_asset_exist(path):
        m = EAL.load_asset(path)
        MEL.delete_all_material_expressions(m)
        return m
    return tools.create_asset(name, FOLDER, unreal.Material, unreal.MaterialFactoryNew())


def expr(m, cls, x, y, **props):
    e = MEL.create_material_expression(m, cls, x, y)
    for k, v in props.items():
        e.set_editor_property(k, v)
    return e


def const(m, v, x, y):
    return expr(m, unreal.MaterialExpressionConstant, x, y, r=v)


def vec(m, rgb, x, y):
    return expr(m, unreal.MaterialExpressionConstant3Vector, x, y, constant=unreal.LinearColor(*rgb, 1))


def mul(m, a, b, x, y, a_out="", b_out=""):
    e = expr(m, unreal.MaterialExpressionMultiply, x, y)
    MEL.connect_material_expressions(a, a_out, e, "A")
    MEL.connect_material_expressions(b, b_out, e, "B")
    return e


def lerp(m, a, b, alpha, x, y, a_out="", b_out="", alpha_out=""):
    e = expr(m, unreal.MaterialExpressionLinearInterpolate, x, y)
    MEL.connect_material_expressions(a, a_out, e, "A")
    MEL.connect_material_expressions(b, b_out, e, "B")
    MEL.connect_material_expressions(alpha, alpha_out, e, "Alpha")
    return e


def world_xy(m, x, y):
    wp = expr(m, unreal.MaterialExpressionWorldPosition, x, y)
    xy = expr(m, unreal.MaterialExpressionComponentMask, x + 150, y, r=True, g=True, b=False, a=False)
    MEL.connect_material_expressions(wp, "", xy, "")
    return wp, xy


def tile(m, xy, size, x, y):
    d = expr(m, unreal.MaterialExpressionDivide, x, y)
    MEL.connect_material_expressions(xy, "", d, "A")
    MEL.connect_material_expressions(const(m, size, x - 120, y + 60), "", d, "B")
    return d


def tex(m, name, uv, x, y, normal=False):
    e = expr(m, unreal.MaterialExpressionTextureSample, x, y, texture=EAL.load_asset(f"{TEX}/{name}"),
             sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL if normal else unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    MEL.connect_material_expressions(uv, "", e, "UVs")
    return e


# --- Ground -----------------------------------------------------------------------------------
m = get_mat("M_OW_Ground")
wp, xy = world_xy(m, -2400, 0)
# Mask UV = (xy + half) / (2 * half)
half = expr(m, unreal.MaterialExpressionScalarParameter, -2400, 300, parameter_name="MapHalfSize", default_value=12000.0)
add = expr(m, unreal.MaterialExpressionAdd, -2100, 200)
MEL.connect_material_expressions(xy, "", add, "A")
MEL.connect_material_expressions(half, "", add, "B")
two = mul(m, half, const(m, 2.0, -2250, 400), -2100, 350)
muv = expr(m, unreal.MaterialExpressionDivide, -1950, 250)
MEL.connect_material_expressions(add, "", muv, "A")
MEL.connect_material_expressions(two, "", muv, "B")
mask = expr(m, unreal.MaterialExpressionTextureSampleParameter2D, -1750, 250, parameter_name="Mask",
            sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)  # runtime mask is linear; default texture is sRGB
MEL.connect_material_expressions(muv, "", mask, "UVs")

uv_g = tile(m, xy, 420.0, -1800, -600)
uv_d = tile(m, xy, 320.0, -1800, -300)
uv_c = tile(m, xy, 240.0, -1800, 700)
grass = tex(m, "T_leafy_grass_diff", uv_g, -1500, -700)
grassn = tex(m, "T_leafy_grass_nor_gl", uv_g, -1500, -500, True)
dirt = tex(m, "T_dirt_diff", uv_d, -1500, -300)
dirtn = tex(m, "T_dirt_nor_gl", uv_d, -1500, -100, True)
cob = tex(m, "T_cobblestone_floor_01_diff", uv_c, -1500, 700)
cobn = tex(m, "T_cobblestone_floor_01_nor_gl", uv_c, -1500, 900, True)

# Large-scale colour variation so meadows are not one flat green.
nz = expr(m, unreal.MaterialExpressionNoise, -1500, 1200, scale=0.0006, levels=3, output_min=0.0, output_max=1.0)
MEL.connect_material_expressions(wp, "", nz, "Position")
var = lerp(m, const(m, 0.82, -1300, 1150), const(m, 1.12, -1300, 1250), nz, -1150, 1200)

grass_c = mul(m, mul(m, grass, vec(m, (0.72, 1.0, 0.42), -1300, -800), -1150, -720, "RGB"), var, -1000, -700)
forest_c = mul(m, lerp(m, grass, dirt, const(m, 0.35, -1300, -450), -1150, -500, "RGB", "RGB"), vec(m, (0.42, 0.62, 0.3), -1300, -380), -1000, -450)
dirt_c = mul(m, dirt, vec(m, (1.35, 1.12, 0.82), -1300, -250), -1000, -250, "RGB")
sand_c = mul(m, dirt, vec(m, (2.1, 1.85, 1.35), -1300, 100), -1000, 100, "RGB")
cob_c = mul(m, cob, vec(m, (1.2, 1.08, 0.9), -1300, 600), -1000, 650, "RGB")

c1 = lerp(m, grass_c, forest_c, mask, -700, -600, alpha_out="G")
c2 = lerp(m, c1, dirt_c, mask, -550, -400, alpha_out="R")
c3 = lerp(m, c2, sand_c, mask, -400, -150, alpha_out="B")
c4 = lerp(m, c3, cob_c, mask, -250, 100, alpha_out="A")
n1 = lerp(m, grassn, dirtn, mask, -700, 300, "RGB", "RGB", "R")
n2 = lerp(m, n1, cobn, mask, -450, 400, "", "RGB", "A")
# Mask B: R asphalt, G concrete, B rift corruption (modern ruins and the rift).
maskb = expr(m, unreal.MaterialExpressionTextureSampleParameter2D, -1750, 1500, parameter_name="MaskB",
             sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
MEL.connect_material_expressions(muv, "", maskb, "UVs")
gray = expr(m, unreal.MaterialExpressionDesaturation, -1150, 1500)
MEL.connect_material_expressions(dirt, "RGB", gray, "")
MEL.connect_material_expressions(const(m, 1.0, -1300, 1580), "", gray, "Fraction")
RT = "/Game/TD/Art/Real/Textures"
uv_a = tile(m, xy, 420.0, -1300, 1450)
uv_s = tile(m, xy, 300.0, -1300, 1800)
asph_t = expr(m, unreal.MaterialExpressionTextureSample, -1100, 1450, texture=EAL.load_asset(RT + "/T_asphalt_02_diff"))
MEL.connect_material_expressions(uv_a, "", asph_t, "UVs")
asph_c = mul(m, asph_t, vec(m, (0.85, 0.85, 0.85), -1000, 1600), -850, 1500, "RGB")
asph_n = expr(m, unreal.MaterialExpressionTextureSample, -1100, 1600, texture=EAL.load_asset(RT + "/T_asphalt_02_nor_gl"), sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
MEL.connect_material_expressions(uv_a, "", asph_n, "UVs")
conc_t = expr(m, unreal.MaterialExpressionTextureSample, -1100, 1800, texture=EAL.load_asset(RT + "/T_concrete_pavement_diff"))
MEL.connect_material_expressions(uv_s, "", conc_t, "UVs")
conc_c = mul(m, conc_t, vec(m, (1.0, 1.0, 1.0), -1000, 1750), -850, 1700, "RGB")
conc_n = expr(m, unreal.MaterialExpressionTextureSample, -1100, 1950, texture=EAL.load_asset(RT + "/T_concrete_pavement_nor_gl"), sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
MEL.connect_material_expressions(uv_s, "", conc_n, "UVs")
corr_c = mul(m, dirt, vec(m, (0.22, 0.08, 0.28), -1000, 1900), -850, 1900, "RGB")
c5 = lerp(m, c4, asph_c, maskb, -100, 300, alpha_out="R")
c6 = lerp(m, c5, conc_c, maskb, 50, 400, alpha_out="G")
c7 = lerp(m, c6, corr_c, maskb, 200, 500, alpha_out="B")
n3a = lerp(m, n2, asph_n, maskb, 50, 800, b_out="RGB", alpha_out="R")
n3 = lerp(m, n3a, conc_n, maskb, 150, 850, b_out="RGB", alpha_out="G")
MEL.connect_material_property(c7, "", unreal.MaterialProperty.MP_BASE_COLOR)
MEL.connect_material_property(n3, "", unreal.MaterialProperty.MP_NORMAL)
MEL.connect_material_property(const(m, 0.93, -250, 500), "", unreal.MaterialProperty.MP_ROUGHNESS)
MEL.connect_material_property(const(m, 0.18, -250, 600), "", unreal.MaterialProperty.MP_SPECULAR)
MEL.recompile_material(m)
EAL.save_loaded_asset(m)

# --- Water ------------------------------------------------------------------------------------
w = get_mat("M_OW_Water")
w.set_editor_property("used_with_instanced_static_meshes", True)
wwp, wxy = world_xy(w, -1600, 0)
# Two drifting copies of the cobble normal, very soft, read as ripples from above.
t = expr(w, unreal.MaterialExpressionTime, -1600, 300)
uv1 = tile(w, wxy, 900.0, -1300, 0)
uv2 = tile(w, wxy, 1300.0, -1300, 200)
pan1 = expr(w, unreal.MaterialExpressionPanner, -1100, 0, speed_x=0.02, speed_y=0.01)
pan2 = expr(w, unreal.MaterialExpressionPanner, -1100, 200, speed_x=-0.012, speed_y=0.018)
MEL.connect_material_expressions(uv1, "", pan1, "Coordinate")
MEL.connect_material_expressions(t, "", pan1, "Time")
MEL.connect_material_expressions(uv2, "", pan2, "Coordinate")
MEL.connect_material_expressions(t, "", pan2, "Time")
r1 = tex(w, "T_dirt_nor_gl", pan1, -900, 0, True)
r2 = tex(w, "T_dirt_nor_gl", pan2, -900, 200, True)
radd = expr(w, unreal.MaterialExpressionAdd, -700, 100)
MEL.connect_material_expressions(r1, "RGB", radd, "A")
MEL.connect_material_expressions(r2, "RGB", radd, "B")
flat = lerp(w, radd, vec(w, (0, 0, 1), -700, 250), const(w, 0.75, -700, 330), -550, 150)
MEL.connect_material_property(flat, "", unreal.MaterialProperty.MP_NORMAL)
fres = expr(w, unreal.MaterialExpressionFresnel, -700, -250, exponent=3.0)
deep = vec(w, (0.02, 0.12, 0.17), -700, -450)
shallow = vec(w, (0.12, 0.38, 0.42), -700, -350)
col = lerp(w, deep, shallow, fres, -450, -350)
MEL.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)
MEL.connect_material_property(const(w, 0.06, -300, 0), "", unreal.MaterialProperty.MP_ROUGHNESS)
MEL.connect_material_property(const(w, 0.8, -300, 80), "", unreal.MaterialProperty.MP_SPECULAR)
MEL.recompile_material(w)
EAL.save_loaded_asset(w)
print("ow materials ok")
