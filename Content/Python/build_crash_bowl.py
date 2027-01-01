import math
import unreal

levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
path = '/Game/Maps/CrashBowl'
if unreal.EditorAssetLibrary.does_asset_exist(path):
    raise RuntimeError('CrashBowl already exists; preserving the saved level.')
assert levels.new_level(path)
bowl = actors.spawn_actor_from_class(unreal.CRBowl, unreal.Vector(0,0,0))
bowl.set_actor_label('Derby_Field_160x120m_Shallow_Banks')
cube = unreal.load_asset('/Engine/BasicShapes/Cube.Cube')
base = unreal.load_asset('/Game/Prototype/M_Prototype')
tools = unreal.AssetToolsHelpers.get_asset_tools()
mat = unreal.load_asset('/Game/Prototype/MI_BowlSurroundings')
if not mat:
    mat = tools.create_asset('MI_BowlSurroundings','/Game/Prototype',unreal.MaterialInstanceConstant,unreal.MaterialInstanceConstantFactoryNew())
    unreal.MaterialEditingLibrary.set_material_instance_parent(mat,base)
    unreal.MaterialEditingLibrary.set_material_instance_vector_parameter_value(mat,'Color',unreal.LinearColor(.045,.07,.085,1))
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
# A large non-playable background prevents black voids when looking past the rim.
ground = actors.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(0,0,-180))
ground.set_actor_label('Scenery_Background_500m')
ground.static_mesh_component.set_static_mesh(cube)
ground.static_mesh_component.set_material(0,mat)
ground.static_mesh_component.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
ground.set_actor_scale3d(unreal.Vector(500,500,1))
obstacle_mat = unreal.load_asset('/Game/Prototype/MI_Obstacles')
for i,(x,y) in enumerate([(-700,-450),(700,450),(-650,650),(650,-650)]):
    obstacle = actors.spawn_actor_from_class(unreal.StaticMeshActor,unreal.Vector(x,y,65))
    obstacle.set_actor_label('Centre_Obstacle_%02d'%i)
    obstacle.static_mesh_component.set_static_mesh(cube)
    obstacle.static_mesh_component.set_material(0,obstacle_mat)
    obstacle.set_actor_scale3d(unreal.Vector(3.2,1.6,1.3))
for i in range(15):
    angle=2*math.pi*i/15
    start=actors.spawn_actor_from_class(unreal.PlayerStart,unreal.Vector(2350*math.cos(angle),2350*math.sin(angle),115))
    start.set_actor_label('PlayerStart_%02d'%(i+1))
sun=actors.spawn_actor_from_class(unreal.DirectionalLight,unreal.Vector(0,0,4000),unreal.Rotator(-55,-35,0))
sun.light_component.set_mobility(unreal.ComponentMobility.MOVABLE)
sun.light_component.set_intensity(3.0)
actors.spawn_actor_from_class(unreal.SkyAtmosphere,unreal.Vector(0,0,0))
sky=actors.spawn_actor_from_class(unreal.SkyLight,unreal.Vector(0,0,1000))
sky.light_component.set_mobility(unreal.ComponentMobility.MOVABLE)
sky.light_component.set_intensity(0.8)
world=unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
assert unreal.FEEditorLibrary.prepare_navigation(world)
assert levels.save_current_level()
unreal.log('CR_DERBY_MAP_OK: 160x120m, 5m bank, 15 starts; old CrashArena preserved')
