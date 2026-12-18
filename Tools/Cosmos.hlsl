// Camera-relative positions. Weather = world-units/metre, air density, radius in render units.
struct GlobeDetail
{
    float Hash(float3 p){
        p=frac(p*float3(.1031,.11369,.13787));
        p+=dot(p,p.yxz+19.19);
        return frac((p.x+p.y)*p.z);
    }
    float N(float3 p, float repeat=0.){
        float3 a=floor(p),t=frac(p);
        t=t*t*(3-2*t);
        if(repeat>0.){
            // Both lattice corners wrap. The camera offset can rebase by
            // 512 metres with no jump in the local detail.
            float3 l=frac(a/repeat)*repeat;
            float3 r=frac((a+1.)/repeat)*repeat;
            return lerp(
                lerp(lerp(Hash(l),Hash(float3(r.x,l.yz)),t.x),lerp(Hash(float3(l.x,r.y,l.z)),Hash(float3(r.xy,l.z)),t.x),t.y),
                lerp(lerp(Hash(float3(l.xy,r.z)),Hash(float3(r.x,l.y,r.z)),t.x),lerp(Hash(float3(l.x,r.yz)),Hash(r),t.x),t.y),t.z);
        }
        return lerp(
            lerp(lerp(Hash(a),Hash(a+float3(1,0,0)),t.x),lerp(Hash(a+float3(0,1,0)),Hash(a+float3(1,1,0)),t.x),t.y),
            lerp(lerp(Hash(a+float3(0,0,1)),Hash(a+float3(1,0,1)),t.x),lerp(Hash(a+float3(0,1,1)),Hash(a+1),t.x),t.y),t.z);
    }
    float FB(float3 p){
        float f=N(p)*.52;
        p=p.yzx*2.06+7.1; f+=N(p)*.26;
        p=p.yzx*2.04-1.6; f+=N(p)*.135;
        p=p.yzx*2.08+3.2; f+=N(p)*.065;
        return f+N(p*2.1)*.032;
    }
    float3 SkyReflection(float3 reflected,float3 normal,float3 low,float3 high,float seconds){
        float height=saturate(dot(reflected,normal));
        float3 hue=lerp(low,high,smoothstep(.0,.64,height));
        float cloud=FB(reflected*5.6+seconds*.012);
        return lerp(hue,low*1.32,smoothstep(.51,.78,cloud));
    }
    // Signed, continuous displacement along a multi-scale discharge channel.
    float Fold(float x,float seconds){
        return sin(2.8*x+seconds*.34)+.46*sin(5.6*x-.27*seconds)+.17*sin(11.*x+.48*seconds);
    }
    float3 Ribbon(float phase,float height){
        // Lower folds, mid band and high fringe share one family of hues.
        float crimson=smoothstep(.50,.73,phase);
        float emerald=1.-smoothstep(.015,.18,phase);
        float3 foot=lerp(float3(.015,1.36,.64),float3(.24,1.46,.08),emerald);
        float3 mid=lerp(float3(.034,.45,1.36),float3(.015,1.04,.69),emerald);
        float3 high=lerp(float3(1.58,.084,1.65),float3(.08,.48,1.24),emerald);
        foot=lerp(foot,float3(1.63,.039,.069),crimson);
        mid=lerp(mid,float3(1.21,.062,.35),crimson);
        high=lerp(high,float3(1.32,.17,.066),crimson);
        return lerp(lerp(foot,mid,smoothstep(.01,.143,height)),high,smoothstep(.105,.30,height));
    }
    float Fork(float v,float seed){
        return (N(float3(seed,v*17,3))-.5)*.077+
            (N(float3(seed,v*54,7))-.5)*.043+
            (N(float3(seed,v*149,17))-.5)*.022+
            (N(float3(seed,v*483,29))-.5)*.008;
    }
} detail;
// Radiant geometry for hand, glyphs and meadow lanterns. It still depth-tests
// against opaque ground, foliage and travellers in the same camera frame.
if(Tex.x>3.5 && Tex.x<4.8)return Pigment.rgb*max(0.,Tex.y);
float3 eye=normalize((float3)ViewDir);
float3 ray=-eye;
float3 up=normalize(-Centre.rgb);
float3 light=normalize(Solar.rgb);
float3 position=(float3)At;
float3 radial=normalize(position-Centre.rgb);
float3 n=normalize((float3)Norm);
float elevation=dot(ray,up);
float mu=dot(up,light);
bool hasSky=Pulse.b>0;
float gas=hasSky?saturate(Climate.r):1.;
float air=saturate(Weather.g)*gas;
float t=Pulse.r;
float wet=Strike.b;
float3 pole=Pole.rgb;
float3 front=Front.rgb;
float frontRange=length(up-front)/max(.002,Pulse.b);
float storm=Climate.g*(1-smoothstep(.28,1.,frontRange));
float burst=Strike.r*storm;
float oval=abs(dot(up,pole))-Pulse.g;
float glow=Climate.b*(1-smoothstep(.045,.19,abs(oval)));
float closeAir=smoothstep(.51,.99,Weather.g);
float night=1-smoothstep(-.26,.04,mu);
float3 magnetic=normalize(pole-up*dot(up,pole)+float3(.00001,.00002,.00003));
float3 frontDir=normalize(front-up*dot(front,up)+magnetic*.000001);
float offsetFlash=(detail.Hash(float3(Strike.g,12.,2.))-.5)*.56;
float hue=Palette.r;
float phaseShift=Palette.g;
float cycle=Palette.b;
float ribbonIndex=saturate(hue+.49*cycle+.075*sin(.31*t+phaseShift));
float stormIndex=saturate(.12+.61*hue+.27*detail.Hash(float3(Strike.g,phaseShift,7.)));
float3 discharge=lerp(float3(.23,.36,1.),float3(.64,.24,1.),smoothstep(.25,.65,stormIndex));
discharge=lerp(discharge,float3(1.,.57,.24),smoothstep(.67,.89,stormIndex));
float sun=max(0,dot(ray,light));
float daylight=smoothstep(-.16,.19,mu);
float dusk=pow(1-abs(mu),5);
float3 horizon=lerp(float3(.034,.048,.12),float3(.63,.88,1.4),daylight);
float ember=saturate(.21+.51*hue+.28*sin(.037*t+phaseShift));
float3 sunset=lerp(float3(1.82,.63,.16),float3(1.53,.12,.38),ember);
horizon=lerp(horizon,sunset,dusk*.72);
float3 zenith=lerp(float3(.003,.009,.032),float3(.038,.24,.72),daylight);
horizon=lerp(horizon,float3(.026,.062,.164)+float3(.17,.065,.13)*dusk,night*.8);
horizon=lerp(horizon,float3(.095,.078,.21)+float3(.26,.16,.15)*dusk,storm*.8);
zenith=lerp(zenith,float3(.014,.013,.069),storm*.85);
float evening=exp(-abs(mu-.036)*6.8)*air;
float3 rose=lerp(float3(1.07,.22,.137),float3(.88,.112,.31),ember);
float3 apricot=float3(2.2,.78,.235);
float3 emberSky=lerp(rose*.43,apricot,saturate(.26+sun*.86));
horizon=lerp(horizon,emberSky,evening*(1.-storm)*.93);
zenith=lerp(zenith,float3(.048,.027,.205),evening*(1.-storm));
float3 sky=lerp(horizon,zenith,smoothstep(-.03,.66,elevation));
float duskBelt=exp(-abs(elevation-.21)*6.6);
sky=lerp(sky,lerp(float3(.205,.054,.33),rose*.68,sun),evening*duskBelt*.71);
sky+=float3(1.,.51,.19)*pow(sun,49.)*evening*.87;
sky+=float3(1,.72,.4)*pow(sun,14)*.42;
// Basin UVs share the same plane as the mirrored crown map. The normal
// perturbation breaks the reflection into streaks at grazing angles.
[branch] if(Tex.x>4.8 && Tex.x<6.1){
    float2 q=Tex-float2(5.,0.);
    float3 v=normalize((float3)ViewDir);
    float3 vertical=normalize(-Centre.rgb);

    float clock=Swash.r;
    float2 p=(q-.5)*94.;
    float r=length(p);
    float drift=detail.N(float3(p*float2(.27,1.1),clock*.48));
    float wind=detail.N(float3(p*float2(1.2,3.3),clock*.91));
    float ripples=sin(r*2.4+clock*6.5*Swash.b)*abs(Swash.b)*exp(-r*.057);
    float2 slope=float2(drift-.5,wind-.5)+ripples*(p/max(.1,r));
    float3 side=normalize(cross(vertical,float3(0,0,1)));
    float3 m=normalize(vertical+.13*(side*slope.x+cross(side,vertical)*slope.y));
    float3 rayR=reflect(-v,m);
    float fresnel=pow(1.-saturate(dot(v,m)),3.);
    float3 blueSky=detail.SkyReflection(rayR,vertical,horizon,zenith,clock);
    float2 shadow=Texture2DSampleLevel(Shallows,ShallowsSampler,q+slope*float2(.008,.019),0).rg;
    float3 reflection=lerp(blueSky,float3(.004,.024,.048)+float3(.012,.074,.061)*shadow.g,shadow.r);
    float depth=max(0.,(1.-Pigment.r)*Swash.g);
    float3 bed=lerp(float3(.78,.59,.255),float3(.014,.64,.49),smoothstep(0.,1.3,depth));
    bed=lerp(bed,float3(.002,.046,.105),smoothstep(.82,5.6,depth));
    float3 lake=lerp(bed,reflection,saturate(.096+.68*fresnel+shadow.r*.37));
    float glint=saturate(dot(rayR,light));
    lake+=float3(1.,.81,.48)*(pow(glint,330.)*3.2+pow(glint,28.)*.33);
    float edge=1.-smoothstep(.0,.17,depth);
    lake+=float3(.63,.94,.89)*(edge*(.27+wind*.57)+.22*abs(ripples)+smoothstep(.87,.99,wind)*.44);
    return lake*lerp(.065,1.,smoothstep(-.09,.36,dot(vertical,light)));
}
if(Tex.x>2.5){
    float3 fixedRay=float3(dot(ray,SkyX.rgb),dot(ray,cross(SkyZ.rgb,SkyX.rgb)),dot(ray,SkyZ.rgb));
    float telescope=1.-smoothstep(.08,.5,LunarRadii.z);
    float3 cell=fixedRay*296;
    float3 q=frac(floor(cell)*float3(.1099,.1131,.1373));
    q+=dot(q,q.yzx+33.33);
    float hash=frac((q.x+q.y)*q.z);
    float stars=smoothstep(.975,1,hash)*pow(saturate(1-2*length(frac(cell)-.5)),3);
    float3 space=float3(.0015,.003,.012)+stars*4*float3(.81,.89,1);
    float2 atlas=float2(.5+atan2(fixedRay.y,fixedRay.x)*.15915494,.5-asin(clamp(fixedRay.z,-1.,1.))*.31830989);
    float beacon=Texture2DSampleLevel(StarMap,StarMapSampler,atlas,0).r;
    space+=float3(1.9,2.48,3.5)*beacon;
    float3 planets[8]={Roamer0.rgb,Roamer1.rgb,Roamer2.rgb,Roamer3.rgb,Roamer4.rgb,Roamer5.rgb,Roamer6.rgb,Roamer7.rgb};
    [unroll] for(int b=0;b<8;b++){
        float lum=length(planets[b]);
        float d=length(planets[b]/max(lum,.01)-ray);
        float3 starTint=lerp(float3(1,.45,.16),float3(.6,.91,1.),frac(b*.618));
        space+=lum*starTint*(exp(-d*d*122000.)*6.+.34*exp(-d*89.));
    }
    space*=1.-.94*telescope;
    float band=dot(fixedRay,normalize(float3(.65,-.28,.56)));
    space+=float3(.016,.019,.056)*exp(-14*abs(band+.13));
    [branch] if(ImpactHeat.r>0. && ray.x>0.){
        float age=ImpactHeat.g;
        float2 plane=ray.yz/max(.001,ray.x*ImpactHeat.b);
        float r=length(plane);
        float2 polar=plane/max(.001,r);
        float3 ash=float3(polar*9.,age*.83);
        float dust=detail.FB(ash+float3(r*1.9,r*2.2,0));
        float outflow=max(0.,r-.85);
        float cloud=exp(-outflow*(4.-dust*3.2))*(.2+dust*dust);
        float veil=saturate((.7+age*6.-r)*2.);
        float angle=atan2(polar.x,polar.y);
        float spark=0.;
        [unroll] for(int v=0;v<3;v++){
            float sector=angle*(34.+v*16.);
            float seed=detail.Hash(float3(floor(sector),v,12.));
            float radius=.67+(.8+seed*6.)*age-.6*age*age;
            float2 q=float2((frac(sector)-.5)*.26,(r-radius)*.76);
            spark+=exp(-length(q)*144.)*step(.39,seed);
        }
        float crest=exp(-abs(r-.45-age*6.)*12.);
        space+=ImpactHeat.r*(float3(1.,.236,.041)*cloud*veil+
            float3(1.,.68,.23)*(7.*spark+.44*crest));
    }
    // A faint dust lane in the same fixed frame as the constellation atlas.
    [branch] if((air<.7||night>.15)&&telescope<.05){
        float nebula=detail.FB(fixedRay*5.1+float3(18.,1.,5.));
        float wisps=detail.N(fixedRay*17.3+nebula*2.);
        float lane=band+.12+(nebula-.5)*.47;
        float clusters=exp(-abs(lane)*7.7)*smoothstep(.25,.74,nebula+wisps*.18);
        float dust=exp(-abs(lane-.01)*38.)*(.35+wisps);
        space=space*(1.-.54*dust)+lerp(float3(.012,.041,.089),float3(.125,.038,.12),wisps)*clusters*(1.-.65*dust);
    }
    // INSERT_NURSERY
    float h=(length(cross(Centre.rgb,ray))-Weather.b)/max(1.,Weather.b);
    float facing=saturate(2*dot(normalize(ray*max(0,dot(Centre.rgb,ray))-Centre.rgb),light)+.35);
    float limb=exp(-max(0,h)*65)*smoothstep(0,.1,dot(ray,-up))*facing;
    space+=float3(.10,.43,1.2)*limb;
    float3 result=lerp(space,sky,air);
    float cover=0;
    float eclipse=saturate(Sundial.g);
    float blackout=smoothstep(.72,1.,eclipse);
    float starRadius=Sundial.r>0.?Sundial.r:.014;
    float solarDist=length(ray-light)/starRadius;
    float3 limbColor=lerp(float3(1.,.85,.54),float3(1.,.24,.054),air*(1.-smoothstep(.005,.23,elevation)));
    result=lerp(result,space+float3(.005,.017,.062),blackout*.98*closeAir);
    float solarLens=telescope*(1.-smoothstep(.96,.995,-dot(light,up)))*smoothstep(.98,.99,sun);
    if(Sundial.r>0.){
        // Neutral-density telescope glass softens atmospheric glare.
        result=lerp(result,float3(.008,.012,.036)+space*.28,solarLens*.996);
        limbColor=lerp(limbColor,float3(1.,.31,.046),solarLens);
        float3 fringe=(ray-light)/starRadius;
        float granulation=detail.N(fringe*46.)*.29+detail.N(fringe*12.)*.43;
        float plasma=detail.FB(normalize(fringe+.00001)*8.+solarDist*.31);
        float tendril=exp(-max(0.,solarDist-1.)*(3.8-3.*plasma));
        result+=limbColor*(pow(sun,390)*1.33*(1.-eclipse)*(1.-.996*solarLens)
            +(1.-smoothstep(.996,1.004,solarDist))*(3.+3.7*granulation)*(1.-solarLens*.42)
            +exp(-abs(solarDist-1.)*35.)*2.*plasma+tendril*tendril*plasma*.91*(1.-blackout));
        result+=float3(.6,.77,1.)*tendril*blackout*plasma*plasma*2.8;
    }
    [branch] if(hasSky && closeAir>.001){
        float3 north=magnetic;
        float3 east=cross(up,north);
        float side=dot(ray,east);
        float towards=dot(ray,north)*sign(dot(pole,up));
        float altitude=saturate(elevation);
        float veil=smoothstep(-.08,.06,elevation)*closeAir;
        // Stars remain visible through a clear night sky. Use the sky ray,
        // never screen coordinates, so the field stays fixed during a pan.
        float haze=detail.FB(ray*5.3);
        result+=night*veil*(space*(.64+.8*haze)+float3(.10,.036,.17)*haze*haze*exp(-6*abs(band)));
        // Project an angular sweep on the local sky before the moon and
        // cloud passes. Its entire trail is a function of the orbital clock.
        [branch] if(night*Meteor.r>.01&&telescope<.05&&towards>.32){
            float age=Meteor.g;
            [branch] if(age<1.){
                float id=Meteor.b;
                float spin=detail.Hash(float3(id,phaseShift,17.));
                float2 start=float2((spin-.5)*.86,.29+.19*detail.Hash(float3(id,13.,phaseShift)));
                float2 path=float2(spin>.5?-.58:.58,-.31);
                float2 d=float2(side,elevation)-start;
                float trail=age-dot(d,path)/dot(path,path);
                float spread=abs(dot(d,float2(-path.y,path.x)))/length(path);
                float tail=exp(-max(0.,trail)*11.)*smoothstep(-.004,.001,trail);
                float core=exp(-length(d-path*age)*327.);
                float feather=exp(-spread*137.)*.11+exp(-spread*970.);
                float3 colour=lerp(float3(.36,.65,1.),float3(1.,.54,.22),spin);
                result+=veil*night*Meteor.r*smoothstep(0.,.19,age)*(1.-smoothstep(.65,1.,age))*
                    (colour*tail*feather*2.6+float3(4.,3.9,3.5)*core);
            }
        }
        [branch] if(glow*night>.001){
            float3 curtains=0;
            // Folded sheets. The base rises as the observer nears the oval.
            [unroll] for(int k=0;k<3;k++){
                float layer=(float)k;
                float x=side*(2.24-.34*layer)+layer*1.53+.34*towards+hue*.46;
                float wave=detail.Fold(x,t);
                float ridge=.043+layer*.093+(.052+.014*layer)*wave+.15*(1.-towards)-oval*1.48+side*(layer-1.)*.172;
                float height=elevation-ridge;
                float s=x+.075*wave+.046*sin(3.*x+.64*t)+height*.23;
                float filaments=detail.N(float3(s*47.,t*.72,layer*18.));
                float beams=detail.N(float3(s*12.,t*.31,layer*12.));
                float ribbon=smoothstep(-.024,.012,height)*exp(-max(0.,height)*(6.8+4.*beams));
                float core=exp(-abs(height)*77.);
                float colorIndex=saturate(ribbonIndex+.11*(beams-.5)+.038*wave);
                float3 tint=detail.Ribbon(colorIndex,height+layer*.061);
                float shimmer=(.07+.93*beams)*(.26+1.06*filaments);
                curtains+=(tint*ribbon*shimmer+detail.Ribbon(colorIndex,.01)*core*.23)*(.57+.43*sin(x+.17*t+layer));
            }
            result+=curtains*glow*night*veil*saturate(.73+.58*towards)*1.32;
        }
    }
    // Ray/sphere intersection in units of each satellite's radius, before clouds.
    float3 moons[2]={MoonOne.rgb,MoonTwo.rgb};
    float nearest=1e9;
    [unroll] for(int i=0;i<2;i++){
        float3 moon=moons[i];
        float along=dot(moon,ray);
        if(along<=0.)continue;
        float3 off=ray*along-moon;
        float r=length(off);
        float copper=air*(1.-smoothstep(0.,.128,elevation));
        float3 amber=lerp(float3(.71,.85,1.),float3(1.,.255,.037),copper);
        float fraction=saturate(.5-.5*dot(light,normalize(moon)));
        float3 center=moon*LunarRadii[i]-Centre.rgb/Weather.b;
        float gap=dot(center,light)<0.?length(cross(center,light)):9.;
        float tint=1.-smoothstep(.67,1.36,gap);
        result+=lerp(amber,float3(.79,.041,.012),tint)*exp(-r*.94)*fraction*fraction*.39;
        [branch] if(r<1.008 && along<nearest){
            nearest=along;
            float z=sqrt(saturate(1.-r*r));
            float3 norm=off-z*ray;
            float3 map=float3(dot(norm,SkyX.rgb),dot(norm,cross(SkyZ.rgb,SkyX.rgb)),dot(norm,SkyZ.rgb));
            float basalt=detail.FB(map*3.1+17.*i);
            float grain=detail.FB(map*27.7+basalt*4.);
            float albedo=(.44+.83*smoothstep(.37,.58,basalt))*(.4+1.33*grain);
            [unroll] for(int j=0;j<3;j++){
                float3 p=map*(3.5+j*j*6.);
                float3 bin=floor(p);
                float seed=detail.Hash(bin);
                float crater=length(frac(p)-.5)/(.07+.39*seed);
                albedo*=1.-.53*(1.-smoothstep(.33,.97,crater))+.59*exp(-abs(crater-1.)*10.);
            }
            float3 lunarPoint=center+norm*LunarRadii[i];
            float soft=length(center)*starRadius;
            float reach=length(cross(lunarPoint,light));
            float umbra=dot(lunarPoint,light)<0.?1.-smoothstep(1.-soft,1.+soft,reach):0.;
            float3 blood=lerp(float3(.53,.006,.003),float3(1.95,.22,.021),saturate(reach))*gas;
            float3 tintMoon=lerp(amber*1.93,blood,umbra);
            float lambert=saturate(dot(norm,light));
            float3 disc=tintMoon*albedo*pow(lambert,.53)*(.66+.44*z);
            disc+=float3(.006,.011,.026)*(.59+albedo)+sky*air*daylight*.084*(1.-eclipse)*(1.-solarLens);
            if(Afterglow.g>0. && length(moon)<30.){
                float glowIn=smoothstep(.82,1.,Afterglow.g);
                float crust=detail.FB(norm*12.+.6*detail.FB(norm*5.));
                float veins=exp(-abs(crust-.54)*62.);
                disc+=float3(.38,.21,.14)*albedo+float3(3.8,.45,.025)*glowIn*(veins+.4*pow(r,5.));
            }
            result=lerp(result,disc,1.-smoothstep(.994,1.007,r));
        }
    }
    [branch] if(hasSky && closeAir>.001){
        float3 north=magnetic;
        float3 east=cross(up,north);
        float altitude=saturate(elevation);
        float veil=smoothstep(-.08,.06,elevation)*closeAir;
        [branch] if(wet>.001){
            // Project through a curved cloud deck. Parallax and drifting
            // ridges are evaluated only on visible sky, including free look.
            float3 p=ray*(1.67/(.19+altitude))+up*(29.+phaseShift)+east*(.025*t);
            float body=detail.FB(p+detail.N(p*1.7)*.44);
            float detailCloud=detail.FB(p*3.4+north*(.043*t));
            float density=.70*body+.30*detailCloud+.21*storm;
            cover=smoothstep(.52,.68,density)*wet*veil*(1.-.81*telescope)*(1.-.94*solarLens);
            float rim=1-smoothstep(.5,.625,density);
            float3 tint=lerp(float3(.034,.046,.123),float3(.94,1.04,1.21),daylight);
            tint=lerp(tint,float3(.019,.019,.069),storm*.92);
            float3 cloudColor=tint*(.43+1.26*detailCloud);
            cloudColor+=sunset*rim*dusk*(.39+.61*sun);
            cloudColor+=float3(.19,.16,.32)*rim*(.3+.7*storm);
            cloudColor+=float3(.15,.11,.26)*storm*saturate(1.-(density-.51)*4.);
            // Silver and apricot edges around a deep indigo anvil.
            float curl=detail.FB(p*6.7+body*2.3);
            float billow=saturate((density-.48)*3.3+.37*(curl-.5));
            float shelf=smoothstep(.03,.34,elevation+.21*(body-.5));
            float3 twilight=lerp(sunset*.27,lerp(float3(.055,.047,.157),float3(.15,.031,.091),hue),smoothstep(.0,.22,elevation));
            float3 anvilTint=lerp(float3(.16,.117,.23),float3(.006,.005,.027),saturate(billow*1.3+shelf*.51));
            anvilTint+=(.025+.29*pow(saturate(1.-billow),3.))*float3(1.,.59,.51)*(.37+curl);
            anvilTint+=float3(.033,.045,.124)*saturate(3.1*(detailCloud-.39)+.62*(curl-.5))*(.28+.72*(1.-shelf));
            float saffron=saturate(.2+sun*.8)*evening*(1.-storm);
            float3 litCloud=lerp(float3(.155,.071,.218),float3(1.94,.56,.226),saturate(.07+.81*rim+.31*detailCloud));
            cloudColor=lerp(cloudColor,litCloud,saffron)*(1.-.94*blackout);
            cloudColor+=float3(1.28,.65,.22)*pow(sun,18.)*rim*rim*daylight*(1.-blackout);
            result=lerp(result,cloudColor,cover*.95);
            // Shafts open between ridges of the cloud deck and converge at
            // the projected sun. Fade into a warm, thin waist over the land.
            [branch] if(sun>.56 && mu>-.14 && mu<.45 && telescope<.5){
                float3 azimuth=normalize(cross(up,light)+.00001);
                float2 scatterRay=float2(dot(ray,azimuth),dot(ray,cross(light,azimuth)));
                float3 fan=float3(normalize(scatterRay+.00001)*11.4,.038*t);
                float shaft=pow(saturate(.56*detail.N(fan)+.44*detail.N(fan*2.11)),3.);
                float cone=pow(sun,8.)*(1.-storm)*saturate(1.-elevation*1.84)*veil*(1.-cover);
                result+=float3(1.43,.72,.24)*shaft*cone*evening;
            }
            result=lerp(result,lerp(twilight,anvilTint,smoothstep(.28,.67,density+shelf*.14)),smoothstep(.07,.64,storm)*closeAir*.97);
            [branch] if(storm>.005){
                float3 forward=frontDir;
                float u=dot(ray,cross(up,forward)),v=elevation;
                float shift=offsetFlash;
                float a=u-shift;
                float facingStorm=smoothstep(.56,.88,dot(ray,forward))*closeAir;
                // Wind-swept shafts of rain underneath the anvil.
                float shaft=detail.N(float3(33*(u+v*.24)+.42*t,2.1*v-t*.29,13.));
                float downpour=facingStorm*(1.-smoothstep(.04,.32,v))*saturate(1.1-abs(u)*1.62);
                result=lerp(result,float3(.031,.037,.101),downpour*storm*(.31+.56*shaft));
                [branch] if(burst>.001 && facingStorm>.001){
                    float seed=Strike.g+11.;
                    float bolt=abs(a-detail.Fork(v,seed)-.16*v);
                    float boltLight=exp(-bolt*680.)*7.+exp(-bolt*104.)*1.56+exp(-bolt*18.)*.45;
                    // Each return stroke reuses the trunk, but a different set
                    // of leaders reaches full length. Branches stay attached.
                    float beat=floor(StrikeAge*19.5+.49);
                    [unroll] for(int j=0;j<5;j++){
                        float r=detail.Hash(float3(seed,j,9.));
                        float y=.075+.041*j+.032*r;
                        float len=y-v;
                        float extent=.055+.13*detail.Hash(float3(j,seed,17.));
                        float power=.29+.92*detail.Hash(float3(j,seed,beat));
                        float split=detail.Fork(y,seed)+.16*y;
                        float slope=(j%2==0?1.:-1.)*(.48+1.04*r);
                        float forkSeed=seed+1.+j;
                        float path=split+slope*len+(detail.Fork(v,forkSeed)-detail.Fork(y,forkSeed))*.81;
                        float branch=abs(a-path);
                        float fade=step(0.,len)*(1.-smoothstep(extent*.27,extent,len));
                        boltLight+=(exp(-branch*810.)*3.3+exp(-branch*166.)*.28)*power*fade;
                        float twig=len-extent*.39;
                        float hair=abs(a-path+twig*slope*1.48);
                        boltLight+=exp(-hair*970.)*step(0.,twig)*fade*power*.97;
                    }
                    float flare=exp(-8.*length(float2(a-.04,v-.294)));
                    result+=facingStorm*burst*(discharge*flare*(.15+2.54*detailCloud)
                        +(.34+discharge*1.22)*boltLight*(1-smoothstep(.23,.34,v)));
                }
            }
        }
    }
    [branch] if(LunarHeat.r>0. && air>.001){
        float3 axis=normalize(LunarBasin.rgb);
        float nearBasin=1.-smoothstep(1.,1.72,length(up-axis)/length(LunarBasin.rgb));
        float facing=saturate(dot(ray,normalize(axis-up*dot(up,axis)+.0001)));
        float cinder=nearBasin*exp(-abs(elevation)*5.4)*(.32+facing*facing)*LunarHeat.r;
        result+=float3(1.24,.17,.032)*cinder*(.63+.63*detail.FB(ray*7.+.031*t));
    }
    [branch] if(Afterglow.r>0.){
        float f=detail.FB(ray*5.+t*.025);
        float ash=Afterglow.r*(1.-.7*max(0.,elevation));
        float3 smoke=lerp(float3(.036,.019,.053),float3(.84,.179,.04),f*f+.25);
        result=lerp(result,smoke,ash*.89);
        float dir=saturate(dot(ray,normalize(LunarBasin.rgb-up*dot(up,LunarBasin.rgb)+.0001)));
        float front=pow(dir,5.)*exp(-abs(elevation)*4.);
        result+=float3(1.9,.35,.029)*front*ash*(.26+f);
        result+=float3(12.,5.4,1.5)*Afterglow.b*(.1+front);
    }
    if(Sundial.r>0.)return result;
    return result+float3(1,.82,.5)*(pow(sun,360)*1.18+smoothstep(.99986,.99992,sun)*9)*(1.-.97*cover);
}
float day=smoothstep(-.15,.17,dot(radial,light));
float key=max(0,dot(n,light));
float3 base=Pigment.rgb;
// Cached poses carry colour and markings on the walker component. The
// merged near mesh carries those same values in its vertex streams.
float2 Tex2=HideUV;
if(abs(Tex.x-2.09)<.005 && abs(WalkerPattern)>.5 && CoatUV.y<=1.61){
    base*=WalkerColour.rgb;
    Tex2.y=WalkerPattern;
}
float3 metres=GroundOffset.rgb+position/max(.001,Weather.r);
bool needles=Tex.x>2.1;
float openness=needles?saturate(Tex.y):1.;
float3 facet=normalize(cross(ddy(position),ddx(position))+n*.0000001);
facet*=dot(facet,n)<0?-1.:1.;
if(needles){
    n=normalize(lerp(n,facet,.66));
    key=saturate(dot(n,light));
    base*=.34+.76*openness;
}
float edge=pow(1-saturate(dot(radial,eye)),3);
float depth=length(position)/max(.0001,Weather.r);
float water=0;
float grain=0;
float whitecap=0.,wake=0.,drenched=0.;
float3 swellSlope=0.;
float2 coastUV=0.;
float shoreMix=0.;
if(Tex.x<1.5){
    float h=Tex.x*14000;
    grain=(detail.N(radial*169)-.5)*.63+(detail.N(radial*371)-.5)*.43+(detail.N(radial*855)-.5)*.28+(detail.N(radial*2068)-.5)*.17;
    float bed=h;
// INSERT_SURGE
    swellSlope=side*current.g+inland*current.b;
    drenched=saturate(-current.a);
    coastUV=chart;
    shoreMix=mask;
    wake=max(0.,current.a);
    float shore=h-Sundial.b-surge+grain*260*smoothstep(4500.,95000.,depth);
    float localCoast=(1.-smoothstep(1200.,4700.,depth))*closeAir;
    float chop=detail.N(radial*610000.+t*.07);
    float swash=shore+.14*sin(shore*4.+t*1.9+chop*6.)+.19*(chop-.5);
    water=lerp(1.-smoothstep(-12.,5.,shore),1.-smoothstep(-.1,.05,swash),localCoast);
    float3 shallow=lerp(float3(.017,.47,.43),float3(.003,.065,.205),smoothstep(0.,780.,-shore));
    float3 ocean=lerp(shallow,float3(.004,.02,.098),smoothstep(720.,5300.,-shore));
    ocean*=1.+grain*.42;
    float polar=smoothstep(.73,.87,abs(radial.z)+grain*.04);
    ocean=lerp(ocean,float3(.76,.89,1.),polar);
    // The thin front is translucent. The deeper flank reflects the sky.
    [branch] if(mask>0.){
        float column=max(0.,-shore);
        float2 uv=chart/max(.46,Surge.b);
        float swirl=detail.N(float3(uv*.36,Swash.r*.19));
        float band=sin(column*2.7-Swash.r*1.7+swirl*6.);
        float shoal=exp(-column*1.25);
        float3 blue=lerp(float3(.017,.32,.28),float3(.002,.037,.132),1.-exp(-column*.62));
        float grazing=saturate(1.-dot(eye,up));
        float3 skyGlint=lerp(float3(.008,.123,.23),float3(.038,.45,.38),swirl);
        blue=lerp(blue,skyGlint,.23+grazing*.19);
        blue=lerp(blue,float3(.79,.62,.37),.58*exp(-column*2.1));
        ocean=lerp(ocean,blue,mask*(1.-polar));
        float lace=exp(-abs(shore)*3.)*(.54+.46*swirl);
        whitecap=saturate(.74*lace+water*(wake*(.56+.42*swirl)+shoal*.19*smoothstep(.53,.97,band)))*mask;
    }
    base=lerp(base,ocean,water);
    float beach=1-smoothstep(1.,20.+40.*smoothstep(5000.,50000.,depth),abs(shore-8.));
    float damp=1.-smoothstep(.04,4.,shore);
    float3 sand=lerp(float3(.96,.79,.42),float3(.38,.23,.134),damp*localCoast);
    base=lerp(base,sand,beach*.82*(1.-localCoast*water));
    base*=1.-drenched*(1.-water)*float3(.53,.48,.36);
    float foam=(1.-smoothstep(.008,.15,abs(swash+.1)))*(.25+chop);
    base=lerp(base,float3(.85,1.,1.),saturate(foam)*localCoast);
    base*=1.+grain*.29*smoothstep(4500.,130000.,depth);
    // Break up the uniform shallows with shifting, intersecting wavelets.
    [branch] if(localCoast*water>.005){
        float3 flow=radial*143200.+phaseShift;
        float curl=detail.N(flow+float3(.16,.21,-.12)*t);
        float crease=detail.N(flow*2.7+float3(.04,-.32,.21)*t+curl*1.7);
        float thread=exp(-abs(crease-.51)*41.);
        base*=lerp(float3(.48,.61,.87),float3(1.28,1.18,1.16),curl);
        base+=float3(.06,.36,.28)*thread*water*exp(-abs(shore)*.11)*localCoast;
    }
    // World-locked mottling, with an octave fade before subpixel detail
    // starts to shimmer. Use the radial direction to avoid rebasing seams.
    [branch] if(hasSky && depth<12000. && water<.99){
        float3 field=radial*float3(43000.,51000.,37000.)+phaseShift;
        float hummock=detail.N(field)-.5;
        float grit=detail.N(field*18.2)-.5;
        float fleck=detail.N(field*65.2)-.5;
        float variation=hummock*.54+grit*.4*(1.-smoothstep(400.,4200.,depth))
            +fleck*.33*(1.-smoothstep(100.,1500.,depth));
        float3 earth=lerp(float3(.57,.73,.44),float3(1.42,1.14,.83),saturate(.48+variation+.13*hue));
        base*=lerp(float3(1,1,1),earth*(1.+.66*variation),(1.-water)*(1.-smoothstep(2700.,12000.,depth)));
    }
}
if(Tex.y<-.5){
    // Break up the broad survey colour gradients at regional zoom.
    float3 ridgePos=radial*92.;
    float relief=detail.FB(ridgePos*3.8+detail.N(ridgePos)*1.5);
    float sand=detail.N(ridgePos*19.);
    float crest=saturate(1.-abs(2.*relief-1.));
    base*=.65+.29*crest+.26*sand;
    base=lerp(base,base*float3(1.32,1.04,.84),smoothstep(.43,.69,relief)*(.7-.66*water));
    // A shared level-set keeps adjacent cells of one lake continuous.
    float pool=-Tex.y-1.+(relief-.5)*.38+(sand-.5)*.09;
    float3 fresh=lerp(float3(.032,.67,.57),float3(.004,.098,.26),smoothstep(.22,.85,pool));
    base=lerp(base,fresh,smoothstep(.17,.26,pool));
    key=saturate(key*.85+(relief-.5)*.8);
}
// Broken plates of cooling basalt expose a network of hotter seams.
float magma=0.;
[branch] if(Tex.y<-.0828 && Tex.y>-.49){
    float vent=-Tex.y/.46;
    float3 rock=radial*33900.;
    float fracture=detail.FB(rock*1.31+detail.FB(rock*.52)*2.);
    float rind=detail.FB(rock*5.4+fracture);
    float striation=abs(fracture-.49+.085*(rind-.5));
    float ring=smoothstep(.18,.53,vent);
    float open=smoothstep(.78,1.,vent+.23*(fracture-.55)+.11*(rind-.5));
    magma=saturate(open+(1.-smoothstep(.0007,.009,striation))*ring*ring*ring*.43);
    base=lerp(base,float3(.08,.047,.073)*(.41+1.27*rind),ring);
    base+=ring*.12*float3(.79,.138,.035)*exp(-striation*15.);
}
float glint=pow(saturate(dot(reflect(ray,radial),light)),62);
float shade=0., contactShade=0.;
float invSpan=length(ShadeSun.rgb);
[branch] if(invSpan>.0001 && depth*invSpan<1.6){
    float3 axis=ShadeSun.rgb/invSpan;
    float3 U=normalize(cross(abs(axis.z)<.95?float3(0,0,1):float3(0,1,0),axis));
    float3 P=ShadeOrigin.rgb+position*(invSpan/max(.001,Weather.r));
    float2 uv=float2(dot(P,U),dot(P,cross(axis,U)))+.5;
    float margin=max(abs(uv.x-.5),abs(uv.y-.5));
    if(margin<.499){
        float2 sub=frac(uv*1024.-.5);
        float receiver=(1.+dot(P,axis)+(needles?.39+.36*(1.-key):.094+.18*(1.-key))*invSpan)*32767.;
        [unroll] for(int k=0;k<4;k++){
            float2 corner=float2(k%2,k/2);
            float2 tap=uv+(corner-sub)/1024.;
            float2 z=Texture2DSampleLevel(Canopy,CanopySampler,tap,0).rg;
            float2 w=lerp(1.-sub,sub,corner);
            float blocker=dot(z,float2(65280.,255.));
            shade+=w.x*w.y*step(receiver,blocker);
            float gap=(blocker/32767.-(1.+dot(P,axis)))/invSpan;
            float biasM=.044+.12*(1.-key);
            contactShade+=w.x*w.y*smoothstep(biasM,biasM+.14,gap)*(1.-smoothstep(.45,2.,gap));
        }
        shade*=1.-smoothstep(.36,.49,margin);
        contactShade*=1.-smoothstep(.36,.49,margin);
    }
}
float underCloud=0.;
[branch] if(hasSky && closeAir*day*wet>.001){
    // Drift in the same direction and clock as the cloud deck. The ground
    // pattern is planet-anchored, so it stays put as the camera moves.
    float3 flow=cross(up,magnetic);
    float3 deck=radial*min(60000.,Weather.b/max(.001,Weather.r)/150.);
    float cover=detail.N(deck+flow*(.042*t)+phaseShift)*.72+
        detail.N(deck*2.13+flow*(.089*t)+phaseShift)*.28;
    underCloud=smoothstep(.37,.71,cover)*wet*closeAir*(1.-smoothstep(1800.,8500.,depth));
}
float sunlit=(1.-.94*shade)*(1.-.78*underCloud);
float3 fill=float3(.25,.34,.48)*(1.-.29*shade);
float3 keyHue=lerp(float3(1.35,1.14,.819),float3(2.31,.84,.264),evening);
float3 cool=lerp(float3(.25,.351,.51),float3(.286,.196,.404),evening);
fill=lerp(fill,cool*(1.-.46*shade),closeAir);
float3 land=base*(float3(.05,.078,.15)+day*(fill+keyHue*key*sunlit));
// INSERT_GROUND
// Unify the local brush with the regional palette as pixels grow.
float finePaint=closeAir*(1.-smoothstep(950.,2400.,depth))*(1.-smoothstep(.83,.98,water));
[branch] if(finePaint>.0001){
    float painter=(detail.N(radial*155800.+phaseShift)-.5)*.24+(detail.N(radial*78100.)-.5)*.39;
    float jade=saturate((base.g-max(base.r,base.b))*8.);
    float3 grass=lerp(float3(.34,.48,1.24),float3(.78,.87,.82),saturate(.38+1.8*painter));
    [branch] if(Tex.x<1.5 && depth<185.){
        float3 tuft=metres*.25+phaseShift;
        float loam=detail.N(tuft,128.);
        float strokes=detail.N(metres*float3(1.,3.,2.)+loam*2.,512.);
        float nearField=1.-smoothstep(25.,185.,depth);
        float grove=smoothstep(.23,.72,.61*loam+.39*strokes);
        grass*=lerp(1.,.62+grove*.58,nearField);
        [branch] if(depth<39.){
            float blade=detail.N(metres*float3(6.,12.,3.)+2.*strokes,512.);
            float dab=smoothstep(.62,.78,blade)*smoothstep(.31,.64,strokes);
            grass+=float3(.24,.12,.04)*dab*(1.-smoothstep(5.,39.,depth));
        }
        grass+=float3(.019,.076,.135)*(1.-grove)*nearField;
    }
    land*=lerp(float3(1,1,1),grass,jade*finePaint*(1.-water));
    land+=float3(.006,.011,.024)*(1.-key)*day*finePaint;
    if(needles){
        float spark=pow(1.-saturate(abs(dot(n,eye))),3.)*openness;
        float transmission=saturate(dot(ray,light))*(.26+.74*day)*(1.-shade);
        land+=lerp(float3(.30,.56,.18),float3(1.42,.49,.099),evening)*transmission*spark*.45*finePaint;
    }
}
if(needles){
    float scatter=pow(saturate(dot(-eye,light)),4.)*openness*day*sunlit;
    land+=float3(1.36,1.13,.4)*scatter*sqrt(base)*.73;
}
// INSERT_CLAY
float mist=(1.-exp(-max(0.,depth-16.)*.003))*day*closeAir*gas*(1.-smoothstep(200.,1800.,-log(max(Weather.g,.001))*33000.));
float3 hazeColor=lerp(float3(.21,.37,.61),lerp(float3(.324,.139,.401),float3(1.39,.586,.223),sun),evening);
land=lerp(land,hazeColor,mist*.65);
float volume=evening*(1.-storm)*(1.-exp(-max(depth-7.,0.)*.012));
land+=float3(.38,.128,.049)*sun*sun*volume*day;

land+=water*day*(float3(.93,.77,.49)*glint*.74+float3(.07,.18,.27)*edge);
// The mid-altitude deck breaks into smaller banks as the camera
// approaches. Use ray intersections with a spherical weather layer so
// the gaps drift across the relief and dissolve on the way through.
float deckHeightM=3600.;
float aboveM=-log(max(Weather.g,.0001))*33000.;
float deckMix=smoothstep(deckHeightM,deckHeightM+3900.,aboveM)*(1.-smoothstep(56000.,144000.,aboveM))*air;
[branch] if(deckMix>.001 && Tex.x<1.5 && wet>.01){
    float3 eyeLocal=-Centre.rgb/Weather.r;
    float alongRay=dot(eyeLocal,ray);
    float layerRadius=Weather.b/Weather.r+deckHeightM;
    float disc=alongRay*alongRay-dot(eyeLocal,eyeLocal)+layerRadius*layerRadius;
    float entry=-alongRay-sqrt(max(0.,disc));
    if(disc>0. && entry>0. && entry<depth){
        float3 sheet=normalize(eyeLocal+ray*entry);
        float3 streaks=sheet*float3(520.,860.,610.)+phaseShift+t*.003;
        float lump=detail.N(streaks);
        float cumulus=detail.FB(streaks*3.2+lump*2.);
        float cap=smoothstep(.44,.68,.34*lump+.66*cumulus);
        float3 cotton=lerp(float3(.125,.084,.207),float3(1.27,1.18,.97),day);
        cotton+=evening*float3(1.12,.34,.11)*(1.-cap)*.87;
        land=lerp(land,cotton*(.34+.92*cumulus),deckMix*cap*saturate(wet)*.77);
    }
}
float cloud=needles||Tex.y<0.?0.:smoothstep(.26,.86,Tex.y+grain*.62)*smoothstep(.68,.985,1-Weather.g);
land=lerp(land,float3(.96,1.04,1.15)*(.06+day*.96),cloud*.79);
[branch] if(hasSky){
    float farView=smoothstep(30000.,440000.,depth);
    if(farView>.001){
        float3 delta=(radial-front)/Pulse.b;
        float cellStrength=Climate.g*(1-smoothstep(.21,1.08,length(delta)+.36*grain));
        float anvil=cellStrength*saturate(.76+grain);
        land=lerp(land,float3(.64,.71,.91)*(.18+day),anvil*farView);
        land+=float3(.47,.63,1.32)*Strike.r*cellStrength*cellStrength*farView;
        float arc=abs(dot(radial,pole))-Pulse.g+.016*grain;
        land+=detail.Ribbon(ribbonIndex,.036)*Climate.b*exp(-abs(arc)*108.)*(1-day)*farView;
    }
    // The sky supplies the colour on the shadow side. Keep a near-black
    // floor between flashes. Nearby needles catch backlight at their edges.
    float skyTint=glow*night;
    float overcast=smoothstep(.07,.69,storm);
    float dark=max(night,overcast)*closeAir;
    float3 stormHue=discharge;
    float3 strikeDir=normalize(frontDir+offsetFlash*cross(up,frontDir)+up*.42);
    float3 local=position/max(.0001,Weather.r);
    float along=dot(local,cross(up,magnetic))*.009;
    float wav=detail.Fold(along+.34,t);
    float veilTint=saturate(.44+.32*wav+.19*sin(along*5.-.77*t));
    float3 polarHue=detail.Ribbon(ribbonIndex,(1.-veilTint)*.24)*.76;
    float3 curtainDir=normalize(magnetic*sign(dot(pole,up))+up*.71+cross(up,magnetic)*(.36*wav));
    float rim=pow(1.-saturate(abs(dot(n,eye))),3.);
    float treetop=needles?openness*openness:1.;
    float stormFacing=saturate(dot(n,strikeDir)*.86+.14);
    float polarFacing=saturate(dot(n,curtainDir)*.78+.22);
    float3 leafTone=lerp(float3(.34,.39,.52),sqrt(saturate(base)),.53);
    float3 reflectance=needles?leafTone:(sqrt(saturate(base))*.67+.022);
    float3 flashLight=stormHue*burst*(.036+stormFacing*.89+rim*.62)*1.86;
    float3 ambientLight=polarHue*skyTint*(.014+polarFacing*.22+rim*.16)*(.8+.185*wav);
    float3 darkness=base*float3(.001,.002,.005);
    land=lerp(land,darkness,dark*.999);
    float3 lunarLight=0.;
    float3 discs[2]={MoonOne.rgb,MoonTwo.rgb};
    [unroll] for(int k=0;k<2;k++){
        float3 moon=discs[k];
        float3 dir=moon/max(1.,length(moon));
        float phase=saturate(.5-.5*dot(light,dir));
        float3 cen=moon*LunarRadii[k]-Centre.rgb/Weather.b;
        float shadow=dot(cen,light)<0.?1.-smoothstep(.7,1.3,length(cross(cen,light))):0.;
        float3 tint=lerp(float3(.39,.59,1.),float3(1.,.21,.03),1.-smoothstep(.003,.14,dot(dir,up)));
        tint=lerp(tint,float3(.72,.04,.012),shadow);
        float shine=phase*phase*smoothstep(-.012,.033,dot(dir,up));
        lunarLight+=tint*shine*(.012+.078*saturate(dot(n,dir))+.063*rim);
        float scatter=detail.N(radial*363000.+t*.036);
        float glimmer=length(reflect(ray,radial)-dir);
        land+=water*shine*tint*exp(-glimmer*54.)*scatter*scatter*2.3;
    }
    float3 bounce=ambientLight+flashLight+lunarLight*night+overcast*float3(.004,.005,.019);
    land+=bounce*reflectance*closeAir*(needles?.19+treetop:1.);
    if(abs(Tex.x-2.09)<.005){
        float outline=(.08+.66*rim)*smoothstep(-.45,.62,dot(n,curtainDir));
        land+=closeAir*(1.-smoothstep(22.,110.,depth))*outline*
            (polarHue*skyTint*.35+stormHue*storm*(.023+burst*.18));
    }
    // Rain catches the flash on exposed surfaces, leaving the hollows dark.
    float rain=saturate(storm*wet)*closeAir*(1.-water)*(1.-smoothstep(55.,200.,depth));
    [branch] if(rain>.001){
        float film=rain*saturate(dot(n,radial)*.74+.26)*treetop;
        float glisten=pow(saturate(dot(reflect(ray,n),strikeDir)),32.);
        land=land*(1.-.14*film)+film*((.07+.48*rim)*bounce+.89*glisten*stormHue*burst);
    }
    // Short-range aerial perspective reads as a succession of ridgelines.
    float distanceVeil=(1.-exp(-depth*.0053))*dark;
    float3 colouredMist=float3(.003,.0055,.018)+stormHue*(.009*storm+.078*burst)
        +skyTint*.052*detail.Ribbon(ribbonIndex,.11+.094*sin(t*.35+dot(ray,cross(up,magnetic))*4.));
    land=lerp(land,colouredMist,distanceVeil*.83);
    horizon=lerp(horizon,colouredMist*1.44,dark);
    if(water>.01 && closeAir>.05){
        float3 ripples=radial*156800.+phaseShift;
        float rippleValue=detail.N(ripples+float3(t*.4,0.,0.));
        float reflection=.12+.52*rippleValue*rippleValue;
        land+=water*reflection*closeAir*(skyTint*polarHue*.16+storm*stormHue*.12);
        float3 wave=radial*133000.+phaseShift;
        float a=detail.N(wave*4.2+t*float3(.41,.3,.06))-.5;
        float b=detail.N(wave*2.1-t*float3(.06,.33,.11))-.5;
        float nearWater=1.-smoothstep(63.,181.,depth);
        [branch] if(nearWater>0.){
            float swell=detail.N(metres*.5+t*float3(.16,-.21,.07),256.);
            float crest=detail.N(metres*float3(1.,4.,2.)+swell*2.6-t*float3(.15,.52,.11),512.);
            float fleck=detail.N(metres*float3(3.,2.,7.)-swell*2.1+t*.36,512.);
            a=lerp(a,swell-.5,nearWater);b=lerp(b,crest-.5,nearWater);
            float caustic=exp(-abs(crest-.52)*35.)*exp(-abs(fleck-.48)*8.);
            float fracture=smoothstep(.64,.86,crest)*smoothstep(.48,.69,fleck);
            land*=1.+nearWater*water*(a*.64+b*.34);
            land+=nearWater*day*water*float3(.27,.76,.77)*(caustic*.36+fracture*.68);
        }
        float3 surfaceN=normalize(radial-swellSlope*1.12+(.16+.29*nearWater)*(magnetic*a+cross(magnetic,radial)*b));
        float3 mirror=reflect(ray,surfaceN);
        float sunPath=saturate(dot(mirror,light));
        float gloss=pow(sunPath,660.)*.97+pow(sunPath,47.)*.19;
        float rimWater=pow(1.-saturate(dot(eye,surfaceN)),3.);
        float3 mirrorSky=lerp(horizon,zenith,saturate(dot(mirror,up)*2.));
        [branch] if(nearWater>.01){
            mirrorSky=lerp(mirrorSky,detail.SkyReflection(mirror,up,horizon,zenith,t),nearWater);
            rimWater=lerp(rimWater,.058+.942*sqrt(rimWater),nearWater);
        }
        land=lerp(land,mirrorSky*(.39+.39*rippleValue+.17*nearWater),water*closeAir*rimWater*.82);
        land+=water*closeAir*day*sunlit*keyHue*gloss*2.;
    }
    if(Tex.x>2.02&&Tex.x<2.08){
        float velvet=pow(1.-saturate(abs(dot(n,eye))),2.2);
        float back=saturate(dot(n,light)*.66+.4*dot(n,up)+.12);
        float glowAtDusk=1.-smoothstep(-.081,.103,mu);
        land+=closeAir*evening*(float3(1.24,.45,.11)*velvet*back+float3(.21,.119,.096)*sqrt(base));
        land+=float3(3.2,1.41,.35)*Tex.y*glowAtDusk*closeAir;
    }
    if(needles&&Tex.x>2.388){
        float glowPhase=.74+.26*sin(dot(radial,float3(4571.,7516.,13764.))+.32*t);
        land+=base*(.13+1.54*night+.58*evening)*glowPhase*openness;
    }
    [branch] if(GraceWave.r>0.){
        float3 delta=local*GraceWave.r-GracePoint.rgb;
        float distance=length(delta);
        float age=GraceWave.g;
        float ring=abs(distance-age);
        float wave=exp(-ring*101.)*1.8+exp(-ring*14.)*.68;
        float sheen=exp(-abs(distance-.71*age)*72.)*.35*age;
        float ripples=(.5+.5*cos(distance*59.-age*28.))*exp(-ring*5.);
        float3 tint=lerp(float3(.20,1.,.48),float3(.14,.81,1.31),water);
        float3 crest=lerp(float3(1.72,1.11,.37),float3(.8,1.24,1.62),water);
        land+=GraceWave.b*lerp(.51,.96,water)*(crest*(wave+sheen)+tint*(.9*exp(-distance*2.8)+ripples*.63));
    }
}
land*=1.-.985*smoothstep(.18,1.,Sundial.g)*closeAir;
[branch] if(ImpactHeat.r>0.){
    float hit=dot(radial,float3(0.,.97,.2431))*ImpactHeat.b;
    float front=1.-ImpactHeat.g*2.5;
    float heat=ImpactHeat.r;
    float scoria=detail.FB(radial*6.+heat*4.);
    float stress=detail.FB(radial*13.+scoria*3.);
    float crack=exp(-abs(stress-.49)*38.);
    float burning=smoothstep(front-.145,front+.01,hit+.27*(scoria-.5));
    float shell=smoothstep(.47,.78,scoria+.97*heat-.58);
    float3 lava=lerp(float3(.052,.016,.043),float3(3.2,.23,.005),shell*heat);
    lava+=float3(4.,1.34,.043)*(pow(stress,4.)+.46*crack)*heat;
    float shock=exp(-abs(hit-front)*18.)*heat;
    // Zero direction indicates a cooling shell with no directional front.
    float mixHeat=ImpactHeat.b==0.?smoothstep(0.,.59,heat):1.;
    land=lerp(land,lava,burning*mixHeat)+float3(8.,4.3,1.2)*shock;
}
land+=magma*lerp(float3(1.65,.07,.005),float3(4.4,.81,.024),magma*magma);
land=lerp(land,float3(.1,.48,1.19)*(.05+day),edge*.85*(1-Weather.g)*gas);
float fog=1-exp(-depth*.000016);
// INSERT_AIR
float3 surface=lerp(land,horizon,fog*air*air);
[branch] if(shoreMix>0.){
    float3 crestN=normalize(up-swellSlope);
    float3 mirror=reflect(ray,crestN);
    float fresnel=pow(1.-saturate(dot(eye,crestN)),3.);
    float3 skyWater=lerp(horizon,zenith,saturate(dot(mirror,up)*1.45));
    float3 glaze=skyWater*.39+float3(.009,.033,.044);
    surface=lerp(surface,glaze,shoreMix*saturate(water*(.06+.37*fresnel)+drenched*.24*fresnel));
    float scatter=saturate(length(swellSlope)*4.)*water;
    float backlight=saturate(.5+dot(crestN,light));
    surface+=scatter*float3(.004,.18,.17)*(.16+day)*backlight;
    surface*=1.-.31*scatter*(1.-backlight);
}
[branch] if(LunarHeat.r>0. && !needles){
    float radius=length(LunarBasin.rgb);
    float3 axis=LunarBasin.rgb/max(radius,.001);
    float d=length(radial-axis)/max(radius,.001);
    [branch] if(d<1.68){
        float3 tangent=normalize(cross(axis,abs(axis.z)<.94?float3(0,0,1):float3(1,0,0)));
        float3 p=float3(dot(radial,tangent),dot(radial,cross(axis,tangent)),dot(radial,axis))/radius;
        float plate=detail.FB(p*8.1);
        float ridge=detail.FB(p*31.+plate*4.);
        float fissure=detail.FB(p*122.+ridge*5.);
        float lanes=abs(plate-.51+.19*(ridge-.5));
        float vent=exp(-lanes*38.)+.68*exp(-abs(ridge-.51)*69.);
        float fold=saturate(1.-smoothstep(.58,1.36,d+.34*(plate-.49)));
        float heat=LunarHeat.r*fold;
        float film=heat*(.35+1.21*fissure+.41*ridge);
        float skin=1.-smoothstep(.44,.79,film);
        float3 crust=lerp(float3(.009,.004,.027),float3(.14,.033,.043),ridge);
        float3 lava=lerp(float3(1.02,.046,.002),float3(4.1,.91,.042),saturate(film-.54));
        float3 melt=lerp(lava,crust,skin);
        melt+=float3(5.3,1.02,.046)*vent*heat*(.25+fissure);
        melt+=float3(1.85,.19,.008)*heat*exp(-abs(fissure-.46)*55.);
        // Fractured basalt resolves at the scale of the final descent.
        [branch] if(depth<160000.){
            float nearMix=1.-smoothstep(16000.,160000.,depth);
            float flake=detail.FB(p*3190.+ridge*2.3);
            float seams=detail.FB(p*9130.+flake*5.6);
            float coal=smoothstep(.26,.59,flake+seams*.17-.24*vent);
            float vein=exp(-abs(flake-.45+seams*.07)*85.);
            float3 basalt=lerp(float3(.012,.003,.017),float3(.183,.035,.026),seams*seams);
            melt=lerp(melt,basalt,nearMix*coal);
            melt+=float3(3.7,.69,.025)*vein*nearMix*heat;
        }
        float haze=1.-exp(-depth*.0000045*air);
        surface=lerp(surface,lerp(melt,float3(.87,.085,.015),haze*.52),saturate(heat*3.));
        float shock=exp(-abs(d-LunarHeat.g)*22.)*LunarHeat.b;
        surface+=float3(4.3,1.7,.46)*shock;
    }
}
// Negative green carries the fraction of ground still scorched.
if(Afterglow.g<0. && !needles){
    float soot=saturate(-Afterglow.g)*(1.-water);
    surface=lerp(surface,surface*float3(.22,.088,.049)+float3(.028,.014,.012),soot);
}
if(Afterglow.r>0.){
    surface=lerp(surface,float3(.15,.053,.032),Afterglow.r*.31);
    float rift=detail.FB(position/max(.001,Weather.r)*.015);
    float reflected=saturate(dot(ray,normalize(LunarBasin.rgb-up*dot(up,LunarBasin.rgb)+.0001)));
    float dusk=Afterglow.r*saturate(depth*.001);
    surface+=float3(.29,.052,.008)*dusk*(.18+rift*rift*2.+pow(reflected,58.)*rift*3.)*(1.-.6*water);
    float depthTint=saturate(.24+length(swellSlope)*.78);
    surface=lerp(surface,float3(.006,.069,.097)+surface*.22,water*shoreMix*depthTint*.77);
    surface+=water*dusk*float3(.008,.07,.092);
    surface+=float3(3.,1.2,.28)*Afterglow.b;
}
if(whitecap>0.){
    float scale=max(.46,Surge.b);
    float2 grains=coastUV/scale;
    float3 drift=float3(grains*float2(.72,1.18),Swash.r*.27);
    drift.y-=Swash.r*1.43;
    float froth=detail.FB(drift);
    float3 whorl=drift*4.2+froth*3.5;
    float spray=detail.N(whorl);
    float web=exp(-abs(spray-.5)*22.);
    float lace=saturate((froth-.42)*2.7+web*.43+detail.N(whorl*3.1)*.28);
    float fizz=smoothstep(.27,.94,whitecap*.65+lace*.71);
    float3 milk=lerp(float3(.105,.45,.48),float3(1.32,1.39,1.47),fizz);
    milk*=.08+.95*day+.46*Afterglow.r;
    milk+=Afterglow.r*float3(.38,.157,.064)*fizz;
    surface=lerp(surface,milk,whitecap*(.18+.81*lace));
    surface+=whitecap*web*lace*float3(.24,.31,.35)*(.23+.77*day);
}
// Contact under the followed animal survives sunset. Posed tips in camera
// space lift clear of this short-range falloff on the swing of each leg.
[branch] if(Tex.x<1.5 && depth<12. && dot(FootA.rgb,FootA.rgb)>.001){
    float3 tips[4]={FootA.rgb,FootB.rgb,FootC.rgb,FootD.rgb};
    float3 groundM=position/max(.001,Weather.r);
    float occ=0.;
    [unroll] for(int limb=0;limb<4;limb++){
        float3 delta=groundM-tips[limb];
        float heightM=dot(delta,radial);
        float d2=dot(delta,delta)+2.*heightM*heightM;
        occ=max(occ,.47*saturate(1.-d2*39.)+.29*saturate(1.-d2*5.));
    }
    surface*=1.-occ*(1.-smoothstep(6.,9.,length(FootA.rgb)))*(1.-water);
}
// Gentle split toning in linear light, limited to the lower atmosphere.
float localGrade=gas*closeAir*(1.-smoothstep(850.,2300.,depth));
float value=dot(surface,float3(.213,.715,.072));
float3 tint=lerp(float3(.94,.99,1.07),float3(1.075,1.02,.96),smoothstep(.045,.48,value));
surface=lerp(surface,max(0.,(surface+(surface-value)*.06)*tint),localGrade);
return surface;
