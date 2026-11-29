# Builds the TD_Meadow level: lighting, road, build plots, scenery, game mode.
import unreal

MAP = "/Game/TD/Maps/TD_Meadow"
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


# ---- Lighting -------------------------------------------------------------------------------
sun = spawn(unreal.DirectionalLight, (0, 0, 1000), (-60, 125, 0), "Sun")
sc = sun.get_component_by_class(unreal.DirectionalLightComponent)
sc.set_editor_property("intensity", 7.5)
sc.set_editor_property("light_color", unreal.Color(255, 240, 220, 255))
sc.set_editor_property("atmosphere_sun_light", True)
sc.set_editor_property("dynamic_shadow_distance_movable_light", 12000.0)
sc.set_editor_property("cascade_distribution_exponent", 2.0)

spawn(unreal.SkyAtmosphere, label="SkyAtmosphere")
sky = spawn(unreal.SkyLight, (0, 0, 800), label="SkyLight")
skc = sky.get_component_by_class(unreal.SkyLightComponent)
skc.set_editor_property("real_time_capture", True)
skc.set_editor_property("intensity", 1.2)
skc.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)

fog = spawn(unreal.ExponentialHeightFog, (0, 0, -200), label="Fog")
fc = fog.get_component_by_class(unreal.ExponentialHeightFogComponent)
fc.set_editor_property("fog_density", 0.004)
fc.set_editor_property("fog_inscattering_luminance", unreal.LinearColor(0.55, 0.62, 0.75, 1))

ppv = spawn(unreal.PostProcessVolume, label="PostProcess")
ppv.set_editor_property("unbound", True)
s = ppv.get_editor_property("settings")
for k, v in [
    ("auto_exposure_method", unreal.AutoExposureMethod.AEM_MANUAL),
    ("auto_exposure_apply_physical_camera_exposure", False),
    ("auto_exposure_bias", 0.0),
    ("bloom_intensity", 0.45),
    ("vignette_intensity", 0.35),
    ("color_saturation", unreal.Vector4(1.12, 1.12, 1.12, 1.0)),
    ("color_contrast", unreal.Vector4(1.06, 1.06, 1.06, 1.0)),
    ("ambient_occlusion_intensity", 0.6),
]:
    s.set_editor_property("override_" + k, True)
    s.set_editor_property(k, v)
ppv.set_editor_property("settings", s)

spawn(unreal.PlayerStart, (0, 300, 50), label="PlayerStart")

# ---- Road ------------------------------------------------------------------------------------
path = spawn(unreal.TDPath, label="Road")
L = path.get_length()

# ---- Build plots along the road, alternating sides --------------------------------------------
slots = []
d = 700.0
side = 1
while d < L - 900:
    loc = path.get_location_at(d)
    right = path.get_right_at(d)
    for s_ in (side, -side):
        p = loc + right * (s_ * (path.road_width * 0.5 + 200.0))
        if path.distance_to_road(p) < path.road_width * 0.5 + 150:
            continue
        if any((p - q).length() < 420 for q in slots):
            continue
        if abs(p.y) > 2100:
            continue
        slots.append(p)
        break
    side = -side
    d += 560.0

for i, p in enumerate(slots):
    spawn(unreal.TDBuildSlot, (p.x, p.y, 0), (0, 0, 0), f"BuildSlot_{i:02d}")

# ---- Scenery (after plots so it avoids them) --------------------------------------------------
scn = spawn(unreal.TDScenery, label="Scenery")
scn.set_editor_property("path", path)
scn.rebuild()  # construction during spawn can run before the final transform is applied

# ---- Game mode -------------------------------------------------------------------------------
world = ues.get_editor_world()
world.get_world_settings().set_editor_property("default_game_mode", unreal.TDGameMode)

# Frame the editor camera like the game camera.
ues.set_level_viewport_camera_info(unreal.Vector(0, 2517, 2837), unreal.Rotator(pitch=-52, yaw=-90, roll=0))

les.save_current_level()
print(f"level ok: road length {L:.0f}, {len(slots)} build plots")
