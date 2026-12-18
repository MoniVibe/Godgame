    // One height lookup for both vertex displacement and pixel shading.
    float3 coastPos=position/max(.001,Weather.r);
    float4 current=0.;
    float3 side=float3(1,0,0),inland=float3(0,1,0);
    float mask=0.;
    float surge=0.;
    float2 chart=0.;
    [branch] if(Surge.b>0.){
        float2 uv=Surge.rg+float2(dot(coastPos,FlowX.rgb),dot(coastPos,FlowY.rgb));
        float2 edge=min(uv,1.-uv);
        mask=smoothstep(.022,.134,min(edge.x,edge.y));
        side=normalize(FlowX.rgb);
        inland=normalize(FlowY.rgb);
        chart=(uv-.5)/float2(length(FlowX.rgb),length(FlowY.rgb));
        [branch] if(mask>0.){
            current=Texture2DSampleLevel(Shallows,ShallowsSampler,uv,0)*mask;
            surge=current.r;
            float shallow=smoothstep(-.06,1.8,Sundial.b+surge-bed);
            float2 p=chart/max(.54,Surge.b);
            float time=Swash.r;
            float roll=sin(p.y*.79+p.x*.16-time*1.57+.35*sin(p.x*.69-time*.72));
            float chop=sin(p.y*1.27-p.x*.44-time*2.17+.3*roll);
            surge+=mask*shallow*Swash.g*(roll+.46*chop);
        }
    }
