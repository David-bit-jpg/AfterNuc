# Upgrades M_TD_Atlas in place: base darkening (fake ground AO) and per-instance brightness variation.
import unreal
MEL = unreal.MaterialEditingLibrary
m = unreal.load_asset("/Game/TD/Materials/M_TD_Atlas")
mul = MEL.get_material_property_input_node(m, unreal.MaterialProperty.MP_BASE_COLOR)  # Tex * Tint
def expr(cls, x, y, **p):
    e = MEL.create_material_expression(m, cls, x, y)
    for k, v in p.items(): e.set_editor_property(k, v)
    return e
if not any(isinstance(e, unreal.MaterialExpressionPerInstanceRandom) for e in []):
    wp = expr(unreal.MaterialExpressionWorldPosition, -700, 600)
    z = expr(unreal.MaterialExpressionComponentMask, -550, 600, r=False, g=False, b=True, a=False)
    MEL.connect_material_expressions(wp, "", z, "")
    dz = expr(unreal.MaterialExpressionDivide, -420, 600)
    MEL.connect_material_expressions(z, "", dz, "A")
    MEL.connect_material_expressions(expr(unreal.MaterialExpressionConstant, -550, 680, r=170.0), "", dz, "B")
    sat = expr(unreal.MaterialExpressionSaturate, -300, 600)
    MEL.connect_material_expressions(dz, "", sat, "")
    ao = expr(unreal.MaterialExpressionLinearInterpolate, -180, 600)
    MEL.connect_material_expressions(expr(unreal.MaterialExpressionConstant, -300, 680, r=0.62), "", ao, "A")
    MEL.connect_material_expressions(expr(unreal.MaterialExpressionConstant, -300, 740, r=1.0), "", ao, "B")
    MEL.connect_material_expressions(sat, "", ao, "Alpha")
    rnd = expr(unreal.MaterialExpressionPerInstanceRandom, -300, 820)
    var = expr(unreal.MaterialExpressionLinearInterpolate, -180, 820)
    MEL.connect_material_expressions(expr(unreal.MaterialExpressionConstant, -300, 880, r=0.9), "", var, "A")
    MEL.connect_material_expressions(expr(unreal.MaterialExpressionConstant, -300, 940, r=1.08), "", var, "B")
    MEL.connect_material_expressions(rnd, "", var, "Alpha")
    f1 = expr(unreal.MaterialExpressionMultiply, -60, 500)
    MEL.connect_material_expressions(mul, "", f1, "A")
    MEL.connect_material_expressions(ao, "", f1, "B")
    f2 = expr(unreal.MaterialExpressionMultiply, 60, 520)
    MEL.connect_material_expressions(f1, "", f2, "A")
    MEL.connect_material_expressions(var, "", f2, "B")
    MEL.connect_material_property(f2, "", unreal.MaterialProperty.MP_BASE_COLOR)
MEL.recompile_material(m)
unreal.EditorAssetLibrary.save_loaded_asset(m)
print("atlas upgraded")
