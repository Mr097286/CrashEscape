"""Import compact feedback assets and update only tagged layout/gameplay additions."""
import unreal,json,math
from pathlib import Path
root=Path(unreal.Paths.project_dir()).resolve();src=root/'SourceAssets/ArenaFeedback'
lib=unreal.EditorAssetLibrary;tools=unreal.AssetToolsHelpers.get_asset_tools();edit=unreal.MaterialEditingLibrary
sub=unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem) or unreal.StaticMeshEditorSubsystem()
unreal.SystemLibrary.execute_console_command(None,'Interchange.FeatureFlags.Import.FBX 0')
def material(name,color,metal=0):
 path='/Game/Prototype/Debris/M_'+name
 m=lib.load_asset(path) if lib.does_asset_exist(path) else tools.create_asset('M_'+name,'/Game/Prototype/Debris',unreal.Material,unreal.MaterialFactoryNew())
 edit.delete_all_material_expressions(m)
 n=edit.create_material_expression(m,unreal.MaterialExpressionConstant3Vector);n.constant=unreal.LinearColor(*color,1);edit.connect_material_property(n,'',unreal.MaterialProperty.MP_BASE_COLOR)
 for value,prop in [(.63,unreal.MaterialProperty.MP_ROUGHNESS),(metal,unreal.MaterialProperty.MP_METALLIC)]:
  n=edit.create_material_expression(m,unreal.MaterialExpressionConstant);n.r=value;edit.connect_material_property(n,'',prop)
 edit.recompile_material(m);lib.save_loaded_asset(m);return m
mats={'Steel':material('Steel',(.12,.16,.19),.65),'Copper':material('Copper',(.34,.15,.06),.65),'Wood':material('Wood',(.34,.16,.055))}
for item in json.loads((src/'manifest.json').read_text()):
 name=item['name'];opt=unreal.FbxImportUI();opt.import_mesh=True;opt.import_as_skeletal=False;opt.mesh_type_to_import=unreal.FBXImportType.FBXIT_STATIC_MESH;opt.automated_import_should_detect_type=False;opt.import_materials=False;opt.import_textures=False
 opt.static_mesh_import_data.combine_meshes=True;opt.static_mesh_import_data.auto_generate_collision=True;opt.static_mesh_import_data.generate_lightmap_u_vs=False
 task=unreal.AssetImportTask();task.filename=str(src/(name+'.fbx'));task.destination_path='/Game/Prototype/Debris';task.destination_name='SM_'+name;task.options=opt;task.factory=unreal.FbxFactory();task.automated=True;task.replace_existing=True;task.save=True;tools.import_asset_tasks([task])
 mesh=lib.load_asset('/Game/Prototype/Debris/SM_'+name);assert mesh
 for i,slot in enumerate(mesh.get_editor_property('static_materials')):mesh.set_material(i,mats[str(slot.material_slot_name)])
 sub.remove_collisions(mesh);sub.add_simple_collisions(mesh,unreal.ScriptingCollisionShapeType.BOX)
 b=mesh.get_bounds().box_extent;assert max(b.x,b.y,b.z)<20,(name,mesh.get_bounds())
 lib.save_loaded_asset(mesh,only_if_is_dirty=False)
fx=lib.load_asset('/Game/Prototype/M_ArenaFX') if lib.does_asset_exist('/Game/Prototype/M_ArenaFX') else tools.create_asset('M_ArenaFX','/Game/Prototype',unreal.Material,unreal.MaterialFactoryNew())
edit.delete_all_material_expressions(fx);fx.set_editor_property('blend_mode',unreal.BlendMode.BLEND_TRANSLUCENT);fx.set_editor_property('two_sided',True)
color=edit.create_material_expression(fx,unreal.MaterialExpressionVectorParameter);color.set_editor_property('parameter_name','Color');color.set_editor_property('default_value',unreal.LinearColor(.8,.4,.03,1))
opacity=edit.create_material_expression(fx,unreal.MaterialExpressionScalarParameter);opacity.set_editor_property('parameter_name','Opacity');opacity.set_editor_property('default_value',.6)
edit.connect_material_property(color,'',unreal.MaterialProperty.MP_BASE_COLOR);edit.connect_material_property(color,'',unreal.MaterialProperty.MP_EMISSIVE_COLOR);edit.connect_material_property(opacity,'',unreal.MaterialProperty.MP_OPACITY)
edit.recompile_material(fx);lib.save_loaded_asset(fx)
for name in ['Impact','Engine','Warning','Repair','Monkey']:
 task=unreal.AssetImportTask();task.filename=str(src/(name+'.wav'));task.destination_path='/Game/Audio/FX';task.destination_name='SW_'+name;task.factory=unreal.SoundFactory();task.automated=True;task.replace_existing=True;task.save=True;tools.import_asset_tasks([task])
 sound=lib.load_asset('/Game/Audio/FX/SW_'+name);assert sound;sound.set_editor_property('looping',name=='Engine');sound.set_editor_property('compression_quality',70);lib.save_loaded_asset(sound)
atten=lib.load_asset('/Game/Audio/FX/SA_Vehicles') if lib.does_asset_exist('/Game/Audio/FX/SA_Vehicles') else tools.create_asset('SA_Vehicles','/Game/Audio/FX',unreal.SoundAttenuation,unreal.SoundAttenuationFactory())
settings=atten.get_editor_property('attenuation');settings.set_editor_property('attenuate',True);settings.set_editor_property('spatialize',True);settings.set_editor_property('attenuation_shape_extents',unreal.Vector(300,0,0));settings.set_editor_property('falloff_distance',3000);atten.set_editor_property('attenuation',settings);lib.save_loaded_asset(atten)
unreal.log('CR_FEEDBACK_IMPORT_OK')

levels=unreal.get_editor_subsystem(unreal.LevelEditorSubsystem);actors=unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
assert levels.load_level('/Game/Maps/CrashBowl')
world=unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
all_actors=actors.get_all_level_actors()
cars=[a for a in all_actors if isinstance(a,unreal.CRVehicle)]
starts=[a for a in all_actors if isinstance(a,unreal.PlayerStart) and str(a.player_start_tag).startswith('CR_Start_')]
def transform(a):return str(a.get_actor_transform())
preserved={a.get_path_name():transform(a) for a in all_actors if isinstance(a,unreal.StaticMeshActor)}
def ground(x,y):
 hit=unreal.SystemLibrary.line_trace_single(world,unreal.Vector(x,y,2400),unreal.Vector(x,y,-1000),unreal.TraceTypeQuery.TRACE_TYPE_QUERY1,False,cars+starts,unreal.DrawDebugTrace.NONE,True)
 assert hit is not None,(x,y)
 return hit.to_tuple()[5].z
def clear(p,rot,extent):
 # Terrain is already sampled separately; an upright probe otherwise touches a bank.
 ignored=cars+starts+[a for a in all_actors if isinstance(a,unreal.CRBowl)]
 hit=unreal.SystemLibrary.box_trace_single(world,p,p+unreal.Vector(.1,0,0),extent,rot,unreal.TraceTypeQuery.TRACE_TYPE_QUERY1,False,ignored,unreal.DrawDebugTrace.NONE,True)
 return hit is None or not hit.to_tuple()[0]
def place_ring(a,radius,is_car):
 if a.actor_has_tag('CR_WideRing_v2'):return
 p=a.get_actor_location();angle=math.atan2(p.y,p.x);chosen=None
 for da in [0,2,-2,4,-4,6,-6]:
  for dr in [0,120,-120,240,-240]:
   t=angle+math.radians(da);x,y=(radius+dr)*math.cos(t),(radius+dr)*math.sin(t);z=ground(x,y)
   rot=unreal.Rotator(yaw=math.degrees(t)+180);pos=unreal.Vector(x,y,z+(130 if is_car else 110))
   if clear(pos,rot,unreal.Vector(270,155,65) if is_car else unreal.Vector(45,45,86)):
    chosen=(pos,rot);break
  if chosen:break
 assert chosen,('No clear ring slot',a.get_actor_label())
 a.set_actor_location(chosen[0],False,False);a.set_actor_rotation(chosen[1],False)
 if is_car:a.park_on_ground()
 a.tags=list(a.tags)+['CR_WideRing_v2']
for a in cars:place_ring(a,4600,True)
for a in starts:place_ring(a,5050,False)
def existing(tag):return next((a for a in actors.get_all_level_actors() if a.actor_has_tag(tag)),None)
def station(tag,label,p,yaw,kind):
 if existing(tag):return
 p.z=ground(p.x,p.y)+3
 a=actors.spawn_actor_from_class(unreal.CRArenaStation,p,unreal.Rotator(yaw=yaw));a.set_editor_property('kind',kind);a.update_appearance()
 a.set_actor_label(label);a.set_folder_path('Gameplay/Activities');a.tags=[tag]
 return a
garages=[a for a in all_actors if isinstance(a,unreal.StaticMeshActor) and a.static_mesh_component.static_mesh and 'P06_Garage' in a.static_mesh_component.static_mesh.get_name()]
for i,g in enumerate(garages):
 a=station('CR_RepairBay_%d'%i,'Repair_Garage_%02d'%(i+1),g.get_actor_location()+g.get_actor_right_vector()*900,g.get_actor_rotation().yaw+90,unreal.CRArenaStationKind.REPAIR)
lever=station('CR_MeteorLever','Meteor_Lever',unreal.Vector(-2000,0,0),0,unreal.CRArenaStationKind.METEOR)
if lever:
 lever.set_editor_property('cooldown_seconds',75);lever.set_editor_property('meteor_landing_offset',unreal.Vector(2300,0,0))
# Two optional shortcut ramps; authored decorations are never relocated.
for i,(x,y,yaw) in enumerate([(-1900,-1900,35),(1900,1900,215)]):
 tag='CR_Shortcut_%d'%i
 if existing(tag):continue
 p=unreal.Vector(x,y,ground(x,y)+120);rot=unreal.Rotator(yaw=yaw)
 if not clear(p,rot,unreal.Vector(520,330,110)):continue
 a=actors.spawn_actor_from_class(unreal.StaticMeshActor,unreal.Vector(x,y,p.z-122),rot)
 a.static_mesh_component.set_static_mesh(lib.load_asset('/Game/Environment/Toy/Meshes/SM_P02_RampAndStump'));a.static_mesh_component.set_collision_profile_name('BlockAll');a.set_actor_scale3d(unreal.Vector(1.25,1.25,1.25));a.tags=[tag];a.set_actor_label('Shortcut_Ramp_%d'%(i+1));a.set_folder_path('Environment/Routes')
for a in all_actors:
 if a.get_path_name() in preserved:assert transform(a)==preserved[a.get_path_name()],a.get_actor_label()
assert unreal.FEEditorLibrary.prepare_navigation(world)
assert levels.save_current_level()
(src/'integration.json').write_text(json.dumps(dict(vehicles=len(cars),player_starts=len(starts),preserved_decorations=len(preserved),garages=len(garages),car_radius_cm=4600,player_radius_cm=5050),indent=2))
unreal.log('CR_ARENA_FEATURES_MAP_OK existing decorations preserved='+str(len(preserved)))

