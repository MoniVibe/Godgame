"""Materials of the land view (docs/GODS_HAND.md). Run by the headless editor; rewrites Content/Hearth/Land/*.
UnrealEditor-Cmd Godgame.uproject -run=pythonscript -script=Tools/LandMaterials.py -unattended -nullrhi"""
import unreal as u
ed = u.EditorAssetLibrary
mel = u.MaterialEditingLibrary
P = u.MaterialProperty
FOLDER = '/Game/Hearth/Land'

NOISE = '''
struct N {
  static float H(float2 p){ p=frac(p*float2(123.34,456.21)); p+=dot(p,p+45.32); return frac(p.x*p.y); }
  static float V(float2 p){ float2 i=floor(p),f=frac(p); f=f*f*(3-2*f);
    return lerp(lerp(H(i),H(i+float2(1,0)),f.x),lerp(H(i+float2(0,1)),H(i+float2(1,1)),f.x),f.y); }
  static float F(float2 p){ float a=0,w=.5; for(int k=0;k<4;k++){ a+=w*V(p); p=p*2.03+float2(17.1,9.7); w*=.5; } return a; }
};
'''

class Mat:
    def __init__(self, name, **props):
        path = FOLDER + '/' + name
        if ed.does_asset_exist(path):
            self.m = ed.load_asset(path)
            mel.delete_all_material_expressions(self.m)
        else:
            self.m = u.AssetToolsHelpers.get_asset_tools().create_asset(name, FOLDER, u.Material, u.MaterialFactoryNew())
        for k, v in props.items():
            self.m.set_editor_property(k, v)
        self.y = 0
    def node(self, cls, **props):
        n = mel.create_material_expression(self.m, cls, -900, self.y)
        self.y += 140
        for k, v in props.items():
            n.set_editor_property(k, v)
        return n
    def scalar(self, name, value):
        return self.node(u.MaterialExpressionScalarParameter, parameter_name=name, default_value=value)
    def vector(self, name, rgb):
        return self.node(u.MaterialExpressionVectorParameter, parameter_name=name, default_value=u.LinearColor(*rgb, 1))
    def custom(self, code, out, **inputs):
        n = self.node(u.MaterialExpressionCustom, code=code, output_type=out, description='Land')
        pins = []
        for k in inputs:
            i = u.CustomInput(); i.set_editor_property('input_name', k); pins.append(i)
        n.set_editor_property('inputs', pins)
        for k, src in inputs.items():
            src, pin = src if isinstance(src, tuple) else (src, '')
            assert mel.connect_material_expressions(src, pin, n, k), (self.m.get_name(), k)
        return n
    def out(self, prop, src, pin=''):
        assert mel.connect_material_property(src, pin, prop), (self.m.get_name(), prop)
    def done(self):
        mel.layout_material_expressions(self.m)
        mel.recompile_material(self.m)
        ed.save_loaded_asset(self.m)

F1, F3, F4 = u.CustomMaterialOutputType.CMOT_FLOAT1, u.CustomMaterialOutputType.CMOT_FLOAT3, u.CustomMaterialOutputType.CMOT_FLOAT4
UNLIT, LIT = u.MaterialShadingModel.MSM_UNLIT, u.MaterialShadingModel.MSM_DEFAULT_LIT
VC, UV, TIME = u.MaterialExpressionVertexColor, u.MaterialExpressionTextureCoordinate, u.MaterialExpressionTime
WHITE = u.load_asset('/Engine/EngineResources/Black') or u.load_asset('/Engine/EngineResources/WhiteSquareTexture')

# Static meshes keep vertex colour in sRGB bytes; this gives back the authored linear colour. (Procedural meshes keep it linear.)
def colour(m, vc):
    return m.custom('return pow(max(C,0),2.2);', F3, C=vc)

def paint(m, coords):
    t = m.node(u.MaterialExpressionTextureSampleParameter2D, parameter_name='Paint', texture=WHITE)
    t.set_editor_property('sampler_type', u.MaterialSamplerType.SAMPLERTYPE_COLOR)
    assert mel.connect_material_expressions(coords, '', t, 'UVs')
    return t

# The ground: painted by the hand, by feet, by fire and by rain. UV runs 0..1 over the land; Span is its width in metres.
m = Mat('M_Land')
uv = m.node(UV); vc = m.node(VC); t = paint(m, uv)
base = m.custom(NOISE + '''
float2 q=UV*Span+At.xy; float3 c=C;
float n=N::F(q*.16), f=N::F(q*1.3), g=N::V(q*6.);
float big=N::F(q*.045+9.3);
c*=.70+.44*n+.30*(f-.5)+.16*(g-.5);
c=lerp(c,c*float3(1.42,1.10,.72),smoothstep(.45,.72,big)*.62);
c=lerp(c,c*float3(.70,.90,.80),smoothstep(.50,.28,big)*.55);
c=lerp(c,c*float3(.62,1.18,.58)+float3(0,.02,0),B*.75);
float row=.5+.5*sin((q.x+q.y*.35)*4.4+f*1.6);
c=lerp(c,lerp(float3(.21,.125,.06),float3(.34,.22,.09),row),A*.85);
float way=smoothstep(.24,.62,R+(f-.5)*.34);
float3 dirt=lerp(float3(.40,.285,.155),float3(.56,.43,.26),f)*(.86+.28*g);
c=lerp(c,dirt,way);
// A drawn road is paved: irregular flagstones set in earth (cell noise, Worley 1996).
float pave=smoothstep(.84,.95,R+(f-.5)*.10);
float2 s=q*1.2,id=floor(s),fr=frac(s); float d1=9,d2=9,tone=0;
for(int y=-1;y<=1;y++)for(int x=-1;x<=1;x++){float2 o=float2(x,y); float h=N::H(id+o); float2 r=o+.5+.34*(float2(h,N::H(id+o+17.3))*2-1)-fr; float d=dot(r,r); if(d<d1){d2=d1;d1=d;tone=h;}else d2=min(d2,d);}
float joint=smoothstep(.05,.17,sqrt(d2)-sqrt(d1));
c=lerp(c,lerp(float3(.25,.19,.12),lerp(float3(.47,.42,.33),float3(.70,.63,.51),tone)*(.88+.24*g),joint),pave);
float burn=smoothstep(.12,.6,G+(f-.5)*.3);
c=lerp(c,float3(.022,.018,.016)*(.6+g),burn*.93);
return c;''', F3, UV=uv, C=vc, R=(t, 'R'), G=(t, 'G'), B=(t, 'B'), A=(t, 'A'), Span=m.scalar('Span', 340),
                At=m.vector('At', (0, 0, 0))) # where this grid stands: two towns' patches run on across the line between them
m.out(P.MP_BASE_COLOR, base)
m.out(P.MP_ROUGHNESS, m.scalar('Rough', .94))
m.out(P.MP_SPECULAR, m.scalar('Shine', .16))
em = m.custom('float e=smoothstep(.55,1.,G); return float3(1.6,.32,.05)*e*e*(.55+.45*sin(T*3.1+UV.x*900.))*Ember;', F3,
              UV=uv, G=(t, 'G'), T=m.node(TIME), Ember=m.scalar('Ember', .0))
m.out(P.MP_EMISSIVE_COLOR, em)
m.done()

def instanced(m):
    tint = m.node(u.MaterialExpressionPerInstanceCustomData3Vector, data_index=0, const_default_value=u.LinearColor(1, 1, 1, 1))
    lit = m.node(u.MaterialExpressionPerInstanceCustomData, data_index=3, const_default_value=0)
    return tint, lit

# Solid things: vertex colour times the instance's tint. Vertex alpha below one is a lamp or a crystal: it glows by Night.
def solid(name, rough, shine, sway, two=False, sheen=0.):
    m = Mat(name, two_sided=two, used_with_instanced_static_meshes=True)
    vc = m.node(VC); col = colour(m, vc); tint, lit = instanced(m)
    m.out(P.MP_BASE_COLOR, m.custom('return C*T;', F3, C=col, T=tint))
    m.out(P.MP_ROUGHNESS, m.scalar('Rough', rough))
    m.out(P.MP_SPECULAR, m.scalar('Shine', shine))
    fres = m.node(u.MaterialExpressionFresnel, exponent=3.2, base_reflect_fraction=.02)
    m.out(P.MP_EMISSIVE_COLOR, m.custom('return C*T*(L*(.35+F*1.6)+(1-A)*lerp(.25,3.4,Night)+F*Sheen);', F3, C=col, A=(vc, 'A'), T=tint, L=lit, F=fres,
                                        Night=m.scalar('Night', 0), Sheen=m.scalar('Sheen', sheen)))
    if sway:
        wp = m.node(u.MaterialExpressionWorldPosition)
        uv = m.node(UV)
        m.out(P.MP_WORLD_POSITION_OFFSET, m.custom('''
float2 q=WSHackToFloat(P).xy*.0011; float s=sin(T*1.25+q.x*3.1+q.y*2.3)+.45*sin(T*3.3+q.x*9.+q.y*7.);
return float3(s*.8,s*.55,-abs(s)*.12)*Bend.y*Sway;'''.replace('WSHackToFloat', 'LWCToFloat'), F3, P=wp, T=m.node(TIME), Bend=uv, Sway=m.scalar('Sway', sway)))
    m.done()
solid('M_Thing', .82, .25, 0)
solid('M_Bead', .30, .40, 0, sheen=.16)
solid('M_Leaf', .86, .18, 16, sheen=.16)

# Grass and flowers: sways, lies down under roads, fields, ash and buildings.
m = Mat('M_Grass', two_sided=True, used_with_instanced_static_meshes=True)
vc = m.node(VC); col = colour(m, vc); tint, lit = instanced(m); uv = m.node(UV)
base = m.custom('return C*T*lerp(.62,1.18,UV.y);', F3, C=col, T=tint, UV=uv)
m.out(P.MP_BASE_COLOR, base)
m.out(P.MP_ROUGHNESS, m.scalar('Rough', .9)); m.out(P.MP_SPECULAR, m.scalar('Shine', .12))
# Blades take the light of the ground they stand on, whichever side is seen.
m.m.set_editor_property('tangent_space_normal', False)
m.out(P.MP_NORMAL, m.node(u.MaterialExpressionConstant3Vector, constant=u.LinearColor(0, 0, 1, 1)))
m.out(P.MP_EMISSIVE_COLOR, m.custom('return C*T*UV.y*.10*(1-Night);', F3, C=col, T=tint, UV=uv, Night=m.scalar('Night', 0)))
wp = m.node(u.MaterialExpressionWorldPosition)
org = m.vector('Origin', (0, 0, 0)); span = m.scalar('Span', 340)
where = m.custom('float2 q=(LWCToFloat(P).xy-O.xy)*.01/Span; return float3(.5+q.x,.5-q.y,0);', F3, P=wp, O=org, Span=span)
mask = m.node(u.MaterialExpressionComponentMask, r=True, g=True, b=False, a=False)
assert mel.connect_material_expressions(where, '', mask, '')
t = paint(m, mask)
t.set_editor_property('mip_value_mode', u.TextureMipValueMode.TMVM_MIP_LEVEL)
zero = m.node(u.MaterialExpressionConstant, r=0)
for pin in ('Level', 'MipLevel', 'MipValue'):
    if mel.connect_material_expressions(zero, '', t, pin): break
m.out(P.MP_WORLD_POSITION_OFFSET, m.custom('''
float2 q=LWCToFloat(P).xy*.0016; float s=sin(T*1.7+q.x*4.+q.y*3.)+.5*sin(T*4.1+q.x*13.+q.y*9.);
float gone=saturate(max(max(R,G),A)*3.-.45);
return float3(s*7.,s*5.,0)*UV.y*UV.y-float3(0,0,95.)*gone;''', F3, P=wp, T=m.node(TIME), UV=uv, R=(t, 'R'), G=(t, 'G'), A=(t, 'A')))
m.done()

# A great work: rises out of its site. Reveal 0..1 over Tall centimetres; the edge it has reached shines.
m = Mat('M_Raise', blend_mode=u.BlendMode.BLEND_MASKED, two_sided=True)
vc = m.node(VC); col = colour(m, vc); wp = m.node(u.MaterialExpressionWorldPosition)
org = m.vector('Origin', (0, 0, 0)); tall = m.scalar('Tall', 600); rev = m.scalar('Reveal', 1)
h = m.custom(NOISE + 'float3 q=LWCToFloat(P)-O; return Reveal*1.12-q.z/Tall-.07*N::V(q.xy*.012+q.z*.004);', F1, P=wp, O=org, Tall=tall, Reveal=rev)
m.out(P.MP_BASE_COLOR, col)
# Crops and walls alike take light by their own normal, so the back of a blade is not black.
m.m.set_editor_property('tangent_space_normal', False)
m.out(P.MP_NORMAL, m.node(u.MaterialExpressionVertexNormalWS))
m.out(P.MP_OPACITY_MASK, m.custom('return Reveal>=.999?1:(H>0?1:0);', F1, H=h, Reveal=rev))
m.out(P.MP_ROUGHNESS, m.scalar('Rough', .8)); m.out(P.MP_SPECULAR, m.scalar('Shine', .25))
m.out(P.MP_EMISSIVE_COLOR, m.custom('float e=Reveal>=.999?0:exp(-max(H,0)*42.); return C*(1-A)*lerp(.5,5.,Night)+float3(3.2,1.7,.45)*e+C*Bless;', F3,
      C=col, A=(vc, 'A'), H=h, Reveal=rev, Night=m.scalar('Night', 0), Bless=m.scalar('Bless', 0)))
m.done()

# Sea: turquoise over sand, blue in the deep, a lace of foam at the shore, the sun on the ripples. Vertex red is shallowness.
m = Mat('M_Sea', shading_model=UNLIT, blend_mode=u.BlendMode.BLEND_TRANSLUCENT, two_sided=True)
vc = m.node(VC); uv = m.node(UV); tm = m.node(TIME); cam = m.node(u.MaterialExpressionCameraVectorWS)
sea = m.custom(NOISE + '''
float2 q=UV*Span; float s=C.r;
float2 a=q*.22+T*float2(.05,.035),b=q*.51-T*float2(.06,-.045);
float e=.35; float h0=N::F(a)+.5*N::F(b);
float2 d=float2(N::F(a+float2(e,0)*.22)+.5*N::F(b+float2(e,0)*.51)-h0,N::F(a+float2(0,e)*.22)+.5*N::F(b+float2(0,e)*.51)-h0)/e;
float3 n=normalize(float3(-d*1.5,1));
float3 water=lerp(Deep,Shallow,smoothstep(.15,.95,s));
float fr=pow(1-saturate(dot(V,n)),4.);
float3 c=water*(.35+.65*Day)*(.86+.3*h0);
c=lerp(c,Sky,.10+.75*fr);
float3 r=reflect(-V,n);
c+=Sun*pow(saturate(dot(r,Dir)),260.)*9.+Sun*pow(saturate(dot(r,Dir)),24.)*.28;
float wave=frac(s*2.6-T*.11+.22*N::V(q*.18));
float lace=smoothstep(.80,.97,wave)*smoothstep(.62,.95,s)*smoothstep(.36,.66,N::F(q*1.1+T*.1));
float edge=smoothstep(.968,.995,s+.012*sin(T*.9+q.x*.3));
float foam=saturate(lace*.75+edge*.85*smoothstep(.2,.55,N::F(q*1.7-T*.2)+.2));
c=lerp(c,float3(.95,.98,1.)*(.28+.85*Day),foam);
return float4(c,saturate(lerp(.97,.42,smoothstep(.45,1.,s))+foam*.5+fr*.4));''', F4, UV=uv, C=vc, T=tm, V=cam, Span=m.scalar('Span', 340),
    Deep=m.vector('Deep', (.012, .10, .21)), Shallow=m.vector('Shallow', (.07, .52, .50)), Sky=m.vector('Sky', (.45, .68, .92)),
    Sun=m.vector('Sun', (1, .9, .7)), Dir=m.vector('Dir', (0, .5, .8)), Day=m.scalar('Day', 1))
rgb = m.node(u.MaterialExpressionComponentMask, r=True, g=True, b=True, a=False); al = m.node(u.MaterialExpressionComponentMask, r=False, g=False, b=False, a=True)
for k in (rgb, al): assert mel.connect_material_expressions(sea, '', k, '')
m.out(P.MP_EMISSIVE_COLOR, rgb); m.out(P.MP_OPACITY, al)
m.done()

# Sky: a painted dome with soft drifting cloud, a wide sun, stars at night.
m = Mat('M_Sky', shading_model=UNLIT, two_sided=True, is_sky=True)
cam = m.node(u.MaterialExpressionCameraVectorWS)
m.out(P.MP_EMISSIVE_COLOR, m.custom(NOISE + '''
float3 d=-V; float z=max(d.z,0);
float3 c=lerp(Low,High,pow(z,.48));
float s=saturate(dot(d,Dir));
c+=Sun*(pow(s,6.)*.18+pow(s,48.)*.45+smoothstep(.9994,.9998,s)*14.);
float2 q=d.xy/(z+.16)*1.25+T*.0035;
float n=N::F(q)+.35*N::F(q*2.7+3.1)-.18; float k=smoothstep(.46,.86,n)*smoothstep(.02,.22,d.z);
float lit=saturate(1.15-(N::F(q+Dir.xy*.16)-.30)*1.35);
float3 cl=lerp(Low*.62+Sun*.05,Sun*.62+float3(.52,.53,.56)*Day,lit);
c=lerp(c,cl,k*.88);
float2 g=floor(d.xy/(z+.35)*160.); float st=step(.9965,N::H(g))*(1-Day)*(1-k)*smoothstep(.05,.3,d.z);
c+=st*(.6+.4*sin(T*2.+g.x))*float3(.8,.9,1.)*1.6;
return c;''', F3, V=cam, T=m.node(TIME), Low=m.vector('Low', (.72, .84, .95)), High=m.vector('High', (.13, .36, .78)),
    Sun=m.vector('Sun', (1, .9, .7)), Dir=m.vector('Dir', (0, .5, .8)), Day=m.scalar('Day', 1)))
m.done()

# Light in the air: camera-facing cards, one set that adds and one that veils. Shape 0 is a soft ball, 1 a streak, 2 a ring.
def air(name, blend):
    m = Mat(name, shading_model=UNLIT, blend_mode=blend, two_sided=True, used_with_instanced_static_meshes=True)
    m.m.set_editor_property('disable_depth_test', False)
    tint, op = instanced(m); uv = m.node(UV)
    shape = m.node(u.MaterialExpressionPerInstanceCustomData, data_index=4, const_default_value=0)
    a = m.custom('''float2 p=UV*2-1; float r=length(p);
float ball=pow(saturate(1-r),1.7); float streak=pow(saturate(1-abs(p.x)),2.2)*smoothstep(1.,.55,abs(p.y)); float ring=pow(saturate(1-abs(r-.8)/.2),2.);
return O*(S<.5?ball:S<1.5?streak:ring);''', F1, UV=uv, O=op, S=shape)
    fade = m.node(u.MaterialExpressionDepthFade, fade_distance_default=60)
    assert mel.connect_material_expressions(a, '', fade, 'Opacity') or mel.connect_material_expressions(a, '', fade, 'InOpacity')
    if blend == u.BlendMode.BLEND_ADDITIVE:
        m.out(P.MP_EMISSIVE_COLOR, tint)
    else:
        m.out(P.MP_EMISSIVE_COLOR, m.custom('return T*lerp(.25,1.,Day);', F3, T=tint, Day=m.scalar('Day', 1)))
    m.out(P.MP_OPACITY, fade)
    m.done()
air('M_Spark', u.BlendMode.BLEND_ADDITIVE)
air('M_Veil', u.BlendMode.BLEND_TRANSLUCENT)

# A dome of light, a preview's ghost and a glow on the ground: rim-lit, adds.
m = Mat('M_Ghost', shading_model=UNLIT, blend_mode=u.BlendMode.BLEND_ADDITIVE, two_sided=True, used_with_instanced_static_meshes=True)
fres = m.node(u.MaterialExpressionFresnel, exponent=2.2, base_reflect_fraction=.06)
wp = m.node(u.MaterialExpressionWorldPosition)
m.out(P.MP_EMISSIVE_COLOR, m.custom('float w=.7+.3*sin(LWCToFloat(P).z*.03-T*2.6); return Tint*(F*1.5+Fill)*w*Power;', F3, F=fres, P=wp, T=m.node(TIME),
      Tint=m.vector('Tint', (.5, .9, 1)), Fill=m.scalar('Fill', .10), Power=m.scalar('Power', 1)))
m.done()

# The god's hand: skin with a soft inner light; the light takes the colour of how the village holds its god.
m = Mat('M_Hand')
vc = m.node(VC); col = colour(m, vc)
fres = m.node(u.MaterialExpressionFresnel, exponent=2.4, base_reflect_fraction=.03)
m.out(P.MP_BASE_COLOR, m.custom('return C*Skin;', F3, C=col, Skin=m.vector('Skin', (1, 1, 1))))
m.out(P.MP_ROUGHNESS, m.scalar('Rough', .46)); m.out(P.MP_SPECULAR, m.scalar('Shine', .4))
m.out(P.MP_EMISSIVE_COLOR, m.custom('return Glow*(F*1.25+.07)+C*Skin*.10;', F3, F=fres, C=col, Skin=m.vector('Skin2', (1, .8, .65)), Glow=m.vector('Glow', (1, .72, .34))))
m.done()
u.log('GODGAME LAND MATERIALS READY')
