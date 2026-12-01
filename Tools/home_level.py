# First-person moving home: M_FPSoil_v1 (world-projected pixel tile on three axes, never drawn inside the home's box; the
# soil shell is also open to the sky and to the nearest cavern) and the map /Game/Pixel3D/Maps/Home_World.
import unreal

EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
F = "/Game/Pixel3D"
les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
les.load_level("/Game/Sprites/Maps/SpriteBake")

if not EAL.does_asset_exist(f"{F}/Mat/M_FPSoil_v1"):
    m = tools.create_asset("M_FPSoil_v1", f"{F}/Mat", unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    m.set_editor_property("two_sided", True)
    m.set_editor_property("used_with_instanced_static_meshes", True)
    m.set_editor_property("tangent_space_normal", False)
    E = unreal
    y = [0]

    def node(cls, **kw):
        e = MEL.create_material_expression(m, cls, -1200, y[0])
        y[0] += 90
        for k, v in kw.items():
            e.set_editor_property(k, v)
        return e

    def custom(code, ins, out):
        c = MEL.create_material_expression(m, E.MaterialExpressionCustom, -400, y[0])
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

    def vec(n, d):
        return node(E.MaterialExpressionVectorParameter, parameter_name=n, default_value=E.LinearColor(*d))
    wp = node(E.MaterialExpressionWorldPosition)
    tex = node(E.MaterialExpressionTextureObjectParameter, parameter_name="Tex", texture=EAL.load_asset(f"{F}/Tex/T_Tile_dirt"))
    tint = vec("Tint", (1, 1, 1, 1))
    flat = "float3 n = normalize(cross(ddy(WP), ddx(WP)));"
    col = custom(flat + """
float3 an = abs(n); float2 p = (an.z >= an.x && an.z >= an.y) ? WP.xy : (an.x >= an.y ? float2(WP.y, -WP.z) : float2(WP.x, -WP.z));
float2 uv = p / 100.0; float2 px = uv * 128.0; float2 fw = max(abs(ddx(px)) + abs(ddy(px)), 1e-4); float2 seam = floor(px + 0.5);
float2 q = (seam + clamp((px - seam) / fw, -0.5, 0.5)) / 128.0;
float w = sin(WP.x / 310.0 + sin(WP.z / 170.0) * 1.7) * sin(WP.z / 120.0 + sin(WP.y / 410.0));
return Tex.SampleGrad(TexSampler, q, ddx(uv) * 0.5, ddy(uv) * 0.5).rgb * Tint * (0.85 + 0.15 * w);""",
                 [("WP", wp), ("Tex", tex), ("Tint", tint)], E.CustomMaterialOutputType.CMOT_FLOAT3)
    nrm = custom(flat + " return dot(n, CV) < 0 ? -n : n;", [("WP", wp), ("CV", node(E.MaterialExpressionCameraVectorWS))], E.CustomMaterialOutputType.CMOT_FLOAT3)
    mask = custom("""
float3 d = WP - HomeC; float3 l = abs(float3(dot(d, HomeX), dot(d, HomeY), dot(d, HomeZ)));
if (ShellOn > 0.5) {
  if (WP.z > -2.0) return 0;
  float3 e = (WP - CavC) / max(CavR, 1.0);
  return (dot(e, e) < 1.0 && WP.z > CavFloor) ? 0 : 1; }
return all(l < HomeE + 2.0) ? 0 : 1;""",
                  [("WP", wp), ("HomeC", vec("HomeC", (0, 0, 0, 0))), ("HomeX", vec("HomeX", (1, 0, 0, 0))), ("HomeY", vec("HomeY", (0, 1, 0, 0))), ("HomeZ", vec("HomeZ", (0, 0, 1, 0))),
                   ("HomeE", vec("HomeE", (1, 1, 1, 0))), ("CavC", vec("CavC", (0, 0, 0, 0))), ("CavR", vec("CavR", (1, 1, 1, 0))),
                   ("CavFloor", node(E.MaterialExpressionScalarParameter, parameter_name="CavFloor", default_value=0.0)),
                   ("ShellOn", node(E.MaterialExpressionScalarParameter, parameter_name="ShellOn", default_value=0.0))], E.CustomMaterialOutputType.CMOT_FLOAT1)
    MP = unreal.MaterialProperty
    MEL.connect_material_property(col, "", MP.MP_BASE_COLOR)
    MEL.connect_material_property(nrm, "", MP.MP_NORMAL)
    MEL.connect_material_property(mask, "", MP.MP_OPACITY_MASK)
    r = node(E.MaterialExpressionConstant, r=0.95)
    MEL.connect_material_property(r, "", MP.MP_ROUGHNESS)
    s = node(E.MaterialExpressionConstant, r=0.1)
    MEL.connect_material_property(s, "", MP.MP_SPECULAR)
    MEL.recompile_material(m)
    EAL.save_loaded_asset(m)

MAP = f"{F}/Maps/Home_World"
if EAL.does_asset_exist(MAP):
    les.load_level(MAP)
else:
    les.new_level(MAP)
for a in eas.get_all_level_actors():
    if not isinstance(a, unreal.WorldSettings):
        eas.destroy_actor(a)
sun = eas.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(0, 0, 800), unreal.Rotator(roll=0, pitch=-32, yaw=40))
sc = sun.get_component_by_class(unreal.DirectionalLightComponent)
for k, v in (("intensity", 6.0), ("light_color", unreal.Color(255, 226, 188, 255)), ("mobility", unreal.ComponentMobility.MOVABLE), ("atmosphere_sun_light", True)):
    sc.set_editor_property(k, v)
sky = eas.spawn_actor_from_class(unreal.SkyLight, unreal.Vector(0, 0, 600), unreal.Rotator())
k = sky.get_component_by_class(unreal.SkyLightComponent)
k.set_editor_property("source_type", unreal.SkyLightSourceType.SLS_SPECIFIED_CUBEMAP)
k.set_editor_property("cubemap", EAL.load_asset("/Engine/MapTemplates/Sky/SunsetAmbientCubemap"))
k.set_editor_property("lower_hemisphere_is_black", False)
k.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
k.recapture_sky()
eas.spawn_actor_from_class(unreal.SkyAtmosphere, unreal.Vector(0, 0, 0), unreal.Rotator())
ppv = eas.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector(0, 0, 0), unreal.Rotator())
ppv.set_editor_property("unbound", True)
s = ppv.get_editor_property("settings")
for n, v in [("auto_exposure_method", unreal.AutoExposureMethod.AEM_MANUAL), ("auto_exposure_apply_physical_camera_exposure", False), ("auto_exposure_bias", 0.6),
             ("bloom_intensity", 0.25), ("vignette_intensity", 0.3), ("motion_blur_amount", 0.0),
             ("dynamic_global_illumination_method", unreal.DynamicGlobalIlluminationMethod.NONE), ("reflection_method", unreal.ReflectionMethod.NONE)]:
    s.set_editor_property("override_" + n, True)
    s.set_editor_property(n, v)
ppv.set_editor_property("settings", s)
eas.spawn_actor_from_class(unreal.load_class(None, "/Script/UE5Game.OWHomeWorld"), unreal.Vector(0, 0, 0), unreal.Rotator())
eas.spawn_actor_from_class(unreal.load_class(None, "/Script/UE5Game.OWHome"), unreal.Vector(0, 0, -3900), unreal.Rotator())
eas.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(0, 0, -3500), unreal.Rotator())
ws = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world().get_world_settings()
ws.set_editor_property("default_game_mode", unreal.load_class(None, "/Script/UE5Game.OWHomeGameMode"))
les.save_current_level()
print("home world ok")
