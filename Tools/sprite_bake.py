# Isometric sprite baker (Project Zomboid style): renders 3D pieces from a fixed 2:1 dimetric view at a fixed pixel scale.
# One grid cell = 100 cm = a 128x64 px diamond -> 1.1049 cm per pixel. Raw captures go to Saved/Sprites/raw as
# <name>_c.png (colour), <name>_m.png (mask: alpha = inverse opacity), <name>_p.txt (ground pivot in pixels);
# sprite_post.ps1 turns them into finished sprites. Set BAKE = ["walls", "floors", ...] before running.
import math
import os
import unreal


def rotv(r, v):
    return unreal.MathLibrary.greater_greater_vector_rotator(v, r)

EAL = unreal.EditorAssetLibrary
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)

PX_PER_M = 128  # diamond width of one 1 m cell in pixels (house style D, chosen 11-29)
CM_PER_PX = 100.0 * math.sqrt(2.0) / PX_PER_M
SS = globals().get("BAKE_SS", 4)  # supersampling: capture at SS x resolution, post averages SSxSS blocks (clean straight edges)
ROT = unreal.Rotator(roll=0, pitch=-30, yaw=45)
FWD, RIGHT, UP = ROT.get_forward_vector(), ROT.get_right_vector(), ROT.get_up_vector()
O = unreal.Vector(0, 0, 0)
RAW = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir() + "Sprites/raw")
os.makedirs(RAW, exist_ok=True)
MAP = "/Game/Sprites/Maps/SpriteBake"
WANT = globals().get("BAKE", ["walls", "floors", "props"])
ONLY = globals().get("BAKE_ONLY", None)  # optional list of sprite names


# ---- bake level: flat, painterly light -------------------------------------------------------
def setup_level():
    # Bake with every texture fully resident (streaming otherwise leaves low mips / defaults on first use).
    for cmd in ("r.TextureStreaming 0", "r.Streaming.PoolSize 6000"):
        unreal.SystemLibrary.execute_console_command(ues.get_editor_world(), cmd)
    if EAL.does_asset_exist(MAP):
        les.load_level(MAP)
    else:
        les.new_level(MAP)
    for a in eas.get_all_level_actors():
        if not isinstance(a, unreal.WorldSettings):
            eas.destroy_actor(a)
    sun = eas.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(0, 0, 500), unreal.Rotator(roll=0, pitch=-50, yaw=28))
    sc = sun.get_component_by_class(unreal.DirectionalLightComponent)
    sc.set_editor_property("intensity", 5.0)
    sc.set_editor_property("light_color", unreal.Color(255, 244, 228, 255))
    sc.set_editor_property("light_source_angle", 4.0)
    sc.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
    sky = eas.spawn_actor_from_class(unreal.SkyLight, unreal.Vector(0, 0, 300), unreal.Rotator())
    skc = sky.get_component_by_class(unreal.SkyLightComponent)
    skc.set_editor_property("source_type", unreal.SkyLightSourceType.SLS_SPECIFIED_CUBEMAP)
    skc.set_editor_property("cubemap", EAL.load_asset("/Engine/MapTemplates/Sky/SunsetAmbientCubemap"))
    skc.set_editor_property("intensity", 3.0)
    skc.set_editor_property("lower_hemisphere_color", unreal.LinearColor(0.35, 0.33, 0.3, 1))
    skc.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
    skc.recapture_sky()
    les.save_current_level()


def pp_settings():
    s = unreal.PostProcessSettings()
    for k, v in [("auto_exposure_method", unreal.AutoExposureMethod.AEM_MANUAL), ("auto_exposure_apply_physical_camera_exposure", False),
                 ("auto_exposure_bias", 1.0), ("bloom_intensity", 0.0), ("vignette_intensity", 0.0), ("ambient_occlusion_intensity", 0.8),
                 ("ambient_occlusion_radius", 40.0), ("color_saturation", unreal.Vector4(0.9, 0.9, 0.9, 1.0)), ("motion_blur_amount", 0.0),
                 ("film_grain_intensity", 0.0)]:
        s.set_editor_property("override_" + k, True)
        s.set_editor_property(k, v)
    return s


# ---- capture -------------------------------------------------------------------------------
# ---- 3D model library mode (MESHLIB = True): merge each piece into /Game/Pixel3D/Meshes/SM_<name> instead of
# photographing it. Pivot = the sprite anchor, so the 3D town places models with the same data as the sprite town.
MESHLIB = globals().get("MESHLIB", False)
MESH_DIR = "/Game/Pixel3D/Meshes"


def mesh_wanted(name):
    if name.startswith(("char_", "haz_", "mut_")):   # "_cut" kept: the 42 cm stubs shown in place of hidden walls
        return False
    # Four baked headings are one model turned by d * 90 in the game: keep heading 0 only (rubble _0.._2 are variants).
    if len(name) > 2 and name[-2] == "_" and name[-1] in "123" and not name.startswith("prop_rubble"):
        return False
    return True


def merge_to_mesh(name, actors, anchor):
    path = f"{MESH_DIR}/SM_{name}"
    sms = [a for a in actors if isinstance(a, unreal.StaticMeshActor)]
    if sms and mesh_wanted(name) and not EAL.does_asset_exist(path):
        for a in sms:
            a.set_actor_location(a.get_actor_location() - anchor, False, False)
        opts = unreal.MergeStaticMeshActorsOptions()
        opts.set_editor_property("base_package_name", f"{MESH_DIR}/{name}")   # the merge adds the SM_ prefix itself
        opts.set_editor_property("spawn_merged_actor", False)
        opts.set_editor_property("destroy_source_actors", False)
        ms = unreal.MeshMergingSettings()
        ms.set_editor_property("pivot_type", unreal.MeshMergePivotType.WORLD_ORIGIN)
        ms.set_editor_property("merge_materials", False)
        opts.set_editor_property("mesh_merging_settings", ms)
        unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem).merge_static_mesh_actors(sms, opts)
    for a in actors:
        a.destroy_actor()


def capture(name, actors, anchor, destroy=True):
    """Captures the given actors; anchor = world point that becomes the sprite's ground pivot."""
    if ONLY and name not in ONLY:
        for a in actors:
            a.destroy_actor()
        return
    if MESHLIB:
        merge_to_mesh(name, actors, anchor)
        return
    world = ues.get_editor_world()
    lo, hi = None, None
    blo, bhi = None, None   # world-space AABB relative to the anchor (proxy box for the runtime)
    for a in actors:
        c, e = a.get_actor_bounds(False)
        r0, r1 = c - e - anchor, c + e - anchor
        blo = [min(blo[i], v) for i, v in enumerate((r0.x, r0.y, r0.z))] if blo else [r0.x, r0.y, r0.z]
        bhi = [max(bhi[i], v) for i, v in enumerate((r1.x, r1.y, r1.z))] if bhi else [r1.x, r1.y, r1.z]
        for sx in (-1, 1):
            for sy in (-1, 1):
                for sz in (-1, 1):
                    p = c + unreal.Vector(e.x * sx, e.y * sy, e.z * sz) - anchor
                    u, v = p.dot(RIGHT), p.dot(UP)
                    lo = (min(lo[0], u), min(lo[1], v)) if lo else (u, v)
                    hi = (max(hi[0], u), max(hi[1], v)) if hi else (u, v)
    pad = 6 * CM_PER_PX
    w = int(math.ceil((hi[0] - lo[0] + 2 * pad) / CM_PER_PX / 2.0)) * 2 + 4
    h = int(math.ceil((hi[1] - lo[1] + 2 * pad) / CM_PER_PX / 2.0)) * 2 + 4
    cu, cv = (lo[0] + hi[0]) * 0.5, (lo[1] + hi[1]) * 0.5
    centre = anchor + RIGHT * cu + UP * cv
    # Snap so the pivot lands exactly on a pixel centre.
    piv_x = w / 2.0 - cu / CM_PER_PX
    piv_y = h / 2.0 + cv / CM_PER_PX
    fx, fy = piv_x - math.floor(piv_x), piv_y - math.floor(piv_y)
    centre = centre + RIGHT * (fx * CM_PER_PX) - UP * (fy * CM_PER_PX)
    piv_x, piv_y = int(math.floor(piv_x)), int(math.floor(piv_y))

    cap = eas.spawn_actor_from_class(unreal.SceneCapture2D, centre - FWD * 5000.0, ROT, transient=True)
    c = cap.get_component_by_class(unreal.SceneCaptureComponent2D)
    c.set_editor_property("projection_type", unreal.CameraProjectionMode.ORTHOGRAPHIC)
    c.set_editor_property("ortho_width", w * CM_PER_PX)
    c.set_editor_property("capture_every_frame", False)
    c.set_editor_property("primitive_render_mode", unreal.SceneCapturePrimitiveRenderMode.PRM_USE_SHOW_ONLY_LIST)
    for a in actors:
        c.show_only_actor_components(a)
    c.set_editor_property("post_process_settings", pp_settings())
    c.set_editor_property("post_process_blend_weight", 1.0)
    for src, suffix, fmt in ((unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR, "_c", unreal.TextureRenderTargetFormat.RTF_RGBA8_SRGB),
                             (unreal.SceneCaptureSource.SCS_SCENE_COLOR_HDR, "_m", unreal.TextureRenderTargetFormat.RTF_RGBA8)):
        rt = unreal.RenderingLibrary.create_render_target2d(world, w * SS, h * SS, fmt)
        c.set_editor_property("texture_target", rt)
        c.set_editor_property("capture_source", src)
        c.capture_scene()
        unreal.RenderingLibrary.export_render_target(world, rt, RAW, name + suffix + ".png")
    with open(os.path.join(RAW, name + "_p.txt"), "w") as f:
        f.write(f"{piv_x} {piv_y} " + " ".join(f"{v:.1f}" for v in blo + bhi) + f" {SS}")
    cap.destroy_actor()
    if destroy:
        for a in actors:
            a.destroy_actor()


def mesh_actor(mesh, loc, rot=unreal.Rotator(), scale=unreal.Vector(1, 1, 1), mats=None):
    a = eas.spawn_actor_from_class(unreal.StaticMeshActor, loc, rot, transient=True)
    sm = a.static_mesh_component
    sm.set_mobility(unreal.ComponentMobility.MOVABLE)
    sm.set_static_mesh(mesh)
    a.set_actor_scale3d(scale)
    for i, m in enumerate(mats or []):
        if m:
            sm.set_material(i, m)
    return a


CUBE = EAL.load_asset("/Engine/BasicShapes/Cube")


def box(center, size, mat, yaw=0.0):
    return mesh_actor(CUBE, center, unreal.Rotator(roll=0, pitch=0, yaw=yaw), unreal.Vector(size[0] / 100.0, size[1] / 100.0, size[2] / 100.0), [mat])


def real(n):
    return EAL.load_asset(f"/Game/TD/Art/Real/MI_Real_{n}_Bake")


def flat_plain(name, rgb):
    """Plain coloured material instance (M_TD_Atlas, white texture, tint). Only for glass, screens and glowing parts."""
    p = f"/Game/Sprites/Mat/MI_{name}"
    if EAL.does_asset_exist(p):
        return EAL.load_asset(p)
    mi = unreal.AssetToolsHelpers.get_asset_tools().create_asset(f"MI_{name}", "/Game/Sprites/Mat", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL = unreal.MaterialEditingLibrary
    MEL.set_material_instance_parent(mi, EAL.load_asset("/Game/TD/Materials/M_TD_Atlas"))
    MEL.set_material_instance_texture_parameter_value(mi, "Tex", EAL.load_asset("/Engine/EngineResources/WhiteSquareTexture"))
    MEL.set_material_instance_vector_parameter_value(mi, "Tint", unreal.LinearColor(*rgb, 1))
    EAL.save_loaded_asset(mi)
    return mi


# Average colour of each base texture (measured from the 1k diffuse maps), used to hit a target colour with SurfaceTint.
TEX_AVG = {"Enamel": (0.33, 0.29, 0.24), "Planks": (0.61, 0.58, 0.53), "Paint": (0.67, 0.64, 0.63), "Fabric": (0.55, 0.5, 0.45), "Leather": (0.24, 0.2, 0.11)}
PLAIN_WORDS = ("Glass", "Screen", "LCD", "CRT", "Visor", "Glow", "Spark", "Aether", "Amber", "Flag")


def textured(name, surf, rgb):
    """A real (photo-texture) surface tinted toward rgb. Every prop uses these so all sources look alike."""
    p = f"/Game/Sprites/Mat/MI_TX_{name}"
    MEL = unreal.MaterialEditingLibrary
    mi = EAL.load_asset(p) if EAL.does_asset_exist(p) else unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        f"MI_TX_{name}", "/Game/Sprites/Mat", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, EAL.load_asset(f"/Game/TD/Art/Real/MI_Real_{surf}"))
    a = TEX_AVG.get(surf, (0.5, 0.5, 0.5))
    MEL.set_material_instance_vector_parameter_value(mi, "SurfaceTint", unreal.LinearColor(*[c / max(0.05, k) for c, k in zip(rgb, a)], 1))
    MEL.set_material_instance_scalar_parameter_value(mi, "UseInstanceTint", 0.0)
    EAL.save_loaded_asset(mi)
    return mi


def flat(name, rgb):
    """Named colour -> textured material (painted metal by default; wood, fabric, cardboard by name)."""
    if any(w in name for w in PLAIN_WORDS):
        return flat_plain(name, rgb)
    if any(w in name for w in ("Wood", "Crate", "Post", "Pegboard", "Seat")):
        return textured(name, "Planks", rgb)
    if any(w in name for w in ("Paper", "Pillow", "Blanket", "Prod")):
        return textured(name, "Paint", rgb)
    return textured(name, "Enamel", rgb)


# Kenney furniture names its material slots by kind; map each kind to a real surface.
KENNEY_SLOTS = {"metalLight": ("Enamel", (0.86, 0.86, 0.84)), "metal": ("Enamel", (0.62, 0.64, 0.66)), "metalMedium": ("Enamel", (0.5, 0.52, 0.54)),
                "metalDark": ("Enamel", (0.14, 0.14, 0.15)), "wood": ("Planks", (0.55, 0.38, 0.22)), "woodDark": ("Planks", (0.3, 0.2, 0.12)),
                "carpetWhite": ("Enamel", (0.9, 0.9, 0.88)), "carpet": ("Fabric", (0.55, 0.3, 0.22)), "carpetDarker": ("Fabric", (0.35, 0.18, 0.14)),
                "carpetBlue": ("Fabric", (0.25, 0.35, 0.55)), "lamp": ("Fabric", (0.9, 0.85, 0.7)), "_defaultMat": ("Enamel", (0.6, 0.6, 0.6)),
                "plant": ("Fabric", (0.25, 0.45, 0.2)), "glass": None}


def kenney_textured(actor):
    sm = actor.static_mesh_component
    mesh = sm.static_mesh
    for i, slot in enumerate(mesh.static_materials):
        key = str(slot.material_slot_name)
        spec = KENNEY_SLOTS.get(key, ("Enamel", (0.6, 0.6, 0.6)))
        if spec:
            sm.set_material(i, textured(f"K_{key}", spec[0], spec[1]))
    return actor


def ph_meshes(model):
    """Every static mesh of an imported Poly Haven model."""
    paths = [p for p in EAL.list_assets(f"/Game/TD/Art/Real/Models/{model}", recursive=True) if "/StaticMeshes/" in p]
    return [EAL.load_asset(p.split(".")[0]) for p in paths]


# ---- walls ---------------------------------------------------------------------------------
# A wall piece sits on a cell edge: axis "x" runs from (0,0) to (100,0), axis "y" from (0,0) to (0,100).
# 'side' says which side is the exterior: "n" = -Y/-X side (away from the camera), "s" = +Y/+X side (camera side).
WALL_H, WALL_T = 280.0, 16.0
SILL, LINTEL = 90.0, 215.0


def wall_piece(axis, ext_mat, int_mat, kind, cut, side):
    actors = []
    h = 42.0 if cut else WALL_H
    yaw = 0.0 if axis == "x" else 90.0
    along = unreal.Vector(1, 0, 0) if axis == "x" else unreal.Vector(0, 1, 0)
    across = unreal.Vector(0, 1, 0) if axis == "x" else unreal.Vector(1, 0, 0)
    mid = along * 50.0
    half = WALL_T * 0.5
    ext_off = -half * 0.5 if side == "n" else half * 0.5

    def slab(t0, t1, z0, z1):
        if t1 - t0 < 1 or z1 - z0 < 1:
            return
        c = along * ((t0 + t1) * 0.5) + unreal.Vector(0, 0, (z0 + z1) * 0.5)
        actors.append(box(c + across * ext_off, (t1 - t0, half, z1 - z0), ext_mat, yaw))
        actors.append(box(c - across * ext_off, (t1 - t0, half, z1 - z0), int_mat, yaw))

    if kind == "plain":
        slab(0, 100, 0, h)
    elif kind == "window":
        slab(0, 20, 0, h); slab(80, 100, 0, h)
        slab(20, 80, 0, min(h, SILL))
        if not cut:
            slab(20, 80, LINTEL, h)
            glass = flat("Glass", (0.28, 0.42, 0.5))
            actors.append(box(mid + unreal.Vector(0, 0, (SILL + LINTEL) * 0.5), (60, 3, LINTEL - SILL), glass, yaw))
            trim = flat("Trim", (0.85, 0.83, 0.78))
            actors.append(box(mid + unreal.Vector(0, 0, SILL), (68, WALL_T + 8, 5), trim, yaw))
    elif kind == "door":
        slab(0, 5, 0, h); slab(95, 100, 0, h)
        if not cut:
            slab(5, 95, LINTEL, h)
    elif kind in ("shop", "shopdoor"):
        # Storefront: tall glass in a dark aluminium frame; "shopdoor" is a glass sliding door (walkable).
        alu = flat("Alu", (0.16, 0.17, 0.19))
        glass = flat("ShopGlass", (0.42, 0.58, 0.64))
        slab(0, 4, 0, h); slab(96, 100, 0, h)
        z0 = 0.0 if kind == "shopdoor" else 40.0
        if kind == "shop":
            slab(4, 96, 0, min(h, z0))
        if not cut:
            slab(4, 96, 250, h)
            top = 250.0
            actors.append(box(mid + unreal.Vector(0, 0, (z0 + top) * 0.5), (92, 3, top - z0), glass, yaw))
            for zz in ([z0, top] if kind == "shop" else [top]):
                actors.append(box(mid + unreal.Vector(0, 0, zz), (92, WALL_T + 2, 4), alu, yaw))
            if kind == "shopdoor":
                for t in (6, 50, 94):
                    actors.append(box(along * t + unreal.Vector(0, 0, top * 0.5), (3, WALL_T + 2, top), alu, yaw))
    return actors, unreal.Vector(0, 0, 0)


def bake_walls():
    exteriors = {"siding": real("Siding"), "brick": real("Brick"), "plaster": real("Plaster")}
    paint = real("Paint")
    warm_textures(list(exteriors.values()) + [paint])
    for ext_name, ext in exteriors.items():
        for axis in ("x", "y"):
            for side in ("n", "s"):
                for kind in ("plain", "window", "door"):
                    for cut in (False, True):
                        actors, anchor = wall_piece(axis, ext, paint, kind, cut, side)
                        capture(f"wall_{ext_name}_{axis}_{side}_{kind}{'_cut' if cut else ''}", actors, anchor)
    for axis in ("x", "y"):
        for kind in ("plain", "door"):
            for cut in (False, True):
                actors, anchor = wall_piece(axis, paint, paint, kind, cut, "n")
                capture(f"wall_int_{axis}_{kind}{'_cut' if cut else ''}", actors, anchor)


def warm_textures(mats):
    """Captures every material once and throws the result away: textures that were not resident yet get loaded,
    otherwise the first bake after an editor restart comes out flat grey-blue."""
    actors = [box(unreal.Vector(i * 500.0, 9000, 1), (400, 400, 2), m) for i, m in enumerate(mats)]
    world = ues.get_editor_world()
    cap = eas.spawn_actor_from_class(unreal.SceneCapture2D, unreal.Vector(0, 9000, 3000), ROT, transient=True)
    c = cap.get_component_by_class(unreal.SceneCaptureComponent2D)
    c.set_editor_property("texture_target", unreal.RenderingLibrary.create_render_target2d(world, 512, 512))
    for a in actors:
        mi = a.static_mesh_component.get_material(0)
        while isinstance(mi, unreal.MaterialInstance):
            for v in mi.texture_parameter_values:
                if v.parameter_value:
                    v.parameter_value.set_force_mip_levels_to_be_resident(30.0, 0)
            mi = mi.parent
    for _ in range(3):
        c.capture_scene()
    cap.destroy_actor()
    for a in actors:
        a.destroy_actor()


# ---- floors ---------------------------------------------------------------------------------
def bake_floors():
    # 2x2 m slabs (4 cells) so textures don't repeat every metre; 3 variants at different texture offsets.
    kinds = {"wood": real("Wood"), "tile": real("Tile"), "carpet": real("Carpet"), "bath": real("BathTile"), "concrete": real("Concrete"),
             "grass": real("Grass"), "dirt": real("Dirt"), "asphalt": real("Asphalt"), "sidewalk": real("Sidewalk")}
    ground = {"grass": EAL.load_asset("/Game/World/Materials/M_OW_Ground")}
    warm_textures(list(kinds.values()))
    for name, mat in kinds.items():
        if MESHLIB:   # 3D: one 1 m floor tile per kind (the real materials are world-aligned, so tiles do not repeat)
            capture(f"floor_{name}", [box(unreal.Vector(50, 50, -1), (100, 100, 2), mat)], O)
            continue
        for v in range(3):
            off = unreal.Vector(v * 731.0, v * 419.0, 0)
            # 4x4 m slab; the runtime samples only its central 2x2 so cell edges never touch slab borders.
            a = box(off + unreal.Vector(200, 200, 1), (400, 400, 2), mat)
            capture(f"floor_{name}_{v}", [a], off)


# ---- props ----------------------------------------------------------------------------------
def gltf(model, mesh):
    return EAL.load_asset(f"/Game/TD/Art/Real/Models/{model}/{model}_1k/StaticMeshes/{mesh}")


def group(parts, yaw, scale=1.0, at=unreal.Vector(0, 0, 0)):
    """Spawns glTF parts sharing one model space, centred on 'at' (ground)."""
    meshes = [m for m in parts if m]
    lo, hi = None, None
    for m in meshes:
        b = m.get_bounding_box()
        lo = unreal.Vector(min(lo.x, b.min.x), min(lo.y, b.min.y), min(lo.z, b.min.z)) if lo else b.min
        hi = unreal.Vector(max(hi.x, b.max.x), max(hi.y, b.max.y), max(hi.z, b.max.z)) if hi else b.max
    c = unreal.Vector((lo.x + hi.x) * 0.5, (lo.y + hi.y) * 0.5, lo.z) * scale
    r = unreal.Rotator(roll=0, pitch=0, yaw=yaw)
    loc = at - rotv(r, c)
    return [mesh_actor(m, loc, r, unreal.Vector(scale, scale, scale)) for m in meshes]


PROPS = {
    "sofa": [("sofa_02", "sofa_02_Base"), ("sofa_02", "sofa_02_Seat")],
    "armchair": [("modern_arm_chair_01", "modern_arm_chair_01_1k")],
    "table": [("dining_table", "dining_table")],
    "chair": [("painted_wooden_chair_01", "painted_wooden_chair_01_1k")],
    "bed": [("old_bed_frame", "old_bed_frame_1k")],
    "drawers": [("drawer_cabinet", n) for n in ("drawer_cabinet", "drawer_cabinet_drawer_01", "drawer_cabinet_drawer_02", "drawer_cabinet_drawer_03", "drawer_cabinet_drawer_04")],
    "bookshelf": [("wooden_bookshelf_worn", "wooden_bookshelf_worn_1k")],
    "plant": [("potted_plant_01", n) for n in ("potted_plant_01_pot", "potted_plant_01_pebbles", "potted_plant_01_stem", "potted_plant_01_leaves")],
    "trashcan": [("metal_trash_can", n) for n in ("metal_trash_can_rust", "metal_trash_can_rust_handle_left", "metal_trash_can_rust_handle_right")],
    "trashbag": [("trashbag", "trashbag_1k")],
    "box": [("cardboard_box_01", "cardboard_box_01_1k")],
    "crate": [("wooden_crate_01", n) for n in ("wooden_crate_01", "wooden_crate_01_lid", "wooden_crate_01_latch")],
    "barrel": [("barrel_03", "barrel_03_1k")],
    "hydrant": [("fire_hydrant", n) for n in ("fire_hydrant", "fire_hydrant_cap_01", "fire_hydrant_cap_02", "fire_hydrant_cap_03", "fire_hydrant_chain")],
    "lamp": [("street_lamp_01", "street_lamp_01_1k")],
    "utilitybox": [("utility_box_01", "utility_box_01_1k")],
    "tree": [("tree_small_02", "tree_small_02_1k")],
    "shrub_a": [("wild_rooibos_bush", "wild_rooibos_bush_a")],
    "shrub_b": [("shrub_02", "shrub_02_a")],
    "shrub_c": [("shrub_02", "shrub_02_b")],
    "fern": [("fern_02", "fern_02_b")],
    "grass_a": [("grass_medium_02", "grass_medium_02_d")],
    "grass_b": [("grass_medium_01", "grass_medium_01_large_a_LOD0")],
    "weeds": [("weed_plant_02", "weed_plant_02_a_LOD0")],
    "coveredcar": [("covered_car", n) for n in ("covered_car", "covered_car_wheel_01", "covered_car_wheel_02", "covered_car_wheel_03", "covered_car_wheel_04")],
}
TURN4 = {"sofa", "armchair", "table", "chair", "bed", "drawers", "bookshelf", "coveredcar", "lamp", "utilitybox"}
KENNEY = {  # older kit pieces still useful indoors: (asset, scale)
    "fridge": ("kitchenFridgeLarge", 0.215), "counter": ("kitchenCabinet", 0.215), "sink": ("kitchenSink", 0.215), "stove": ("kitchenStove", 0.215),
    "tv": ("cabinetTelevision", 0.215), "toilet": ("toilet", 0.215), "bathtub": ("bathtub", 0.215), "washer": ("washer", 0.215),
}


# Brightened copies of model materials (BaseColorFactor multiplies the texture), keyed by prop name.
PROP_TINT = {"sofa": ("/Game/TD/Art/Real/Models/sofa_02/sofa_02_1k/Materials/sofa_02", (16.0, 7.8, 4.6))}


def tinted(name):
    src, rgb = PROP_TINT[name]
    path = f"/Game/Sprites/Mat/MI_Tint_{name}"
    MEL = unreal.MaterialEditingLibrary
    mi = EAL.load_asset(path) if EAL.does_asset_exist(path) else unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        f"MI_Tint_{name}", "/Game/Sprites/Mat", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, EAL.load_asset(src))
    MEL.set_material_instance_vector_parameter_value(mi, "BaseColorFactor", unreal.LinearColor(*rgb, 1))
    EAL.save_loaded_asset(mi)
    warm_textures([mi])
    return mi


def bake_props():
    for name, parts in PROPS.items():
        if ONLY and not any(o.startswith(f"prop_{name}") for o in ONLY):
            continue
        meshes = [gltf(m, n) for m, n in parts]
        warm_textures([sm.material_interface for msh in meshes if msh for sm in msh.static_materials if sm.material_interface])
        tint = tinted(name) if name in PROP_TINT else None
        for d in (range(4) if name in TURN4 else [0]):
            actors = group(meshes, d * 90.0)
            if tint:
                for a in actors:
                    a.static_mesh_component.set_material(0, tint)
            capture(f"prop_{name}_{d}" if name in TURN4 else f"prop_{name}", actors, O)
    for name, (asset, sc) in KENNEY.items():
        if ONLY and not any(o.startswith(f"prop_{name}") for o in ONLY):
            continue
        if name in PH_REPLACE:
            continue
        m = EAL.load_asset(f"/Game/TD/Art/Furniture/{asset}")
        for d in range(4):
            capture(f"prop_{name}_{d}", [kenney_textured(a) for a in group([m], d * 90.0, sc)], O)
    # Poly Haven replacements (textured models), 4 headings each: name -> (model, scale)
    for name, (model, sc) in PH_REPLACE.items():
        if ONLY and not any(o.startswith(f"prop_{name}") for o in ONLY):
            continue
        meshes = ph_meshes(model)
        warm_textures([s2.material_interface for msh in meshes for s2 in msh.static_materials if s2.material_interface])
        for d in range(4):
            capture(f"prop_{name}_{d}", group(meshes, d * 90.0, sc), O)
    # Template cars (realistic), 4 headings, 3 paints. Warm their materials first (they come out dark if not resident).
    car_mats = []
    for mp in ("/Game/Vehicles/OffroadCar/SM_Offroad_Body", "/Game/Vehicles/OffroadCar/SM_Offroad_Tire", "/Game/Vehicles/SportsCar/SM_SportsCar",
               "/Game/Vehicles/SportsCar/SM_SportsCar_Glass", "/Game/Vehicles/SportsCar/SM_SportsCar_Wheel"):
        car_mats += [sl.material_interface for sl in EAL.load_asset(mp).static_materials if sl.material_interface]
    car_mats += [EAL.load_asset(f"/Game/Vehicles/SportsCar/Materials/MI_Paint_{k}") for k in (3, 6)]
    if not ONLY or any(o.startswith("car_") for o in ONLY):
        warm_textures([m for m in car_mats if m])
    for paint in (0, 3, 6):
        for d in range(4):
            car = mesh_actor(EAL.load_asset("/Game/Vehicles/OffroadCar/SM_Offroad_Body"), unreal.Vector(-11, 0, 0), unreal.Rotator())
            r = unreal.Rotator(roll=0, pitch=0, yaw=d * 90.0)
            car.set_actor_rotation(r, False)
            car.set_actor_location(rotv(r, unreal.Vector(-11, 0, 0)), False, False)
            tire = EAL.load_asset("/Game/Vehicles/OffroadCar/SM_Offroad_Tire")
            parts = [car]
            for ax in (118.0, -125.0):
                for sd in (-82.0, 82.0):
                    parts.append(mesh_actor(tire, rotv(r, unreal.Vector(ax, sd, 50)), r))
            if paint == 0:
                capture(f"car_offroad_{d}", parts, O)
            else:
                for a in parts:
                    a.destroy_actor()
            sedan = mesh_actor(EAL.load_asset("/Game/Vehicles/SportsCar/SM_SportsCar"), rotv(r, unreal.Vector(-12, 0, 2)), r,
                               mats=[None, EAL.load_asset(f"/Game/Vehicles/SportsCar/Materials/MI_Paint_{paint}")])
            glass = mesh_actor(EAL.load_asset("/Game/Vehicles/SportsCar/SM_SportsCar_Glass"), rotv(r, unreal.Vector(-12, 0, 2)), r)
            wheel = EAL.load_asset("/Game/Vehicles/SportsCar/SM_SportsCar_Wheel")
            ps = [sedan, glass]
            for ax in (145.0, -150.0):
                for sd in (-78.0, 78.0):
                    ps.append(mesh_actor(wheel, rotv(r, unreal.Vector(ax, sd, 37)), unreal.Rotator(roll=0, pitch=0, yaw=d * 90.0 + (0 if sd > 0 else 180))))
            capture(f"car_coupe{paint}_{d}", ps, O)
    # Fences (picket, along each axis) and mailbox.
    white = flat("Picket", (0.86, 0.85, 0.8))
    for axis in ("x", "y"):
        along = unreal.Vector(1, 0, 0) if axis == "x" else unreal.Vector(0, 1, 0)
        yaw = 0.0 if axis == "x" else 90.0
        parts = [box(along * 50 + unreal.Vector(0, 0, 70), (100, 4, 7), white, yaw), box(along * 50 + unreal.Vector(0, 0, 30), (100, 4, 7), white, yaw)]
        for t in range(0, 100, 14):
            parts.append(box(along * (t + 5) + unreal.Vector(0, 0, 48), (6, 2.5, 96), white, yaw))
        capture(f"fence_{axis}", parts, O)


# ---- roofs ----------------------------------------------------------------------------------
def bake_roofs():
    # Gable roofs for each house template (W x D metres, ridge along the longer side), two coverings.
    warm_textures([real("Shingle"), real("ClayRoof"), real("Wood"), real("Siding")])
    for (w, d) in globals().get("ROOF_SIZES", [(11, 9), (10, 8), (12, 9)]):
        for cover in ("Shingle", "ClayRoof"):
            for ridge in ("x", "y"):
                mat = real(cover)
                W, D = (w * 100.0, d * 100.0) if ridge == "x" else (d * 100.0, w * 100.0)
                pitch, over = 30.0, 40.0
                rise = (D * 0.5) * math.tan(math.radians(pitch))
                slab_w = (D * 0.5 + over) / math.cos(math.radians(pitch))
                parts = []
                for s in (-1, 1):
                    cy = D * 0.5 + s * (D * 0.25 + over * 0.5)
                    cz = WALL_H + rise * 0.5 - over * 0.5 * math.tan(math.radians(pitch)) + 8
                    ctr = unreal.Vector(W * 0.5, cy, cz)
                    rot = unreal.Rotator(roll=s * pitch, pitch=0, yaw=0)
                    if ridge == "y":
                        ctr = unreal.Vector(cy, W * 0.5, cz)
                        rot = unreal.Rotator(roll=0, pitch=-s * pitch, yaw=0)
                    a = mesh_actor(CUBE, ctr, rot, unreal.Vector((W + 2 * over) / 100.0, slab_w / 100.0, 0.14) if ridge == "x" else unreal.Vector(slab_w / 100.0, (W + 2 * over) / 100.0, 0.14), [mat])
                    parts.append(a)
                # Gable triangles from stacked slabs, in the wall's exterior plaster.
                gable = real("Siding")
                for e in (0, 1):
                    for k in range(14):
                        hk = rise / 14
                        wk = D * (1 - (k + 0.5) / 14)
                        if ridge == "x":
                            parts.append(box(unreal.Vector(e * W, D * 0.5, WALL_H + hk * (k + 0.5)), (WALL_T, wk, hk), gable))
                        else:
                            parts.append(box(unreal.Vector(D * 0.5, e * W, WALL_H + hk * (k + 0.5)), (wk, WALL_T, hk), gable))
                capture(f"roof_{w}x{d}_{cover.lower()}_{ridge}", parts, O)


# ---- second wave: composite furniture, clutter, hedge, mailbox (BAKE += ["props2"]) ----------
def kenney(n):
    return EAL.load_asset(f"/Game/TD/Art/Furniture/{n}")


def composite(parts, yaw):
    """parts: [(meshes, scale, mode, kenney)], meshes = one mesh or a list sharing model space; mode "base" | "top" | (dx,dy,dz).
    Returns actors whose combined footprint is centred on the origin, rotated by yaw. Kenney parts get textured slots."""
    placed = []
    base_top = 0.0
    for meshes, sc, mode, is_k in parts:
        ms = meshes if isinstance(meshes, list) else [meshes]
        lo = hi = None
        for m in ms:
            b = m.get_bounding_box()
            lo = unreal.Vector(min(lo.x, b.min.x), min(lo.y, b.min.y), min(lo.z, b.min.z)) if lo else b.min
            hi = unreal.Vector(max(hi.x, b.max.x), max(hi.y, b.max.y), max(hi.z, b.max.z)) if hi else b.max
        c = unreal.Vector((lo.x + hi.x) * 0.5, (lo.y + hi.y) * 0.5, lo.z) * sc
        if mode == "base":
            off = unreal.Vector(-c.x, -c.y, -c.z)
            base_top = (hi.z - lo.z) * sc
        elif mode == "top":
            off = unreal.Vector(-c.x, -c.y, base_top - c.z)
        else:
            off = unreal.Vector(mode[0] - c.x, mode[1] - c.y, mode[2] - c.z)
        for m in ms:
            placed.append((m, sc, off, is_k))
    r = unreal.Rotator(roll=0, pitch=0, yaw=yaw)
    out = []
    for m, sc, off, is_k in placed:
        a = mesh_actor(m, rotv(r, off), r, unreal.Vector(sc, sc, sc))
        out.append(kenney_textured(a) if is_k else a)
    return out


K = 0.215
PH_REPLACE = {"stove": ("electric_stove", 1.0), "microwave": ("vintage_microwave", 1.0), "cabinet": ("painted_wooden_cabinet", 1.0)}

PROPS2 = {
    "tvunit": ([("K", "cabinetTelevision", K, "base"), ("PH", "television_02", 1.25, "top")], True),
    "deskpc": ([("PH", "metal_office_desk", 0.72, "base"), ("PH", "classic_laptop", 1.0, "top")], True),
    "nightstand": ([("PH", "painted_wooden_nightstand", 1.0, "base"), ("K", "lampSquareTable", K * 0.8, "top")], True),
    "coffeetable": ([("PH", "CoffeeTable_01", 0.75, "base")], True),
    "rug": ([("K", "rugRectangle", K * 0.75, "base")], True),
    "ruground": ([("K", "rugRound", K * 0.8, "base")], False),
    "floorlamp": ([("K", "lampRoundFloor", K * 0.9, "base")], False),
    "sidetable": ([("PH", "side_table_01", 1.0, "base"), ("K", "books", K, "top")], True),
    "bedsingle": ([("PH", "vintage_day_bed", 1.0, "base")], True),
    "officechair": ([("K", "chairDesk", K * 1.3, "base")], True),
    "coatrack": ([("K", "coatRackStanding", K, "base")], False),
    "pottedplant": ([("PH", "potted_plant_02", 1.3, "base")], False),
    "dryer": ([("K", "dryer", K, "base")], True),
    "speaker": ([("K", "speaker", K * 0.8, "base")], True),
    "loungechair": ([("PH", "mid_century_lounge_chair", 0.9, "base")], True),
    "bookcase": ([("PH", "wooden_display_shelves_01", 1.15, "base")], True),
}


def bake_props2():
    for name, (parts, turn) in PROPS2.items():
        if ONLY and not any(o.startswith(f"prop_{name}") for o in ONLY):
            continue
        src = [((kenney(a) if tag == "K" else ph_meshes(a)), sc, mode, tag == "K") for tag, a, sc, mode in parts]
        warm_textures([sl.material_interface for ms, _, _, k in src if not k for m in ms for sl in m.static_materials if sl.material_interface])
        for d in (range(4) if turn else [0]):
            capture(f"prop_{name}_{d}" if turn else f"prop_{name}", composite(src, d * 90.0), O)
    # Hedge: Poly Haven shrub_01 is a 2.6 m hedge strip; bake along X and along Y.
    hedge = gltf("shrub_01", "shrub_01_1k")
    for d, ax in ((0, "x"), (1, "y")):
        capture(f"hedge_{ax}", group([hedge], d * 90.0, 1.3), O)
    # Mailbox on a post (simple painted boxes).
    post, metal = flat("Post", (0.25, 0.18, 0.12)), flat("Mailbox", (0.32, 0.34, 0.36))
    for d in range(4):
        r = unreal.Rotator(roll=0, pitch=0, yaw=d * 90.0)
        parts = [box(unreal.Vector(0, 0, 55), (8, 8, 110), post), box(rotv(r, unreal.Vector(4, 0, 118)), (46, 20, 22), metal, d * 90.0),
                 box(rotv(r, unreal.Vector(-6, 12, 125)), (3, 2, 16), flat("Flag", (0.6, 0.1, 0.08)), d * 90.0)]
        capture(f"prop_mailbox_{d}", parts, O)


def bake_paint_walls():
    """Painted plaster exteriors in three colours (white painted plaster tinted)."""
    MEL = unreal.MaterialEditingLibrary
    paint = real("Paint")
    for nm, rgb in (("blue", (0.62, 0.74, 0.86)), ("yellow", (0.98, 0.9, 0.64)), ("sage", (0.7, 0.8, 0.64))):
        path = f"/Game/Sprites/Mat/MI_Paint_{nm}"
        mi = EAL.load_asset(path) if EAL.does_asset_exist(path) else unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            f"MI_Paint_{nm}", "/Game/Sprites/Mat", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        MEL.set_material_instance_parent(mi, paint)
        MEL.set_material_instance_vector_parameter_value(mi, "SurfaceTint", unreal.LinearColor(*rgb, 1))
        EAL.save_loaded_asset(mi)
        warm_textures([mi, paint])
        for axis in ("x", "y"):
            for side in ("n", "s"):
                for kind in ("plain", "window", "door"):
                    for cut in (False, True):
                        actors, anchor = wall_piece(axis, mi, paint, kind, cut, side)
                        capture(f"wall_paint{nm}_{axis}_{side}_{kind}{'_cut' if cut else ''}", actors, anchor)


# ---- shops and gas station (BAKE += ["shops"]) -------------------------------------------------
def boxes(spec, yaw):
    """spec: [((x, y, z) centre, (sx, sy, sz), material)] in local space; rotated by yaw about the origin."""
    r = unreal.Rotator(roll=0, pitch=0, yaw=yaw)
    return [box(rotv(r, unreal.Vector(*c)), sz, m, yaw) for c, sz, m in spec]


PRODUCT_RGB = [(0.75, 0.12, 0.1), (0.95, 0.75, 0.15), (0.15, 0.35, 0.7), (0.2, 0.55, 0.25), (0.9, 0.45, 0.1), (0.85, 0.85, 0.8),
               (0.5, 0.15, 0.45), (0.1, 0.55, 0.6), (0.6, 0.35, 0.2), (0.95, 0.3, 0.45)]


def products(rng, x0, x1, y, z, depth, hmin, hmax):
    out, x = [], x0
    while x < x1 - 4:
        w = min(rng.uniform(8, 18), x1 - x)
        hgt = rng.uniform(hmin, hmax)
        c = rng.randrange(len(PRODUCT_RGB))
        out.append(((x + w * 0.5, y, z + hgt * 0.5), (w - 1.5, depth, hgt), flat(f"Prod{c}", PRODUCT_RGB[c])))
        x += w
    return out


def shop_props():
    import random
    grey, white, dark = flat("ShelfGrey", (0.62, 0.64, 0.66)), flat("White2", (0.86, 0.86, 0.84)), flat("Dark2", (0.1, 0.1, 0.11))
    red, yellow, conc = flat("BrandRed", (0.72, 0.1, 0.08)), flat("Yellow2", (0.95, 0.75, 0.1)), real("Concrete")
    P = {}
    rng = random.Random(7)
    # Gondola shelf: 180 x 60 x 150, double-sided, stocked.
    sh = [((0, 0, 5), (180, 60, 10), grey), ((0, 0, 80), (180, 4, 150), grey)]
    for z in (12, 48, 84, 120):
        for sy in (-1, 1):
            sh.append(((0, sy * 16, z), (180, 26, 2), grey))
            sh += products(rng, -88, 88, sy * 16, z + 1, 20, 14, 30)
    P["shelf"] = (sh, True)
    # Drink cooler (front -Y): 120 x 70 x 205, bottle rows behind door frames.
    co = [((0, 8, 102), (120, 54, 205), dark), ((0, -2, 198), (120, 74, 14), white)]
    for zz in (20, 60, 100, 140):
        co.append(((0, -22, zz - 2), (112, 22, 2), grey))
        co += products(rng, -56, 56, -24, zz, 14, 24, 34)
    for t in (-60, 0, 60):
        co.append(((t, -30, 100), (4, 6, 190), grey))
    P["cooler"] = (co, True)
    # Checkout counter (customer side -Y): register, screen, candy rack.
    ck = [((0, 0, 46), (160, 70, 92), flat("CounterWood", (0.5, 0.32, 0.18))), ((0, 0, 94), (166, 76, 4), white),
          ((-50, -42, 40), (50, 14, 70), grey)]
    ck += products(rng, -74, -26, -46, 10, 8, 10, 14) + products(rng, -74, -26, -46, 40, 8, 10, 14)
    P["checkout"] = (ck, True)
    # Gas pump (faces +-Y): white body, red head, displays, holsters.
    gp = [((0, 0, 85), (70, 44, 170), white), ((0, 0, 182), (74, 48, 26), red), ((0, 0, 8), (78, 52, 16), dark)]
    for sy in (-1, 1):
        gp += [((0, sy * 23, 140), (44, 2, 26), flat("PumpLCD", (0.1, 0.18, 0.12))), ((0, sy * 23, 100), (50, 2, 30), grey),
               ((-30, sy * 24, 70), (8, 8, 24), dark), ((30, sy * 24, 70), (8, 8, 24), yellow)]
    P["gaspump"] = (gp, True)
    # Pump island: concrete curb with yellow bollards at the ends (long along X).
    pi = [((0, 0, 8), (420, 120, 16), conc)]
    for sx in (-1, 1):
        pi += [((sx * 195, 0, 55), (14, 14, 94), yellow), ((sx * 195, 0, 104), (16, 16, 6), dark)]
    P["pumpisland"] = (pi, True)
    # Price sign on a pole (faces -Y at direction 0).
    green = flat("Green2", (0.15, 0.55, 0.2))
    ps = [((0, 0, 200), (22, 22, 400), grey), ((0, 0, 455), (180, 40, 150), white), ((0, -21, 505), (180, 2, 40), red)]
    for k in range(3):
        ps.append(((20, -21, 470 - k * 34), (110, 2, 26), dark))
        ps.append(((-70, -21, 470 - k * 34), (26, 2, 26), (yellow, red, green)[k]))
    P["pricesign"] = (ps, True)
    # Chest freezer for ice (front -Y).
    P["icebox"] = ([((0, 0, 45), (120, 70, 90), white), ((0, -36, 60), (90, 2, 22), flat("IceBlue", (0.35, 0.6, 0.85))), ((0, 0, 92), (122, 72, 4), grey)], True)
    # Dumpster.
    P["dumpster"] = ([((0, 0, 62), (180, 110, 112), flat("DumpGreen", (0.12, 0.3, 0.18))), ((0, 6, 122), (184, 100, 8), dark), ((0, 0, 10), (170, 100, 20), dark)], True)
    # Store sign band (faces -Y), 6 m long, mounted above a storefront.
    sg = [((0, 0, 300), (600, 14, 60), red), ((0, -8, 300), (560, 2, 8), white)]
    for k in range(9):
        sg.append(((-200 + k * 50, -8, 314), (30, 2, 16), white))
    P["storesign"] = (sg, True)
    # Canopy pillar and painted parking lines.
    P["pillar"] = ([((0, 0, 220), (34, 34, 440), white), ((0, 0, 20), (40, 40, 40), red)], False)
    # Lines sit 3 cm up: floor proxies are 2 cm thick and would hide anything lower.
    P["parkline_x"] = ([((0, 0, 3), (250, 10, 1), white)], False)
    P["parkline_y"] = ([((0, 0, 3), (10, 250, 1), white)], False)
    return P


def bake_shops():
    paint = real("Paint")
    exts = {"brick": real("Brick"), "plaster": real("Plaster"), "paintblue": EAL.load_asset("/Game/Sprites/Mat/MI_Paint_blue")}
    warm_textures(list(exts.values()) + [paint, real("Concrete")])
    for ext_name, ext in exts.items():
        for axis in ("x", "y"):
            for side in ("n", "s"):
                for kind in ("shop", "shopdoor"):
                    for cut in (False, True):
                        actors, anchor = wall_piece(axis, ext, paint, kind, cut, side)
                        capture(f"wall_{ext_name}_{axis}_{side}_{kind}{'_cut' if cut else ''}", actors, anchor)
    EXTRA = {"checkout": ("CashRegister_01", 1.2, (40, 10, 96))}   # real models placed on top of box-built fixtures
    for name, (spec, turn) in shop_props().items():
        if ONLY and not any(o.startswith(f"prop_{name}") for o in ONLY):
            continue
        for d in (range(4) if turn else [0]):
            actors = boxes(spec, d * 90.0)
            if name in EXTRA:
                model, sc, off = EXTRA[name]
                r = unreal.Rotator(roll=0, pitch=0, yaw=d * 90.0)
                actors += composite([(ph_meshes(model), sc, off, False)], d * 90.0)
            capture(f"prop_{name}_{d}" if turn else f"prop_{name}", actors, O)
    # Flat roofs with a parapet and a rooftop AC unit; pivot at the building's min corner.
    tar = flat("RoofTar", (0.36, 0.36, 0.37))
    for (w, d, ext, ridge) in ((14, 10, "brick", "x"), (14, 10, "brick", "y"), (7, 6, "paintblue", "x"), (7, 6, "paintblue", "y")):
        # "_y" = the same roof turned a quarter (building d wide in X, w deep in Y), used when the view is rotated.
        W, D = (w * 100.0, d * 100.0) if ridge == "x" else (d * 100.0, w * 100.0)
        em = exts[ext]
        warm_textures([tar, em] + [sl.material_interface for m in ph_meshes("exterior_aircon_unit") for sl in m.static_materials if sl.material_interface])
        parts = [box(unreal.Vector(W * 0.5, D * 0.5, WALL_H + 6), (W, D, 12), tar)]
        for (cx, cy, sx, sy) in ((W * 0.5, 0, W, WALL_T), (W * 0.5, D, W, WALL_T), (0, D * 0.5, WALL_T, D), (W, D * 0.5, WALL_T, D)):
            parts.append(box(unreal.Vector(cx, cy, WALL_H + 22), (sx, sy, 44), em))
        ac = ph_meshes("exterior_aircon_unit")[:1]
        parts += [a for a in composite([(ac, 1.2, (W * 0.7, D * 0.55, WALL_H + 12), False)], 0.0)]
        capture(f"roof_{w}x{d}_flat_{ridge}", parts, O)
    # Gas station canopy: slab on the pillars, red fascia with a white stripe; pivot at the min corner.
    red, white = flat("BrandRed", (0.72, 0.1, 0.08)), flat("White2", (0.86, 0.86, 0.84))
    for ridge in ("x", "y"):
        (W, D), z = ((900.0, 600.0) if ridge == "x" else (600.0, 900.0)), 440.0
        parts = [box(unreal.Vector(W * 0.5, D * 0.5, z + 30), (W, D, 40), white)]
        for (cx, cy, sx, sy) in ((W * 0.5, 0, W + 10, 10), (W * 0.5, D, W + 10, 10), (0, D * 0.5, 10, D + 10), (W, D * 0.5, 10, D + 10)):
            parts.append(box(unreal.Vector(cx, cy, z + 30), (sx, sy, 60), red))
            parts.append(box(unreal.Vector(cx, cy, z + 30), (sx + 2, sy + 2, 10), white))
        capture(f"roof_9x6_canopy_{ridge}", parts, O)


# ---- wasteland template: rover, bunker, survival props (BAKE += ["wasteland"]) -------------------
def flat_roof(name, w, d, em, tar, extras=()):
    W, D = w * 100.0, d * 100.0
    parts = [box(unreal.Vector(W * 0.5, D * 0.5, WALL_H + 6), (W, D, 12), tar)]
    for (cx, cy, sx, sy) in ((W * 0.5, 0, W, WALL_T), (W * 0.5, D, W, WALL_T), (0, D * 0.5, WALL_T, D), (W, D * 0.5, WALL_T, D)):
        parts.append(box(unreal.Vector(cx, cy, WALL_H + 22), (sx, sy, 44), em))
    for c, sz, m in extras:
        parts.append(box(unreal.Vector(*c), sz, m))
    capture(name, parts, O)


def bake_wasteland():
    import random
    hull, hull_in = flat("Hull", (0.30, 0.33, 0.24)), flat("HullIn", (0.42, 0.44, 0.42))
    steel, dark, rust = flat("Steel", (0.45, 0.47, 0.5)), flat("Dark2", (0.1, 0.1, 0.11)), flat("Rust", (0.42, 0.22, 0.1))
    yellow, glow, cyan = flat("HazYellow", (0.9, 0.7, 0.08)), flat("RadGlow", (0.45, 1.0, 0.25)), flat("Aether", (0.35, 0.85, 1.0))
    conc, paint = real("Concrete"), real("Paint")
    warm_textures([conc, paint])
    # Walls: rover hull (olive steel, grey inside) and bunker (concrete).
    for ext_name, ext, inn in (("hull", hull, hull_in), ("concrete", conc, paint)):
        for axis in ("x", "y"):
            for side in ("n", "s"):
                for kind in ("plain", "window", "door"):
                    for cut in (False, True):
                        actors, anchor = wall_piece(axis, ext, inn, kind, cut, side)
                        capture(f"wall_{ext_name}_{axis}_{side}_{kind}{'_cut' if cut else ''}", actors, anchor)
    # Metal deck floor: 4x4 m slabs of 1 m plates with dark seams and rivets.
    for v in range(3):
        rng = random.Random(v)
        parts = []
        for i in range(4):
            for j in range(4):
                g = 0.33 + rng.uniform(-0.03, 0.03)
                parts.append(box(unreal.Vector(i * 100 + 50, j * 100 + 50, -1), (97, 97, 2), flat(f"Deck{int(g * 100)}", (g, g * 1.02, g * 1.05))))
        parts.append(box(unreal.Vector(200, 200, -3), (400, 400, 2), dark))
        capture(f"floor_metal_{v}", parts, O)
    # Flat roofs: rover 5x8 (hatch + vent) and bunker 10x8 (concrete, antenna, vent).
    flat_roof("roof_5x8_hull_x", 5, 8, hull, flat("HullRoof", (0.26, 0.28, 0.21)),
              [((250, 560, WALL_H + 16), (90, 90, 10), steel), ((250, 230, WALL_H + 30), (120, 70, 40), dark)])
    flat_roof("roof_10x8_bunker_x", 10, 8, conc, flat("RoofTar", (0.36, 0.36, 0.37)),
              [((800, 200, WALL_H + 150), (8, 8, 300), steel), ((300, 550, WALL_H + 40), (140, 140, 60), steel)])
    P = {}
    # Rover wheel (big tyre with hub), long along Y.
    P["wheel"] = ([((0, 0, 55), (40, 110, 110), dark), ((0, 0, 55), (44, 50, 50), steel)], True)
    P["radbarrel"] = ([((0, 0, 45), (56, 56, 90), yellow), ((0, 0, 92), (50, 50, 6), glow), ((0, -29, 50), (30, 2, 30), dark)], False)
    P["breach"] = ([((0, 0, 120), (40, 30, 60), dark), ((8, -4, 132), (14, 34, 14), glow), ((-10, 4, 110), (10, 34, 10), flat("Spark", (1.0, 0.75, 0.3)))], False)
    P["artifact"] = ([((0, 0, 5), (40, 40, 10), dark), ((0, 0, 60), (22, 22, 70), cyan), ((0, 0, 60), (34, 10, 34), cyan)], False)
    P["note"] = ([((0, 0, 1), (30, 22, 2), flat("Paper", (0.9, 0.88, 0.8)))], False)
    # Hazmat suit locker (front -Y): yellow cabinet with a suit window.
    P["hazlocker"] = ([((0, 0, 100), (90, 60, 200), yellow), ((0, -31, 120), (60, 2, 110), dark), ((0, -32, 140), (34, 2, 40), flat("SuitVisor", (0.3, 0.5, 0.55)))], True)
    # Workbench (front -Y): bench, vice, tool board.
    P["workbench"] = ([((0, 0, 45), (180, 70, 90), flat("BenchWood", (0.45, 0.3, 0.16))), ((0, 0, 92), (186, 76, 4), steel),
                       ((-60, 5, 106), (24, 24, 24), dark), ((0, 30, 150), (170, 6, 110), flat("Pegboard", (0.6, 0.5, 0.35))),
                       ((30, 26, 150), (10, 6, 40), rust), ((60, 26, 160), (30, 6, 8), steel)], True)
    # Research terminal (front -Y): console with a green screen and an aether core.
    P["terminal"] = ([((0, 0, 50), (110, 60, 100), steel), ((0, -12, 130), (90, 8, 60), dark), ((0, -17, 130), (80, 2, 48), flat("CRT", (0.2, 0.75, 0.35))),
                      ((45, 10, 115), (16, 16, 30), cyan)], True)
    # Rover driver console (front -Y).
    P["rovconsole"] = ([((0, 10, 45), (120, 50, 90), dark), ((0, -10, 95), (110, 30, 20), steel), ((-25, -26, 104), (30, 2, 12), glow),
                        ((25, -26, 104), (30, 2, 12), flat("Amber", (1.0, 0.6, 0.1))), ((0, -50, 40), (50, 50, 80), flat("Seat", (0.3, 0.18, 0.12)))], True)
    P["engine"] = ([((0, 0, 50), (130, 80, 100), steel), ((0, 0, 104), (100, 60, 8), dark), ((-40, 0, 120), (12, 12, 40), rust), ((40, 0, 120), (12, 12, 40), rust)], True)
    P["scrubber"] = ([((-25, 0, 80), (40, 40, 160), steel), ((25, 0, 80), (40, 40, 160), steel), ((0, -22, 120), (70, 4, 50), glow), ((0, 0, 165), (90, 50, 10), dark)], True)
    P["storage"] = ([((0, 0, 40), (100, 60, 80), flat("Crate2", (0.35, 0.3, 0.2))), ((0, 0, 82), (104, 64, 4), dark)], True)
    P["bed"] = ([((0, 0, 25), (90, 200, 50), steel), ((0, 0, 55), (86, 196, 12), flat("Blanket", (0.35, 0.38, 0.3))), ((0, 80, 66), (60, 30, 10), flat("Pillow", (0.8, 0.8, 0.75)))], True)
    for name, (spec, turn) in P.items():
        for d in (range(4) if turn else [0]):
            capture(f"prop_{name}_{d}" if turn else f"prop_{name}", boxes(spec, d * 90.0), O)
    # Rubble piles (concrete chunks), three variants.
    for v in range(3):
        rng = random.Random(40 + v)
        spec = []
        for k in range(7):
            s = rng.uniform(25, 60)
            spec.append(((rng.uniform(-60, 60), rng.uniform(-50, 50), s * 0.35), (s, s * rng.uniform(0.6, 1.2), s * 0.7), conc if k % 3 else rust))
        actors = []
        for c, sz, m in spec:
            actors.append(box(unreal.Vector(*c), sz, m, rng.uniform(0, 90)))
        capture(f"prop_rubble_{v}", actors, O)


setup_level()
if "walls" in WANT:
    bake_walls()
if "floors" in WANT:
    bake_floors()
if "props" in WANT:
    bake_props()
if "roofs" in WANT:
    bake_roofs()
if "props2" in WANT:
    bake_props2()
if "paint" in WANT:
    bake_paint_walls()
if "shops" in WANT:
    bake_shops()
if "wasteland" in WANT:
    bake_wasteland()
print("baked to", RAW)
