#include "DayZero.h"
#include "OrbitMotion.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

Celestial::FMoonRelief::FMoonRelief(uint32 Seed)
{
    FRandomStream Stream(Seed);
    for(auto& B:Basins)B={Stream.VRand(),Stream.FRandRange(.09f,.38f)};
    Tone=FMath::Lerp(FVector(.29,.36,.45),FVector(.58,.39,.24),double(Stream.FRand()));
    Axis=Stream.VRand();
}
double Celestial::FMoonRelief::Height(FVector D,double& Rock,FVector& Normal) const
{
    Rock=.83+.12*FMath::Cos((D|Axis)*23)+.07*FMath::Sin(D.X*54+D.Y*41+D.Z*16);
    double H=1.+.013*(Rock-1.);
    Normal=D;
    for(const auto& B:Basins){
        FVector Delta=D-B.Centre;
        double T=Delta.Size()/B.Radius;
        if(T>=1.3)continue;
        double Inside=FMath::Max(0.,1.-T*T);
        double Rim=FMath::Max(0.,1.-FMath::Abs(1.-T)/.3);
        H+=B.Radius*(.05*Rim-.14*Inside*Inside);
        Rock*=1.-.54*Inside+.37*Rim;
        Normal-=Delta*(.56*Inside/B.Radius);
    }
    return H;
}
namespace
{
struct FSatelliteSurface
{
    TArray<FVector> V,N;
    TArray<FVector2D> UV;
    TArray<FColor> Colors;
    TArray<int32> Tri;

    void Reserve(int32 Count)
    {
        V.Reserve(Count);N.Reserve(Count);
        UV.Init(FVector2D(2,0),Count);Colors.Reserve(Count);
    }
    void Submit(UProceduralMeshComponent* Mesh) const
    {
        if(Tri.Num())Mesh->CreateMeshSection(0,V,Tri,N,UV,Colors,{},false);
        else Mesh->UpdateMeshSection(0,V,N,UV,Colors,{});
    }
};

void MakeMoon(UProceduralMeshComponent* Mesh,int32 Seed)
{
    const Celestial::FMoonRelief Shape(Seed);
    constexpr int32 Cells=16,Stride=Cells+1;
    FSatelliteSurface Surface;
    Surface.Reserve(6*Stride*Stride);
    for(int F=0;F<6;++F)for(int Y=0;Y<=Cells;++Y)for(int X=0;X<=Cells;++X){
        FVector D=AGenesis::CubeDirection(F,2.*X/Cells-1,2.*Y/Cells-1);
        double Rock;FVector Normal;
        const double Height=Shape.Height(D,Rock,Normal);
        int A=Surface.V.Add(D*Height);
        Surface.N.Add(Normal.GetSafeNormal());
        FVector Color=Shape.Tone*Rock;
        Surface.Colors.Add(FLinearColor(Color.X,Color.Y,Color.Z).ToFColor(false));
        if(X<Cells&&Y<Cells)Surface.Tri.Append({A,A+Stride,A+1,A+1,A+Stride,A+Stride+1});
    }
    Surface.Submit(Mesh);
}
}

void AGenesis::PositionSatellites()
{
    const double Remnants=Forming?FMath::SmoothStep(Nursery::Rules.RevealAt,1.,Birth->Cloud.Phase):1.;
    int Slot=0;
    for(int I=0;I<SolarWorlds.Num();I++){
        if(!InSystem&&I!=ActiveWorld)continue;
        auto& Host=SolarWorlds[I];
        for(int J=0;J<Host.Moons.Num();++J,++Slot){
            const auto& Moon=Host.Moons[J];
            if(!MoonMeshes.IsValidIndex(Slot)){
                auto* M=Acquire();
                M->SetMaterial(0,UMaterialInstanceDynamic::Create(Atmosphere,this));
                MakeMoon(M,int32(Aurum::MoonSeed(OriginSeed,Host.SeedOffset,Moon.Name)));
                MoonMeshes.Add(M);
            }
            auto* M=MoonMeshes[Slot].Get();
            const FVector Offset=MoonOffset(I,J);
            FVector Center;
            double Size;
            if(InSystem){
                Center=BodyCenters[I]+Offset;
                Size=BodyRadii[I]*Moon.RadiusRatio*Remnants;
            }else{
                // Retain the physical angular size inside the camera-relative sky shell.
                FVector Delta=Offset-EyeMetres;
                double Scale=DrawScale*FMath::Min(1.,(Altitude+2.35*Radius())/FMath::Max(Delta.Size(),1.));
                Center=Delta*Scale;
                Size=Radius()*Moon.RadiusRatio*Scale;
            }
            M->SetVisibility((InSystem?Center.Size()>Size:Altitude>70000.||J>=2||Gardening||AnnualView)&&Size>0.);
            if(!M->IsVisible())continue;
            const FQuat Rotation=FRotationMatrix::MakeFromXZ(-Offset.GetSafeNormal(),FVector::UpVector).ToQuat();
            M->SetWorldTransform(FTransform(Rotation,Center,FVector(Size)));
            const FVector Sun=InSystem?(SunCenter-Center).GetSafeNormal():Light;
            auto* Mat=CastChecked<UMaterialInstanceDynamic>(M->GetMaterial(0));
            Mat->SetVectorParameterValue(TEXT("Centre"),FLinearColor(Center.X,Center.Y,Center.Z));
            Mat->SetVectorParameterValue(TEXT("Solar"),FLinearColor(Sun.X,Sun.Y,Sun.Z));
            Mat->SetVectorParameterValue(TEXT("Weather"),FLinearColor(1,0,Size));
        }
    }
    RenderDebris();
    if(!InSystem)return;
    if(BeltCount<=0||Zoom>.53||Remnants<=0.){
        if(BeltMesh)BeltMesh->SetVisibility(false);
        return;
    }
    if(!BeltMesh){
        BeltMesh=Acquire();
        BeltMesh->SetWorldTransform(FTransform::Identity);
        BeltMesh->ClearAllMeshSections();
        auto* Mat=UMaterialInstanceDynamic::Create(Atmosphere,this);
        // One material across the belt. Fix its light term and bake the
        // varying direction to the star into each rock's vertex colors.
        Mat->SetVectorParameterValue(TEXT("Centre"),FLinearColor(1.e8f,0,0));
        Mat->SetVectorParameterValue(TEXT("Solar"),FLinearColor(-1,0,0));
        Mat->SetVectorParameterValue(TEXT("Weather"),FLinearColor(1,0,1));
        BeltMesh->SetMaterial(0,Mat);
    }
    BeltMesh->SetVisibility(true);
    FSatelliteSurface Belt;
    Belt.Reserve(BeltCount*6);
    auto* Old=BeltMesh->GetProcMeshSection(0);
    const bool BuildIndices=!Old||Old->ProcVertexBuffer.Num()!=BeltCount*6;
    if(BuildIndices)Belt.Tri.Reserve(BeltCount*24);
    const double Scale=(OrbitPoint(FVector(1,0,0))-SunCenter).Size();
    auto Stream=Aurum::BeltStream(OriginSeed);
    for(int I=0;I<BeltCount;++I){
        const Aurum::FBeltRock Rock(Stream,BeltInnerAU,BeltOuterAU);
        FVector P=OrbitPoint(Rock.PositionAU(SystemDays,StarMassSolar));
        double Size=Remnants*Scale*Rock.Scale*(1.-FMath::SmoothStep(.35,.53,Zoom));
        if(P.X<=Size*2){P=FVector(-100,0,0);Size=0;}
        const FVector Sun=(SunCenter-P).GetSafeNormal();
        FVector Tone=FMath::Lerp(FVector(.25,.31,.39),FVector(.59,.4,.25),Rock.Tone);
        FVector RockAxis=Rock.Axis;
        const auto Basis=FRotationMatrix::MakeFromX(RockAxis);
        FVector Side=Basis.GetUnitAxis(EAxis::Y),Up=Basis.GetUnitAxis(EAxis::Z);
        int Base=Belt.V.Num();
        for(const FVector& D:{RockAxis,Side,-RockAxis,-Side,Up,-Up}){
            Belt.V.Add(P+D*Size*Rock.Radii[Belt.V.Num()-Base]);
            Belt.N.Add(-FVector::ForwardVector);
            FVector Color=Tone*(.29+.7*FMath::Max(0.,D|Sun));
            Belt.Colors.Add(FLinearColor(Color.X,Color.Y,Color.Z).ToFColor(false));
        }
        if(BuildIndices)for(int K=0;K<4;K++){
            int J=Base+K,L=Base+(K+1)%4;
            Belt.Tri.Append({Base+4,L,J,Base+5,J,L});
        }
    }
    Belt.Submit(BeltMesh);
}

void AGenesis::ReleaseSatellites()
{
    for(auto& Mesh:MoonMeshes)if(Mesh)Mesh->DestroyComponent();
    MoonMeshes.Reset();
    if(DebrisMesh){DebrisMesh->DestroyComponent();DebrisMesh=nullptr;}
    if(BeltMesh){BeltMesh->DestroyComponent();BeltMesh=nullptr;}
}
