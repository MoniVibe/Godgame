// Daylight air below the cloud deck. Distances and heights are in metres.
// Near silhouettes stay clear. Humid low ground holds mist longer than ridges.
{
    float vaDay=gas*day*(1.-night)*(1.-smoothstep(80.,950.,aboveM));
    float vaPath=vaDay*smoothstep(6.,44.,depth)*(1.-smoothstep(450.,1750.,depth));
    [branch] if(vaPath>.001){
        float vaSlope=elevation*depth;
        float vaPool=1.-smoothstep(1.5,26.,aboveM+vaSlope);
        float vaRain=saturate(storm);
        float vaDamp=saturate(.66*wet+.54*vaRain+.34*evening);
        float vaDepth=1.-exp2(-max(depth-6.,0.)*.019);
        float vaDensity=vaPath*vaDepth*(.07+.15*vaDamp+.10*vaPool*vaDamp);
        float3 vaTint=lerp(hazeColor,horizon,.36);
        vaTint=lerp(vaTint,float3(.115,.17,.31),vaRain);
        land=lerp(land,vaTint,vaDensity);

        // Approximate broken sunlight by projecting a point in the air
        // along the light direction. A 32 m pattern repeats at the same
        // 512 m rebase as GroundOffset. No screen-space noise or raymarch.
        float vaForward=sun*sun;
        float vaScatter=vaPath*vaForward*vaForward*(.08+.58*evening)
            *smoothstep(.005,.12,mu)*(1.-vaRain)*(1.-.7*underCloud);
        [branch] if(vaScatter>.001){
            float vaReach=min(48.,depth*.55);
            float3 vaSample=GroundOffset.rgb+vaReach*(ray-light*(elevation/max(.12,mu)));
            float vaGap=detail.N(vaSample*(1./32.)+phaseShift+cross(up,magnetic)*(.042*t),16.);
            float vaBeam=smoothstep(.31,.73,vaGap)*(.32+.68*vaDamp);
            land+=vaScatter*vaBeam*lerp(keyHue,emberSky,evening);
        }
    }
}
