#include "Shallows.h"
#include "DayZero.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Math/Float16Color.h"

namespace Coast
{
static constexpr int W=Rules.Width,H=Rules.Height;

void FGrid::Init(FScale Size,float Acceleration)
{
    Scale=Size;
    Gravity=Acceleration;
    Cells.SetNum(W*H);
}

void FGrid::Fill(float Sea)
{
    Tick=0;Tide=Sea;
    for(auto& C:Cells){
        const float Bed=C.Bed;
        C=FCell{};
        C.Bed=Bed;
        C.D=FMath::Max(Sea-Bed,0.f);
    }
}

double FGrid::Volume() const
{
    double Sum=0.;
    for(const auto& C:Cells)Sum+=C.D;
    return Sum*Scale.CellM*Scale.CellM;
}

void FGrid::Strike(float X,float Y,float RadiusM,float Strength)
{
    // A push through the shared faces. No new water is introduced.
    const float Span=RadiusM/Scale.CellM;
    const float Kick=Strength*Rules.TouchSpeedMps*Scale.StepS/Scale.CellM;
    for(int J=0;J<H;J++)for(int I=0;I<W;I++){
        auto& C=Cells[J*W+I];
        if(C.D<=0.)continue;
        const float U=(I-X)/Span,V=(J-Y)/Span;
        const float Power=Kick*FMath::Min(Scale.DepthM,C.D)*FMath::Max(0.f,1.f-U*U-V*V);
        if(I<W-1)C.X+=Power*U;
        if(J<H-1)C.Y+=Power*V;
    }
}

void FGrid::Step(float Sea,TConstArrayView<float> Edge)
{
    checkSlow(Edge.Num()==0||Edge.Num()==W);
    const float Dt=Scale.StepS;
    const float K=Gravity*FMath::Square(Dt/Scale.CellM);
    const float Depth=FMath::Min(Scale.DepthM,Rules.CourantSquared/K);
    const float Drag=FMath::Exp(-Dt*Scale.DragHz);
    const float FoamFade=FMath::Exp(-Dt/Rules.FoamS),Dry=FMath::Exp(-Dt/Rules.DryS);
    // The astronomical tide is the moving datum. Only the seaward boundary
    // exchanges wave water with the distant ocean. Empty Edge closes the tank.
    if(Sea!=Tide){
        for(auto& C:Cells)C.D=FMath::Max(0.f,C.D+FMath::Max(0.f,Sea-C.Bed)-FMath::Max(0.f,Tide-C.Bed));
        Tide=Sea;
    }
    for(int I=0;I<Edge.Num();I++){
        auto& A=Cells[I];
        if(A.Bed<Sea)A.D=FMath::Max(0.f,Sea+Edge[I]-A.Bed);
    }
    // Local inertial shallow water. Pressure uses free-surface slope and
    // only the water above the higher sill. Two dry cells cannot leak.
    auto Flow=[&](const FCell& A,const FCell& B,float Previous){
        const float Wet=FMath::Max(A.Level(),B.Level())-FMath::Max(A.Bed,B.Bed);
        if(Wet<=0.f)return 0.f;
        const float Open=FMath::Min(Depth,Wet);
        const float Q=Drag*Previous+K*Open*(A.Level()-B.Level());
        return FMath::Clamp(Q,-Open*.48f,Open*.48f);
    };
    // Smooth face momentum along its own axis, keeping the previous row
    // so the stencil is symmetric. The sill test still blocks dry banks.
    float PriorRow[W]={},PriorX=0.f;
    for(int J=0;J<H;J++)for(int I=0;I<W;I++){
        const int N=J*W+I;
        auto& A=Cells[N];
        const float X=A.X,Y=A.Y;
        A.X=I+1<W?Flow(A,Cells[N+1],FMath::Lerp(X,.5f*(PriorX+Cells[N+1].X),Rules.FlowSmoothing)):0.f;
        A.Y=J+1<H?Flow(A,Cells[N+W],FMath::Lerp(Y,.5f*(PriorRow[I]+Cells[N+W].Y),Rules.FlowSmoothing)):0.f;
        PriorX=X;PriorRow[I]=Y;
        float Out=FMath::Max(A.X,0.f)+FMath::Max(A.Y,0.f);
        if(I)Out+=FMath::Max(-Cells[N-1].X,0.f);
        if(J)Out+=FMath::Max(-Cells[N-W].Y,0.f);
        A.Limit=Out>A.D?A.D/Out:1.f;
    }
    for(int J=0;J<H;J++)for(int I=0;I<W;I++){
        const int N=J*W+I;
        auto& A=Cells[N];
        if(I+1<W)A.X*=A.X>0.f?A.Limit:Cells[N+1].Limit;
        if(J+1<H)A.Y*=A.Y>0.f?A.Limit:Cells[N+W].Limit;
        const float Change=(I?Cells[N-1].X:0.f)+(J?Cells[N-W].Y:0.f)-A.X-A.Y;
        A.D=FMath::Max(0.f,A.D+Change);
        const float Turbulence=FMath::Abs(Change)/(Scale.CellM*Rules.BreakSlope+.08f*A.D);
        A.Foam=FMath::Max(A.Foam*FoamFade,FMath::Min(1.f,Turbulence));
        A.Damp=A.D>.002f?1.f:A.Damp*Dry;
    }
    ++Tick;
}

// A zero perturbation on dry land retains the original beach geometry.
float FGrid::Offset(int I) const
{
    const auto& C=Cells[I];
    return C.D>.001f?C.Level()-Tide:FMath::Min(0.f,C.Bed-Tide);
}

FVector2D FPatch::Index(FVector Point) const
{
    const auto Local=(Point-Origin)/Grid.Scale.CellM;
    return Centre+FVector2D(Local|Across,Local|Inland);
}

float FPatch::Offset(FVector Point) const
{
    const auto UV=Index(Point);
    const int X=FMath::FloorToInt(UV.X),Y=FMath::FloorToInt(UV.Y);
    if(X<0||X>=W-1||Y<0||Y>=H-1)return 0.f;
    const int N=Y*W+X;
    auto Row=[&](int K){return FMath::Lerp(Grid.Offset(K),Grid.Offset(K+1),float(UV.X-X));};
    return FMath::Lerp(Row(N),Row(N+W),float(UV.Y-Y));
}

// Offshore forcing only. Once a wave enters, its path, speed, shoaling,
// wetting front and return flow follow from the sampled bed and gravity.
static void Boundary(FPatch& Patch,float Crest,float Weather)
{
    auto& G=Patch.Grid;
    const float T=(G.Tick+1)*G.Scale.StepS;
    const float Wind=Rules.WindHeightM*(.55f+Weather);
    for(int I=0;I<W;I++){
        const float X=I-.5f*W;
        const float Phase=T*UE_TWO_PI/Rules.WindPeriodS;
        const float Sea=Wind*(FMath::Sin(Phase+X*.074f)+.42f*FMath::Sin(1.63f*Phase-X*.163f));
        if(Patch.Mode!=EScale::Flood){
            Patch.Edge[I]=Sea;
            continue;
        }
        const float Delay=.28f*FMath::Sin(X*.13f)+.16f*FMath::Sin(X*.27f);
        const float Q=(T-Rules.BoreCentreS)/Rules.BoreWidthS+Delay;
        Patch.Edge[I]=Sea+Crest*(FMath::Exp(-Q*Q)-.16f*FMath::Exp(-FMath::Square(Q+1.58f))
                -.23f*FMath::Exp(-.53f*FMath::Square(Q-2.35f))+.34f*FMath::Exp(-.61f*FMath::Square(Q-5.f)));
    }
}

static void Upload(AGenesis& P,const FPatch& Patch)
{
    if(!FApp::CanEverRender())return;
    if(!P.SurfMap){
        P.SurfMap=UTexture2D::CreateTransient(W,H,PF_FloatRGBA);
        P.SurfMap->SRGB=false;
        P.SurfMap->NeverStream=true;
        P.SurfMap->Filter=TF_Bilinear;
        P.SurfMap->AddressX=P.SurfMap->AddressY=TA_Clamp;
        P.SurfMap->UpdateResource();
    }
    const FGrid& G=Patch.Grid;
    auto* Data=new FFloat16Color[W*H];
    const float Inv=.5f/G.Scale.CellM;
    for(int I=0;I<W*H;I++){
        const auto& C=G.Cells[I];
        const float X=(I%W==0||I%W==W-1)?0.f:(G.Offset(I+1)-G.Offset(I-1))*Inv;
        const float Y=(I<W||I>=W*(H-1))?0.f:(G.Offset(I+W)-G.Offset(I-W))*Inv;
        const float Break=FMath::Clamp((FMath::Abs(X)+FMath::Abs(Y))/Rules.BreakSlope-.36f,0.f,1.f);
        const float Foam=C.D>.002f?FMath::Max(Break,C.Foam*.81f):-C.Damp;
        Data[I]=FFloat16Color(FLinearColor(G.Offset(I),X,Y,Foam));
    }
    static const FUpdateTextureRegion2D Rect(0,0,0,0,W,H);
    P.SurfMap->UpdateTextureRegions(0,1,&Rect,W*sizeof(*Data),sizeof(*Data),reinterpret_cast<uint8*>(Data),
        [](uint8* Pixels,const FUpdateTextureRegion2D*){delete[] reinterpret_cast<FFloat16Color*>(Pixels);});
    P.Air->SetTextureParameterValue(TEXT("Shallows"),P.SurfMap);
}
}

double AGenesis::WaterLevel(FVector Point) const
{
    return Reading.Tide+(Surf?Surf->Offset(Point):0.f);
}

void AGenesis::UpdateSurf()
{
    using namespace Coast;
    const bool Impact=Forming&&Birth->Sling.Ground&&Birth->Sling.Stage==Nursery::EStage::Flood;
    const bool Beach=Observatory.View==Aurum::EView::Shore;
    const bool Local=States.IsValidIndex(ActiveWorld)&&!InSystem&&!VisitSite&&!Gardening&&Inspect<0&&!AnnualView&&!Comparing;
    const bool Near=Altitude<=Rules.AboveM&&FMath::Abs(Here.Height-Reading.Tide)<Rules.MaxLevelM;
    // During the first hours use the same pre-freeze coast as the terrain.
    const bool Liquid=Local&&(Impact?SolarWorlds[ActiveWorld].Debris.Wet>0.:
        !Forming&&(Beach||Near)&&States[ActiveWorld].Freeze<=0.&&States[ActiveWorld].Steam<=0.&&SeaLevel>=-5000.&&!Here.Freshwater());
    if(!Liquid){
        Surf.Reset();
        Air->SetVectorParameterValue(TEXT("Surge"),FLinearColor::Black);
        return;
    }
    const auto Mode=Impact?EScale::Flood:Divine?EScale::Touch:EScale::Beach;
    const auto Size=Impact?Rules.Bore:Divine?Rules.Palm:Rules.Beach;
    const FVector Base=Axis*Radius();
    const double Clock=Impact?FMath::Max(0.,Birth->Sling.Clock-Nursery::Recovery.CoastLookS)*Rules.ArrivalSpanS/
        (Nursery::Recovery.DisasterS-Nursery::Recovery.CoastLookS):
        Divine?Blessing.Seconds:Beach?Observatory.Fraction*Observatory.Duration():AmbienceTime();
    const bool New=!Surf||Surf->Seed!=Seed||Surf->Mode!=Mode||
        FVector::DistSquared(Base,Surf->Origin)>FMath::Square(Size.CellM*Rules.RecenterCells);
    if(New){
        Surf=MakeShared<FPatch>();
        auto& Patch=*Surf;
        Patch.Origin=Base;Patch.Seed=Seed;Patch.Mode=Mode;
        Patch.Epoch=Beach||Impact||Divine?0.:Clock;
        Patch.Centre=FVector2D(.5*(W-1),(H-1)*(Impact?Rules.OffshoreFraction:.5f));
        Patch.Inland=Impact?-FVector::VectorPlaneProject(Birth->Sling.StrikeAxis,Axis).GetSafeNormal():InlandDirection();
        Patch.Across=Axis^Patch.Inland;
        Patch.Grid.Init(Size,SurfaceGravity());
        Patch.Edge.SetNum(W);
        for(int J=0;J<H;J++)for(int I=0;I<W;I++){
            const auto XY=FVector2D(I,J)-Patch.Centre;
            auto D=(Base+(Patch.Across*XY.X+Patch.Inland*XY.Y)*Size.CellM).GetSafeNormal();
            Patch.Grid.Cells[J*W+I].Bed=Sample(D).Height;
        }
        Patch.StartTide=Reading.Tide;
        Patch.Grid.Fill(Patch.StartTide);
    }
    auto& Patch=*Surf;
    auto& G=Patch.Grid;
    const auto UV=Patch.Index(Base);
    const int Target=FMath::Max(0,FMath::FloorToInt((Clock-Patch.Epoch)/Size.StepS+1.e-5));
    const bool Changed=New||G.Tick!=Target;
    if(Target<G.Tick){
        while(Patch.History.Num()&&Patch.History.Last().Tick>Target)Patch.History.Pop(EAllowShrinking::No);
        if(Patch.History.Num())G=Patch.History.Pop(EAllowShrinking::No);
        else G.Fill(Patch.StartTide);
    }
    // Cap catch-up after a discontinuous seek. A free-flight patch is local
    // and starts afresh when the camera moves beyond its overlap.
    const int Window=Rules.HistorySteps*Rules.HistoryCount;
    if(Target-G.Tick>Window){G.Fill(Reading.Tide);G.Tick=Target-Window;Patch.History.Reset();}
    const int Previous=G.Tick;
    const float Initial=G.Tide;
    while(G.Tick<Target){
        if(!Impact&&G.Tick%Rules.HistorySteps==0){
            if(Patch.History.Num()>=Rules.HistoryCount)Patch.History.RemoveAt(0,1,EAllowShrinking::No);
            Patch.History.Add(G);
        }
        if(Divine)for(const auto& Cast:Blessing.Casts){
            if(!Cast.Water||FMath::FloorToInt(Cast.Start/Size.StepS+1.e-5)!=G.Tick)continue;
            const auto At=Patch.Index(Cast.Origin);
            G.Strike(At.X,At.Y,Cast.RadiusM,Cast.Power);
        }
        Boundary(Patch,Impact?Birth->Sling.SurgeM:0.f,States[ActiveWorld].Storm);
        G.Step(FMath::Lerp(Initial,float(Reading.Tide),float(G.Tick+1-Previous)/(Target-Previous)),Patch.Edge);
    }
    if(Changed)Upload(*this,Patch);
    auto Set=[&](FName Key,FVector D){Air->SetVectorParameterValue(Key,FLinearColor(D.X,D.Y,D.Z));};
    const float Strength=Size.CellM*Rules.SwellToCell*(.64f+States[ActiveWorld].Storm);
    Set(TEXT("Swash"),FVector(Impact?Birth->Sling.Clock:FMath::Fmod(Clock,4096.),Strength,0.));
    Set(TEXT("FlowX"),Patch.Across/(W*Size.CellM));
    Set(TEXT("FlowY"),Patch.Inland/(H*Size.CellM));
    Air->SetVectorParameterValue(TEXT("Surge"),FLinearColor((UV.X+.5)/W,(UV.Y+.5)/H,Size.CellM));
}
