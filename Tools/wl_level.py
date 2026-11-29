# Builds /Game/Wasteland/Maps/Wasteland: the post-nuclear template world (AWLWorld) with the wasteland game mode.
# The player starts inside the bunker. Sprites are unlit, so no lights.
import unreal
MAP = "/Game/Wasteland/Maps/Wasteland"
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
world = eas.spawn_actor_from_class(unreal.WLWorld, unreal.Vector(0, 0, 0), unreal.Rotator())
world.set_actor_label("Wasteland")
world.rebuild()
eas.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(1650, 8450, 120), unreal.Rotator())
ues.get_editor_world().get_world_settings().set_editor_property("default_game_mode", unreal.WLGameMode)
les.save_current_level()
print("wasteland ok")
