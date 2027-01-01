import unreal
from pathlib import Path
root=Path(unreal.Paths.project_dir()).resolve();folder='/Game/Vehicles/UserJumpKart'
lib=unreal.EditorAssetLibrary;tools=unreal.AssetToolsHelpers.get_asset_tools();edit=unreal.MaterialEditingLibrary
unreal.SystemLibrary.execute_console_command(None,'Interchange.FeatureFlags.Import.FBX 0')
materials={}
for name,col,metal in [('M_KartLiner',(.018,.024,.03),0),('M_KartSteel',(.15,.18,.21),.65)]:
    mat=lib.load_asset(folder+'/'+name) if lib.does_asset_exist(folder+'/'+name) else tools.create_asset(name,folder,unreal.Material,unreal.MaterialFactoryNew())
    edit.delete_all_material_expressions(mat)
    node=edit.create_material_expression(mat,unreal.MaterialExpressionConstant3Vector,-300,0);node.set_editor_property('constant',unreal.LinearColor(*col,1));edit.connect_material_property(node,'',unreal.MaterialProperty.MP_BASE_COLOR)
    for y,value,prop in [(150,.6,unreal.MaterialProperty.MP_ROUGHNESS),(250,metal,unreal.MaterialProperty.MP_METALLIC)]:
        n=edit.create_material_expression(mat,unreal.MaterialExpressionConstant,-300,y);n.set_editor_property('r',value);edit.connect_material_property(n,'',prop)
    edit.recompile_material(mat);lib.save_loaded_asset(mat,only_if_is_dirty=False);materials[name]=mat
opt=unreal.FbxImportUI();opt.set_editor_property('import_mesh',True);opt.set_editor_property('import_as_skeletal',False);opt.set_editor_property('mesh_type_to_import',unreal.FBXImportType.FBXIT_STATIC_MESH)
opt.set_editor_property('automated_import_should_detect_type',False);opt.set_editor_property('import_materials',False);opt.set_editor_property('import_textures',False)
data=opt.static_mesh_import_data;data.set_editor_property('combine_meshes',True);data.set_editor_property('auto_generate_collision',False);data.set_editor_property('import_uniform_scale',1.)
data.set_editor_property('generate_lightmap_u_vs',False);data.set_editor_property('transform_vertex_to_absolute',True)
task=unreal.AssetImportTask();task.set_editor_property('filename',str(root/'SourceAssets/Vehicles/UserJumpKart/Parts/UK_Chassis.fbx'));task.set_editor_property('destination_path',folder+'/Parts');task.set_editor_property('destination_name','UK_Chassis')
task.set_editor_property('automated',True);task.set_editor_property('replace_existing',True);task.set_editor_property('save',True);task.set_editor_property('options',opt);task.set_editor_property('factory',unreal.FbxFactory())
tools.import_asset_tasks([task]);mesh=lib.load_asset(folder+'/Parts/UK_Chassis');assert mesh
for i,slot in enumerate(mesh.get_editor_property('static_materials')):
    mesh.set_material(i,materials['M_KartSteel' if 'Steel' in str(slot.material_slot_name) else 'M_KartLiner'])
bounds=mesh.get_bounds();assert 180<bounds.box_extent.x<240,str(bounds)
lib.save_loaded_asset(mesh,only_if_is_dirty=False);unreal.log('CR_CHASSIS_IMPORT_OK '+str(bounds))
sub=unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem) or unreal.StaticMeshEditorSubsystem()
for name in ['UK_Wheel_FL','UK_Wheel_FR','UK_Wheel_RL','UK_Wheel_RR']:
    wheel=lib.load_asset(folder+'/Parts/'+name);assert wheel
    sub.remove_collisions(wheel);assert sub.add_simple_collisions(wheel,unreal.ScriptingCollisionShapeType.NDOP26)>=0
    lib.save_loaded_asset(wheel,only_if_is_dirty=False)
unreal.log('CR_KART_WHEEL_HULLS_OK')
