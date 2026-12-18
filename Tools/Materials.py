import unreal as u
ed=u.EditorAssetLibrary
mel=u.MaterialEditingLibrary
def make(name, glow):
    path='/Game/Hearth/'+name
    if ed.does_asset_exist(path): return
    m=u.AssetToolsHelpers.get_asset_tools().create_asset(name,'/Game/Hearth',u.Material,u.MaterialFactoryNew())
    m.set_editor_property('two_sided',True)
    vc=mel.create_material_expression(m,u.MaterialExpressionVertexColor,-680,0)
    def scale(amount,y):
        mul=mel.create_material_expression(m,u.MaterialExpressionMultiply,-300,y)
        mul.set_editor_property('const_b',amount)
        assert mel.connect_material_expressions(vc,'',mul,'A')
        return mul
    if glow:
        m.set_editor_property('shading_model',u.MaterialShadingModel.MSM_UNLIT)
    else:
        assert mel.connect_material_property(vc,'',u.MaterialProperty.MP_BASE_COLOR)
    assert mel.connect_material_property(scale(3.5 if glow else .39,200),'',u.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.recompile_material(m)
    ed.save_loaded_asset(m)
make('M_Meadow',False)
make('M_Dawn',True)
u.log('GODGAME MATERIALS READY')
