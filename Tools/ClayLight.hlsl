// Rest coordinates in units of hip height. Use the same markings on cached
// poses and moving skins. Fade detail by projected width before it aliases.
[branch] if(abs(Tex.x-2.09)<.005 && depth<100.){
    float clayNear=1.-smoothstep(28.,100.,depth);
    float socket=saturate(Tex.y/.22);
    float pinna=saturate(-Tex.y/.06);
    float lens=smoothstep(.09,.41,socket);
    float rainFilm=saturate(storm*wet);
    float facingClay=saturate(abs(dot(n,eye)));
    float sheenClay=1.-facingClay;
    float3 reflectedClay=reflect(ray,n);
    float keyClay=saturate(dot(reflectedClay,light));
    float litClay=sunlit*day*clayNear;
    float skyClay=saturate(.5+.5*dot(reflectedClay,radial));
    float3 hideP=float3(CoatUV.x,Tex2.x,CoatUV.y);
    float hidePhase=saturate(abs(Tex2.y)-1.);
    float hideWidth=max(length(ddx(hideP)),length(ddy(hideP)));
    float hideMask=clayNear*smoothstep(.5,.95,abs(Tex2.y))*(1.-smoothstep(1.48,1.62,hideP.z));
    float hideGlint=0.;
    float plates=Tex2.y<0.?1.:0.;
    [branch] if(hideMask>.001){
        float3 flank=float3(hideP.x,abs(hideP.y),hideP.z);
        float ripple=detail.N(flank*5.+hidePhase*17.)-.5;
        float level=flank.z+ripple*.07;
        float saddle=smoothstep(.91,1.22,level);
        float belly=smoothstep(.48,.64,level)*(1.-smoothstep(.70,.87,level));
        float socks=1.-smoothstep(.18,.43,level);
        float field=smoothstep(.62,.83,level)*(1.-smoothstep(1.13,1.34,level));
        float fineHide=1.-smoothstep(.012,.047,hideWidth);
        float3 tintHide=lerp(float3(1.,1.,1.),float3(.47,.40,.39),saddle);
        tintHide*=1.-.66*socks;
        float ivory=.36*belly;
        [branch] if(fineHide>.001){
            float bars=.5+.5*sin(33.*(flank.x+.21*flank.z+.13*ripple)+hidePhase*24.);
            float spots=detail.N(flank*float3(10.,7.,12.)+hidePhase*31.);
            float blendMark=smoothstep(.34,.74,hidePhase);
            float softMark=.047+hideWidth*3.;
            float pattern=smoothstep(.67-softMark,.67+softMark,lerp(spots,bars,blendMark));
            pattern*=field*fineHide;
            ivory+=.49*pattern*(1.-blendMark);
            tintHide*=1.-.61*pattern*blendMark;
            // Comb short locks down and back, or lay staggered curved plates.
            float2 coatPlane=float2(flank.x,flank.z+.37*flank.y);
            if(plates<.5){
                float3 locks=float3(coatPlane.x,flank.y,coatPlane.y-.35*coatPlane.x+.056*ripple);
                float fibres=detail.N(locks*float3(21.,34.,88.)+hidePhase*9.)-.5;
                float strandFade=1.-smoothstep(.006,.022,hideWidth);
                tintHide*=1.+strandFade*fibres*.78;
                hideGlint=shade<.5?(.09+.31*strandFade*fibres)*sheenClay*sheenClay:0.;
            }else{
                float2 row=coatPlane*float2(14.,21.)+hidePhase*9.;
                row.x+=.5*floor(row.y);
                float2 scute=frac(row)-.5;
                float edgeScute=scute.y+.98*scute.x*scute.x;
                float lip=1.-smoothstep(.024,.13+hideWidth*2.,abs(edgeScute+.22));
                float ridge=smoothstep(.06,.39,edgeScute);
                tintHide*=1.+fineHide*(ridge*.25-lip*.44);
                hideGlint=.24*ridge*fineHide*(.32+sheenClay);
            }
        }
        float3 undercoat=ivory*float3(.79,.62,.43)*hideMask;
        tintHide=lerp(float3(1.,1.,1.),tintHide,hideMask);
        base=base*tintHide+undercoat;
        land=land*tintHide+undercoat*(float3(.05,.078,.15)+day*(fill+keyHue*key*sunlit));
        land+=hideGlint*hideMask*litClay*keyHue*sqrt(saturate(base));
    }
    // Water tightens the highlight on upward-facing locks and scales.
    float coatWet=rainFilm*saturate(.42+.58*dot(n,radial));
    land*=1.-.18*coatWet*clayNear;
    land+=keyHue*litClay*key*pow(keyClay,lerp(9.+26.*plates,52.,coatWet))*(.035+.19*plates+.24*coatWet);
    land+=cool*day*clayNear*skyClay*sheenClay*sheenClay*(.072+.15*coatWet);
    // Thin tissue transmits the low sun without illuminating a dark world.
    float warmEar=saturate(-dot(n,light))*(.18+.82*sun);
    land+=float3(.77,.23,.10)*litClay*pinna*warmEar;
    // The smooth pupil retains a small sky reflection in shade. The centre
    // accent is tied to the socket, so it travels with the cached head pose.
    float catchClay=smoothstep(.78,.99,socket);
    float3 glassClay=land*.055+float3(.016,.009,.005)*day;
    glassClay+=day*cool*(.12*skyClay*skyClay+.045)*(.25+.75*sheenClay);
    glassClay+=day*float3(.73,.86,1.)*catchClay*(.32+.58*skyClay);
    glassClay+=keyHue*litClay*pow(keyClay,72.)*1.35;
    land=lerp(land,glassClay,lens*clayNear);
    base*=1.-.87*lens*clayNear;
}
