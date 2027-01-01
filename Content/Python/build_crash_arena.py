import unreal

levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
tools = unreal.AssetToolsHelpers.get_asset_tools()
path = '/Game/Maps/CrashArena'
if unreal.EditorAssetLibrary.does_asset_exist(path):
    raise RuntimeError('Arena already exists; preserving it. Open and edit it normally.')
assert levels.new_level(path)
cube = unreal.load_asset('/Engine/BasicShapes/Cube.Cube')
base = unreal.load_asset('/Game/Prototype/M_Prototype')

def material(name, rgb):
    mat = tools.create_asset(name, '/Game/Prototype', unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    unreal.MaterialEditingLibrary.set_material_instance_parent(mat, base)
    unreal.MaterialEditingLibrary.set_material_instance_vector_parameter_value(mat, 'Color', unreal.LinearColor(*rgb, 1))
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    return mat

floor = material('MI_Arena', (.10, .15, .18))
wall = material('MI_Boundary', (.12, .3, .4))
cover = material('MI_Obstacles', (.85, .32, .055))
lines = material('MI_Lines', (.4, .58, .58))

def block(name, position, scale, mat, collision=True):
    actor = actors.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(*position))
    actor.set_actor_label(name)
    actor.static_mesh_component.set_static_mesh(cube)
    actor.static_mesh_component.set_material(0, mat)
    actor.set_actor_scale3d(unreal.Vector(*scale))
    if not collision:
        actor.static_mesh_component.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    return actor

block('Floor_128m', (0, 0, -50), (128, 128, 1), floor)
for name, position, scale in [
    ('North', (0, 6000, 150), (120, .4, 3)),
    ('South', (0, -6000, 150), (120, .4, 3)),
    ('East', (6000, 0, 150), (.4, 120, 3)),
    ('West', (-6000, 0, 150), (.4, 120, 3))]:
    block('Boundary_' + name, position, scale, wall)
# Open lanes and low obstacles; jump cars can clear these blocks.
for i, (x, y) in enumerate([(-2500,-2100), (2500,-2100), (-2500,2100), (2500,2100), (-1000,0), (1000,0), (-4500,0), (4500,0)]):
    block('Jumpable_Block_%02d' % i, (x,y,75), (4,2,1.5), cover)
for axis in range(2):
    for offset in [-4400, -2200, 0, 2200, 4400]:
        position = (offset,0,1) if axis == 0 else (0,offset,1)
        scale = (.06,116,.01) if axis == 0 else (116,.06,.01)
        block('Ground_Guide_%s_%s' % (axis,offset), position, scale, lines, False)
for i in range(15):
    x, y = -4200+(i%6)*1680, -3300+(i//6)*2200-370
    start = actors.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(x,y,110))
    start.set_actor_label('PlayerStart_%02d' % (i+1))
sun = actors.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(0,0,1000), unreal.Rotator(-55,-35,0))
sun.light_component.set_mobility(unreal.ComponentMobility.MOVABLE)
sun.light_component.set_intensity(3.0)
actors.spawn_actor_from_class(unreal.SkyAtmosphere, unreal.Vector(0,0,0))
sky = actors.spawn_actor_from_class(unreal.SkyLight, unreal.Vector(0,0,600))
sky.light_component.set_mobility(unreal.ComponentMobility.MOVABLE)
sky.light_component.set_intensity(0.7)
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
assert unreal.FEEditorLibrary.prepare_navigation(world)
assert len([a for a in actors.get_all_level_actors() if isinstance(a, unreal.PlayerStart)]) == 15
assert levels.save_current_level()
if not unreal.EditorAssetLibrary.does_asset_exist('/Game/Maps/MainMenu'):
    assert levels.new_level('/Game/Maps/MainMenu')
    assert levels.save_current_level()
unreal.log('CR_MAPS_OK: 120m arena, navigation, 15 starts, main menu')
