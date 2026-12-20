#include "WolfLens.h"
#include "Genesis.h"
#include "FirstDay.h"
#include "FloraArt.h"
#include "GameFramework/PlayerController.h"

namespace Biosphere
{
// Slide the camera around a trunk that crosses the line of sight. Return
// with distance travelled so the camera stays still while the clock is paused.
FVector FWolfLens::ClearBoom(const AGenesis& P,FVector Target,FVector Boom)
{
    const auto& Law=WolfViewLaw;
    const double Travel=FVector::Distance(Target,LastTarget)*P.Radius();
    LastTarget=Target;
    DetourDeg=FMath::Sign(DetourDeg)*FMath::Max(0.,FMath::Abs(DetourDeg)-Travel*Law.ReturnDegPerM);
    const double Reach=Boom.Size();
    const auto Ahead=Boom/Reach;
    const auto Side=Target^Ahead;
    struct FShadow{double Left,Right;};
    TArray<FShadow,TInlineAllocator<8>> Shadows;
    for(const auto& Pair:P.Tiles){
        const auto& Tile=Pair.Value;
        if(Tile.Deposits.IsEmpty()||Tile.Deposits[0].Item->Source!=Matter::ESource::Tree)continue;
        for(const auto& B:Tile.Blocks){
            const double Radius=B.W+Law.ClearanceM;
            const auto Delta=B.Center-Target*P.Radius();
            const double X=Delta|Ahead,Y=Delta|Side;
            const double D2=X*X+Y*Y;
            // A boom that clears a trunk can still put the lens inside
            // low branches. Block the arc where its tip enters the crown.
            const auto& Wood=Planet::FloraArt::Wood;
            const double Height=B.W/Wood.TrunkRadiusFraction;
            const double Crown=Height*(Wood.MinWidthFraction+Wood.WidthVariation)+Law.ClearanceM;
            if(D2>FMath::Square(Reach+Crown))continue;
            const double D=FMath::Sqrt(FMath::Max(D2,UE_SMALL_NUMBER));
            double Half=D<=Reach+Radius?FMath::Asin(FMath::Min(1.,Radius/D)):0.;
            if(FMath::Abs(Reach-D)<Crown){
                const double Cos=(D2+Reach*Reach-Crown*Crown)/(2.*Reach*D);
                Half=FMath::Max(Half,FMath::Acos(FMath::Clamp(Cos,-1.,1.)));
            }
            if(Half<=0)continue;
            Half=FMath::RadiansToDegrees(Half);
            const double Mid=FMath::RadiansToDegrees(FMath::Atan2(Y,X));
            Shadows.Add({Mid-Half,Mid+Half});
        }
    }
    // Check the actual moving boom, including trunks that have already
    // passed the neutral sightline. Merge overlapping blocked angles.
    double Left=DetourDeg,Right=DetourDeg;
    for(int Pass=0;Pass<Shadows.Num();Pass++){
        const double Previous=Right-Left;
        for(const auto& S:Shadows)if(S.Left<Right&&S.Right>Left){
            Left=FMath::Min(Left,S.Left);
            Right=FMath::Max(Right,S.Right);
        }
        if(Previous==Right-Left)break;
    }
    if(Left<Right){
        const bool CanLeft=Left>=-Law.MaxDetourDeg,CanRight=Right<=Law.MaxDetourDeg;
        if(CanLeft&&CanRight)DetourDeg=DetourDeg-Left<Right-DetourDeg?Left:Right;
        else if(CanLeft||CanRight)DetourDeg=CanLeft?Left:Right;
        else DetourDeg=FMath::Abs(Left)<Right?-Law.MaxDetourDeg:Law.MaxDetourDeg;
    }
    return Boom.RotateAngleAxis(DetourDeg,Target);
}

void FTrailCensus::CountLiving(const FTrail& Trail,bool Hunter)
{
    *this={};
    for(const auto& A:Trail.Small)if(A.Alive()&&A.Hunter==Hunter){
        ++Count;
        ++Build[Band(A.Trait)];
        ++Stride[Band(A.Stride)];
    }
}

static uint64 TrailIdentity(uint32 Route,const FTrailAnimal& A)
{
    if(A.BirthRoute&&A.BirthId)return (uint64(A.BirthRoute)<<32)|uint32(A.BirthId);
    return (uint64(Route)<<32)|uint32(A.Id);
}

void FTrailScope::Select(const FTrailAnimal& A)
{
    Id=A.Id;
    Birth=TrailIdentity(Route,A);
    Hunter=A.Hunter;
}

void FTrailScope::Resolve(const FRangeMap& Map)
{
    if(!Birth||!Map.Tracks.IsValidIndex(Track)||Slot(Map.Tracks[Track].Life.Trail)>=0)return;
    for(int T=0;T<Map.Tracks.Num();++T){
        const auto& C=Map.Tracks[T];
        for(const auto& A:C.Life.Trail.Small)if(A.Alive()&&TrailIdentity(C.Key,A)==Birth){
            if(T!=Track)EnterRange(Map,T);
            Select(A);
            return;
        }
    }
}

int FTrailScope::Slot(const FTrail& Trail)const
{
    return Trail.Small.IndexOfByPredicate([this](const auto& A){return A.Alive()&&A.Id==Id&&TrailIdentity(Route,A)==Birth;});
}

void FTrailScope::Cycle(const FTrail& Trail,int Direction)
{
    const int N=Trail.Small.Num();
    int Index=Slot(Trail);
    if(Index<0)Index=Direction>0?-1:0;
    for(int I=0;I<N;++I){
        Index=(Index+Direction+N)%N;
        const auto& A=Trail.Small[Index];
        if(A.Alive()&&A.Hunter==Hunter){Select(A);return;}
    }
    Id=0;Birth=0;
}

void FTrailScope::EnterRange(const FRangeMap& Map,int Range)
{
    Track=Range;
    Route=Map.Tracks[Range].Key;
    const auto& Life=Map.Tracks[Range].Life;
    StartStep=Life.Step;
    Opening[0].CountLiving(Life.Trail,false);
    Opening[1].CountLiving(Life.Trail,true);
}

void FTrailScope::Open(const FRangeMap& Map,int Range)
{
    EnterRange(Map,Range);
    const auto& Life=Map.Tracks[Range].Life;
    Hunter=!Opening[0].Count;
    Id=0;
    Cycle(Life.Trail,1);
}

bool FWolfLens::Choose(const FRangeMap& Map,uint64 Key,bool Remember)
{
    FWolfStory Next;
    if(!Key||!Map.WolfStory(Key,Next)){
        Message=TEXT("No record survives");
        return false;
    }
    if(Remember&&Focus&&Focus!=Key){
        if(Back.Num()>=WolfViewLaw.BackLimit)Back.RemoveAt(0,1,EAllowShrinking::No);
        Back.Add(Focus);
    }
    Wolf=FWolfStory{};
    DetourDeg=0.;
    Focus=Key;Step=INDEX_NONE;Cursor=0;Descendants=false;Finding=false;
    Message.Reset();Living.Reset();Children.Reset();
    Update(Map);
    return true;
}

void FWolfLens::Update(const FRangeMap& Map)
{
    const int Now=Map.Tracks[0].Life.Step;
    if(Step==Now&&(!Alive()||Map.WolfKey(Wolf.Track,Wolf.Slot)==Focus))return;
    Scope.Resolve(Map);
    const uint64 Highlight=List().IsValidIndex(Cursor)?List()[Cursor]:0;
    Step=Now;
    const bool WasAlive=Alive();
    if(!Map.WolfStory(Focus,Wolf)){
        Wolf=FWolfStory{};Living.Reset();Children.Reset();Page.Reset();Partial=true;
        Message=TEXT("Earlier record lost");
        return;
    }
    Map.WolfChildren(Focus,Children);
    Map.WolfDescendants(Focus,Living);
    Partial=Map.WolfHistoryPartial();
    if(WasAlive&&!Alive()&&Living.Num())Descendants=true;
    Cursor=FMath::Max(0,List().IndexOfByKey(Highlight));
    ReadPage(Map);
}

void FWolfLens::ReadPage(const FRangeMap& Map)
{
    Page.Reset();
    PageStart=Cursor/WolfViewLaw.Rows*WolfViewLaw.Rows;
    for(int I=PageStart;I<List().Num()&&Page.Num()<WolfViewLaw.Rows;I++)
        Map.WolfStory(List()[I],Page.AddDefaulted_GetRef());
}

static uint64 NextWolf(const FRangeMap& Map,int Track,int Slot,int Direction,bool NextRange,bool Migrant)
{
    const int N=Map.Tracks.Num();
    for(int J=NextRange?1:0;J<=N;J++){
        const int I=(Track+Direction*J+N)%N;
        const auto& Life=Map.Tracks[I].Life;
        const int First=J==0&&Slot>=0?Slot+Direction:Direction>0?0:Life.Wolves.Num()-1;
        for(int K=First;Life.Wolves.IsValidIndex(K);K+=Direction){
            const uint64 Key=Map.WolfKey(I,K);
            if(Key&&(!Migrant||uint32(Key>>32)!=Map.Tracks[I].Key))return Key;
        }
    }
    return 0;
}
}

int AGenesis::FollowedWolfSlot()const
{
    return WolfLens&&WolfLens->Scope.Track==INDEX_NONE?WolfLens->Wolf.Slot:INDEX_NONE;
}

bool AGenesis::WatchWolf(uint64 BirthKey)
{
    using namespace Biosphere;
    if(!Migration||!Migration->Tracks.IsValidIndex(Follow)||Migration->Winter||DayWatch||
       PatientSlot>=0||Migration->Year<=0||!LiveRanges)return false;
    const auto& Map=*Migration;
    if(!BirthKey){
        BirthKey=NextWolf(Map,Follow,INDEX_NONE,1,false,false);
        if(!BirthKey)for(const auto& C:Map.Tracks)if(C.Life.WolfFates.Num()){
            const auto& Id=C.Life.WolfFates.Last().Identity;
            BirthKey=Id.Native?(uint64(Id.Home)<<32)|uint32(Id.Native):(uint64(C.Key)<<32)|uint32(Id.Local);
            break;
        }
    }
    auto Lens=WolfLens?WolfLens:MakeShared<FWolfLens>();
    if(!Lens->Choose(Map,BirthKey))return false;
    if(!WolfLens){
        Lens->PreviousPack=PackView;Lens->PreviousAnnual=AnnualView;Lens->PreviousDescent=Descending;
        Lens->PreviousTrack=Follow;Lens->PreviousAltitude=Altitude;
        WolfLens=Lens;
    }
    AnnualView=false;PackView=true;Descending=false;
    Atlas=EAtlas::Routes;
    Requested=Altitude=FMath::Max(FloorMetres,WolfViewLaw.NearM);
    Light=Poses[ActiveWorld].LocalSun;
    TrackMigration(-1);Refresh();
    return true;
}

void AGenesis::ResolveWolf()
{
    if(!WolfLens||!Migration||Migration->Tracks.IsEmpty())return;
    WolfLens->Update(*Migration);
    const auto& Scope=WolfLens->Scope;
    if(Migration->Tracks.IsValidIndex(Scope.Track)){
        Follow=Picked=Scope.Track;
        return;
    }
    const auto& W=WolfLens->Wolf;
    if(Migration->Tracks.IsValidIndex(W.Track))Follow=Picked=W.Track;
    // No stand-in in a dead animal's slot. Show the last range in survey view.
    if(!WolfLens->Alive())AnnualView=true;
}

bool AGenesis::WolfAction(FKey Input)
{
    using namespace Biosphere;
    if(!WolfLens||!Migration)return false;
    ResolveWolf();
    auto& Lens=*WolfLens;
    auto& Map=*Migration;
    auto& Scope=Lens.Scope;
    if(Input==EKeys::Hyphen||Input==EKeys::Equals){
        if(Lens.Finding||AnnualView)return false;
        Lens.RateIndex=FMath::Clamp(Lens.RateIndex+(Input==EKeys::Equals?1:-1),0,
            int(UE_ARRAY_COUNT(WolfViewLaw.SecondsPerRealSecond))-1);
        return true;
    }
    auto Reframe=[&](){
        Lens.DetourDeg=0.;
        AnnualView=false;Light=Poses[ActiveWorld].LocalSun;
        Requested=Altitude=FMath::Max(FloorMetres,WolfViewLaw.NearM);
        TrackMigration(-1);Refresh();return true;
    };
    if(Scope.Track!=INDEX_NONE){
        const auto& Trail=Map.Tracks[Scope.Track].Life.Trail;
        if(Input==EKeys::Escape||Input==EKeys::E){Scope={};return Reframe();}
        if(Input==EKeys::Tab){Scope.Hunter=!Scope.Hunter;Scope.Id=0;Scope.Cycle(Trail,1);return Reframe();}
        if(Input==EKeys::Left||Input==EKeys::Right){Scope.Cycle(Trail,Input==EKeys::Left?-1:1);return Reframe();}
        if(Input==EKeys::One||Input==EKeys::Two){
            const int Slot=Scope.Slot(Trail);
            if(Slot<0)return false;
            for(const auto& A:Trail.Small)if(A.Alive()&&
                (Input==EKeys::One?A.Id==Trail.Small[Slot].Parent:A.Parent==Scope.Id)){
                Scope.Select(A);return Reframe();
            }
            return false;
        }
        if(Input!=EKeys::SpaceBar&&Input!=EKeys::F&&Input!=EKeys::P&&Input!=EKeys::L)return false;
    }else if(!Lens.Finding&&Input==EKeys::E){
        Scope.Open(Map,Follow);
        return Reframe();
    }
    if(Lens.Finding&&Input==EKeys::Escape){
        Lens.Finding=false;Lens.Message.Reset();return true;
    }
    if(Input==EKeys::Escape||Input==EKeys::L){
        PackView=Lens.PreviousPack;AnnualView=Lens.PreviousAnnual;Descending=Lens.PreviousDescent;
        Follow=Picked=Lens.PreviousTrack;Requested=Altitude=Lens.PreviousAltitude;
        WolfLens.Reset();Light=Poses[ActiveWorld].LocalSun;TrackMigration(-1);Refresh();return true;
    }
    if(Input==EKeys::G){Lens.Finding=true;Lens.Digits.Reset();Lens.Message.Reset();return true;}
    uint64 Target=0;
    bool Remember=true;
    if(Lens.Finding||Input==EKeys::N){
        if(Lens.Finding&&Input!=EKeys::Enter){
            if(Input==EKeys::BackSpace){if(Lens.Digits.Len())Lens.Digits.LeftChopInline(1);return true;}
            if(Input==EKeys::Period){
                if(!Lens.Digits.IsEmpty()&&!Lens.Digits.Contains(TEXT(".")))Lens.Digits+=TEXT(".");
                Lens.Message.Reset();return true;
            }
            const FKey Numbers[]={EKeys::Zero,EKeys::One,EKeys::Two,EKeys::Three,EKeys::Four,EKeys::Five,EKeys::Six,EKeys::Seven,EKeys::Eight,EKeys::Nine};
            for(int I=0;I<UE_ARRAY_COUNT(Numbers);I++)if(Input==Numbers[I]){
                int Dot=INDEX_NONE;
                Lens.Digits.FindChar(TCHAR('.'),Dot);
                if(Lens.Digits.Len()-Dot-1<10)Lens.Digits.AppendChar(TCHAR('0'+I));
                Lens.Message.Reset();return true;
            }
            return false;
        }
        FString Range,Id;
        const bool Exact=Lens.Finding&&Lens.Digits.Split(TEXT("."),&Range,&Id);
        const int64 Home=Exact?FCString::Atoi64(*Range):0;
        if(Exact&&(Home<1||Home>Map.Tracks.Num())){Lens.Message=TEXT("No such birth range");return false;}
        const int64 Number=Lens.Finding?FCString::Atoi64(Exact?*Id:*Lens.Digits):Lens.LastNumber;
        if(Number<=0||Number>MAX_int32){Lens.Message=TEXT("Enter a birth number");return false;}
        const int N=Map.Tracks.Num();
        const int Start=Exact?int(Home-1):Lens.Finding?0:Lens.Wolf.Home+1;
        for(int J=0;J<(Exact?1:N);J++){
            const uint64 Key=(uint64(Map.Tracks[(Start+J)%N].Key)<<32)|uint32(Number);
            FWolfStory Candidate;
            if((Lens.Finding||Key!=Lens.Focus)&&Map.WolfStory(Key,Candidate)){Target=Key;break;}
        }
        if(!Target){Lens.Message=Lens.Finding?TEXT("No matching birth on record"):TEXT("No other match");return false;}
        Lens.LastNumber=Exact?0:uint32(Number);
    }else if(Input==EKeys::Three||Input==EKeys::Four||Input==EKeys::Five||Input==EKeys::Six){
        const int Row=Input==EKeys::Three?0:Input==EKeys::Four?1:Input==EKeys::Five?2:3;
        if(!Lens.Page.IsValidIndex(Row))return false;
        Target=Lens.Page[Row].Key;
    }else if(Input==EKeys::Left||Input==EKeys::Right||Input==EKeys::X||Input==EKeys::M){
        Target=NextWolf(Map,Follow,Lens.Wolf.Slot,Input==EKeys::Left?-1:1,Input==EKeys::X,Input==EKeys::M);
        if(!Target){Lens.Message=Input==EKeys::M?TEXT("No living migrants"):TEXT("No living wolves");return false;}
    }else if(Input==EKeys::B){
        if(!Lens.Back.Num()){Lens.Message=TEXT("At the first selection");return false;}
        Target=Lens.Back.Pop(EAllowShrinking::No);Remember=false;
    }else if(Input==EKeys::One||Input==EKeys::Two){
        Target=Input==EKeys::One?Lens.Wolf.Mother:Lens.Wolf.Sire;
        if(!Target){Lens.Message=TEXT("Parent unknown");return false;}
    }else if(Input==EKeys::Tab){
        Lens.Descendants=!Lens.Descendants;Lens.Cursor=0;Lens.ReadPage(Map);Lens.Message.Reset();return true;
    }else if(Input==EKeys::Up||Input==EKeys::Down||Input==EKeys::Enter){
        const int Count=Lens.List().Num();
        if(!Count){Lens.Message=TEXT("No relatives in this list");return false;}
        if(Input!=EKeys::Enter){
            Lens.Cursor=(Lens.Cursor+Count+(Input==EKeys::Up?-1:1))%Count;
            Lens.ReadPage(Map);Lens.Message.Reset();return true;
        }
        Target=Lens.List()[Lens.Cursor];
    }else if(Input==EKeys::F){
        const int Next=Map.Tracks[Follow].Life.Step+1;
        SetDay(Map.Epoch+Next*Map.Year/Pasture.StepsPerYear,true);
        ClockPaused=true;Lens.Message.Reset();
    }else if(Input==EKeys::T){
        if(!Lens.Alive()||AnnualView)return false;
        const auto& Route=Map.Tracks[Follow];
        const auto& Planet=SolarWorlds[ActiveWorld];
        const double Period=FMath::Abs(Planet.SpinHours)/24.;
        double Best=-DBL_MAX,When=SystemDays;
        for(int I=1;I<=NurseryLaw.SolarSamples;I++){
            const double Date=SystemDays+Period*I/NurseryLaw.SolarSamples;
            const auto Sun=Aurum::Evaluate(Planet,StarMassSolar,Date,Tilts[ActiveWorld]).LocalSun;
            const double Elevation=Sun|Route.At(Route.Progress(*this,Date)*Route.Length());
            if(Elevation>Best){Best=Elevation;When=Date;}
        }
        if(Best<NurseryLaw.Dark){Lens.Message=TEXT("No daylight this rotation");return false;}
        SetDay(When,true);ClockPaused=true;Lens.Message.Reset();
    }else if(Input==EKeys::SpaceBar){
        SetDay(FMath::Max(Map.Through,SystemDays)+Map.Year,true);ClockPaused=true;
        Lens.Message.Reset();
    }else if(Input==EKeys::P){
        ClockPaused=!ClockPaused;
    }else if(Input==EKeys::U){
        if(!Lens.Alive()){Lens.Message=TEXT("Select a living wolf to follow");return false;}
        AnnualView=!AnnualView;
        Light=Poses[ActiveWorld].LocalSun;Requested=Altitude=FMath::Max(FloorMetres,WolfViewLaw.NearM);
    }else return false;
    if(Target){
        if(!Lens.Choose(Map,Target,Remember))return false;
        AnnualView=false;Light=Poses[ActiveWorld].LocalSun;
        Requested=Altitude=FMath::Max(FloorMetres,WolfViewLaw.NearM);
    }
    TrackMigration(-1);Refresh();
    return true;
}

void AGenesis::TickWolf(APlayerController& PC,float Dt)
{
    using namespace Biosphere;
    if(!Migration||!Migration->Tracks.IsValidIndex(Follow)){WolfLens.Reset();return;}
    const auto Press=[&](FKey K){return UIPressed(PC,K);};
    for(const auto& K:{EKeys::Escape,EKeys::L,EKeys::E,EKeys::G,EKeys::Enter,EKeys::BackSpace,EKeys::Period,
         EKeys::Hyphen,EKeys::Equals,
         EKeys::One,EKeys::Two,EKeys::Three,EKeys::Four,EKeys::Five,EKeys::Six,EKeys::Seven,EKeys::Eight,EKeys::Nine,EKeys::Zero,
         EKeys::Left,EKeys::Right,EKeys::X,EKeys::M,EKeys::B,EKeys::N,EKeys::Up,EKeys::Down,EKeys::Tab,EKeys::U,EKeys::T,EKeys::F,EKeys::P,EKeys::SpaceBar})
        if(Press(K)){WolfAction(K);return;}
    const TPair<FKey,FKey> Pad[]={
        {EKeys::Gamepad_LeftThumbstick,EKeys::E},
        {EKeys::Gamepad_DPad_Left,EKeys::Left},{EKeys::Gamepad_DPad_Right,EKeys::Right},
        {EKeys::Gamepad_DPad_Up,EKeys::Up},{EKeys::Gamepad_DPad_Down,EKeys::Down},
        {EKeys::Gamepad_FaceButton_Bottom,EKeys::Enter},{EKeys::Gamepad_FaceButton_Right,EKeys::Escape},
        {EKeys::Gamepad_FaceButton_Top,EKeys::Tab},{EKeys::Gamepad_FaceButton_Left,EKeys::B},
        {EKeys::Gamepad_LeftShoulder,EKeys::One},{EKeys::Gamepad_RightShoulder,EKeys::Two},
        {EKeys::Gamepad_RightTrigger,EKeys::SpaceBar},{EKeys::Gamepad_LeftTrigger,EKeys::U},
        {EKeys::Gamepad_Special_Right,EKeys::P},{EKeys::Gamepad_Special_Left,EKeys::M}};
    for(const auto& Pair:Pad)if(Press(Pair.Key)){WolfAction(Pair.Value);return;}
    if(WolfLens->Finding)return;
    if(!AnnualView){
        const float Stick=PC.GetInputAnalogKeyState(EKeys::Gamepad_RightX);
        const double Turn=int(UIDown(PC,EKeys::D))-int(UIDown(PC,EKeys::A))+
            (FMath::Abs(Stick)>WolfViewLaw.StickDeadZone?Stick:0.f);
        WolfLens->OrbitDeg=FMath::UnwindDegrees(WolfLens->OrbitDeg+Turn*Dt*WolfViewLaw.OrbitDegPerS);
        const int Wheel=int(Press(EKeys::MouseScrollDown))-int(Press(EKeys::MouseScrollUp));
        Requested=FMath::Clamp(Requested*FMath::Pow(double(WheelFactor),Wheel),FloorMetres,FMath::Max(FloorMetres,WolfViewLaw.FarM));
        Altitude=FMath::Lerp(Altitude,Requested,1.-FMath::Exp(-Dt*Dusk::Rules.WheelResponseHz));
    }
    TickDay(Dt);TrackMigration(-1);TickEcology(Dt);Refresh();
}
