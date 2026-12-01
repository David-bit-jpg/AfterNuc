# The modular vehicle's side-view map: /Game/Pixel3D/Maps/Rig_World (sun, sky light, post process, AOWRigWorld) and
# its two flat unlit materials, M_RigFlat_v1 and M_RigWater_v1.
import unreal

EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
F = "/Game/Pixel3D"
les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
les.load_level("/Game/Sprites/Maps/SpriteBake")

for name, water in (("M_RigFlat_v1", False), ("M_RigWater_v1", True)):
    if EAL.does_asset_exist(f"{F}/Mat/{name}"):
        continue
    m = tools.create_asset(name, f"{F}/Mat", unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    m.set_editor_property("used_with_instanced_static_meshes", True)
    c = MEL.create_material_expression(m, unreal.MaterialExpressionVectorParameter, -300, 0)
    c.set_editor_property("parameter_name", "Color")
    MEL.connect_material_property(c, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    if water:
        m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
        o = MEL.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -300, 200)
        o.set_editor_property("parameter_name", "Opacity")
        o.set_editor_property("default_value", 0.35)
        MEL.connect_material_property(o, "", unreal.MaterialProperty.MP_OPACITY)
    MEL.recompile_material(m)
    EAL.save_loaded_asset(m)

MAP = f"{F}/Maps/Rig_World"
if EAL.does_asset_exist(MAP):
    les.load_level(MAP)
else:
    les.new_level(MAP)
for a in eas.get_all_level_actors():
    if not isinstance(a, unreal.WorldSettings):
        eas.destroy_actor(a)
sun = eas.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(0, 0, 800), unreal.Rotator(roll=0, pitch=-42, yaw=-70))
sc = sun.get_component_by_class(unreal.DirectionalLightComponent)
sc.set_editor_property("intensity", 4.5)
sc.set_editor_property("light_color", unreal.Color(255, 240, 220, 255))
sc.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
sc.set_editor_property("cast_shadows", False)
sky = eas.spawn_actor_from_class(unreal.SkyLight, unreal.Vector(0, 0, 600), unreal.Rotator())
k = sky.get_component_by_class(unreal.SkyLightComponent)
k.set_editor_property("source_type", unreal.SkyLightSourceType.SLS_SPECIFIED_CUBEMAP)
k.set_editor_property("cubemap", EAL.load_asset("/Engine/MapTemplates/Sky/SunsetAmbientCubemap"))
k.set_editor_property("intensity", 2.0)
k.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
k.recapture_sky()
ppv = eas.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector(0, 0, 0), unreal.Rotator())
ppv.set_editor_property("unbound", True)
s = ppv.get_editor_property("settings")
for n, v in [("auto_exposure_method", unreal.AutoExposureMethod.AEM_MANUAL), ("auto_exposure_apply_physical_camera_exposure", False),
             ("auto_exposure_bias", 0.35), ("bloom_intensity", 0.0), ("vignette_intensity", 0.0), ("motion_blur_amount", 0.0)]:
    s.set_editor_property("override_" + n, True)
    s.set_editor_property(n, v)
ppv.set_editor_property("settings", s)
eas.spawn_actor_from_class(unreal.load_class(None, "/Script/UE5Game.OWRigWorld"), unreal.Vector(0, 0, 0), unreal.Rotator())
eas.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(0, 0, 400), unreal.Rotator())
ws = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world().get_world_settings()
ws.set_editor_property("default_game_mode", unreal.load_class(None, "/Script/UE5Game.OWRigGameMode"))
les.save_current_level()
print("rig world ok")
