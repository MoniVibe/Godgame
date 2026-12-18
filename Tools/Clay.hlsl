// Orthographic study under a broad area key with diffuse ambient fill.
// Coordinates in reference body units. Each instance occupies one viewport tile.
cbuffer View : register(b0){
    float4 rightScale,upScale,eyeScale,center;
    float4 keyRight,keyUp,key;
    float4 viewport;
    float4 stage; // grid columns, rows, travelled distance, floor
};
struct Input {float3 pos:POSITION;float3 normal:NORMAL;};
struct Varying {float4 clip:SV_POSITION;float3 world:TEXCOORD0;float3 normal:TEXCOORD1;};
float3 local(float3 p,float4 u,float4 v,float4 w){
    return float3(dot(p,u.xyz)*u.w,dot(p,v.xyz)*v.w,.5-dot(p,w.xyz)*w.w);
}
float4 place(float3 p,uint id){
    float2 cell=float2(id%uint(stage.x),id/uint(stage.x));
    p.xy=(p.xy+1+2*cell)/stage.xy-1;
    return float4(p,1);
}
Varying Skin(Input i,uint id:SV_InstanceID){
    Varying o;
    o.world=i.pos;o.normal=i.normal;
    o.clip=place(local(i.pos-center.xyz,rightScale,upScale,eyeScale),id);
    return o;
}
float4 Light(Input i):SV_POSITION{
    return float4(local(i.pos-center.xyz,keyRight,keyUp,key),1);
}
Texture2D<float> zmap:register(t0);
SamplerComparisonState occlusion:register(s0);
float shadow(float3 p,float spread){
    float3 q=local(p-center.xyz,keyRight,keyUp,key);
    float2 uv=q.xy*float2(.5,-.5)+.5;
    float sum=0;
    [unroll] for(int i=0;i<32;++i){
        float a=i*2.399963;
        float2 delta=float2(cos(a),sin(a))*sqrt((i+.5)/32.);
        sum+=zmap.SampleCmpLevelZero(occlusion,uv+delta*spread*keyRight.w*.5,q.z-.0017);
    }
    return sum/32;
}
float Clay(Varying i):SV_TARGET{
    float3 n=normalize(i.normal);
    float d=dot(n,key.xyz);
    float visibility=shadow(i.world+n*.48,1.65);
    float diffuse=saturate((d+.19)/1.19)*(.21+.79*visibility);
    float spec=pow(saturate(dot(n,normalize(key.xyz+eyeScale.xyz))),19)*visibility;
    float hem=.1+.108*n.z+.04*dot(n,eyeScale.xyz);
    float bounce=.08*saturate(-n.z);
    float edge=pow(1-saturate(dot(n,eyeScale.xyz)),3);
    float radiance=hem+bounce+.43*diffuse+.095*spec+edge*.087;
    return sqrt(saturate(radiance*lerp(.48,1,saturate(i.world.z/6.))));
}
float4 Screen(uint id:SV_VertexID):SV_POSITION{
    return float4(id==1?3:-1,id==2?3:-1,0,1);
}
float Paper(float4 p:SV_POSITION):SV_TARGET{
    float2 uv=p.xy/viewport.xy;
    float2 xy=(uv-.5)*float2(2,-2);
    float3 origin=center.xyz+rightScale.xyz*xy.x/rightScale.w+upScale.xyz*xy.y/upScale.w;
    float3 floorPos=origin-eyeScale.xyz*(origin.z/eyeScale.z);
    float dist=length(floorPos.xy-center.xy);
    float paper=.927-.045*dot(xy,xy)-.032*xy.y;
    if(dist>175||stage.x>1)return paper;
    float fade=1-smoothstep(85,175,dist);
    float contact=1-shadow(floorPos,2.4);
    float soft=1-shadow(floorPos,14);
    float travel=abs(frac((floorPos.x-stage.z)/viewport.z+.5)-.5);
    float ticks=(1-smoothstep(.022,.052,travel))*(1-smoothstep(0,3,abs(floorPos.y+stage.w)));
    return paper-fade*(.095*contact+.17*soft+.32*ticks*step(0,stage.z));
}
