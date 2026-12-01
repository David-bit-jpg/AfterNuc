# X-ray glass. Structure (wireframe copies and vertex points) is drawn without a depth test, but only on pixels where a
# pane of X-ray glass is the nearest thing: the pane writes custom depth, and the scene behind it is further away.
# M_XRayWire_v3 / M_XRayPoint_v3: the structure. M_XRayGlass_v1: the pane. M_FPSoil_v3: soil with a cut face.
import unreal as E

EAL = E.EditorAssetLibrary
MEL = E.MaterialEditingLibrary
tools = E.AssetToolsHelpers.get_asset_tools()
F = "/Game/Pixel3D"
E.get_editor_subsystem(E.LevelEditorSubsystem).load_level("/Game/Sprites/Maps/SpriteBake")
MP = E.MaterialProperty


def new(name):
    return None if EAL.does_asset_exist(f"{F}/Mat/{name}") else tools.create_asset(name, f"{F}/Mat", E.Material, E.MaterialFactoryNew())


class G:
    def __init__(self, m):
        self.m, self.y = m, 0

    def node(self, cls, **kw):
        e = MEL.create_material_expression(self.m, cls, -1200, self.y)
        self.y += 90
        for k, v in kw.items():
            e.set_editor_property(k, v)
        return e

    def vec(self, n, d):
        return self.node(E.MaterialExpressionVectorParameter, parameter_name=n, default_value=E.LinearColor(*d))

    def sc(self, n, d):
        return self.node(E.MaterialExpressionScalarParameter, parameter_name=n, default_value=d)

    def custom(self, code, ins, out):
        c = MEL.create_material_expression(self.m, E.MaterialExpressionCustom, -400, self.y)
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


F1, F3 = E.CustomMaterialOutputType.CMOT_FLOAT1, E.CustomMaterialOutputType.CMOT_FLOAT3
for name, wire in (("M_XRayWire_v3", True), ("M_XRayPoint_v3", False)):
    m = new(name)
    if not m:
        continue
    m.set_editor_property("shading_model", E.MaterialShadingModel.MSM_UNLIT)
    m.set_editor_property("blend_mode", E.BlendMode.BLEND_ADDITIVE)
    m.set_editor_property("disable_depth_test", True)
    m.set_editor_property("two_sided", True)
    m.set_editor_property("wireframe", wire)
    m.set_editor_property("used_with_instanced_static_meshes", True)
    g = G(m)
    cd = g.node(E.MaterialExpressionSceneTexture, scene_texture_id=E.SceneTextureId.PPI_CUSTOM_DEPTH)
    cdm = g.node(E.MaterialExpressionComponentMask, r=True, g=False, b=False, a=False)
    MEL.connect_material_expressions(cd, "Color", cdm, "")
    # Top-down: each window fitted with X-ray glass opens its own side of the map (front, right, back, left).
    a = g.custom("""
if (abs(CD - SD) < 4.0) return 0;   // never over the vehicle or its crew, which write custom depth
float3 d = WP - HomeC; float x = dot(d, HomeX), y = dot(d, HomeY), r = length(d.xy);
float on = 0;
if (x > abs(y) * 0.75) on = max(on, G0); if (y > abs(x) * 0.75) on = max(on, G1);
if (-x > abs(y) * 0.75) on = max(on, G2); if (-y > abs(x) * 0.75) on = max(on, G3);
float ring = saturate(1.0 - abs(r - Sweep) / 260.0);
float fade = exp(-r / Range) * exp(-abs(d.z) / 1500.0);
return on * saturate(Base * fade + ring * 0.8 * fade);""",
                 [("CD", cdm), ("SD", g.node(E.MaterialExpressionSceneDepth)), ("WP", g.node(E.MaterialExpressionWorldPosition)), ("HomeC", g.vec("HomeC", (0, 0, 0, 0))), ("HomeX", g.vec("HomeX", (1, 0, 0, 0))), ("HomeY", g.vec("HomeY", (0, 1, 0, 0))),
                  ("G0", g.sc("G0", 0.0)), ("G1", g.sc("G1", 0.0)), ("G2", g.sc("G2", 0.0)), ("G3", g.sc("G3", 0.0)),
                  ("Sweep", g.sc("Sweep", 0.0)), ("Range", g.sc("Range", 2600.0)), ("Base", g.sc("Base", 0.35 if wire else 0.9))], F1)
    c = g.custom("return Color * A;", [("Color", g.vec("Color", (0.1, 0.9, 0.6, 1))), ("A", a)], F3)
    g.done([(c, MP.MP_EMISSIVE_COLOR)])

m = new("M_XRayGlass_v1")
if m:
    m.set_editor_property("shading_model", E.MaterialShadingModel.MSM_UNLIT)
    m.set_editor_property("blend_mode", E.BlendMode.BLEND_TRANSLUCENT)
    m.set_editor_property("allow_translucent_custom_depth_writes", True)
    g = G(m)
    uv = g.node(E.MaterialExpressionTextureCoordinate)
    c = g.custom("float2 f = abs(frac(UV * float2(64, 32)) - 0.5); float l = step(0.46, max(f.x, f.y)); float s = 0.5 + 0.5 * sin(UV.y * 400.0); return float3(0.004, 0.03, 0.022) + l * float3(0.0, 0.02, 0.014) + s * float3(0.0, 0.006, 0.004);", [("UV", uv)], F3)
    g.done([(c, MP.MP_EMISSIVE_COLOR), (g.node(E.MaterialExpressionConstant, r=0.62), MP.MP_OPACITY)])

m = new("M_FPSoil_v3")
if m:
    m.set_editor_property("blend_mode", E.BlendMode.BLEND_MASKED)
    m.set_editor_property("two_sided", True)
    m.set_editor_property("used_with_instanced_static_meshes", True)
    m.set_editor_property("tangent_space_normal", False)
    g = G(m)
    wp = g.node(E.MaterialExpressionWorldPosition)
    tex = g.node(E.MaterialExpressionTextureObjectParameter, parameter_name="Tex", texture=EAL.load_asset(f"{F}/Tex/T_Tile_dirt"))
    hc, hx, hy, hz, he = g.vec("HomeC", (0, 0, 0, 0)), g.vec("HomeX", (1, 0, 0, 0)), g.vec("HomeY", (0, 1, 0, 0)), g.vec("HomeZ", (0, 0, 1, 0)), g.vec("HomeE", (1, 1, 1, 0))
    shell, spin = g.sc("ShellOn", 0.0), g.sc("Spin", 0.0)
    flat = "float3 n = normalize(cross(ddy(WP), ddx(WP)));"
    col = g.custom(flat + """
float3 an = abs(n); float2 p = (an.z >= an.x && an.z >= an.y) ? WP.xy : (an.x >= an.y ? float2(WP.y, -WP.z) : float2(WP.x, -WP.z));
float2 uv = p / 100.0; float2 px = uv * 128.0; float2 fw = max(abs(ddx(px)) + abs(ddy(px)), 1e-4); float2 seam = floor(px + 0.5);
float2 q = (seam + clamp((px - seam) / fw, -0.5, 0.5)) / 128.0;
float w = sin(WP.x / 310.0 + sin(WP.z / 170.0) * 1.7) * sin(WP.z / 120.0 + sin(WP.y / 410.0));
float3 c = Tex.SampleGrad(TexSampler, q, ddx(uv) * 0.5, ddy(uv) * 0.5).rgb * Tint * (0.85 + 0.15 * w);
float3 d = WP - HomeC; float lx = dot(d, HomeX);
if (ShellOn > 1.5) {
  // Behind the vehicle the earth has closed up again, but it is still loose and dark for a while.
  float by = dot(d, HomeY), wake = saturate(1.0 + (lx + HomeE.x) / 2200.0) * step(lx, -HomeE.x) * saturate((HomeE.y + 150.0 - abs(by)) / 120.0);
  c *= 1.0 - 0.45 * wake * (0.6 + 0.4 * sin(WP.x / 23.0 + sin(WP.y / 31.0) * 2.0)); }
else if (ShellOn > 0.5 && lx > HomeE.x + 200.0) {
  // The face being cut: grooves that the cutter's arms sweep round, ring by ring, fresh and damp.
  float y = dot(d, HomeY), z = dot(d, HomeZ), r = sqrt(y * y + z * z), a = atan2(z, y);
  float g1 = 0.5 + 0.5 * sin(r / 5.5), sweep = frac((a + Spin) / 6.2831853 * 5.0 + r / 420.0);
  c *= r < 262.0 ? (0.45 + 0.4 * g1) * lerp(1.25, 0.6, sweep) : 0.5; }
return c;""", [("WP", wp), ("Tex", tex), ("Tint", g.vec("Tint", (1, 1, 1, 1))), ("HomeC", hc), ("HomeX", hx), ("HomeY", hy), ("HomeZ", hz), ("HomeE", he), ("ShellOn", shell), ("Spin", spin)], F3)
    nrm = g.custom(flat + " return dot(n, CV) < 0 ? -n : n;", [("WP", wp), ("CV", g.node(E.MaterialExpressionCameraVectorWS))], F3)
    mask = g.custom("""
float3 d = WP - HomeC; float3 q = float3(dot(d, HomeX), dot(d, HomeY), dot(d, HomeZ)), l = abs(q);
// 0 cavern or ground, 1 the pit around the vehicle, 2 the level cut through the earth.
if (ShellOn > 0.5) {
  if (WP.z > -2.0) return 0;
  float3 e = (WP - CavC) / max(CavR, 1.0);
  if (dot(e, e) < 1.0 && WP.z > CavFloor) return 0;
  if (ShellOn < 1.5) return WP.z < PlaneZ ? 1 : 0;
  return (q.x > -HomeE.x - 75.0 && q.x < HomeE.x + 300.0 && l.y < HomeE.y + 75.0) ? 0 : 1; }
if (Under > 0.5 && WP.z > PlaneZ) return 0;
return all(l < HomeE + 2.0) ? 0 : 1;""", [("WP", wp), ("HomeC", hc), ("HomeX", hx), ("HomeY", hy), ("HomeZ", hz), ("HomeE", he), ("CavC", g.vec("CavC", (0, 0, 0, 0))), ("CavR", g.vec("CavR", (1, 1, 1, 0))),
                                           ("CavFloor", g.sc("CavFloor", 0.0)), ("PlaneZ", g.sc("PlaneZ", 0.0)), ("Under", g.sc("Under", 0.0)), ("ShellOn", shell)], F1)
    g.done([(col, MP.MP_BASE_COLOR), (nrm, MP.MP_NORMAL), (mask, MP.MP_OPACITY_MASK), (g.node(E.MaterialExpressionConstant, r=0.95), MP.MP_ROUGHNESS), (g.node(E.MaterialExpressionConstant, r=0.1), MP.MP_SPECULAR)])
print("xray materials ok")
