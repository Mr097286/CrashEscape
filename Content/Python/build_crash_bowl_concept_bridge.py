"""Build the elevated road of the concept bowl using the existing breakable route."""
import math

import unreal


def _smoothstep(value):
    t = min(1.0, max(0.0, value))
    return t * t * (3.0 - 2.0 * t)


def _ramp_progress(value):
    t = min(1.0, max(0.0, value))
    easing = 0.18
    if t < easing:
        return t * t / (2.0 * easing * (1.0 - easing))
    if t > 1.0 - easing:
        return 1.0 - (1.0 - t) ** 2 / (2.0 * easing * (1.0 - easing))
    return (t - easing / 2.0) / (1.0 - easing)


def _bridge_materials():
    path = "/Game/Environment/ConceptBowl"
    unreal.EditorAssetLibrary.make_directory(path)
    prototype = unreal.load_asset("/Game/Prototype/M_Prototype")
    asphalt = unreal.load_asset("/Game/Environment/Selected/M_TrackAsphalt")
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    materials = (
        ("MI_ConceptBridgeDeck", asphalt, (0.36, 0.54, 0.95)),
        ("MI_ConceptBridgeBlue", prototype, (0.020, 0.15, 0.41)),
        ("MI_ConceptBridgePaint", prototype, (0.85, 0.82, 0.70)),
        ("MI_ConceptBridgeConcrete", prototype, (0.40, 0.35, 0.30)),
        ("MI_ConceptBridgeRail", prototype, (0.91, 0.50, 0.028)),
    )
    for name, parent, rgb in materials:
        asset_path = f"{path}/{name}"
        if unreal.EditorAssetLibrary.does_asset_exist(asset_path):
            continue
        material = tools.create_asset(name, path, unreal.MaterialInstanceConstant,
                                      unreal.MaterialInstanceConstantFactoryNew())
        if material is None or parent is None:
            raise RuntimeError(f"Cannot create bridge material {name}")
        unreal.MaterialEditingLibrary.set_material_instance_parent(material, parent)
        unreal.MaterialEditingLibrary.set_material_instance_vector_parameter_value(
            material, "Color", unreal.LinearColor(*rgb, 1.0)
        )
        unreal.MaterialEditingLibrary.update_material_instance(material)
        unreal.EditorAssetLibrary.save_loaded_asset(material)


def bridge_points():
    """Keep a continuous inside lane beside both smooth outer-lane approaches."""
    points = []
    entrance_radius = 0.925
    bank_t = (entrance_radius - 0.79) / 0.21
    entrance_z = 550.0 * (bank_t - 0.065) / 0.87 + 0.8
    for degrees in range(-74, 255):
        a = math.radians(degrees)
        approach = min(degrees, 180 - degrees)
        # Rise along the outer lane before crossing the barrier. The inside
        # lane stays open instead of passing beneath a low diagonal ramp.
        radius = entrance_radius + (1.20 - entrance_radius) * _smoothstep((approach + 32.0) / 55.0)
        z = entrance_z + (1450.0 - entrance_z) * _ramp_progress((approach + 74.0) / 90.0)
        points.append(unreal.Vector(8400.0 * radius * math.cos(a), 6000.0 * radius * math.sin(a), z))
    return points


def build_bridge(actors):
    _bridge_materials()
    points = bridge_points()
    bridge = actors.spawn_actor_from_class(unreal.CRConceptRoute, unreal.Vector())
    if bridge is None:
        raise RuntimeError("Could not place the concept bowl bridge")
    bridge.set_actor_label("Blue Elevated Road · Two Ramps")
    bridge.set_folder_path("Track")
    bridge.set_editor_property("tags", ["CR_ConceptBowlBridge"])
    bridge.width = 800.0
    bridge.deck_thickness = 100.0
    bridge.points = points
    bridge.rebuild()
    unreal.log(f"CR_CONCEPT_BRIDGE points={len(points)} length={bridge.route_length():.0f}")
    return bridge

def verify_bridge(world, bridge):
    """Trace the entire deck, the merges and every exterior pier in Unreal."""
    def hit_at(x, y, z, ignore=()):
        hit = unreal.SystemLibrary.line_trace_single(
            world, unreal.Vector(x, y, z + 900.0), unreal.Vector(x, y, -800.0),
            unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, True, list(ignore),
            unreal.DrawDebugTrace.NONE, True
        )
        if hit is None or not hit.to_tuple()[0]:
            raise RuntimeError(f"Missing bridge-area collision at ({x:.1f}, {y:.1f})")
        return hit.to_tuple()

    length = bridge.route_length()
    samples = math.ceil((length - 80.0) / 180.0)
    max_grade = 0.0
    traces = 0
    for offset in (-300.0, 0.0, 300.0):
        previous = None
        for sample in range(samples + 1):
            d = 40.0 + (length - 80.0) * sample / samples
            p = bridge.route_point(d)
            f = bridge.route_direction(d)
            fxy = math.hypot(f.x, f.y)
            x, y = p.x - f.y * offset / fxy, p.y + f.x * offset / fxy
            h = hit_at(x, y, p.z)
            if h[10] != bridge.get_editor_property("road") or h[7].z < 0.82:
                raise RuntimeError(f"Bridge lane collision at distance {d:.0f} and offset {offset:.0f}: {h[10]}")
            z = h[5].z
            if previous is not None:
                px, py, pz = previous
                max_grade = max(max_grade, abs(z - pz) / math.hypot(x - px, y - py))
            if sample in (0, samples):
                floor = hit_at(x, y, p.z, (bridge,))[5].z
                if abs(z - floor) > 12.0:
                    raise RuntimeError(f"Bridge merge lip {z-floor:.1f} cm at {d:.1f} cm")
            previous = (x, y, z)
            traces += 1
    if max_grade > 0.34:
        raise RuntimeError(f"Bridge longitudinal grade discontinuity {max_grade:.3f}")

    piers = bridge.get_editor_property("piers")
    count = 0
    for i in range(piers.get_instance_count()):
        t = piers.get_instance_transform(i, world_space=True)
        if t.scale3d.z <= 2.0:
            continue
        p = t.translation
        terrain = hit_at(p.x, p.y, p.z, (bridge,))[5].z
        deck = hit_at(p.x, p.y, p.z)[5].z
        bottom = p.z - 50.0 * t.scale3d.z
        top = p.z + 50.0 * t.scale3d.z
        if bottom > terrain + 3.0 or abs(deck - top - bridge.deck_thickness) > 14.0:
            raise RuntimeError(f"Floating pier at ({p.x:.0f}, {p.y:.0f})")
        count += 1
    if count < 8:
        raise RuntimeError(f"Expected bridge supports, found {count}")
    unreal.log(f"CR_CONCEPT_BRIDGE_QA traces={traces} piers={count} max_grade={max_grade:.3f} merges=2")
