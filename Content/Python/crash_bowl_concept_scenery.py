"""Build the exterior dressing and lighting for the CrashBowlConcept map."""

import math
import random

import unreal

from crash_bowl_concept_sky import build_sky_material


MATERIAL_FOLDER = "/Game/Environment/BowlConcept/Scenery"
FOLDER = "Concept/Exterior"


def _material(name, color, roughness=.82):
    library = unreal.EditorAssetLibrary
    path = f"{MATERIAL_FOLDER}/{name}"
    if library.does_asset_exist(path):
        return library.load_asset(path)

    library.make_directory(MATERIAL_FOLDER)
    factory = unreal.MaterialFactoryNew()
    material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        name, MATERIAL_FOLDER, unreal.Material, factory
    )
    edit = unreal.MaterialEditingLibrary
    base = edit.create_material_expression(material, unreal.MaterialExpressionConstant3Vector, -220, 0)
    base.set_editor_property("constant", unreal.LinearColor(*color, 1))
    rough = edit.create_material_expression(material, unreal.MaterialExpressionConstant, -220, 140)
    rough.set_editor_property("r", roughness)
    edit.connect_material_property(base, "", unreal.MaterialProperty.MP_BASE_COLOR)
    edit.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    edit.set_material_usage(material, unreal.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES)
    edit.recompile_material(material)
    if not library.save_loaded_asset(material):
        raise RuntimeError(f"Failed to save {path}")
    return material


def _place(actors, actor_class, label, point=(0, 0, 0), rotation=None, group=""):
    actor = actors.spawn_actor_from_class(
        actor_class, unreal.Vector(*point), rotation or unreal.Rotator()
    )
    actor.set_actor_label(label)
    actor.set_folder_path(f"{FOLDER}/{group}" if group else FOLDER)
    return actor


def _apply_mesh(component, mesh, materials):
    component.set_static_mesh(mesh)
    component.set_collision_profile_name("NoCollision")
    for slot, material in materials.items():
        component.set_material(slot, material)


def _instances(actors, label, mesh, materials, placements, group):
    if not placements:
        return 0

    holder = None
    try:
        holder = _place(actors, unreal.StaticMeshActor, label, group=group)
        subsystem = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
        handles = subsystem.k2_gather_subobject_data_for_instance(holder)
        params = unreal.AddNewSubobjectParams(
            parent_handle=handles[-1],
            new_class=unreal.HierarchicalInstancedStaticMeshComponent,
        )
        handle, reason = subsystem.add_new_subobject(params)
        data = unreal.SubobjectDataBlueprintFunctionLibrary.get_data(handle)
        component = unreal.SubobjectDataBlueprintFunctionLibrary.get_associated_object(data)
        if not isinstance(component, unreal.HierarchicalInstancedStaticMeshComponent):
            raise RuntimeError(str(reason))
        _apply_mesh(component, mesh, materials)
        transforms = [unreal.Transform(p, r, s) for p, r, s in placements]
        component.add_instances(transforms, False, False, False)
        if component.get_instance_count() != len(placements):
            raise RuntimeError("Incomplete HISM placements")
        return len(placements)
    except (AttributeError, TypeError, RuntimeError, IndexError) as exc:
        if holder is not None:
            actors.destroy_actor(holder)
        unreal.log_warning(f"{label}: using static meshes because instancing is unavailable ({exc})")

    for index, (point, rotation, scale) in enumerate(placements):
        actor = _place(actors, unreal.StaticMeshActor, f"{label}_{index + 1:03}", point, rotation, group)
        _apply_mesh(actor.static_mesh_component, mesh, materials)
        actor.set_actor_scale3d(unreal.Vector(*scale))
        actor.set_actor_enable_collision(False)
    return len(placements)


def _lighting(actors):
    sun = _place(
        actors, unreal.DirectionalLight, "Low warm sun", (0, 0, 5000),
        unreal.Rotator(pitch=-23, yaw=39), "Light",
    )
    light = sun.light_component
    light.set_mobility(unreal.ComponentMobility.MOVABLE)
    light.set_atmosphere_sun_light(True)
    light.set_intensity(3.25)
    light.set_light_color(unreal.LinearColor(1.0, .86, .67, 1))
    _place(actors, unreal.SkyAtmosphere, "Sky scattering", group="Light")
    dome = _place(actors, unreal.StaticMeshActor, "Blue sky and soft clouds", group="Light")
    component = dome.static_mesh_component
    _apply_mesh(component, unreal.load_asset("/Engine/BasicShapes/Sphere.Sphere"), {0: build_sky_material()})
    component.set_editor_property("cast_shadow", False)
    dome.set_actor_scale3d(unreal.Vector(600, 600, 600))
    sky = _place(actors, unreal.SkyLight, "Sky fill", (0, 0, 1200), group="Light")
    sky.light_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    sky.light_component.set_editor_property("real_time_capture", True)
    sky.light_component.set_intensity(.68)
    fill = _place(
        actors, unreal.DirectionalLight, "Soft blue fill", (0, 0, 5200),
        unreal.Rotator(pitch=-53, yaw=-133), "Light",
    )
    fill.light_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    fill.light_component.set_atmosphere_sun_light(False)
    fill.light_component.set_editor_property("cast_shadows", False)
    fill.light_component.set_intensity(.65)
    fill.light_component.set_light_color(unreal.LinearColor(.69, .82, 1.0, 1))
    fog = _place(actors, unreal.ExponentialHeightFog, "Horizon haze", group="Light")
    component = fog.get_component_by_class(unreal.ExponentialHeightFogComponent)
    component.set_fog_density(.006)
    component.set_fog_height_falloff(.18)
    component.set_start_distance(16500)
    component.set_fog_max_opacity(.28)
    component.set_editor_property("fog_inscattering_luminance", unreal.LinearColor(.45, .47, .53, 1))


def _vegetation(actors, surface_z, rng):
    load = unreal.EditorAssetLibrary.load_asset
    pine = load("/Game/Environment/Toy/Meshes/SM_T02_Pine")
    rocks = [load(f"/Game/Environment/ConceptDirt/SM_DirtBoulder_{i}") for i in range(3)]
    if not pine or not all(rocks):
        raise RuntimeError("CrashBowlConcept requires the pine and boulder meshes")

    needles = [
        _material("M_ConceptPineOlive", (.086, .119, .028)),
        _material("M_ConceptPineMoss", (.050, .081, .025)),
        _material("M_ConceptPineSunlit", (.150, .173, .043)),
    ]
    stone = [
        _material("M_ConceptSandstone", (.186, .140, .117)),
        _material("M_ConceptWeatheredSlate", (.127, .106, .104)),
        _material("M_ConceptSunlitStone", (.243, .173, .132)),
    ]
    needle_slots = {
        i for i, slot in enumerate(pine.get_editor_property("static_materials"))
        if "pine" in str(slot.get_editor_property("material_slot_name")).lower()
    }
    if not needle_slots:
        raise RuntimeError("Missing the pine foliage material slot")
    tree_groups = [[] for _ in needles]
    stone_groups = [[] for _ in rocks]
    occupied = []
    shrub_groups = [[] for _ in needles]

    def outside(x, y, clearance=0):
        return (x / (10900 + clearance)) ** 2 + (y / (8400 + clearance)) ** 2 >= 1

    def add_shrub(x, y):
        if not outside(x, y):
            return
        size = rng.uniform(.32, .94)
        shrub_groups[rng.randrange(len(needles))].append((
            (x, y, surface_z(x, y) - 3), unreal.Rotator(yaw=rng.uniform(0, 360)), (size, size, size)
        ))

    def add_tree(x, y, minimum, maximum):
        if not outside(x, y) or any((x - px) ** 2 + (y - py) ** 2 < 435 ** 2 for px, py in occupied):
            return
        occupied.append((x, y))
        scale = rng.uniform(minimum, maximum)
        z = surface_z(x, y) - 12
        tree_groups[rng.randrange(len(needles))].append((
            (x, y, z), unreal.Rotator(yaw=rng.uniform(0, 360)), (scale, scale, scale)
        ))

    def add_stone(x, y, width, height, aspect=.80):
        if not outside(x, y, width * .30):
            return
        index = rng.randrange(len(rocks))
        bounds = rocks[index].get_bounds()
        extent = bounds.box_extent
        scale = (width / (2 * extent.x), width * aspect / (2 * extent.y), height / (2 * extent.z))
        bottom = (bounds.origin.z - extent.z) * scale[2]
        z = surface_z(x, y) - bottom - height * .22
        stone_groups[index].append((
            (x, y, z), unreal.Rotator(yaw=rng.uniform(0, 360)), scale
        ))

    # Leave open views at the track approaches and compose overlapping groves
    # on the near sides, under the outer span and up against the distant hills.
    groves = (
        (-8900, -7600, 1800, 1900, 17), (7800, -8050, 2300, 1600, 19),
        (-13300, -2500, 2200, 3100, 26), (12500, -1500, 2250, 2700, 25),
        (-12300, 7600, 3700, 2700, 34), (11800, 8700, 3600, 3100, 32),
        (-5200, 10900, 3850, 2450, 27), (4000, 12000, 4200, 3000, 29),
        (-10500, 17900, 5800, 4800, 29), (9100, 19000, 6300, 5100, 34),
        (1000, 22900, 6200, 4300, 26),
    )
    for cx, cy, rx, ry, count in groves:
        for i in range(count):
            theta = rng.uniform(0, math.tau)
            radius = math.sqrt(rng.random())
            x, y = cx + rx * radius * math.cos(theta), cy + ry * radius * math.sin(theta)
            add_tree(x, y, 1.1, 2.7)
            if i % 4 == 0:
                add_stone(x + 220, y - 250, rng.uniform(310, 950), rng.uniform(150, 490))
            for _ in range(2):
                add_shrub(x + rng.uniform(-550, 550), y + rng.uniform(-550, 550))

    # Taller layered rock groups frame the sides, with small talus at the foot.
    cliffs = (
        (-7400, -7900, 1900, 800), (7300, -8600, 2100, 900),
        (-14200, -4300, 3300, 1500), (13900, -3900, 3200, 1450),
        (-14700, 9600, 3300, 1700), (14400, 10700, 3800, 1950),
        (-11500, 18400, 4200, 2250), (12300, 18800, 4400, 2400),
        (-4900, 24900, 3500, 1650), (3600, 25600, 4600, 2200),
        (-22600, 13300, 4400, 2500), (22300, 14700, 4600, 2500),
    )
    for x, y, width, height in cliffs:
        add_stone(x, y, width, height, .69)
        for i in range(7):
            a = rng.uniform(0, math.tau)
            radius = rng.uniform(.23, .72) * width
            xx, yy = x + radius * math.cos(a), y + radius * math.sin(a)
            add_stone(xx, yy, width * rng.uniform(.18, .55), height * rng.uniform(.17, .62))
            if i % 2 == 0:
                add_tree(xx, yy, .92, 1.85)
                add_shrub(xx + 160, yy - 300)

    shrub = load("/Game/Environment/ConceptDirt/SM_DirtShrub")
    if shrub:
        for index, placements in enumerate(shrub_groups):
            _instances(actors, f"Ground cover_{index + 1}", shrub,
                       {0: needles[index]}, placements, "Forest")

    count = 0
    for index, placements in enumerate(tree_groups):
        count += _instances(actors, f"Conifers_{index + 1}", pine,
                            {slot: needles[index] for slot in needle_slots}, placements, "Forest")
    boulder_count = 0
    for index, placements in enumerate(stone_groups):
        boulder_count += _instances(
            actors, f"Rock formations_{index + 1}", rocks[index], {0: stone[index]}, placements, "Rocks"
        )
    return count, boulder_count


def _fixtures(actors, surface_z):
    cube = unreal.load_asset("/Engine/BasicShapes/Cube.Cube")
    metal = _material("M_FixtureSteel", (.052, .056, .060), .65)
    red = _material("M_RaceBurgundy", (.23, .028, .061))
    ivory = _material("M_RaceIvory", (.78, .67, .52))
    steel_pieces, flag_panels, bright_pieces = [], [], []

    def beam(a, b, width, thickness, batch=steel_pieces):
        start, end = unreal.Vector(*a), unreal.Vector(*b)
        length = (end - start).length()
        center = (start + end) * .5
        direction = unreal.MathLibrary.find_look_at_rotation(start, end)
        batch.append(((center.x, center.y, center.z), direction, (length / 100, width / 100, thickness / 100)))

    for x, y in [(-10100, 4600), (9900, 4500), (-6200, -8250), (6400, -8300)]:
        z = surface_z(x, y)
        h = 1860
        for side in (-1, 1):
            for depth in (-1, 1):
                beam((x + side * 85, y + depth * 80, z), (x + side * 60, y + depth * 58, z + h), 15, 15)
        for start_z in range(0, h - 260, 260):
            for side in (-1, 1):
                beam((x - 72, y + side * 67, z + start_z),
                     (x + 72, y + side * 67, z + start_z + 260), 9, 9)
                beam((x + side * 72, y - 67, z + start_z),
                     (x + side * 72, y + 67, z + start_z + 260), 9, 9)
        beam((x - 145, y, z + h), (x + 145, y, z + h), 26, 20)
        for offset in (-105, 0, 105):
            steel_pieces.append(((x + offset, y, z + h + 38), unreal.Rotator(), (.64, .33, .46)))
            for side in (-1, 1):
                bright_pieces.append(((x + offset, y + 17 * side, z + h + 38), unreal.Rotator(), (.52, .018, .33)))

    for x, y in [(-8400, 6500), (7900, 6800), (-3000, 7950), (3800, 7950)]:
        z = surface_z(x, y)
        top = z + 2080
        beam((x, y, z), (x, y, top), 14, 14)
        beam((x, y, top - 12), (x + 215, y, top - 12), 10, 10)
        flag_panels.append(((x + 111, y, top - 202), unreal.Rotator(), (2.10, .045, 3.70)))
        for k in range(3):
            bottom = top - 315 + k * 76
            for side in (-1, 1):
                offset = y + side * 2.9
                beam((x + 40, offset, bottom), (x + 111, offset, bottom + 45), 3, 18, bright_pieces)
                beam((x + 111, offset, bottom + 45), (x + 182, offset, bottom), 3, 18, bright_pieces)

    _instances(actors, "Tower steel and flagpoles", cube, {0: metal}, steel_pieces, "Fixtures")
    _instances(actors, "Burgundy race flags", cube, {0: red}, flag_panels, "Fixtures")
    _instances(actors, "Lamp glass and flag chevrons", cube, {0: ivory}, bright_pieces, "Fixtures")


def build_scenery(actors, surface_z=None):
    """Add arena exterior props. surface_z takes exterior world X/Y in cm."""
    terrain = surface_z or (lambda x, y: 0.0)
    _lighting(actors)
    trees, rocks = _vegetation(actors, terrain, random.Random(541827))
    _fixtures(actors, terrain)
    unreal.log(f"CR_BOWL_CONCEPT_SCENERY_READY trees={trees} rock_forms={rocks} towers=4 flags=4")
