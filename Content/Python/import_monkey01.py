"""Import the Monkey 01 skeletal mesh, material and animations."""

import os
from pathlib import Path

import unreal


FOLDER = "/Game/Characters/Monkey01"
SOURCE = Path(os.environ.get("CR_MONKEY01_SOURCE_DIR") or
              Path(unreal.Paths.project_dir()) / "SourceAssets/Monkeys/Monkey01")
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
ASSETS = unreal.EditorAssetLibrary
MATERIALS = unreal.MaterialEditingLibrary


def load(name, asset_type):
    asset = ASSETS.load_asset(f"{FOLDER}/{name}")
    if not isinstance(asset, asset_type):
        raise RuntimeError(f"Missing {asset_type.__name__} {name}")
    return asset


def import_file(filename, name, asset_type, options=None):
    source = SOURCE / filename
    if not source.is_file():
        raise FileNotFoundError(source)
    task = unreal.AssetImportTask()
    task.filename = str(source)
    task.destination_path = FOLDER
    task.destination_name = name
    task.automated = True
    task.replace_existing = True
    task.replace_existing_settings = True
    task.save = False
    if options is not None:
        task.options = options
        task.factory = unreal.FbxFactory()
    TOOLS.import_asset_tasks([task])
    return load(name, asset_type)


def fbx_options(skeleton, animation_only):
    options = unreal.FbxImportUI()
    options.automated_import_should_detect_type = False
    options.import_as_skeletal = True
    options.import_mesh = not animation_only
    options.import_animations = animation_only
    options.import_materials = False
    options.import_textures = False
    options.create_physics_asset = False
    options.mesh_type_to_import = (unreal.FBXImportType.FBXIT_ANIMATION if animation_only
                                   else unreal.FBXImportType.FBXIT_SKELETAL_MESH)
    if skeleton is not None:
        options.skeleton = skeleton
    options.skeletal_mesh_import_data.normal_import_method = unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS
    for data in (options.skeletal_mesh_import_data, options.anim_sequence_import_data):
        data.import_uniform_scale = 100.0
        data.force_front_x_axis = True
    return options


def matte_material(texture):
    name = "M_Monkey01"
    material = (load(name, unreal.Material) if ASSETS.does_asset_exist(f"{FOLDER}/{name}")
                else TOOLS.create_asset(name, FOLDER, unreal.Material, unreal.MaterialFactoryNew()))
    MATERIALS.delete_all_material_expressions(material)
    base = MATERIALS.create_material_expression(material, unreal.MaterialExpressionTextureSample, -450, 0)
    base.texture = texture
    base.sampler_type = unreal.MaterialSamplerType.SAMPLERTYPE_COLOR
    assert MATERIALS.connect_material_property(base, "RGB", unreal.MaterialProperty.MP_BASE_COLOR)
    for row, value, material_property in [
        (1, 0.84, unreal.MaterialProperty.MP_ROUGHNESS),
        (2, 0.20, unreal.MaterialProperty.MP_SPECULAR),
    ]:
        node = MATERIALS.create_material_expression(material, unreal.MaterialExpressionConstant, -380, row * 110)
        node.r = value
        assert MATERIALS.connect_material_property(node, "", material_property)
    MATERIALS.set_material_usage(material, unreal.MaterialUsage.MATUSAGE_SKELETAL_MESH)
    MATERIALS.recompile_material(material)
    return material


def import_ground_clips(skeleton):
    clips = []
    for role in ("Idle", "Run", "Fall", "Swipe"):
        name = f"A_Monkey01_{role}"
        clip = import_file(f"Monkey01_{role}.fbx", name, unreal.AnimSequence, fbx_options(skeleton, True))
        assert clip.get_editor_property("skeleton") == skeleton, f"Wrong skeleton on {name}"
        assert .55 <= clip.get_play_length() <= 1.8, f"Unexpected length of {name}: {clip.get_play_length():.3f}s"
        clip.set_editor_property("enable_root_motion", False)
        assert ASSETS.save_loaded_asset(clip, only_if_is_dirty=False), f"Could not save {name}"
        clips.append((name, clip.get_play_length()))
    unreal.log(f"CR_MONKEY01_GROUND_IMPORT_OK clips={clips}")


def main():
    mesh_name = "SK_Monkey01"
    if os.environ.get("CR_MONKEY01_GROUND_ONLY") == "1":
        import_ground_clips(load(mesh_name, unreal.SkeletalMesh).get_editor_property("skeleton"))
        return
    existing = ASSETS.does_asset_exist(f"{FOLDER}/{mesh_name}")
    skeleton = load(mesh_name, unreal.SkeletalMesh).get_editor_property("skeleton") if existing else None
    mesh = import_file("Monkey01_Skeletal.fbx", mesh_name, unreal.SkeletalMesh, fbx_options(skeleton, False))
    skeleton = mesh.get_editor_property("skeleton")
    bounds = mesh.get_bounds()
    assert skeleton and 85 < 2 * bounds.box_extent.z < 110, f"Unexpected Monkey01 mesh bounds {bounds}"

    clips = []
    for role in ("HoodStrike", "RoofStrike"):
        name = f"A_Monkey01_{role}"
        clip = import_file(f"Monkey01_{role}.fbx", name, unreal.AnimSequence, fbx_options(skeleton, True))
        assert clip.get_editor_property("skeleton") == skeleton, f"Wrong skeleton on {name}"
        assert 1.6 <= clip.get_play_length() <= 2.0, f"Unexpected length of {name}: {clip.get_play_length():.3f}s"
        clip.set_editor_property("enable_root_motion", False)
        clip.set_editor_property("force_root_lock", False)
        clips.append(clip)

    texture = import_file("Monkey01_BaseColor.png", "T_Monkey01_BaseColor", unreal.Texture2D)
    texture.set_editor_property("srgb", True)
    texture.set_editor_property("max_texture_size", 2048)
    material = matte_material(texture)
    slots = mesh.get_editor_property("materials")
    assert len(slots) == 1, f"Unexpected monkey material count: {len(slots)}"
    slot = slots[0]
    slot.set_editor_property("material_interface", material)
    slots[0] = slot
    mesh.set_editor_property("materials", slots)
    assert mesh.get_editor_property("materials")[0].get_editor_property("material_interface") == material

    for asset in (texture, material, skeleton, mesh, *clips):
        assert ASSETS.save_loaded_asset(asset, only_if_is_dirty=False), f"Could not save {asset.get_path_name()}"
    unreal.log(
        f"CR_MONKEY01_IMPORT_OK mesh={mesh.get_path_name()} bounds={bounds} "
        f"clips={[(clip.get_name(), clip.get_play_length()) for clip in clips]}"
    )
    if all((SOURCE / f"Monkey01_{role}.fbx").is_file() for role in ("Idle", "Run", "Fall", "Swipe")):
        import_ground_clips(skeleton)


main()
