# Isometric (2:1 dimetric, orthographic) captures of the town. Set TSHOTS = [(name, target_xyz, ortho_width, w, h, pixel)] first.
import unreal
shots = globals().get("TSHOTS", [("town_iso", (0, 0, 0), 5000.0, 1600, 900, False)])
ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
world = ues.get_game_world() or ues.get_editor_world()
out_dir = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir() + "Captures")
pp = None
for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.PostProcessVolume):
    pp = a.get_editor_property("settings"); break
pix = unreal.load_asset(globals().get("PIX_MAT", "/Game/World/Materials/M_OW_PixelPost"))
rot = unreal.Rotator(roll=0, pitch=-30, yaw=45)
fwd = rot.get_forward_vector()
for name, tgt, width, w, h, pixel in shots:
    loc = unreal.Vector(*tgt) - fwd * 6000.0
    cap = eas.spawn_actor_from_class(unreal.SceneCapture2D, loc, rot, transient=True)
    c = cap.get_component_by_class(unreal.SceneCaptureComponent2D)
    rt = unreal.RenderingLibrary.create_render_target2d(world, w, h, unreal.TextureRenderTargetFormat.RTF_RGBA8_SRGB)
    c.set_editor_property("texture_target", rt)
    # FinalColorLDR runs the full post chain, including after-tonemap blendables (the pixel pass).
    c.set_editor_property("capture_source", unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR if pixel else unreal.SceneCaptureSource.SCS_FINAL_TONE_CURVE_HDR)
    c.set_editor_property("capture_every_frame", False)
    c.set_editor_property("projection_type", unreal.CameraProjectionMode.ORTHOGRAPHIC)
    c.set_editor_property("ortho_width", width)
    s = unreal.PostProcessSettings() if pp is None else pp
    if pixel and pix:
        wb = unreal.WeightedBlendables()
        wb.set_editor_property("array", [unreal.WeightedBlendable(weight=1.0, object=pix)])
        s.set_editor_property("weighted_blendables", wb)
        s.set_editor_property("override_bloom_intensity", True); s.set_editor_property("bloom_intensity", 0.0)
    else:
        s.set_editor_property("weighted_blendables", unreal.WeightedBlendables())
    c.set_editor_property("post_process_settings", s)
    c.set_editor_property("post_process_blend_weight", 1.0)
    c.capture_scene(); c.capture_scene()
    unreal.RenderingLibrary.export_render_target(world, rt, out_dir, name + ".png")
    cap.destroy_actor()
    print("captured", name)
