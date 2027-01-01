"""Author the approved bowl in its own level."""
import math
from pathlib import Path
import sys
import unreal

sys.path.insert(0, str(Path(__file__).resolve().parent))
from build_crash_bowl_concept_bridge import build_bridge, verify_bridge
from crash_bowl_concept_scenery import build_scenery

MAP = "/Game/Maps/CrashBowlConcept"
levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
authored_bowl = None
if unreal.EditorAssetLibrary.does_asset_exist(MAP):
    if not levels.load_level(MAP):
        raise RuntimeError(f"Could not reopen {MAP}")
    authored_bowl = next((actor for actor in actors.get_all_level_actors() if isinstance(actor, unreal.CRBowl)), None)
elif not levels.new_level(MAP):
    raise RuntimeError(f"Failed to create {MAP}")

def place(cls, label, point, rotation=unreal.Rotator(), folder="Track"):
    actor = actors.spawn_actor_from_class(cls, point, rotation)
    if actor is None:
        raise RuntimeError(f"Could not place {label}")
    actor.set_actor_label(label)
    actor.set_folder_path(folder)
    return actor

def build_track_materials():
    lib = unreal.EditorAssetLibrary
    edit = unreal.MaterialEditingLibrary
    folder = "/Game/Environment/ConceptBowl"
    lib.make_directory(folder)
    dirt_path = f"{folder}/M_ConceptBowlDirt"
    if not lib.does_asset_exist(dirt_path):
        dirt = lib.duplicate_asset("/Game/Environment/Selected/M_TrackDirt", dirt_path)
        base = edit.get_material_property_input_node(dirt, unreal.MaterialProperty.MP_BASE_COLOR)
        tone = edit.create_material_expression(dirt, unreal.MaterialExpressionVertexColor, 100, 260)
        product = edit.create_material_expression(dirt, unreal.MaterialExpressionMultiply, 360, 80)
        assert edit.connect_material_expressions(base, "", product, "A")
        assert edit.connect_material_expressions(tone, "", product, "B")
        assert edit.connect_material_property(product, "", unreal.MaterialProperty.MP_BASE_COLOR)
        edit.recompile_material(dirt)
        assert lib.save_loaded_asset(dirt)
    tyre_path = f"{folder}/M_ConceptTyreWear"
    wear = lib.load_asset(tyre_path) if lib.does_asset_exist(tyre_path) else None
    if wear is None:
        wear = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            "M_ConceptTyreWear", folder, unreal.Material, unreal.MaterialFactoryNew(),
        )
    edit.delete_all_material_expressions(wear)
    wear.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    wear.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    wear.set_editor_property("two_sided", True)
    color = edit.create_material_expression(wear, unreal.MaterialExpressionConstant3Vector, -240, 0)
    color.set_editor_property("constant", unreal.LinearColor(.039, .023, .016, 1))
    fade = edit.create_material_expression(wear, unreal.MaterialExpressionVertexColor, -540, 190)
    assert edit.connect_material_property(color, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    assert edit.connect_material_property(fade, "A", unreal.MaterialProperty.MP_OPACITY)
    edit.recompile_material(wear)
    assert lib.save_loaded_asset(wear)
    wall_path = f"{folder}/MI_ConceptWall"
    if not lib.does_asset_exist(wall_path):
        wall = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            "MI_ConceptWall", folder, unreal.MaterialInstanceConstant,
            unreal.MaterialInstanceConstantFactoryNew(),
        )
        edit.set_material_instance_parent(wall, unreal.load_asset("/Game/Prototype/M_Prototype"))
        edit.set_material_instance_vector_parameter_value(wall, "Color", unreal.LinearColor(.91, .47, .026, 1))
        edit.update_material_instance(wall)
        assert lib.save_loaded_asset(wall)


def exterior_height(x, y):
    r = math.hypot(x / 8400, y / 6000)
    blend = min(1.0, max(0.0, (r - 1.29) / 1.13))
    hills = 440 * (1 + math.sin(x * .00029 + y * .00020)) + 320 * (1 + math.cos(y * .00043 - x * .00013))
    return hills * blend * blend * (3 - 2 * blend)


def finish_scene():
    bridge_top = unreal.load_asset("/Game/Environment/ConceptBowl/MI_ConceptBridgeDeck")
    edit = unreal.MaterialEditingLibrary
    edit.set_material_instance_vector_parameter_value(bridge_top, "Color", unreal.LinearColor(.055, .10, .285, 1))
    edit.update_material_instance(bridge_top)
    assert unreal.EditorAssetLibrary.save_loaded_asset(bridge_top)
    view = unreal.Vector(-2000, -15800, 7200)
    rotation = unreal.MathLibrary.find_look_at_rotation(view, unreal.Vector(0, 1250, 380))
    overview = next(actor for actor in actors.get_all_level_actors() if isinstance(actor, unreal.CameraActor))
    overview.set_actor_location_and_rotation(view, rotation, False, True)
    overview.camera_component.set_field_of_view(63.0)
    editor.set_level_viewport_camera_info(view, rotation)


build_track_materials()
if authored_bowl:
    authored_bowl.rebuild_arena()
    for actor in actors.get_all_level_actors():
        if str(actor.get_folder_path()).startswith("Concept/Exterior"):
            if not actors.destroy_actor(actor):
                raise RuntimeError("Could not replace concept scenery")
    build_scenery(actors, exterior_height)
    finish_scene()
    assert levels.save_current_level()
    unreal.log(f"CR_CONCEPT_MAP_REFINED path={MAP}")
else:
    bowl = place(unreal.CRBowl, "Derby Bowl - Oval Track and Open Dirt", unreal.Vector())
    bowl.rebuild_arena()

    bridge = build_bridge(actors)
    verify_bridge(editor.get_editor_world(), bridge)
    build_scenery(actors, exterior_height)

    kinds = (
        "MUSCLE", "BAKLAN", "KLIN", "ARMORED", "BARRACUDA",
        "VECTOR", "HORNET", "RICOCHET", "KLYK", "BIZON",
        "KOMETA", "VIRAZH", "FORSAZH", "TESAK", "ROCKET",
    )
    for slot, kind in enumerate(kinds):
        angle = 2 * math.pi * slot / len(kinds) - math.pi / 2
        x, y = 8400 * 0.717 * math.cos(angle), 6000 * 0.717 * math.sin(angle)
        direction = unreal.Rotator(yaw=math.degrees(math.atan2(-y, -x)))
        car = place(unreal.CRVehicle, f"{slot + 1:02} - {kind.title()}", unreal.Vector(x, y, 110), direction, "Starting Grid")
        car.configure(getattr(unreal.CRVehicleKind, kind))
        start = place(unreal.PlayerStart, f"Start {slot + 1:02}", unreal.Vector(x * .924, y * .924, 100), direction, "Starting Grid")
        start.set_editor_property("player_start_tag", unreal.Name(f"CR_Start_{slot:02}"))

    # Set up a saved viewpoint at the same elevated south-side angle as the reference.
    look_at = unreal.Vector(0, 250, 0)
    view = unreal.Vector(-3900, -14000, 10700)
    view_rotation = unreal.MathLibrary.find_look_at_rotation(view, look_at)
    overview = place(unreal.CameraActor, "Overview Camera", view, view_rotation, "Cameras")
    overview.camera_component.set_field_of_view(67.0)
    overview.tags = [unreal.Name("CR_ConceptOverview")]
    editor.set_level_viewport_camera_info(view, view_rotation)

    finish_scene()
    if not unreal.FEEditorLibrary.prepare_navigation(editor.get_editor_world()):
        raise RuntimeError("Arena navigation bounds were not built")
    if not levels.save_current_level():
        raise RuntimeError(f"Failed to save {MAP}")
    unreal.log(f"CR_CONCEPT_MAP_SAVED path={MAP} starts={len(kinds)} bridge={bridge.get_actor_label()}")
