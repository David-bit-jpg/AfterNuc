# The ground of Mars and what lies on it, into the game: textures (mars_ground.py), stones (mars_rocks.py), their materials. Editor closed; run as a commandlet.
import glob
import os

import unreal as E

EAL, MEL = E.EditorAssetLibrary, E.MaterialEditingLibrary
tools = E.AssetToolsHelpers.get_asset_tools()
ROOT = E.Paths.convert_relative_path_to_full(E.Paths.project_dir())
F = "/Game/Mars"
MP, F1, F3 = E.MaterialProperty, E.CustomMaterialOutputType.CMOT_FLOAT1, E.CustomMaterialOutputType.CMOT_FLOAT3
ST = E.MaterialSamplerType
MPC = EAL.load_asset("/Game/Earth/Mat/MPC_Earth")
GT = "/Game/Earth/Tex/T_ES_ground_"


def fresh(src, asset):
    u = os.path.join(ROOT, "Content", asset.replace("/Game/", "") + ".uasset")
    return os.path.exists(u) and os.path.getmtime(u) >= os.path.getmtime(src)


for p in sorted(glob.glob(os.path.join(ROOT, "Art", "Mars", "tex", "T_MARS_*.png"))):
    n = os.path.splitext(os.path.basename(p))[0]
    if fresh(p, f"{F}/Tex/{n}"):
        continue
    t = E.AssetImportTask()
    t.filename, t.destination_path, t.destination_name, t.automated, t.replace_existing, t.save = p, F + "/Tex", n, True, True, False
    tools.import_asset_tasks([t])
    a = EAL.load_asset(f"{F}/Tex/{n}")
    if n.endswith("_normal"):
        a.set_editor_property("compression_settings", E.TextureCompressionSettings.TC_NORMALMAP); a.set_editor_property("srgb", False); a.set_editor_property("flip_green_channel", False)
    elif n.endswith("_orh"):
        a.set_editor_property("compression_settings", E.TextureCompressionSettings.TC_MASKS); a.set_editor_property("srgb", False)
    else:
        a.set_editor_property("compression_settings", E.TextureCompressionSettings.TC_BC7)
    a.set_editor_property("lod_group", E.TextureGroup.TEXTUREGROUP_WORLD)
    EAL.save_loaded_asset(a)
    print("TEX", n)


class G:
    def __init__(self, name):
        self.new = not EAL.does_asset_exist(f"{F}/Mat/{name}")
        self.m = tools.create_asset(name, f"{F}/Mat", E.Material, E.MaterialFactoryNew()) if self.new else EAL.load_asset(f"{F}/Mat/{name}")
        self.y = 0

    def node(self, cls, **kw):
        e = MEL.create_material_expression(self.m, cls, -1400, self.y); self.y += 110
        for k, v in kw.items():
            e.set_editor_property(k, v)
        return e

    def sc(self, n, d):
        return self.node(E.MaterialExpressionScalarParameter, parameter_name=n, default_value=d)

    def vec(self, n, d):
        return self.node(E.MaterialExpressionVectorParameter, parameter_name=n, default_value=E.LinearColor(*d))

    def tex(self, n, path, ty):
        return self.node(E.MaterialExpressionTextureObjectParameter, parameter_name=n, texture=EAL.load_asset(path), sampler_type=ty, sampler_source=E.SamplerSourceMode.SSM_WRAP_WORLD_GROUP_SETTINGS if "T_MARS" in path else E.SamplerSourceMode.SSM_FROM_TEXTURE_ASSET)

    def custom(self, code, ins, out):
        c = MEL.create_material_expression(self.m, E.MaterialExpressionCustom, -500, self.y)
        c.set_editor_property("output_type", out); c.set_editor_property("code", code); li = []
        for n, _ in ins:
            ci = E.CustomInput(); ci.set_editor_property("input_name", n); li.append(ci)
        c.set_editor_property("inputs", li)
        for n, e in ins:
            MEL.connect_material_expressions(e[0] if isinstance(e, tuple) else e, e[1] if isinstance(e, tuple) else "", c, n)
        return c

    def done(self, pairs):
        for e, p in pairs:
            MEL.connect_material_property(e, "", p)
        MEL.recompile_material(self.m); EAL.save_loaded_asset(self.m)


CABIN = "{ float3 cd_ = WP - MC; float lx_ = dot(cd_, MX); if (MI > 0.5 && abs(lx_) < 558.0 && length(cd_ - MX * lx_) < 190.0) return 0; } "


def cabin_ins(g):
    out = []
    for n, k in (("MC", "ShipC"), ("MX", "ShipX"), ("MI", "Inside")):
        e = g.node(E.MaterialExpressionCollectionParameter, collection=MPC); e.set_editor_property("parameter_name", k); out.append((n, e))
    return out


COL, MASK, NORM, LIN = ST.SAMPLERTYPE_COLOR, ST.SAMPLERTYPE_MASKS, ST.SAMPLERTYPE_NORMAL, ST.SAMPLERTYPE_LINEAR_COLOR
LAY = ("dust", "sand", "gravel", "rock", "ice")
g = G("M_MARS_Ground_v33")
if g.new:
    for k, v in (("tangent_space_normal", False), ("blend_mode", E.BlendMode.BLEND_MASKED), ("two_sided", True)):
        g.m.set_editor_property(k, v)
    wp = g.node(E.MaterialExpressionWorldPosition)
    wp0 = g.node(E.MaterialExpressionWorldPosition, world_position_shader_offset=E.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)
    uv, cam = g.node(E.MaterialExpressionTextureCoordinate), g.node(E.MaterialExpressionCameraPositionWS)
    focus = g.vec("Focus", (0, 0, 0, 0)); hole = g.sc("Hole", 0.0); orgf = g.vec("OrgF", (0, 0, 0, 0))
    size, patch, pc, org, fr, du = g.sc("Size", 24000.0), g.sc("Patch", 0.0), g.vec("PatchC", (0, 0, 0, 0)), g.vec("Org", (0, 0, 0, 0)), g.sc("Frost", 0), g.sc("Dust", 0)
    RT = "/Game/Earth/Tex/RT_Heave"
    heave, hm, dm = g.tex("Heave", RT, LIN), g.tex("HMap", RT, LIN), g.tex("DMap", RT, LIN)
    ct, nt = g.tex("Col", GT + "rock_base", COL), g.tex("Nrm", GT + "rock_height", MASK)
    pct, pnt = g.tex("PCol", GT + "rock_base", COL), g.tex("PNrm", GT + "rock_height", MASK)
    T = [(l[0].upper() + c, g.tex(l[0].upper() + c, f"{F}/Tex/T_MARS_{l}_{s}", ty)) for l in LAY for c, s, ty in (("B", "base", COL), ("N", "normal", NORM), ("O", "orh", MASK))] + [("T" + c, g.tex("T" + c, f"{F}/Tex/T_MARS_grit_{s}", ty)) for c, s, ty in (("B", "base", COL), ("N", "normal", NORM), ("O", "orh", MASK))]
    HT = [t for t in T if t[0] in ("DO", "SO", "GO", "RO")]
    WIN = "float2 wu = (WP.xy - Org.xy) / Size + 0.5; float win = all(wu > 0.003) && all(wu < 0.997) ? 1 : 0; float2 wt = wu - 0.5 + OrgF.xy; "
    sun, gust, edge, tm = g.vec("SunD", (0.5, 0.2, 0.7, 0)), g.sc("Gust", 0.3), g.sc("Edge", 640.0), g.node(E.MaterialExpressionTime)
    # what lies where: the same sum for the shape of the ground and for its look
    KIND = """
float kR = saturate((max(mn.a * 1.25 - 0.35, steep) + (ro - 0.5) * 0.7 + (m1 - 0.5) * 0.3) * 2.4 - 0.45);
float kS = saturate((mc.a + (0.5 - so) * 0.35 + (m2 - 0.5) * 0.3) * 3.0 - 0.9) * (1 - kR);
float kG = saturate((mn.a * 0.9 + (m2 - 0.42) * 2.2 + (m1 - 0.5) * 1.4) * 2.2) * (1 - kR) * (1 - kS);
kG = max(kG, saturate(hv * 1.3)); kR = saturate(kR - hv);
float kD = saturate(1 - kR - kS - kG); float tot = kD + kS + kG + kR; kD /= tot; kS /= tot; kG /= tot; kR /= tot;
// stony here, drifted over with dust there
float fm = DO.SampleLevel(View.MaterialTextureBilinearWrapedSampler, WP.xy / 1370.0, 7).b * 0.5 + GO.SampleLevel(View.MaterialTextureBilinearWrapedSampler, WP.yx / 4300.0, 6).b * 0.5;
fm = lerp(0.45, 1.15, smoothstep(0.478, 0.552, fm + (m1 - 0.5) * 0.15 + kG * 0.012 + hv * 0.1));
"""
    # The sheets themselves never move: where they lie is added here, so the renderer knows the ground stands still.
    wpo = g.custom("float3 Sh = Patch > 0.5 ? float3(PatchC.xy - Anchor.xy, 0) : float3(0, 0, 0); WP += Sh; " + WIN + """
if (win < 0.5) return Sh;
#define SV View.MaterialTextureBilinearWrapedSampler
float a = Heave.SampleLevel(HeaveSampler, wu, 0).r; float lump = 0.55 + 0.45 * sin(WP.x / 61.0 + sin(WP.y / 37.0) * 2.0) * sin(WP.y / 53.0 + sin(WP.x / 43.0) * 2.0);
float dp;
{ float2 st = wt * 2048.0 - 0.5, fi = floor(st), f = st - fi; float2 w0 = (1 - f) * (1 - f) * (1 - f) / 6.0, w1 = (3 * f * f * f - 6 * f * f + 4) / 6.0, w3 = f * f * f / 6.0, w2 = 1 - w0 - w1 - w3;
  float2 g0 = w0 + w1, g1 = w2 + w3, h0 = (fi - 0.5 + w1 / g0) / 2048.0, h1 = (fi + 1.5 + w3 / g1) / 2048.0;
  dp = g0.y * (g0.x * DMap.SampleLevel(DMapSampler, float2(h0.x, h0.y), 0).r + g1.x * DMap.SampleLevel(DMapSampler, float2(h1.x, h0.y), 0).r) + g1.y * (g0.x * DMap.SampleLevel(DMapSampler, float2(h0.x, h1.y), 0).r + g1.x * DMap.SampleLevel(DMapSampler, float2(h1.x, h1.y), 0).r); }
a = saturate(a); a = a * a * (3 - 2 * a); float z = a * (55.0 + 30.0 * lump) + dp;
if (Patch > 0.5) {
 float2 q = abs(WP.xy - PatchC.xy); float qm = max(q.x, q.y); float2 qf2 = abs(WP.xy - Focus.xy); float qf = max(qf2.x, qf2.y);
 float4 mc = PCol.SampleLevel(PColSampler, (wu * 256.0 + 2.5) / 261.0, 0), mn = PNrm.SampleLevel(PNrmSampler, (wu * 256.0 + 2.5) / 261.0, 0);
 float2 p = WP.xy / 400.0; float mip = 5.0 + 0.6 * smoothstep(150.0, 320.0, qf) + 1.9 * smoothstep(320.0, 960.0, qf); float hv = saturate(a * 2.4);
 float m1 = DO.SampleLevel(SV, WP.xy / 5300.0, 5).b, m2 = GO.SampleLevel(SV, WP.yx / 23700.0, 5).b, ro = RO.SampleLevel(SV, p, mip).b, so = SO.SampleLevel(SV, p, mip).b;
 float steep = saturate((0.88 - (mn.z * 2 - 1)) * 6.0);
""" + KIND + """
 float pk = saturate(-dp / 5.0);
 float h = (DO.SampleLevel(SV, p, mip).b - 0.52) * 24.0 * kD * fm * (1 - 0.85 * pk) + (GO.SampleLevel(SV, p, mip).b - 0.53) * 24.0 * kG * fm * (1 - 0.35 * pk) + (so - 0.5) * 5.0 * kS * (1 - 0.9 * pk) + (ro - 0.55) * 11.0 * kR;                       // pressed flat under whatever went over it
 { float up = saturate(dp / 5.0); h += ((DO.SampleLevel(SV, p * 2.3, max(mip - 1.0, 3.0)).b - 0.45) * 26.0 + (GO.SampleLevel(SV, p * 0.8, max(mip - 1.0, 3.0)).b - 0.5) * 14.0) * up; }
 h = max(h, -7.0);
 float hf = HMap.SampleLevel(HMapSampler, wt, 0).r;
 { float2 l0 = floor(WP.xy / Next) * Next, lf = (WP.xy - l0) / Next; float2 c0 = wt + (l0 - WP.xy) / Size; float d = Next / Size;
   float hc = lerp(lerp(HMap.SampleLevel(HMapSampler, c0, 0).r, HMap.SampleLevel(HMapSampler, c0 + float2(d, 0), 0).r, lf.x), lerp(HMap.SampleLevel(HMapSampler, c0 + float2(0, d), 0).r, HMap.SampleLevel(HMapSampler, c0 + float2(d, d), 0).r, lf.x), lf.y);
   hf = lerp(hf, hc, smoothstep(Edge * 0.84, Edge * 0.97, qm)); }
 z += hf - WP.z + h * (1 - smoothstep(900.0, 1600.0, qf)) - (qm > Edge - 0.25 ? 14.0 : 0.0) - (qm < Hole - 0.25 ? 1.2 + 8.0 * saturate((Hole - qm) / (2.0 * Stp) - 0.5) : 0.0);
}
if (Patch < 0.5) { float2 we0 = abs(wu - 0.5); float w0 = saturate((0.47 - max(we0.x, we0.y)) / 0.06); z = (HMap.SampleLevel(HMapSampler, wt, 0).r - WP.z) * w0 + z * w0; float2 q0 = abs(WP.xy - PatchC.xy); z -= max(q0.x, q0.y) < 1906.0 ? 1.2 : 0.0; }
return Sh + float3(0, 0, z);""", [("WP", wp0), ("Heave", heave), ("HMap", hm), ("DMap", dm), ("Size", size), ("Patch", patch), ("PatchC", pc), ("Org", org), ("OrgF", orgf), ("PCol", pct), ("PNrm", pnt), ("Edge", edge), ("Focus", focus), ("Hole", hole), ("Stp", g.sc("Stp", 1.0)), ("Next", g.sc("Next", 4.0)), ("Anchor", g.vec("Anchor", (0, 0, 0, 0))), ("Cam", cam)] + HT, F3)
    MAIN = WIN + """
#define SS View.MaterialTextureBilinearWrapedSampler
float2 pu = (wu * 256.0 + 2.5) / 261.0; float2 we = abs(wu - 0.5); float wb = Patch > 0.5 ? 1.0 : saturate((0.47 - max(we.x, we.y)) / 0.06);
float4 mc = PCol.Sample(PColSampler, pu), mn = PNrm.Sample(PNrmSampler, pu);
if (Patch < 0.5) { mc = lerp(Col.Sample(ColSampler, UV), mc, wb); mn = lerp(Nrm.Sample(NrmSampler, UV), mn, wb); }
float3 gn = normalize(mn.xyz * 2 - 1);
if (wb > 0.001) { float e = 12.0 / Size; float3 gh = normalize(float3(HMap.SampleLevel(HMapSampler, wt - float2(e, 0), 0).r - HMap.SampleLevel(HMapSampler, wt + float2(e, 0), 0).r, HMap.SampleLevel(HMapSampler, wt - float2(0, e), 0).r - HMap.SampleLevel(HMapSampler, wt + float2(0, e), 0).r, 24.0)); gn = normalize(lerp(gn, gh, wb)); }
float2 qfp2 = abs(WP.xy - Focus.xy); float qfp = max(qfp2.x, qfp2.y);
float dp = win > 0.5 ? DMap.SampleLevel(DMapSampler, wt, 0).r : 0, hv = win > 0.5 ? saturate(Heave.SampleLevel(HeaveSampler, wu, 0).r * 2.4) : 0;
float3 fn = normalize(cross(ddy(WP), ddx(WP))); fn = fn.z < 0 ? -fn : fn; fn = normalize(lerp(gn, fn, 1 - smoothstep(180.0, 480.0, length(WP - Cam)))); float3 sn = normalize(lerp(gn, fn, max(saturate(abs(dp) * 0.8 + hv * 1.2) * 0.8, 0.0)));
float ds = length(WP - Cam);
// three sizes of the same stuff, each giving way to the next as it goes off, so no pattern is seen to repeat
float2 p1 = WP.xy / 400.0, p2 = float2(WP.x * 0.8 - WP.y * 0.6, WP.x * 0.6 + WP.y * 0.8) / 1730.0, p3 = float2(WP.x * 0.6 + WP.y * 0.8, -WP.x * 0.8 + WP.y * 0.6) / 11900.0;
float f1 = 1 - smoothstep(700.0, 3600.0, ds), f2 = 1 - smoothstep(9000.0, 45000.0, ds), f3 = 1 - smoothstep(60000.0, 500000.0, ds);
float w1 = 0.15 + 0.85 * f1, w2 = (1 - f1 * 0.72) * (0.1 + 0.9 * f2), w3 = (1 - f2 * 0.8); float ws = w1 + w2 + w3; w1 /= ws; w2 /= ws; w3 /= ws;
float3 an = pow(abs(gn), 6); an /= an.x + an.y + an.z;
#define TP(X, k) (X.Sample(SS, float2(WP.y, -WP.z) * k) * an.x + X.Sample(SS, float2(WP.x, -WP.z) * k) * an.y + X.Sample(SS, WP.xy * k) * an.z)
#define A3(X) (X.Sample(SS, p1) * w1 + X.SampleBias(SS, p2, 2.2) * w2 + X.SampleBias(SS, p3, 4.5) * w3)
#define R3(X) (TP(X, 0.0025) * w1 + TP(X, 0.00058) * w2 + TP(X, 0.000084) * w3)
float m1 = DO.SampleLevel(SS, WP.xy / 5300.0, 5).b, m2 = GO.SampleLevel(SS, WP.yx / 23700.0, 5).b;
float ro = R3(RO).b, go = A3(GO).b, so = A3(SO).b;
float steep = saturate((0.88 - (mn.z * 2 - 1)) * 6.0);
""" + KIND + """
float pr = saturate(-dp / 9.0);
float2 p0 = WP.xy / 61.0; float f0 = 1 - smoothstep(160.0, 1100.0, ds); float f00 = 1 - smoothstep(70.0, 380.0, ds); float2 p00 = float2(WP.x * 0.8 + WP.y * 0.6, WP.y * 0.8 - WP.x * 0.6) / 17.0; float kg0 = f0 * (kD + kS * 0.65 + kG * 0.75 + kR * 0.45);
float gu = DO.Sample(SS, WP.xy / 137.0).b; kg0 *= lerp(0.55, 1.0, saturate(gu * 2.4 - 0.7));
float io = IO.Sample(SS, p1).b; float ice = saturate(Frost * 2.7 - 0.55 * (1 - io) - saturate((0.93 - sn.z) * 5.0) * 0.7 - pr * 0.8 - (m1 - 0.5) * 0.9 - kR * 0.25); ice = smoothstep(0.1, 0.75, ice) * saturate(Frost * 5.0);
"""
    ins = [("WP", wp), ("UV", uv), ("Cam", cam), ("Col", ct), ("Nrm", nt), ("PCol", pct), ("PNrm", pnt), ("Heave", heave), ("HMap", hm), ("DMap", dm), ("Size", size), ("Patch", patch), ("Org", org), ("OrgF", orgf), ("Focus", focus), ("Frost", fr), ("Dust", du), ("SunD", sun), ("Gust", gust), ("Clock", tm)] + T
    c = g.custom(MAIN + """
float3 k = 0;
k += A3(DB).rgb * kD; k += A3(SB).rgb * kS; k += A3(GB).rgb * kG; k += R3(RB).rgb * kR;
float ml = dot(mc.rgb, float3(0.45, 0.4, 0.15)); float3 hue = mc.rgb / max(ml, 0.02); hue = lerp(hue, float3(1.30, 0.90, 0.62), 0.5);
float kl = dot(k, float3(0.45, 0.4, 0.15)); k = lerp(k, kl * hue, 0.35) * clamp(lerp(1.0, ml / 0.165, 0.55), 0.55, 1.45);
k *= lerp(0.80, 1.18, m1) * lerp(0.88, 1.12, m2);
{ float cover = saturate(1.05 - fm * 1.15) * (kD + kG * 0.8); float lum0 = dot(k, float3(0.45, 0.4, 0.15)); k = lerp(k, float3(0.315, 0.162, 0.082) * lerp(0.85, 1.12, saturate(lum0 * 7.0)) , cover * 0.85); }
float3 gr = TB.Sample(SS, p0).rgb; float4 go0 = TO.Sample(SS, p0);
k *= lerp(1.0, clamp(gr / float3(0.205, 0.110, 0.062), 0.15, 3.0), kg0 * 1.0); k *= lerp(1.0, lerp(0.45, 1.15, go0.r), kg0 * 0.7);
{ float stp = saturate((0.80 - fn.z) * 3.2) * (Patch > 0.5 && Patch < 3.5 ? 1 : 0); float2 qs = abs(fn.x) > abs(fn.y) ? WP.yz : WP.xz; float3 sg = TB.Sample(SS, qs / 61.0).rgb; float3 sb = DB.SampleLevel(SS, p1, 5).rgb * (kD + kS) + GB.SampleLevel(SS, p1, 5).rgb * kG + RB.SampleLevel(SS, p1, 5).rgb * kR; k = lerp(k, sb * clamp(sg / float3(0.205, 0.110, 0.062), 0.25, 2.2) * 0.80, stp); }
k *= lerp(1.0, clamp(TB.Sample(SS, p00).rgb / float3(0.205, 0.110, 0.062), 0.3, 2.2), f00 * 0.7);
// small shadows: from this grain towards the sun, is something in the way?
float shd = 0; float sm = log2(max(ds, 30.0) * 0.034) + 0.5; if (ds < 900.0 && SunD.z > 0.01) { float2 l = SunD.xy / max(SunD.z, 0.16); float hh = DO.SampleLevel(SS, p1, sm).b * kD + GO.SampleLevel(SS, p1, sm).b * kG; hh *= 24.0; [unroll] for (int si = 1; si <= 5; si++) { float t = si * si * 0.42; float2 sp = p1 + l * t / 400.0; float h2 = (DO.SampleLevel(SS, sp, sm).b * kD + GO.SampleLevel(SS, sp, sm).b * kG) * 24.0; shd = max(shd, saturate((h2 - hh - t) * 1.1)); } shd *= 1 - smoothstep(350.0, 900.0, ds); }
k *= 1 - 0.45 * shd * saturate(fm) * (1 - ice) * (1 - pr);
// sand running before the wind, in long thin snakes a hand above the ground
{ float2 wd = normalize(float2(0.9, 0.4)); float u = dot(WP.xy, wd), v = dot(WP.xy, float2(-wd.y, wd.x)); float tt = Clock * 300.0; float w0 = sin(v / 310.0 + sin(u / 900.0 - Clock * 0.5) * 1.6) * 0.5 + 0.5; float s1 = DO.SampleLevel(SS, float2((u - tt) / 5200.0, v / 610.0 + sin(u / 1300.0 - Clock * 0.8) * 0.08), 4).b, s2 = DO.SampleLevel(SS, float2((u - tt * 1.5) / 2100.0, v / 260.0), 4).b; float sn_ = smoothstep(0.46, 0.66, s1 * 0.65 + s2 * 0.35) * w0 * (1 - smoothstep(2500.0, 9000.0, ds)); k = lerp(k, float3(0.40, 0.215, 0.115), saturate(sn_ * (Gust - 0.45) * 0.30) * (1 - pr * 0.7) * (1 - ice * 0.6)); }
k *= lerp(1.0, lerp(0.55, 1.12, A3(GO).r), kG * 0.6) * lerp(1.0, lerp(0.7, 1.1, A3(SO).r), kS * 0.6);
k = lerp(k, k * float3(0.66, 0.60, 0.57), pr * (1 - kR) * (1 - 0.5 * kG));
k = lerp(k, k * float3(0.70, 0.65, 0.62), saturate(dp / 5.0) * 0.85);      // pressed down: the bright crust is broken, what is under it is darker
k = lerp(k, float3(0.33, 0.165, 0.08) * (0.8 + 0.3 * go), Dust * 0.35 * (1 - kS) * saturate(gn.z * 2 - 1));
k = lerp(dot(k, float3(0.3, 0.59, 0.11)).xxx * float3(1.22, 0.98, 0.76), k, 0.55) * 1.06;
{ float lk = dot(k, float3(0.3, 0.59, 0.11)); float v1 = DO.SampleLevel(SS, WP.xy / 9100.0, 6).b, v2 = GO.SampleLevel(SS, WP.yx / 31000.0, 6).b, v3 = SO.SampleLevel(SS, WP.xy / 2300.0, 5).b;
  k = lerp(k, lk * float3(1.42, 0.98, 0.66) * 1.22, kR * 0.70);                                   // bedrock: pale, warm
  k = lerp(k, lk * float3(0.92, 0.90, 0.88) * 0.72, kS * 0.75);                                   // sand: dark, grey, a little blue beside the rest
  k *= lerp(float3(0.78, 0.86, 0.97), float3(1.26, 1.02, 0.80), smoothstep(0.42, 0.58, v1));
  { float v4 = RO.SampleLevel(SS, WP.yx / 17000.0, 6).b; k = lerp(k, dot(k, float3(0.3, 0.59, 0.11)) * float3(0.62, 0.60, 0.64), smoothstep(0.56, 0.66, v4) * 0.55 * (1 - kR)); }      // streaks of dark basalt sand      // patches of rustier and greyer ground
  k *= lerp(0.84, 1.16, smoothstep(0.40, 0.60, v2)) * lerp(0.93, 1.07, v3); }
k = lerp(k, A3(IB).rgb * 1.15, ice);
return saturate(k);""", ins, F3)
    n = g.custom(MAIN + """
#define U2(v) (v.xy * 2 - 1)
#define AN(X) (U2(X.Sample(SS, p1)) * w1 * 1.0 + U2(X.SampleBias(SS, p2, 2.2)) * w2 * 0.9 + U2(X.SampleBias(SS, p3, 4.5)) * w3 * 0.6)
float dmp = saturate((fn.z - 0.45) * 2.2) * lerp(0.75, 1.0, smoothstep(160.0, 300.0, qfp)); float2 t = AN(DN) * kD * 0.8 + AN(SN) * kS * 1.0 + AN(GN) * kG * 1.0; t = lerp(t, AN(IN) * 0.8 + t * 0.3, ice) * (1 - pr * 0.6);
t = t * 1.15 * dmp * lerp(0.30, 1.0, saturate(fm)) * lerp(1.0, 0.40, smoothstep(1200.0, 9000.0, ds)) + U2(TN.Sample(SS, p00)) * f00 * 0.6 + U2(TN.Sample(SS, p0)) * kg0 * 0.75 * (1 - ice * 0.5);
float3 d = float3(t, 0);
#define TRN(X, k) (float3(0, U2(X.Sample(SS, float2(WP.y, -WP.z) * k)) * float2(1, -1)) * an.x + float3(U2(X.Sample(SS, float2(WP.x, -WP.z) * k)) * float2(1, -1), 0).xzy * an.y + float3(U2(X.Sample(SS, WP.xy * k)), 0) * an.z)
d += (TRN(RN, 0.0025) * w1 + TRN(RN, 0.00058) * w2 + TRN(RN, 0.000084) * w3 * 0.7) * kR * (1 - ice * 0.6);
d -= sn * dot(d, sn) * 0.8;
return normalize(sn + d * 1.15);""", ins, F3)
    r = g.custom(MAIN + "float q = A3(DO).g * kD + A3(SO).g * kS + A3(GO).g * kG + R3(RO).g * kR; return lerp(q, 0.55, ice);", ins, F1)
    ao = g.custom(MAIN + "float q = A3(DO).r * kD + A3(SO).r * kS + A3(GO).r * kG + R3(RO).r * kR; return lerp(1.0, saturate(q * 1.5), 0.8) * lerp(1.0, saturate(TO.Sample(SS, p0).r * 1.4), kg0 * 0.6);", ins, F1)
    mk = g.custom(CABIN + "float2 q = abs(WP.xy - PatchC.xy); if (Patch < 0.5 && max(q.x, q.y) < 1850.0) return 0; return 1;", [("WP", wp), ("Patch", patch), ("PatchC", pc)] + cabin_ins(g), F1)
    g.done([(c, MP.MP_BASE_COLOR), (n, MP.MP_NORMAL), (r, MP.MP_ROUGHNESS), (ao, MP.MP_AMBIENT_OCCLUSION), (mk, MP.MP_OPACITY_MASK), (wpo, MP.MP_WORLD_POSITION_OFFSET), (g.node(E.MaterialExpressionConstant, r=0.22), MP.MP_SPECULAR)])
g = G("M_MARS_Rock_v11")
if g.new:
    for k, v in (("used_with_instanced_static_meshes", True), ("used_with_nanite", True), ("tangent_space_normal", False), ("blend_mode", E.BlendMode.BLEND_MASKED)):
        g.m.set_editor_property(k, v)
    wp, vn, vc = g.node(E.MaterialExpressionWorldPosition), g.node(E.MaterialExpressionVertexNormalWS), g.node(E.MaterialExpressionVertexColor)
    fr, du, icy = g.sc("Frost", 0), g.sc("Dust", 0), g.sc("Icy", 0)
    tone = g.vec("Tone", (1, 1, 1, 0))
    try:
        ipc = g.node(E.MaterialExpressionTransformPosition, transform_source_type=E.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_INSTANCE, transform_type=E.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_WORLD)
        MEL.connect_material_expressions(g.node(E.MaterialExpressionConstant3Vector, constant=E.LinearColor(0, 0, 0, 0)), "", ipc, "")
    except Exception as e:
        print("INSTANCE POS", e); ipc = g.node(E.MaterialExpressionObjectPositionWS)
    B, N, O, DB, IB, IN = g.tex("RB", f"{F}/Tex/T_MARS_rock_base", COL), g.tex("RN", f"{F}/Tex/T_MARS_rock_normal", NORM), g.tex("RO", f"{F}/Tex/T_MARS_rock_orh", MASK), g.tex("DB", f"{F}/Tex/T_MARS_dust_base", COL), g.tex("IB", f"{F}/Tex/T_MARS_ice_base", COL), g.tex("IN", f"{F}/Tex/T_MARS_ice_normal", NORM)
    MAIN = """
#define SS View.MaterialTextureBilinearWrapedSampler
float3 gn = normalize(VN); float3 an = pow(abs(gn), 6); an /= an.x + an.y + an.z;
#define TP(X, k) (X.Sample(SS, float2(WP.y, -WP.z) * k) * an.x + X.Sample(SS, float2(WP.x, -WP.z) * k) * an.y + X.Sample(SS, WP.xy * k) * an.z)
float4 a = TP(RB, 0.0075), o = TP(RO, 0.0075), o2 = TP(RO, 0.0021);
float cv = VC.r; float dsr = length(WP - Cam); float nr = 1 - smoothstep(150.0, 900.0, dsr); float4 a3 = TP(RB, 0.031); a.rgb *= lerp(1.0, clamp(a3.rgb / float3(0.18, 0.105, 0.065), 0.4, 1.9), 0.55 * nr);
float up = smoothstep(0.50, 0.92, gn.z + (o.b - 0.5) * 0.35 + (o2.b - 0.5) * 0.3);
float dust = saturate(up * 0.55 + smoothstep(0.55, 0.85, cv) * 0.55 * saturate(gn.z + 0.4) + smoothstep(0.22, 0.0, VB) * 0.75 + Dust * 0.3 * up);
float ice = smoothstep(0.15, 0.8, saturate(Frost * 1.8 * (0.35 + 0.65 * smoothstep(-0.1, 0.8, gn.z)) - 0.5 * (1 - o.b)));
"""
    ins = [("WP", wp), ("VN", vn), ("VC", vc), ("VG", (vc, "G")), ("VB", (vc, "B")), ("Cam", g.node(E.MaterialExpressionCameraPositionWS)), ("Frost", fr), ("Dust", du), ("Soil", g.sc("Soil", 0)), ("Tone", (tone, "RGBA")), ("IPc", ipc), ("Icy", icy), ("RB", B), ("RN", N), ("RO", O), ("DB", DB), ("IB", IB), ("IN", IN)]
    c = g.custom(MAIN + "float3 k = a.rgb * lerp(0.62, 0.90, VG); k = lerp(dot(k, float3(0.3, 0.59, 0.11)).xxx * float3(1.04, 0.98, 0.94), k, 0.30) * lerp(1.15, 0.70, smoothstep(0.35, 0.85, cv)) * 0.80; { float lk = dot(k, float3(0.3, 0.59, 0.11)); float hv_ = frac(sin(dot(floor(IPc.xy / 7.0), float2(12.9898, 78.233))) * 43758.5453); float h2 = frac(hv_ * 7.3), h3 = frac(hv_ * 31.7); float3 pal = h2 < 0.30 ? float3(1.42, 0.90, 0.62) : h2 < 0.58 ? float3(1.22, 1.06, 0.84) : h2 < 0.86 ? float3(0.96, 0.96, 1.02) : float3(0.56, 0.55, 0.60); k = lerp(k, lk * Tone.rgb * lerp(0.72, 1.30, hv_), Tone.a) * lerp(float3(1, 1, 1), pal, 0.62) * lerp(0.9, 1.1, h3); } k = lerp(k, TP(IB, 0.006).rgb * lerp(float3(0.75, 0.80, 0.86), float3(0.9, 0.82, 0.74), VG), Icy); { float3 e = TP(DB, 0.004).rgb; e = lerp(dot(e, float3(0.3, 0.59, 0.11)).xxx * float3(1.16, 0.99, 0.82), e, 0.42) * 1.06 * float3(0.74, 0.69, 0.66) * 1.25; k = lerp(k, e * lerp(1.1, 0.8, smoothstep(0.35, 0.85, cv)), Soil); } k = lerp(k, lerp(dot(TP(DB, 0.0025).rgb, 0.333).xxx * float3(1.2, 0.98, 0.8), TP(DB, 0.0025).rgb, 0.45) * 1.0, dust * (1 - Soil) * (1 - 0.6 * Icy)); return saturate(lerp(k, float3(0.60, 0.60, 0.63) * (0.8 + 0.3 * o.b), ice));", ins, F3)
    n = g.custom(MAIN + """
#define U2(v) (v.xy * 2 - 1)
#define TRN(X, k) (float3(0, U2(X.Sample(SS, float2(WP.y, -WP.z) * k)) * float2(1, -1)) * an.x + float3(U2(X.Sample(SS, float2(WP.x, -WP.z) * k)) * float2(1, -1), 0).xzy * an.y + float3(U2(X.Sample(SS, WP.xy * k)), 0) * an.z)
float3 d = lerp(TRN(RN, 0.0075) * 0.55 + TRN(RN, 0.0021) * 0.35 + TRN(RN, 0.031) * 0.5 * nr, TRN(IN, 0.006) * 0.8, Icy) * (1 - 0.55 * dust) * (1 - ice * 0.4); return normalize(gn + d - gn * dot(d, gn));""", ins, F3)
    r = g.custom(MAIN + "return lerp(lerp(lerp(0.80, 0.34, Icy), 0.95, dust * (1 - 0.7 * Icy)), 0.6, ice);", ins, F1)
    ao = g.custom("return saturate(1.15 - 0.45 * smoothstep(0.5, 0.95, VC.r));", [("VC", vc)], F1)
    mk = g.custom(CABIN + "return 1;", [("WP", wp)] + cabin_ins(g), F1)
    # A stone lies in the ground: where the ground under it has been pressed down, it has gone down with it. Read from the map of prints, no sums on the processor.
    try:
        ip = g.node(E.MaterialExpressionTransformPosition, transform_source_type=E.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_INSTANCE, transform_type=E.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_WORLD)
        MEL.connect_material_expressions(g.node(E.MaterialExpressionConstant3Vector, constant=E.LinearColor(0, 0, 0, 0)), "", ip, "")
    except Exception as e:
        print("INSTANCE POS", e); ip = g.node(E.MaterialExpressionObjectPositionWS)
    wpo = g.custom("float2 wu = (IP.xy - Org.xy) / Size + 0.5; if (any(wu < 0.003) || any(wu > 0.997)) return 0; float2 wt = wu - 0.5 + OrgF.xy; return float3(0, 0, min(0.0, DMap.SampleLevel(DMapSampler, wt, 0).r) * 0.9);", [("IP", ip), ("Org", g.vec("Org", (0, 0, 0, 0))), ("OrgF", g.vec("OrgF", (0, 0, 0, 0))), ("Size", g.sc("Size", 6000.0)), ("DMap", g.tex("DMap", "/Game/Earth/Tex/RT_Heave", LIN))], F3)
    g.done([(wpo, MP.MP_WORLD_POSITION_OFFSET), (c, MP.MP_BASE_COLOR), (n, MP.MP_NORMAL), (r, MP.MP_ROUGHNESS), (ao, MP.MP_AMBIENT_OCCLUSION), (mk, MP.MP_OPACITY_MASK), (g.node(E.MaterialExpressionConstant, r=0.3), MP.MP_SPECULAR)])
rock = g.m
g = G("M_MARS_Dust_v3")      # a cloud of dust: soft, torn, thicker below; bright when the sun is behind it
if g.new:
    for k, v in (("blend_mode", E.BlendMode.BLEND_TRANSLUCENT), ("shading_model", E.MaterialShadingModel.MSM_UNLIT), ("two_sided", True), ("used_with_instanced_static_meshes", True)):
        g.m.set_editor_property(k, v)
    uv, wp, cam, t = g.node(E.MaterialExpressionTextureCoordinate), g.node(E.MaterialExpressionWorldPosition), g.node(E.MaterialExpressionCameraPositionWS), g.node(E.MaterialExpressionTime)
    al, sp = g.node(E.MaterialExpressionPerInstanceCustomData, data_index=0), g.node(E.MaterialExpressionPerInstanceCustomData, data_index=1)
    nt = g.tex("N", "/Game/Earth/Tex/T_ES_ground_broken_height", MASK)
    SH = "float2 c = UV - 0.5; float r = length(c) * 2; float a = N.Sample(NSampler, UV * 0.40 + frac(Seed * 0.37) + T * 0.012).r, b = N.Sample(NSampler, UV * 1.1 + frac(Seed * 0.71) - T * 0.03).r, d = N.Sample(NSampler, UV * 3.1 + frac(Seed * 0.13)).r; float body = saturate(1.15 - r - (0.55 - a) * 1.3 - (0.5 - b) * 0.55); float den = smoothstep(0.0, 0.75, body) * saturate(1 - r) * (0.75 + 0.5 * d); "
    o = g.custom(SH + "return saturate(A * den * den * 1.5);", [("UV", uv), ("N", nt), ("A", al), ("Seed", sp), ("T", t)], F1)
    c = g.custom(SH + "float3 v = normalize(WP - Cam); float m = dot(v, normalize(SunD.xyz)); float hg = 0.20 + 0.80 * pow(saturate(m * 0.5 + 0.5), 3) + 1.7 * pow(saturate(m), 10); float3 dust = float3(0.52, 0.34, 0.22); float thick = saturate(den * A * 2.0); return dust * (Air.rgb * 1.1 + float3(1.15, 0.98, 0.78) * Sun * hg * lerp(1.0, 0.62, thick) * lerp(0.8, 1.15, b));", [("UV", uv), ("N", nt), ("A", al), ("Seed", sp), ("T", t), ("WP", wp), ("Cam", cam), ("SunD", g.vec("SunD", (0.5, 0.2, 0.7, 0))), ("Air", g.vec("Air", (0.3, 0.2, 0.13, 0))), ("Sun", g.sc("Sun", 1))], F3)
    df = g.node(E.MaterialExpressionDepthFade, fade_distance_default=60.0); MEL.connect_material_expressions(o, "", df, "Opacity")
    g.done([(c, MP.MP_EMISSIVE_COLOR), (df, MP.MP_OPACITY)])
g = G("M_MARS_Digit_v1")     # lit strokes over the finished picture, but only where nothing stands nearer than they do
if g.new:
    for k, v in (("shading_model", E.MaterialShadingModel.MSM_UNLIT), ("blend_mode", E.BlendMode.BLEND_ADDITIVE), ("two_sided", True), ("translucency_pass", E.MaterialTranslucencyPass.MTP_AFTER_MOTION_BLUR)):
        g.m.set_editor_property(k, v)
    c = g.custom("return C * 1.5 * saturate((SD + 6.0 - PD) / 3.0);", [("C", g.node(E.MaterialExpressionVertexColor)), ("SD", g.node(E.MaterialExpressionSceneDepth)), ("PD", g.node(E.MaterialExpressionPixelDepth))], F3)
    g.done([(c, MP.MP_EMISSIVE_COLOR)])
g = G("M_MARS_Mote_v1")      # a grain in the air
if g.new:
    g.m.set_editor_property("used_with_instanced_static_meshes", True)
    g.done([(g.node(E.MaterialExpressionConstant3Vector, constant=E.LinearColor(0.42, 0.22, 0.11, 1)), MP.MP_BASE_COLOR), (g.node(E.MaterialExpressionConstant, r=0.9), MP.MP_ROUGHNESS)])
g = G("M_MARS_Night_v2")
if g.new:
    src = open(os.path.join(ROOT, "Tools", "mars_import.py"), encoding="utf-8").read()
    i = src.index('g = G("M_MARS_Stars_v1")'); i = src.index('c = g.custom("""', i) + len('c = g.custom("""'); code = src[i:src.index('""", [("WP"', i)]
    for k, v in (("shading_model", E.MaterialShadingModel.MSM_UNLIT), ("blend_mode", E.BlendMode.BLEND_ADDITIVE), ("two_sided", True), ("is_sky", False)):
        g.m.set_editor_property(k, v)
    g.m.set_editor_property("use_translucency_vertex_fog", False)
    tf = g.node(E.MaterialExpressionTransformPosition) if False else None
    c = g.custom(code.replace("return o * 1.1 + 0.0004;", "float ha = acos(clamp(dot(d, normalize(SunD.xyz)), -1, 1)); float3 hb = float3(0.16, 0.30, 0.52) * exp(-ha * ha / 0.018) * 0.85 + float3(0.12, 0.20, 0.32) * exp(-ha / 0.22) * 0.55; return o * 1.1 * Gain * smoothstep(-0.01, 0.05, d.z) + hb * Halo * smoothstep(-0.06, 0.02, d.z);"), [("WP", g.node(E.MaterialExpressionWorldPosition)), ("Cam", g.node(E.MaterialExpressionCameraPositionWS)), ("Gain", g.sc("Gain", 0)), ("Halo", g.sc("Halo", 0)), ("SunD", g.vec("SunD", (1, 0, 0, 0)))], F3)
    g.done([(c, MP.MP_EMISSIVE_COLOR)])
p = f"{F}/Mat/MI_MARS_ice"
ice = EAL.load_asset(p) if EAL.does_asset_exist(p) else tools.create_asset("MI_MARS_ice", f"{F}/Mat", E.MaterialInstanceConstant, E.MaterialInstanceConstantFactoryNew())
MEL.set_material_instance_parent(ice, rock); MEL.set_material_instance_scalar_parameter_value(ice, "Icy", 1.0); EAL.save_loaded_asset(ice)
p = f"{F}/Mat/MI_MARS_earth"
earth = EAL.load_asset(p) if EAL.does_asset_exist(p) else tools.create_asset("MI_MARS_earth", f"{F}/Mat", E.MaterialInstanceConstant, E.MaterialInstanceConstantFactoryNew())
MEL.set_material_instance_parent(earth, rock); MEL.set_material_instance_scalar_parameter_value(earth, "Soil", 1.0); EAL.save_loaded_asset(earth)
E.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
for p in sorted(sum([glob.glob(os.path.join(ROOT, "Art", "Mars", "mesh", "SM_MARS_%s*.fbx" % k)) for k in ("basalt", "vent", "slab", "ledge", "ice", "pebble", "clod")], [])):
    n = os.path.splitext(os.path.basename(p))[0]
    if not fresh(p, f"{F}/Mesh/{n}"):
        t = E.AssetImportTask()
        t.filename, t.destination_path, t.destination_name, t.automated, t.replace_existing, t.save = p, F + "/Mesh", n, True, True, False
        o = E.FbxImportUI()
        for k, v in (("import_mesh", True), ("import_materials", False), ("import_textures", False), ("import_as_skeletal", False), ("mesh_type_to_import", E.FBXImportType.FBXIT_STATIC_MESH)):
            o.set_editor_property(k, v)
        sd = o.get_editor_property("static_mesh_import_data")
        for k, v in (("combine_meshes", True), ("auto_generate_collision", False), ("vertex_color_import_option", E.VertexColorImportOption.REPLACE), ("build_nanite", True)):
            sd.set_editor_property(k, v)
        t.options = o
        tools.import_asset_tasks([t])
    sm = EAL.load_asset(f"{F}/Mesh/{n}")
    ns = sm.get_editor_property("nanite_settings")
    ns.set_editor_property("enabled", True); sm.set_editor_property("nanite_settings", ns)
    bs = sm.get_editor_property("body_setup")
    if bs:
        bs.set_editor_property("collision_trace_flag", E.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
    sm.set_material(0, ice if "_ice" in n else earth if "clod" in n else rock)
    EAL.save_loaded_asset(sm)
    print("ROCK", n, sm.get_num_triangles(0))
E.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 1")
print("LAND IMPORT OK")
