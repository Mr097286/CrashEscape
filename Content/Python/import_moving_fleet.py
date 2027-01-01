import unreal,json,re
from pathlib import Path
root=Path(unreal.Paths.project_dir()).resolve();src=root/'SourceAssets/Vehicles/MovingFleet'
lib=unreal.EditorAssetLibrary;tools=unreal.AssetToolsHelpers.get_asset_tools();edit=unreal.MaterialEditingLibrary
unreal.SystemLibrary.execute_console_command(None,'Interchange.FeatureFlags.Import.FBX 0')
sub=unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem) or unreal.StaticMeshEditorSubsystem()
data=json.loads((src/'fleet.json').read_text());report=[];headers=[]
for vehicle in data:
 name=vehicle['name'];folder='/Game/Vehicles/MovingFleet/'+name;materials={}
 for label,color,rough,metal in [('MF_Rubber',[.018,.024,.032],.8,0),('MF_Steel',[.09,.12,.15],.4,.4),('MF_Accent',vehicle['accent'],.4,.2),('MF_White',[.8,.87,.88],.45,0)]:
  path=folder+'/'+label;m=lib.load_asset(path) if lib.does_asset_exist(path) else tools.create_asset(label,folder,unreal.Material,unreal.MaterialFactoryNew())
  edit.delete_all_material_expressions(m)
  n=edit.create_material_expression(m,unreal.MaterialExpressionVectorParameter);n.set_editor_property('parameter_name','Color');n.set_editor_property('default_value',unreal.LinearColor(*color,1));edit.connect_material_property(n,'',unreal.MaterialProperty.MP_BASE_COLOR)
  for value,prop in [(rough,unreal.MaterialProperty.MP_ROUGHNESS),(metal,unreal.MaterialProperty.MP_METALLIC)]:
   n=edit.create_material_expression(m,unreal.MaterialExpressionConstant);n.set_editor_property('r',value);edit.connect_material_property(n,'',prop)
  edit.recompile_material(m);lib.save_loaded_asset(m);materials[label]=m
 rows=[]
 for p in vehicle['parts']:
  # These are generated assets; discard the initial import's cached FBX orientation.
  if lib.does_asset_exist(folder+'/'+p['name']):lib.delete_asset(folder+'/'+p['name'])
  opt=unreal.FbxImportUI();opt.import_mesh=True;opt.import_as_skeletal=False;opt.mesh_type_to_import=unreal.FBXImportType.FBXIT_STATIC_MESH;opt.automated_import_should_detect_type=False;opt.import_materials=False;opt.import_textures=False
  imp=opt.static_mesh_import_data;imp.combine_meshes=True;imp.auto_generate_collision=False;imp.generate_lightmap_u_vs=False;imp.transform_vertex_to_absolute=True;imp.normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS_AND_TANGENTS;imp.import_rotation=unreal.Rotator(pitch=0,yaw=180,roll=0)
  task=unreal.AssetImportTask();task.filename=str(src/name/(p['name']+'.fbx'));task.destination_path=folder;task.destination_name=p['name'];task.automated=True;task.replace_existing=True;task.replace_existing_settings=True;task.options=opt;task.factory=unreal.FbxFactory();task.save=True;tools.import_asset_tasks([task])
  mesh=lib.load_asset(folder+'/'+p['name']);assert mesh,p['name']
  for i,slot in enumerate(mesh.get_editor_property('static_materials')):
   slotname=str(slot.get_editor_property('material_slot_name'))
   if slotname.startswith('Slot_'):
    idx=int(re.match(r'Slot_(\d+)',slotname)[1]);mat=lib.load_asset('/Game/Vehicles/'+name+('/M_TrapPickup' if name=='TrapPickup' else '/M_'+name+'_'+str(idx)))
   else:mat=materials[slotname]
   assert mat,(name,slotname);mesh.set_material(i,mat)
  sub.remove_collisions(mesh);sub.add_simple_collisions(mesh,unreal.ScriptingCollisionShapeType.NDOP26)
  mesh.get_editor_property('body_setup').set_editor_property('collision_trace_flag',unreal.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX)
  b=mesh.get_bounds();expected=[(p['bounds_cm'][0][a]+p['bounds_cm'][1][a])/2 for a in range(3)];expected[0]*=-1
  assert max(abs(v-e) for v,e in zip([b.origin.x,b.origin.y,b.origin.z],expected))<.2,(name,p['name'],b.origin,expected)
  lib.save_loaded_asset(mesh,only_if_is_dirty=False)
  rows.append('    {TEXT("%s.%s"),FVector(%sf,%sf,%sf),%d,%.5ff}'%(folder+'/'+p['name'],p['name'],*[-p['offset_cm'][0],-p['offset_cm'][1],p['offset_cm'][2]],p['type'],p['radius_cm']))
  report.append(dict(vehicle=name,part=p['name'],source_triangles=p['triangles'],collision_hulls=sub.get_convex_collision_count(mesh)))
 headers.append('inline const FPart '+name+'Parts[]={\n'+',\n'.join(rows)+'\n};')
 lib.save_directory(folder,only_if_is_dirty=False,recursive=True)
lines=['#pragma once','#include "CRGame.h"','namespace CRMovingFleet {','struct FPart { const TCHAR* Path; FVector Offset; int32 Type; float Radius; };','struct FModel { ECRVehicleKind Kind; const FPart* Parts; int32 Count; FVector Extent; FVector Contacts[4]; float Scale; };']+headers
lines.append('inline const FModel Models[]={')
for v in data:
 vec=lambda p:'FVector('+','.join('%.5ff'%x for x in p)+')'
 lines.append('{ECRVehicleKind::%s,%sParts,UE_ARRAY_COUNT(%sParts),%s,{%s},%.3ff},'%(v['kind'],v['name'],v['name'],vec(v['extent_cm']),','.join(vec([-p[0],-p[1],p[2]]) for p in v['contacts_cm']),v['scale']))
lines+=['};','inline const FModel* Find(ECRVehicleKind Kind){for(const auto& M:Models)if(M.Kind==Kind)return &M;return nullptr;}','}']
header=root/'Source/CrashEscape/CRMovingFleetData.h';code='\n'.join(lines)
if not header.exists() or header.read_text(encoding='utf-8')!=code:header.write_text(code,encoding='utf-8')
(src/'ue-import-report.json').write_text(json.dumps(report,indent=2));unreal.log('CR_MOVING_FLEET_IMPORT_OK parts='+str(len(report)))

