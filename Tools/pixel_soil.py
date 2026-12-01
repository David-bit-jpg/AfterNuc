# Soil materials for the mole expedition (side view). M_Soil_v2: the strata backdrop (four pixel tiles by depth).
# M_SoilObj_v2: rocks, ore, worms, clods. Both are unlit and share one light: a lamp around the mole + the sonar ring.
import unreal

EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
F = "/Game/Pixel3D"
unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level("/Game/Sprites/Maps/SpriteBake")

LIGHT = """
float d = length(WP.xz - Center.xz);
float lamp = saturate(1.0 - d / LightR); lamp = lamp * lamp * (3.0 - 2.0 * lamp);
float behind = Ping - d;
float ring = saturate(1.0 - abs(behind) / 120.0);
float echo = (behind > 0.0) ? exp(-behind / 2500.0) : 0.0;
float day = saturate(1.0 + WP.z / 900.0);
"""
SAMPLE = """
float2 uv = p / 100.0; float2 px = uv * 128.0;
float2 fw = max(abs(ddx(px)) + abs(ddy(px)), 1e-4); float2 seam = floor(px + 0.5);
float2 q = (seam + clamp((px - seam) / fw, -0.5, 0.5)) / 128.0; float2 gx = ddx(uv) * 0.5, gy = ddy(uv) * 0.5;
"""
SOIL = "float2 p = float2(WP.x, -WP.z);" + SAMPLE + """
float depth = -WP.z; float b[3] = {3500.0, 7500.0, 12000.0}; float grain = (frac(sin(dot(floor(px / 8.0), float2(12.9898, 78.233))) * 43758.5453) - 0.5) * 140.0;
int s = 0;
for (int k = 0; k < 3; k++) { if (depth + grain > b[k] + 300.0 * sin(WP.x / 1700.0 + k * 2.0) + 150.0 * sin(WP.x / 610.0 + k)) s = k + 1; }
float3 c = s == 0 ? T0.SampleGrad(T0Sampler, q, gx, gy).rgb * float3(0.95, 0.85, 0.75)
         : s == 1 ? T0.SampleGrad(T0Sampler, q, gx, gy).rgb * float3(1.0, 0.74, 0.62)
         : s == 2 ? T2.SampleGrad(T2Sampler, q, gx, gy).rgb * float3(0.62, 0.58, 0.55)
         : T3.SampleGrad(T3Sampler, q, gx, gy).rgb * float3(0.55, 0.55, 0.65);
""" + LIGHT + "return c * (0.07 + lamp * 1.5 + echo * 0.2 + ring * 0.35 + day * 0.35);"
OBJ = """float3 an = abs(N); float2 p = (an.y >= an.x && an.y >= an.z) ? float2(WP.x, -WP.z) : (an.z >= an.x ? WP.xy : float2(WP.y, -WP.z));""" + SAMPLE + LIGHT + """
float3 c = T0.SampleGrad(T0Sampler, q, gx, gy).rgb * Tint;
float shade = 0.55 + 0.45 * saturate(N.z * 0.6 + N.y * 0.5);
return c * shade * (0.04 + lamp * 2.2 + echo * 0.5 + ring * 0.6 + day * 0.3) + Glow * Tint * (lamp * 0.25 + echo * 0.8 + 0.02);"""


def master(name, code, texs, obj):
    path = f"{F}/Mat/{name}"
    if EAL.does_asset_exist(path):
        return EAL.load_asset(path)
    m = tools.create_asset(name, f"{F}/Mat", unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    m.set_editor_property("used_with_instanced_static_meshes", True)

    def node(cls, y, **kw):
        e = MEL.create_material_expression(m, cls, -1000, y)
        for k, v in kw.items():
            e.set_editor_property(k, v)
        return e
    ins = [("WP", node(unreal.MaterialExpressionWorldPosition, 0)),
           ("Center", node(unreal.MaterialExpressionVectorParameter, 100, parameter_name="Center")),
           ("LightR", node(unreal.MaterialExpressionScalarParameter, 200, parameter_name="LightR", default_value=1500.0)),
           ("Ping", node(unreal.MaterialExpressionScalarParameter, 300, parameter_name="Ping", default_value=-9999.0))]
    for i, (n, t) in enumerate(texs):
        ins.append((n, node(unreal.MaterialExpressionTextureObjectParameter, 400 + 100 * i, parameter_name=n, texture=EAL.load_asset(f"{F}/Tex/T_Tile_{t}"))))
    if obj:
        ins += [("N", node(unreal.MaterialExpressionVertexNormalWS, 800)),
                ("Tint", node(unreal.MaterialExpressionVectorParameter, 900, parameter_name="Tint", default_value=unreal.LinearColor(1, 1, 1, 1))),
                ("Glow", node(unreal.MaterialExpressionScalarParameter, 1000, parameter_name="Glow", default_value=0.0))]
    c = MEL.create_material_expression(m, unreal.MaterialExpressionCustom, -400, 0)
    c.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    c.set_editor_property("code", code)
    li = []
    for n, e in ins:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", n)
        li.append(ci)
    c.set_editor_property("inputs", li)
    for n, e in ins:
        MEL.connect_material_expressions(e, "", c, n)
    MEL.connect_material_property(c, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.recompile_material(m)
    EAL.save_loaded_asset(m)
    return m


master("M_Soil_v2", SOIL, [("T0", "dirt"), ("T2", "rock"), ("T3", "deeprock")], False)
master("M_SoilObj_v2", OBJ, [("T0", "rock")], True)
print("soil materials ok")
