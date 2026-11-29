# Renders the whole sprite town from the game's fixed isometric view into one image (Saved/Captures/town_overview.png).
# OV_PX_PER_M sets the scale (game = 128; 32 gives a ~3.7k wide overview). Run with the Sprite_Town level open, not in PIE.
import math
import unreal

px_per_m = globals().get("OV_PX_PER_M", 32)
out_name = globals().get("OV_NAME", "town_overview.png")
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
town = [a for a in eas.get_all_level_actors() if a.get_class().get_name() == "OWSpriteTown"][0]
m = town.get_component_by_class(unreal.IsoTileMapComponent)
size, margin = m.get_editor_property("size"), 3
ROT = unreal.Rotator(roll=0, pitch=-30, yaw=45)
FWD, R, U = ROT.get_forward_vector(), ROT.get_right_vector(), ROT.get_up_vector()
pts = []
for x in (-margin, size.x + margin):
    for y in (-margin, size.y + margin):
        for z in (0.0, 700.0):
            pts.append(unreal.Vector(x * 100.0, y * 100.0, z))
us, vs = [p.dot(R) for p in pts], [p.dot(U) for p in pts]
cm_per_px = 100.0 * math.sqrt(2.0) / px_per_m
w = int((max(us) - min(us)) / cm_per_px) // 2 * 2
h = int((max(vs) - min(vs)) / cm_per_px) // 2 * 2
centre = R * ((max(us) + min(us)) * 0.5) + U * ((max(vs) + min(vs)) * 0.5)
cap = eas.spawn_actor_from_class(unreal.SceneCapture2D, centre - FWD * 20000.0, ROT, transient=True)
c = cap.get_component_by_class(unreal.SceneCaptureComponent2D)
c.set_editor_property("projection_type", unreal.CameraProjectionMode.ORTHOGRAPHIC)
c.set_editor_property("ortho_width", w * cm_per_px)
c.set_editor_property("capture_every_frame", False)
c.set_editor_property("capture_source", unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR)
pp = unreal.PostProcessSettings()
for k, v in (("auto_exposure_method", unreal.AutoExposureMethod.AEM_MANUAL), ("auto_exposure_bias", 0.0),
             ("auto_exposure_apply_physical_camera_exposure", False), ("bloom_intensity", 0.0), ("vignette_intensity", 0.0)):
    pp.set_editor_property("override_" + k, True)
    pp.set_editor_property(k, v)
post = unreal.EditorAssetLibrary.load_asset("/Game/Sprites/Mat/M_SpritePost")
pp.set_editor_property("weighted_blendables", unreal.WeightedBlendables([unreal.WeightedBlendable(1.0, post)]))
c.set_editor_property("post_process_settings", pp)
c.set_editor_property("post_process_blend_weight", 1.0)
rt = unreal.RenderingLibrary.create_render_target2d(world, w, h, globals().get("OV_FMT", unreal.TextureRenderTargetFormat.RTF_RGBA8))
c.set_editor_property("texture_target", rt)
c.capture_scene()
c.capture_scene()
d = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir() + "Captures")
unreal.RenderingLibrary.export_render_target(world, rt, d, out_name)
cap.destroy_actor()
print("overview", w, h, d + "/" + out_name)
