import unreal,json,runpy
from pathlib import Path
root=Path(unreal.Paths.project_dir()).resolve()
for script in ['import_moving_fleet.py','import_monkey_attack.py']:
 runpy.run_path(str(root/'Content/Python'/script),run_name='__main__')
levels=unreal.get_editor_subsystem(unreal.LevelEditorSubsystem);actors=unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
assert levels.load_level('/Game/Maps/CrashBowl')
all_actors=actors.get_all_level_actors()
def layout():
 return {a.get_path_name():str(a.get_actor_transform()) for a in actors.get_all_level_actors() if isinstance(a,(unreal.StaticMeshActor,unreal.PlayerStart,unreal.CRVehicle))}
before=layout()
bowls=[a for a in all_actors if isinstance(a,unreal.CRBowl)];assert len(bowls)==1
bowls[0].rebuild_arena()
assert before==layout(),'Authored actor transforms changed'
assert levels.save_current_level()
(root/'SourceAssets/ArenaFeedback/qa-preserved-layout.json').write_text(json.dumps({'actors':len(all_actors),'preserved_transforms':len(before),'before':before},indent=2),encoding='utf8')
unreal.log('CR_QA_IMPORT_MAP_OK preserved='+str(len(before)))
