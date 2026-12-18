#include "Genesis.h"
#include "Async/ParallelFor.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

namespace
{
// All atlas globes share the same directions, seam coordinates and winding.
struct FAtlasTopology
{
    TArray<FVector> Directions;
    TArray<int32> Triangles;

    explicit FAtlasTopology(int32 N,int32 FirstFace=0,int32 Faces=6,int32 Start=0,int32 End=-1)
    {
        if(End<0)End=N;
        const int32 Stride=N+1;
        Directions.Reserve(Faces*Stride*(End-Start+1));
        Triangles.Reserve(Faces*N*(End-Start)*6);
        for(int32 Face=FirstFace;Face<FirstFace+Faces;++Face)
        for(int32 Y=Start;Y<=End;++Y)
        for(int32 X=0;X<=N;++X){
            int32 A=Directions.Add(AGenesis::CubeDirection(Face,2.*X/N-1,2.*Y/N-1));
            if(X<N&&Y<End)Triangles.Append({A,A+Stride,A+1,A+1,A+Stride,A+Stride+1});
        }
    }
};

void PaintGlobe(const AGenesis& P,UProceduralMeshComponent* Mesh,const FAtlasTopology& Topology,bool Repaint)
{
    TArray<FVector> Vertices;
    TArray<FVector2D> UV;
    TArray<FColor> Colors;
    const int32 Count=Topology.Directions.Num();
    Vertices.SetNumUninitialized(Count);UV.SetNumUninitialized(Count);Colors.SetNumUninitialized(Count);
    ParallelFor((Count+255)/256,[&](int Batch){
        for(int I=Batch*256;I<FMath::Min(Count,Batch*256+256);I++){
            const FVector& D=Topology.Directions[I];
            const FSurfaceSample S=P.Sample(D);
            Vertices[I]=D*(1.+FMath::Max(S.Height,0.)/P.Radius());
            UV[I]=FVector2D(P.TerrainUV(S),S.Cloud);
            Colors[I]=S.Color;
        }
    });

    auto* Existing=Mesh->GetProcMeshSection(0);
    if(!Repaint||!Existing||Existing->ProcVertexBuffer.Num()!=Count){
        Mesh->CreateMeshSection(0,Vertices,Topology.Triangles,Topology.Directions,UV,Colors,{},false);
    }else{
        Mesh->UpdateMeshSection(0,Vertices,Topology.Directions,UV,Colors,{});
    }
}
}

void AGenesis::BuildGlobe(int32 Index,bool Approach)
{
    if(Index==DetailedWorld)ReleaseGlobeDetail();
    auto& Mesh=GlobeMeshes[Index];
    const bool Repaint=Mesh!=nullptr;
    if(!Mesh){
        Mesh=Acquire();
        Mesh->SetMaterial(0,UMaterialInstanceDynamic::Create(Atmosphere,this));
    }
    // The collision preview displays both full globes immediately.
    static const FAtlasTopology Overview(32);
    if(Approach)PaintGlobe(*this,Mesh,FAtlasTopology(Cells*8),Repaint);
    else PaintGlobe(*this,Mesh,Overview,Repaint);
}

void AGenesis::RefineGlobe()
{
    const bool Approaching=!Survey&&Zoom>0.&&ActiveWorld==Destination;
    if(DetailedWorld!=INDEX_NONE&&(!Approaching||DetailedWorld!=Destination))ReleaseGlobeDetail();
    if(!Approaching)return;
    DetailedWorld=Destination;
    auto* Planet=GlobeMeshes[Destination].Get();

    // Match the terrain's LOD-2 samples exactly. The common edge is sampled
    // twice but each quad belongs to just one band. A separate component per
    // band lets Unreal upload its render buffers while the overview is visible.
    const int32 N=Cells*8;
    constexpr int32 QuadsPerBatch=20000;
    const int32 BandsPerFace=FMath::DivideAndRoundUp(N*N,QuadsPerBatch);
    const int32 Total=6*BandsPerFace;
    // At the normal detail setting that's 12 uploads. Drain faster for sparse
    // frames and finish immediately for direct jumps or a return from orbit.
    constexpr double ReadyZoom=.44;
    const int32 Target=FMath::Min(Total,FMath::CeilToInt32(Total*Zoom/ReadyZoom));
    while(GlobeBands.Num()<Target){
        const int32 I=GlobeBands.Num(),Band=I%BandsPerFace;
        const FAtlasTopology Rows(N,I/BandsPerFace,1,Band*N/BandsPerFace,(Band+1)*N/BandsPerFace);
        auto* Mesh=Acquire();
        Mesh->SetMaterial(0,Planet->GetMaterial(0));
        PaintGlobe(*this,Mesh,Rows,false);
        Mesh->SetMeshSectionVisible(0,false);
        GlobeBands.Add(Mesh);
    }
    // Keep the changeover at one zoom for all frame rates and both directions.
    const bool Ready=Zoom>=ReadyZoom;
    if(Planet->IsMeshSectionVisible(0)==Ready)Planet->SetMeshSectionVisible(0,!Ready);
    for(auto& Mesh:GlobeBands){
        Mesh->SetWorldTransform(Planet->GetComponentTransform());
        const bool Show=Ready&&Planet->IsVisible();
        if(Mesh->IsMeshSectionVisible(0)!=Show)Mesh->SetMeshSectionVisible(0,Show);
    }
}

void AGenesis::ReleaseGlobeDetail()
{
    if(DetailedWorld==INDEX_NONE)return;
    GlobeMeshes[DetailedWorld]->SetMeshSectionVisible(0,true);
    for(auto& Mesh:GlobeBands)Mesh->DestroyComponent();
    GlobeBands.Reset();
    DetailedWorld=INDEX_NONE;
}

void AGenesis::PositionSurvey(double TurnDegrees)
{
    Camera->SetActorRotation(FRotator::ZeroRotator);
    Sky->SetVisibility(true);
    Sky->SetWorldTransform(FTransform(FQuat::Identity,FVector::ZeroVector,FVector(40000.)));
    // Put the background material's sun and phantom horizon behind the eye.
    BindSky(Air,-1);
    Air->SetVectorParameterValue(TEXT("Centre"),FLinearColor(-10000,0,0));
    Air->SetVectorParameterValue(TEXT("Solar"),FLinearColor(-1,0,0));
    Air->SetVectorParameterValue(TEXT("Weather"),FLinearColor(1,0,1));

    int32 W=0,H=0;
    GetWorld()->GetFirstPlayerController()->GetViewportSize(W,H);
    if(W<=0||H<=0){W=1600;H=900;}
    constexpr double Depth=10000.;
    const double Focal=.5*W/FMath::Tan(FMath::DegreesToRadians(.5*Camera->GetCameraComponent()->FieldOfView));
    const double Column=double(W)/(Breath?int(UE_ARRAY_COUNT(Primordial::Skies)):FMath::Max(1,GlobeMeshes.Num()));
    const FVector Face=FVector::ForwardVector.RotateAngleAxis(TurnDegrees,FVector::UpVector);
    const FQuat Spin=FRotationMatrix::MakeFromXZ(Face,FVector::UpVector).ToQuat().Inverse();
    for(int32 I=0;I<GlobeMeshes.Num();I++){
        auto* Mesh=GlobeMeshes[I].Get();
        if(!Mesh)continue;
        if(Breath&&I>=UE_ARRAY_COUNT(Primordial::Skies)){Mesh->SetVisibility(false);continue;}
        Mesh->SetVisibility(true);
        const int SourceIndex=Breath?Breath->Source:I;
        const double Km=SolarWorlds[SourceIndex].RadiusKm;
        const double SizeFactor=FMath::Clamp(FMath::Pow(Km/6371.,.24),.72,1.08);
        const double Y=((I+.5)*Column-.5*W)/Focal;
        const double Z=(.5-(Breath?.342:.435))*H/Focal;
        // A sphere near the edge projects wider and its silhouette shifts outward.
        // Compensate for both effects to keep its bounds inside its HUD column.
        const double Width=FMath::Min(.39*Column*SizeFactor,(Breath?.143:.155)*H)/Focal;
        const double Ratio=Width/FMath::Sqrt(1.+Y*Y+Width*Width);
        const double Size=Depth*Ratio;
        const double Offset=Depth*(1.-Ratio*Ratio);
        const FVector Center(Depth,Y*Offset,Z*Offset);
        const FQuat Facing=FRotationMatrix::MakeFromXZ(-Center.GetSafeNormal(),FVector::UpVector).ToQuat();
        Mesh->SetWorldTransform(FTransform(Facing*Spin,Center,FVector(Size)));
        const FVector Sun=Facing.RotateVector(FVector(1,.72,.54).GetSafeNormal());
        auto* Material=CastChecked<UMaterialInstanceDynamic>(Mesh->GetMaterial(0));
        BindSky(Material,SourceIndex,Facing*Spin);
        Material->SetVectorParameterValue(TEXT("Centre"),FLinearColor(Center.X,Center.Y,Center.Z));
        Material->SetVectorParameterValue(TEXT("Solar"),FLinearColor(Sun.X,Sun.Y,Sun.Z));
        Material->SetVectorParameterValue(TEXT("Weather"),FLinearColor(Size/(Km*1000.),0,Size));
    }
}

void AGenesis::ReleaseGlobes()
{
    ReleaseGlobeDetail();
    for(auto& Mesh:GlobeMeshes)if(Mesh)Mesh->DestroyComponent();
    GlobeMeshes.Reset();
}

bool AGenesis::BeginBreath()
{
    using namespace Primordial;
    if(!InSystem||!Survey||Breath||GlobeMeshes.Num()<UE_ARRAY_COUNT(Skies))return false;
    for(int J=0;J<States.Num();J++){
        const int I=(Destination+J)%States.Num();
        const auto Habitat=FClimate::Read(States[I]);
        if(!Habitat.Hospitable())continue;
        Breath=MakeShared<FBreath>();
        Breath->Climate=Habitat;
        Breath->Source=I;
        Breath->Seed=int32(uint32(OriginSeed)+uint32(SolarWorlds[I].SeedOffset));
        ReleaseGlobeDetail();
        const auto Surface=*GlobeMeshes[I]->GetProcMeshSection(0);
        for(int K=0;K<UE_ARRAY_COUNT(Skies);K++)GlobeMeshes[K]->SetProcMeshSection(0,Surface);
        BreathSeek(0);
        return true;
    }
    return false;
}
void AGenesis::BreathSeek(double Seconds)
{
    const auto& R=Primordial::BreathRules;
    Breath->Seek(Seconds);
    PositionSurvey(RotationDeg+(ReducedMotion?0.:R.TurnDegrees*Breath->Seconds/R.DurationSeconds));
}
void AGenesis::BreathAction(FKey Key)
{
    if(!Breath)return;
    const auto& R=Primordial::BreathRules;
    if(Key==EKeys::G||(Key==EKeys::Escape&&Breath->Gallery)){
        Breath->Gallery=!Breath->Gallery;
        Breath->Ocean=-1;
        return;
    }
    if(Breath->Gallery){
        if(Key==EKeys::S){Breath->Silhouette=!Breath->Silhouette;return;}
        const FKey Seas[]={EKeys::One,EKeys::Two,EKeys::Three};
        static_assert(UE_ARRAY_COUNT(Seas)==UE_ARRAY_COUNT(Primordial::Skies));
        for(int I=0;I<UE_ARRAY_COUNT(Seas);I++)if(Key==Seas[I]){
            Breath->Ocean=Breath->Ocean==I?-1:I;
            Breath->Selection=0;
            return;
        }
        if(Key==EKeys::Up||Key==EKeys::Down){
            constexpr int Count=Primordial::FBodyRules::Branches;
            Breath->Selection=(Breath->Selection+(Key==EKeys::Up?-1:1)+Count)%Count;
            return;
        }
    }
    if(Key==EKeys::Escape||Key==EKeys::B||Key==EKeys::C){
        Breath.Reset();UpdateGlobes();return;
    }
    if(Key==EKeys::N){Breath->Details=!Breath->Details;return;}
    if(Key==EKeys::R||(Key==EKeys::SpaceBar&&Breath->Epoch==R.Samples)){
        BreathSeek(0);Breath->Paused=false;return;
    }
    if(Key==EKeys::SpaceBar)Breath->Paused=!Breath->Paused;
    if(Key==EKeys::Left||Key==EKeys::Right){
        Breath->Paused=true;
        BreathSeek((Breath->Epoch+(Key==EKeys::Left?-R.Jump:R.Jump))*R.DurationSeconds/R.Samples);
    }
}
