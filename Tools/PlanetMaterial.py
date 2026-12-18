from pathlib import Path
import unreal as u
ed=u.EditorAssetLibrary
mel=u.MaterialEditingLibrary
asset='/Game/Hearth/M_Cosmos'
root=Path(__file__).parent
code=(root/'Cosmos.hlsl').read_text(encoding='utf-8-sig')
assert code.count('// INSERT_NURSERY')==1
code=code.replace('// INSERT_NURSERY',(root/'Nursery.hlsl').read_text(encoding='utf-8-sig'))
for section, source in [('GROUND','GroundLight'),('CLAY','ClayLight'),('AIR','ValleyAir')]:
    marker='// INSERT_'+section
    assert code.count(marker)==1, marker
    code=code.replace(marker,(root/(source+'.hlsl')).read_text(encoding='utf-8-sig'))
# Keep the foam and bed displacement on exactly the same wave front.
wave=(root/'Surge.hlsl').read_text(encoding='utf-8-sig').rstrip()
assert code.count('// INSERT_SURGE')==1
code=code.replace('// INSERT_SURGE',wave)
if ed.does_asset_exist(asset):
    m=ed.load_asset(asset)
    custom=mel.get_material_property_input_node(m,u.MaterialProperty.MP_EMISSIVE_COLOR)
    assert isinstance(custom,u.MaterialExpressionCustom)
else:
    m=u.AssetToolsHelpers.get_asset_tools().create_asset('M_Cosmos','/Game/Hearth',u.Material,u.MaterialFactoryNew())
    m.set_editor_property('two_sided',True)
    m.set_editor_property('shading_model',u.MaterialShadingModel.MSM_UNLIT)
    custom=mel.create_material_expression(m,u.MaterialExpressionCustom,-300,0)
    inputs={'Pigment':u.MaterialExpressionVertexColor,'Tex':u.MaterialExpressionTextureCoordinate,
            'ViewDir':u.MaterialExpressionCameraVectorWS,'Norm':u.MaterialExpressionPixelNormalWS,
            'At':u.MaterialExpressionWorldPosition,'Centre':u.MaterialExpressionVectorParameter,
            'Solar':u.MaterialExpressionVectorParameter,'Weather':u.MaterialExpressionVectorParameter}
    args=[]
    for k in inputs:
        ci=u.CustomInput()
        ci.set_editor_property('input_name',k)
        args.append(ci)
    custom.set_editor_property('inputs',args)
    custom.set_editor_property('code',code)
    custom.set_editor_property('output_type',u.CustomMaterialOutputType.CMOT_FLOAT3)
    for j,(k,cls) in enumerate(inputs.items()):
        n=mel.create_material_expression(m,cls,-760,j*144-400)
        if cls==u.MaterialExpressionVectorParameter:
            n.set_editor_property('parameter_name',k)
        assert mel.connect_material_expressions(n,'',custom,k), k
    assert mel.connect_material_property(custom,'',u.MaterialProperty.MP_EMISSIVE_COLOR)

custom.set_editor_property('code',code)
# Extend the custom expression in place. Re-running the builder must not
# duplicate parameter nodes or break the connections in existing levels.
args=list(custom.get_editor_property('inputs'))
names={str(ci.get_editor_property('input_name')) for ci in args}
heavens=('CoatUV','HideUV','WalkerColour','WalkerPattern','FootA','FootB','FootC','FootD','Natal','Assembly','CloudCentre','DiskX','DiskZ','LanesA','LanesB','LanesC','Meteor','GroundOffset','Breeze','Drift','GracePoint','GraceWave','Sundial','TidalShift','SkyX','SkyZ','StarMap','MoonOne','MoonTwo','LunarRadii','ImpactHeat','LunarBasin','LunarHeat','Surge','Afterglow','FlowX','FlowY','Swash','Shallows')+tuple('Roamer'+str(i) for i in range(8))
missing=[k for k in heavens+('Front','Pole','Climate','Pulse','Strike','Palette','StrikeAge','ShadeOrigin','ShadeSun','Canopy') if k not in names]
for k in missing:
    ci=u.CustomInput()
    ci.set_editor_property('input_name',k)
    args.append(ci)
if missing:
    custom.set_editor_property('inputs',args)
    for j,k in enumerate(missing):
        cls=u.MaterialExpressionVectorParameter
        if k in ('Canopy','StarMap','Shallows'):
            cls=u.MaterialExpressionTextureObjectParameter
        elif k in ('CoatUV','HideUV'):
            cls=u.MaterialExpressionTextureCoordinate
        elif k in ('StrikeAge','WalkerPattern'):
            cls=u.MaterialExpressionScalarParameter
        node=mel.create_material_expression(m,cls,-760,800+144*(len(names)-8+j))
        if k in ('Canopy','StarMap','Shallows'):
            node.set_editor_property('texture',u.load_asset('/Engine/EngineResources/WhiteSquareTexture'))
        if k in ('CoatUV','HideUV'):
            node.set_editor_property('coordinate_index',1 if k=='CoatUV' else 2)
        else:
            node.set_editor_property('parameter_name',k)
        if k in ('WalkerColour','WalkerPattern'):
            node.set_editor_property('use_custom_primitive_data',True)
            node.set_editor_property('primitive_data_index',0 if k=='WalkerColour' else 3)
        assert mel.connect_material_expressions(node,'',custom,k), k
# The shared terrain mesh stores signed bed elevation in Tex.x. Move only
# vertices under water, including those just flooded by a rising tide.
prop=u.MaterialProperty.MP_WORLD_POSITION_OFFSET
wpo=mel.get_material_property_input_node(m,prop)
if wpo is None:
    wpo=mel.create_material_expression(m,u.MaterialExpressionCustom,-270,720)
    wpo.set_editor_property('output_type',u.CustomMaterialOutputType.CMOT_FLOAT3)
    assert mel.connect_material_property(wpo,'',prop)
assert isinstance(wpo,u.MaterialExpressionCustom)
sources=mel.get_inputs_for_material_expression(m,custom)
pins=list(wpo.get_editor_property('inputs'))
existing={str(pin.get_editor_property('input_name')) for pin in pins}
add=[k for k in ('Tex','TidalShift','Sundial','Breeze','Drift','At','Centre','Weather','Surge','LunarBasin','FlowX','FlowY','Swash','Shallows') if k not in existing]
for k in add:
    pin=u.CustomInput()
    pin.set_editor_property('input_name',k)
    pins.append(pin)
if add:
    wpo.set_editor_property('inputs',pins)
    for k in add:
        cls={'Tex':u.MaterialExpressionTextureCoordinate,'At':u.MaterialExpressionWorldPosition}.get(k)
        node=next(n for n in sources if (isinstance(n,cls) if cls else
            isinstance(n,(u.MaterialExpressionVectorParameter,u.MaterialExpressionTextureObjectParameter)) and str(n.get_editor_property('parameter_name'))==k))
        assert mel.connect_material_expressions(node,'',wpo,k)
wpo.set_editor_property('code','''if(Tex.x>2.15 && Tex.x<2.48 && Drift.g>0.){
    float3 pos=(float3)At*Drift.b;
    float phase=Drift.r+dot(pos,float3(.227,.157,.095));
    float leaf=(Tex.x>2.31 && Tex.x<2.39)?Drift.g:1.;
    float gust=sin(phase)+.37*sin(phase*2.41+.83)+.19*sin(phase*3.57+7.14);
    float amount=saturate((Tex.y-.18)*1.12);
    return Breeze.rgb*(gust*leaf*amount*amount);
}
float bed=Tex.x*14000.;
float tide=Sundial.b;
if(Surge.b>0. && Tex.x<1.5){
    float3 position=(float3)At;
    float3 up=normalize(-Centre.rgb);
'''+wave+'''
    return up*Weather.r*(max(tide+surge,bed)-max(0.,bed));
}
float diff=max(tide,bed)-max(0.,bed);
return abs(tide)<.00001?float3(0,0,0):TidalShift.rgb*(diff/tide);''')
mel.recompile_material(m)
ed.save_loaded_asset(m)
u.log('COSMOS MATERIAL SAVED')
