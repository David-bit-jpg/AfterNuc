# Builds the open-world level World_Main: afternoon lighting, the world map generator and the mobile fortress.
import unreal

MAP = "/Game/World/Maps/World_Main"
les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)

if unreal.EditorAssetLibrary.does_asset_exist(MAP):
    les.load_level(MAP)
    for a in eas.get_all_level_actors():
        if not isinstance(a, unreal.WorldSettings):
            eas.destroy_actor(a)
else:
    les.new_level(MAP)


def spawn(cls, loc=(0, 0, 0), rot=(0, 0, 0), label=None):
    a = eas.spawn_actor_from_class(cls, unreal.Vector(*loc), unreal.Rotator(roll=rot[2], pitch=rot[0], yaw=rot[1]))
    if label:
        a.set_actor_label(label)
    return a


# ---- Lighting: warm late-afternoon sun, soft blue sky, light haze ------------------------------
sun = spawn(unreal.DirectionalLight, (0, 0, 2000), (-48, 135, 0), "Sun")
sc = sun.get_component_by_class(unreal.DirectionalLightComponent)
sc.set_editor_property("intensity", 7.0)
sc.set_editor_property("light_color", unreal.Color(255, 228, 196, 255))
sc.set_editor_property("atmosphere_sun_light", True)
sc.set_editor_property("dynamic_shadow_distance_movable_light", 20000.0)
sc.set_editor_property("cascade_distribution_exponent", 2.5)
sc.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
sc.set_editor_property("light_source_angle", 2.5)        # soft shadow edges
sc.set_editor_property("shadow_amount", 0.85)

spawn(unreal.SkyAtmosphere, label="SkyAtmosphere")
sky = spawn(unreal.SkyLight, (0, 0, 1500), label="SkyLight")
skc = sky.get_component_by_class(unreal.SkyLightComponent)
skc.set_editor_property("real_time_capture", True)
skc.set_editor_property("intensity", 1.45)
skc.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)

fog = spawn(unreal.ExponentialHeightFog, (0, 0, -300), label="Fog")
fc = fog.get_component_by_class(unreal.ExponentialHeightFogComponent)
fc.set_editor_property("fog_density", 0.0025)
fc.set_editor_property("fog_inscattering_luminance", unreal.LinearColor(0.62, 0.66, 0.78, 1))

ppv = spawn(unreal.PostProcessVolume, label="PostProcess")
ppv.set_editor_property("unbound", True)
s = ppv.get_editor_property("settings")
for k, v in [
    ("auto_exposure_method", unreal.AutoExposureMethod.AEM_MANUAL),
    ("auto_exposure_apply_physical_camera_exposure", False),
    ("auto_exposure_bias", 0.0),
    ("bloom_intensity", 0.5),
    ("vignette_intensity", 0.4),
    ("color_saturation", unreal.Vector4(1.1, 1.1, 1.08, 1.0)),
    ("color_contrast", unreal.Vector4(1.08, 1.08, 1.08, 1.0)),
    ("color_gain_highlights", unreal.Vector4(1.04, 1.0, 0.94, 1.0)),
    ("ambient_occlusion_intensity", 0.85),
    ("ambient_occlusion_radius", 120.0),
]:
    s.set_editor_property("override_" + k, True)
    s.set_editor_property(k, v)
ppv.set_editor_property("settings", s)

spawn(unreal.PlayerStart, (0, 1000, 100), label="PlayerStart")

# ---- World and fortress ------------------------------------------------------------------------
world = spawn(unreal.OWWorldMap, label="WorldMap")
world.rebuild()  # construction during spawn can run before the final transform is applied
fort = spawn(unreal.OWFortress, (0, 1000, 0), (0, 0, 0), "MobileFortress")
fort.rebuild_visuals()

ws = ues.get_editor_world().get_world_settings()
ws.set_editor_property("default_game_mode", unreal.OWGameMode)
les.save_current_level()
print("world ok:", len(world.get_editor_property("places")), "places,", len(world.get_editor_property("regions")), "regions")
