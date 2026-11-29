# Puts the hand-editable pixel tiles (Art/PixelTex/tiles/*.png, 64 px = 1 m, shared palette) on the 3D models.
# Three steps, driven by pixel_materials.ps1:
#   PXM_STEP = "scan"  (editor):  for every material on /Game/Pixel3D/Meshes + the character outfit, record which
#                                 surface it is, its model, its colour and its base texture (exported for colour
#                                 averaging) -> Saved/PixelTexWork/slots.json
#   pixel_tints.py     (python):  choose a tile per material and a tint that keeps the original average colour
#                                 -> Saved/PixelTexWork/map.json
#   PXM_STEP = "apply" (editor):  import the tiles, build one pixel material per source material, assign them.
# Every surface uses world-space projection at 64 px / m (consistent pixel size everywhere); foliage keeps its
# original cut-out shape as a mask; the character uses its UVs (world projection would swim on a moving body).
import json
import os
import unreal

EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
STEP = globals().get("PXM_STEP", "scan")
ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
TILES = os.path.join(ROOT, "Art", "PixelTex", "tiles")
WORK = os.path.join(ROOT, "Saved", "PixelTexWork")
F = "/Game/Pixel3D"
KEEP_WORDS = ("glass", "Glass", "LCD", "Lights", "bulb", "Flag", "Screen", "screen")
MASTER_VERSION = 7
CHAR = {"Char0": "/Game/Sprites/Mat/MI_TX_Out_Jeans", "Char1": "/Game/Sprites/Mat/MI_TX_Out_Jacket"}


def chain(mi):
    out = []
    while mi:
        out.append(mi)
        mi = mi.get_editor_property("parent") if isinstance(mi, unreal.MaterialInstance) else None
    return out


def resolve(mi):
    tex = surf = None
    tint = None
    factor = None
    masked = False
    for m in chain(mi):
        n = m.get_name()
        if surf is None and n.startswith("MI_Real_"):
            surf = n[len("MI_Real_"):].replace("_Bake", "")
        if isinstance(m, unreal.MaterialInstance):
            for v in m.texture_parameter_values:
                if tex is None and str(v.parameter_info.name) in ("BaseTex", "BaseColorTexture") and v.parameter_value:
                    tex = v.parameter_value
            for v in m.vector_parameter_values:
                pn, c = str(v.parameter_info.name), v.parameter_value
                if tint is None and pn in ("SurfaceTint", "Paint Tint", "Tint"):
                    tint = [c.r, c.g, c.b]
                if factor is None and pn == "BaseColorFactor":
                    factor = [c.r, c.g, c.b]
            if "Mask" in n or "Blend" in n:
                masked = True
        elif isinstance(m, unreal.Material) and m.get_editor_property("blend_mode") in (unreal.BlendMode.BLEND_MASKED, unreal.BlendMode.BLEND_TRANSLUCENT):
            masked = True
    return tex, surf, tint, factor, masked


def export_png(tex):
    os.makedirs(os.path.join(WORK, "src"), exist_ok=True)
    out = os.path.join(WORK, "src", tex.get_name() + ".png")
    if not os.path.exists(out):
        t = unreal.AssetExportTask()
        t.object, t.filename, t.automated, t.prompt, t.replace_identical = tex, out, True, False, True
        t.exporter = unreal.TextureExporterPNG()
        unreal.Exporter.run_asset_export_task(t)
    return out if os.path.exists(out) else None


def slots():
    for p in EAL.list_assets(f"{F}/Meshes"):
        m = EAL.load_asset(p.split(".")[0])
        for i, sl in enumerate(m.static_materials):
            yield m, i, sl.material_interface


if STEP == "scan":
    os.makedirs(WORK, exist_ok=True)
    prev = json.load(open(os.path.join(WORK, "slots.json"))) if os.path.exists(os.path.join(WORK, "slots.json")) else {}
    out = {}
    for mesh, i, mi in slots():
        if not mi:
            continue
        name = mi.get_name()
        if name.startswith("MI_Px_"):            # already converted: keep what the first scan recorded
            key = name[len("MI_Px_"):]
            if key in prev:
                out[key] = prev[key]
            continue
        if any(w in name for w in KEEP_WORDS):
            continue
        tex, surf, tint, factor, masked = resolve(mi)
        out[name] = {"path": mi.get_path_name(), "mesh": mesh.get_name(), "surf": surf, "tint": tint, "factor": factor,
                     "masked": masked, "src": export_png(tex) if tex else None}
    for cname, path in CHAR.items():
        tex, surf, tint, factor, masked = resolve(EAL.load_asset(path))
        out[cname] = {"path": path, "mesh": "CHARACTER", "surf": surf, "tint": tint, "factor": None, "masked": False,
                      "src": export_png(tex) if tex else None}
    json.dump(out, open(os.path.join(WORK, "slots.json"), "w"), indent=1)
    print(f"scan: {len(out)} materials")


def vision_assets():
    """Fixed textures the vision component draws into + the parameter collection for its numbers (3D version)."""
    d = f"{F}/Vision"
    out = {}
    for n, fmt in (("RT_Vis", unreal.TextureRenderTargetFormat.RTF_R16F), ("RT_Seen", unreal.TextureRenderTargetFormat.RTF_R16F), ("RT_Int", unreal.TextureRenderTargetFormat.RTF_R16F)):
        p = f"{d}/{n}"
        rt = EAL.load_asset(p) if EAL.does_asset_exist(p) else tools.create_asset(n, d, unreal.TextureRenderTarget2D, unreal.TextureRenderTargetFactoryNew())
        rt.set_editor_property("render_target_format", fmt)
        rt.set_editor_property("size_x", 64); rt.set_editor_property("size_y", 64)
        rt.set_editor_property("clear_color", unreal.LinearColor(0, 0, 0, 1))
        rt.set_editor_property("address_x", unreal.TextureAddress.TA_CLAMP); rt.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)
        rt.set_editor_property("filter", unreal.TextureFilter.TF_NEAREST if n == "RT_Int" else unreal.TextureFilter.TF_BILINEAR)
        EAL.save_loaded_asset(rt)
        out[n] = rt
    p = f"{d}/MPC_PixelVision"
    if EAL.does_asset_exist(p):
        out["MPC"] = EAL.load_asset(p)   # keep it (and its parameter ids) once made
        return out
    mpc = tools.create_asset("MPC_PixelVision", d, unreal.MaterialParameterCollection, unreal.MaterialParameterCollectionFactoryNew())
    params = []
    for n, v in (("MapMinX", 0.0), ("MapMinY", 0.0), ("MapSizeX", 10000.0), ("MapSizeY", 10000.0), ("OutDim", 0.55), ("MemDim", 0.35), ("HidDim", 0.0), ("VisOn", 0.0), ("CurBld", 0.0)):
        cp = unreal.CollectionScalarParameter()
        cp.set_editor_property("parameter_name", n); cp.set_editor_property("default_value", v)
        params.append(cp)
    mpc.set_editor_property("scalar_parameters", params)
    EAL.save_loaded_asset(mpc)
    out["MPC"] = mpc
    return out


VISION_CODE = """
// Line-of-sight light (same rules as the sprite version). Vertical faces sample 20 cm out along their normal, so a
// wall takes the light of the side it faces: outer faces read outdoors, inner faces read their room.
if (VisOn < 0.5 || NoVis > 0.5) return 1.0;
float2 nxy = N.xy;
float2 p = WP.xy + (length(nxy) > 0.5 ? normalize(nxy) * 20.0 : float2(0, 0));
float2 m = (p - float2(MinX, MinY)) / float2(SizeX, SizeY);
float v = saturate(Texture2DSampleLevel(VisT, VisTSampler, m, 0).r);
float s = saturate(Texture2DSampleLevel(SeenT, SeenTSampler, m, 0).r);
float bid = round(Texture2DSampleLevel(IntT, IntTSampler, m, 0).r * 255.0);
float ins = bid > 0.5 ? 1.0 : 0.0;
float memK = abs(bid - CurBld) < 0.5 ? 1.0 : 0.0;     // memory only inside the house the player is in
float outL = lerp(OutDim, 1.0, v);
float inL = lerp(max(HidDim, s * MemDim * memK), 1.0, v);
return lerp(outL, inL, ins);"""


def master(name, kind):
    """kind: world | worldmask (colour from the tile, cut-out from the model's own texture alpha) | uv."""
    # Versioned: a material that is loaded and in use (the character holds M_PixelUV) cannot have its graph
    # deleted (engine assert), so a shader change gets a new asset (bump MASTER_VERSION) instead of an in-place rebuild.
    name = f"{name}_v{MASTER_VERSION}"
    p = f"{F}/Mat/{name}"
    if EAL.does_asset_exist(p):
        return EAL.load_asset(p)
    m = tools.create_asset(name, f"{F}/Mat", unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT if kind == "glass" else (unreal.BlendMode.BLEND_MASKED if kind == "worldmask" else unreal.BlendMode.BLEND_OPAQUE))
    if kind == "glass":   # see-through stand-in for hidden walls: lit per pixel like the opaque walls
        try:
            m.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
        except Exception:
            pass
    m.set_editor_property("two_sided", kind == "worldmask")
    m.set_editor_property("used_with_instanced_static_meshes", True)
    m.set_editor_property("used_with_skeletal_mesh", True)

    def node(cls, x, y, **kw):
        e = MEL.create_material_expression(m, cls, x, y)
        for k, v in kw.items():
            e.set_editor_property(k, v)
        return e
    white = EAL.load_asset("/Engine/EngineResources/WhiteSquareTexture")
    tex = node(unreal.MaterialExpressionTextureObjectParameter, -1200, -200, parameter_name="Tex", texture=white)
    mask = node(unreal.MaterialExpressionTextureObjectParameter, -1200, -60, parameter_name="MaskTex", texture=white)
    sc = {n: node(unreal.MaterialExpressionScalarParameter, -1200, 80 + i * 70, parameter_name=n, default_value=d)
          for i, (n, d) in enumerate([("TexSize", 64.0), ("TileCm", 100.0), ("Tiling", 3.0)])}
    tint = node(unreal.MaterialExpressionVectorParameter, -1200, 320, parameter_name="Tint", default_value=unreal.LinearColor(1, 1, 1, 1))
    wp = node(unreal.MaterialExpressionWorldPosition, -1200, 420)
    nw = node(unreal.MaterialExpressionVertexNormalWS, -1200, 500)
    uv0 = node(unreal.MaterialExpressionTextureCoordinate, -1200, 580)
    c = node(unreal.MaterialExpressionCustom, -600, 0, output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    proj = """
float3 an = abs(N);
float2 p = (an.z >= an.x && an.z >= an.y) ? WP.xy : (an.x >= an.y ? float2(WP.y, -WP.z) : float2(WP.x, -WP.z));
float2 uv = p / TileCm;""" if kind != "uv" else "float2 uv = UV0 * Tiling;"
    c.set_editor_property("code", proj + """
// Crisp pixels without shimmer: snap to texel centres, blend across a texel border over exactly one screen pixel.
float2 sz = float2(TexSize, TexSize);
float2 px = uv * sz;
float2 fw = max(abs(ddx(px)) + abs(ddy(px)), 1e-4);
float2 seam = floor(px + 0.5);
px = seam + clamp((px - seam) / fw, -0.5, 0.5);
// Mip bias -1: floors seen at a slant are squashed ~1.5x vertically; stay on the full-res tile unless squashed > 2x.
float4 c = Texture2DSampleGrad(Tex, TexSampler, px / sz, ddx(uv) * 0.5, ddy(uv) * 0.5);
c.rgb *= Tint;
c.a = Texture2DSample(MaskTex, MaskTexSampler, UV0).a;
return c;""")
    ins = []
    for n in ["Tex", "MaskTex", "TexSize", "TileCm", "Tiling", "Tint", "WP", "N", "UV0"]:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", n)
        ins.append(ci)
    c.set_editor_property("inputs", ins)
    for n, e in [("Tex", tex), ("MaskTex", mask), ("Tint", tint), ("WP", wp), ("N", nw), ("UV0", uv0)] + list(sc.items()):
        MEL.connect_material_expressions(e, "", c, n)
    rgb = node(unreal.MaterialExpressionComponentMask, -300, 0, r=True, g=True, b=True, a=False)
    MEL.connect_material_expressions(c, "", rgb, "")
    light = None
    if kind != "uv":   # the character is always shown as is
        va = vision_assets()
        lc = node(unreal.MaterialExpressionCustom, -600, 700, output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT1, code=VISION_CODE)
        names = ["WP", "N", "VisT", "SeenT", "IntT", "MinX", "MinY", "SizeX", "SizeY", "OutDim", "MemDim", "HidDim", "VisOn", "CurBld", "NoVis"]
        lins = []
        for n in names:
            ci = unreal.CustomInput(); ci.set_editor_property("input_name", n); lins.append(ci)
        lc.set_editor_property("inputs", lins)
        MEL.connect_material_expressions(wp, "", lc, "WP")
        MEL.connect_material_expressions(nw, "", lc, "N")
        for i, (pin, rt) in enumerate((("VisT", "RT_Vis"), ("SeenT", "RT_Seen"), ("IntT", "RT_Int"))):
            MEL.connect_material_expressions(node(unreal.MaterialExpressionTextureObject, -900, 700 + i * 80, texture=va[rt]), "", lc, pin)
        for i, (pin, pn) in enumerate((("MinX", "MapMinX"), ("MinY", "MapMinY"), ("SizeX", "MapSizeX"), ("SizeY", "MapSizeY"), ("OutDim", "OutDim"),
                                       ("MemDim", "MemDim"), ("HidDim", "HidDim"), ("VisOn", "VisOn"), ("CurBld", "CurBld"))):
            # Binds by the collection's parameter id: the collection must not be rebuilt afterwards (vision_assets keeps it).
            MEL.connect_material_expressions(node(unreal.MaterialExpressionCollectionParameter, -900, 950 + i * 60, collection=va["MPC"], parameter_name=pn), "", lc, pin)
        MEL.connect_material_expressions(node(unreal.MaterialExpressionScalarParameter, -900, 1500, parameter_name="NoVis", default_value=0.0), "", lc, "NoVis")   # roofs set 1 on their own copies
        light = node(unreal.MaterialExpressionMultiply, -200, 0)
        MEL.connect_material_expressions(rgb, "", light, "A")
        MEL.connect_material_expressions(lc, "", light, "B")
        MEL.connect_material_property(light, "", unreal.MaterialProperty.MP_BASE_COLOR)
        spec = node(unreal.MaterialExpressionMultiply, -200, 330)
        MEL.connect_material_expressions(node(unreal.MaterialExpressionConstant, -400, 330, r=0.25), "", spec, "A")
        MEL.connect_material_expressions(lc, "", spec, "B")
        MEL.connect_material_property(spec, "", unreal.MaterialProperty.MP_SPECULAR)
    else:
        MEL.connect_material_property(rgb, "", unreal.MaterialProperty.MP_BASE_COLOR)
    if kind == "glass":
        # One seamless pane per wall: faces whose normal runs along the wall (the end faces where 1 m pieces meet) are
        # left out. Per-instance custom data 0 = wall direction (0 = along X, 1 = along Y), set by the 3D town.
        ax = node(unreal.MaterialExpressionPerInstanceCustomData, -700, 250, data_index=0)
        op = node(unreal.MaterialExpressionScalarParameter, -700, 330, parameter_name="Opacity", default_value=0.18)
        gc = node(unreal.MaterialExpressionCustom, -450, 250, output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT1,
                  code="float3 along = AxisY > 0.5 ? float3(0, 1, 0) : float3(1, 0, 0); return abs(dot(normalize(N), along)) > 0.7 ? 0.0 : Op;")
        gins = []
        for n in ("AxisY", "Op", "N"):
            ci = unreal.CustomInput(); ci.set_editor_property("input_name", n); gins.append(ci)
        gc.set_editor_property("inputs", gins)
        MEL.connect_material_expressions(ax, "", gc, "AxisY")
        MEL.connect_material_expressions(op, "", gc, "Op")
        MEL.connect_material_expressions(nw, "", gc, "N")
        MEL.connect_material_property(gc, "", unreal.MaterialProperty.MP_OPACITY)
    if kind == "worldmask":
        al = node(unreal.MaterialExpressionComponentMask, -300, 150, r=False, g=False, b=False, a=True)
        MEL.connect_material_expressions(c, "", al, "")
        MEL.connect_material_property(al, "", unreal.MaterialProperty.MP_OPACITY_MASK)
    MEL.connect_material_property(node(unreal.MaterialExpressionConstant, -300, 260, r=0.85), "", unreal.MaterialProperty.MP_ROUGHNESS)
    if kind == "uv":
        MEL.connect_material_property(node(unreal.MaterialExpressionConstant, -300, 330, r=0.25), "", unreal.MaterialProperty.MP_SPECULAR)
    MEL.recompile_material(m)
    EAL.save_loaded_asset(m)
    return m


def import_tile(name):
    t = unreal.AssetImportTask()
    t.filename = os.path.join(TILES, name + ".png")
    t.destination_path = f"{F}/Tex"
    t.destination_name = "T_Tile_" + name
    t.automated, t.replace_existing, t.save = True, True, False
    tools.import_asset_tasks([t])
    tex = EAL.load_asset(f"{F}/Tex/T_Tile_{name}")
    tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)   # exact palette colours
    tex.set_editor_property("srgb", True)
    tex.set_editor_property("filter", unreal.TextureFilter.TF_BILINEAR)   # the shader does the crisp snapping
    tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD)
    tex.set_editor_property("never_stream", True)
    EAL.save_loaded_asset(tex)
    return tex


if STEP == "apply":
    # Swap materials with nothing on screen that uses them: re-parenting materials a visible level is rendering trips a
    # render-thread assert. The sprite bake level holds no 3D pixel models.
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level("/Game/Sprites/Maps/SpriteBake")
    mp = json.load(open(os.path.join(WORK, "map.json")))
    slots_info = json.load(open(os.path.join(WORK, "slots.json")))
    M = {k: master(n, k) for k, n in (("world", "M_PixelWorld"), ("worldmask", "M_PixelWorldMasked"), ("uv", "M_PixelUV"), ("glass", "M_PixelGlass"))}
    variants = sorted(f[:-4] for f in os.listdir(TILES) if f.endswith(".png") and "_v" in f)
    tiles = {n: import_tile(n) for n in sorted({e["tile"] for e in mp.values()} | set(variants))}

    def make_mi(name, parent, tex, tint):
        p = f"{F}/Mat/{name}"
        mi = EAL.load_asset(p) if EAL.does_asset_exist(p) else tools.create_asset(name, f"{F}/Mat", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        MEL.set_material_instance_parent(mi, parent)
        MEL.set_material_instance_texture_parameter_value(mi, "Tex", tex)
        MEL.set_material_instance_scalar_parameter_value(mi, "TexSize", float(tex.blueprint_get_size_x()))
        MEL.set_material_instance_vector_parameter_value(mi, "Tint", unreal.LinearColor(*tint, 1))
        EAL.save_loaded_asset(mi)
        return mi
    made = {}
    for key, e in mp.items():
        name = "MI_Px_" + key
        p = f"{F}/Mat/{name}"
        mi = EAL.load_asset(p) if EAL.does_asset_exist(p) else tools.create_asset(name, f"{F}/Mat", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        kind = "uv" if key in CHAR else ("worldmask" if e["masked"] else "world")
        MEL.set_material_instance_parent(mi, M[kind])
        MEL.set_material_instance_texture_parameter_value(mi, "Tex", tiles[e["tile"]])
        MEL.set_material_instance_scalar_parameter_value(mi, "TexSize", float(tiles[e["tile"]].blueprint_get_size_x()))
        if kind == "worldmask":   # cut-out shape from the model's own texture
            src = unreal.load_object(None, slots_info[key]["path"])
            tex = resolve(src)[0] if src else None
            if tex:
                MEL.set_material_instance_texture_parameter_value(mi, "MaskTex", tex)
        MEL.set_material_instance_vector_parameter_value(mi, "Tint", unreal.LinearColor(*e["tint"], 1))
        EAL.save_loaded_asset(mi)
        made[key] = mi
    # See-through copies (MI_PxG_<source>) for hidden walls, and floor variants (MI_PxV_floor_<kind>_<n>) mixed per cell.
    for key, e in mp.items():
        if key not in CHAR and not e["masked"]:
            make_mi("MI_PxG_" + key, M["glass"], tiles[e["tile"]], e["tint"])
    nv = 0
    for kind in ("wood", "tile", "bath", "carpet", "concrete", "grass", "dirt", "asphalt", "sidewalk"):
        mesh = EAL.load_asset(f"{F}/Meshes/SM_floor_{kind}")
        src = mesh.static_materials[0].material_interface if mesh else None
        key = src.get_name()[len("MI_Px_"):] if src and src.get_name().startswith("MI_Px_") else (src.get_name() if src else None)
        if key not in mp:
            continue
        base = mp[key]["tile"]
        for v in [x for x in variants if x.startswith(base + "_v")]:
            make_mi(f"MI_PxV_floor_{kind}_{v.split('_v')[-1]}", M["world"], tiles[v], mp[key]["tint"])
            nv += 1
    print("floor variants:", nv)
    n = 0
    for mesh, i, mi in slots():
        if not mi:
            continue
        key = mi.get_name()[len("MI_Px_"):] if mi.get_name().startswith("MI_Px_") else mi.get_name()
        if key in made:
            mesh.set_material(i, made[key])
            n += 1
    EAL.save_directory(f"{F}/Meshes")
    print(f"apply: {len(tiles)} tiles, {len(made)} materials, {n} model slots")
