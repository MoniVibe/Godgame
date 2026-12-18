#include "Blessing.h"
#include "Shallows.h"
#include "Engine/Texture2D.h"
#include "Genesis.h"
#include "CreatureSkin.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

namespace Grace
{
// The plot already retains the full herb state before each step. A release
// adds water only. The ordinary food web still consumes soil to grow food.
void Irrigate(Biosphere::FPlot& Plot,const FTouch& Touch)
{
    for(const auto& Cast:Touch.Casts){
        if(Cast.HydrateTick!=Plot.Now.Ticks||Cast.LocalPlot.Pin().Get()!=&Plot)continue;
        for(int I=0;I<Plot.Plants.Num();I++){
            const double Reach=FVector::Dist(Plot.Plants[I].Base,Cast.Origin)/Cast.RadiusM;
            if(Reach>=1.)continue;
            float& Water=Plot.Now.Herbs[I].Water;
            Water+=float((1.-Water)*Rules.HerbRecharge*Cast.Power*(1.-Reach*Reach));
        }
    }
}

namespace
{
constexpr double Tau=2.*UE_DOUBLE_PI;
const FColor Frost(94,231,255),Gold(255,156,35),Milk(255,229,153),Mint(34,255,136),Fire(255,49,13);
const FColor Blossoms[]={FColor(255,68,101),FColor(255,143,11),FColor(181,66,255),FColor(255,202,133)};

// One camera-relative dynamic section for the entire miracle. UV.x selects
// emissive geometry and UV.y carries radiance. No lights or per-particle actors.
struct FWeave
{
    TArray<FVector> Points,Normals;
    TArray<FVector2D> UVs;
    TArray<FColor> Colors;
    TArray<int32> Indices;
    FVector Right,Up,Back;
    double Time;
    int Knot(FVector P,FColor Color,double Light)
    {
        Colors.Add(Color);Normals.Add(Back);UVs.Emplace(4.,Light);
        return Points.Add(P);
    }
    void Face(int A,int B,int C){Indices.Append({A,B,C});}
    void Quad(int A,int B,int C,int D){Face(A,B,C);Face(A,C,D);}
    void Gleam(FVector P,double Width,FColor Ink,double Intensity)
    {
        if(Width<=.0001)return;
        const int A=Knot(P,Milk,Intensity*2.);
        for(int I=0;I<8;I++){
            const double Angle=I*Tau/8.;
            const double R=Width*(I%2?.22:I%4?.81:1.16);
            Knot(P+(Up*FMath::Cos(Angle)+Right*FMath::Sin(Angle))*R,Ink,Intensity*.46);
        }
        for(int I=0;I<8;I++)Face(A,A+1+I,A+1+(I+1)%8);
    }
    void Thread(FVector A,FVector B,double Width,FColor Ink,double Intensity)
    {
        const auto Across=((B-A)^Back).GetSafeNormal(1.e-22,Right)*Width;
        const int Start=Knot(A-Across,Ink,Intensity);
        Knot(A+Across,Ink,Intensity);Knot(B+Across,Ink,Intensity);Knot(B-Across,Ink,Intensity);
        Quad(Start,Start+1,Start+2,Start+3);
    }
    void Arc(FVector Center,FVector X,FVector Y,double Radius,double Begin,double Length,double Width,FColor Ink,double Intensity)
    {
        constexpr int Steps=28;
        for(int I=0;I<=Steps;I++){
            const double A=Begin+Length*I/Steps;
            const auto D=X*FMath::Cos(A)+Y*FMath::Sin(A);
            const int K=Knot(Center+D*(Radius-Width),Ink,Intensity);
            Knot(Center+D*(Radius+Width),Ink,Intensity);
            if(I)Quad(K-2,K-1,K+1,K);
        }
    }
    // A creased blade with a lit central vein. Each leaf can grow and
    // unfurl around its own local stem on a sloping part of the planet.
    void Blade(FVector Base,FVector Out,FVector Span,FVector Arch,FColor Root,FColor Tip,double Light)
    {
        const FVector Mid=Base+Out*.59;
        const int A=Knot(Base,Root,Light*.18);
        Knot(Mid-Span,Tip,Light*.54);
        Knot(Mid+Arch,Tip,Light*1.38);
        Knot(Mid+Span,Tip,Light*.74);
        Knot(Base+Out,Tip,Light*1.17);
        Face(A,A+1,A+2);Face(A,A+2,A+3);
        Face(A+1,A+2,A+4);Face(A+2,A+3,A+4);
    }
    void Flower(const FSprout& Bud,FVector Eye,double Age,double Vigor,double Fade)
    {
        const double H=Bud.HeightM*Vigor*Fade;
        if(H<.006)return;
        const FVector D=Bud.Base.GetSafeNormal(),A=Bud.Base-Eye;
        const double Sway=FMath::Sin(Time*1.54+Bud.Reach*36.);
        const FVector B=A+(D+Bud.Direction*(.18+.075*Sway))*H;
        Thread(A,B,.015*H,Bud.Leaves,.41);
        for(int I=0;I<3;I++){
            const FVector Stem=Bud.Direction.RotateAngleAxis(137.5*I,D);
            Blade(FMath::Lerp(A,B,.14*I),H*(Stem*.38+D*.37),H*(Stem^D)*.13,D*(H*.1),Bud.Leaves,Mint,.43);
        }
        const double Open=FMath::SmoothStep(.03,Rules.PetalSeconds,Age);
        if(Open<.002)return;
        const auto Axis=(D+Back*.38).GetSafeNormal();
        const auto Out=FVector::VectorPlaneProject(Bud.Direction,Axis).GetSafeNormal();
        const double Size=H*.34*Open;
        for(int K=0;K<6;K++){
            const auto Ray=Out.RotateAngleAxis(60.*K,Axis);
            Blade(B,(Ray+Axis*(1.23-Open))*Size,(Axis^Ray)*(Size*.42),Axis*(Size*.24),Fire,Bud.Petals,1.17);
        }
        Gleam(B+Axis*.05*Size+Back*.15*Size,.38*Size,Gold,2.5);
    }
    // Celestial gauntlet, sculpted from tapered bands. The fingertip is the
    // pin of the gesture and stays on the pick ray as the palm contracts.
    void Hand(FVector Finger,double Unit,double Charge,bool Valid,bool Water)
    {
        const FColor Accent=Valid?(Water?Frost:Gold):FColor(147,149,182);
        const FColor Stone=Valid?(Water?FColor(26,78,221):FColor(97,42,174)):FColor(38,44,67);
        const FColor Light=Valid?(Water?Mint:Milk):Frost;
        const auto X=Right*.84+Up*.5426,Y=Up*.84-Right*.5426;
        const auto Origin=Finger-Y*(Unit*(1.62-.22*Charge))+X*(Unit*.34);
        auto At=[&](double U,double V,double Z){return Origin+(X*U+Y*V+Back*Z)*Unit;};
        auto Band=[&](FVector A,FVector B,double W,double End,double Flat,FColor Pigment,double Heat){
            constexpr int Sides=8;
            const auto Side=((B-A)^Back).GetSafeNormal(1.e-20,X);
            const int K=Points.Num();
            for(int I=0;I<Sides;I++){
                const double Angle=I*Tau/Sides;
                const FVector N=Side*FMath::Cos(Angle)+Back*FMath::Sin(Angle)*Flat;
                const double Shine=(.14+.93*FMath::Max(0.,N|Back)-.28*(N|X));
                Knot(A+N*(Unit*W),Pigment,Heat*FMath::Max(.08,Shine));
                Knot(B+N*(Unit*End),Pigment,Heat*FMath::Max(.08,Shine));
            }
            for(int I=0;I<Sides;I++){
                const int J=K+2*I,L=K+2*((I+1)%Sides);
                Quad(J,J+1,L+1,L);
            }
        };
        Band(At(0,-.56,0),At(0,-.28,0),.16,.31,.64,Stone,.62);
        Band(At(0,-.3,0),At(0,.19,0),.31,.47,.48,Stone,1.);
        Band(At(0,.18,0),At(0,.52,0),.47,.42,.46,Stone,1.32);
        Band(At(0,.505,0),At(0,.59,0),.42,.36,.35,Accent,1.8);
        Band(At(0,-.394,0),At(0,-.314,0),.321,.313,.7,Accent,2.);
        Band(At(0,-.491,0),At(0,-.461,0),.299,.301,.7,Light,1.1);
        for(int I=0;I<5;I++){
            const bool Thumb=I==4;
            const double Offset=-.33+.22*I;
            const double Curl=Charge*(I==0?.13:.56)+.115*I;
            const auto A=Thumb?At(-.28,-.01,0):At(Offset,.485,.03);
            const auto B=Thumb?At(-.58,.24-.13*Charge,.015):At(Offset*1.15,.97-.32*Curl,.11);
            const auto C=Thumb?At(-.71+.12*Charge,.52,-.04):At(Offset*1.2,1.27-.55*Curl,.09-.18*Curl);
            const auto D=I==0?Finger:Thumb?At(-.68+.24*Charge,.74,-.12):At(Offset*1.2,1.61-.94*Curl,-.03-.26*Curl);
            Band(A,B,.124,.1,1.,Stone,1.34);
            Band(B,C,.101,.087,1.,Stone,1.64);
            Band(C,D,.09,.014,1.,Light,.96);
            Band(FMath::Lerp(A,B,.74),FMath::Lerp(A,B,.88),.112,.108,1.,Accent,1.84);
            Thread(A+Back*(.14*Unit),B+Back*(.12*Unit),.012*Unit,Accent,1.65);
        }
        const auto Jewel=At(0,.121,.249);
        Arc(Jewel,X,Y,Unit*.184,0,Tau,.013*Unit,Accent,2.);
        Gleam(Jewel+Back*(.013*Unit),Unit*(.137+.08*Charge),Light,2.9);
        const double Spin=Time*.98;
        const double Halo=(.19+.226*Charge)*Unit;
        Arc(Finger,X,Y,Halo,Spin,Tau*.78,.013*Unit,Accent,2.4);
        Arc(Finger,X,Y,Halo*1.28,-Spin,Tau*.39,.009*Unit,Light,1.98);
        Gleam(Finger+Back*(.03*Unit),Unit*(.154+Charge*.19),Accent,3.7+Charge);
    }
};



// Terrain is generated as a radial height field and has no physics collision.
// Walk the near ray, then bisect the first sign change against the same samples
// used by the terrain generator. At a missed horizon there is no fallback cast.
bool Pick(const AGenesis& P,FVector Ray,FVector& Hit,FSurfaceSample& Soil)
{
    auto Clearance=[&](double Distance){
        const auto Point=P.EyeMetres+Ray*Distance;
        Soil=P.Sample(Point.GetSafeNormal());
        return Point.Size()-P.Radius()-FMath::Max(Soil.Height+Soil.LakeM,P.WaterLevel(Point));
    };
    double Lo=0.,Gap=P.Altitude;
    for(int K=0;K<55&&Lo<Rules.ReachM;K++){
        double Hi=FMath::Min(Rules.ReachM,Lo+FMath::Clamp(Gap*.64,.29,12.));
        Gap=Clearance(Hi);
        if(Gap<=0.){
            for(int J=0;J<11;J++){
                const double Mid=(Lo+Hi)*.5;
                if(Clearance(Mid)>0)Lo=Mid;
                else Hi=Mid;
            }
            Clearance(Hi);
            Hit=P.EyeMetres+Ray*Hi;
            return true;
        }
        Lo=Hi;
    }
    return false;
}

void Release(AGenesis& P)
{
    FTouch& B=P.Blessing;
    B.Casts.RemoveAll([&](const FImpulse& C){return C.Start>B.Seconds;});
    if(B.Casts.Num()>=Rules.CastLimit)B.Casts.RemoveAt(0,1,EAllowShrinking::No);
    auto& C=B.Casts.AddDefaulted_GetRef();
    C.Origin=B.Target;C.Start=B.Seconds;C.Power=.38+.62*B.Charge;
    C.RadiusM=FMath::Lerp(Rules.MinRadiusM,Rules.MaxRadiusM,B.Charge);
    C.Water=B.Water;
    if(P.Plot&&P.Altitude<=Biosphere::Web.ActiveHeightM){
        C.HydrateTick=P.Plot->Now.Ticks+1;
        C.LocalPlot=P.Plot;
    }
    if(!B.Fertile)return;
    const auto Up=C.Origin.GetSafeNormal();
    const auto Tangent=(Up^FVector(.004,.31,.59)).GetSafeNormal(UE_SMALL_NUMBER,P.East);
    const int Count=FMath::RoundToInt(Rules.ShootLimit*C.Power);
    FRandomStream R(P.Seed^int32(GetTypeHash(Up)));
    C.Shoots.Reserve(Count);
    for(int I=0;I<Count;I++){
        // Fibonacci packing seeds an irregular rosette in the real soil.
        const auto Out=Tangent.RotateAngleAxis(137.507764*I+R.FRandRange(-12.f,12.f),Up);
        const double Reach=FMath::Sqrt((I+R.FRand())/double(Count));
        const auto D=(C.Origin+Out*(Reach*C.RadiusM)).GetSafeNormal();
        const auto S=P.Sample(D);
        if(!S.Habitat().Food||S.Freshwater()||S.Height<=P.Reading.Tide)continue;
        const auto Base=D*(P.Radius()+S.Height);
        if(P.Plot&&P.Plot->Blocks.ContainsByPredicate([&](const FSphere& Block){
            return FVector::DistSquared(Block.Center,Base)<FMath::Square(Block.W+.08);
        }))continue;
        const double Height=R.FRandRange(.41f,1.41f)*(.61+.64*S.Rain)*(.85+.15*C.Power);
        C.Shoots.Add(FSprout{Base,Out,Reach,Height,S.Habitat().Leaves,Blossoms[R.RandRange(0,UE_ARRAY_COUNT(Blossoms)-1)]});
    }
}

void Fireflies(const AGenesis& P,FWeave& W,FVector Origin,double Radius,double Age,bool Water,bool Gathering)
{
    const auto D=Origin.GetSafeNormal();
    const auto A=FVector::VectorPlaneProject(W.Right,D).GetSafeNormal(UE_SMALL_NUMBER,P.East);
    const auto B=D^A;
    const auto Tint=Water?Frost:Milk;
    const double T=Age/Rules.SparkSeconds;
    const double Phase=(P.ReducedMotion?.29:1.)*W.Time;
    for(int J=0;J<Rules.Fireflies;J++){
        const double Index=FMath::Frac(J*.618033989);
        const double Slide=Gathering?FMath::Frac(Phase*.76+Index):FMath::Clamp(T*(1.+.42*Index)-Index*.25,0.,1.);
        const double A0=J*2.39996+Slide*(P.ReducedMotion?.28:1.72);
        const double H=Gathering?.27+.48*(1.-Slide):.13+.37*Index;
        const double R=Gathering?(1.-Slide):Slide*(.41+Index*.82);
        const double Lift=Gathering?H*(1.-Slide):Slide*H+.09*FMath::Sin(Slide*UE_DOUBLE_PI);
        const auto At=Origin-P.EyeMetres+D*(.05+Radius*Lift)
            +(A*FMath::Cos(A0)+B*FMath::Sin(A0))*(R*Radius);
        const double Fade=FMath::Sin(Slide*UE_DOUBLE_PI);
        W.Gleam(At,Radius*(.007+.013*Index)*Fade,J%4?Tint:Mint,1.6+2.8*Fade);
    }
}

void LightGround(AGenesis& P,FVector At,double Radius,double Phase,double Power)
{
    if(!P.Air)return;
    const auto Q=Power>0.?(At-P.EyeMetres)/Radius:FVector::ZeroVector;
    P.Air->SetVectorParameterValue(TEXT("GracePoint"),FLinearColor(Q.X,Q.Y,Q.Z));
    P.Air->SetVectorParameterValue(TEXT("GraceWave"),FLinearColor(Power>0.?1./Radius:0.,Phase,Power));
}
}
}

bool AGenesis::BeginBlessing()
{
    if(!States.IsValidIndex(ActiveWorld)||InSystem||Inspect>=0||Comparing||Gardening)return false;
    if(Divine)return true;
    const bool Shore=Observatory.View==Aurum::EView::Shore;
    if(Shore){
        // Shore view looks 72 degrees across the slope. Turn downslope
        // and move to the current waterline when the tide is out.
        ReturnFromSky();
        Heading+=108.;
        const FVector N=FVector::VectorPlaneProject(FVector::UpVector,Axis).GetSafeNormal();
        const FVector Seaward=N.RotateAngleAxis(Heading,Axis);
        const auto Start=Axis;
        for(int Step=0;Step<=40;Step++){
            const auto D=(Start+Seaward*(Step*4./Radius())).GetSafeNormal();
            if(Sample(D).Height<Reading.Tide-.06){Axis=D;break;}
        }
    }
    const bool High=Altitude>Grace::Rules.ReframeAboveM;
    if(High){
        if(Forest&&Forest->First>=0)Axis=Forest->Direction(Forest->First);
        else if(Sample(HomeAxis).Habitat().Food)Axis=HomeAxis;
        else WatchHabitat(TEXT("wildlife"));
    }
    Flying=false;FilmTime=0.;Ascending=true;Summit=FVector::ZeroVector;
    if(High)Heading=0.;
    Altitude=Requested=FMath::Max(FloorMetres,Grace::Rules.ViewHeightM);
    if(Shore)Heading-=Coast::Rules.CrossShoreTurnDeg;
    PitchOffset=(Shore?Coast::Rules.ShorePitchDeg:Grace::Rules.ViewPitchDeg)-BasePitch();
    Refresh();
    Blessing=Grace::FTouch{};
    Divine=true;
    TickBlessing(0.,FVector2D(.5,.5),false);
    return true;
}

void AGenesis::EndBlessing()
{
    Divine=false;
    Blessing=Grace::FTouch{};
    if(GraceMesh)GraceMesh->SetVisibility(false);
    Grace::LightGround(*this,FVector::ZeroVector,1.,0.,0.);
}

void AGenesis::TickBlessing(double Dt,FVector2D Cursor,bool Held)
{
    using namespace Grace;
    if(!Divine||!Camera)return;
    int Width=0,Height=0;
    GetWorld()->GetFirstPlayerController()->GetViewportSize(Width,Height);
    const double Aspect=Height>0&&Width>0?double(Width)/Height:16./9.;
    const auto Orientation=Camera->GetActorQuat();
    const auto Forward=Orientation.GetAxisX(),Right=Orientation.GetAxisY(),Up=Orientation.GetAxisZ();
    const double Lens=FMath::Tan(FMath::DegreesToRadians(double(Camera->GetCameraComponent()->FieldOfView)*.5));
    const FVector Ray=(Forward+Right*((2.*Cursor.X-1.)*Lens)+Up*((1.-2.*Cursor.Y)*Lens/Aspect)).GetSafeNormal();
    auto& B=Blessing;
    FSurfaceSample Soil;
    const bool OnScreen=Cursor.X>=0.&&Cursor.X<=1.&&Cursor.Y>=0.&&Cursor.Y<=1.;
    B.Valid=OnScreen&&Pick(*this,Ray,B.Target,Soil);
    B.Water=B.Valid&&(Soil.Freshwater()||(Soil.Height<=WaterLevel(B.Target)&&TerrainUV(Soil)<1.5));
    B.Fertile=B.Valid&&!B.Water&&Soil.Habitat().Food;
    const double Step=ClockPaused?0.:FMath::Clamp(Dt,0.,.1);
    B.Seconds=FMath::Max(0.,B.Seconds+TimeRate*Step);
    const bool Receiving=B.Valid&&!ClockPaused&&TimeRate>0;
    if(!Held&&B.Held&&Receiving)Release(*this);
    UpdateSurf();
    B.Held=Held&&Receiving;
    B.Charge=B.Held?FMath::Min(1.,B.Charge+Step/Rules.ChargeSeconds):0.;
    B.Flowers=0;
    const bool Render=FApp::CanEverRender();
    FWeave Weave;
    Weave.Time=ReducedMotion?0.:B.Seconds;
    Weave.Back=-Forward;Weave.Right=Right;Weave.Up=Up;
    const double Scale=Rules.CursorDepthM*Lens*2./FMath::Max(1.,Aspect)*Rules.PalmSpan;
    if(Render&&OnScreen)Weave.Hand(Ray*Rules.CursorDepthM,Scale,B.Charge,B.Valid,B.Water);
    if(Render&&B.Valid){
        const double Radius=FMath::Lerp(Rules.MinRadiusM,Rules.MaxRadiusM,B.Charge);
        const double Beam=B.Held?.18+.43*B.Charge:.07;
        LightGround(*this,B.Target,Radius,B.Held?.12+.88*B.Charge:.12,Beam);
        if(B.Held)Fireflies(*this,Weave,B.Target,Radius,0.,B.Water,true);
    }else if(Render)LightGround(*this,FVector::ZeroVector,1.,0.,0.);
    bool Lit=false;
    int Drawn=0;
    for(int I=B.Casts.Num()-1;I>=0&&Drawn<Rules.DisplayLimit;--I){
        const auto& C=B.Casts[I];
        const double Age=B.Seconds-C.Start;
        if(Age<0.||Age>=Rules.BloomSeconds||FVector::Dist(EyeMetres,C.Origin)>Rules.ReachM*1.6)continue;
        ++Drawn;
        if(Render&&Age<Rules.SparkSeconds)Fireflies(*this,Weave,C.Origin,C.RadiusM,Age,C.Water,false);
        if(Render&&!Lit&&Age<Rules.WaveSeconds){
            const double Phase=Age/Rules.WaveSeconds;
            LightGround(*this,C.Origin,C.RadiusM,Phase,C.Power*(1.-FMath::SmoothStep(.68,1.,Phase)));
            Lit=true;
        }
        const double Fade=1.-FMath::SmoothStep(.77,1.,Age/Rules.BloomSeconds);
        for(const auto& Bud:C.Shoots){
            const double Since=Age-Bud.Reach*Rules.WaveSeconds;
            if(Since<=0.||Bud.Base.Size()<Radius()+Reading.Tide)continue;
            if(Render)Weave.Flower(Bud,EyeMetres,Since,FMath::SmoothStep(0.,Rules.PetalSeconds,Since),Fade);
            ++B.Flowers;
        }
    }
    if(!Render)return;
    if(Weave.Points.IsEmpty()){
        if(GraceMesh)GraceMesh->SetVisibility(false);
        return;
    }
    if(!GraceMesh)GraceMesh=Acquire();
    GraceMesh->SetVisibility(true);
    GraceMesh->SetWorldTransform(FTransform(FQuat::Identity,FVector::ZeroVector,FVector(DrawScale)));
    GraceMesh->CreateMeshSection(0,Weave.Points,Weave.Indices,Weave.Normals,Weave.UVs,Weave.Colors,{},false);
}


// The water and the gesture share the existing miracle batch. Project
// crown proxies through a reflected eye onto the horizontal liquid plane.
// Metres in the same tangent frame as the water and its mirrored canopy.
// Normals are evaluated here because the miracle channel carries unlit color.
static void DrawWalker(Grace::FWeave& W,const AGenesis& Planet,int Index)
{
    using namespace Primordial;
    const auto& Patch=*Planet.Forest->Now.Samples[Index];
    const auto& A=Patch.Life.Native.Animal;
    if(!A.Visible()||Planet.Altitude>Botany::Lakes.CameraBackM*2.)return;
    const auto Pose=Planet.ShorePose(Index);
    const FGrowingSkin G(A);
    const auto& M=A.Motion;
    const auto Z=Pose.Up;
    const auto X=FVector::VectorPlaneProject(Pose.Forward,Z).GetSafeNormal();
    const auto Y=Z^X;
    const FVector Floor=Pose.Footing-Planet.EyeMetres;
    const double L=M.LengthM;
    const double Phase=Planet.ReducedMotion?0.:A.Clock+Patch.Debt;
    const double Cycle=M.DistanceM*13.+Phase*.057;
    const bool Swim=Pose.WaterM>0&&M.HeightM==0;
    const bool Flap=M.Gait==EGait::Fly;
    const bool Flying=M.HeightM>0.;
    const double Unit=L/(228.*G.Length+79.*G.Spine[0].Span+.64*TrunkRadius(G,G.Count-1));
    const double BackHeight=L*(Swim?.092:.204)+M.HeightM;
    const FVector Center=Floor+Z*(BackHeight+L*.015*FMath::Sin(Cycle*2));
    using C=FLinearColor;
    const C Hue=BodyColor(A,G),Tip=BodyAccent(A,G),Ivory(.96f,1.f,.89f),Deep(.006f,.009f,.039f);
    const C Light=FMath::Lerp(Hue,Ivory,.47f),Shade=FMath::Lerp(Hue,Deep,.78f);
    const C Stripe=FMath::Lerp(Shade,C(.005f,.106f,.135f),.54f);
    const C Veil=FMath::Lerp(Tip,C(.026f,.51f,.84f),.56f);
    const FVector Sun=(Z-X*.28-Y*.55).GetSafeNormal();
    auto Knot=[&](FVector Q,FVector N,C Col,double Bright){
        const double Lum=.26+.88*FMath::Max(0.,N|Sun)+.14*FMath::Max(0.,N|Z);
        const double Gloss=.39*FMath::Pow(FMath::Max(0.,N|((Sun+W.Back).GetSafeNormal())),24.);
        return W.Knot(Q,(Col*Lum+Ivory*Gloss).ToFColor(false),Bright);
    };
    // Tapered, articulated limbs and veins.
    auto Link=[&](FVector U,FVector V,double RU,double RV,C Paint,C End){
        const FVector D=(V-U).GetSafeNormal();
        FVector Axis,Other;
        D.FindBestAxisVectors(Axis,Other);
        for(int K=0;K<=9;K++){
            const double T=K*2.*UE_DOUBLE_PI/9.;
            const FVector N=Axis*FMath::Cos(T)+Other*FMath::Sin(T);
            int J=Knot(U+N*RU,N,Paint,1.);
            Knot(V+N*RV,N,End,1.);
            if(K)W.Quad(J-2,J-1,J+1,J);
        }
    };
    auto Oval=[&](FVector Q,double RX,double RY,double RZ,C Paint,double Glow=1.){
        constexpr int Sides=14;
        for(int K=0;K<=9;K++){
            const double T=UE_DOUBLE_PI*(K/9.-.5);
            for(int J=0;J<=Sides;J++){
                const double Arc=2.*UE_DOUBLE_PI*J/Sides;
                const FVector Around=X*FMath::Cos(Arc)+Y*FMath::Sin(Arc);
                const FVector N=Around*FMath::Cos(T)+Z*FMath::Sin(T);
                const FVector Offset=(X*(RX*FMath::Cos(Arc))+Y*(RY*FMath::Sin(Arc)))*FMath::Cos(T)+Z*(RZ*FMath::Sin(T));
                const int End=Knot(Q+Offset,N,Paint,Glow);
                if(K&&J)W.Quad(End-2-Sides,End-1-Sides,End,End-1);
            }
        }
    };
    // A bowed membrane with a thick leading edge.
    auto Fin=[&](FVector Root,FVector End,FVector Across,double Bow,C BaseColor,C EndColor){
        const FVector D=End-Root;
        const FVector N=(D^Across).GetSafeNormal();
        const FVector FaceNormal=(N|Z)>0?N:-N;
        FVector Prev=Root;
        int LastStrip=INDEX_NONE;
        for(int K=0;K<=12;K++){
            const float U=K/12.f;
            const double Arch=FMath::Sin(UE_DOUBLE_PI*U);
            const FVector Mid=Root+D*U+Z*(Bow*Arch);
            const FVector Half=Across*Arch;
            const C Dye=FMath::Lerp(BaseColor,EndColor,U);
            const int Start=Knot(Mid-Half,FaceNormal,Dye,.71);
            Knot(Mid+FaceNormal*(.025*L*Arch),FaceNormal,Dye,1.24);
            Knot(Mid+Half,FaceNormal,Dye,1.);
            if(K){
                W.Quad(LastStrip,LastStrip+1,Start+1,Start);
                W.Quad(LastStrip+1,LastStrip+2,Start+2,Start+1);
                Link(Prev,Mid+Half,L*.005,L*.005,Light,EndColor);
            }
            LastStrip=Start;
            Prev=Mid+Half;
        }
    };
    auto OnGround=[&](FVector Q){
        const FVector D=(Q+Planet.EyeMetres).GetSafeNormal();
        const double H=Planet.Sample(D).SurfaceHeight();
        return D*(Planet.Radius()+H+.018)-Planet.EyeMetres;
    };
    if(Swim){
        for(int K=0;K<3;K++){
            const double F=FMath::Frac(Phase*.032+K/3.);
            W.Arc(Floor-X*L*F*.28+Z*.028,X,Y,L*(.27+.46*F),.62,4.97,L*.006,FColor(67,208,208),1.-F*.8);
        }
    }else{
        const int Core=W.Knot(OnGround(Floor),FColor(27,23,29),.43);
        for(int K=0;K<=32;K++){
            const double R=K*UE_DOUBLE_PI/16.;
            int Ring=W.Knot(OnGround(Floor+L*(X*.43*FMath::Cos(R)+Y*.205*FMath::Sin(R))),FColor(78,68,48),.74);
            if(K)W.Face(Core,Ring-1,Ring);
        }
    }
    FVector Nodes[FBodyRules::MaxSegments];
    double Width[FBodyRules::MaxSegments];
    constexpr int Cuts=24;
    for(int I=0;I<G.Count;I++){
        const double U=G.Axis[I];
        Nodes[I]=Center+X*(TrunkX(G,I)*Unit)+Y*((Swim?.055:.014)*L*(1.-U)*FMath::Sin(Cycle+U*5));
        Width[I]=TrunkRadius(G,I)*Unit*.78;
        for(int K=0;K<=Cuts;K++){
            const double R=K*2.*UE_DOUBLE_PI/Cuts;
            const FVector N=Y*FMath::Cos(R)+Z*FMath::Sin(R);
            const FVector Q=Nodes[I]+(Y*FMath::Cos(R)+Z*.67*FMath::Sin(R))*Width[I];
            const int End=Knot(Q,N,Hue,.94+.11*FMath::Sin(3.*R));
            if(K&&I)W.Quad(End-2-Cuts,End-1-Cuts,End,End-1);
        }
    }
    const auto Tail=Nodes[0],Head=Nodes[G.Count-1];
    const double Crown=Width[G.Count-1];
    Oval(Tail,Width[0]*.61,Width[0],Width[0]*.67,Shade);
    Oval(Head,Crown*.76,Crown,Crown*.67,Hue);
    for(int K=0;K<G.Tail;K++){
        const double Fan=G.Fan[K];
        const auto End=Tail+Unit*G.TailSpan[K]*(-X*(79*G.Spine[0].Span)+Y*(Fan*(19+49*G.Sweep)+17*FMath::Sin(Cycle))-Z*5);
        Fin(Tail,End,Y*Unit*G.TailSpan[K]*(G.Tail==1?23.:13.),L*.035*G.TailSpan[K],Shade,Tip);
    }
    for(int I=0;I<G.Count;I++){
        const auto& Site=G.Spine[I];
        const auto N=Nodes[I];
        const double R=Width[I];
        const double Scale=L/G.Count;
        const double Plate=Site.Bears(EPart::Shell)?A.Expression(EPart::Shell):0.;
        if(Plate>.001){
            Oval(N+Z*(R*.49),Scale*.64*Plate,R*.94*Plate,R*.29*Plate,Stripe);
            Oval(N+Z*(R*.54),Scale*.54*Plate,R*.92*Plate,R*.28*Plate,FMath::Lerp(Hue,Veil,.42f));
        }
        if(I+1<G.Count){
            const double Radius=R*.071;
            Oval(N+Z*(R*(.68+.13*Plate)),Scale*.24,Radius,Radius,Tip,1.17);
        }
        for(int S:{-1,1}){
            const FVector Out=Y*S;
            const auto Root=N+Out*(R*.72);
            const double Step=Cycle+I*2.34+(S==1?UE_DOUBLE_PI:0.);
            const double Forward=FMath::Cos(Step);
            if(G.Coat>.01){
                for(int K=0;K<6;K++){
                    const auto BaseFur=N+Out*R*.87+Z*R*.18-X*Scale*(K/6.);
                    const auto End=BaseFur+G.Coat*L*(Out*(.093-.008*K)+Z*.075-X*.082);
                    Link(BaseFur,End,L*.023*G.Coat,L*.005*G.Coat,Hue,Light);
                }
            }
            const double Leg=A.Expression(EPart::Foot);
            if(Site.Bears(EPart::Foot)&&Leg>.001){
                const FVector Hip=Root-Z*(R*.26);
                const double Limb=L*Leg;
                const double Reach=Limb*.155*Site.Span;
                const FVector Joint=Hip+Out*Reach-X*(Limb*.066)+Z*(Limb*.032);
                FVector Foot=Joint+X*(Limb*(.08+Forward*.098))+Out*(Reach*.45);
                if(!Swim&&!Flying)Foot=OnGround(Foot)+Z*L*(.018+TravelLaw.StepHeight*FMath::Max(0.,FMath::Sin(Step)));
                else Foot+=-X*(.12*Limb)-Z*(.094*Limb);
                Link(Hip,Joint,.038*Limb,.026*Limb,Shade,Hue);
                Oval(Joint,Limb*.029,Limb*.029,Limb*.029,Tip);
                Link(Joint,Foot,Limb*.024,Limb*.016,Hue,Light);
                Oval(Foot,Limb*.048,Limb*.028,Limb*.018,Tip);
            }
            const double Web=FMath::Max(Site.Bears(EPart::Fin)?A.Expression(EPart::Fin):0.,
                Site.Bears(EPart::Sail)?A.Expression(EPart::Sail):0.);
            if(Web>.001){
                const double Wing=Flap?.85*FMath::Sin(Phase*.91-I*.33):Swim?.26*Forward:.39+.09*Forward;
                const double Span=Unit*Web*Site.Span*G.FinLength*(Flap?156:91);
                const FVector Socket=Root+Z*(R*.27);
                const FVector End=Socket+(Out*FMath::Cos(Wing)+Z*FMath::Sin(Wing))*Span-X*(G.Sweep*Span);
                Fin(Socket,End,X*(.246*Span*G.FinBreadth),.12*Span,Stripe,Veil);
                Fin(Socket,End,X*(.052*Span),.156*Span,Veil,Tip);
            }
            if(Site.Bears(EPart::Eye)&&A.Expression(EPart::Eye)>.001){
                const double Rad=Unit*A.Expression(EPart::Eye)*(5.4+10.*Site.Span)*G.Lens;
                const FVector Look=(X*.55+Out*.82+Z*.47).GetSafeNormal();
                const auto Eye=N+Out*(R*.85)+Z*(R*.465);
                Oval(Eye,Rad*1.15,Rad*1.15,Rad*1.15,Light);
                Oval(Eye+Look*Rad*.39,Rad,Rad,Rad,Stripe);
                Oval(Eye+Look*Rad*.74,Rad*(.28+.48*G.Pupil),Rad*.76,Rad*.76,Deep);
                Oval(Eye+Look*Rad*1.38+Z*Rad*.27,Rad*.255,Rad*.255,Rad*.255,Ivory,1.7);
            }
            if(Site.Bears(EPart::Field)||G.Mark==1){
                const double Bulb=Unit*(Site.Bears(EPart::Field)?5.:3.);
                Oval(N+Out*(R*.44)+Z*(R*.62),Bulb,Bulb,Bulb,Tip,1.62);
            }
        }
    }
    for(int S:{-1,1}){
        const auto Cheek=Head+(Y*S*.48+X*.59)*Crown;
        for(int J=0;J<4;J++){
            const double Arc=.3+J*.25;
            const FVector Spot=Head+Crown*(X*(.52*FMath::Cos(Arc))+Y*(S*.67*FMath::Sin(Arc))+Z*.49);
            const double Dot=Crown*(.041+.015*J);
            Oval(Spot,Dot,Dot,Dot,J%2?Stripe:Light);
        }
        const auto TipPoint=Cheek+Unit*G.Feeler*(X*38+Y*S*29+Z*(28+7*FMath::Sin(Cycle)));
        for(int J=1;J<=5;J++){
            const auto Twig=FMath::Lerp(Cheek,TipPoint,J/6.);
            Link(Twig,Twig+(Y*S+Z*.32)*(Unit*G.Fringe*G.Fringe*(21-J)),Unit*1.6,Unit*.5,Light,Tip);
        }
        Link(Cheek,TipPoint,3*Unit,Unit,Shade,Light);
        Oval(TipPoint,4*Unit,4*Unit,4*Unit,Tip,1.72);
        if(A.Has(EPart::Jaw)||A.Has(EPart::Rasp)){
            const auto Mouth=Head+X*(Crown*.67)+Y*(S*Unit*9)-Z*(Crown*.25);
            const double Bite=Unit*FMath::Max(A.Expression(EPart::Jaw),A.Expression(EPart::Rasp));
            const auto End=Mouth+Bite*(X*(44*G.Claw)+Y*S*(9+5*FMath::Cos(Cycle)));
            Link(Mouth,End,Bite*11,Bite*(A.Has(EPart::Jaw)?1:7),Shade,Tip);
        }
    }
}

void AGenesis::RenderLake(int Site,TConstArrayView<FVector> Trees)
{
    using namespace Grace;
    using Botany::Lakes;
    if(!FApp::CanEverRender()||!Camera)return;
    const bool Active=Gardening&&GardenView==Botany::EView::Lake;
    const auto& S=Forest->Now.Reservoir;
    const auto Pose=Camera->GetActorQuat();
    FWeave W;
    W.Right=Pose.GetAxisY();W.Up=Pose.GetAxisZ();W.Back=-Pose.GetAxisX();
    W.Time=ReducedMotion?0.:LakeTime;
    const double Time=W.Time;
    const auto Finger=(-W.Back+W.Right*.19+W.Up*.17)*Rules.CursorDepthM;
    const double Held=FMath::Clamp(S.Held/Lakes.CapacityM3(),0.,1.);
    if(Active&&(!WatchTrail||WaterGesture||Held>UE_SMALL_NUMBER)){
        W.Hand(Finger,.046,Held,true,true);
        if(Held>0.){
            const auto Orb=Finger-W.Right*.068+W.Up*.044;
            const double Size=.044*FMath::Pow(Held,1./3.);
            // Layer the silhouette, rippling meniscus and glint at palm scale.
            const int Core=W.Knot(Orb,FColor(3,32,151),.79);
            for(int J=0;J<48;J++){
                const double A=J*Tau/48.;
                const double Rise=FMath::Sin(A);
                const FVector Edge=W.Right*FMath::Cos(A)+W.Up*Rise;
                const double Shape=.89+.036*FMath::Sin(3.*A+Time*2.)+.02*FMath::Sin(7.*A-Time*3.);
                W.Knot(Orb+Edge*(Size*Shape),Rise>0?Frost:Mint,1.29-.49*Rise);
                W.Face(Core,Core+1+J,Core+1+(J+1)%48);
            }
            for(int K=0;K<4;K++){
                const double Angle=Time*.8+K*1.6;
                const auto Tangent=W.Up*FMath::Sin(Angle)+W.Right*FMath::Cos(Angle);
                const auto Plane=(W.Back*.94+(Tangent^W.Back)*.34).GetSafeNormal();
                W.Arc(Orb,Tangent,Plane,Size*(.89+.04*K),Time*1.13+K,4.6,Size*.022,K%2?Frost:Mint,1.86);
            }
            W.Gleam(Orb+(W.Back-W.Right*.41+W.Up*.42)*Size,Size*.39,Milk,2.3);
        }
        // Keep the gauntlet outside the near clip plane during log-scale travel.
        for(auto& Point:W.Points)Point*=FMath::Max(1.,100./DrawScale);
    }
    if(Site>=0&&Altitude<3500.){
        const auto& Pond=Forest->Pools[Site];
        const double Depth=S.Depth(Site);
        const FVector Normal=Pond.Centre;
        const FVector Water=Normal*(Radius()+Pond.RimM-Lakes.DepthM+Depth);
        const FVector Eye=EyeMetres-Water;
        const double Span=2.6*Lakes.RadiusM;
        if(Depth>.001){
            const int N=Lakes.MirrorSize;
            if(!ReflectionMap){
                ReflectionMap=UTexture2D::CreateTransient(N,N,PF_B8G8R8A8);
                ReflectionMap->SRGB=false;
                ReflectionMap->NeverStream=true;
                ReflectionMap->Filter=TF_Bilinear;
                ReflectionMap->AddressX=ReflectionMap->AddressY=TA_Clamp;
                ReflectionMap->UpdateResource();
            }
            auto* Marks=new FColor[N*N];
            FMemory::Memzero(Marks,N*N*sizeof(FColor));

            const double Height=Eye|Normal;
            auto Dot=[&](FVector Tip,double Size,bool Trunk){
                const double Above=Tip|Normal;
                if(Above<=0||Height<=0)return;
                const double T=Height/(Height+Above);
                const FVector Land=FMath::Lerp(Eye,Tip,T);
                const double X=N*(.5+(Land|Pond.Across)/Span);
                const double Y=N*(.5+(Land|Pond.Along)/Span);
                const double R=FMath::Max(.7,N*Size*T/Span);
                for(int J=FMath::Max(0,int(Y-R));J<=FMath::Min(N-1,int(Y+R));J++)
                for(int I=FMath::Max(0,int(X-R));I<=FMath::Min(N-1,int(X+R));I++){
                    if(FMath::Square(I-X)+FMath::Square(J-Y)>R*R)continue;
                    Marks[J*N+I]=FColor(255,Trunk?14:125,0);
                }
            };
            for(const FVector& V:Trees){
                const FVector Tip=V-Water;
                const double H=Tip|Normal;
                if(H<=0)continue;
                for(int K=0;K<=25;K++)Dot(Tip-Normal*(H*K/26.),Lakes.MarkerWidthM,true);
                Dot(Tip,3.25,false);
                Dot(Tip+Normal*1.45,2.1,false);
                Dot(Tip+Pond.Across*1.95-Normal,1.9,false);
                Dot(Tip-Pond.Across*1.86-Normal*.75,2.15,false);
            }
            static const FUpdateTextureRegion2D Region(0,0,0,0,Lakes.MirrorSize,Lakes.MirrorSize);
            ReflectionMap->UpdateTextureRegions(0,1,&Region,N*sizeof(*Marks),sizeof(*Marks),reinterpret_cast<uint8*>(Marks),
                [](uint8* Pixels,const FUpdateTextureRegion2D*){delete[] reinterpret_cast<FColor*>(Pixels);});
            Air->SetTextureParameterValue(TEXT("Shallows"),ReflectionMap);
            Air->SetVectorParameterValue(TEXT("Swash"),FLinearColor(Time,Depth,Active?WaterGesture:0));
            // Floating mats share the water mesh and the actual shoreline. Keep the
            // pattern anchored to the basin while the camera crosses scales.
            if(const auto& Patch=Forest->Now.Samples[Site];Patch&&Patch->Mat>0.&&Altitude<900.){
                FRandomStream Pattern(Patch->Seed);
                const auto Diet=Patch->Life.Native.Shares();
                const auto Mix=Patch->Life.Native.Exchange.PlantMix();
                const double Film=Patch->Mat;
                const bool HasSwimmer=Patch->Life.Native.Animal.Visible();
                const FVector Wake=HasSwimmer?ShorePose(Site).Footing-EyeMetres:FVector::ZeroVector;
                const double Wet=FMath::Sqrt(Depth/Lakes.DepthM)*Lakes.RadiusM;
                const FColor Edge(5,66,58);
                for(int J=0;J<Primordial::PondRules.Rafts;J++){
                    const double Distance=Pattern.FRand(),Swirl=Pattern.FRand(),Turn=Pattern.FRand()*Tau;
                    const double Threshold=Pattern.FRand();
                    if(Threshold>Film)continue;
                    const double Angle=J%5*Tau*.2+Distance*2.1+.74*Swirl+.32*FMath::Sin(Distance*13+Pond.Phase+J%5);
                    const double Radial=(.07+.81*Distance)*Wet*Pond.Shape(Angle);
                    const FVector Flow=Pond.Across*FMath::Cos(Angle)+Pond.Along*(Lakes.WidthRatio*FMath::Sin(Angle));
                    const FVector Curl=Pond.Along*(Lakes.WidthRatio*FMath::Cos(Angle))-Pond.Across*FMath::Sin(Angle);
                    const FVector Hub=Flow*Radial-Eye+Normal*(.036+.018*Swirl);
                    const double Extent=Wet*(.023+.088*Swirl)*FMath::SmoothStep(0.,.15,Film-Threshold);
                    const double Luma=.73+.13*FMath::Sin(Turn+Time*.35);
                    const double Clearance=HasSwimmer?(Hub-Wake).Size()-Patch->Life.Native.Animal.Motion.LengthM*.62:Wet;
                    FRandomStream Scatter(Patch->Seed^J);
                    const double Bend=.22*FMath::Sin(Turn);
                    // Small overlapping fronds curl along the local flow. The brightest
                    // patches carry tiny gold flecks. Their sites do not shuffle on growth.
                    for(int Lobe=0;Lobe<16;Lobe++){
                        const double D=Scatter.FRand()*2.-1.;
                        const double Offset=.7*(Scatter.FRand()-.5)+Bend*FMath::Square(D);
                        const double Area=Scatter.FRand();
                        const double Tint=Scatter.FRand();
                        const double Size=Extent*(Lobe<4?.26+.41*Area:.032+.14*Area)*
                            FMath::SmoothStep(-Extent,Extent*1.5+.001,Clearance);
                        if(Size<.001)continue;
                        const double Tone=Lobe<4?Luma:Luma+.49;
                        const FColor LeafTone(24+uint8(155*Diet.X+103*Tint),uint8(159+88*Tint),uint8(85+110*Diet.Z-44*Tint));
                        const FColor Heart=Primordial::FoodColor(Mix*.72,FLinearColor(LeafTone)).ToFColorSRGB();
                        const FVector Origin=Hub+Extent*(Curl*D+Flow*Offset)+Normal*(.002*Lobe);
                        const int Start=W.Knot(Origin,Heart,Tone);
                        for(int K=0;K<=11;K++){
                            const double Phase=Tau*K/11.;
                            const auto Rim=(Flow*(FMath::Sin(Phase)*.52+Bend*FMath::Cos(Phase))+Curl*FMath::Cos(Phase))*
                                (Size*(1.+.19*FMath::Sin(3*Phase+Turn)+.14*FMath::Sin(4*Phase+Lobe)));
                            const int End=W.Knot(Origin+Rim,Lobe<4?Edge:Heart,Lobe<4?Luma:.57);
                            if(K)W.Face(Start,End-1,End);
                        }
                        if(Tint>.81&&Lobe>4)W.Gleam(Origin+Normal*.05,Size*.62,Milk,1.7);
                    }
                }
            }
            const int First=W.Points.Num();
            for(int J=0;J<=Lakes.Rings;J++){
                const double R=J/double(Lakes.Rings);
                const double Scale=FMath::Sqrt(Depth/Lakes.DepthM)*Lakes.RadiusM*R*1.012;
                for(int I=0;I<Lakes.Segments;I++){
                    const double A=I*Tau/Lakes.Segments;
                    const double U=Scale*Pond.Shape(A)*FMath::Cos(A);
                    const double V=Scale*Pond.Shape(A)*FMath::Sin(A)*Lakes.WidthRatio;
                    const FVector Q=Pond.Across*U+Pond.Along*V;
                    const int K=W.Knot(Q-Eye,FColor(uint8(255*R*R),0,0),0.);
                    W.UVs[K]=FVector2D(5.5+U/Span,.5+V/Span);
                    W.Normals[K]=Normal;
                    if(J){
                        const int Next=I==Lakes.Segments-1?First+J*Lakes.Segments:K+1;
                        W.Quad(K-Lakes.Segments,K,Next,Next-Lakes.Segments);
                    }
                }
            }
        }
        if(Forest->Now.Samples[Site]&&Depth>Primordial::PondRules.WetDepthM)DrawWalker(W,*this,Site);
        if(Active&&WaterGesture&&Crossing==0.&&((WaterGesture>0&&Depth>.001)||(WaterGesture<0&&Held>0.&&Depth<Lakes.DepthM))){
            const FVector Tap=-Eye;
            const FVector Target=Finger*(Eye.Size()*.49/Rules.CursorDepthM);
            for(int K=0;K<4;K++)for(int J=0;J<56;J++){
                const double A=(J+.5)/56.;
                auto Whorl=[&](double T){
                    const double Phase=K*Tau/4.+T*8.+Time*3.*WaterGesture;
                    const double R=(1.-T)*(1.-T)*8.+.34;
                    return FMath::Lerp(Tap,Target,T)+(Pond.Across*FMath::Sin(Phase)+Pond.Along*FMath::Cos(Phase))*R;
                };
                const double Pulse=.5+.5*FMath::Cos(17*A-9*Time*WaterGesture+K*1.3);
                W.Thread(Whorl(A-.009),Whorl(A+.009),.084+Pulse*.128,K%2?Mint:Frost,.45+Pulse*1.73);
                if(Pulse>.96)W.Gleam(Whorl(A),.44,Milk,2.);
            }
        }
    }
    if(W.Points.IsEmpty())return;
    if(!LakeMesh)LakeMesh=Acquire();
    LakeMesh->SetVisibility(true);
    LakeMesh->SetWorldTransform(FTransform(FQuat::Identity,FVector::ZeroVector,FVector(DrawScale)));
    LakeMesh->CreateMeshSection(0,W.Points,W.Indices,W.Normals,W.UVs,W.Colors,{},false);
}
