CAP_PIE=False
CAP_NAME="td_wide"
CAP_LOC=(0, 7200, 9000)
CAP_ROT=(-52, -90, 0)
CAP_FOV=55.0
# Off-screen capture of the level from the game camera pose (works even when the editor is in background).
# Usage via ue_exec: set CAP_NAME / CAP_LOC / CAP_ROT / CAP_PIE before exec, or use defaults.
import unreal

name = globals().get("CAP_NAME", "td_view")
loc = globals().get("CAP_LOC", (0, 2517, 2837))
rot = globals().get("CAP_ROT", (-52, -90, 0))
use_pie = globals().get("CAP_PIE", False)
fov = globals().get("CAP_FOV", 42.0)

ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
world = ues.get_game_world() if use_pie else ues.get_editor_world()
if world is None:
    world = ues.get_editor_world()

if use_pie:
    cap = unreal.EditorLevelLibrary.spawn_actor_from_class(unreal.SceneCapture2D, unreal.Vector(*loc), unreal.Rotator(roll=rot[2], pitch=rot[0], yaw=rot[1]))
else:
    cap = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).spawn_actor_from_class(unreal.SceneCapture2D, unreal.Vector(*loc), unreal.Rotator(roll=rot[2], pitch=rot[0], yaw=rot[1]), transient=True)
comp = cap.get_component_by_class(unreal.SceneCaptureComponent2D)
rt = unreal.RenderingLibrary.create_render_target2d(world, 1600, 900, unreal.TextureRenderTargetFormat.RTF_RGBA8_SRGB)
comp.set_editor_property("texture_target", rt)
comp.set_editor_property("capture_source", unreal.SceneCaptureSource.SCS_FINAL_TONE_CURVE_HDR)
comp.set_editor_property("fov_angle", fov)
comp.set_editor_property("capture_every_frame", False)
comp.set_editor_property("always_persist_rendering_state", True)

# Copy the level's post-process volume so exposure/bloom match the game.
for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.PostProcessVolume):
    comp.set_editor_property("post_process_settings", a.get_editor_property("settings"))
    comp.set_editor_property("post_process_blend_weight", 1.0)
    break

comp.capture_scene()
comp.capture_scene()  # second pass lets temporal effects / lumen settle a bit
out_dir = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir() + "Captures")
unreal.RenderingLibrary.export_render_target(world, rt, out_dir, name + ".png")
cap.destroy_actor()
print("captured", out_dir + "/" + name + ".png")
