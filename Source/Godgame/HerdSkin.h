#pragma once
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "StaticMeshAttributes.h"
#include "MeshDescription.h"
#include "AnimalMotion.h"
#include "AnimalFamilies.h"
#include "Migration.h"
#include "SightLine.h"
#include "Mouth.h"
#include "Async/ParallelFor.h"

namespace AnimalSkin
{
// Shared stock shapes, metric scale and screen detail for a walking herd.
struct FHerdArt
{
    int Across=260,ReviewFaces=42000,HerdFaces=3200,FarFaces=560;
    double ReviewM=9,HerdM=26;
    float GrazerMetres=.014f,HunterMetres=.0108f;
    double NeighbourM=4.;
    double MaxFootStep=.16; // fraction of standing height available to the ankle
    double PadBelowNose=.065; // mouth socket below the nose, standing heights
    double NeckReach=.46; // combined shoulder and neck travel in standing heights
    double RollPivot=.18; // ribcage pivot in small mesh units
    float ShoulderShare=.64f; // portion of extension supplied by shifting weight forward
    float EyeForward=.38f,EyeRise=.09f,EyeRadius=.32f;
    // UV codes shared with ClayLight. Avoid the rock vent and cloud masks.
    float SurfaceCode=2.09f,EyeCode=.22f,EarCode=-.06f;
    float EarFlex=.135f,EarLag=.72f,EarReach=1.34f;
    float WoundCentre=.52f,WoundWidth=.132f,ScarWidth=.067f;
    float HeadGain=.42f,ShortBody=.16f,LegGain=.09f;
    float LimpLift=.33f,LimpDip=.065f;
    double FeedingDetailM=5.6,BlinkSeconds=3.9,BlinkHalfSeconds=.115,ChewsPerSecond=1.42;
    FColor Nose={45,29,31},Iris={154,82,30},Lip={63,31,26},Chin={139,90,65};
    int ForageSamples=5;
    float ForageDays=18.f,ScaleThreshold=.79f;
    FColor Iron={183,70,34},Sulfur={231,153,60},Silica={105,156,175};
    FColor Velvet={106,76,48},Wound={128,25,20},Scar={55,41,34};
};
inline constexpr FHerdArt HerdArt{};
// One expression for the articulated herd and the local activity simulation.
// All periodic cues use simulation time or gait so pause and rewind agree.
struct FExpression
{
    double Open,Jaw,Flare,Ear,Look;
    static FExpression Pose(double Seconds,int Id,double Alert,double Effort,bool Eating,bool Resting,bool Down,bool Still){
        const auto& R=HerdArt;
        const double T=Still?0.:Seconds+Id*1.713;
        const double Cycle=FMath::Abs(FMath::Frac(FMath::Abs(T)/R.BlinkSeconds)-.5)*R.BlinkSeconds;
        const double Blink=Still?1.:FMath::SmoothStep(0.,R.BlinkHalfSeconds,Cycle);
        const double Breath=Still?.5:.5+.5*FMath::Sin(6.1*T);
        const double Bite=Eating?.5+.5*FMath::Sin(2.*UE_DOUBLE_PI*R.ChewsPerSecond*T):Effort*(.17+.5*Breath);
        const double Listen=Still?0.:FMath::Sin(3.*T)*FMath::Pow(.5+.5*FMath::Cos(1.67*T),4.);
        if(Down)return {.03,0.,0.,-1.,0.};
        return {FMath::Max(.04,Blink*(Resting?.19:.79+.21*Alert)),Bite,
            (.3+.7*Effort)*Breath,Resting?-.76:Alert-.37*Effort+.57*Listen,
            .32*Listen+.32*Alert};
    }
    template<class T> void Draw(T& Batch,const FVector& X,const FVector& Y,const FVector& Z,
        const FVector& Tip,const FVector& Left,const FVector& Right,double S) const{
        const auto& R=HerdArt;
        auto Form=[&](FVector At,double L,double W,double H,FColor Colour){
            Batch.Bud(At,X,Z,FVector(L,W,H)*S,Colour,2.05);
        };
        const FColor Ink(19,12,20);
        Form(Tip,.064,.079,.053,R.Nose);
        // The hinge stays embedded in the cheek while the tip opens downward.
        const auto Hinge=Tip+S*(.032*Z-.184*X);
        const double Angle=.48+.34*Jaw;
        const auto Along=X*FMath::Cos(Angle)-Z*FMath::Sin(Angle);
        const auto Up=X*FMath::Sin(Angle)+Z*FMath::Cos(Angle);
        Batch.Bud(Hinge+S*(Along*.088+Up*(.011+.014*Jaw)),Along,Up,
            FVector(.119,.062,.018+.022*Jaw)*S,R.Lip,2.05);
        Batch.Bud(Hinge+S*(Along*.085-Up*.008),Along,Up,FVector(.111,.058,.025)*S,R.Chin,2.05);
        for(int K:{-1,1}){
            const auto Side=Y*K;
            Form(Tip+S*(.043*X+.049*Side+.009*Z),.022,.018,.011+.01*Flare,Ink);
            const auto Eye=K<0?Left:Right;
            Form(Eye,.054,.026,.043*Open,Ink);
            Form(Eye+S*(Side*.016+X*(.007+.018*Look)),.037,.016,.034*Open,R.Iris);
            Form(Eye+S*(Side*.023+X*(.009+.018*Look)),.025,.014,.030*Open,Ink);
            Form(Eye+S*(Side*.035+X*(.018+.018*Look)+Z*.014*Open),.010*Open,.008*Open,.011*Open,FColor::White);
            Form(Eye+S*(Z*(.008+.035*Open)-X*.009),.055,.021,.008,R.Lip);
        }
    }
};
// Reconstruct the recent range diet on seek instead of logging meals for
// every distant individual. The same mineral uptake product feeds the biome lab.
inline FVector RangeDiet(const AGenesis& World,const Biosphere::FCrossing& Route){
    FVector Intake=FVector::ZeroVector;
    if(Route.Nodes.Num()<2||Route.Metres.Num()!=Route.Nodes.Num())return Intake;
    for(int I=0;I<HerdArt.ForageSamples;I++){
        const double Date=World.SystemDays-HerdArt.ForageDays*I/(HerdArt.ForageSamples-1);
        const auto& Site=World.Sample(Route.At(Route.Length()*Route.Progress(World,Date)),false).Habitat();
        if(Site.Food)Intake+=Site.Mineral.Tissue.Minerals()*Site.Food->Tissue.Minerals();
    }
    return Intake/HerdArt.ForageSamples;
}
struct FHide
{
    FColor Tint;
    float Pattern,Insulation;
};
inline FHide Express(const Biosphere::FTraveller& A,const Biosphere::FCrossing& Route,
                     const Biosphere::FRecruit* Kid,const FVector& Diet,FColor Pigment,float Young,float Insulation){
    const auto& R=HerdArt;
    // Stable cosmetic variation keyed to the actual pedigree. Never advance
    // the movement or recruitment random streams when drawing another LOD.
    auto Mark=[&](int Id){return FRandomStream(int32(Route.Key^uint32(Id)*0x85ebca6bu)).FRand();};
    const float Seed=Mark(A.Id);
    const float Family=Kid?.43f*(Mark(Kid->Parent)+Mark(Kid->Mate))+.14f*Seed:Seed;
    const float Phase=FMath::Clamp(.76f*Family+.24f*A.Thrift,0.f,1.f);
    const float Uptake=(A.Wolf?.24f:.58f)*(.72f+.28f*A.Thrift);
    auto Colour=FLinearColor::FromSRGBColor(Pigment);
    Colour=FMath::Lerp(Colour,FLinearColor(R.Iron),float(Diet.X)*Uptake);
    Colour=FMath::Lerp(Colour,FLinearColor(R.Sulfur),float(Diet.Y)*Uptake);
    Colour=FMath::Lerp(Colour,FLinearColor(R.Silica),float(Diet.Z)*Uptake);
    Colour*=.65f+.62f*Family;
    Colour.A=1;
    // Silica-rich forage favours plated hides. Calves keep pale spots.
    const bool Scutes=.58*Family+.24*A.Thrift+.55*Diet.Z>R.ScaleThreshold;
    if(Insulation>=0)Colour=FMath::Lerp(Colour,FLinearColor(.83f,.86f,.90f),.62f*FMath::SmoothStep(.42f,.90f,Insulation));
    return {Colour.ToFColorSRGB(),(Scutes?-1.f:1.f)*(1.f+Phase*(1.f-.82f*Young)),Insulation};
}
// Small residents carry distance modulo 2 pi. Integral frequencies keep
// the cycle continuous over a wrap. A walk alternates sides, a bound pairs
// the front feet and loads the haunches before the airborne phase.
struct FSmallPose
{
    double Front=0,Rear=0,Rise=0;
    bool Bound=false;
    static FSmallPose Sample(Biosphere::EActivity Act,double Metres,bool Down){
        using Biosphere::EActivity;
        if(Down||Act==EActivity::Rest||Act==EActivity::Watch||Act==EActivity::Feed)return {};
        const bool Fast=Act==EActivity::Hunt||Act==EActivity::Flee||Act==EActivity::Burst;
        const double Phase=Metres*(Fast?Motion.BoundRadPerM:Motion.StepRadPerM);
        const double Swing=FMath::Sin(Phase);
        return {Swing,-Swing,Fast?FMath::Square(FMath::Max(0.,Swing)):FMath::Abs(Swing)*Motion.WalkRise,Fast};
    }
};
// Signed distance drives the two travel cycles. A stationary subject has
// four planted feet even when it stopped in the middle of a swing.
struct FHerdPose
{
    static constexpr int Samples=16,Stand=Samples*2,Bed=Stand+1,Count=Bed+1;
    int First=Stand,Next=Stand;
    float Mix=0,Swing=0,Settle=0,Breath=0;
    bool Resting=false;
    int Nearest() const{return Mix>.5f?Next:First;}
    static FHerdPose Sample(const Biosphere::FTraveller& A,const Biosphere::FSubject* Actor,
        const Biosphere::FTrailMove* Path,double Seconds,double LimbM,bool Eating,bool Still){
        using namespace Biosphere;
        FHerdPose P;
        double Speed=A.Fleeing?SightLaw.FlightMps:NurseryLaw.Walk;
        double Metres=A.Stride*(A.Wolf?WolfStrideM:GrazerStrideM)*A.Scale/(2.*UE_DOUBLE_PI);
        if(Actor){
            Speed=Actor->Speed;
            Metres=Actor->Stride/UE_DOUBLE_PI;
            P.Resting=Actor->Act==EAct::Rest&&!Actor->Trauma.Disabled();
            P.Settle=P.Resting?float(Actor->Down):0.f;
        }else if(Path){
            const auto Pace=Path->Pace(Seconds);
            if(!Pace.IsNearlyZero())Speed=Pace.Size();
            else if(Eating||Seconds<Path->Until||Seconds<=RecoveryS+TrailEndS)Speed=0;
            const double RestStart=FMath::Max(Path->Until,TrailEndS);
            P.Resting=!Eating&&Path->Until>0&&Seconds>=RestStart&&Path->TravelMps>0&&
                Seconds<Path->DepartS&&Pace.IsNearlyZero();
            if(P.Resting)P.Settle=float(FMath::SmoothStep(0.,NurseryLaw.FirstSteps,
                FMath::Min(Seconds-RestStart,Path->DepartS-Seconds)));
        }
        if(P.Resting){
            P.Next=Bed;P.Mix=P.Settle;
            if(!Still)P.Breath=P.Settle*Motion.BreathRise*float(FMath::Sin(2.*UE_DOUBLE_PI*Motion.BreathHz*Seconds+A.Id));
        }else if(Speed>UE_SMALL_NUMBER){
            const bool Sprint=Speed>NurseryLaw.Walk+UE_SMALL_NUMBER;
            const auto& G=Sprint?Motion.Run:Motion.Walk;
            const double Cycle=Metres/(LimbM*G.Stride);
            const double Frame=(Cycle-FMath::FloorToDouble(Cycle))*Samples;
            const int Offset=Sprint?Samples:0;
            P.First=Offset+int(Frame)%Samples;
            P.Next=Offset+(int(Frame)+1)%Samples;
            P.Mix=float(FMath::Frac(Frame));
            P.Swing=float(FMath::Cos(2.*UE_DOUBLE_PI*Frame/Samples));
        }
        return P;
    }
};
struct FWalkSkin
{
    static constexpr int Samples=FHerdPose::Samples;
    TArray<FVertex> Frames[FHerdPose::Count];
    TArray<int> Tri;
    struct FMark {int Part;float Along,Weight;float Mask=0,Line=0;V Bind{};};
    TArray<FMark> Marks;
    int EyePoint[2]={0,0},NosePoint=0;
    float Pivot=0,Height=0;
    V Proportion(V P,float Young) const{
        const auto& R=HerdArt;
        P.X-=Pivot;
        if(Young>0){
            const float Head=Young*FMath::SmoothStep(.90f,1.34f,P.Z/Height);
            P.X*=1-R.ShortBody*Young;
            P.Y*=1+Head*R.HeadGain;
            P.Z*=1+Young*R.LegGain;
            P.X+=(P.X+Height*.62f)*Head*R.HeadGain;
        }
        return P;
    }
    UStaticMesh* Upload(int Frame,UMaterialInterface* Material,bool Calf) const{
        FMeshDescription D;
        FStaticMeshAttributes Attr(D);
        Attr.Register();
        auto Points=Attr.GetVertexPositions();
        auto Normals=Attr.GetVertexInstanceNormals();
        auto Tangents=Attr.GetVertexInstanceTangents();
        auto Signs=Attr.GetVertexInstanceBinormalSigns();
        auto Colours=Attr.GetVertexInstanceColors();
        auto UV=Attr.GetVertexInstanceUVs();
        UV.SetNumChannels(3);
        const auto Group=D.CreatePolygonGroup();
        const auto& Pose=Frames[Frame];
        D.ReserveNewVertices(Pose.Num());D.ReserveNewVertexInstances(Pose.Num());
        D.ReserveNewTriangles(Tri.Num()/3);
        for(int I=0;I<Pose.Num();I++){
            auto Id=D.CreateVertex();
            auto Corner=D.CreateVertexInstance(Id);
            auto P=Proportion(Pose[I].Point,Calf?1.f:0.f);
            auto N=Pose[I].Normal;
            P.X=-P.X;N.X=-N.X;
            Points[Id]=P;
            Normals[Corner]=N;
            Tangents[Corner]=(N^(FMath::Abs(N.Z)<.96f?V::UpVector:V::RightVector)).GetSafeNormal();
            Signs[Corner]=1.f;
            const auto Tint=Marks[I].Bind.Z>1.61f?HerdArt.Velvet:FColor::White;
            Colours[Corner]=FVector4f(FLinearColor::FromSRGBColor(Tint));
            UV.Set(Corner,0,FVector2f(HerdArt.SurfaceCode,Marks[I].Mask));
            UV.Set(Corner,1,FVector2f(Marks[I].Bind.X,Marks[I].Bind.Z));
            UV.Set(Corner,2,FVector2f(Marks[I].Bind.Y,0.f));
        }
        for(int J=0;J<Tri.Num();J+=3){
            FVertexInstanceID Corners[]={FVertexInstanceID(Tri[J]),FVertexInstanceID(Tri[J+1]),FVertexInstanceID(Tri[J+2])};
            D.CreateTriangle(Group,Corners);
        }
        auto* Asset=NewObject<UStaticMesh>(GetTransientPackage(),NAME_None,RF_Transient);
        Asset->GetStaticMaterials().Add(FStaticMaterial(Material));
        UStaticMesh::FBuildMeshDescriptionsParams Settings;
        Settings.bFastBuild=true;
        Settings.bMarkPackageDirty=false;
        Settings.bCommitMeshDescription=false;
        if(!Asset->BuildFromMeshDescriptions({&D},Settings))return nullptr;
        return Asset;
    }
    void Bake(FMesh&& Mesh){
        FRig Rig;
        Rig.Bind(MoveTemp(Mesh));
        Height=Rig.Height;
        Pivot=(Rig.Surface.Bones[1].At.X+Rig.Surface.Bones[3].At.X)*.5f;
        for(int I=0;I<Samples;I++){
            Rig.Pose(Motion.Walk,float(I)/Samples,Frames[I]);
            Rig.Pose(Motion.Run,float(I)/Samples,Frames[Samples+I]);
        }
        Rig.Pose(Motion.Stand,0,Frames[FHerdPose::Stand]);
        Rig.Pose(Motion.Bed,0,Frames[FHerdPose::Bed]);
        Tri=MoveTemp(Rig.Surface.Indices);
        const auto& Art=HerdArt;
        // Derive ear weights from paired bone chains while the rig is resident.
        // Apply the same trailing motion to all pose banks once, including shadows.
        TArray<int,TInlineAllocator<12>> Ears;
        for(int B=0;B<Rig.Surface.Bones.Num();B++)
            if(Rig.Surface.Bones[B].Region==ERegion::Ear)Ears.Add(B);
        float Flick[2][Samples];
        for(int Side=0;Side<2;Side++)for(int Frame=0;Frame<Samples;Frame++){
            const float Phase=2.f*UE_PI*Frame/Samples+Side*Art.EarLag;
            Flick[Side][Frame]=FMath::Sin(Phase)+.24f*FMath::Sin(Phase*2.f);
        }
        float BestEye[2]={-1,-1},Front=FLT_MAX;
        for(const auto& Binding:Rig.Bindings){
            FMark Mark{0,0,0};
            for(const auto& W:Binding.Influences)if(W.Weight>Mark.Weight){
                const auto& L=Rig.Legs[W.Limb];
                for(int J=0;J<UE_ARRAY_COUNT(Biosphere::Organs);J++){
                    const auto& O=Biosphere::Organs[J];
                    if(O.Fore==(L.Front>0?1:-1)&&O.Side==(L.Side>0?-1:1))Mark={J,W.Along,W.Weight};
                }
            }
            const auto Rest=Rig.Surface.Points[Marks.Num()];
            const auto& Skull=Rig.Surface.Bones[5];
            const auto Local=(Rest-Skull.At)/Skull.Radius;
            // Anchor the wound to the bind pose so the mark cannot slide to the
            // hoof as the leg swings. Slope is measured across the limb radius.
            Mark.Line=Mark.Along-Art.WoundCentre+.42f*Rest.Y/Height;
            const float EyeDist=FMath::Square(Local.X+Art.EyeForward)+FMath::Square((Local.Z-Art.EyeRise)*1.19f);
            if(FMath::Abs(Local.Y)>.41f)
                Mark.Mask=Art.EyeCode*FMath::Max(0.f,1.f-EyeDist/FMath::Square(Art.EyeRadius));
            const int Flank=int(Rest.Y>0);
            if(Mark.Mask>BestEye[Flank]){BestEye[Flank]=Mark.Mask;EyePoint[Flank]=Marks.Num();}
            if(Rest.X<Front&&Local.Z<.26f&&Local.Z>-2.f&&FMath::Abs(Local.Y)<.32f){
                NosePoint=Marks.Num();Front=Rest.X;
            }
            float Ear=0;
            for(int B:Ears){
                const auto& End=Rig.Surface.Bones[B];
                const auto& Start=Rig.Surface.Bones[End.Parent];
                if(Start.Region!=ERegion::Ear)continue;
                const V Axis=End.At-Start.At;
                const float U=FMath::Clamp(((Rest-Start.At)|Axis)/FMath::Max(UE_SMALL_NUMBER,Axis.SizeSquared()),0.f,1.f);
                const float Width=FMath::Lerp(Start.Radius,End.Radius,U)*Art.EarReach;
                const float Distance=(Rest-Start.At-Axis*U).Size();
                Ear=FMath::Max(Ear,1.f-FMath::SmoothStep(Width*.66f,Width+Skull.Radius*.22f,Distance));
            }
            if(Ear>0){
                const float Tip=Ear*FMath::SmoothStep(.4f,1.44f,Local.Z);
                Mark.Mask=Art.EarCode*Tip;
                for(int Frame=0;Frame<2*Samples;Frame++){
                    auto& Point=Frames[Frame][Marks.Num()].Point;
                    const float Bend=Skull.Radius*Art.EarFlex*Tip*Tip*Flick[int(Rest.Y>0)][Frame%Samples];
                    Point.X+=Bend;
                    Point.Z-=Bend*.48f;
                }
            }
            Mark.Bind=V(Pivot-Rest.X,Rest.Y,Rest.Z)/Height;
            Marks.Add(Mark);
        }
    }
};
struct FWalkModel
{
    FWalkSkin Review,Herd,Far;
    bool Make(const FFamily& Family,const FSpecimen& A,FString& Error){
        FMesh Source,Close,Mid,Low;
        const auto& R=HerdArt;
        if(!Build(Family,A,{R.Across},Source,Error)||!Reduce(Source,R.ReviewFaces,Close,Error)||
            !Reduce(Close,R.HerdFaces,Mid,Error)||!Reduce(Mid,R.FarFaces,Low,Error))return false;
        Review.Bake(MoveTemp(Close));Herd.Bake(MoveTemp(Mid));Far.Bake(MoveTemp(Low));
        return true;
    }
};
struct FHerdSkins
{
    enum {Hunter,Grazer,Crowned,Count};
    FWalkModel Models[Count];
    bool Ready=true;
    FHerdSkins(){
        const double Begin=FPlatformTime::Seconds();
        auto Animals=Specimens();
        const auto Families=BodyFamilies();
        Animals[Crowned]=Animals[Grazer];
        Animals[Grazer].Build.Crown=0;
        bool Built[Count]{};
        ParallelFor(Count,[&](int I){
            FString Error;
            Built[I]=Models[I].Make(Families[Animals[I].Family],Animals[I],Error);
            if(!Built[I])UE_LOG(LogTemp,Error,TEXT("Herd skin %s %s"),Animals[I].Name,*Error);
        });
        for(bool B:Built)Ready&=B;
        UE_LOG(LogTemp,Display,TEXT("Herd clay preparation %.2f ms"),1000*(FPlatformTime::Seconds()-Begin));
    }
    UStaticMesh* FrameAsset(AGenesis& World,int Shape,bool Far,int Frame) const{
        const int Key=(Shape*2+int(Far))*FHerdPose::Count+Frame;
        if(World.WalkFrames.IsEmpty())World.WalkFrames.SetNum((Count+1)*2*FHerdPose::Count);
        auto& Asset=World.WalkFrames[Key];
        if(!Asset){
            const auto& Model=Models[Shape==Count?int(Grazer):Shape];
            Asset=(Far?Model.Far:Model.Herd).Upload(Frame,World.Air,Shape==Count);
        }
        return Asset.Get();
    }
    void Warm(AGenesis& World) const{
        if(!Ready)return;
        // Far poses first. Spread uploads over the descent instead of
        // creating every walker resource in the first frame of visibility.
        int Remaining=2;
        for(int Far=1;Far>=0&&Remaining;--Far)for(int Shape=0;Shape<=Count&&Remaining;Shape++){
            for(int Frame=0;Frame<FWalkSkin::Samples&&Remaining;Frame++){
                const int Key=(Shape*2+Far)*FHerdPose::Count+Frame;
                if(World.WalkFrames.IsValidIndex(Key)&&World.WalkFrames[Key])continue;
                FrameAsset(World,Shape,Far!=0,Frame);
                --Remaining;
            }
        }
    }
    template<typename T>
    bool Draw(AGenesis& World,bool Selected,T& Batch,const Biosphere::FTraveller& A,const Biosphere::FVitalBody& Body,const Biosphere::FSubject* Actor,
        FVector Base,FVector X,FVector Y,FVector Z,double View,float Young,const FHide& Hide,int& ReviewCount,double HandlingS,const Biosphere::FTrailMove* Path,double TrailSeconds,FVector* Jaw=nullptr,const FVector* Pin=nullptr) const{
        if(!Ready)return false;
        const auto& R=HerdArt;
        const bool Rack=!A.Wolf&&Young==0&&(Actor?Actor->Crown>0:A.Crowned);
        const int ModelId=A.Wolf?Hunter:Rack?Crowned:Grazer;
        const auto& Model=Models[ModelId];
        const double NearLimit=Actor&&Actor->Head>.5?R.FeedingDetailM:R.NeighbourM;
        const bool Distant=View>=R.ReviewM||(!Selected&&View>NearLimit)||
            (Actor&&Actor->Act==Biosphere::EAct::Creep);
        const auto& Mesh=!Distant?Model.Review:View<R.HerdM?Model.Herd:Model.Far;
        ReviewCount+=int(!Distant);
        const double Unit=(A.Wolf?R.HunterMetres:R.GrazerMetres)*A.Scale;
        const double Seconds=Actor?World.DayWatch->Seconds:TrailSeconds;
        const auto Pose=FHerdPose::Sample(A,Actor,Path,Seconds,Unit*Mesh.Height,HandlingS>=0,World.ReducedMotion);
        const float Mix=Pose.Mix;
        const float Fold=Actor&&!Pose.Resting?float(FMath::Max(Actor->Down,Actor->Act==Biosphere::EAct::Creep?.38:0.)):0.f;
        float Browse=Actor?float(FMath::Clamp(Actor->Head,0.,1.)):0.f;
        if(HandlingS>=0)Browse=float(FMath::Clamp(HandlingS*Biosphere::NurseryLaw.HeadRate,0.,1.));
        if(!A.Wolf&&World.Migration&&World.Migration->Winter&&World.Migration->Winter->River){
            const auto& Visit=*World.Migration->Winter->River;
            const double Sip=Visit.Group[A.Id].Sipping/Biosphere::Banks.SipS;
            Browse=float(FMath::SmoothStep(0.,.28,Sip)*(1.-FMath::SmoothStep(.78,1.,Sip)));
        }
        if(Pose.Resting)Browse=Pose.Settle*Motion.HeadRest;
        const float Angle=Browse*(A.Wolf?.82f:1.12f);
        const float Cos=FMath::Cos(Angle),Sin=FMath::Sin(Angle);
        V Reach=V::ZeroVector;
        auto Posture=[&](V& P,V& N,const FWalkSkin::FMark& M,float Height){
            if(Pose.Resting)P.Z+=Height*Pose.Breath*FMath::SmoothStep(.4f,.96f,M.Bind.Z);
            if(Browse>0.f){
                // Keep the rack and muzzle rigid with the skull. The neck
                // flexes from the shoulder, clear of the planted forelegs.
                const float Weight=FMath::Max(FMath::SmoothStep(1.12f,1.32f,M.Bind.Z),
                    FMath::SmoothStep(.27f,.61f,M.Bind.X)*FMath::SmoothStep(.60f,.96f,M.Bind.Z));
                const V Joint(-.29f*Height,0,.96f*Height);
                const auto Rotate=[&](V Q){return V(Q.X*Cos-Q.Z*Sin,Q.Y,Q.X*Sin+Q.Z*Cos);};
                P=FMath::Lerp(P,Joint+Rotate(P-Joint)-V(0,0,(A.Wolf?.20f:.34f)*Height*Browse),Weight);
                if(Pin){
                    const float Brace=FMath::SmoothStep(-.65f,.32f,M.Bind.X)*FMath::SmoothStep(.02f,.67f,M.Bind.Z);
                    P+=Reach*Height*FMath::Lerp(Weight,Brace,R.ShoulderShare);
                }
                N=FMath::Lerp(N,Rotate(N),Weight).GetSafeNormal();
            }
            P.Z*=1.f-.67f*Fold;
        };
        if(Pin&&Browse>0&&!Distant){
            // Solve the last few centimetres at the neck. A pin brings
            // the jaws to the quarry, a carry brings the quarry to the jaws.
            const int J=Mesh.NosePoint;
            auto Tip=Mesh.Proportion(FMath::Lerp(Mesh.Frames[Pose.First][J].Point,Mesh.Frames[Pose.Next][J].Point,Mix),Young);
            V Normal{};
            Posture(Tip,Normal,Mesh.Marks[J],Mesh.Height);
            const auto Delta=(*Pin-Base)/Unit;
            const V Goal(-(Delta|X),0,Delta|Z);
            Reach=((Goal-Tip)/Mesh.Height).GetClampedToMaxSize(R.NeckReach)*Browse;
        }
        const auto& Low=Model.Far;
        const int Frame=Pose.Nearest();
        if(View<World.ShadowSpanM){
            const int Begin=World.HerdDepth.Num();
            for(int J=0;J<Low.Frames[Frame].Num();J++){
                const auto& Point=Low.Frames[Frame][J];
                const auto Position=Pose.Resting?FMath::Lerp(Low.Frames[Pose.First][J].Point,Low.Frames[Pose.Next][J].Point,Mix):Point.Point;
                auto P=Low.Proportion(Position,Young);
                if(Actor||Browse>0){V N=Point.Normal;Posture(P,N,Low.Marks[J],Low.Height);}
                World.HerdDepth.Add(V(Base+Unit*(-X*P.X+Y*P.Y+Z*P.Z)));
            }
            for(int Index:Low.Tri)World.HerdFaces.Add(Begin+Index);
        }
        if(!Actor&&!Pose.Resting&&Distant&&!Body.Marked&&(Young==0||Young==1)&&FApp::CanEverRender()){
            auto* Asset=FrameAsset(World,Young==1?int(Count):ModelId,View>=R.HerdM,Frame);
            if(Asset){
                if(World.WalkerCount==World.Walkers.Num()){
                    auto* Walker=NewObject<UStaticMeshComponent>(&World);
                    Walker->SetCanEverAffectNavigation(false);
                    Walker->SetCastShadow(false);
                    Walker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                    Walker->SetMobility(EComponentMobility::Movable);
                    Walker->RegisterComponent();
                    World.Walkers.Add(Walker);
                }
                auto* Walker=World.Walkers[World.WalkerCount++].Get();
                Walker->SetStaticMesh(Asset);
                const auto RGB=FLinearColor::FromSRGBColor(Hide.Tint);
                Walker->SetCustomPrimitiveDataVector4f(0,FVector4f(RGB.R,RGB.G,RGB.B,Hide.Pattern));
                Walker->SetWorldTransform(FTransform(FRotationMatrix::MakeFromXZ(X,Z).ToQuat(),
                    (A.Position-World.EyeMetres)*World.DrawScale,FVector(Unit*World.DrawScale)));
                Walker->SetVisibility(true);
                World.HerdTriangles+=Mesh.Tri.Num()/3;
                return true;
            }
        }
        const auto& V0=Mesh.Frames[Pose.First];
        const auto& V1=Mesh.Frames[Pose.Next];
        const int First=Batch.V.Num();
        Batch.CoatUV.SetNumZeroed(First);
        Batch.HideUV.SetNumZeroed(First);
        const float Swing=Pose.Swing;
        // Sample the actual posed feet, including the lift of an injured limb.
        V Feet[4]{};
        const bool NearFeet=Selected&&!Distant;
        using Biosphere::EAct;
        const bool Down=Actor&&(Actor->Trauma.State()>=Biosphere::EAwareness::Unconscious||Actor->Act==EAct::Dead);
        const bool Eating=HandlingS>=0||(Actor&&((Actor->Act==EAct::Graze&&Actor->Speed==0&&Actor->Head>.5)||Actor->Act==EAct::Nurse||Actor->Act==EAct::Feed));
        const double Alarm=Actor?FMath::Clamp(FMath::Max(Actor->Alarm,Actor->Opponent>=0?1.:0.),0.,1.):A.Warning!=Biosphere::EWarning::None?1.:1.-Body.Walk;
        const double Effort=Actor?FMath::Min(1.,Actor->Speed*.4):A.Fleeing?1.:.26+.74*(1.-Body.Walk);
        auto Expression=FExpression::Pose(Actor||Path?Seconds:HandlingS>=0?HandlingS:A.Stride/(2.*UE_DOUBLE_PI),A.Id,
            Alarm,Effort,Eating,Pose.Resting,Down||Body.Expired,World.ReducedMotion);
        if(Actor&&!Down&&Actor->Opponent>=0&&!World.ReducedMotion)
            Expression.Jaw=FMath::Max(Expression.Jaw,FMath::Clamp(Actor->Windup/Actor->Attack().Windup,0.,1.));
        const float Dip=Mesh.Height*R.LimpDip*(1.f-Body.Walk)*(1.f+Swing);
        for(int J=0;J<V0.Num();J++){
            auto P=FMath::Lerp(V0[J].Point,V1[J].Point,Mix);
            auto N=FMath::Lerp(V0[J].Normal,V1[J].Normal,Mix);
            const auto& M=Mesh.Marks[J];
            FColor Tint=Rack&&M.Bind.Z>1.61f?R.Velvet:Hide.Tint;
            P=Mesh.Proportion(P,Young);
            if(Body.Marked){
                P.Z-=Dip*(1.f-M.Along*M.Weight);
                if(M.Part){
                    const auto& Part=Body.Parts[M.Part];
                    if(Part.Missing)P.Z=FMath::Lerp(P.Z,FMath::Max(P.Z,Mesh.Height*.56f),M.Weight);
                    const float Lift=M.Weight*Part.Injury*Mesh.Height*R.LimpLift*(.65f+.35f*Swing);
                    P.Z+=M.Along*Lift;
                    P.X+=Lift*M.Along*(1.f-M.Along)*Biosphere::Organs[M.Part].Fore;
                    if(World.BloodView!=Biosphere::EBloodView::Off&&M.Weight>.28f){
                        if(Actor&&!Actor->Trauma.Wounds.IsEmpty()){
                            for(const auto& W:Actor->Trauma.Wounds)if(W.Part==M.Part){
                                const float Line=M.Line+.015f*FMath::Sin(M.Bind.X*100.f);
                                const float Edge=W.Type==Biosphere::EImpact::Claw?FMath::Abs(FMath::Abs(Line)-.06f):FMath::Abs(Line);
                                const float Width=(W.Age>=Biosphere::Fluid.ScarS?R.ScarWidth:W.Size)*
                                    (World.BloodView==Biosphere::EBloodView::Full?1.f:.6f);
                                if(Edge<Width){
                                    Tint=W.Tint(0);
                                    P-=N*(.028f*Mesh.Height*W.Depth*(1.f-Edge/Width));
                                }else if(W.Type!=Biosphere::EImpact::Blunt&&W.Age<Biosphere::Fluid.ScabS&&Line>0&&Line<Width*1.65f)
                                    Tint=FColor(98,48,37);
                            }
                        }else if(Part.Scar&&FMath::Abs(M.Line)<(Part.Injury>0?R.WoundWidth:R.ScarWidth))
                            Tint=Part.Injury>0?R.Wound:R.Scar;
                    }
                }
            }
            if(Actor&&Actor->Trauma.Recoil>0){
                const auto& T=Actor->Trauma;
                const double Pull=FMath::Sin(T.Recoil*UE_DOUBLE_PI/Biosphere::Fluid.FlinchS)*Mesh.Height;
                P.Z-=float(.065*Pull);P.X+=float(.16*Pull*(Actor->Facing|T.Kick));
            }
            if(Actor||Browse>0)Posture(P,N,M,Mesh.Height);
            if(Hide.Insulation>0){
                const float Ruff=FMath::SmoothStep(.42f,.93f,M.Bind.Z)*(1.f-FMath::SmoothStep(1.14f,1.44f,M.Bind.Z));
                P+=N*float(Biosphere::WinterLaw.CoatPuff*.29*Mesh.Height*Ruff*Hide.Insulation);
            }
            if(!Distant&&M.Mask<0.f){
                const double Flex=M.Mask/R.EarCode*Expression.Ear*Mesh.Height;
                P.X-=Flex*.065;
                P.Z+=Flex*.045;
            }
            if(NearFeet&&M.Part&&M.Weight>.28f){
                const auto& Leg=Biosphere::Organs[M.Part];
                V& Tip=Feet[2*int(Leg.Fore>0)+int(Leg.Side>0)];
                if(Tip.IsZero()||P.Z<Tip.Z)Tip=P;
            }
            Batch.Vertex(Base+Unit*(-X*P.X+Y*P.Y+Z*P.Z),-X*N.X+Y*N.Y+Z*N.Z,Tint,R.SurfaceCode,!Distant&&M.Mask>0?0.:M.Mask);
            Batch.CoatUV.Emplace(M.Bind.X,M.Bind.Z);
            Batch.HideUV.Emplace(M.Bind.Y,Tint==Hide.Tint?Hide.Pattern:0.f);
        }
        // Four height probes for the inspected rig only. Keep the gait's
        // own vertical clearance so a swinging paw can still leave the ground.
        if(NearFeet&&!Down&&!Pose.Resting&&(!Actor||Actor->Act!=EAct::Held)){
            double Rise[4]{};
            bool Adjust=false;
            for(int K=0;K<4;K++){
                auto& Paw=Feet[K];
                if(Paw.IsZero())continue;
                const FVector D=(A.Position+Unit*(-X*Paw.X+Y*Paw.Y)).GetSafeNormal();
                const double Ground=(D|Z)*(World.Radius()+World.Sample(D,false).Height)-A.Position.Size();
                const double Limit=R.MaxFootStep*Mesh.Height;
                Rise[K]=FMath::Clamp(Ground/Unit,-Limit,Limit);
                Paw.Z+=Rise[K];
                Adjust|=FMath::Abs(Rise[K])>UE_SMALL_NUMBER;
            }
            if(Adjust)for(int J=0;J<Mesh.Marks.Num();J++){
                const auto& M=Mesh.Marks[J];
                if(!M.Part)continue;
                const auto& Leg=Biosphere::Organs[M.Part];
                const int K=2*int(Leg.Fore>0)+int(Leg.Side>0);
                Batch.V[First+J]+=Z*(Unit*Rise[K]*M.Weight*FMath::SmoothStep(0.f,1.f,M.Along));
            }
        }
        if(NearFeet&&World.Air){
            static const FName Pins[]={TEXT("FootA"),TEXT("FootB"),TEXT("FootC"),TEXT("FootD")};
            for(int K=0;K<4;K++){
                const auto& P=Feet[K];
                const auto Offset=A.Position-World.EyeMetres+Unit*(-X*P.X+Y*P.Y+Z*P.Z);
                World.Air->SetVectorParameterValue(Pins[K],P.IsZero()?FLinearColor::Black:FLinearColor(Offset.X,Offset.Y,Offset.Z));
            }
        }
        for(int Index:Mesh.Tri)Batch.Tri.Add(First+Index);
        if(!Distant){
            const double S=Unit*Mesh.Height*(1.+Young*.23);
            FVector Tip=Batch.V[First+Mesh.NosePoint];
            const FVector Left=Batch.V[First+Mesh.EyePoint[0]],Right=Batch.V[First+Mesh.EyePoint[1]];
            Tip-=Y*((Tip-(Left+Right)*.5)|Y);
            if(Jaw)*Jaw=Tip-(X*Sin+Z*Cos)*(S*R.PadBelowNose);
            Expression.Draw(Batch,X*Cos-Z*Sin,Y,X*Sin+Z*Cos,Tip,Left,Right,S);
        }
        return true;
    }
};
inline const FHerdSkins& HerdSkins(){
    static const FHerdSkins Cache;
    return Cache;
}
}
