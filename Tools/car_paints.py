# Muted, period-correct paint variants for parked cars: MI_Paint_<i> children of the template car paints.
import unreal
MEL = unreal.MaterialEditingLibrary
EAL = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
COLORS = [(0.55, 0.55, 0.53), (0.12, 0.13, 0.15), (0.42, 0.08, 0.06), (0.08, 0.16, 0.30), (0.62, 0.60, 0.52), (0.18, 0.24, 0.17), (0.75, 0.74, 0.70), (0.30, 0.22, 0.14)]
for base, param, folder in [("/Game/ConceptCar/Car/Assets/MI_CarPaint", "PaintColor", "/Game/ConceptCar/Car/Assets"), ("/Game/Vehicles/SportsCar/Materials/MI_SportsCarBody", "Paint Tint", "/Game/Vehicles/SportsCar/Materials")]:
    parent = EAL.load_asset(base)
    for i, c in enumerate(COLORS):
        name = f"MI_Paint_{i}"
        p = f"{folder}/{name}"
        mi = EAL.load_asset(p) if EAL.does_asset_exist(p) else tools.create_asset(name, folder, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        MEL.set_material_instance_parent(mi, parent)
        MEL.set_material_instance_vector_parameter_value(mi, param, unreal.LinearColor(*c, 1))
        EAL.save_loaded_asset(mi)
print("paints ok")
