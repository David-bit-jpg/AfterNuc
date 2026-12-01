# Materials and meshes of the globe (press M). Run with the editor closed: UnrealEditor-Cmd ... -run=pythonscript -script=Tools/mars_import.py
import glob
import os

import unreal as E

EAL, MEL = E.EditorAssetLibrary, E.MaterialEditingLibrary
tools = E.AssetToolsHelpers.get_asset_tools()
ROOT = E.Paths.convert_relative_path_to_full(E.Paths.project_dir())
F = "/Game/Mars"
MP, F1, F3 = E.MaterialProperty, E.CustomMaterialOutputType.CMOT_FLOAT1, E.CustomMaterialOutputType.CMOT_FLOAT3
ST = E.MaterialSamplerType
GT = "/Game/Earth/Tex/T_ES_ground_"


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

    def tex(self, n, path, ty):
        return self.node(E.MaterialExpressionTextureObjectParameter, parameter_name=n, texture=EAL.load_asset(path), sampler_type=ty)

    def custom(self, code, ins, out):
        c = MEL.create_material_expression(self.m, E.MaterialExpressionCustom, -500, self.y)
        c.set_editor_property("output_type", out)
        c.set_editor_property("code", code)
        li = []
        for n, _ in ins:
            ci = E.CustomInput(); ci.set_editor_property("input_name", n); li.append(ci)
        c.set_editor_property("inputs", li)
        for n, e in ins:
            MEL.connect_material_expressions(e, "", c, n)
        return c

    def done(self, pairs):
        for e, p in pairs:
            MEL.connect_material_property(e, "", p)
        MEL.recompile_material(self.m)
        EAL.save_loaded_asset(self.m)


COMMON = """
float3 Pn = WP - Centre.xyz; float Rr = length(Pn); float3 U = Pn / Rr;
"""
g = G("M_MARS_Map_v7")
if g.new:
    g.m.set_editor_property("tangent_space_normal", False)
    wp = g.node(E.MaterialExpressionWorldPosition)
    wp0 = g.node(E.MaterialExpressionWorldPosition, world_position_shader_offset=E.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)
    uv, cam = g.node(E.MaterialExpressionTextureCoordinate), g.node(E.MaterialExpressionCameraPositionWS)
    cen, ex, alt = g.vec("Centre", (0, 0, 0, 0)), g.sc("Exag", 1), g.sc("AltKm", 5000)
    MASK, NORM = ST.SAMPLERTYPE_MASKS, ST.SAMPLERTYPE_NORMAL
    col = g.tex("Col", GT + "rock_base", ST.SAMPLERTYPE_COLOR)
    nrm = g.tex("Nrm", GT + "rock_height", MASK)
    prov, own = g.tex("Prov", GT + "rock_height", MASK), g.tex("OwnT", GT + "rock_height", MASK)
    rb, rn, sb, sn = g.tex("RB", GT + "rock_base", ST.SAMPLERTYPE_COLOR), g.tex("RN", GT + "rock_normal", NORM), g.tex("SB", GT + "sand_base", ST.SAMPLERTYPE_COLOR), g.tex("SN", GT + "sand_normal", NORM)
    bb, bn = g.tex("BB", GT + "broken_base", ST.SAMPLERTYPE_COLOR), g.tex("BN", GT + "broken_normal", NORM)
    wpo = g.custom(COMMON + "return U * (Rr - 338950.0) * (Exag - 1.0);", [("WP", wp0), ("Centre", cen), ("Exag", ex)], F3)
    # Grain at whatever size one is looking from: two octaves of the same stuff, one fading into the next, so that rock is always rock.
    GRAIN = """
float ds = max(length(WP - Cam), 10.0); float lv = log2(ds / 1400.0); float fl = floor(lv), ft = lv - fl; ft = smoothstep(0.25, 0.75, ft);
float s0 = exp2(-fl) / 190.0, s1 = s0 * 0.5;
float3 an = pow(abs(Nw), 4); an /= an.x + an.y + an.z;
#define T3(T, s) (T.Sample(T##Sampler, Pn.yz * s).rgb * an.x + T.Sample(T##Sampler, Pn.xz * s).rgb * an.y + T.Sample(T##Sampler, Pn.xy * s).rgb * an.z)
#define D3(T, s) (float3(0, T.Sample(T##Sampler, Pn.yz * s).xy * 2 - 1) * an.x + float3(T.Sample(T##Sampler, Pn.xz * s).xy * 2 - 1, 0).xzy * an.y + float3(T.Sample(T##Sampler, Pn.xy * s).xy * 2 - 1, 0) * an.z)
"""
    BASE = COMMON + """
float4 nt = Nrm.Sample(NrmSampler, UV); float3 Nb = normalize(nt.xyz * 2 - 1);
float nu = dot(Nb, U); float3 Nw = normalize((Nb - U * nu) * Exag + U * max(nu, 0.05));
float slope = 1 - saturate(dot(Nb, U)); float4 ct = Col.Sample(ColSampler, UV);
float ice = ct.a, dark = nt.a; float rock = smoothstep(0.02, 0.16, slope) ; float steep = 1 - saturate(dot(Nw, U));
rock = saturate(max(rock, smoothstep(0.10, 0.40, steep) * 0.8)) * (1 - ice);
float sandy = saturate(1 - rock - ice * 0.8);
"""
    ins = [("WP", wp), ("Cam", cam), ("UV", uv), ("Centre", cen), ("Exag", ex), ("Col", col), ("Nrm", nrm), ("RB", rb), ("RN", rn), ("SB", sb), ("SN", sn), ("BB", bb), ("BN", bn)]
    nn = g.custom(BASE + GRAIN + """
float3 a = lerp(D3(RN, s0), D3(RN, s1), ft) * rock * 1.15 + lerp(D3(SN, s0), D3(SN, s1), ft) * sandy * 0.85 + lerp(D3(BN, s0), D3(BN, s1), ft) * (dark * 0.35 * sandy + ice * 0.30);
a -= U * dot(a, U);
return normalize(Nw + a * 0.55);""", ins, F3)
    OVER = """
float sdec = asin(sin(0.43965) * sin(Ls)); float srf = (1 + 0.0934 * cos(Ls - 4.3808)) / (1 - 0.00872); srf *= srf;
float slat = asin(clamp(U.z, -1, 1)); float sh0 = acos(clamp(-tan(clamp(slat, -1.55, 1.55)) * tan(sdec), -1, 1));
float sq = 187.5 * srf * (sh0 * sin(slat) * sin(sdec) + cos(slat) * cos(sdec) * sin(sh0));
float TK = max(148.0, pow(0.75 * (sq * 0.75 + 0.25 * (30 + 110 * cos(slat))) / 5.39e-8, 0.25));
float fno = sin(U.x * 41 + 3 * sin(U.y * 37)) * sin(U.y * 33 + 2.3 * sin(U.z * 29)) + 0.5 * sin(U.x * 127 + 2 * sin(U.y * 113)) * sin(U.z * 119 + U.y * 97);
float FROST = 1 - smoothstep(149.5, 154.0, TK + fno * 1.4);
float da = abs(fmod(Ls - 4.4506 + 9.42478, 6.2831853) - 3.14159265); float DUST = 1 - smoothstep(0.436, 1.483, da);
float3 dp = U * 5.0 + float3(Clock * 0.012, Clock * 0.007, 0); float dn = 0, dw = 0.5; for (int di = 0; di < 5; di++) { dn += dw * (sin(dp.x + 1.7 * sin(dp.y * 1.3 + dp.z)) * sin(dp.y * 1.1 + 1.6 * sin(dp.z * 0.9 + dp.x))); dp = dp.yzx * 2.03 + 1.7; dw *= 0.55; }
float STORM = DUST * smoothstep(0.02, 0.45, dn + 0.25 * cos((slat + 0.5) * 2.2) - 0.16) * smoothstep(1.25, 0.9, abs(slat));

float lo = atan2(-U.y, U.x), la = asin(clamp(U.z, -1, 1)); float2 q = float2(lo / 6.2831853 + 0.5, 0.5 - la / 3.14159265);
// between the squares of the map a border runs smooth, and wanders a little
float2 wb = float2(sin(q.y * 9000 + sin(q.x * 7000) * 1.7), sin(q.x * 9400 + sin(q.y * 8100) * 1.9)) * 0.22 + float2(sin(q.y * 31000 + 1.3 * sin(q.x * 27000)), sin(q.x * 33000 + 1.1 * sin(q.y * 29000))) * 0.09;
float2 pf = q * float2(8192, 4096) - 0.5 + wb; int2 p0 = int2(floor(pf)); float2 fr = pf - p0; fr = saturate((fr - 0.5) * 1.6 + 0.5);
int ids[4]; float ww[4]; [unroll] for (int kk = 0; kk < 4; kk++) { int2 o = int2(kk & 1, kk >> 1); int2 pc = p0 + o; pc.x = (pc.x + 8192) % 8192; float4 pr = Prov.Load(int3(pc, 0)); ids[kk] = int(pr.r * 255.0 + 0.5) + 256 * int(pr.g * 255.0 + 0.5); ww[kk] = (o.x ? fr.x : 1 - fr.x) * (o.y ? fr.y : 1 - fr.y); }
int id = ids[0]; float bw = -1; [unroll] for (int ia = 0; ia < 4; ia++) { float tw = 0; [unroll] for (int ib = 0; ib < 4; ib++) tw += ids[ib] == ids[ia] ? ww[ib] : 0; if (tw > bw) { bw = tw; id = ids[ia]; } }
float4 e = Prov.SampleLevel(ProvSampler, q, 0); float4 ow = OwnT.Load(int3(min(id, 1023), 0, 0)), sh = OwnT.Load(int3(min(id, 1023), 1, 0));
float edge = e.b * 255.0, oedge = e.a * 255.0;      // how far from the block's border and from the owner's, in steps of the map
float px1 = max(fwidth(edge), 0.35);
"""
    INO = [("Prov", prov), ("OwnT", own), ("Hover", g.sc("Hover", -1)), ("Sel", g.sc("Sel", -1)), ("HoverA", g.sc("HoverA", 0)), ("Tint", g.sc("Tint", 0)), ("Mode", g.sc("Mode", 0)), ("Edge", g.sc("Edge", 1)), ("Clock", g.sc("Clock", 0)), ("AltKm", alt), ("Ls", g.sc("Ls", 3.5))]
    c = g.custom(BASE + GRAIN + OVER + """
float3 base = ct.rgb; base = base * base * 0.35 + base * 0.62;
float lum = dot(base, float3(0.35, 0.5, 0.15));
#define LUM(x) dot(x, 0.3333)
float rk = LUM(lerp(T3(RB, s0), T3(RB, s1), ft)) / 0.0121, sd = LUM(lerp(T3(SB, s0), T3(SB, s1), ft)) / 0.0327, bk = LUM(lerp(T3(BB, s0), T3(BB, s1), ft)) / 0.0024;
rk = clamp(sqrt(rk), 0.4, 2.0); sd = clamp(sqrt(sd), 0.5, 1.7); bk = clamp(sqrt(bk), 0.4, 2.0);
float grain = rk * rock + lerp(sd, bk, dark * 0.5) * sandy + (0.9 + 0.1 * bk) * ice * 0.8;
float3 k = base * lerp(1.0, grain, 0.8);
k = lerp(k, lerp(k, lum * float3(1.25, 0.80, 0.55), 0.6) * 1.5, rock * 0.85);                   // bare rock is darker and less red than the dust
k = lerp(k, lum * float3(0.86, 0.80, 0.76), dark * 0.45 * (1 - ice));     // the dark sands are basalt
k = lerp(k, float3(0.60, 0.59, 0.58) * (0.6 + 0.4 * grain), ice * 0.92);
k = lerp(k, float3(0.62, 0.63, 0.66) * (0.7 + 0.3 * grain), FROST * 0.85 * (Mode > 1.5 && Mode < 2.5 ? 0 : 1));
k *= 1.12;
// whose land it is: strongest along its edge, thinner inside, the land showing through
float3 ob = ow.rgb * ow.rgb; ob = lerp(dot(ob, float3(0.3, 0.6, 0.1)).xxx * float3(1.15, 0.95, 0.75), ob, Mode < 0.5 ? 0.52 : 0.85);
float3 oc = ob;
float in_ = Tint * (0.34 + 0.95 * exp(-oedge * 0.050));
if (Mode < 1.5) k = lerp(k, oc * (0.30 + 1.5 * lum), saturate(in_));
if (Mode > 2.5 && Mode < 3.5) { float t = saturate((TK - 145) / 110) * 4; float3 R0 = float3(0.20, 0.10, 0.40), R1 = float3(0.08, 0.22, 0.52), R2 = float3(0.10, 0.42, 0.42), R3 = float3(0.75, 0.46, 0.12), R4 = float3(0.62, 0.10, 0.04);
 float3 hc = t < 1 ? lerp(R0, R1, t) : t < 2 ? lerp(R1, R2, t - 1) : t < 3 ? lerp(R2, R3, t - 2) : lerp(R3, R4, t - 3); k = lerp(k, hc * (0.45 + 1.7 * lum), 0.62 * (1 - 0.8 * FROST)); }
// a gang's streets: hatched over whoever owns the land
if (Mode > 0.5 && Mode < 1.5) { float4 gg = OwnT.Load(int3(min(id, 1023), 2, 0)); float sn = exp2(floor(log2(max(9000.0 / AltKm, 0.6)))) * 64; float x = frac((q.x * 2 + q.y) * sn); float fw = 0.04; float l = smoothstep(0.5 - fw, 0.5, abs(x - 0.5) * 2) ; k = lerp(k, gg.rgb * gg.rgb * (0.35 + 1.4 * lum), gg.a * l * 0.5); }
// depth: the land itself dim, coloured by how deep its city lives
if (Mode > 1.5 && Mode < 2.5) k = lerp(k * 0.16, sh.rgb * sh.rgb * (0.10 + 0.7 * lum), 0.75);
// dust in the air lies over everything
k = lerp(k, float3(0.50, 0.27, 0.13), STORM * 0.50 * (Mode > 1.5 && Mode < 2.5 ? 0 : 1));
// borders: a thin dark seam between blocks, a heavier one between owners
float b1 = (1 - smoothstep(px1 * 0.6, px1 * 1.7 + 0.5, edge)) * Edge * 0.50, b2 = (1 - smoothstep(px1 * 1.1, px1 * 2.6 + 0.9, oedge)) * Edge * 0.85;
k *= 1 - max(b1, b2);
return saturate(k);""", ins + INO, F3)
    em = g.custom(BASE + OVER + """
float hv = (abs(id - Hover) < 0.5) ? HoverA : 0, sl = (abs(id - Sel) < 0.5) ? 1 : 0;
float3 base = Col.Sample(ColSampler, UV).rgb; float rim = exp(-edge * 0.22), soft = exp(-edge * 0.05);
float3 warm = float3(1.0, 0.72, 0.38);
float nr = lerp(0.12, 1.0, smoothstep(60.0, 2200.0, AltKm)); float3 o = hv * nr * (base * 0.10 + warm * (0.006 + 0.022 * soft + 0.16 * rim));
o += base * float3(0.030, 0.028, 0.030) * (0.35 + 0.65 * saturate(dot(Nb, U)));      // what starlight and dust throw into the shadows
o += sl * nr * (base * 0.02 + warm * (0.002 + 0.016 * soft + 0.26 * rim * (0.75 + 0.25 * sin(Clock * 2.4))));
float3 oc = ow.rgb * ow.rgb; o += oc * exp(-oedge * 0.10) * Tint * 0.10;   // owners' borders give a little light inward
// the air along the line of sight: thin, dusty, and thickest at the limb
float3 vd = normalize(Cam - WP); float mu = saturate(dot(vd, U)); float sunl = saturate(dot(U, SunD.xyz) * 1.4 + 0.15);
o += float3(0.36, 0.20, 0.115) * pow(1 - mu, 4.0) * sunl * 0.55 * smoothstep(60.0, 1500.0, AltKm);
return o;""", [("WP", wp), ("Cam", cam), ("UV", uv), ("Centre", cen), ("Exag", ex), ("Col", col), ("Nrm", nrm), ("SunD", g.vec("SunD", (1, 0, 0, 0)))] + INO, F3)
    ro = g.custom(BASE + "return lerp(lerp(0.94, 0.80, rock), 0.42, ice);", ins, F1)
    sp = g.custom(BASE + "return lerp(lerp(0.18, 0.34, rock), 0.5, ice);", ins, F1)
    g.done([(c, MP.MP_BASE_COLOR), (nn, MP.MP_NORMAL), (wpo, MP.MP_WORLD_POSITION_OFFSET), (em, MP.MP_EMISSIVE_COLOR), (ro, MP.MP_ROUGHNESS), (sp, MP.MP_SPECULAR)])
g = G("M_MARS_Air_v1")      # the thin shell of air: a line of dusty light along the limb, blue where the sun goes down
if g.new:
    for k, v in (("shading_model", E.MaterialShadingModel.MSM_UNLIT), ("blend_mode", E.BlendMode.BLEND_ADDITIVE), ("two_sided", True)):
        g.m.set_editor_property(k, v)
    c = g.custom("""
float3 ro = Cam - Centre.xyz, rd = normalize(WP - Cam); float b = dot(ro, rd); float3 pm = ro - rd * b; float h = length(pm);
float Rg = 338950.0, Ra = 350813.0; if (b > 0 && length(ro) > Ra) return 0;
if (h < Rg * 0.9995 ) return 0;          // the ground has its own haze
float a = (h - Rg) / (Ra - Rg); float d = exp(-max(a, 0) * 7.5) - exp(-7.5);
float3 n = pm / h; float s = dot(n, SunD.xyz); float day = smoothstep(-0.22, 0.30, s); float tw = exp(-pow((s + 0.02) / 0.16, 2));
float fw = pow(saturate(dot(rd, SunD.xyz)), 6.0);
float3 o = float3(0.78, 0.44, 0.26) * day * 0.85 + float3(0.16, 0.34, 0.62) * tw * (0.35 + 2.2 * fw);
return o * max(d, 0) * 0.85;""", [("WP", g.node(E.MaterialExpressionWorldPosition)), ("Cam", g.node(E.MaterialExpressionCameraPositionWS)), ("Centre", g.vec("Centre", (0, 0, 0, 0))), ("SunD", g.vec("SunD", (1, 0, 0, 0)))], F3)
    g.done([(c, MP.MP_EMISSIVE_COLOR)])
g = G("M_MARS_Stars_v1")
if g.new:
    for k, v in (("shading_model", E.MaterialShadingModel.MSM_UNLIT), ("two_sided", True)):
        g.m.set_editor_property(k, v)
    c = g.custom("""
struct S { float3 h3(float3 p) { p = frac(p * float3(0.1031, 0.1030, 0.0973)); p += dot(p, p.yxz + 33.33); return frac((p.xxy + p.yxx) * p.zyx); }
 float n(float3 x) { float3 i = floor(x), f = frac(x); f = f * f * (3 - 2 * f); float v = 0; for (int k = 0; k < 8; k++) { float3 o = float3(k & 1, (k >> 1) & 1, k >> 2); float3 w = lerp(1 - f, f, o); v += h3(i + o).x * w.x * w.y * w.z; } return v; }
 float f(float3 p) { float s = 0, a = 0.5; for (int k = 0; k < 5; k++) { s += a * n(p); p = p * 2.07 + 3.1; a *= 0.5; } return s; }
 float3 st(float3 d, float k, float lim, float sz) { float3 p = d * k, c = floor(p); float3 o = 0; for (int i = 0; i < 27; i++) { float3 q = c + float3(i % 3, (i / 3) % 3, i / 9) - 1; float3 r = h3(q); if (r.x > lim) continue; float3 s = normalize(q + 0.15 + 0.7 * h3(q + 7.7)); float a = length(d - s) * k; float m = pow(frac(r.x * 91.7), 5.0); float3 tc = lerp(float3(1.0, 0.72, 0.5), float3(0.62, 0.76, 1.0), r.y); tc = lerp(1, tc, 0.75); o += tc * (0.10 + 2.6 * m) * (exp(-a * a / (sz * sz * (0.4 + m))) + 0.02 * m * exp(-a / (sz * 2.6))); } return o; } };
S s; float3 d = normalize(WP - Cam);
float3 o = s.st(d, 60, 0.16, 0.050) * 1.3 + s.st(d, 150, 0.12, 0.085) * 0.45 + s.st(d, 330, 0.11, 0.15) * 0.16;
float3 gp = normalize(float3(0.46, -0.48, 0.75)); float gl = dot(d, gp); float band = exp(-gl * gl / 0.030), core = exp(-pow(length(d - normalize(float3(0.75, 0.66, -0.04))) / 0.55, 2));
float cl = s.f(d * 5.0 + 2.0), du = s.f(d * 9.0 + 11.0), fi = s.f(d * 34.0);
float dust = smoothstep(0.42, 0.66, du * 0.75 + fi * 0.25) * exp(-gl * gl / 0.010);
float3 mw = (float3(0.20, 0.22, 0.28) * (0.35 + cl) + float3(0.36, 0.27, 0.17) * core * 1.5) * band * (0.55 + 0.9 * fi) * (1 - 0.85 * dust);
o += mw * 0.10 + s.st(d, 480, 0.30 * band, 0.20) * 0.10 * (1 - dust);
o += float3(0.10, 0.035, 0.05) * pow(saturate(s.f(d * 3.2 + 9.0) * 1.7 - 0.75), 2.0) * band * 0.25;
return o * 1.1 + 0.0004;""", [("WP", g.node(E.MaterialExpressionWorldPosition)), ("Cam", g.node(E.MaterialExpressionCameraPositionWS))], F3)
    g.done([(c, MP.MP_EMISSIVE_COLOR)])
g = G("M_MARS_Line_v1")      # roads, soil currents, depths: the same width to the eye from any height; A of the vertex: 1 a road, 0 a current
if g.new:
    for k, v in (("shading_model", E.MaterialShadingModel.MSM_UNLIT), ("blend_mode", E.BlendMode.BLEND_TRANSLUCENT), ("two_sided", True), ("disable_depth_test", True)):
        g.m.set_editor_property(k, v)
    wp, cam, vn, uv = g.node(E.MaterialExpressionWorldPosition), g.node(E.MaterialExpressionCameraPositionWS), g.node(E.MaterialExpressionVertexNormalWS), g.node(E.MaterialExpressionTextureCoordinate)
    wp0 = g.node(E.MaterialExpressionWorldPosition, world_position_shader_offset=E.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)
    vc = g.node(E.MaterialExpressionVertexColor)
    w = g.custom("float3 d = normalize(WP - Cam); float3 s = normalize(cross(VN, d)); return s * length(WP - Cam) * lerp(0.0026, 0.00125, VC_A);", [("WP", wp0), ("Cam", cam), ("VN", vn), ("VC_A", g.sc("Pad", 1))], F3)
    MEL.connect_material_expressions(vc, "A", w, "VC_A")
    c = g.custom("float x = abs(UV.x - 0.5) * 2; float t = frac(UV.y / 110.0 - T * 0.35); float d = smoothstep(0.0, 0.5, t) * (1 - smoothstep(0.86, 1.0, t)); return VC * lerp(0.35 + 1.5 * d * d * exp(-x * x * 3), 1.0, A);", [("UV", uv), ("T", g.node(E.MaterialExpressionTime)), ("VC", vc), ("A", vc)], F3)
    MEL.connect_material_expressions(vc, "A", c, "A")
    o = g.custom("float x = abs(UV.x - 0.5) * 2; float t = frac(UV.y / 110.0 - T * 0.35); float d = smoothstep(0.0, 0.5, t) * (1 - smoothstep(0.86, 1.0, t)); float3 u = normalize(WP - float3(0, 0, 3000000)); float see = smoothstep(0.02, 0.22, dot(normalize(Cam - WP), u)); return see * lerp(exp(-x * x * 7) * (0.15 + 0.85 * d), smoothstep(1.0, 0.55, x) * A, step(0.5, A));", [("UV", uv), ("T", g.node(E.MaterialExpressionTime)), ("WP", wp), ("Cam", cam), ("A", vc)], F1)
    MEL.connect_material_expressions(vc, "A", o, "A")
    g.done([(c, MP.MP_EMISSIVE_COLOR), (o, MP.MP_OPACITY), (w, MP.MP_WORLD_POSITION_OFFSET)])
g = G("M_MARS_Metal_v1")     # iron and brass of the marks
if g.new:
    g.m.set_editor_property("used_with_instanced_static_meshes", True)
    lp = g.node(E.MaterialExpressionLocalPosition)
    t = g.tex("Gr", GT + "sand_height", ST.SAMPLERTYPE_MASKS)
    k = g.custom("float a = Gr.Sample(GrSampler, LP.xy * 0.013 + LP.z * 0.017).r; return C * (0.55 + 0.8 * a);", [("LP", lp), ("Gr", t), ("C", g.vec("Color", (0.5, 0.32, 0.12, 1)))], F3)
    r = g.custom("float a = Gr.Sample(GrSampler, LP.yz * 0.02 + LP.x * 0.011).r; return saturate(R + (a - 0.5) * 0.35);", [("LP", lp), ("Gr", t), ("R", g.sc("Rough", 0.38))], F1)
    g.done([(k, MP.MP_BASE_COLOR), (r, MP.MP_ROUGHNESS), (g.sc("Metal", 1), MP.MP_METALLIC), (g.vec("Glow", (0, 0, 0, 1)), MP.MP_EMISSIVE_COLOR)])
metal = g.m
g = G("M_MARS_Moon_v1")
if g.new:
    g.m.set_editor_property("tangent_space_normal", False)
    lp, vn = g.node(E.MaterialExpressionLocalPosition), g.node(E.MaterialExpressionVertexNormalWS)
    b, n = g.tex("B", GT + "broken_base", ST.SAMPLERTYPE_COLOR), g.tex("NT", GT + "broken_normal", ST.SAMPLERTYPE_NORMAL)
    tri = "float3 an = pow(abs(VN), 4); an /= an.x + an.y + an.z; float s = 0.0011; "
    k = g.custom(tri + "float3 c = B.Sample(BSampler, LP.yz * s).rgb * an.x + B.Sample(BSampler, LP.xz * s).rgb * an.y + B.Sample(BSampler, LP.xy * s).rgb * an.z; return dot(c, 0.333) * float3(1.0, 0.9, 0.82) * 1.1;", [("LP", lp), ("VN", vn), ("B", b)], F3)
    q = g.custom(tri + "float3 c = float3(0, NT.Sample(NTSampler, LP.yz * s).xy * 2 - 1) * an.x + float3(NT.Sample(NTSampler, LP.xz * s).xy * 2 - 1, 0).xzy * an.y + float3(NT.Sample(NTSampler, LP.xy * s).xy * 2 - 1, 0) * an.z; return normalize(VN + c * 0.6);", [("LP", lp), ("VN", vn), ("NT", n)], F3)
    g.done([(k, MP.MP_BASE_COLOR), (q, MP.MP_NORMAL), (g.node(E.MaterialExpressionConstant, r=0.95), MP.MP_ROUGHNESS)])
moon = g.m


def mi(name, col, rough, met, glow):
    p = f"{F}/Mat/{name}"
    a = EAL.load_asset(p) if EAL.does_asset_exist(p) else tools.create_asset(name, f"{F}/Mat", E.MaterialInstanceConstant, E.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(a, metal)
    MEL.set_material_instance_vector_parameter_value(a, "Color", E.LinearColor(*col, 1))
    MEL.set_material_instance_vector_parameter_value(a, "Glow", E.LinearColor(*glow, 1))
    MEL.set_material_instance_scalar_parameter_value(a, "Rough", rough)
    MEL.set_material_instance_scalar_parameter_value(a, "Metal", met)
    EAL.save_loaded_asset(a)
    return a


MAT = dict(brass=mi("MI_MARS_brass", (0.62, 0.38, 0.14), 0.36, 1, (0, 0, 0)), iron=mi("MI_MARS_iron", (0.06, 0.055, 0.05), 0.55, 1, (0, 0, 0)), lamp=mi("MI_MARS_lamp", (0.9, 0.6, 0.3), 0.3, 0, (5.0, 2.3, 0.7)), bone=mi("MI_MARS_bone", (0.50, 0.42, 0.30), 0.55, 0, (0, 0, 0)), moon=moon, ball=EAL.load_asset(f"{F}/Mat/M_MARS_Stars_v1"))
E.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
for p in sorted(glob.glob(os.path.join(ROOT, "Art", "Mars", "mesh", "SM_MARS_*.fbx"))):
    n = os.path.splitext(os.path.basename(p))[0]
    if any(q in n for q in ("_site_", "_far_", "_globe")):
        continue
    u = os.path.join(ROOT, "Content", "Mars", "Mesh", n + ".uasset")
    if not (os.path.exists(u) and os.path.getmtime(u) >= os.path.getmtime(p)):
        t = E.AssetImportTask()
        t.filename, t.destination_path, t.destination_name = p, F + "/Mesh", n
        t.automated, t.replace_existing, t.save = True, True, False
        o = E.FbxImportUI()
        for k, v in (("import_mesh", True), ("import_materials", False), ("import_textures", False), ("import_as_skeletal", False), ("mesh_type_to_import", E.FBXImportType.FBXIT_STATIC_MESH)):
            o.set_editor_property(k, v)
        sd = o.get_editor_property("static_mesh_import_data")
        sd.set_editor_property("combine_meshes", True)
        sd.set_editor_property("auto_generate_collision", False)
        t.options = o
        tools.import_asset_tasks([t])
    sm = EAL.load_asset(f"{F}/Mesh/{n}")
    for i, s in enumerate(sm.get_editor_property("static_materials")):
        k = str(s.get_editor_property("material_slot_name")).split(".")[0]
        if k in MAT:
            sm.set_material(i, MAT[k])
        else:
            print("no material", n, k)
    EAL.save_loaded_asset(sm)
    b = sm.get_bounding_box()
    print("MESH", n, sm.get_num_triangles(0), b.max)
E.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 1")
print("MARS IMPORT OK")
