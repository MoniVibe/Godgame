import unreal as u
levels=u.get_editor_subsystem(u.LevelEditorSubsystem)
actors=u.get_editor_subsystem(u.EditorActorSubsystem)
path='/Game/Hearth/Hearthmere'
if u.EditorAssetLibrary.does_asset_exist(path):
    raise RuntimeError('Level exists. Preserve edits.')
assert levels.new_level(path)
island=actors.spawn_actor_from_class(u.FirstLight,u.Vector(0,0,0))
island.set_actor_label('Hearthmere - First Light')
sun=actors.spawn_actor_from_class(u.DirectionalLight,u.Vector(0,0,1600),u.Rotator(roll=0,pitch=-52,yaw=32))
sun.light_component.set_editor_property('mobility',u.ComponentMobility.MOVABLE)
sun.light_component.set_editor_property('intensity',4)
assert levels.save_current_level()
u.log('GODGAME LEVEL READY')
