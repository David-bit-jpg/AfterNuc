# Step-based scripted play-test. Run with STEP set: "start", "build", "wave", "capture", "status", "stop".
import unreal

STEP = globals().get("STEP", "status")
les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)


def game():
    w = ues.get_game_world()
    if not w:
        return None, None
    return w, unreal.GameplayStatics.get_game_mode(w)


if STEP == "start":
    les.editor_request_begin_play()
    print("PIE requested")
elif STEP == "stop":
    les.editor_request_end_play()
    print("PIE stop requested")
else:
    w, gm = game()
    if not gm:
        print("no PIE world")
    else:
        if STEP == "build":
            slots = sorted(unreal.GameplayStatics.get_all_actors_of_class(w, unreal.TDBuildSlot), key=lambda s: s.get_actor_location().x)
            plan = [unreal.TDTowerType.ARCHER, unreal.TDTowerType.CANNON, unreal.TDTowerType.MAGE, unreal.TDTowerType.ARCHER]
            for s, t in zip(slots[1:5], plan):
                print("build", t, gm.try_build(s, t))
        elif STEP == "wave":
            gm.call_next_wave()
        elif STEP == "capture":
            print(gm.debug_capture(globals().get("CAP_FILE", "pie"), 1600, 900))
        enemies = unreal.GameplayStatics.get_all_actors_of_class(w, unreal.TDEnemy)
        towers = unreal.GameplayStatics.get_all_actors_of_class(w, unreal.TDTower)
        print(f"phase={gm.get_phase()} wave={gm.get_wave_number()}/{gm.get_wave_count()} gold={gm.get_gold()} lives={gm.get_lives()} enemies={len(enemies)} towers={len(towers)}")
