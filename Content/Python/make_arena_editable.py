"""One-time conversion: placed actors remain authoritative after hand editing."""
import unreal,json,math
from pathlib import Path
root=Path(unreal.Paths.project_dir()).resolve()
levels=unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
actors=unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
assert levels.load_level('/Game/Maps/CrashBowl')
all_actors=actors.get_all_level_actors()
world=unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
def floor_height(x,y):
    hit=unreal.SystemLibrary.line_trace_single(world,unreal.Vector(x,y,1800),unreal.Vector(x,y,-600),unreal.TraceTypeQuery.TRACE_TYPE_QUERY1,False,[],unreal.DrawDebugTrace.NONE,True)
    assert hit is not None,(x,y)
    return hit.to_tuple()[5].z
scenery=next(a for a in all_actors if isinstance(a,unreal.CRScenery))
records=[]
if not scenery.get_editor_property('editable_layout'):
    tree_id=2000000
    for component in scenery.get_components_by_class(unreal.HierarchicalInstancedStaticMeshComponent):
        mesh=component.get_editor_property('static_mesh')
        group=component.get_name()
        for i in range(component.get_instance_count()):
            t=component.get_instance_transform(i,world_space=True)
            a=actors.spawn_actor_from_class(unreal.StaticMeshActor,t.translation,t.rotation.rotator())
            sm=a.static_mesh_component;sm.set_static_mesh(mesh);sm.set_mobility(unreal.ComponentMobility.STATIC)
            a.set_actor_scale3d(t.scale3d)
            distant=group.startswith('DistantToy')
            tree=group.startswith('ToyTree')
            ramp=group=='ToyProp1';puddle=group=='ToyProp4'
            sm.set_collision_profile_name('NoCollision' if distant or puddle else 'BlockAll')
            if not ramp and not puddle:
                sm.set_editor_property('can_character_step_up_on',unreal.CanBeCharacterBase.ECB_NO)
                sm.set_walkable_slope_override(unreal.WalkableSlopeOverride(walkable_slope_behavior=unreal.WalkableSlopeBehavior.WALKABLE_SLOPE_UNWALKABLE,walkable_slope_angle=0))
            sm.set_editor_property('cast_shadow',not distant)
            tags=['CR_EditableScenery']
            if tree:
                tags+=['CR_AmbushTree','CR_TreeID_'+str(tree_id)];tree_id+=1
            a.set_editor_property('tags',tags)
            category='DistantForest' if distant else 'Trees' if tree else 'ArenaProps'
            a.set_folder_path('Environment/'+category)
            a.set_actor_label(mesh.get_name().removeprefix('SM_')+'_%03d'%i)
            records.append(dict(label=a.get_actor_label(),group=group))
    scenery.set_editor_property('editable_layout',True)
    # Setting a property need not rerun native construction under the commandlet.
    for component in scenery.get_components_by_class(unreal.HierarchicalInstancedStaticMeshComponent):component.clear_instances()
if not any(isinstance(a,unreal.CRVehicle) for a in all_actors):
    kinds=[unreal.CRVehicleKind.JUMPER,unreal.CRVehicleKind.ROCKET,unreal.CRVehicleKind.TRAP,unreal.CRVehicleKind.HOVER,unreal.CRVehicleKind.SHIELD,unreal.CRVehicleKind.MAGNET,unreal.CRVehicleKind.TRAP,unreal.CRVehicleKind.BIKE]
    for i in range(24):
        angle=math.tau*i/24;x,y=3650*math.cos(angle),3650*math.sin(angle)
        a=actors.spawn_actor_from_class(unreal.CRVehicle,unreal.Vector(x,y,floor_height(x,y)+90),unreal.Rotator(yaw=math.degrees(angle)+180))
        a.set_editor_property('kind',kinds[i%8]);a.configure(kinds[i%8]);a.park_on_ground()
        a.set_folder_path('Gameplay/Vehicles');a.set_actor_label('Vehicle_%02d_%s'%(i+1,str(kinds[i%8]).split('.')[-1]))
        a.set_editor_property('tags',['CR_PlacedVehicle','CR_CarSlot_%02d'%i])
if not any(isinstance(a,unreal.PlayerStart) and str(a.get_editor_property('player_start_tag')).startswith('CR_Start_') for a in all_actors):
    for i in range(15):
        angle=math.tau*i/15;x,y=4200*math.cos(angle),4200*math.sin(angle)
        a=actors.spawn_actor_from_class(unreal.PlayerStart,unreal.Vector(x,y,floor_height(x,y)+110),unreal.Rotator(yaw=math.degrees(angle)+180))
        a.set_editor_property('player_start_tag','CR_Start_%02d'%i);a.set_actor_label('PlayerStart_%02d'%(i+1));a.set_folder_path('Gameplay/PlayerStarts')
world=unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
assert unreal.FEEditorLibrary.prepare_navigation(world)
unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).set_level_viewport_camera_info(unreal.Vector(-7500,-8800,9000),unreal.Rotator(pitch=-38,yaw=48))
assert levels.save_current_level()
(root/'SourceAssets/Environment/Toy/editable-layout-report.json').write_text(json.dumps(dict(converted=records,vehicles=24,player_starts=15),indent=2))
unreal.log('CR_EDITABLE_ARENA_OK objects='+str(len(records)))
