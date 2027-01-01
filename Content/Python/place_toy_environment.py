import unreal,json
from pathlib import Path
root=Path(unreal.Paths.project_dir()).resolve()
levels=unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
actors=unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
assert levels.load_level('/Game/Maps/CrashBowl')
for a in actors.get_all_level_actors():
    if isinstance(a,unreal.CRScenery):assert actors.destroy_actor(a)
scenery=actors.spawn_actor_from_class(unreal.CRScenery,unreal.Vector(0,0,0))
scenery.set_actor_label('CR_Toy_Forest_And_Arena_Props');scenery.set_folder_path('Environment/Toy')
world=unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
assert unreal.FEEditorLibrary.prepare_navigation(world)
assert levels.save_current_level()
report=[]
for component in scenery.get_components_by_class(unreal.HierarchicalInstancedStaticMeshComponent):
    mesh=component.get_editor_property('static_mesh');count=component.get_instance_count()
    assert mesh and count>0,component.get_name()
    report.append(dict(group=component.get_name(),mesh=mesh.get_path_name(),instances=count))
(root/'SourceAssets/Environment/Toy/placement-report.json').write_text(json.dumps(report,indent=2))
unreal.log('CR_TOY_PLACEMENT_OK groups='+str(len(report))+' instances='+str(sum(x['instances'] for x in report)))
