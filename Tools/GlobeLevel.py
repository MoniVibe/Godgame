import unreal as u
levels=u.get_editor_subsystem(u.LevelEditorSubsystem)
actors=u.get_editor_subsystem(u.EditorActorSubsystem)
path='/Game/Hearth/Genesis'
if u.EditorAssetLibrary.does_asset_exist(path):
    raise RuntimeError('Level exists. Preserve edits.')
assert levels.new_level(path)
planet=actors.spawn_actor_from_class(u.Genesis,u.Vector(0,0,0))
planet.set_actor_label('Genesis - Living planet')
assert levels.save_current_level()
u.log('GENESIS LEVEL READY')
