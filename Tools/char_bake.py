# Bakes the player sprite frames, one frame per call (the pose needs an editor tick between posing and capturing).
# Drive it from a shell loop: run until it prints DONE. Frames: char_<anim>_<dir>_<frame>, dir 0..7 = facing yaw dir*45.
import unreal

if "CB_STATE" not in globals() or globals().get("CB_RESET"):
    exec(open(r"D:\GameDev\UE5Game\Tools\sprite_bake.py", encoding="utf-8").read().split("setup_level()\nif")[0])
    setup_level()  # bake level with the bake lights; without it frames come out black
    base = "/Game/Characters/Mannequins/Anims/Unarmed/"
    ANIMS = [("idle", base + "MM_Idle", 4), ("walk", base + "Walk/MF_Unarmed_Walk_Fwd", 8), ("run", base + "Jog/MF_Unarmed_Jog_Fwd", 8)]
    JOBS = [(n, p, d, f, k) for (n, p, k) in ANIMS for d in range(8) for f in range(k)]
    if globals().get("CB_ONLY"):   # e.g. CB_ONLY = ["idle_0_"]: rebake just those frames
        JOBS = [j for j in JOBS if any(f"{j[0]}_{j[2]}_{j[3]}".startswith(o) for o in CB_ONLY)]
    actor = eas.spawn_actor_from_class(unreal.SkeletalMeshActor, unreal.Vector(0, 0, 0), unreal.Rotator(), transient=True)
    comp = actor.skeletal_mesh_component
    comp.set_skinned_asset_and_update(EAL.load_asset("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple"))
    # Outfit sets: CB_PREFIX picks the frame prefix and colours (char = survivor, haz = hazmat suit, mut = mutant).
    PREFIX = globals().get("CB_PREFIX", "char")
    # Textured outfits (real fabric / leather surfaces, same as the props): (name, surface, colour) per material slot.
    OUTFITS = {"char": (("Out_Jeans", "Denim", (0.2, 0.3, 0.42)), ("Out_Jacket", "Leather", (0.26, 0.16, 0.09))),
               "haz": (("Out_Haz", "Fabric", (0.85, 0.64, 0.08)), ("Out_Haz2", "Fabric", (0.78, 0.6, 0.1))),
               "mut": (("Out_Mut", "Leather", (0.3, 0.36, 0.24)), ("Out_Mut2", "Leather", (0.36, 0.27, 0.25)))}
    (n0, s0, c0), (n1, s1, c1) = OUTFITS[PREFIX]
    comp.set_material(0, textured(n0, s0, c0))
    comp.set_material(1, textured(n1, s1, c1))
    # Load the outfit textures before the first frame, or the first animation bakes untextured grey.
    warm_textures([textured(n0, s0, c0), textured(n1, s1, c1)])
    if PREFIX == "mut":
        actor.set_actor_scale3d(unreal.Vector(1.12, 1.12, 1.05))
    comp.set_animation_mode(unreal.AnimationMode.ANIMATION_SINGLE_NODE)
    CB_STATE = {"i": 0, "posed": -1}
    CB_RESET = False


def pose(job):
    name, path, d, f, k = job
    anim = EAL.load_asset(path)
    comp.set_animation(anim)
    comp.set_play_rate(0.0)
    comp.set_position(anim.get_play_length() * f / k, False)
    # Models face +Y? The template mannequin faces +Y in mesh space, so subtract 90 to get facing yaw d*45.
    actor.set_actor_rotation(unreal.Rotator(roll=0, pitch=0, yaw=d * 45.0 - 90.0), False)


i = CB_STATE["i"]
if i >= len(JOBS):
    print("DONE")
elif CB_STATE["posed"] != i:
    pose(JOBS[i])
    CB_STATE["posed"] = i
    print("posed", i)
else:
    name, path, d, f, k = JOBS[i]
    capture(f"{PREFIX}_{name}_{d}_{f}", [actor], unreal.Vector(0, 0, 0), destroy=False)
    CB_STATE["i"] = i + 1
    print("captured", i, len(JOBS))
