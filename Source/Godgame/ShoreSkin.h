#pragma once
#include "AnimalFamilies.h"
#include "Ecology.h"

namespace AnimalSkin
{
// Reuse the clay spine, jaw and joint skin. Thin membranes, flight
// feathers and teeth sit on top of the shared volumes at render time.
struct FCoastArt
{
    double DetailM=9.;
    int Across=100,FarFaces=450,Triangles=1680,Primaries=12,Arms=4;
    double BirdM=.008;
    FColor Ink={18,21,45},Ivory={255,232,165},Gold={255,166,36};
    struct FLivery { FColor Back,Accent; };
    FLivery Colours[8]={
        {{16,93,117},{255,193,55}},{{196,56,47},{255,215,135}},
        {{35,42,97},{65,233,220}},{{126,41,112},{255,138,140}},
        {{15,124,91},{221,236,88}},{{232,127,32},{66,41,86}},
        {{68,57,155},{254,167,75}},{{61,40,68},{243,223,180}}
    };
    FColor Ocean={23,101,148},Reef={22,180,157},Mantle={92,43,123},Flame={200,56,39};
};
inline constexpr FCoastArt CoastArt{};

inline FFamily FlightSkeleton()
{
    using R=ERegion;
    return {TEXT("Soaring"),.65f,1.4f,{
        {R::Axis,0,false,1,1,0,{{97,0,31,5},{83,0,30,9},{66,0,29,14},{44,0,28,18},{26,0,34,9},{13,0,40,12}},{}},
        {R::Tail,0,false,1.8f,.45f,0,{{81,0,31,7},{101,0,34,6},{129,0,38,4}},{}},
        {R::Jaw,5,false,.92f,1,0,{{12,0,40,9},{1,0,39,7},{-13,0,37,4},{-19,0,31,.5f}},{}},
        {R::Muscle,3,true,1,1,0,{{45,8,32,10},{38,19,34,7},{41,29,35,4}},{}},
        {R::Leg,2,true,1,1,0,{{57,6,22,6},{68,9,14,3},{65,9,6,2},{55,9,4,1}},{}}
    }};
}

struct FCoastSkins
{
    FMesh Fish,Newt,Bird,FarFish,FarNewt,FarBird;
    FCoastSkins(){
        auto Families=BodyFamilies();
        auto Stock=Specimens();
        auto Water=Families[Stock[3].Family];
        // Shorten the bill of the pelagic founder into a blunt biting muzzle.
        Water.Strands[1].Low={{23,0,52,11},{10,0,52,9},{1,0,51,6},{-5,0,50,3},{-8,0,49,.7f}};
        auto Bake=[](const FFamily& Family,FSpecimen Model,FMesh& Mesh,FMesh& Far){
            Model.Build.Leg=.5f;Model.Build.Jaw=.76f;
            Model.Anatomy.Length=1;
            Model.Whiskers=0; // soft tentacles are posed individually below
            FMesh Raw;
            FString Error;
            if(!Build(Family,Model,{CoastArt.Across},Raw,Error)||!Reduce(Raw,CoastArt.Triangles,Mesh,Error)||!Reduce(Mesh,CoastArt.FarFaces,Far,Error))
                UE_LOG(LogTemp,Error,TEXT("Coast skin %s: %s"),Family.Name,*Error);
        };
        Bake(Water,Stock[3],Fish,FarFish);
        Bake(Water,Stock[5],Newt,FarNewt);
        Bake(FlightSkeleton(),Stock[1],Bird,FarBird);
        UE_LOG(LogTemp,Display,TEXT("Coast triangles swim=%d amphibian=%d flight=%d"),
            Fish.Indices.Num()/3,Newt.Indices.Num()/3,Bird.Indices.Num()/3);
    }
};

template<class T>
void DrawCoast(T& Batch,const Biosphere::FAnimal& A,FVector Base,FVector X,FVector Z,double Size,double Time,bool Distant,const Biosphere::FAxialRig& Rig,const Biosphere::FSwimPath& Path,bool Bones,const Biosphere::FInjury* Injury,Biosphere::EBloodView Level)
{
    using namespace Biosphere;
    static const FCoastSkins Library;
    const auto& Art=CoastArt;
    const bool Fly=A.Mode==ELocomotion::Flyer,Swim=A.Mode==ELocomotion::Swimmer;
    const auto& Mesh=Distant?(Fly?Library.FarBird:Swim?Library.FarFish:Library.FarNewt)
        :(Fly?Library.Bird:Swim?Library.Fish:Library.Newt);
    if(Injury&&Injury->Trauma.Recoil>0){
        const auto& T=Injury->Trauma;
        const double Twist=T.Wounds.IsEmpty()?1.:T.Wounds.Last().Side;
        X=X.RotateAngleAxis(-Twist*19.*FMath::Sin(UE_DOUBLE_PI*T.Recoil/Fluid.FlinchS),Z);
    }
    const auto Y=Z^X;
    const double Gene=A.Variation();
    const double S=Size*(Fly?Art.BirdM:SkinUnit(A));
    const bool Feeding=A.Activity==EActivity::Feed||A.Activity==EActivity::Hold||A.Activity==EActivity::Strike;
    const bool Hiding=A.Activity==EActivity::Hide;
    const bool Alert=A.Activity==EActivity::Watch;
    const bool Sprint=A.Activity==EActivity::Flee||A.Activity==EActivity::Hunt||A.Activity==EActivity::Burst||A.Activity==EActivity::Struggle;
    const bool Moving=Sprint||A.Activity==EActivity::Stalk||A.Activity==EActivity::Cluster||A.Activity==EActivity::Home||A.Activity==EActivity::School||
        A.Activity==EActivity::Forage||A.Activity==EActivity::Explore;
    const double Breath=FMath::Sin(Time*(3.8-1.2*Gene)+A.Id*2.);
    const double Phase=(A.Activity==EActivity::Struggle?Time*25.:0.)+A.Stride*(2.1-.7*Gene)+A.Id+Time*(2.8+1.8*A.Bold());
    const double Beat=FMath::Sin(Time*(13.-5.*Gene)+A.Id);
    const double Stroke=Hiding?.12:Sprint?1.16:Moving?.85:.33;
    const double Peck=Feeding?.5+.5*FMath::Sin(Time*15.+A.Id):0.;
    const double Look=(Alert?13.:Moving?1.:5.)*FMath::Sin(Time*(Alert?5.:2.)+A.Id);
    Base+=Z*S*(Fly?Beat*(Moving?4.:.7):Breath*(Hiding?.48:1.85));
    const double Pivot=Fly?56.:Swim?62.:51.,Rise=Fly?27.:Swim?51.:16.;
    const auto& Colour=Art.Colours[A.Marks>>5];
    const int Pattern=(A.Marks>>3)&3;
    const FColor Back=A.Hunter?FColor(uint8(Colour.Back.R*.61),uint8(Colour.Back.G*.58),uint8(Colour.Back.B*.68)):Colour.Back;
    const FColor Accent=Colour.Accent;
    // Integrate a travelling tangent wave with constant link lengths.
    // Skin, jaws and appendages all sample the same transported frame.
    FSwimCurve Curve;
    const double Wave=StrokePhase(A,Time);
    const double FinBeat=FMath::Sin(Wave-1.7)*AxialLaw.FinBeat;
    if(Swim)Curve.Build(Path,Rig,Wave);
    const double Ripple=FMath::Sin(Phase)*Stroke;
    const double Chest=1.+.08*Breath-.16*Hiding;
    auto At=[&](double U,double W,double H){
        const double Head=1.-FMath::SmoothStep(7.,41.,U);
        W+=Head*Look;
        H+=Head*((Alert?6.:0.)-Peck*10.);
        W*=1.+(Chest-1.)*(1.-FMath::SmoothStep(40.,90.,U));
        if(Swim&&H>66.&&U<90.)H=66.+(H-66.)*(A.Hunter?1.+.32*Gene:.36+.25*Gene);
        if(Swim){
            const auto XY=Curve.At(U,W*Rig.Beam);
            return Base+S*(X*XY.X+Y*XY.Y+Z*((H-Rise)*FMath::Sqrt(Rig.Beam)));
        }
        if(!Fly){
            const double Tail=FMath::SmoothStep(62.,149.,U);
            W-=Tail*Tail*A.Bend*.32;
            W+=Stroke*(Tail*27.*FMath::Sin(Phase-U*.035)+
                FMath::SmoothStep(15.,75.,U)*6.*FMath::Sin(Phase-U*.044));
            if(H<12.){
                const double Foot=FMath::Sign(W)*(U>65.?-1.:1.);
                U+=Ripple*Foot*9.;H+=FMath::Max(0.,Foot*FMath::Cos(Phase))*Stroke*5.;
            }
        }else if(U<3.)U*=.82+Gene*1.06;
        return Base+S*(X*(Pivot-U)+Y*W+Z*(H-Rise));
    };
    if(Swim&&Bones){
        const FColor Bone(255,223,141),Joint(255,109,41),Ink(12,31,49),Fin(61,241,205);
        const auto Skull=At(12,0,Rise);
        Batch.Bud(Skull,X,Z,FVector(19*Rig.Length,13*Rig.Beam,9)*S,Bone);
        for(int K:{-1,1}){
            Batch.Bud(At(8,9*K,Rise+6),X,Z,FVector(5,4,4)*S,Ink);
            Batch.Limb(At(18,9*K,Rise),At(-5,4*K,Rise-3),Z,3*S,1.5*S,Bone,6,Ink);
            for(int J=0;J<3;J++)Batch.Limb(At(38,4*K,Rise),At(60+J*10,(46+J*5)*K*Rig.Fin,Rise-2),Z,1.9*S,.75*S,Fin,5,Ink);
            Batch.Limb(At(115,0,Rise),At(159,20*K,Rise+K*17),Z,2*S,1*S,Fin,6,Ink);
        }
        for(int J=0;J<24;J++){
            const double U=16.+J*6.;
            Batch.Limb(At(U,0,Rise),At(U+6,0,Rise),Z,S*4,S*4,Ink,6,Ink);
            Batch.Limb(At(U,0,Rise+3),At(U+6,0,Rise+3),Z,S*2.4,S*2.4,Bone,6,Bone);
        }
        for(int J=0;J<Rig.Rings;J++){
            const double T=J/double(Rig.Rings-1),U=SwimLaw.Pivot+(151.-SwimLaw.Pivot)*T;
            Batch.Bud(At(U,0,Rise+4),X,Z,FVector(5.3,5.3,4)*S,Joint);
            for(int K:{-1,1}){
                const auto Tip=At(U+6,K*(18.-13*T),Rise);
                Batch.Limb(At(U,0,Rise+3),Tip,Z,2*S,1.5*S,Bone,5,Ink);
                Batch.Limb(Tip,At(U+11,K*(15.-11*T),Rise-5),Z,1.5*S,.55*S,Bone,5,Ink);
            }
        }
        return;
    }
    const int Start=Batch.V.Num();
    for(const auto& P:Mesh.Points){
        const float Side=FMath::Abs(P.Y);
        const float Bands=FMath::Sin(P.X*(.17f+.016f*(A.Marks&7))+Side*.1f);
        const bool Mark=Pattern==0?Bands>.18f:
            Pattern==1?FMath::Cos(P.X*.29f)*FMath::Cos(P.Y*.38f)>.35f:
            Pattern==2?Side<4.+2.*Bands:Side>6.+3.*Bands&&P.X<54;
        FColor Tint=P.Z<Rise-6?Art.Ivory:Mark&&P.X>21&&P.X<115?Accent:Back;
        if(Fly&&P.X<4)Tint=Art.Gold;
        if(Swim&&P.Z>74)Tint=Art.Ink;
        auto Point=At(P.X,P.Y,P.Z);
        if(Injury&&Level!=EBloodView::Off)for(const auto& W:Injury->Trauma.Wounds){
            const double Across=P.Y*W.Side;
            const double Distance=FMath::Abs(P.X-160.*W.Site+.43*Across+1.5*Bands);
            const double Width=100.*W.Size*(W.Age>=Fluid.ScarS?.42:1.)*(Level==EBloodView::Full?1.:.67);
            if(Across<-3||Distance>Width||P.Z>Rise+20)continue;
            Tint=W.Tint(Injury->Pigment);
            if(!Distant)Point-=Z*(S*W.Depth*6.*(1.-Distance/Width));
        }
        Batch.Vertex(Point,FVector::ZeroVector,Tint,2.05);
    }
    for(int I=0;I<Mesh.Indices.Num();I+=3){
        const int U=Start+Mesh.Indices[I],J=Start+Mesh.Indices[I+1],K=Start+Mesh.Indices[I+2];
        Batch.Tri.Add(U);Batch.Tri.Add(J);Batch.Tri.Add(K);
        const auto N=(Batch.V[K]-Batch.V[U])^(Batch.V[J]-Batch.V[U]);
        Batch.N[U]+=N;Batch.N[J]+=N;Batch.N[K]+=N;
    }
    for(int I=Start;I<Batch.N.Num();I++)Batch.N[I].Normalize();
    // A tapered, two-sided vane. Shared by fins, outer primaries and tail fans.
    auto Vane=[&](FVector Root,FVector Tip,FVector Width,FColor Tint,FColor Edge){
        const int First=Batch.V.Num();
        auto N=((Tip-Root)^Width).GetSafeNormal();
        if((N|Z)<0)N=-N;
        const auto Mid=FMath::Lerp(Root,Tip,.56);
        Batch.Vertex(Root,N,Tint);Batch.Vertex(Mid+Width,N,Tint);
        Batch.Vertex(Tip,N,Edge);Batch.Vertex(Mid-Width,N,Tint);
        Batch.Vertex(Mid+N*.017,N,Tint);
        for(int I=0;I<4;++I){
            const int J=First+I,K=First+(I+1)%4;
            Batch.Face(First+4,J,K);Batch.Face(First+4,K,J);
        }
    };
    for(int K:{-1,1}){
        const auto Eye=Fly?At(8,9*K,45):Swim?At(12,10*K,56):At(3,10*K,20);
        const double EyeScale=Swim?FMath::Clamp(Rig.Eye,.38,1.35):1.;
        const double Lid=Swim?1.:.12+.88*FMath::SmoothStep(0.,.12,FMath::Abs(FMath::Sin(Time*(.87+.18*Gene)+A.Id+.2)));
        Batch.Bud(Eye,X,Z,FVector(4.6,4.2,4.5*Lid)*S*EyeScale,Art.Gold);
        const auto Pupil=Eye+(Y*K+Z)*S*1.85+X*(S*(.63+.5*Breath));
        Batch.Bud(Pupil,X,Z,FVector(2.9,2.8,3.2*Lid)*S*EyeScale,Art.Ink);
        if(!Distant)Batch.Bud(Pupil+(X+Z+Y*K)*(1.57*S),X,Z,FVector(.9)*S*Lid,FColor::White);
        if(Fly){
            const bool Perched=A.Activity==EActivity::Perch;
            const double Half=.5*Size*FlightLaw.Span(A);
            auto Wing=[&](double Taper){
                const double Fold=Perched?.17:1.;
                const double Glide=A.Returning?.45+.55*FMath::Cos(Time*2.+A.Id):1.;
                const double Lift=Perched?.04:(.44*Beat*Glide+.1)*Taper+.16*Taper*Taper*FMath::Sin(Time*11.+A.Id);
                return At(40,11*K,35)+Half*(Y*(K*Taper*Fold)+Z*Lift-X*((Perched?.58:.23)*Taper*Taper));
            };
            for(int I=0;I<Art.Primaries;I++){
                const double Taper=double(I)/(Art.Primaries-1);
                const auto Root=Wing(Taper*.72);
                const auto Tip=Wing(Taper)-X*(S*(38.+22.*FMath::Sin(Taper*UE_DOUBLE_PI)));
                Vane(Root,Tip,Y*(K*Half*.11)+X*(S*11*Taper),I>7?Art.Ink:Back,I%3==0?Art.Ivory:Accent);
                if(I){
                    const auto Prev=Wing((I-1.)/(Art.Primaries-1)*.72);
                    Batch.Limb(Prev,Root,Z,S*(10.-5.*Taper),S*(9.-5.*Taper),Back,6,Back);
                }
            }
            for(int I=0;I<3;I++)
                Vane(At(77,0,30),At(136-I*5,K*(5+I*10),39),Y*(11*S),Back,Accent);
        }else if(Swim){
            Vane(At(32,6*K,50),At(82,(47+17*Gene)*K*Rig.Fin*(1.+FinBeat),40+FinBeat*45),X*(16*S*Rig.Fin),Back,Accent);
            Vane(At(109,0,51),At(159,19*K,51+K*24*Rig.Fin),X*(10*S),Accent,Art.Ink);
            if(!Distant)for(int J=0;J<3;J++){
                const double U=22.+J*4.;
                Batch.Limb(At(U,K*13,61),At(U+3,K*15,49),X,1.3*S,.3*S,Art.Ink,5,Art.Ink);
            }
        }else{
            for(int I=0;I<Art.Arms;I++){
                FVector Last=At(10+I*3,7*K,16);
                const int Steps=Distant?4:9;
                for(int J=1;J<=Steps;J++){
                    const double T=double(J)/Steps,Curl=FMath::Sin(T*6.+Phase*.53+I*1.3);
                    const double Reach=(38.+FlightLaw.Reach(A)/S)*(1.+.21*Peck-.27*Hiding);
                    const auto Next=At(10+I*3+(I-1.65)*Reach*T*.62+9*T*Curl,
                        K*(7+T*(28+I*4)*(1.-.41*Peck-.24*Hiding)+T*Curl*15),16+T*(11.+11*FMath::Cos(T*5+Phase*.41+I)));
                    Batch.Limb(Last,Next,Z,(5.-4.*T)*S,(4.56-4.*T)*S,T<.55?Back:Accent,Distant?4:6,T<.45?Back:Accent);
                    Last=Next;
                }
                Batch.Bud(Last,X,Z,FVector(1.8)*S,Art.Ivory);
            }
        }
        if(!Distant&&!Fly&&A.Hunter){
            const double Bite=Feeding?.3+1.3*Peck:Sprint?.87:.32+.18*FMath::Sin(Phase);
            const double H=Rise-3.;
            Batch.Limb(At(15,8*K,H),At(-5,4*K,H),Z,S*3.2,S*1.7,Art.Ink,7,Art.Ink);
            Batch.Limb(At(14,7*K,H-1),At(-4,3*K,H-8*Bite),Z,S*3.1,S*2.1,Art.Ivory,7,Art.Ivory);
            for(int J=0;J<5;J++){
                const auto Root=At(11-3.6*J,(10.-1.1*J)*K,H+1.);
                Batch.Spire(Root,(-Z-X*.24+Y*(K*.18)).GetSafeNormal(),S*(3.4+2.*Gene+J*.34+(J%2)*1.8),S*1.55,Art.Ivory,5);
            }
        }
    }

}
}
