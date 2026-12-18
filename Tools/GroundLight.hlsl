/* Local daylight. ShadeSun encodes direction divided by map span in metres.
   Estimate contact from nearby blockers in the existing solar depth map. */
{
    float localDay=day*(1.-night)*closeAir*gas*(1.-water)*(1.-smoothstep(180.,800.,depth));
    [branch] if(localDay>.001){
        float facing=clamp(dot(n,radial),-1.,1.);
        float upward=saturate(.46+.54*facing);
        float recess=(1.-openness)*.21+shade*.18;
        float contact=Tex.x<1.5?contactShade*(1.-smoothstep(18.,42.,depth)):0.;
        float visibility=(1.-recess)*(1.-.48*contact);
        float3 soil=lerp(float3(.43,.23,.08),float3(.21,.30,.095),saturate(wet));
        float3 lift=lerp(soil*keyHue,float3(.14,.22,.37)+zenith*.23,upward);
        float bounceStrength=(1.-.48*underCloud)*(1.-.53*shade);
        float3 indirect=lerp(fill, lift*bounceStrength,.74);
        float graze=1.-saturate(abs(dot(n,eye)));
        float rim=graze*graze*graze*smoothstep(-.14,.65,dot(n,light));
        float3 edgeLight=keyHue*rim*sunlit*(.075+.16*sun)*openness;
        float3 daylightPaint=base*(indirect-fill)+edgeLight*sqrt(saturate(base));
        land=lerp(land,max(0.,land+daylightPaint)*visibility,localDay);
    }
}

// Dry steppe has very little green in its pigment. Give the soil its own
// brushwork, keeping the planet's palette and any shadow already on it.
[branch] if(Tex.x<1.5 && water<.01 && depth<78. && closeAir>.01){
    float soilNear=closeAir*(1.-smoothstep(20.,78.,depth));
    float gritNear=1.-smoothstep(6.,23.,depth);
    float slopeCover=smoothstep(.65,.96,dot(n,radial));
    float meadowHue=smoothstep(.012,.087,base.g-base.b)*slopeCover;
    // All three frequencies repeat across the 512 m camera rebase.
    float bankPatch=detail.N(metres*.5+phaseShift,256.);
    float thatch=detail.N(metres*float3(3.,6.,2.)+2.*bankPatch,512.);
    float sward=smoothstep(.32,.68,bankPatch*.69+thatch*.31+.08*wet);
    float exposed=1.-sward;
    float3 brush=lerp(float3(.83,.64,.60),float3(.81,1.09,.74),sward);
    float3 glaze=lerp(float3(1.,1.,1.),brush,meadowHue);
    glaze*=.84+.31*smoothstep(.22,.78,thatch);
    [branch] if(gritNear>.001){
        float grit=detail.N(metres*float3(11.,9.,14.)+thatch,512.);
        float chips=smoothstep(.68,.78,grit)*(.25+.75*exposed);
        float hollows=1.-smoothstep(.18,.36,grit);
        float straw=smoothstep(.57,.74,thatch)*meadowHue*sward;
        glaze+=gritNear*(chips*float3(.49,.47,.61)-.23*hollows+
            straw*float3(.29,.21,.09)*smoothstep(.32,.67,grit));
    }
    float3 paintSoil=lerp(float3(1.,1.,1.),glaze,soilNear);
    land*=paintSoil;
    base*=paintSoil;
}
