# Builds Sprite_Town: the 2D sprite town (AOWSpriteTown) and the sprite survivor game mode. Sprites are unlit, so no lights.
import unreal
MAP = "/Game/Sprites/Maps/Sprite_Town"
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
town = eas.spawn_actor_from_class(unreal.OWSpriteTown, unreal.Vector(0, 0, 0), unreal.Rotator())
town.set_actor_label("SpriteTown")
town.rebuild()
ps = eas.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(2350, 3450, 120), unreal.Rotator())
ues.get_editor_world().get_world_settings().set_editor_property("default_game_mode", unreal.OWSpriteGameMode)
les.save_current_level()
print("sprite town ok")
