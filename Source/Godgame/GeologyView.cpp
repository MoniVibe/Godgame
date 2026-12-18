#include "PlanetLab.h"
#include "Illumination.h"
#include "Hearth.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "Camera/CameraActor.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

namespace
{
constexpr double VisibleRiver=.091;
constexpr double VisibleLakeMetres=.25;
// Choose an outlet with a large tributary network, then frame the surrounding
// land. Keep the axis fixed for the rest of the experiment, even after a reset.
FVector WatershedCenter(const FPlanetLab& Lab)
{
    const auto& B=Lab.Branch[0];
    int Best=0;
    double BestScore=-1;
    for(int I=0;I<Lab.Grid.Num();I++){
        const auto& S=B.Surface[I];
        if(S.H<=B.Sea)continue;
        double Score=S.River+.35*S.Delta;
        for(int J:Lab.Grid[I].Neighbors)if(J>=0&&B.Surface[J].Downstream==I)
            Score+=B.Surface[J].River;
        Score*=1.-.8*Lab.Grid[I].Start.Ice;
        if(Score>BestScore){Best=I;BestScore=Score;}
    }
    FVector Focus=Lab.Grid[Best].D;
    // Shift inland a little towards the catchment.
    FVector Sum=Focus;
    for(int I=0;I<Lab.Grid.Num();I++){
        double Weight=FMath::SmoothStep(.981,1.,Focus|Lab.Grid[I].D);
        Sum+=Lab.Grid[I].D*(Weight*B.Surface[I].River);
    }
    return Sum.GetSafeNormal();
}

// Geographical widths are exaggerated to keep tributaries visible. Both
// scales follow the actual outflow graph on the stitched surface.
void DrawChannels(const FPlanetLab& L,const FBranch& B,const TArray<FVector>& Terrain,
    UProceduralMeshComponent* Mesh,const AGenesis& Planet)
{
    TArray<FVector> Pos,Norm;
    TArray<FVector2D> UV;
    TArray<FColor> Pigment;
    TArray<int32> Triangles;
    const bool Detail=Planet.Watershed;
    const int Steps=Detail?9:2;
    for(int I=0;I<L.Grid.Num();I++){
        const auto& S=B.Surface[I];
        const int J=S.Downstream;
        if(S.H<=B.Sea)continue;
        if(Detail&&(L.Grid[I].D|Planet.WatershedAxis)<.79)continue;
        const double Span=FMath::Sqrt(L.Grid[I].Area);
        const FVector Normal=L.Grid[I].D;
        const uint32 Hash=uint32(I)*2654435761u;
        if(J<0||S.River<(Detail?VisibleRiver:.23))continue;
        // Round confluences without disconnecting adjacent tributaries.
        auto ChannelPoint=[&](int K){
            const auto& Column=B.Surface[K];
            const int Out=Column.Downstream;
            if(!Detail||Out<0||Column.LakeM>VisibleLakeMetres)return Terrain[K];
            FVector Offset=FVector::ZeroVector;
            double Flow=0;
            for(int N:L.Grid[K].Neighbors)if(N>=0&&B.Surface[N].Downstream==K){
                const double Weight=B.Surface[N].River;
                Offset+=(Terrain[N]-Terrain[K])*Weight;Flow+=Weight;
            }
            if(Flow>0)Offset=(Offset/Flow+Terrain[Out]-Terrain[K])*.19;
            const auto& Up=L.Grid[K].D;
            return Terrain[K]+FVector::VectorPlaneProject(Offset,Up);
        };
        FVector A=ChannelPoint(I),D=ChannelPoint(J),Line=D-A;
        const FVector Side=(Line^A).GetSafeNormal();
        const double Width=Span*(Detail?.062:.22)*FMath::Sqrt(S.River);
        const double Bend=(Hash>>31?1.:-1.)*Span*(Detail?.089:.0);
        // Keep the line on top of the triangles, including at confluences.
        const double Bias=.00007+Span*(Detail?.076:.011);
        const FColor Edge(4,43,54);
        for(int K=0;K<=Steps;K++){
            const double T=double(K)/Steps;
            const double W=Width*(1.+.2*T);
            const double Offset=Bend*FMath::Sin(UE_DOUBLE_PI*T)*(.31+.83*FMath::Sin((2.+(Hash&3)*.37)*UE_DOUBLE_PI*T+(Hash&15)));
            const FVector P=A+Line*T+Normal*Bias+Side*Offset;
            const int Base=Pos.Num();
            for(int Rim=-1;Rim<=1;Rim++){
                Pos.Add(P+Side*(W*Rim));Norm.Add(Normal);UV.Emplace(2.,0.);
                Pigment.Add(Rim==0?FColor(15,203,240):Edge);
            }
            if(K>0)for(int R=Base;R<Base+2;R++)
                Triangles.Append({R-3,R-2,R,R,R-2,R+1});
        }
    }
    if(Pos.IsEmpty())Mesh->ClearMeshSection(1);
    else Mesh->CreateMeshSection(1,Pos,Triangles,Norm,UV,Pigment,{},false);
}
}
void FPlanetLab::Redraw(AGenesis& Planet,int Index)
{
    auto& B=Branch[Index];
    TArray<FVector> V,N;
    TArray<FVector2D> UV;
    TArray<FColor> Colors;
    V.Reserve(Grid.Num());N.Reserve(Grid.Num());UV.Reserve(Grid.Num());Colors.Reserve(Grid.Num());
    for(int I=0;I<Grid.Num();I++){
        const auto& Node=Grid[I];const auto& Column=B.Surface[I];
        FSurfaceSample S=Node.Start;
        S.Height=Column.H-B.Sea;S.Scar=Column.Scar;
        S.Rain=Rain(I,Column);S.LakeM=Column.LakeM;S.Delta=Column.Delta;
        Planet.Paint(S);
        if(Column.Shadow>0&&S.Height>0&&S.LakeM<VisibleLakeMetres){
            double Dry=FMath::Clamp(double(Column.Shadow)*(1.-S.Rain)*(1.-S.Ice),0.,1.);
            S.Color=FMath::Lerp(S.Color.ReinterpretAsLinear(),FLinearColor(.55f,.22f,.045f),float(Dry)).ToFColor(false);
        }
        const double VerticalScale=Planet.Watershed?FMath::Min(22.,Planet.Radius()/250000.):1.;
        double Relief=S.SurfaceHeight()*VerticalScale/Planet.Radius();
        V.Add(Node.D*(1+Relief));
        // One continuous elevation coordinate keeps shoreline interpolation
        // independent of the colour of adjacent lake and delta vertices.
        const bool Ocean=Planet.ActiveWorld<0||(Planet.States[Planet.ActiveWorld].Freeze==0&&Planet.States[Planet.ActiveWorld].Steam==0&&Planet.SeaLevel>=-5000);
        const double Inland=Column.LakeM>VisibleLakeMetres?.45+.55*FMath::Sqrt(FMath::Min(1.,Column.LakeM/120.)):0.;
        N.Add(Node.D);UV.Emplace(Ocean?FMath::Clamp(S.Height/14000.,-1.,1.):2.,Planet.Watershed?-1.-Inland:0.);
        Colors.Add(S.Color);
    }
    if(Planet.Watershed){
        // Area-weighted normals give the carved banks visible relief.
        for(auto& Normal:N)Normal=FVector::ZeroVector;
        for(int I=0;I<Tri.Num();I+=3){
            int A=Tri[I],C=Tri[I+1],D=Tri[I+2];
            FVector Face=(V[C]-V[A])^(V[D]-V[A]);
            if((Face|V[A])<0)Face=-Face;
            N[A]+=Face;N[C]+=Face;N[D]+=Face;
        }
        for(int I=0;I<N.Num();I++)N[I]=N[I].GetSafeNormal(1.e-20,Grid[I].D);
    }
    auto* Mesh=Globes[Index];
    if(LastDraw<0)Mesh->CreateMeshSection(0,V,Tri,N,UV,Colors,{},false);
    else Mesh->UpdateMeshSection(0,V,N,UV,Colors,{});
    DrawChannels(*this,B,V,Mesh,Planet);
}
void FPlanetLab::Position(AGenesis& Planet)
{
    int W,H;Planet.GetWorld()->GetFirstPlayerController()->GetViewportSize(W,H);
    double Size=FMath::Min(2050.,3570.*FMath::Max(1,H)/FMath::Max(1,W));
    double Turn=360*Progress(Time)+Spin;
    Planet.Axis=FVector::ForwardVector.RotateAngleAxis(Turn,FVector::UpVector);
    for(int I=0;I<2;I++){
        Globes[I]->SetVisibility(!Planet.Watershed||I==0);
        if(Planet.Watershed){
            if(I!=0)continue;
            Planet.Axis=Planet.WatershedAxis;
            Size=6200.;
        }
        FVector Center(10000,Planet.Watershed?0:(I?2935:-2935),0);
        FQuat Rot=FRotationMatrix::MakeFromXZ(-Center.GetSafeNormal(),FVector::UpVector).ToQuat()
                  *FRotationMatrix::MakeFromXZ(Planet.Axis,FVector::UpVector).ToQuat().Inverse();
        Globes[I]->SetWorldTransform(FTransform(Rot,Center,FVector(Size)));
        FVector Sun=Rot.RotateVector((Planet.Axis+FVector::UpVector*.48-(Planet.Axis^FVector::UpVector)*.45).GetSafeNormal());
        auto RGB=[](FVector D){return FLinearColor(D.X,D.Y,D.Z);};
        Material[I]->SetVectorParameterValue(TEXT("Centre"),RGB(Center));
        Material[I]->SetVectorParameterValue(TEXT("Solar"),RGB(Sun));
        Material[I]->SetVectorParameterValue(TEXT("Weather"),FLinearColor(Size/Planet.Radius(),0,Size));
    }
}
void AGenesis::DiscardLab()
{
    if(!Lab)return;
    for(int I=0;I<2;I++){Lab->Globes[I]->DestroyComponent();Lab->Skies[I]->DestroyComponent();}
    Lab.Reset();WatershedAxis=FVector::ZeroVector;
}
void AGenesis::OpenLab()
{
    if(Divine)EndBlessing();
    Gardening=false;Forest.Reset();
    LeaveMigration();Migration.Reset();
    Summit=FVector::ZeroVector;
    ReleaseSatellites();Clear();Sky->SetVisibility(false);Camera->SetActorRotation(FRotator::ZeroRotator);
    Flying=Help=false;Comparing=true;Inspect=-1;
    if(Lab&&Lab->Seed!=Seed)DiscardLab();
    if(!Lab){
        Lab=MakeShared<FPlanetLab>();Lab->Build(*this);
        for(int I=0;I<2;I++){
            auto* M=Lab->Material[I]=UMaterialInstanceDynamic::Create(Atmosphere,this);
            auto* Back=Lab->Skies[I]=Acquire();
            Back->SetWorldTransform(FTransform::Identity);Back->SetMaterial(0,M);
            TArray<FVector> V,N;TArray<FVector2D> UV;TArray<FColor> Col;
            for(int J=0;J<4;J++){
                V.Emplace(40000,60000*((J&1)+I-1),(J&2)?60000:-60000);
                N.Add(-FVector::ForwardVector);UV.Emplace(3,0);Col.Add(FColor::White);
            }
            Back->CreateMeshSection(0,V,{0,1,2,1,3,2},N,UV,Col,{},false);
            Lab->Globes[I]=Acquire();Lab->Globes[I]->SetMaterial(0,M);Lab->Globes[I]->SetMaterial(1,M);
        }
    }
    for(int I=0;I<2;I++){Lab->Globes[I]->SetVisibility(true);Lab->Skies[I]->SetVisibility(true);}
    RunLab(Lab->Time);
}
void AGenesis::RunLab(double Phase)
{
    auto& L=*Lab;
    if(Watershed&&WatershedAxis.IsZero()){
        if(!L.Age){
            const bool WasPlaying=L.Playing;
            const double OldSpin=L.Spin;
            for(int J=0;J<3;J++)L.Step(*this);
            WatershedAxis=WatershedCenter(L);
            L.Restart();L.Playing=WasPlaying;L.Spin=OldSpin;
        }else WatershedAxis=WatershedCenter(L);
    }
    double Fraction=L.Progress(Phase);
    int Target=FMath::RoundToInt(Fraction*L.Steps);
    if(Target<L.Age){const bool WasPlaying=L.Playing;L.Restart();L.Playing=WasPlaying;}
    L.Time=Phase;
    while(L.Age<Target)L.Step(*this);
    if(L.LastDraw!=L.Age){
        for(int I=0;I<2;I++){
            if(!Watershed||I==0)L.Redraw(*this,I);
            const auto& B=L.Branch[I];
            int ChannelCells=0,DeltaCells=0,LakeCells=0;
            double MaxCut=0,LakeKm3=0;
            for(int K=0;K<B.Surface.Num();K++){
                const auto& S=B.Surface[K];
                MaxCut=FMath::Max(MaxCut,S.IncisionM);
                LakeKm3+=L.Grid[K].Area*S.LakeM*RadiusKm*RadiusKm*.001;
                LakeCells+=S.LakeM>VisibleLakeMetres;
                ChannelCells+=S.River>=VisibleRiver;
                DeltaCells+=S.Delta>.05&&S.H>B.Sea;
            }
            UE_LOG(LogTemp,Display,TEXT("Geology Myr=%.2f side=%d hits=%d land=%.5f high=%.5f moist=%.5f scar=%.5f sea=%.5f water_error=%.10f rock_error=%.10f river_cells=%d lake_cells=%d delta_cells=%d lake_km3=%.3f max_incision_m=%.3f"),
                L.Age*EpochMyr,I,B.Impacts,B.Land,B.High,B.Wet,B.Marked,B.Sea,B.WaterError,B.RockError,ChannelCells,LakeCells,DeltaCells,LakeKm3,MaxCut);
        }
        L.LastDraw=L.Age;
    }
    L.Position(*this);
}
void AGenesis::CloseLab(int32 BranchIndex)
{
    for(int I=0;I<2;I++){Lab->Globes[I]->SetVisibility(false);Lab->Skies[I]->SetVisibility(false);}
    if(Watershed)Lab->LastDraw=-1;
    Watershed=false;
    Lab->Playing=false;Sky->SetVisibility(true);Comparing=false;Inspect=BranchIndex;
    if(Inspect<0)Home();
    else{
        InspectionAxis=Axis;Light=(Axis+FVector::UpVector*.48-(Axis^FVector::UpVector)*.45).GetSafeNormal();
        Requested=Altitude=OrbitHeight();PitchOffset=Heading=FilmTime=0;Ascending=false;Clear();
    }
    Refresh();
}
void AGenesis::TickLab(float Dt)
{
    auto* PC=GetWorld()->GetFirstPlayerController();
    auto Key=[&](FKey K){return UIPressed(*PC,K);};
    if(Key(EKeys::T)||Key(EKeys::Escape)){CloseLab();return;}
    if(Key(EKeys::One)||Key(EKeys::Two)){CloseLab(Key(EKeys::One)?0:1);return;}
    auto& L=*Lab;
    if(Key(EKeys::Home)||(Key(EKeys::SpaceBar)&&L.Time>=1)){L.Restart();L.Playing=true;}
    else if(Key(EKeys::SpaceBar))L.Playing=!L.Playing;
    if(Key(EKeys::F)){Watershed=!Watershed;L.LastDraw=-1;}
    if(Watershed){
        const int Step=int(Key(EKeys::Right))-int(Key(EKeys::Left));
        if(Step!=0){
            L.Playing=false;
            RunLab(L.PhaseForAge(L.Age+Step));
            return;
        }
    }else L.Spin+=Dt*52*(int(PC->IsInputKeyDown(EKeys::Right))-int(PC->IsInputKeyDown(EKeys::Left)));
    RunLab(FMath::Min(1.,L.Time+(L.Playing?Dt/FMath::Max(1.,LabSeconds):0)));
    if(L.Time>=1)L.Playing=false;
}
void AGenesis::DrawLab(AHearthHUD& Hud)
{
    if(CleanView)return;
    auto* PC=GetWorld()->GetFirstPlayerController();
    int W,H;PC->GetViewportSize(W,H);
    if(W<=0||H<=0)return;
    auto& L=*Lab;
    float U=FMath::Min(W/1440.f,H/810.f);
    FLinearColor Ivory(.98f,.945f,.84f),Muted(.56f,.69f,.78f),Teal(.22f,.91f,.87f),Gold(1,.53f,.17f),Rule(.13f,.22f,.28f,.55f);
    auto Center=[&](FString Str,float X,float Y,float Size,FLinearColor Color){
        auto* Font=GEngine->GetLargeFont();float A,B;Hud.GetTextSize(Str,A,B,Font);
        float Scale=U*Size/FMath::Max(B,1.f);
        Hud.DrawText(Str,Color,X-A*Scale*.5,Y-B*Scale*.5,Font,Scale);
    };
    double Myr=L.Age*EpochMyr;
    if(Watershed){
        double DeepestCut=0;
        int Lakes=0,Rivers=0,Deltas=0;
        const auto& B=L.Branch[0];
        auto* Globe=L.Globes[0];
        const auto* Section=Globe->GetProcMeshSection(0);
        const FTransform Transform=Globe->GetComponentTransform();
        for(int I=0;Section&&I<Section->ProcVertexBuffer.Num();I++){
            if((L.Grid[I].D|WatershedAxis)<.79)continue;
            const auto& S=B.Surface[I];
            FVector2D Pixel;
            if(!PC->ProjectWorldLocationToScreen(Transform.TransformPosition(Section->ProcVertexBuffer[I].Position),Pixel)
                ||Pixel.X<0||Pixel.X>W||Pixel.Y<74*U||Pixel.Y>H-56*U)continue;
            Lakes+=S.LakeM>VisibleLakeMetres;Rivers+=S.River>=VisibleRiver;Deltas+=S.Delta>.05&&S.H>B.Sea;
            DeepestCut=FMath::Max(DeepestCut,S.IncisionM);
        }
        FLinearColor Ink(.002f,.009f,.024f,.89f);
        Hud.DrawRect(Ink,0,0,W,74*U);
        if(Director)Hud.DrawRect(Ink,0,H-56*U,W,56*U);
        Center(TEXT("G E N E S I S    /    W A T E R S H E D"),W*.158f,37*U,20,Teal);
        Center(FString::Printf(TEXT("%.0f million years"),Myr),W*.5f,36*U,32,Ivory);
        Center(FString::Printf(TEXT("%.0f m   /   peak incision"),DeepestCut),W*.852f,36*U,22,Gold);
        Hud.DrawRect(Rule,0,72*U,W,2*U);
        Hud.DrawRect(Teal,0,72*U,W*L.Age/L.Steps,2*U);
        if(Director){
            Center(FString::Printf(TEXT("River cells   %d"),Rivers),W*.165f,H-28*U,20,Teal);
            Center(FString::Printf(TEXT("Lake cells   %d"),Lakes),W*.5f,H-28*U,20,Ivory);
            Center(FString::Printf(TEXT("Delta cells   %d"),Deltas),W*.835f,H-28*U,20,FLinearColor(.58f,1,.29f));
        }else Illumination::FSheet(Hud,*this,W,H).Dock({{TEXT("F"),TEXT("Twin worlds")},{TEXT("Space"),L.Playing?TEXT("Pause"):TEXT("Play")},
            {TEXT("Left"),TEXT("Back")},{TEXT("Right"),TEXT("Step")},{TEXT("1"),TEXT("Natural")},{TEXT("2"),TEXT("Bombarded")},
            {TEXT("Home"),TEXT("Replay")},{TEXT("T"),TEXT("Exit")}});
        return;
    }
    Center(FString::Printf(TEXT("G E N E S I S      /      T W I N   W O R L D S      /      %d"),Seed),W*.5f,30*U,17,Muted);
    Center(Myr==1000?TEXT("1 billion years"):FString::Printf(TEXT("%.0f million years"),Myr),W*.5f,72*U,39,Ivory);
    Hud.DrawRect(Rule,W*.5f-190*U,106*U,380*U,2*U);
    Hud.DrawRect(Ivory,W*.5f-190*U,106*U,380*U*L.Age/L.Steps,2*U);
    Hud.DrawRect(Rule,W*.5f,H*.21f,1,H*.58f);
    for(int I=0;I<2;I++){
        const auto& B=L.Branch[I];float X=W*(I?.75f:.25f);
        Center(I?TEXT("B    /    Bombardment"):TEXT("A    /    Natural evolution"),X,H*.13f,30,I?Gold:Teal);
        Center(B.Impacts==1?FString(TEXT("1 impact")):FString::Printf(TEXT("%d impacts"),B.Impacts),X,H*.17f,19,Muted);
        Center(FString::Printf(TEXT("%.1f%% land      /      %.1f%% highlands"),B.Land,B.High),X,H*.858f-(Director?0:12*U),25,Ivory);
        Center(FString::Printf(TEXT("Sea level    %+.0f m"),B.Sea),X,H*.9f-(Director?0:12*U),20,Muted);
    }
    // A short pulse locates a strike on the visible hemisphere.
    auto T=L.Globes[1]->GetComponentTransform();
    for(const auto& Event:L.Impacts){
        double Since=L.Progress(L.Time)*L.Steps-Event.Epoch;
        if(Since<0||Since>2.4||(Event.D|Axis)<.23)continue;
        FVector2D Pixel;
        if(!PC->ProjectWorldLocationToScreen(T.TransformPosition(Event.D),Pixel))continue;
        float Fade=1-Since/2.4;
        float R=U*(4+Event.Radius*220*(1-Fade));
        FLinearColor Glow(1,.46+.45*Fade,.16+.47*Fade,Fade);
        for(int K=0;K<32;K++){
            double A=K*PI/16,B=A+PI/16;
            Hud.DrawLine(Pixel.X+R*FMath::Cos(A),Pixel.Y+R*FMath::Sin(A),Pixel.X+R*FMath::Cos(B),Pixel.Y+R*FMath::Sin(B),Glow,U*(1+Fade*3));
        }
    }
    if(!Director)Illumination::FSheet(Hud,*this,W,H).Dock({{TEXT("F"),TEXT("Watershed")},{TEXT("Space"),L.Playing?TEXT("Pause"):TEXT("Play")},
        {TEXT("Left / Right"),TEXT("Rotate")},{TEXT("1"),TEXT("Natural")},{TEXT("2"),TEXT("Bombarded")},
        {TEXT("Home"),TEXT("Replay")},{TEXT("T"),TEXT("Exit")}});
    else Center(FString::Printf(TEXT("Same seed and water inventory     /     Highlands above %.0f m     /     Shares of total surface"),L.HighlandMetres),W*.5f,H-28*U,17,Muted);
}
