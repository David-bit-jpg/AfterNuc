# M_Sprite: draws a baked sprite onto proxy geometry by screen projection (pixel-exact, real per-pixel depth).
# M_SpritePost: replaces the tonemapper so sprite colours reach the screen untouched; Tint/Brightness for day-night.
import unreal

MEL = unreal.MaterialEditingLibrary
EAL = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
F = "/Game/Sprites/Mat"


def mat(name):
    p = f"{F}/{name}"
    if EAL.does_asset_exist(p):
        m = EAL.load_asset(p)
        MEL.delete_all_material_expressions(m)
        return m
    return tools.create_asset(name, F, unreal.Material, unreal.MaterialFactoryNew())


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


def build_sprite_material(NAME, TRANS):
    """M_Sprite (masked, dithered fades) or M_SpriteTrans (translucent: opacity = real alpha, no dither)."""
    global m, WHITE, BLACK
    m = mat(NAME)
    m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT if TRANS else unreal.BlendMode.BLEND_MASKED)
    m.set_editor_property("used_with_instanced_static_meshes", True)
    m.set_editor_property("two_sided", not TRANS)   # translucent: front faces only, so each pixel blends once
    WHITE = EAL.load_asset("/Engine/EngineResources/WhiteSquareTexture")
    BLACK = EAL.load_asset("/Engine/EngineResources/Black")
    tex = expr(m, unreal.MaterialExpressionTextureObjectParameter, -1400, -300, parameter_name="SpriteTex", texture=WHITE)
    w = expr(m, unreal.MaterialExpressionScalarParameter, -1400, -100, parameter_name="SpriteW", default_value=64.0)
    h = expr(m, unreal.MaterialExpressionScalarParameter, -1400, -20, parameter_name="SpriteH", default_value=64.0)
    cd0 = expr(m, unreal.MaterialExpressionPerInstanceCustomData, -1400, 60, data_index=0)
    cd1 = expr(m, unreal.MaterialExpressionPerInstanceCustomData, -1400, 140, data_index=1)
    pu = expr(m, unreal.MaterialExpressionScalarParameter, -1400, 220, parameter_name="OriginU", default_value=0.0)
    pv = expr(m, unreal.MaterialExpressionScalarParameter, -1400, 300, parameter_name="OriginV", default_value=0.0)
    usep = expr(m, unreal.MaterialExpressionScalarParameter, -1400, 380, parameter_name="UseParams", default_value=0.0)
    wp = expr(m, unreal.MaterialExpressionWorldPosition, -1400, 460)


    def cdata(idx, default, x, y):
        """Per-instance custom data with a default for non-instanced meshes (the player sprite)."""
        c = expr(m, unreal.MaterialExpressionPerInstanceCustomData, x, y, data_index=idx)
        k = expr(m, unreal.MaterialExpressionConstant, x - 200, y, r=default)
        MEL.connect_material_expressions(k, "", c, "DefaultValue")
        return c


    cd2 = cdata(2, 1.0, -1400, 540)   # brightness
    cd3 = cdata(3, 0.0, -1400, 620)   # uses vision mask (world sprites 1, roofs 0, player 0)
    cd4 = cdata(4, 1.0, -1400, 700)   # opacity (dither dissolve)
    cd5, cd6, cd7, cd8 = (cdata(i, 0.0, -1700, 540 + (i - 5) * 80) for i in (5, 6, 7, 8))   # vision sample points A, B (cm)
    cd9 = cdata(9, 0.0, -1700, 860)   # 1 = shade the whole sprite from points A/B (walls, furniture)
    cd10 = cdata(10, 0.0, -1700, 940)   # outline mode (cut walls): edge texels ignore opacity and turn pale
    vis = expr(m, unreal.MaterialExpressionTextureObjectParameter, -1400, 800, parameter_name="VisTex", texture=WHITE)
    seen = expr(m, unreal.MaterialExpressionTextureObjectParameter, -1400, 880, parameter_name="SeenTex", texture=WHITE)
    inn = expr(m, unreal.MaterialExpressionTextureObjectParameter, -1400, 960, parameter_name="IntTex", texture=BLACK)
    sp = {n: expr(m, unreal.MaterialExpressionScalarParameter, -1400, 1040 + i * 70, parameter_name=n, default_value=d)
          for i, (n, d) in enumerate([("MapMinX", 0.0), ("MapMinY", 0.0), ("MapSizeX", 10000.0), ("MapSizeY", 10000.0), ("OutDim", 0.7), ("MemDim", 0.6), ("HidDim", 0.4), ("VisOn", 0.0), ("OffU", 0.0), ("OffV", 0.0), ("CurBld", 0.0)])}
    samp = custom(m, -800, 200, """
    const float CM = 1.10485435;                       // cm per pixel (128 px per 1 m cell diagonal)
    const float3 R = float3(-0.70710678, 0.70710678, 0.0);
    const float3 U = float3(0.35355339, 0.35355339, 0.86602540);
    float u0 = lerp(CU, PU, UseP) + OffU, v0 = lerp(CV, PV, UseP) + OffV;   // OffU/V: layer offset (moving maps)
    float2 uv = float2((dot(P, R) - u0) / (W * CM), (v0 - dot(P, U)) / (H * CM));
    if (uv.x < 0.0 || uv.y < 0.0 || uv.x >= 1.0 || uv.y >= 1.0) return float4(0, 0, 0, 0);
    // Snap to texel centres so neighbouring proxies never sample between texels.
    float2 tc = floor(uv * float2(W, H));
    uv = (tc + 0.5) / float2(W, H);
    float4 c = Texture2DSampleLevel(Tex, TexSampler, uv, 0);
    c.rgb *= Bright;
    // Outline mode (Zomboid "glass" cut walls): texels on the sprite's silhouette edge stay, lightened to a pale line.
    bool edge = false;
    if (Outl > 0.5 && c.a > 0.5)
    {
        const float2 N[4] = { float2(1, 0), float2(-1, 0), float2(0, 1), float2(0, -1) };
        for (int k = 0; k < 4; k++)
        {
            float2 n = tc + N[k];
            if (n.x < 0.0 || n.x >= W) continue;                 // piece ends: no seam between neighbouring wall pieces
            if (n.y < 0.0 || n.y >= H || Texture2DSampleLevel(Tex, TexSampler, (n + 0.5) / float2(W, H), 0).a < 0.5) edge = true;
        }
        if (edge) c.rgb = lerp(c.rgb, float3(0.92, 0.95, 1.0) * Bright, 0.55);
    }
    // Dissolve: ordered 4x4 Bayer dither on sprite texels, so fades stay pixel-crisp.
    if (Op < 0.999 && !edge && TRANS_FLAG < 0.5)
    {
        const float B[16] = { 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 };
        int2 b = int2(fmod(tc, 4.0));
        if (Op <= (B[b.y * 4 + b.x] + 0.5) / 16.0) c.a = 0;
    }
    // Line-of-sight light: outdoors hidden = OutDim, indoors = remembered (MemDim) or black if never seen.
    if (UsesVis > 0.5 && VisOn > 0.5)
    {
        // Walls and furniture are lit as one block (brighter of their two sample points); floors per pixel.
        float2 pts[2] = { lerp(P.xy, float2(AX, AY), UsePts), lerp(P.xy, float2(BX, BY), UsePts) };
        float light = 0.0;
        for (int k = 0; k < 2; k++)
        {
            float2 m = (pts[k] - float2(MinX, MinY)) / float2(SizeX, SizeY);
            float v = saturate(Texture2DSampleLevel(VisT, VisTSampler, m, 0).r);
            float s = saturate(Texture2DSampleLevel(SeenT, SeenTSampler, m, 0).r);
            // Interior mask holds building index + 1 (0 = outdoors). Memory only lights the building the player is in:
            // other houses stay black inside except what is in sight right now (through a window or door).
            float bid = round(Texture2DSampleLevel(IntT, IntTSampler, m, 0).r * 255.0);
            float ins = bid > 0.5 ? 1.0 : 0.0;
            float memK = abs(bid - CurBld) < 0.5 ? 1.0 : 0.0;
            float outL = lerp(OutDim, 1.0, v);
            float inL = lerp(max(HidDim, s * MemDim * memK), 1.0, v);   // indoors: never seen = HidDim, seen before = MemDim
            light = max(light, lerp(outL, inL, ins));
        }
        c.rgb *= light;
    }
    if (TRANS_FLAG > 0.5) c.a *= Op;
    return c;""".replace("TRANS_FLAG", "1.0" if TRANS else "0.0"), ["Tex", "W", "H", "CU", "CV", "PU", "PV", "UseP", "P", "Bright", "UsesVis", "Op", "VisT", "SeenT", "IntT",
                   "MinX", "MinY", "SizeX", "SizeY", "OutDim", "MemDim", "HidDim", "VisOn", "AX", "AY", "BX", "BY", "UsePts", "OffU", "OffV", "Outl", "CurBld"], unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    for pin, node in [("Tex", tex), ("W", w), ("H", h), ("CU", cd0), ("CV", cd1), ("PU", pu), ("PV", pv), ("UseP", usep), ("P", wp),
                      ("Bright", cd2), ("UsesVis", cd3), ("Op", cd4), ("VisT", vis), ("SeenT", seen), ("IntT", inn),
                      ("MinX", sp["MapMinX"]), ("MinY", sp["MapMinY"]), ("SizeX", sp["MapSizeX"]), ("SizeY", sp["MapSizeY"]),
                      ("OutDim", sp["OutDim"]), ("MemDim", sp["MemDim"]), ("HidDim", sp["HidDim"]), ("VisOn", sp["VisOn"]),
                      ("AX", cd5), ("AY", cd6), ("BX", cd7), ("BY", cd8), ("UsePts", cd9), ("OffU", sp["OffU"]), ("OffV", sp["OffV"]), ("Outl", cd10), ("CurBld", sp["CurBld"])]:
        MEL.connect_material_expressions(node, "", samp, pin)
    rgb = expr(m, unreal.MaterialExpressionComponentMask, -500, 0, r=True, g=True, b=True, a=False)
    alpha = expr(m, unreal.MaterialExpressionComponentMask, -500, 150, r=False, g=False, b=False, a=True)
    MEL.connect_material_expressions(samp, "", rgb, "")
    MEL.connect_material_expressions(samp, "", alpha, "")
    tint = expr(m, unreal.MaterialExpressionVectorParameter, -500, -150, parameter_name="Tint", default_value=unreal.LinearColor(1, 1, 1, 1))
    mul = expr(m, unreal.MaterialExpressionMultiply, -300, -50)
    MEL.connect_material_expressions(rgb, "", mul, "A")
    MEL.connect_material_expressions(tint, "", mul, "B")
    MEL.connect_material_property(mul, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.connect_material_property(alpha, "", unreal.MaterialProperty.MP_OPACITY if TRANS else unreal.MaterialProperty.MP_OPACITY_MASK)
    MEL.recompile_material(m)
    EAL.save_loaded_asset(m)


build_sprite_material("M_Sprite", False)
build_sprite_material("M_SpriteTrans", True)

# ---- vision passes (drawn into render targets by UIsoVisionComponent) ---------------------------
def pass_material(name, code, tex_params, scalar_params, vector_params):
    pm = mat(name)
    pm.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    uvn = expr(pm, unreal.MaterialExpressionTextureCoordinate, -900, -100)
    nodes, ins = {"UV": uvn}, ["UV"]
    y = 0
    for n in tex_params:
        nodes[n] = expr(pm, unreal.MaterialExpressionTextureObjectParameter, -900, y, parameter_name=n, texture=BLACK); ins.append(n); y += 80
    for n, d in scalar_params:
        nodes[n] = expr(pm, unreal.MaterialExpressionScalarParameter, -900, y, parameter_name=n, default_value=d); ins.append(n); y += 70
    for n in vector_params:
        vp = expr(pm, unreal.MaterialExpressionVectorParameter, -1100, y, parameter_name=n, default_value=unreal.LinearColor(0, 0, 0, 0))
        mk = expr(pm, unreal.MaterialExpressionComponentMask, -900, y, r=True, g=True, b=False, a=False)
        MEL.connect_material_expressions(vp, "", mk, "")
        nodes[n] = mk; ins.append(n); y += 90
    c = custom(pm, -500, 0, code, ins, unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    for n in ins:
        MEL.connect_material_expressions(nodes[n], "", c, n)
    MEL.connect_material_property(c, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.recompile_material(pm)
    EAL.save_loaded_asset(pm)


# Blur the raw visible area, apply the view cone, and ease toward it over time.
pass_material("M_VisBlend", """
float acc = 0, wsum = 0;
for (int y = -2; y <= 2; y++)
for (int x = -2; x <= 2; x++)
{
    float wgt = exp(-(x * x + y * y) / (2.0 * max(Blur * Blur, 0.01)));
    acc += Texture2DSampleLevel(Raw, RawSampler, UV + float2(x * TexelX, y * TexelY), 0).r * wgt;
    wsum += wgt;
}
float r = acc / wsum;
float2 d = (UV - PlayerUV) / float2(TexelX, TexelY);   // in mask pixels
float dist = length(d);
float cone = 1.0;
if (dist > 0.001)
{
    float cs = dot(d / dist, Facing);
    float inCone = smoothstep(ConeOuter, ConeInner, cs);
    cone = lerp(1.0, inCone, saturate((dist - NearR) / max(NearR, 1.0)));
}
float prev = Texture2DSampleLevel(Prev, PrevSampler, UV, 0).r;
return lerp(prev, r * cone, Alpha);""", ["Raw", "Prev"], [("TexelX", 0.001), ("TexelY", 0.001), ("Blur", 1.5), ("ConeInner", 0.34), ("ConeOuter", -0.34), ("NearR", 12.0), ("Alpha", 1.0)], ["PlayerUV", "Facing"])

# Remember what has been seen.
pass_material("M_SeenAccum", """
float p = Texture2DSampleLevel(Prev, PrevSampler, UV, 0).r;
float c = Texture2DSampleLevel(Cur, CurSampler, UV, 0).r;
return max(p, smoothstep(0.35, 0.75, c));""", ["Cur", "Prev"], [], [])

# Plain copy (scratch -> the fixed texture the sprites sample).
pass_material("M_VisCopy", """
return Texture2DSampleLevel(Src, SrcSampler, UV, 0).r;""", ["Src"], [], [])

# View rotation: rebuild the old visibility / memory texture turned by K quarter turns (same map as the tile data).
pass_material("M_VisRotate", """
float2 S = float2(SX, SY);
float2 p = -PadCm + UV * (S + 2.0 * PadCm);           // world cm in the new (rotated) map
for (int i = 0; i < 4; i++)
{
    if (i >= (int)(K + 0.5)) break;
    p = float2(p.y, S.x - p.x);                        // undo one +90 step
    S = S.yx;
}
float2 uv = (p + PadCm) / (S + 2.0 * PadCm);
if (any(uv < 0.0) || any(uv > 1.0)) return 0.0;
return Texture2DSampleLevel(Src, SrcSampler, uv, 0).r;""", ["Src"], [("K", 1.0), ("PadCm", 300.0), ("SX", 6400.0), ("SY", 6400.0)], [])

pp = mat("M_SpritePost")
pp.set_editor_property("material_domain", unreal.MaterialDomain.MD_POST_PROCESS)
pp.set_editor_property("blendable_location", unreal.BlendableLocation.BL_REPLACING_TONEMAPPER)
st = expr(pp, unreal.MaterialExpressionSceneTexture, -800, 0, scene_texture_id=unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0)
grade = expr(pp, unreal.MaterialExpressionVectorParameter, -800, 200, parameter_name="Grade", default_value=unreal.LinearColor(1, 1, 1, 1))
cm = expr(pp, unreal.MaterialExpressionComponentMask, -600, 0, r=True, g=True, b=True, a=False)
MEL.connect_material_expressions(st, "Color", cm, "")
g = expr(pp, unreal.MaterialExpressionMultiply, -400, 50)
MEL.connect_material_expressions(cm, "", g, "A")
MEL.connect_material_expressions(grade, "", g, "B")
MEL.connect_material_property(g, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
MEL.recompile_material(pp)
EAL.save_loaded_asset(pp)
print("sprite materials ok")
