# 3D pixel-look prototype: edge post-process material + the Pixel_Town level (3D town, sun, sky, pixel camera player).
# Run in the editor after the model library exists (the sprite baker run with MESHLIB = True).
import unreal

EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
tools = unreal.AssetToolsHelpers.get_asset_tools()
F = "/Game/Pixel3D"


def new_material(name):
    p = f"{F}/{name}"
    if EAL.does_asset_exist(p):
        m = EAL.load_asset(p)
        MEL.delete_all_material_expressions(m)
        return m
    return tools.create_asset(name, F, unreal.Material, unreal.MaterialFactoryNew())


# ---- edge pass: runs at the low render resolution, so every edge is exactly one big pixel ----------------------
m = new_material("M_PixelEdges")
m.set_editor_property("material_domain", unreal.MaterialDomain.MD_POST_PROCESS)
m.set_editor_property("blendable_location", unreal.BlendableLocation.BL_SCENE_COLOR_AFTER_TONEMAPPING)
src = MEL.create_material_expression(m, unreal.MaterialExpressionSceneTexture, -900, 0)
src.set_editor_property("scene_texture_id", unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0)
dep = MEL.create_material_expression(m, unreal.MaterialExpressionSceneTexture, -900, 200)
dep.set_editor_property("scene_texture_id", unreal.SceneTextureId.PPI_SCENE_DEPTH)
nrm = MEL.create_material_expression(m, unreal.MaterialExpressionSceneTexture, -900, 400)
nrm.set_editor_property("scene_texture_id", unreal.SceneTextureId.PPI_WORLD_NORMAL)
params = {}
for i, (n, d) in enumerate([("DepthEdge", 18.0), ("EdgeDark", 0.55), ("CreaseLight", 1.18), ("CreaseDot", 0.75)]):
    params[n] = MEL.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -900, 600 + i * 80)
    params[n].set_editor_property("parameter_name", n)
    params[n].set_editor_property("default_value", d)
c = MEL.create_material_expression(m, unreal.MaterialExpressionCustom, -400, 0)
c.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
c.set_editor_property("code", """
// Outer edge: this pixel is in front of a neighbour that is clearly farther away -> darken it (outline on the object).
// Crease: same depth but the surface turns sharply -> lighten slightly (catches box corners, wall tops, roof ridges).
float2 uv = GetDefaultSceneTextureUV(Parameters, 14);
float2 t = View.BufferSizeAndInvSize.zw;
float3 col = Src;
float d = SceneTextureLookup(uv, 1, false).r;
float3 n = normalize(SceneTextureLookup(uv, 8, false).rgb);
const float2 o[4] = { float2(1, 0), float2(-1, 0), float2(0, 1), float2(0, -1) };
float outer = 0.0, crease = 0.0;
for (int i = 0; i < 4; i++)
{
    float2 q = uv + o[i] * t;
    float dn = SceneTextureLookup(q, 1, false).r;
    float3 nn = normalize(SceneTextureLookup(q, 8, false).rgb);
    if (dn - d > DepthEdge * (1.0 + d * 0.0002)) outer = 1.0;
    else if (abs(dn - d) < DepthEdge && dot(n, nn) < CreaseDot && o[i].y < 0.0) crease = 1.0;
}
if (outer > 0.5) col *= EdgeDark;
else if (crease > 0.5) col *= CreaseLight;
return col;""")
ins = []
for n in ["Src", "Dep", "Nrm", "DepthEdge", "EdgeDark", "CreaseLight", "CreaseDot"]:
    ci = unreal.CustomInput()
    ci.set_editor_property("input_name", n)
    ins.append(ci)
c.set_editor_property("inputs", ins)
MEL.connect_material_expressions(src, "Color", c, "Src")
MEL.connect_material_expressions(dep, "Color", c, "Dep")
MEL.connect_material_expressions(nrm, "Color", c, "Nrm")
for n in ("DepthEdge", "EdgeDark", "CreaseLight", "CreaseDot"):
    MEL.connect_material_expressions(params[n], "", c, n)
MEL.connect_material_property(c, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
MEL.recompile_material(m)
EAL.save_loaded_asset(m)

# ---- level ------------------------------------------------------------------------------------------------------
MAP = f"{F}/Maps/Pixel_Town"
if EAL.does_asset_exist(MAP):
    les.load_level(MAP)
else:
    les.new_level(MAP)
for a in eas.get_all_level_actors():
    if not isinstance(a, unreal.WorldSettings):
        eas.destroy_actor(a)
sun = eas.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(0, 0, 800), unreal.Rotator(roll=0, pitch=-52, yaw=28))
sc = sun.get_component_by_class(unreal.DirectionalLightComponent)
sc.set_editor_property("intensity", 5.0)
sc.set_editor_property("light_color", unreal.Color(255, 244, 228, 255))
sc.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
sc.set_editor_property("cast_shadows", True)
sky = eas.spawn_actor_from_class(unreal.SkyLight, unreal.Vector(0, 0, 600), unreal.Rotator())
skc = sky.get_component_by_class(unreal.SkyLightComponent)
skc.set_editor_property("source_type", unreal.SkyLightSourceType.SLS_SPECIFIED_CUBEMAP)
skc.set_editor_property("cubemap", EAL.load_asset("/Engine/MapTemplates/Sky/SunsetAmbientCubemap"))
skc.set_editor_property("intensity", 3.0)
skc.set_editor_property("lower_hemisphere_color", unreal.LinearColor(0.35, 0.33, 0.3, 1))
skc.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
skc.recapture_sky()
ppv = eas.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector(0, 0, 0), unreal.Rotator())
ppv.set_editor_property("unbound", True)
s = ppv.get_editor_property("settings")
for k, v in [("auto_exposure_method", unreal.AutoExposureMethod.AEM_MANUAL), ("auto_exposure_apply_physical_camera_exposure", False),
             ("auto_exposure_bias", 0.35), ("bloom_intensity", 0.0), ("vignette_intensity", 0.0), ("ambient_occlusion_intensity", 0.8),
             ("ambient_occlusion_radius", 40.0), ("color_saturation", unreal.Vector4(1.08, 1.08, 1.08, 1.0)), ("motion_blur_amount", 0.0),
             ("film_grain_intensity", 0.0)]:
    s.set_editor_property("override_" + k, True)
    s.set_editor_property(k, v)
wb = unreal.WeightedBlendables()
wb.set_editor_property("array", [unreal.WeightedBlendable(1.0, m)])
s.set_editor_property("weighted_blendables", wb)
ppv.set_editor_property("settings", s)
town = eas.spawn_actor_from_class(unreal.load_class(None, "/Script/UE5Game.OWPixelTown"), unreal.Vector(0, 0, 0), unreal.Rotator())
# Rover prototype on the north-south road; a radiation hotspot further down the road (see AOWPixelRover::Hotspots).
eas.spawn_actor_from_class(unreal.load_class(None, "/Script/UE5Game.OWPixelRover"), unreal.Vector(5150, 1600, 0), unreal.Rotator(roll=0, pitch=0, yaw=90))
# Underground layers (placed off to the side in +X, one per 200 m) and the drill rig on the road north of the rover.
eas.spawn_actor_from_class(unreal.load_class(None, "/Script/UE5Game.OWUnderground"), unreal.Vector(0, 0, 0), unreal.Rotator())
eas.spawn_actor_from_class(unreal.load_class(None, "/Script/UE5Game.OWDrillRig"), unreal.Vector(5150, 650, 0), unreal.Rotator(roll=0, pitch=0, yaw=90))
eas.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(4600, 1300, 120), unreal.Rotator())
ws = unreal.EditorLevelLibrary.get_editor_world().get_world_settings()
ws.set_editor_property("default_game_mode", unreal.load_class(None, "/Script/UE5Game.OWPixelGameMode"))
les.save_current_level()
print("pixel town ok")
