import unreal,json,runpy
from pathlib import Path
root=Path(unreal.Paths.project_dir()).resolve()
lib=unreal.EditorAssetLibrary;edit=unreal.MaterialEditingLibrary
# Recreate original PBR material graphs, without replacing the preserved body meshes.
for filename,marker in [('import_vehicle_fleet.py',' opt=unreal.FbxImportUI()'),('import_trap_pickup.py','opt=unreal.FbxImportUI()')]:
 code=(root/'Content/Python'/filename).read_text(encoding='utf-8');exec(compile(code[:code.index(marker)],filename,'exec'),{})
paths=['/Game/Vehicles/TrapPickup/M_TrapPickup']
for name in ['RocketVan','FanHover','ShieldTruck','MagnetTow']:
 meta=json.loads((root/'SourceAssets/Vehicles'/name/'model.json').read_text())
 paths.extend('/Game/Vehicles/'+name+'/M_'+name+'_'+str(i) for i in range(len(meta['materials'])))
for path in paths:
 m=lib.load_asset(path);assert m,path
 # Flatten baked normal exaggeration, retaining painted detail and original UVs.
 n=edit.get_material_property_input_node(m,unreal.MaterialProperty.MP_NORMAL)
 if n:
  scale=edit.create_material_expression(m,unreal.MaterialExpressionConstant3Vector);scale.constant=unreal.LinearColor(.45,.45,1,1)
  mul=edit.create_material_expression(m,unreal.MaterialExpressionMultiply);edit.connect_material_expressions(n,'RGB',mul,'A');edit.connect_material_expressions(scale,'',mul,'B')
  normal=edit.create_material_expression(m,unreal.MaterialExpressionNormalize);edit.connect_material_expressions(mul,'',normal,'VectorInput');edit.connect_material_property(normal,'',unreal.MaterialProperty.MP_NORMAL)
 rough=edit.get_material_property_input_node(m,unreal.MaterialProperty.MP_ROUGHNESS)
 if rough:
  floor=edit.create_material_expression(m,unreal.MaterialExpressionMax);minimum=edit.create_material_expression(m,unreal.MaterialExpressionConstant);minimum.set_editor_property('r',.43);edit.connect_material_expressions(minimum,'',floor,'B')
  edit.connect_material_expressions(rough,'G' if isinstance(rough,unreal.MaterialExpressionTextureSample) else '',floor,'A');edit.connect_material_property(floor,'',unreal.MaterialProperty.MP_ROUGHNESS)
 edit.recompile_material(m);lib.save_loaded_asset(m,only_if_is_dirty=False)
runpy.run_path(str(root/'Content/Python/import_moving_fleet.py'),run_name='__main__')
# Small real mesh for the collectible banana lure.
tools=unreal.AssetToolsHelpers.get_asset_tools();opt=unreal.FbxImportUI();opt.import_mesh=True;opt.import_as_skeletal=False;opt.automated_import_should_detect_type=False;opt.mesh_type_to_import=unreal.FBXImportType.FBXIT_STATIC_MESH;opt.import_materials=False;opt.import_textures=False
opt.static_mesh_import_data.auto_generate_collision=False;opt.static_mesh_import_data.combine_meshes=True
t=unreal.AssetImportTask();t.filename=str(root/'SourceAssets/Props/SM_Banana.fbx');t.destination_path='/Game/Props/Banana';t.destination_name='SM_Banana';t.automated=True;t.replace_existing=True;t.options=opt;t.factory=unreal.FbxFactory();t.save=True;tools.import_asset_tasks([t])
mesh=lib.load_asset('/Game/Props/Banana/SM_Banana');assert mesh
mat=lib.load_asset('/Game/Props/Banana/M_Banana') or tools.create_asset('M_Banana','/Game/Props/Banana',unreal.Material,unreal.MaterialFactoryNew())
edit.delete_all_material_expressions(mat);v=edit.create_material_expression(mat,unreal.MaterialExpressionConstant3Vector);v.constant=unreal.LinearColor(1,.65,.025,1);edit.connect_material_property(v,'',unreal.MaterialProperty.MP_BASE_COLOR);c=edit.create_material_expression(mat,unreal.MaterialExpressionConstant);c.r=.7;edit.connect_material_property(c,'',unreal.MaterialProperty.MP_ROUGHNESS);edit.recompile_material(mat);mesh.set_material(0,mat);lib.save_loaded_asset(mat);lib.save_loaded_asset(mesh)
(root/'SourceAssets/ArenaFeedback/release-import.json').write_text(json.dumps(dict(materials=paths,banana=mesh.get_path_name(),map_modified=False),indent=2))
unreal.log('CR_RELEASE_IMPORT_OK')
