# Imports the earthship (Art/Earthship/export), makes its materials and builds /Game/Earth/Maps/Earth_World.
import glob
import os

import unreal as E

EAL, MEL = E.EditorAssetLibrary, E.MaterialEditingLibrary
tools = E.AssetToolsHelpers.get_asset_tools()
ROOT = E.Paths.convert_relative_path_to_full(E.Paths.project_dir())
SRC = os.path.join(ROOT, "Art", "Earthship", "export")
F = "/Game/Earth"
les = E.get_editor_subsystem(E.LevelEditorSubsystem)
eas = E.get_editor_subsystem(E.EditorActorSubsystem)
MP = E.MaterialProperty
F1, F3 = E.CustomMaterialOutputType.CMOT_FLOAT1, E.CustomMaterialOutputType.CMOT_FLOAT3
les.load_level("/Game/Sprites/Maps/SpriteBake")


class G:
    def __init__(self, name):
        self.new = not EAL.does_asset_exist(f"{F}/Mat/{name}")
        self.m = tools.create_asset(name, f"{F}/Mat", E.Material, E.MaterialFactoryNew()) if self.new else EAL.load_asset(f"{F}/Mat/{name}")
        self.y = 0

    def node(self, cls, **kw):
        e = MEL.create_material_expression(self.m, cls, -1400, self.y)
        self.y += 110
        for k, v in kw.items():
            e.set_editor_property(k, v)
        return e

    def sc(self, n, d):
        return self.node(E.MaterialExpressionScalarParameter, parameter_name=n, default_value=d)

    def vec(self, n, d):
        return self.node(E.MaterialExpressionVectorParameter, parameter_name=n, default_value=E.LinearColor(*d))

    def texo(self, n, path):
        t = EAL.load_asset(path)
        kw = dict(parameter_name=n, texture=t)
        e = self.node(E.MaterialExpressionTextureObjectParameter, **kw)
        if t.get_editor_property("compression_settings") == E.TextureCompressionSettings.TC_NORMALMAP:
            e.set_editor_property("sampler_type", E.MaterialSamplerType.SAMPLERTYPE_NORMAL)
        elif not t.get_editor_property("srgb"):
            e.set_editor_property("sampler_type", E.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
        return e

    def custom(self, code, ins, out):
        c = MEL.create_material_expression(self.m, E.MaterialExpressionCustom, -500, self.y)
        c.set_editor_property("output_type", out)
        c.set_editor_property("code", code)
        li = []
        for n, _ in ins:
            ci = E.CustomInput()
            ci.set_editor_property("input_name", n)
            li.append(ci)
        c.set_editor_property("inputs", li)
        for n, e in ins:
            MEL.connect_material_expressions(e, "", c, n)
        return c

    def done(self, pairs):
        for e, p in pairs:
            MEL.connect_material_property(e, "", p)
        MEL.recompile_material(self.m)
        EAL.save_loaded_asset(self.m)


def fresh(src, asset):
    """The imported asset is newer than its source: nothing to do. (Reimporting everything each time is slow, and once hung the editor.)"""
    u = os.path.join(ROOT, "Content", asset.replace("/Game/", "") + ".uasset")
    return os.path.exists(u) and os.path.getmtime(u) >= os.path.getmtime(src)


# ---- textures of the ship ---------------------------------------------------------------------------------------------
def tex(path, kind):
    n = "T_ES_" + os.path.splitext(os.path.basename(path))[0]
    if fresh(path, f"{F}/Tex/{n}"):
        return EAL.load_asset(f"{F}/Tex/{n}")
    print("texture", n)
    t = E.AssetImportTask()
    t.filename, t.destination_path, t.destination_name = path, F + "/Tex", n
    t.automated, t.replace_existing, t.save = True, True, False
    tools.import_asset_tasks([t])
    a = EAL.load_asset(f"{F}/Tex/{n}")
    if kind == "normal":
        a.set_editor_property("compression_settings", E.TextureCompressionSettings.TC_NORMALMAP)
        a.set_editor_property("srgb", False)
        a.set_editor_property("flip_green_channel", True)
    elif kind != "base":
        a.set_editor_property("compression_settings", E.TextureCompressionSettings.TC_MASKS)
        a.set_editor_property("srgb", False)
    EAL.save_loaded_asset(a)
    return a


def sway(g):
    """Vertex motion in ship-part space: each of the 22 feelers on its own, or a wave down the tail."""
    lp = g.node(E.MaterialExpressionLocalPosition)
    c = g.custom("""
if (Sway < 0.5) return 0;
if (Sway < 1.5) {
  float r = length(LP.yz); float a = atan2(LP.z, LP.y); float id = floor((a + 3.14159) / 6.28318 * 22.0);
  float w = saturate((r - 26.0) / 70.0); w *= w;
  float3 rad = float3(0, LP.y, LP.z) / max(r, 1.0), tan = float3(0, -rad.z, rad.y);
  float ph = frac(sin(id * 12.9898) * 43758.5453) * 6.28;
  float slow = sin(T * (1.1 + 0.5 * frac(id * 0.37)) + ph), quick = sin(T * 17.0 + ph * 3.0);
  return (tan * (slow * 9.0 + quick * 5.0 * Sniff) + rad * (sin(T * 0.8 + ph) * 8.0 - 20.0 * Curl) + float3(1, 0, 0) * (sin(T * 1.3 + ph * 2.0) * 9.0 + quick * 4.0 * Sniff + 16.0 * Curl)) * w; }
float t = saturate((-LP.x - 580.0) / 330.0) * saturate((LP.z - 345.0) / 25.0); t *= t;
return float3(0, sin(T * 0.9 - t * 2.6) * 62.0 + Flick * sin(T * 11.0 - t * 5.0) * 34.0, sin(T * 0.63 - t * 2.0) * 24.0) * t;""",
                 [("LP", lp), ("T", g.sc("Clock", 0.0)), ("Sway", g.sc("Sway", 0.0)), ("Sniff", g.sc("Sniff", 0.0)), ("Curl", g.sc("Curl", 0.0)), ("Flick", g.sc("Flick", 0.0))], F3)
    tr = g.node(E.MaterialExpressionTransform)
    tr.set_editor_property("transform_source_type", E.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL)
    tr.set_editor_property("transform_type", E.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    MEL.connect_material_expressions(c, "", tr, "")
    MEL.connect_material_property(tr, "", MP.MP_WORLD_POSITION_OFFSET)


g = G("M_ES_Baked_v4")
TEX = {}
for p in sorted(glob.glob(os.path.join(SRC, "*.png"))):
    b = os.path.splitext(os.path.basename(p))[0]
    part, ch = b.rsplit("_", 1)
    TEX[(part, ch)] = tex(p, ch)
if g.new:
    g.m.set_editor_property("used_with_nanite", True)
    g.m.set_editor_property("used_with_instanced_static_meshes", True)
    N = {}
    for ch, ty in (("base", E.MaterialSamplerType.SAMPLERTYPE_COLOR), ("rough", E.MaterialSamplerType.SAMPLERTYPE_MASKS), ("metal", E.MaterialSamplerType.SAMPLERTYPE_MASKS), ("normal", E.MaterialSamplerType.SAMPLERTYPE_NORMAL)):
        N[ch] = g.node(E.MaterialExpressionTextureSampleParameter2D, parameter_name=ch, texture=TEX[("nose", ch)], sampler_type=ty)
    for ch, p in (("base", MP.MP_BASE_COLOR), ("normal", MP.MP_NORMAL)):
        MEL.connect_material_property(N[ch], "RGB", p)
    for ch, p in (("rough", MP.MP_ROUGHNESS), ("metal", MP.MP_METALLIC)):
        MEL.connect_material_property(N[ch], "R", p)
    g.m.set_editor_property("two_sided", True)
    sway(g)
    MEL.recompile_material(g.m)
    EAL.save_loaded_asset(g.m)
baked = g.m
if not baked.get_editor_property("two_sided"):   # thin sheets (patches, cloth) seen from behind
    baked.set_editor_property("two_sided", True)
    MEL.recompile_material(baked)
    EAL.save_loaded_asset(baked)
g = G("M_ES_Plain_v4")
if g.new:
    g.m.set_editor_property("used_with_nanite", True)
    c, r, m, e = g.vec("Color", (0.1, 0.1, 0.1, 1)), g.sc("Rough", 0.8), g.sc("Metal", 0.0), g.vec("Glow", (0, 0, 0, 1))
    lp = g.node(E.MaterialExpressionLocalPosition)
    tn = g.node(E.MaterialExpressionVertexNormalWS)
    td = g.node(E.MaterialExpressionTextureObjectParameter, parameter_name="Grain", texture=EAL.load_asset(F + "/Tex/T_ES_ground_sand_height"), sampler_type=E.MaterialSamplerType.SAMPLERTYPE_MASKS)
    k = g.custom("float a = Grain.Sample(GrainSampler, LP.xy * float2(0.004, 0.03) + LP.z * 0.011).r, b = Grain.Sample(GrainSampler, LP.xz * float2(0.011, 0.07) + LP.y * 0.013).r, d = Grain.Sample(GrainSampler, (LP.xy + LP.yz) * 0.0021).r; return saturate(C * (0.45 + 0.55 * a + 0.55 * b) * (0.55 + 0.8 * d));", [("LP", lp), ("Grain", td), ("C", c)], F3)
    sway(g)
    g.done([(k, MP.MP_BASE_COLOR), (r, MP.MP_ROUGHNESS), (m, MP.MP_METALLIC), (e, MP.MP_EMISSIVE_COLOR)])
plain = g.m


def mi(name, parent):
    p = f"{F}/Mat/{name}"
    a = EAL.load_asset(p) if EAL.does_asset_exist(p) else tools.create_asset(name, f"{F}/Mat", E.MaterialInstanceConstant, E.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(a, parent)
    return a


PL = dict(rubber=((0.02, 0.018, 0.016), 0.7, 0, None), warm=((1, 0.6, 0.25), 0.3, 0, (6.0, 2.6, 0.75)), lamp=((1, 0.9, 0.7), 0.3, 0, (16, 12, 7)), chrome=((0.75, 0.73, 0.7), 0.14, 1, None),
          cyan=((0.1, 0.5, 0.5), 0.3, 0, (0.8, 7.0, 6.0)), wood=((0.16, 0.085, 0.04), 0.8, 0, None), canvas=((0.25, 0.23, 0.15), 0.95, 0, None), cloth=((0.35, 0.24, 0.15), 0.95, 0, None),
          dial=((0.75, 0.66, 0.45), 0.5, 0, (0.45, 0.32, 0.16)), leather=((0.10, 0.035, 0.018), 0.55, 0, None), clothr=((0.3, 0.06, 0.03), 0.9, 0, None), glassy=((0.02, 0.03, 0.03), 0.06, 0, None), led_r=((0.3, 0.02, 0.01), 0.3, 0, (5, 0.4, 0.15)), led_g=((0.02, 0.3, 0.05), 0.3, 0, (0.5, 4, 1.0)), paper=((0.52, 0.44, 0.31), 0.95, 0, None), bone=((0.55, 0.49, 0.38), 0.6, 0, None), skin=((0.22, 0.13, 0.07), 0.55, 0, None))
MIS = {}
for n, (c, r, me, gl) in PL.items():
    a = mi("MI_ES_" + n, plain)
    MEL.set_material_instance_vector_parameter_value(a, "Color", E.LinearColor(*c, 1))
    MEL.set_material_instance_scalar_parameter_value(a, "Rough", r)
    MEL.set_material_instance_scalar_parameter_value(a, "Metal", me)
    if gl:
        MEL.set_material_instance_vector_parameter_value(a, "Glow", E.LinearColor(*gl, 1))
    EAL.save_loaded_asset(a)
    MIS[n] = a
for part in {k[0] for k in TEX}:
    a = mi("MI_ES_baked_" + part, baked)
    for ch in ("base", "rough", "metal", "normal"):
        MEL.set_material_instance_texture_parameter_value(a, ch, TEX[(part, ch)])
    EAL.save_loaded_asset(a)
    MIS["baked_" + part] = a



def n_complex(sm):
    """What a walking person can bump into is the drawn shape itself."""
    if not any(q in sm.get_name() for q in ("_col", "_hand", "_shoulder", "_roll", "_swing", "_hatch", "_warren", "_boulder", "_salv", "_mod_", "_prop")):
        return False
    bs = sm.get_editor_property("body_setup")
    if bs.get_editor_property("collision_trace_flag") == E.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE:
        return False
    bs.set_editor_property("collision_trace_flag", E.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
    return True


# ---- soil, sand, what the nose feels -------------------------------------------------------------------------------------
GT = {}
for p in sorted(glob.glob(os.path.join(ROOT, "Art", "Earthship", "ground", "*.png"))):
    n = os.path.splitext(os.path.basename(p))[0]
    GT[n.replace("ground_", "")] = tex(p, "normal" if n.endswith("normal") else "base" if n.endswith("base") else "mask").get_path_name().split(".")[0]
    if n.endswith("normal") and EAL.load_asset(GT[n.replace("ground_", "")]).get_editor_property("flip_green_channel"):   # rendered straight from the geometry: already the way round the shader wants
        a = EAL.load_asset(GT[n.replace("ground_", "")])
        a.set_editor_property("flip_green_channel", False)
        EAL.save_loaded_asset(a)
print("ground textures:", GT)
# Where the ship's inside is: earth of any kind is never drawn there. (Keep the collection once made: its ids are baked in.)
if not EAL.does_asset_exist(f"{F}/Mat/MPC_Earth"):
    c = tools.create_asset("MPC_Earth", f"{F}/Mat", E.MaterialParameterCollection, E.MaterialParameterCollectionFactoryNew())
    vs = []
    for n in ("ShipC", "ShipX"):
        q = E.CollectionVectorParameter()
        q.set_editor_property("parameter_name", n)
        vs.append(q)
    q = E.CollectionScalarParameter()
    q.set_editor_property("parameter_name", "Inside")
    c.set_editor_property("vector_parameters", vs)
    c.set_editor_property("scalar_parameters", [q])
    EAL.save_loaded_asset(c)
MPC = EAL.load_asset(f"{F}/Mat/MPC_Earth")
CABIN = "{ float3 cd_ = WP - MC; float lx_ = dot(cd_, MX); if (MI > 0.5 && abs(lx_) < 558.0 && length(cd_ - MX * lx_) < 190.0) return 0; } "


def cabin_ins(g):
    out = []
    for n, k in (("MC", "ShipC"), ("MX", "ShipX"), ("MI", "Inside")):
        e = g.node(E.MaterialExpressionCollectionParameter, collection=MPC)
        e.set_editor_property("parameter_name", k)
        if n != "MI":
            m = g.node(E.MaterialExpressionComponentMask, r=True, g=True, b=True, a=False)
            MEL.connect_material_expressions(e, "", m, "")
            e = m
        out.append((n, e))
    return out


TRI = """
float3 gn = normalize(VN); float3 an = pow(abs(gn), 4); an /= (an.x + an.y + an.z);
#define S3(T, k) (T.Sample(T##Sampler, float2(WP.y, -WP.z) * k) * an.x + T.Sample(T##Sampler, float2(WP.x, -WP.z) * k) * an.y + T.Sample(T##Sampler, float2(WP.x, -WP.y) * k) * an.z)
#define U2(v) (v.xy * 2 - 1)
#define N3(T, k, s) normalize(gn + s * (float3(0, U2(T.Sample(T##Sampler, float2(WP.y, -WP.z) * k))) * an.x + float3(U2(T.Sample(T##Sampler, float2(WP.x, -WP.z) * k)), 0).xzy * an.y + float3(U2(T.Sample(T##Sampler, float2(WP.x, -WP.y) * k)), 0) * an.z))
"""
HOLES = """
for (int i = 0; i < 1; i++) { float3 e = (WP - CavC) / max(CavR, 1.0); if (dot(e, e) < 1.0 && WP.z > CavFloor) return 0; }
"""
g = G("M_ES_Soil_v5")   # cavern walls, boulders, clods
if g.new:
    g.m.set_editor_property("used_with_instanced_static_meshes", True)
    g.m.set_editor_property("used_with_nanite", True)
    g.m.set_editor_property("two_sided", True)
    g.m.set_editor_property("tangent_space_normal", False)
    wp, vn = g.node(E.MaterialExpressionWorldPosition), g.node(E.MaterialExpressionVertexNormalWS)
    d, nt, t = g.texo("D", GT["broken_base"]), g.texo("NT", GT["broken_normal"]), g.vec("Tint", (2.6, 2.4, 2.2, 1))
    c = g.custom(TRI + "float3 a = S3(D, 0.0025).rgb, b = S3(D, 0.0006).rgb; float3 k = (a * 0.75 + b * 0.5) * Tint; return saturate(lerp(dot(k, float3(0.3, 0.59, 0.11)).xxx, k, 0.78));", [("WP", wp), ("VN", vn), ("D", d), ("Tint", t)], F3)
    n = g.custom(TRI + "return N3(NT, 0.0025, 1.0);", [("WP", wp), ("VN", vn), ("NT", nt)], F3)
    g.m.set_editor_property("blend_mode", E.BlendMode.BLEND_MASKED)
    mk = g.custom(CABIN + "return 1;", [("WP", wp)] + cabin_ins(g), F1)
    g.done([(mk, MP.MP_OPACITY_MASK), (c, MP.MP_BASE_COLOR), (n, MP.MP_NORMAL), (g.node(E.MaterialExpressionConstant, r=0.95), MP.MP_ROUGHNESS), (g.node(E.MaterialExpressionConstant, r=0.15), MP.MP_SPECULAR)])
g = G("M_ES_Shell_v6")   # the loosened earth that closes round the ship
if g.new:
    g.m.set_editor_property("two_sided", True)
    g.m.set_editor_property("blend_mode", E.BlendMode.BLEND_MASKED)
    g.m.set_editor_property("dither_opacity_mask", True)
    g.m.set_editor_property("tangent_space_normal", False)
    wp, vn = g.node(E.MaterialExpressionWorldPosition), g.node(E.MaterialExpressionVertexNormalWS)
    wp0 = g.node(E.MaterialExpressionWorldPosition, world_position_shader_offset=E.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)
    d, nt, t = g.texo("D", GT["broken_base"]), g.texo("NT", GT["broken_normal"]), g.vec("Tint", (0.42, 0.28, 0.2, 1))
    # slabs of earth: ridged noise in world space, so the walls crawl past as the ship moves through them
    NOISE = """
struct N { float h(float3 p) { p = frac(p * 0.3183099 + 0.1); p *= 17.0; return frac(p.x * p.y * p.z * (p.x + p.y + p.z)); }
 float n(float3 x) { float3 i = floor(x), f = frac(x); f = f * f * (3 - 2 * f);
 return lerp(lerp(lerp(h(i), h(i + float3(1,0,0)), f.x), lerp(h(i + float3(0,1,0)), h(i + float3(1,1,0)), f.x), f.y), lerp(lerp(h(i + float3(0,0,1)), h(i + float3(1,0,1)), f.x), lerp(h(i + float3(0,1,1)), h(i + float3(1,1,1)), f.x), f.y), f.z); }
 float f(float3 p) { float s = 0, a = 0.5; for (int k = 0; k < 4; k++) { s += a * (1 - abs(n(p) * 2 - 1)); p = p * 2.13 + 7.7; a *= 0.5; } return s; } };
N q;
"""
    wpo = g.custom(NOISE + "return normalize(VN) * (q.f(WP / 420.0) - 0.40) * -190.0;", [("WP", wp0), ("VN", vn)], F3)
    c = g.custom(TRI + NOISE + "float3 a = S3(D, 0.0025).rgb, b = S3(D, 0.0007).rgb; float r = q.f(WP / 420.0); return saturate((a * 0.8 + b * 0.5) * Tint * 6.5 * lerp(0.4, 1.3, saturate(r * 1.4 - 0.2)));", [("WP", wp), ("VN", vn), ("D", d), ("Tint", t)], F3)
    nn = g.custom("float3 VN = normalize(cross(ddy(WP), ddx(WP))); VN = dot(VN, CV) < 0 ? -VN : VN; " + TRI + "return N3(NT, 0.0025, 1.1);", [("WP", wp), ("NT", nt), ("CV", g.node(E.MaterialExpressionCameraVectorWS))], F3)
    mk = g.custom(CABIN + "if (WP.z > SurfZ) return 0; " + HOLES + " float3 ax = ShipC - CP; float t = dot(WP - CP, ax) / dot(ax, ax); float off = length(WP - CP - ax * t); if (t > -0.1 && t < 0.93) { float o = saturate((off - 480.0) / 260.0); return o; } return 1;",
                  [("WP", wp), ("SurfZ", g.sc("SurfZ", 0)), ("CavC", g.vec("CavC", (0, 0, 0, 0))), ("CavR", g.vec("CavR", (1, 1, 1, 0))), ("CavFloor", g.sc("CavFloor", 0)), ("CP", g.node(E.MaterialExpressionCameraPositionWS)), ("ShipC", g.vec("ShipC", (0, 0, 0, 0)))] + cabin_ins(g), F1)
    g.done([(c, MP.MP_BASE_COLOR), (nn, MP.MP_NORMAL), (wpo, MP.MP_WORLD_POSITION_OFFSET), (mk, MP.MP_OPACITY_MASK), (g.node(E.MaterialExpressionConstant, r=0.95), MP.MP_ROUGHNESS), (g.node(E.MaterialExpressionConstant, r=0.15), MP.MP_SPECULAR)])
if not EAL.does_asset_exist(f"{F}/Tex/RT_Heave"):
    rt = tools.create_asset("RT_Heave", f"{F}/Tex", E.TextureRenderTarget2D, E.TextureRenderTargetFactoryNew())
    rt.set_editor_property("size_x", 2048)
    rt.set_editor_property("size_y", 2048)
    rt.set_editor_property("render_target_format", E.TextureRenderTargetFormat.RTF_RGBA16F)
    rt.set_editor_property("clear_color", E.LinearColor(0, 0, 0, 1))
    EAL.save_loaded_asset(rt)
g = G("M_ES_Sand_v5")
if g.new:
    g.m.set_editor_property("tangent_space_normal", False)
    g.m.set_editor_property("two_sided", True)
    g.m.set_editor_property("blend_mode", E.BlendMode.BLEND_MASKED)
    wp, vn = g.node(E.MaterialExpressionWorldPosition), g.node(E.MaterialExpressionVertexNormalWS)
    wp0 = g.node(E.MaterialExpressionWorldPosition, world_position_shader_offset=E.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)
    d, sn, bd, bn, bh = g.texo("D", GT["sand_base"]), g.texo("SN", GT["sand_normal"]), g.texo("BD", GT["broken_base"]), g.texo("BN", GT["broken_normal"]), g.texo("BH", GT["broken_height"])
    rt = EAL.load_asset(f"{F}/Tex/RT_Heave")
    LN = E.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR
    h, hm, dm = [g.node(E.MaterialExpressionTextureObjectParameter, parameter_name=n, texture=rt, sampler_type=LN) for n in ("Heave", "HMap", "DMap")]
    size, patch, pc = g.sc("Size", 36000.0), g.sc("Patch", 0.0), g.vec("PatchC", (0, 0, 0, 0))
    V = "float2 uv = WP.xy / Size + 0.5; float a = Heave.SampleLevel(HeaveSampler, uv, 0).r; float lump = 0.55 + 0.45 * sin(WP.x / 61.0 + sin(WP.y / 37.0) * 2.0) * sin(WP.y / 53.0 + sin(WP.x / 43.0) * 2.0); "
    ins = [("WP", wp0), ("Heave", h), ("HMap", hm), ("DMap", dm), ("Size", size), ("Patch", patch)]
    wpo = g.custom(V + "float z = a * (150.0 + 90.0 * lump) + DMap.SampleLevel(DMapSampler, uv, 0).r; if (Patch > 0.5) z += HMap.SampleLevel(HMapSampler, uv, 0).r - WP.z; return float3(0, 0, z);", ins, F3)
    # The ground's own slope from the height map, everything finer from the surface as it really lies.
    SLOPE = "float2 uv = WP.xy / Size + 0.5; float e = 90.0 / Size; float3 VN = normalize(float3(HMap.SampleLevel(HMapSampler, uv - float2(e, 0), 0).r - HMap.SampleLevel(HMapSampler, uv + float2(e, 0), 0).r, HMap.SampleLevel(HMapSampler, uv - float2(0, e), 0).r - HMap.SampleLevel(HMapSampler, uv + float2(0, e), 0).r, 180.0)); "
    MASK = TRI + "float hv = saturate(Heave.Sample(HeaveSampler, uv).r * 2.4); float dp = DMap.SampleLevel(DMapSampler, uv, 0).r; float bz = S3(BH, 0.0025).r; float mk = smoothstep(0.0, 0.18, max(hv, saturate(dp / 11.0)) * 1.25 - (1 - bz) * 0.85); float pr = saturate(-dp / 9.0); "
    c = g.custom(SLOPE + MASK + """
float3 a = S3(D, 0.0025).rgb, b = S3(D, 0.00043).rgb, m = S3(D, 0.00009).rgb, f = S3(D, 0.011).rgb;
float la = dot(m, float3(0.3, 0.59, 0.11)) * 9.0;
float3 sand = sqrt(a * b) * 1.5 + a * f * 5.5;
sand = lerp(dot(sand, float3(0.3, 0.59, 0.11)).xxx * float3(1.10, 1.0, 0.88), sand, 0.62) * lerp(0.72, 1.18, saturate(la)) * float3(1.12, 1.02, 0.92);
float3 br = (S3(BD, 0.0025).rgb * 1.5 + S3(BD, 0.0007).rgb * 0.5) * float3(2.4, 2.35, 2.3);
br = lerp(dot(br, float3(0.3, 0.59, 0.11)).xxx, br, 0.75);
float steep = saturate((0.93 - gn.z) * 9.0);
sand *= lerp(1.0, 0.78, steep);
sand = lerp(sand, sand * float3(0.62, 0.59, 0.57), pr);   // packed and damp where weight has been
return saturate(lerp(sand, br, mk));""", [("WP", wp), ("D", d), ("BD", bd), ("BH", bh), ("Heave", h), ("HMap", hm), ("DMap", dm), ("Size", size)], F3)
    nn = g.custom(SLOPE + """
float3 fn = normalize(cross(ddy(WP), ddx(WP))); fn = fn.z < 0 ? -fn : fn;
float dq = abs(DMap.SampleLevel(DMapSampler, uv, 0).r); float near = saturate(dq * 0.8 + Heave.SampleLevel(HeaveSampler, uv, 0).r * 3.0);
VN = normalize(lerp(VN, fn, near * 0.8));
""" + MASK + "float3 s = N3(SN, 0.0025, 0.9 * (1 - pr * 0.8)); s = normalize(s + (N3(SN, 0.013, 0.55) - gn)); return normalize(lerp(s, N3(BN, 0.0025, 1.2), mk));",
                  [("WP", wp), ("SN", sn), ("BN", bn), ("BH", bh), ("Heave", h), ("HMap", hm), ("DMap", dm), ("Size", size)], F3)
    mk = g.custom(CABIN + "float2 q = abs(WP.xy - PatchC.xy); if (Patch < 0.5 && max(q.x, q.y) < 2160.0) return 0; return 1;", [("WP", wp), ("Patch", patch), ("PatchC", pc)] + cabin_ins(g), F1)
    g.done([(mk, MP.MP_OPACITY_MASK), (c, MP.MP_BASE_COLOR), (nn, MP.MP_NORMAL), (wpo, MP.MP_WORLD_POSITION_OFFSET), (g.node(E.MaterialExpressionConstant, r=0.92), MP.MP_ROUGHNESS), (g.node(E.MaterialExpressionConstant, r=0.2), MP.MP_SPECULAR)])
g = G("M_ES_Rock_v2")
if g.new:
    for k, v in (("used_with_instanced_static_meshes", True), ("used_with_nanite", True), ("tangent_space_normal", False), ("blend_mode", E.BlendMode.BLEND_MASKED)):
        g.m.set_editor_property(k, v)
    wp, vn = g.node(E.MaterialExpressionWorldPosition), g.node(E.MaterialExpressionVertexNormalWS)
    d, nt, sd = g.texo("D", GT["rock_base"]), g.texo("NT", GT["rock_normal"]), g.texo("SD", GT["sand_base"])
    c = g.custom(TRI + "float3 a = S3(D, 0.0022).rgb, b = S3(D, 0.0083).rgb; float3 k = a * 1.5 + a * b * 14.0; k = lerp(dot(k, float3(0.3, 0.59, 0.11)).xxx * float3(1.06, 1.0, 0.92), k, 0.7); float3 s = S3(SD, 0.003).rgb * 1.7; float up = smoothstep(0.55, 0.95, gn.z + (a.r - 0.07) * 3.0); return saturate(lerp(k, s, up * 0.75));", [("WP", wp), ("VN", vn), ("D", d), ("SD", sd)], F3)
    n = g.custom(TRI + "float3 a = N3(NT, 0.0022, 0.9); return normalize(a + (N3(NT, 0.0083, 0.7) - gn));", [("WP", wp), ("VN", vn), ("NT", nt)], F3)
    mk = g.custom(CABIN + "return 1;", [("WP", wp)] + cabin_ins(g), F1)
    g.done([(mk, MP.MP_OPACITY_MASK), (c, MP.MP_BASE_COLOR), (n, MP.MP_NORMAL), (g.node(E.MaterialExpressionConstant, r=0.86), MP.MP_ROUGHNESS), (g.node(E.MaterialExpressionConstant, r=0.3), MP.MP_SPECULAR)])
g = G("M_ES_Brush_v1")   # drawn into RT_Heave: a soft round mound
if g.new:
    g.m.set_editor_property("shading_model", E.MaterialShadingModel.MSM_UNLIT)
    g.m.set_editor_property("blend_mode", E.BlendMode.BLEND_TRANSLUCENT)
    uv, a = g.node(E.MaterialExpressionTextureCoordinate), g.sc("Amp", 0.5)
    o = g.custom("float r = length(UV - 0.5) * 2; return saturate(1 - r) * saturate(1 - r) * (3 - 2 * saturate(1 - r)) * Amp;", [("UV", uv), ("Amp", a)], F1)
    g.done([(g.node(E.MaterialExpressionConstant3Vector, constant=E.LinearColor(1, 1, 1, 1)), MP.MP_EMISSIVE_COLOR), (o, MP.MP_OPACITY)])
STALE = "float3 q = WP - PingP; return (float3(dot(q, RX.xyz), dot(q, RY.xyz), dot(q, RZ.xyz)) + NowP - WP) * Stale;"


def stale_in(g):
    """What the instrument shows is where things were when it last looked: the whole picture rides along with the ship till then."""
    wp = g.node(E.MaterialExpressionWorldPosition, world_position_shader_offset=E.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)
    return g.custom(STALE, [("WP", wp), ("PingP", g.vec("PingP", (0, 0, 0, 0))), ("NowP", g.vec("NowP", (0, 0, 0, 0))), ("RX", g.vec("RX", (1, 0, 0, 0))), ("RY", g.vec("RY", (0, 1, 0, 0))), ("RZ", g.vec("RZ", (0, 0, 1, 0))), ("Stale", g.sc("Stale", 0))], F3)


g = G("M_ES_Radar_v1")      # echoes in the radar's cage: each has its colour and the moment it was heard
if g.new:
    for k, v in (("shading_model", E.MaterialShadingModel.MSM_UNLIT), ("used_with_instanced_static_meshes", True)):
        g.m.set_editor_property(k, v)
    pc = [g.node(E.MaterialExpressionPerInstanceCustomData, data_index=i) for i in range(4)]
    c = g.custom("return float3(R, GG, B) * (0.05 + 1.0 * exp(-max(0, Clock - T) * Fade)) * Gain;", [("R", pc[0]), ("GG", pc[1]), ("B", pc[2]), ("T", pc[3]), ("Clock", g.sc("Clock", 0)), ("Fade", g.sc("Fade", 0.5)), ("Gain", g.sc("Gain", 6))], F3)
    g.done([(c, MP.MP_EMISSIVE_COLOR)])
g = G("M_ES_Mini_v3")      # the little world in the globe: every quad drawn by its edges, cut off at the glass; what faces away is faint
if g.new:
    for k, v in (("shading_model", E.MaterialShadingModel.MSM_UNLIT), ("blend_mode", E.BlendMode.BLEND_ADDITIVE), ("two_sided", True)):
        g.m.set_editor_property(k, v)
    vc = g.node(E.MaterialExpressionVertexColor)
    va = g.node(E.MaterialExpressionComponentMask, r=False, g=False, b=False, a=True)
    MEL.connect_material_expressions(vc, "A", va, "")
    c = g.custom("""
float2 e = min(UV, 1 - UV) / max(fwidth(UV), 1e-4);
float2 fw = fwidth(UV); float ln = (1 - smoothstep(0.55, 1.7, min(e.x, e.y))) * saturate(0.22 / max(max(fw.x, fw.y), 1e-4));
float3 q = WP - Center.xyz; float d = length(q) / Rad;
float t = dot(q, normalize(Cam - Center.xyz)) / Rad;
float near = lerp(0.30, 1.25, saturate(t * 0.5 + 0.5));
float f = lerp(Sign > 0 ? 1.0 : 0.07, 1.0, VA);
if (dot(q, Up.xyz) > Cut * Rad) return 0;      // what lies above is taken off, to look in from the top
return VC * (ln + 0.035 + 0.16 * VA) * f * near * (1 - smoothstep(0.965, 0.995, d)) * Gain;""",
        [("UV", g.node(E.MaterialExpressionTextureCoordinate)), ("WP", g.node(E.MaterialExpressionWorldPosition)), ("Center", g.vec("Center", (0, 0, 0, 0))), ("Rad", g.sc("Rad", 40)),
         ("Cam", g.node(E.MaterialExpressionCameraPositionWS)), ("Sign", g.node(E.MaterialExpressionTwoSidedSign)), ("VC", vc), ("VA", g.node(E.MaterialExpressionConstant, r=0.0)), ("Gain", g.sc("Gain", 2.4)), ("Up", g.vec("Up", (0, 0, 1, 0))), ("Cut", g.sc("Cut", 9))], F3)
    MEL.connect_material_expressions(vc, "A", c, "VA")
    g.done([(c, MP.MP_EMISSIVE_COLOR)])
g = G("M_ES_MiniShip_v2")
if g.new:
    for k, v in (("shading_model", E.MaterialShadingModel.MSM_UNLIT), ("blend_mode", E.BlendMode.BLEND_ADDITIVE), ("wireframe", True), ("two_sided", True)):
        g.m.set_editor_property(k, v)
    g.done([(g.vec("Color", (0.50, 0.40, 0.24, 1)), MP.MP_EMISSIVE_COLOR)])
g = G("M_ES_Globe_v1")     # the glass: only its edge is seen
if g.new:
    for k, v in (("shading_model", E.MaterialShadingModel.MSM_UNLIT), ("blend_mode", E.BlendMode.BLEND_ADDITIVE)):
        g.m.set_editor_property(k, v)
    c = g.custom("float f = 1 - saturate(dot(normalize(N), normalize(V))); return float3(0.10, 0.75, 0.65) * (pow(f, 5) * 0.8 + pow(f, 16) * 1.6);", [("N", g.node(E.MaterialExpressionVertexNormalWS)), ("V", g.node(E.MaterialExpressionCameraVectorWS))], F3)
    g.done([(c, MP.MP_EMISSIVE_COLOR)])
g = G("M_ES_Night_v1")     # behind the glass
if g.new:
    g.m.set_editor_property("shading_model", E.MaterialShadingModel.MSM_UNLIT)
    g.m.set_editor_property("two_sided", True)
    g.done([(g.vec("Color", (0.0012, 0.0045, 0.0055, 1)), MP.MP_EMISSIVE_COLOR)])
g = G("M_ES_Digit_v1")     # lit strokes over the finished picture: no smoothing over time can smear them
if g.new:
    for k, v in (("shading_model", E.MaterialShadingModel.MSM_UNLIT), ("blend_mode", E.BlendMode.BLEND_ADDITIVE), ("two_sided", True), ("translucency_pass", E.MaterialTranslucencyPass.MTP_AFTER_MOTION_BLUR)):
        try:
            g.m.set_editor_property(k, v)
        except Exception as e:
            print("DIGIT", k, e)
    vc = g.node(E.MaterialExpressionVertexColor)
    c = g.custom("return C * 1.5;", [("C", vc)], F3)
    g.done([(c, MP.MP_EMISSIVE_COLOR)])
g = G("M_ES_Felt_v3")
if g.new:
    g.m.set_editor_property("shading_model", E.MaterialShadingModel.MSM_UNLIT)
    g.m.set_editor_property("blend_mode", E.BlendMode.BLEND_ADDITIVE)
    g.m.set_editor_property("disable_depth_test", True)
    g.m.set_editor_property("used_with_instanced_static_meshes", True)
    scd = g.node(E.MaterialExpressionSceneTexture, scene_texture_id=E.SceneTextureId.PPI_CUSTOM_DEPTH)
    msk = g.node(E.MaterialExpressionComponentMask, r=True, g=False, b=False, a=False)
    MEL.connect_material_expressions(scd, "Color", msk, "")
    cd = g.custom("if (CD > 100000.0 || CD > SD + 2.0 || PD < CD || Front < 0) return 0; float d = length(WP - Org); float on = step(d, Front); float ring = saturate(1 - abs(d - Front) / 300.0); return Color * (on * 0.55 * exp(-PD / 5200.0) + ring * 1.5) * Fade;",
                  [("CD", msk), ("SD", g.node(E.MaterialExpressionSceneDepth)), ("WP", g.node(E.MaterialExpressionWorldPosition)), ("PD", g.node(E.MaterialExpressionPixelDepth)), ("Org", g.vec("Org", (0, 0, 0, 0))), ("Front", g.sc("Front", -1)), ("Fade", g.sc("Fade", 0)), ("Color", g.vec("Color", (0.1, 1.0, 0.85, 1)))], F3)
    g.done([(cd, MP.MP_EMISSIVE_COLOR), (stale_in(g), MP.MP_WORLD_POSITION_OFFSET)])

for name, wire in (("M_ES_XWire_v3", True), ("M_ES_XPoint_v2", False)):
    g = G(name)
    if not g.new:
        continue
    if wire:
        sway(g)      # the feelers move in the glass as they do outside
    sw_ = MEL.get_material_property_input_node(g.m, MP.MP_WORLD_POSITION_OFFSET) if wire else None
    for k, v in (("shading_model", E.MaterialShadingModel.MSM_UNLIT), ("blend_mode", E.BlendMode.BLEND_ADDITIVE), ("disable_depth_test", True), ("two_sided", True), ("wireframe", wire), ("used_with_instanced_static_meshes", True)):
        g.m.set_editor_property(k, v)
    cd = g.node(E.MaterialExpressionSceneTexture, scene_texture_id=E.SceneTextureId.PPI_CUSTOM_DEPTH)
    cdm = g.node(E.MaterialExpressionComponentMask, r=True, g=False, b=False, a=False)
    MEL.connect_material_expressions(cd, "Color", cdm, "")
    # Only where the X-ray pane is the nearest thing on this pixel, and only what lies beyond it.
    c = g.custom("""
if (CD > 100000.0 || CD > SD + 2.0 || PD < CD) return 0;
float d = length(WP - Org);
float fade = exp(-PD / Range) * saturate((MaxR - d) / (MaxR * 0.12 + 1.0));
float front = step(d, Age * 6000.0 + 1e6 * (1.0 - Stale));
float ring = saturate(1.0 - abs(d - Age * 6000.0) / 260.0) * Stale * step(d, MaxR);
return Color * (Base * fade * lerp(1.0, 0.25 + 1.25 * exp(-Age * 0.55), Stale) * lerp(0.25, 1.0, front) + ring * 0.8);""", [("CD", cdm), ("SD", g.node(E.MaterialExpressionSceneDepth)), ("PD", g.node(E.MaterialExpressionPixelDepth)), ("WP", g.node(E.MaterialExpressionWorldPosition)),
                 ("Org", g.vec("Org", (0, 0, 0, 0))), ("Age", g.sc("Age", 0)), ("MaxR", g.sc("MaxR", 1000000)), ("Stale", g.sc("Stale", 0)), ("Range", g.sc("Range", 2600)), ("Base", g.sc("Base", 0.4)), ("Color", g.vec("Color", (0.1, 0.9, 0.6, 1)))], F3)
    st_ = stale_in(g)
    if sw_:
        add_ = g.node(E.MaterialExpressionAdd)
        MEL.connect_material_expressions(sw_, "", add_, "A")
        MEL.connect_material_expressions(st_, "", add_, "B")
        st_ = add_
    g.done([(c, MP.MP_EMISSIVE_COLOR), (st_, MP.MP_WORLD_POSITION_OFFSET)])
g = G("M_ES_XGlass_v1")
if g.new:
    for k, v in (("shading_model", E.MaterialShadingModel.MSM_UNLIT), ("blend_mode", E.BlendMode.BLEND_TRANSLUCENT), ("allow_translucent_custom_depth_writes", True), ("two_sided", True)):
        g.m.set_editor_property(k, v)
    op = g.node(E.MaterialExpressionObjectPositionWS)
    c = g.custom("float3 d = WP - OP; float r = length(d) / 94.0; float rim = pow(saturate(r), 10.0); float rings = smoothstep(0.985, 1.0, cos(r * 75.0)) * 0.012 * (1 - r); return float3(0.0012, 0.0055, 0.0048) + rings * float3(0.1, 0.9, 0.7) + rim * float3(0.01, 0.16, 0.13);", [("WP", g.node(E.MaterialExpressionWorldPosition)), ("OP", op)], F3)
    g.done([(c, MP.MP_EMISSIVE_COLOR), (g.node(E.MaterialExpressionConstant, r=0.97), MP.MP_OPACITY)])

g = G("M_ES_Dust_v1")
if g.new:
    for k, v in (("blend_mode", E.BlendMode.BLEND_TRANSLUCENT), ("shading_model", E.MaterialShadingModel.MSM_DEFAULT_LIT), ("two_sided", True), ("used_with_instanced_static_meshes", True),
                 ("translucency_lighting_mode", E.TranslucencyLightingMode.TLM_VOLUMETRIC_NON_DIRECTIONAL)):
        g.m.set_editor_property(k, v)
    uv = g.node(E.MaterialExpressionTextureCoordinate)
    al, sp = g.node(E.MaterialExpressionPerInstanceCustomData, data_index=0), g.node(E.MaterialExpressionPerInstanceCustomData, data_index=1)
    nt = g.texo("N", GT["broken_height"])
    o = g.custom("float r = length(UV - 0.5) * 2; float a = N.Sample(NSampler, UV * 0.55 + frac(Seed * 0.37)).r, b = N.Sample(NSampler, UV * 1.6 + frac(Seed * 0.71)).r; float k = saturate(1 - r); return saturate(A * k * k * (3 - 2 * k) * (0.35 + 1.5 * saturate(a * 1.4 - 0.25)) * (0.6 + 0.6 * b));", [("UV", uv), ("N", nt), ("A", al), ("Seed", sp)], F1)
    df = g.node(E.MaterialExpressionDepthFade, fade_distance_default=70.0)
    MEL.connect_material_expressions(o, "", df, "Opacity")
    g.done([(g.node(E.MaterialExpressionConstant3Vector, constant=E.LinearColor(0.42, 0.31, 0.21, 1)), MP.MP_BASE_COLOR), (df, MP.MP_OPACITY), (g.node(E.MaterialExpressionConstant, r=1.0), MP.MP_ROUGHNESS)])

# ---- meshes -------------------------------------------------------------------------------------------------------------
E.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
for p in sorted(glob.glob(os.path.join(SRC, "*.fbx"))):
    t = E.AssetImportTask()
    t.filename, t.destination_path, t.destination_name = p, F + "/Mesh", os.path.splitext(os.path.basename(p))[0]
    t.automated, t.replace_existing, t.save = True, True, False
    o = E.FbxImportUI()
    o.set_editor_property("import_materials", False)
    o.set_editor_property("import_textures", False)
    o.set_editor_property("import_as_skeletal", False)
    o.set_editor_property("mesh_type_to_import", E.FBXImportType.FBXIT_STATIC_MESH)
    sd = o.static_mesh_import_data
    sd.set_editor_property("combine_meshes", True)
    sd.set_editor_property("normal_import_method", E.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
    sd.set_editor_property("auto_generate_collision", False)
    t.options = o
    old = fresh(p, f"{F}/Mesh/{t.destination_name}")
    if not old:
        print("mesh", t.destination_name)
        tools.import_asset_tasks([t])
    sm = EAL.load_asset(f"{F}/Mesh/{t.destination_name}")
    b = sm.get_bounding_box()
    for i, s in enumerate(sm.get_editor_property("static_materials")):
        n = str(s.get_editor_property("material_slot_name")).split(".")[0]
        m = MIS.get(n) or (EAL.load_asset(f"{F}/Mat/" + ("M_ES_Rock_v2" if "boulder" in t.destination_name else "M_ES_Soil_v5")) if n == "earth" else None)
        if m and sm.get_material(i) != m:
            sm.set_material(i, m)
            old = False
        elif m:
            pass
        else:
            print("no material for", t.destination_name, n)
    if n_complex(sm):
        old = False
    if sm.get_name() == "SM_ES_petal" and not sm.get_editor_property("allow_cpu_access"):
        sm.set_editor_property("allow_cpu_access", True)
        old = False
    if old:
        continue
    if sm.get_num_triangles(0) > 20000:
        ns = sm.get_editor_property("nanite_settings")
        ns.set_editor_property("enabled", True)
        sm.set_editor_property("nanite_settings", ns)
    EAL.save_loaded_asset(sm)
    print(t.destination_name, sm.get_num_triangles(0), b.min, b.max)
E.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 1")

# ---- level --------------------------------------------------------------------------------------------------------------
if E.load_class(None, "/Script/UE5Game.OWEarthWorld"):
    MAP = f"{F}/Maps/Earth_World"
    if EAL.does_asset_exist(MAP):
        les.load_level(MAP)
    else:
        les.new_level(MAP)
    for a in eas.get_all_level_actors():
        if not isinstance(a, E.WorldSettings):
            eas.destroy_actor(a)
    sun = eas.spawn_actor_from_class(E.DirectionalLight, E.Vector(0, 0, 800), E.Rotator(roll=0, pitch=-31, yaw=50))
    c = sun.get_component_by_class(E.DirectionalLightComponent)
    for k, v in (("mobility", E.ComponentMobility.MOVABLE), ("intensity", 8.5), ("light_color", E.Color(b=205, g=232, r=255, a=255)), ("light_source_angle", 0.8), ("atmosphere_sun_light", True)):
        c.set_editor_property(k, v)
    sky = eas.spawn_actor_from_class(E.SkyLight, E.Vector(0, 0, 600), E.Rotator())
    c = sky.get_component_by_class(E.SkyLightComponent)
    c.set_editor_property("mobility", E.ComponentMobility.MOVABLE)
    c.set_editor_property("real_time_capture", True)
    eas.spawn_actor_from_class(E.SkyAtmosphere, E.Vector(0, 0, 0), E.Rotator())
    eas.spawn_actor_from_class(E.VolumetricCloud, E.Vector(0, 0, 0), E.Rotator())
    fog = eas.spawn_actor_from_class(E.ExponentialHeightFog, E.Vector(0, 0, 0), E.Rotator())
    c = fog.get_component_by_class(E.ExponentialHeightFogComponent)
    for k, v in (("fog_density", 0.014), ("fog_height_falloff", 0.06), ("fog_inscattering_luminance", E.LinearColor(0.30, 0.27, 0.23, 1)), ("enable_volumetric_fog", True), ("volumetric_fog_distance", 8000.0), ("volumetric_fog_extinction_scale", 1.0)):
        c.set_editor_property(k, v)
    ppv = eas.spawn_actor_from_class(E.PostProcessVolume, E.Vector(0, 0, 0), E.Rotator())
    ppv.set_editor_property("unbound", True)
    s = ppv.get_editor_property("settings")
    for n, v in (("auto_exposure_method", E.AutoExposureMethod.AEM_MANUAL), ("auto_exposure_apply_physical_camera_exposure", False), ("auto_exposure_bias", 0.15), ("bloom_intensity", 0.35), ("vignette_intensity", 0.35), ("motion_blur_amount", 0.25), ("color_saturation", E.Vector4(0.94, 0.94, 0.94, 1)), ("film_grain_intensity", 0.12), ("dynamic_global_illumination_method", E.DynamicGlobalIlluminationMethod.LUMEN), ("reflection_method", E.ReflectionMethod.LUMEN), ("lumen_final_gather_quality", 1.5)):
        s.set_editor_property("override_" + n, True)
        s.set_editor_property(n, v)
    ppv.set_editor_property("settings", s)
    eas.spawn_actor_from_class(E.load_class(None, "/Script/UE5Game.OWEarthWorld"), E.Vector(0, 0, 0), E.Rotator())
    eas.spawn_actor_from_class(E.PlayerStart, E.Vector(0, 0, 600), E.Rotator())
    ws = E.get_editor_subsystem(E.UnrealEditorSubsystem).get_editor_world().get_world_settings()
    ws.set_editor_property("default_game_mode", E.load_class(None, "/Script/UE5Game.OWEarthshipGameMode"))
    les.save_current_level()
    print("earth world ok")
