#include "DayZero.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

namespace
{
// Camera-relative strips share the radiant vertex channel with the disk.
// Every vertex is depth-tested against the same planet and terrain.
struct FDebrisBatch
{
    TArray<FVector> V,N;
    TArray<FVector2D> UV;
    TArray<FColor> Colors;
    TArray<int32> Faces;
    bool Reuse=false;
    void Add(FVector A,FLinearColor Color,double Glow)
    {
        V.Add(A);N.Add(FVector::UpVector);
        Colors.Add(Color.ToFColor(false));UV.Emplace(4.,Glow);
    }
    void Join()
    {
        if(Reuse)return;
        const int I=V.Num()-4;
        Faces.Append({I,I+1,I+2,I+2,I+1,I+3});
    }
    void Shard(FVector A,FVector B,FVector Wing,FLinearColor Color,double Bright)
    {
        const FVector Mid=A*.72+B*.28;
        Add(A,Color,Bright);Add(Mid+Wing,Color,Bright*.65);
        Add(Mid-Wing,Color,Bright*.84);Add(B,Color,Bright*.09);
        Join();
    }
};

void MakeRing(FDebrisBatch& Batch,const FLunarDebris& R,FVector Pole,FVector Sun,double T,double Days,int Seed)
{
    using namespace Nursery;
    const FVector X=FVector::VectorPlaneProject(R.Site,Pole).GetSafeNormal(UE_SMALL_NUMBER,FVector::RightVector);
    const FVector Y=Pole^X;
    const double Width=FMath::Min(Fields.RingHalfWidth*R.RingRadius,(R.RingRadius-1.)*.9);
    const double Ice=R.Ice/R.Mass;
    const double Spread=FMath::SmoothStep(0.,.94,T);
    const double Start=Fields.ShearTurns*T;
    const auto Amber=FLinearColor(1.f,.52f,.20f),Frost=FLinearColor(.36f,.76f,1.f);
    auto Light=[&](FVector At){
        // The planet's shadow interrupts the bands on the night side.
        const double D=At|Sun;
        return D>0.?1.:.115+.885*FMath::SmoothStep(.86,1.13,At.SizeSquared()-D*D);
    };
    FRandomStream Stream(Seed);
    for(int K=0;K<Fields.RingBands;K++){
        const double U=(K+.5)/Fields.RingBands;
        if((U>.38&&U<.44)||(U>.79&&U<.82)||K%17==0)continue;
        const double Radius=R.RingRadius+Width*(2.*U-1.);
        const double Speed=FMath::Pow(R.RingRadius/Radius,1.5);
        const double Offset=Start*Speed+.02*Stream.FRand()*(1.-Spread);
        const double Span=.012+Spread*.988;
        const double Half=Width/Fields.RingBands*Stream.FRandRange(.51,1.05);
        const double Bright=(.39+.66*Stream.FRand())*(K%11==0?2.1:1.);
        const auto Color=FMath::Lerp(Amber,Frost,float(FMath::Clamp(.45*Ice+.62*U+.18*Stream.FRand(),0.,1.)));
        for(int J=0;J<=Fields.ArcSteps;J++){
            double SN,CS;
            const double Turn=Offset+Span*(double(J)/Fields.ArcSteps-.5);
            FMath::SinCos(&SN,&CS,2.*UE_DOUBLE_PI*Turn);
            const FVector Radial=X*CS+Y*SN;
            const double Edge=FMath::Min(J,Fields.ArcSteps-J)/double(Fields.ArcSteps);
            const double Glow=Light(Radial*Radius)*Bright*(.85+.15*Stream.FRand())*
                FMath::Lerp(FMath::SmoothStep(0.,.24,Edge),1.,Spread);
            Batch.Add(Radial*(Radius-Half),Color,Glow);
            Batch.Add(Radial*(Radius+Half),Color,.81*Glow);
            if(J)Batch.Join();
        }
    }
    for(int I=0;I<Fields.Fragments;I++){
        double SN,CS;
        const double Radius=R.RingRadius+Width*Stream.FRandRange(-1.26,1.26);
        const double Rate=FMath::Pow(R.RingRadius/Radius,1.5);
        const double Turn=(Start+Days)*Rate+Stream.FRandRange(-.5,.5)*(.025+.975*Spread);
        FMath::SinCos(&SN,&CS,2.*UE_DOUBLE_PI*Turn);
        const auto Tangent=Y*CS-X*SN;
        const auto At=(X*CS+Y*SN)*Radius+Pole*Stream.FRandRange(-1.,1.)*(.012+.15*(1.-T));
        const double Size=(.00052+.0038*FMath::Pow(Stream.FRand(),5.))*(1.+6.*(1.-T));
        const auto Color=FMath::Lerp(Amber,Frost,Stream.FRand());
        Batch.Shard(At,At-Tangent*Size*(3.+(1.-T)*17.),Pole*Size,Color,Light(At)*(1.+Stream.FRand()*4.));
    }
}

void MakeBasin(FDebrisBatch& Batch,const FLunarDebris& R,double T,int Seed)
{
    using namespace Nursery;
    const FVector Axis=R.Site;
    const FVector X=FRotationMatrix::MakeFromX(Axis).GetUnitAxis(EAxis::Y),Y=Axis^X;
    const FLinearColor Fire(1.f,.21f,.017f),Gold(1.f,.76f,.23f);
    FRandomStream Stream(Seed);
    // The surface material draws the shock front and cooling rock.
    // Ejecta alone rises above the globe.
    if(T>=1.)return;
    for(int I=0;I<Fields.Fragments;I++){
        const double A=Stream.FRand()*2.*UE_DOUBLE_PI;
        const auto Dir=X*FMath::Cos(A)+Y*FMath::Sin(A);
        const double Age=T*Stream.FRandRange(1.,2.1);
        if(Age>=1.)continue;
        const double Reach=Stream.FRandRange(.12,1.6),Lift=FMath::Pow(Stream.FRand(),3.)*.95+.07;
        const double Size=Stream.FRandRange(.001,.012)*(1.-Age);
        auto Trail=[&](double F){
            return (Axis*FMath::Cos(F*Reach)+Dir*FMath::Sin(F*Reach))*(1.+Lift*4.*F*(1.-F));
        };
        Batch.Shard(Trail(Age),Trail(FMath::Max(0.,Age-.075)),(Axis^Dir)*Size,
            FMath::Lerp(Fire,Gold,Stream.FRand()),(1.-Age)*12.);
    }
}
}

void AGenesis::RenderDebris()
{
    int Host=InSystem?SolarWorlds.IndexOfByPredicate([](const auto& W){return W.Debris.Mass>0.;}):ActiveWorld;
    if(Host<0||SolarWorlds[Host].Debris.Mass<=0.||Inspect>=0||VisitSite||
        (InSystem&&BodyRadii[Host]<.01)){
        if(DebrisMesh)DebrisMesh->SetVisibility(false);
        return;
    }
    const auto& D=SolarWorlds[Host];
    const auto& R=D.Debris;
    const double Phase=Forming?Birth->Sling.Unfold():1.;
    if(R.BasinChord>0.&&Phase>=1.){
        if(DebrisMesh)DebrisMesh->SetVisibility(false);
        return;
    }
    if(!DebrisMesh){
        DebrisMesh=Acquire();DebrisMesh->ClearAllMeshSections();DebrisMesh->SetMaterial(0,Atmosphere);
    }
    FDebrisBatch Batch;
    const auto& Pose=Poses[Host];
    if(R.RingRadius>0.){
        const auto Pole=Pose.Orientation.UnrotateVector(FQuat(FVector::RightVector,
            FMath::DegreesToRadians(D.InclinationDeg)).RotateVector(FVector::UpVector));
        const double Turns=(SystemDays-R.Date)*86400.*FMath::Sqrt(
            Nursery::Fields.GravitySI*Aurum::SkyRules.BulkDensityKgM3/(3.*UE_DOUBLE_PI*FMath::Pow(R.RingRadius,3.)));
        // Ring strips keep their topology as they shear out of the core.
        if(const auto* Mesh=DebrisMesh->GetProcMeshSection(0)){
            const auto Count=Mesh->ProcVertexBuffer.Num();
            Batch.Reuse=true;
            Batch.V.Reserve(Count);Batch.N.Reserve(Count);Batch.Colors.Reserve(Count);Batch.UV.Reserve(Count);
        }
        MakeRing(Batch,R,Pole,Pose.LocalSun,Phase,Turns,D.SeedOffset);
    }else MakeBasin(Batch,R,Phase,D.SeedOffset);
    const FVector Centre=InSystem?BodyCenters[Host]:-EyeMetres*DrawScale;
    const double Size=InSystem?BodyRadii[Host]:Radius()*DrawScale;
    const auto Rotation=InSystem?MapRotation*Pose.Orientation:FQuat::Identity;
    DebrisMesh->SetWorldTransform(FTransform(Rotation,Centre,FVector(Size)));
    DebrisMesh->SetVisibility(true);
    if(Batch.Reuse)DebrisMesh->UpdateMeshSection(0,Batch.V,Batch.N,Batch.UV,Batch.Colors,{});
    else DebrisMesh->CreateMeshSection(0,Batch.V,Batch.Faces,Batch.N,Batch.UV,Batch.Colors,{},false);
}
