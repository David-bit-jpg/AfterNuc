# Exports the sprite town's layout (floor kind, walkable, building index per cell) to Saved/Captures/town_map.json,
# for drawing a plan map outside the engine. Run in the editor with the Sprite_Town level open.
import json
import unreal

eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
town = [a for a in eas.get_all_level_actors() if a.get_class().get_name() == "OWSpriteTown"][0]
m = town.get_component_by_class(unreal.IsoTileMapComponent)
size = m.get_editor_property("size")
W, H = size.x, size.y
floors, walk, bld = [], [], []
kinds = {}
for y in range(H):
    for x in range(W):
        k = str(m.get_floor(x, y))
        floors.append(kinds.setdefault(k, len(kinds)))
        walk.append(1 if m.is_walkable_cell(x, y) else 0)
        bld.append(m.find_building_at(unreal.Vector(x * 100 + 50, y * 100 + 50, 50)))
out = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir() + "Captures/town_map.json")
with open(out, "w") as f:
    json.dump({"w": W, "h": H, "kinds": list(kinds), "floor": floors, "walk": walk, "bld": bld}, f)
print("map", W, H, kinds, out)
