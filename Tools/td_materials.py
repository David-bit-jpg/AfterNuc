# Creates the three master materials used by the tower-defense template.
import unreal

MEL = unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
FOLDER = "/Game/TD/Materials"


def new_material(name):
    path = f"{FOLDER}/{name}"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        mat = unreal.EditorAssetLibrary.load_asset(path)
        MEL.delete_all_material_expressions(mat)
        return mat
    return tools.create_asset(name, FOLDER, unreal.Material, unreal.MaterialFactoryNew())


def expr(mat, cls, x, y, **props):
    e = MEL.create_material_expression(mat, cls, x, y)
    for k, v in props.items():
        e.set_editor_property(k, v)
    return e


def const(mat, v, x, y):
    return expr(mat, unreal.MaterialExpressionConstant, x, y, r=v)


def finish(mat):
    MEL.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)


# --- M_TD_Solid: per-component colour via MID parameters -------------------------------------
m = new_material("M_TD_Solid")
color = expr(m, unreal.MaterialExpressionVectorParameter, -600, 0, parameter_name="Color", default_value=unreal.LinearColor(0.5, 0.5, 0.5, 1))
emis = expr(m, unreal.MaterialExpressionScalarParameter, -600, 200, parameter_name="Emissive", default_value=0.0)
mul = expr(m, unreal.MaterialExpressionMultiply, -300, 200)
MEL.connect_material_expressions(color, "", mul, "A")
MEL.connect_material_expressions(emis, "", mul, "B")
MEL.connect_material_property(color, "", unreal.MaterialProperty.MP_BASE_COLOR)
MEL.connect_material_property(mul, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
MEL.connect_material_property(const(m, 0.78, -300, 350), "", unreal.MaterialProperty.MP_ROUGHNESS)
MEL.connect_material_property(const(m, 0.35, -300, 450), "", unreal.MaterialProperty.MP_SPECULAR)
finish(m)

# --- M_TD_Instanced: colour from per-instance custom data (R,G,B,Emissive) --------------------
m = new_material("M_TD_Instanced")
cd = [expr(m, unreal.MaterialExpressionPerInstanceCustomData, -900, i * 120, data_index=i) for i in range(4)]
rg = expr(m, unreal.MaterialExpressionAppendVector, -650, 60)
MEL.connect_material_expressions(cd[0], "", rg, "A")
MEL.connect_material_expressions(cd[1], "", rg, "B")
rgb = expr(m, unreal.MaterialExpressionAppendVector, -450, 120)
MEL.connect_material_expressions(rg, "", rgb, "A")
MEL.connect_material_expressions(cd[2], "", rgb, "B")
emul = expr(m, unreal.MaterialExpressionMultiply, -250, 300)
MEL.connect_material_expressions(rgb, "", emul, "A")
MEL.connect_material_expressions(cd[3], "", emul, "B")
MEL.connect_material_property(rgb, "", unreal.MaterialProperty.MP_BASE_COLOR)
MEL.connect_material_property(emul, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
MEL.connect_material_property(const(m, 0.82, -250, 450), "", unreal.MaterialProperty.MP_ROUGHNESS)
MEL.connect_material_property(const(m, 0.3, -250, 550), "", unreal.MaterialProperty.MP_SPECULAR)
m.set_editor_property("used_with_instanced_static_meshes", True)
finish(m)

# --- M_TD_Ground: two-tone meadow with large and small noise patches -------------------------
m = new_material("M_TD_Ground")
wp = expr(m, unreal.MaterialExpressionWorldPosition, -1200, 0)
big = expr(m, unreal.MaterialExpressionNoise, -900, -100, scale=0.0007, levels=3, output_min=0.0, output_max=1.0)
small = expr(m, unreal.MaterialExpressionNoise, -900, 200, scale=0.006, levels=2, output_min=0.0, output_max=1.0)
MEL.connect_material_expressions(wp, "", big, "Position")
MEL.connect_material_expressions(wp, "", small, "Position")
dark = expr(m, unreal.MaterialExpressionConstant3Vector, -700, -300, constant=unreal.LinearColor(0.055, 0.12, 0.03, 1))
light = expr(m, unreal.MaterialExpressionConstant3Vector, -700, -180, constant=unreal.LinearColor(0.10, 0.19, 0.045, 1))
dry = expr(m, unreal.MaterialExpressionConstant3Vector, -700, 380, constant=unreal.LinearColor(0.17, 0.19, 0.07, 1))
l1 = expr(m, unreal.MaterialExpressionLinearInterpolate, -450, -150)
MEL.connect_material_expressions(dark, "", l1, "A")
MEL.connect_material_expressions(light, "", l1, "B")
MEL.connect_material_expressions(big, "", l1, "Alpha")
# small patches of drier grass
pw = expr(m, unreal.MaterialExpressionPower, -650, 200)
MEL.connect_material_expressions(small, "", pw, "Base")
MEL.connect_material_expressions(const(m, 6.0, -800, 320), "", pw, "Exp")
l2 = expr(m, unreal.MaterialExpressionLinearInterpolate, -250, 50)
MEL.connect_material_expressions(l1, "", l2, "A")
MEL.connect_material_expressions(dry, "", l2, "B")
pw_half = expr(m, unreal.MaterialExpressionMultiply, -450, 260)
MEL.connect_material_expressions(pw, "", pw_half, "A")
MEL.connect_material_expressions(const(m, 0.45, -600, 360), "", pw_half, "B")
MEL.connect_material_expressions(pw_half, "", l2, "Alpha")
MEL.connect_material_property(l2, "", unreal.MaterialProperty.MP_BASE_COLOR)
MEL.connect_material_property(const(m, 0.95, -250, 300), "", unreal.MaterialProperty.MP_ROUGHNESS)
MEL.connect_material_property(const(m, 0.2, -250, 400), "", unreal.MaterialProperty.MP_SPECULAR)
finish(m)

print("materials ok")
