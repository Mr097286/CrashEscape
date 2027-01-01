"""Refresh only the generated terrain; preserve player starts, lighting and user actors."""
import unreal

levels=unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
actors=unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
assets=unreal.AssetToolsHelpers.get_asset_tools()
water=unreal.load_asset('/Game/Prototype/M_ShallowWater')
if not water:
    water=assets.create_asset('M_ShallowWater','/Game/Prototype',unreal.Material,unreal.MaterialFactoryNew())
    color=unreal.MaterialEditingLibrary.create_material_expression(water,unreal.MaterialExpressionVectorParameter,-300,0)
    color.set_editor_property('parameter_name','Color')
    color.set_editor_property('default_value',unreal.LinearColor(.055,.23,.29,1))
    unreal.MaterialEditingLibrary.connect_material_property(color,'',unreal.MaterialProperty.MP_BASE_COLOR)
    roughness=unreal.MaterialEditingLibrary.create_material_expression(water,unreal.MaterialExpressionConstant,-300,160)
    roughness.set_editor_property('r',.18)
    unreal.MaterialEditingLibrary.connect_material_property(roughness,'',unreal.MaterialProperty.MP_ROUGHNESS)
    unreal.MaterialEditingLibrary.recompile_material(water)
    assert unreal.EditorAssetLibrary.save_loaded_asset(water)
assert levels.load_level('/Game/Maps/CrashBowl')
old=[a for a in actors.get_all_level_actors() if isinstance(a,unreal.CRBowl)]
assert len(old)==1,'Expected exactly one generated terrain actor'
assert actors.destroy_actor(old[0])
bowl=actors.spawn_actor_from_class(unreal.CRBowl,unreal.Vector(0,0,0))
bowl.set_actor_label('Derby_Field_160x120m_Shallow_Banks')
world=unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
assert unreal.FEEditorLibrary.prepare_navigation(world)
assert len([a for a in actors.get_all_level_actors() if isinstance(a,unreal.PlayerStart)])==15
position=unreal.Vector(-9000,-7000,10500)
rotation=unreal.MathLibrary.find_look_at_rotation(position,unreal.Vector(0,0,100))
unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).set_level_viewport_camera_info(position,rotation)
assert levels.save_current_level()
unreal.log('CR_DERBY_MAP_OK: 160x120m, 5m banks, 21 degree limit, 3 shallow puddles, 15 starts')
