import unreal

levels=unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
actors=unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
assets=unreal.AssetToolsHelpers.get_asset_tools()
base=unreal.load_asset('/Game/Prototype/M_Prototype')
unreal.MaterialEditingLibrary.set_material_usage(base,unreal.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES)
unreal.MaterialEditingLibrary.recompile_material(base)
assert unreal.EditorAssetLibrary.save_loaded_asset(base)
assert levels.load_level('/Game/Maps/CrashBowl')
for a in actors.get_all_level_actors():
    if a.get_actor_label()=='Scenery_Background_500m':
        a.set_actor_location(unreal.Vector(0,0,-3000),False,True)
        a.set_actor_enable_collision(False)
old=[a for a in actors.get_all_level_actors() if isinstance(a,unreal.CRBowl)]
assert len(old)==1
assert actors.destroy_actor(old[0])
bowl=actors.spawn_actor_from_class(unreal.CRBowl,unreal.Vector(0,0,0))
bowl.set_actor_label('Derby_Field_160x120m_With_Four_Exits')
for a in actors.get_all_level_actors():
    if isinstance(a,unreal.CRScenery) or a.get_actor_label() in ('CR_DistantSky','CR_DistanceFog'):
        assert actors.destroy_actor(a)
scenery=actors.spawn_actor_from_class(unreal.CRScenery,unreal.Vector(0,0,0))
scenery.set_actor_label('CR_Forest_Hills_And_Fence')

sky_material=unreal.load_asset('/Game/Prototype/M_DistantSky')
if not sky_material:
    sky_material=assets.create_asset('M_DistantSky','/Game/Prototype',unreal.Material,unreal.MaterialFactoryNew())
unreal.MaterialEditingLibrary.delete_all_material_expressions(sky_material)
sky_material.set_editor_property('two_sided',True)
sky_material.set_editor_property('shading_model',unreal.MaterialShadingModel.MSM_UNLIT)
sky_material.set_editor_property('is_sky',True)
uv=unreal.MaterialEditingLibrary.create_material_expression(sky_material,unreal.MaterialExpressionTextureCoordinate,-600,0)
mask=unreal.MaterialEditingLibrary.create_material_expression(sky_material,unreal.MaterialExpressionComponentMask,-400,0)
mask.set_editor_property('r',False);mask.set_editor_property('g',True)
assert unreal.MaterialEditingLibrary.connect_material_expressions(uv,'',mask,'')
gradient=unreal.MaterialEditingLibrary.create_material_expression(sky_material,unreal.MaterialExpressionLinearInterpolate,-200,0)
for pin,color,y in [('A',(.12,.28,.46,1),-160),('B',(.63,.73,.76,1),160)]:
    value=unreal.MaterialEditingLibrary.create_material_expression(sky_material,unreal.MaterialExpressionConstant3Vector,-400,y)
    value.set_editor_property('constant',unreal.LinearColor(*color))
    unreal.MaterialEditingLibrary.connect_material_expressions(value,'',gradient,pin)
unreal.MaterialEditingLibrary.connect_material_expressions(mask,'',gradient,'Alpha')
unreal.MaterialEditingLibrary.connect_material_property(gradient,'',unreal.MaterialProperty.MP_EMISSIVE_COLOR)
unreal.MaterialEditingLibrary.recompile_material(sky_material)
assert unreal.EditorAssetLibrary.save_loaded_asset(sky_material)
sky=actors.spawn_actor_from_class(unreal.StaticMeshActor,unreal.Vector(0,0,0))
sky.set_actor_label('CR_DistantSky')
sky.static_mesh_component.set_static_mesh(unreal.load_asset('/Engine/BasicShapes/Sphere.Sphere'))
sky.static_mesh_component.set_material(0,sky_material)
sky.static_mesh_component.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
sky.static_mesh_component.set_editor_property('cast_shadow',False)
sky.set_actor_scale3d(unreal.Vector(10000,10000,10000))
sky.set_actor_enable_collision(False)
sky.static_mesh_component.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
fog=actors.spawn_actor_from_class(unreal.ExponentialHeightFog,unreal.Vector(0,0,0))
fog.set_actor_label('CR_DistanceFog')
component=fog.get_component_by_class(unreal.ExponentialHeightFogComponent)
component.set_fog_density(.018)
component.set_fog_height_falloff(.12)
component.set_start_distance(9000)
component.set_fog_max_opacity(.97)
component.set_editor_property('fog_inscattering_luminance',unreal.LinearColor(.48,.63,.68,1))
for a in actors.get_all_level_actors():
    if isinstance(a,unreal.DirectionalLight):
        a.light_component.set_editor_property('atmosphere_sun_light',True)
    if isinstance(a,unreal.SkyLight):
        a.light_component.set_editor_property('real_time_capture',True)
        a.light_component.set_intensity(.7)
world=unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
assert unreal.FEEditorLibrary.prepare_navigation(world)
assert levels.save_current_level()
unreal.log('CR_ENVIRONMENT_OK: four gateways, 26m apron, forest, rolling landscape, fence, sky and distant fog')
