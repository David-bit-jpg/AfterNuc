# Town materials: MPC_Cutaway (fed by AOWSurvivor), M_OW_Cutaway (walls/floors/roofs with surface patterns and
# Zomboid-style cutaway), M_OW_PixelPost (outline + posterize post-process for the pixel-art look).
import unreal

MEL = unreal.MaterialEditingLibrary
EAL = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
F = "/Game/World/Materials"


def get(name, cls, factory):
    p = f"{F}/{name}"
    if EAL.does_asset_exist(p):
        return EAL.load_asset(p)
    return tools.create_asset(name, F, cls, factory)


def expr(m, cls, x, y, **props):
    e = MEL.create_material_expression(m, cls, x, y)
    for k, v in props.items():
        e.set_editor_property(k, v)
    return e


def custom(m, x, y, code, inputs, out=unreal.CustomMaterialOutputType.CMOT_FLOAT1):
    c = expr(m, unreal.MaterialExpressionCustom, x, y, code=code, output_type=out)
    ins = []
    for n in inputs:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", n)
        ins.append(ci)
    c.set_editor_property("inputs", ins)
    return c


# --- Parameter collection ----------------------------------------------------------------------
mpc = get("MPC_Cutaway", unreal.MaterialParameterCollection, unreal.MaterialParameterCollectionFactoryNew())
vecs = []
for n, v in [("PlayerPos", (0, 0, 100000, 1)), ("CamFwd", (0.61, 0.61, -0.5, 0)), ("HideMin", (0, 0, 0, 0)), ("HideMax", (0, 0, 0, 0))]:
    cv = unreal.CollectionVectorParameter()
    cv.set_editor_property("parameter_name", n)
    cv.set_editor_property("default_value", unreal.LinearColor(*v))
    vecs.append(cv)
mpc.set_editor_property("vector_parameters", vecs)
cs = unreal.CollectionScalarParameter()
cs.set_editor_property("parameter_name", "CutRadius")
cs.set_editor_property("default_value", 420.0)
mpc.set_editor_property("scalar_parameters", [cs])
EAL.save_loaded_asset(mpc)


def cp(m, name, x, y):
    return expr(m, unreal.MaterialExpressionCollectionParameter, x, y, collection=mpc, parameter_name=name)


# --- Cutaway surface material -------------------------------------------------------------------
m = get("M_OW_Cutaway", unreal.Material, unreal.MaterialFactoryNew())
MEL.delete_all_material_expressions(m)
m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
m.set_editor_property("used_with_instanced_static_meshes", True)
wp = expr(m, unreal.MaterialExpressionWorldPosition, -1400, 0)
cd = [expr(m, unreal.MaterialExpressionPerInstanceCustomData, -1400, 200 + i * 90, data_index=i) for i in range(4)]
rg = expr(m, unreal.MaterialExpressionAppendVector, -1200, 200)
MEL.connect_material_expressions(cd[0], "", rg, "A")
MEL.connect_material_expressions(cd[1], "", rg, "B")
rgb = expr(m, unreal.MaterialExpressionAppendVector, -1100, 230)
MEL.connect_material_expressions(rg, "", rgb, "A")
MEL.connect_material_expressions(cd[2], "", rgb, "B")
pattern = custom(m, -1100, 0, """
float3 p = P; float f = 1.0;
if (Pat > 0.5 && Pat < 1.5) { f = 1.0 - 0.14 * step(frac(p.z / 22.0), 0.14); }                         // lap siding
else if (Pat > 1.5 && Pat < 2.5) { float k = floor((p.x + p.y) / 18.0); f = (1.0 - 0.12 * step(frac((p.x + p.y) / 18.0), 0.07)) * (0.93 + 0.07 * frac(sin(k * 12.9898) * 43758.5)); } // wood boards
else if (Pat > 2.5 && Pat < 3.5) { float2 g = frac(p.xy / 45.0); f = 1.0 - 0.16 * step(min(g.x, g.y), 0.05); } // tiles
else if (Pat > 3.5 && Pat < 4.5) { float r = floor(p.z / 14.0); float u = frac((p.x + p.y) / 38.0 + r * 0.5); float k = floor((p.x + p.y) / 38.0 + r * 0.5); f = (1.0 - 0.3 * max(step(frac(p.z / 14.0), 0.13), step(u, 0.06))) * (0.92 + 0.08 * frac(sin(r * 7.3 + k * 3.1) * 43758.5)); } // brick
else if (Pat > 4.5) { float r = floor(p.z / 15.0); float u = frac((p.x + p.y) / 28.0 + r * 0.5); float k = floor((p.x + p.y) / 28.0 + r * 0.5); f = (1.0 - 0.32 * max(step(frac(p.z / 15.0), 0.2), step(u, 0.05))) * (0.9 + 0.1 * frac(sin(r * 5.1 + k * 9.7) * 43758.5)); } // shingles
return f;""", ["P", "Pat"])
MEL.connect_material_expressions(wp, "", pattern, "P")
MEL.connect_material_expressions(cd[3], "", pattern, "Pat")
col = expr(m, unreal.MaterialExpressionMultiply, -800, 100)
MEL.connect_material_expressions(rgb, "", col, "A")
MEL.connect_material_expressions(pattern, "", col, "B")
MEL.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)
MEL.connect_material_property(expr(m, unreal.MaterialExpressionConstant, -800, 300, r=0.85), "", unreal.MaterialProperty.MP_ROUGHNESS)

op = custom(m, -1100, 600, """
float3 v = P - Player.xyz;
float d = dot(v, -Fwd.xyz);                     // > 0: between the player and the camera
float L = length(v + Fwd.xyz * d);              // distance from the camera-player line
float cut = saturate((R - L) / 140.0) * saturate(d / 40.0) * saturate((P.z - Player.z - 70.0) / 30.0);
float inside = HMin.w * step(HMin.x, P.x) * step(P.x, HMax.x) * step(HMin.y, P.y) * step(P.y, HMax.y) * step(Player.z + 290.0, P.z);
float a = 1.0 - max(cut, inside);
// Screen-space dither (interleaved gradient noise) so the cut edge fades like Zomboid's soft cutaway.
float2 sp = Parameters.SvPosition.xy;
float n = frac(52.9829189 * frac(dot(sp, float2(0.06711056, 0.00583715))));
return a + 0.5 - n;""", ["P", "Player", "Fwd", "R", "HMin", "HMax"])
MEL.connect_material_expressions(wp, "", op, "P")
MEL.connect_material_expressions(cp(m, "PlayerPos", -1400, 600), "", op, "Player")
MEL.connect_material_expressions(cp(m, "CamFwd", -1400, 680), "", op, "Fwd")
MEL.connect_material_expressions(cp(m, "CutRadius", -1400, 760), "", op, "R")
MEL.connect_material_expressions(cp(m, "HideMin", -1400, 840), "", op, "HMin")
MEL.connect_material_expressions(cp(m, "HideMax", -1400, 920), "", op, "HMax")
MEL.connect_material_property(op, "", unreal.MaterialProperty.MP_OPACITY_MASK)
MEL.recompile_material(m)
EAL.save_loaded_asset(m)

# --- Pixel-art post process ---------------------------------------------------------------------
pp = get("M_OW_PixelPost", unreal.Material, unreal.MaterialFactoryNew())
MEL.delete_all_material_expressions(pp)
pp.set_editor_property("material_domain", unreal.MaterialDomain.MD_POST_PROCESS)
pp.set_editor_property("blendable_location", unreal.BlendableLocation.BL_SCENE_COLOR_AFTER_TONEMAPPING)
st = expr(pp, unreal.MaterialExpressionSceneTexture, -900, 0, scene_texture_id=unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0)
outline = custom(pp, -600, 0, """
// Pixel-art look: dark outlines on depth/normal edges, unsharp mask, posterize, earthy grade.
float2 uv = GetDefaultSceneTextureUV(Parameters, 14);
float2 t = View.BufferSizeAndInvSize.zw;
float d0 = SceneTextureLookup(uv, 1, false).r;
float3 n0 = SceneTextureLookup(uv, 8, false).rgb;
float dm = 0.0, nm = 0.0;
float2 o[4] = { float2(t.x, 0), float2(-t.x, 0), float2(0, t.y), float2(0, -t.y) };
for (int i = 0; i < 4; ++i)
{
    float d = SceneTextureLookup(uv + o[i], 1, false).r;
    dm = max(dm, d - d0);                          // only the pixel in front draws the line (1 px, outer)
    nm = max(nm, 1.0 - dot(n0, SceneTextureLookup(uv + o[i], 8, false).rgb));
}
float edge = max(step(25.0, dm), 0.6 * step(0.35, nm));
float3 c = SceneTextureLookup(uv, 14, false).rgb;
float3 blur = 0.25 * (SceneTextureLookup(uv + o[0], 14, false).rgb + SceneTextureLookup(uv + o[1], 14, false).rgb + SceneTextureLookup(uv + o[2], 14, false).rgb + SceneTextureLookup(uv + o[3], 14, false).rgb);
c = saturate(c + 0.6 * (c - blur));                // crisp, hand-drawn edges inside textures
float l = dot(c, float3(0.299, 0.587, 0.114));
c = lerp(float3(l, l, l), c, 0.85);                 // slightly desaturated
c = floor(c * Levels + 0.5) / Levels;               // limited palette
float3 ink = c * float3(0.22, 0.18, 0.15);          // dark warm outline, not pure black
return lerp(c, ink, Strength * edge) + Dummy.rgb * 0.0;""", ["Levels", "Strength", "Dummy"], unreal.CustomMaterialOutputType.CMOT_FLOAT3)
MEL.connect_material_expressions(st, "", outline, "Dummy")  # keeps scene textures referenced
MEL.connect_material_expressions(expr(pp, unreal.MaterialExpressionScalarParameter, -900, 200, parameter_name="Levels", default_value=20.0), "", outline, "Levels")
MEL.connect_material_expressions(expr(pp, unreal.MaterialExpressionScalarParameter, -900, 300, parameter_name="Strength", default_value=0.85), "", outline, "Strength")
MEL.connect_material_property(outline, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
MEL.recompile_material(pp)
EAL.save_loaded_asset(pp)

# Ground material: allow a map centre other than the origin.
print("town materials ok")
