# Off-screen captures of the open world. Set CAP_SHOTS = [(name, loc, rot, fov_or_ortho_width, ortho), ...] before running.
import unreal

shots = globals().get("CAP_SHOTS", [("ow_overview", (0, 0, 40000), (-90, -90, 0), 25000.0, True)])
size = globals().get("CAP_SIZE", (1600, 900))
ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
world = ues.get_editor_world()
out_dir = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir() + "Captures")
pp = None
for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.PostProcessVolume):
    pp = a.get_editor_property("settings")
    break

for name, loc, rot, fov, ortho in shots:
    cap = eas.spawn_actor_from_class(unreal.SceneCapture2D, unreal.Vector(*loc), unreal.Rotator(roll=rot[2], pitch=rot[0], yaw=rot[1]), transient=True)
    c = cap.get_component_by_class(unreal.SceneCaptureComponent2D)
    w, h = (size[1], size[1]) if ortho else size
    rt = unreal.RenderingLibrary.create_render_target2d(world, w, h, unreal.TextureRenderTargetFormat.RTF_RGBA8_SRGB)
    c.set_editor_property("texture_target", rt)
    c.set_editor_property("capture_source", unreal.SceneCaptureSource.SCS_FINAL_TONE_CURVE_HDR)
    c.set_editor_property("capture_every_frame", False)
    if ortho:
        c.set_editor_property("projection_type", unreal.CameraProjectionMode.ORTHOGRAPHIC)
        c.set_editor_property("ortho_width", fov)
    else:
        c.set_editor_property("fov_angle", fov)
    if pp:
        c.set_editor_property("post_process_settings", pp)
        c.set_editor_property("post_process_blend_weight", 1.0)
    c.capture_scene()
    c.capture_scene()
    unreal.RenderingLibrary.export_render_target(world, rt, out_dir, name + ".png")
    cap.destroy_actor()
    print("captured", name)
