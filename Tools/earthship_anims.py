# Copies the engine's own Mannequin moves (MoverExamples plugin: vault, hang, crouch) into the project, on our skeleton.
#   UnrealEditor-Cmd UE5Game.uproject -run=pythonscript -script=.../earthship_anims.py -EnablePlugins=MoverExamples
import unreal as E
L = E.EditorAssetLibrary
E.AssetRegistryHelpers.get_asset_registry().scan_paths_synchronous(["/MoverExamples", "/Game/Characters", "/Game/Earth"], True)
SK = L.load_asset("/Game/Characters/Mannequins/Meshes/SK_Mannequin")
for n in ("VaultOver", "MM_Zipline_Loop", "MM_Unarmed_Crouch_Idle", "MM_Unarmed_Crouch_Walk_Fwd", "MM_Unarmed_Crouch_Walk_Bwd", "MM_Unarmed_Crouch_Walk_Left", "MM_Unarmed_Crouch_Walk_Right"):
    d = "/Game/Earth/Anim/" + n
    if not L.does_asset_exist(d):
        L.duplicate_asset("/MoverExamples/Characters/Mannequins/Animations/Manny/" + n, d)
    a = L.load_asset(d)
    E.OWMoleman.fit_anim(a, SK)
    if n == "VaultOver":
        a.set_editor_property("enable_root_motion", False)
        a.set_editor_property("force_root_lock", True)
    L.save_loaded_asset(a, False)
    print("ANIM", n, a.get_play_length())
