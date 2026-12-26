#include "Hearth.h"
#include "Transplant.h"
#include "Genesis.h"
#include "ValeView.h"
#include "Folk.h"
#include "FolkView.h"
#include "FolkNear.h"
#include "Winter.h"
#include "PackHistory.h"
#include "WolfLens.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "DayZero.h"
#include "Engine/Engine.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "RenderTimer.h"
#include "DynamicRHI.h"
#if WITH_EDITOR
#include "ShaderCompiler.h"
#endif

// A shot list for the standalone automation client. Only the clock and camera
// are directed here. Powers, travel, collisions and rendering use the game.
namespace HearthCapture
{
class FTake final : public IAutomationLatentCommand
{
    TWeakObjectPtr<AFirstLight> Island;
    TWeakObjectPtr<AGenesis> Globe;
    double Phase=0,StartDay=0,SurveyAge=0;
    const bool DeepTime=FParse::Param(FCommandLine::Get(),TEXT("EvolveSurvey"));
    int32 Tour=-1;
    FString Watch,Lighting;
    bool Trial=false;
    int LeadFrame=INDEX_NONE,Forager=INDEX_NONE;
    TArray<Biosphere::FAxialRig> Evolution;
    Biosphere::FCommunity HuntStart;
    Biosphere::FAnimal StockFish{};
    uint32 Lead=MAX_uint32;
    void ShowLineage(AGenesis& P,int Index,int Duration)
    {
        using namespace Biosphere;
        auto& Plot=*P.Plot;
        auto& S=Plot.Now;
        if(Index==Duration){
            S=MoveTemp(HuntStart);Plot.Now.Lineage=Evolution.Last();
            Plot.Tracked=int(Lead);Plot.CameraOffset=FVector::ZeroVector;
            const auto* Actor=S.Animals.FindByPredicate([&](const auto& A){return A.Id==Lead;});
            if(Actor)P.Axis=Actor->Position.GetSafeNormal();
            P.Altitude=P.Requested=7.5;
        }else{
            if(HuntStart.Animals.IsEmpty()){
                HuntStart=MoveTemp(S);S=FCommunity{};
                S.Herbs=HuntStart.Herbs;S.Samples=HuntStart.Samples;
                S.Remaining=HuntStart.Remaining;
                auto& Model=S.Animals.Add_GetRef(StockFish);
                Model.DepthM=0;
                Model.Trait=150;Model.Marks=96;Model.Id=0;Model.Age=Web.MatureSeconds;
                Model.Activity=EActivity::Forage;
                auto Position=Plot.Centre;
                for(const auto& Plant:Plot.Plants)
                    if(Plant.DepthM>Model.DepthM&&(Plant.Base-Plot.Centre).Size()<12){
                        Position=Plant.Base;Model.DepthM=Plant.DepthM;
                    }
                P.Axis=Position.GetSafeNormal();
                const auto North=FVector::VectorPlaneProject(FVector::UpVector,P.Axis).GetSafeNormal();
                Model.Heading=North.RotateAngleAxis(P.Heading-90.,P.Axis);
                Model.Position=Position;
                P.Altitude=P.Requested=5.85;
            }
            const double Time=FMath::Max(0,Index)/double(FramesPerSecond);
            const double Morph=FMath::Clamp((Time-.65)/(AxialLaw.PortraitS-1.6),0.,1.);
            const double Age=(Evolution.Num()-1)*Morph*Morph;
            const int From=FMath::Min(FMath::FloorToInt(Age),Evolution.Num()-2);
            Plot.Now.Lineage=FAxialRig::Blend(Evolution[From],Evolution[From+1],Age-From);
            S.Animals[0].Stride=Time*2.1;
            S.Ticks=FMath::FloorToInt(Time/Web.StepSeconds);
        }
        P.PitchOffset=2.-P.BasePitch();
        Plot.Dirty=true;
    }
    int BiteTick=-1;
    TArray<uint32> Replay;
    static uint32 Fingerprint(const Biosphere::FCommunity& S){
        uint32 H=GetTypeHash(S.Stock());
        auto Add=[&](auto Value){H=HashCombineFast(H,GetTypeHash(Value));};
        Add(S.Ticks);Add(S.Kills);Add(S.Escapes);Add(S.ScentSteps);Add(S.Blood.Dispersed);
        for(const auto& D:S.Blood.Drops){Add(D.At);Add(D.Velocity);Add(D.Volume);Add(D.Age);Add(D.Source);}
        for(const auto& A:S.Animals){
            Add(A.Id);Add(A.Position);Add(A.Heading);Add(A.Energy);Add(uint8(A.Activity));Add(A.Alarm);
            if(const auto* I=S.Injuries.Find(A.Id)){
                const auto& T=I->Trauma;
                Add(T.Blood);Add(T.Bleed);Add(T.Pain);Add(T.Recoil);Add(T.Shock);Add(T.Stagger);
                for(const auto& W:T.Wounds){Add(W.Part);Add(W.Site);Add(W.Side);Add(W.Depth);Add(W.Age);}
            }
            if(const auto* M=S.Motion.Find(A.Id)){
                Add(M->Danger);Add(M->Speed);Add(M->Fear);Add(M->Delay);Add(M->Grip);
                Add(M->Drift);Add(M->Path.Stroke);
                for(float Angle:M->Path.Lag)Add(Angle);
                Add(M->Owner);Add(M->Victim);Add(M->Miss);
            }
        }
        for(const auto& E:S.Sounds){Add(E.Source);Add(E.At);Add(E.Force);Add(E.Range);Add(uint8(E.Kind));}
        for(const auto& R:S.Scraps){Add(R.At);Add(R.Age);Add(R.Food);}
        return H;
    }
    TOptional<Biosphere::FCommunity> StartWater;
    FVector PushVelocity=FVector::ZeroVector;
    FVector ViewPoint=FVector::ZeroVector;
    bool TrailShot(AGenesis& P){
        using namespace Biosphere;
        const bool Close=Watch.EndsWith(TEXT("close"));
        const bool Scar=Watch==TEXT("bloodscar");
        const double Time=FMath::Max(0,Frame)/double(FramesPerSecond);
        if(Watch.StartsWith(TEXT("bloodwater"))){
            if(Frame==-WarmupFrames){
                if(!P.WatchHabitat(TEXT("shallows"))||!P.Plot)return false;
                auto& Field=*P.Plot;
                auto& S=Field.Now;
                const auto Up=Field.Centre.GetSafeNormal();
                const auto Out=-FVector::VectorPlaneProject(FVector::UpVector,Up).GetSafeNormal().RotateAngleAxis(P.Heading-26.,Up);
                const auto Along=Up^Out;
                const auto Origin=Field.Centre+Out*10.;
                P.Heading+=154.;P.Altitude=P.Requested=Close?7.1:11.5;P.PitchOffset=2.-P.BasePitch();
                S.Animals.Reset();S.NextId=0;S.Motion.Reset();
                for(int I=0;I<3;I++){
                    auto Pt=Origin;
                    if(I==1)Pt+=Along*1.04;
                    if(I==2)Pt-=Along*3.+Out*4.6;
                    auto Site=P.Sample(Pt.GetSafeNormal());
                    if(Site.Height>=0)return false;
                    const float Depth=FMath::Min(Web.SwimDepthM,float(-Site.Height*.5));
                    FAnimal A{Pt.GetSafeNormal()*(P.Radius()+Site.SurfaceHeight()-Depth),I==2?-Along:Along,Site.Zone,I!=1,
                        I==1?.78f:.68f,I==2?.42f:0.f,Web.MatureSeconds,0,S.NextId++,{},ELocomotion::Swimmer};
                    A.DepthM=Depth;A.Trait=I==1?80:150;A.Marks=I==1?35:I?215:96;
                    if(I==1){A.Activity=EActivity::Flee;S.Motion.FindOrAdd(A.Id).Speed=3;}
                    S.Animals.Add(A);
                }
                Field.Head=Field.Count=0;Field.Accum=0;Field.Dirty=true;
                ViewPoint=Origin;P.Axis=Origin.GetSafeNormal();
                FPlot Probe=Field;
                for(int K=0;K<=Frames/6;K++){
                    Replay.Add(Fingerprint(Probe.Now));
                    Probe.Advance(P);
                }
            }
            auto& S=P.Plot->Now;
            if(Frame>0)P.TickEcology(.5/FramesPerSecond);
            if(Frame>=0&&Frame%6==0){
                if(Fingerprint(S)!=Replay[Frame/6])return false;
                UE_LOG(LogTemp,Display,TEXT("Trail frame=%d escapes=%d tracks=%d second=%d drops=%d kills=%d hash=%u"),
                    Frame,S.Escapes,S.ScentSteps,S.Animals.Num()>2?int(S.Animals[2].Activity):-1,S.Blood.Drops.Num(),S.Kills,Fingerprint(S));
            }
            if(S.Animals.Num()>=3){
                const FVector Target=FMath::Lerp(S.Animals[1].Position,S.Animals[2].Position,Close?.30:.47);
                ViewPoint=FMath::Lerp(ViewPoint,Target,.09);
                P.Axis=ViewPoint.GetSafeNormal();
            }
        }else{
            if(Frame==-WarmupFrames){
                if(!P.WatchMigration()||!P.BeginFirstDay())return false;
                auto& D=*P.DayWatch;
                D.TrackHunt=true;D.Inspect=FFirstDay::Dam;D.Journal=false;
                auto& Day=D.Now;
                Day.Count=FFirstDay::Herd;
                auto& Dam=Day.Life[FFirstDay::Dam];
                Dam.Facing={1,0};
                Dam.Trauma.Receive(Dam.Body,3,EImpact::Tear,.65,.1,.2,{1,0},.28,-1);
                for(int J=0;J<2;J++){
                    auto& Wolf=Day.Life[FFirstDay::Pack+J];
                    Wolf.At=Dam.At+FVector2D(-6.8,J?2.:-2.);
                    Wolf.Facing={-1,0};Wolf.Quarry=-1;Wolf.Trace=0;Wolf.Food=NurseryLaw.Hungry;
                }
                D.Initial=Day;
            }
            auto& D=*P.DayWatch;
            P.SeekFirstDay(Scar?0:Time);
            auto& Dam=D.Now.Life[FFirstDay::Dam];
            if(Scar&&Frame>0)Dam.Trauma.Advance(4./FramesPerSecond);
            if(Frame%15==0)UE_LOG(LogTemp,Display,TEXT("Trail frame=%d tracks=%d drops=%d blood=%.4f age=%.2f"),
                Frame,D.Now.ScentSteps,D.Now.BloodField.Drops.Num(),Dam.Trauma.Blood,Dam.Trauma.Wounds[0].Age);
            // The standard tracking camera already refreshed the wide view.
            if(!Scar&&!Close)return true;
            const auto Animal=D.Pose(P,FFirstDay::Dam);
            const auto Up=Animal.Position.GetSafeNormal();
            const auto Ahead=Scar?(Up^Animal.Forward).GetSafeNormal():(Up^D.Along).GetSafeNormal();
            const double Distance=Scar?1.65:5.;
            const auto Focus=Animal.Position+Animal.Forward*(Scar?.55:0.);
            P.Axis=(Focus-Ahead*Distance).GetSafeNormal();
            const auto North=FVector::VectorPlaneProject(FVector::UpVector,P.Axis).GetSafeNormal();
            P.Heading=FMath::RadiansToDegrees(FMath::Atan2(Ahead|(P.Axis^North),Ahead|North));
            P.Altitude=P.Requested=Scar?P.FloorMetres:3.;
            const double Height=P.Radius()+P.Sample(P.Axis,false).Height+P.Altitude-Animal.Position.Size();
            P.PitchOffset=FMath::RadiansToDegrees(FMath::Atan2(Distance,Height-Animal.Scale*(Scar?.68:1.)))-P.BasePitch();
            P.Camera->GetCameraComponent()->SetFieldOfView(53.f);
        }
        P.Refresh();return true;
    }
    bool SetCourse(AGenesis& P){
        using namespace Biosphere;
        if(!P.WatchHabitat(TEXT("shallows"))||!P.Plot)return false;
        auto& Field=*P.Plot;
        auto& S=Field.Now;
        for(const auto& Course:Courses)if(Watch==FString(TEXT("wake"))+Course.Route)
            S.Lineage=Descend(Course,P.Seed,true).Last();
        const auto Up=Field.Centre.GetSafeNormal();
        const auto Meridian=FVector::VectorPlaneProject(FVector::UpVector,Up).GetSafeNormal();
        const auto Out=-Meridian.RotateAngleAxis(P.Heading-26.,Up);
        const auto Along=Up^Out;
        const auto Origin=Field.Centre+Out*12.;
        P.Heading+=154.;
        P.Altitude=P.Requested=7.4+1.8*S.Lineage.Length;
        P.PitchOffset=2.-P.BasePitch();
        for(int K=-3;K<=4;K++){
            const double Offset=(K%2)?.74:-.74;
            for(int Row=-1;Row<=1;Row++){
                Field.Reefs.Emplace(Origin+Along*(3.65*K+Row*.52)+Out*(Offset+Row*4.4),Row?.94:.79);
            }
        }
        // Scout starting positions only. The prey, steering and contact solver
        // are exactly the live simulation. Rank turns, movement and pursuit.
        double Best=-1;
        for(int TrialNo=0;TrialNo<24;TrialNo++){
            FPlot Probe=Field;
            auto& C=Probe.Now;
            C.Animals.Reset();C.NextId=0;
            FRandomStream Random(P.Seed+TrialNo);
            for(int I=0;I<8;I++){
                const double X=I==0?-9.1:-5.45+(I-1)*2.1;
                const double Y=I==0?0.:Random.FRandRange(-2.9f,2.9f);
                const auto Pt=Origin+Along*X+Out*Y;
                const auto Site=P.Sample(Pt.GetSafeNormal());
                if(Site.Height>=0||Site.Zone!=EZone::Ocean||
                    Field.Reefs.ContainsByPredicate([&](const auto& B){return (Pt-B.Center).Size()<B.W+.63;}))continue;
                const float Depth=FMath::Min(Web.SwimDepthM,float(-Site.Height*.5));
                FAnimal A{Pt.GetSafeNormal()*(P.Radius()+Site.SurfaceHeight()-Depth),Along,Site.Zone,!I,
                    I?.78f:.7f,0,Web.MatureSeconds,0,C.NextId++,{},ELocomotion::Swimmer};
                A.DepthM=Depth;A.Trait=I?80:150;A.Marks=I?35:96;
                if(I)A.Heading=Along.RotateAngleAxis(Random.FRandRange(-70.f,70.f),Up);
                C.Animals.Add(A);
            }
            if(C.Animals.Num()<4||!C.Animals[0].Hunter)continue;
            const auto Initial=C;
            int Evasions=0,Chases=0,NearRock=0;
            double Turns=0,Motion=0;
            FVector Kick=FVector::ZeroVector;
            for(int K=0;K<SwimLaw.RunSeconds/Web.StepSeconds;K++){
                const auto LastDir=C.Animals[0].Heading;
                if(K==SwimLaw.PushTick){
                    Kick=(Up^LastDir)*SwimLaw.ImpulseMps;
                    Probe.Push(0,Kick);
                }
                Probe.Advance(P);
                if(K==SwimLaw.PushTick&&C.Motion.FindRef(0).Drift.IsNearlyZero())Kick=FVector::ZeroVector;
                if(C.Animals.IsEmpty()||!C.Animals[0].Hunter)break;
                const auto& A=C.Animals[0];
                Motion=A.Stride;
                Turns+=FMath::Acos(FMath::Clamp(LastDir|A.Heading,-1.,1.));
                NearRock+=Field.Reefs.ContainsByPredicate([&](const auto& B){return (A.Position-B.Center).Size()<B.W+1.5;});
                Chases+=A.Activity==EActivity::Burst||A.Activity==EActivity::Stalk;
                Evasions+=C.Animals.ContainsByPredicate([](const auto& B){return B.Activity==EActivity::Flee;});
            }
            const double Score=Motion+.44*FMath::Min(Turns,16.)+.12*NearRock+.07*Evasions+.09*Chases+FMath::Min(C.Kills,1)*3.;
            if(Score<=Best||Evasions==0||Chases==0||Kick.IsNearlyZero())continue;
            Best=Score;StartWater=Initial;PushVelocity=Kick;
            UE_LOG(LogTemp,Display,TEXT("Slalom %s trial=%d travel=%.2f turn_rad=%.2f near=%d pursuit=%d flee=%d kills=%d"),*Watch,TrialNo,Motion,Turns,NearRock,Chases,Evasions,C.Kills);
        }
        if(!StartWater.IsSet())return false;
        S=StartWater.GetValue();
        Lead=0;Field.Tracked=0;Field.Skeleton=true;Field.Dirty=true;
        ViewPoint=S.Animals[0].Position;
        P.Axis=ViewPoint.GetSafeNormal();
        P.Refresh();
        return true;
    }
    bool WaterFrame(AGenesis& P){
        using namespace Biosphere;
        auto& Field=*P.Plot;
        const int Half=SwimLaw.RunSeconds*FramesPerSecond;
        const int Local=FMath::Max(0,Frame)%Half;
        if(Frame==Half){
            Field.Now=StartWater.GetValue();Field.Head=Field.Count=0;Field.Accum=0;
            Field.Dirty=true;Field.Skeleton=false;Field.Tracked=0;
            ViewPoint=Field.Now.Animals[0].Position;
            P.Axis=ViewPoint.GetSafeNormal();
        }
        if(Local>0){
            if(Local==SwimLaw.PushTick*3+1)Field.Push(Lead,PushVelocity);
            P.TickEcology(1./FramesPerSecond);
            const bool Hit=Local>SwimLaw.PushTick*3&&Local<SwimLaw.PushTick*3+10;
            const auto Target=P.Axis*ViewPoint.Size();
            ViewPoint=FMath::Lerp(ViewPoint,Target,Hit?.115:.33);
            P.Axis=ViewPoint.GetSafeNormal();
        }
        if(Frame>=0&&Local%3==0){
            const auto Hash=Fingerprint(Field.Now);
            if(Local==SwimLaw.PushTick*3+3){
                const auto& M=Field.Now.Motion.FindChecked(Lead);
                UE_LOG(LogTemp,Display,TEXT("Slalom impulse remaining_mps=%.3f"),M.Drift.Size());
            }
            if(Frame<Half)Replay.Add(Hash);
            else if(!Replay.IsValidIndex(Local/3)||Hash!=Replay[Local/3])return false;
            if(Frame==2*Half-3)UE_LOG(LogTemp,Display,TEXT("Skeleton and skin matched %d samples"),Replay.Num());
        }
        P.Refresh();return true;
    }
    uint32 Victim=MAX_uint32;
    bool FrameHunt(AGenesis& P){
        using namespace Biosphere;
        if(!P.Plot)return false;
        auto& Plot=*P.Plot;
        for(const auto& Course:Courses)if(Watch==FString(TEXT("spine"))+Course.Route){
            const auto* Founder=Plot.Now.Animals.FindByPredicate([](const auto& A){
                return A.Mode==ELocomotion::Swimmer&&A.Hunter;
            });
            if(!Founder)return false;
            StockFish=*Founder;
            Evolution=Descend(Course,P.Seed,true);
            Plot.Now.Lineage=Evolution.Last();
        }
        const bool Cover=Watch.StartsWith(TEXT("refuge")),Pair=Watch.StartsWith(TEXT("rivalhunt"));
        if(Cover){
            for(int I=0;I<Reef.Samples;I++)if(!Plot.Tend(EReefAction::Gather,Plot.Centre))return false;
            if(!Plot.Tend(EReefAction::Plant,Plot.Centre))return false;
        }
        // Scout actual contacts at fixed daylight, retain ten seconds of lead-in.
        const auto Initial=Plot.Now;
        int Score=-1;
        FVector Focus=Plot.Centre,Across=FVector::ZeroVector;
        for(int TrialIndex=0;TrialIndex<18;TrialIndex++){
            FPlot Scan=Plot;
            Scan.Now=Initial;
            if(TrialIndex>0)for(auto& A:Scan.Now.Animals)if(A.Aquatic()){
                // Vary only the starting headings and reserves, never choose
                // the victim, strike time or responses for the actors.
                A.Heading=A.Heading.RotateAngleAxis(TrialIndex*137.508,Scan.Centre.GetSafeNormal());
                if(A.Hunter)A.Energy=Web.Sated+Web.FoxBurn*(7.+TrialIndex%5);
            }
            for(int K=1;K<=350;K++){
                Scan.Advance(P);
                if(K<101||Scan.Count<100)continue;
                const auto& S=Scan.Now;
                for(const auto& A:S.Animals){
                    if(A.Mode!=ELocomotion::Swimmer||A.Activity!=EActivity::Strike)continue;
                    const auto& M=S.Motion.FindChecked(A.Id);
                    if(!M.Grip||(A.Position-Plot.Centre).Size()>14)continue;
                    const auto& Earlier=Scan.History[(Scan.Head+Scan.HistoryLimit-100)%Scan.HistoryLimit];
                    if(!Evolution.IsEmpty()&&!Earlier.Animals.ContainsByPredicate([&](const auto& B){return B.Id==A.Id;}))continue;
                    int Fish=0,Rivals=0,Safe=0;
                    FVector Other=Cover?Plot.Plants[S.Gardens[0].Anchor].Base:A.Position;
                    double Nearest=5.;
                    bool Challenge=false;
                    for(const auto& B:S.Animals)if(B.Aquatic()&&B.Id!=A.Id&&B.Id!=M.Victim){
                        const auto Gap=(B.Position-A.Position).Size();
                        if(B.Hunter){
                            Rivals+=Gap<5.;
                            if(Pair&&Gap<Nearest){
                                Nearest=Gap;Other=B.Position;
                                Challenge=B.Activity==EActivity::Yield||B.Activity==EActivity::Contest;
                            }
                            continue;
                        }
                        if(Gap>8||B.DepthM<=0)continue;
                        Fish++;
                        for(const auto& Bed:S.Gardens)Safe+=(B.Position-Plot.Plants[Bed.Anchor].Base).Size()<Reef.ShelterM*Bed.Growth();
                    }
                    const int Quality=Fish+Safe*8+(Pair?10:-2)*Rivals+(Challenge?50:0);
                    if(Quality<=Score||(Cover&&!Safe)||(Pair&&!Rivals)||Fish<3)continue;
                    UE_LOG(LogTemp,Display,TEXT("Survey initial group %d"),TrialIndex);
                    Score=Quality;Focus=A.Position;BiteTick=K;Victim=M.Victim;Lead=A.Id;
                    Across=Other-A.Position;
                    Plot.Now=Earlier;
                    UE_LOG(LogTemp,Display,TEXT("Hunt camera strike=%d hunter=%u victim=%u school=%d sheltered=%d rivals=%d lead=%d"),
                        K,A.Id,Victim,Fish,Safe,Rivals,Plot.Now.Ticks);
                }
            }
            if(Score>=(Pair?60:Cover?16:9))break;
        }
        if(BiteTick<0)return false;
        if(!Evolution.IsEmpty())for(auto& A:Plot.Now.Animals)if(A.Id==Lead)A.Marks=96;
        Plot.Head=Plot.Count=0;Plot.Dirty=true;
        const bool Near=Watch.EndsWith(TEXT("close"));
        if(Near&&!Across.IsNearlyZero()){
            // Put both the strike and the refuge or competitor across the
            // long axis of the frame. Keep the simulation origin unchanged.
            Focus+=Across*.5;
            const auto Up=Focus.GetSafeNormal();
            const auto North=FVector::VectorPlaneProject(FVector::UpVector,Up).GetSafeNormal();
            const auto Along=Up^Across;
            P.Heading=FMath::RadiansToDegrees(FMath::Atan2(Along|(Up^North),Along|North));
        }
        P.Axis=Focus.GetSafeNormal();
        P.Altitude=P.Requested=Near?FMath::Max(6.7,Across.Size()*.78+3.):15.;
        P.PitchOffset=2.-P.BasePitch();
        P.Refresh();
        FPlot Check=Plot;
        for(int K=0;K<300;K++){
            Replay.Add(Fingerprint(Check.Now));
            Check.Advance(P);
        }
        return true;
    }
    const bool Profile=FParse::Param(FCommandLine::Get(),TEXT("HearthProfile"));
    double PreviousStart=0.;
    FAutomationTestBase* Test;
    FString Folder, Previous;
    static constexpr int32 WarmupFrames=8;
    int32 Frames, Frame=-WarmupFrames;
    bool Miracles, Orbit;
    void Sling(AFirstLight& G,int32 Index,FVector Pull)
    {
        G.Tool=1;G.Hover=Index;G.Pointer=G.State.People[Index].P;
        G.Press();G.Charge=1.2f;G.Pointer+=Pull;G.Release(true);G.Hover=-1;
    }
    void Direct(AFirstLight& G)
    {
        if(!Miracles)return;
        if(Frame==0){
            G.Tool=3;G.Pointer=G.State.People[0].P;G.Press();
        }
        if(Frame==FramesPerSecond/2)Sling(G,10,FVector(-130,-300,0));
        if(Frame==FramesPerSecond)Sling(G,11,FVector(-210,-170,0));
        if(Frame==FramesPerSecond*3/2)G.State.Volley=G.State.Frame+1;
        if(Frame==FramesPerSecond*4){
            G.Tool=2;G.Pointer=G.State.People[10].P;G.Press();G.Lob=true;
            G.Pointer=G.State.People[0].P;G.Release(false);
        }
        if(Frame==FramesPerSecond*6){
            G.Tool=4;G.Pointer=G.State.People[0].P;G.Press();
        }
    }
public:
    static constexpr int32 FramesPerSecond=30;
    static constexpr int32 MaxTakeSeconds=120; // capture.py --seconds allows the same; the tour is 90
    FTake(AFirstLight* In,FAutomationTestBase* Owner,FString Path,int32 Count,bool Showcase,bool Moving)
        :Island(In),Test(Owner),Folder(MoveTemp(Path)),Frames(Count),Miracles(Showcase),Orbit(Moving){}
    FTake(AGenesis* In,FAutomationTestBase* Owner,FString Path,int32 Count,double Start)
        :Globe(In),Phase(Start),StartDay(In->SystemDays),SurveyAge(In->AgeMyr),Test(Owner),Folder(MoveTemp(Path)),Frames(Count),Miracles(false),Orbit(false){
            FParse::Value(FCommandLine::Get(),TEXT("WatchSky="),Watch);
            FParse::Value(FCommandLine::Get(),TEXT("HearthLighting="),Lighting);
            if(FParse::Param(FCommandLine::Get(),TEXT("SystemFlight")))Tour=In->Destination;
        }
    virtual bool Update() override
    {
        const double Start=FPlatformTime::Seconds();
        auto* Level=Island.Get();
        if(!Level&&!Globe.IsValid()){Test->AddError(TEXT("Capture world closed"));return true;}
        if(FScreenshotRequest::IsScreenshotRequested())return false;
        if(!Previous.IsEmpty()&&IFileManager::Get().FileSize(*Previous)<=0){
            Test->AddError(FString::Printf(TEXT("Missing frame: %s"),*Previous));return true;
        }
        if(Frame>=Frames){
            if(auto* P=Globe.Get();P&&!P->Chimes.SaveTake(Folder,Frames,FramesPerSecond)){
                Test->AddError(TEXT("Cannot write chime track"));return true;
            }
            UE_LOG(LogTemp,Display,TEXT("Hearth capture complete: %d frames at 30 fps"),Frames);
            return true;
        }
        if(auto* World=Globe.Get()){
            double T=Frames==1?Phase:Phase+(1-Phase)*FMath::Max(Frame,0)/(Frames-1.);
            static const TArray<FString> Heavens={TEXT("lunar"),TEXT("solar"),TEXT("rise"),TEXT("tides"),TEXT("chart"),TEXT("impact")};
            const int SkyIndex=Heavens.IndexOfByKey(Watch);
            static const TArray<FString> Mines={TEXT("mine"),TEXT("moonmine"),TEXT("belt"),TEXT("corona"),TEXT("disc"),TEXT("quarry")};
            const int Mine=Mines.IndexOfByKey(Watch);
            const bool BeltFlight=Watch==TEXT("flight");
            const bool Moon=Watch==TEXT("moonwalk");
            const bool QuarryView=Watch==TEXT("dig3d");
            const bool Tunnel=Watch==TEXT("tunnel");
            const bool Depths=Watch==TEXT("depths");
            if(Watch==TEXT("inheritance")||Watch==TEXT("genome")||Depths){
                if(Frame==-WarmupFrames){
                    if(!World->OpenPond()){Test->AddError(TEXT("No living basin"));return true;}
                    World->PondAction(Watch==TEXT("genome")||Depths?EKeys::N:EKeys::L);
                    if(Depths&&World->PondLens.Trial){
                        World->PondAction(EKeys::End);
                        auto& Run=*World->PondLens.Trial;
                        Run.Site=Run.PumpSite();
                        if(Run.Site<0){Test->AddError(TEXT("No living founder"));return true;}
                        World->PondAction(EKeys::B);
                    }
                }
                const auto& R=Primordial::TraceLaw;
                auto& Comparison=World->PondLens.Trial;
                if(!Comparison){Test->AddError(TEXT("No biome comparison"));return true;}
                const auto& G=Primordial::GenomeLaw;
                const bool Scatter=Comparison->Atlas;
                const double Span=Scatter?G.DurationS:R.DurationS;
                const double At=T*(Span+R.FounderHoldS+(Scatter?G.TourS:R.FinalHoldS))-R.FounderHoldS;
                World->PondTick(FMath::Max(0.,At-Comparison->Seconds));
                if(Frame==0||Frame==Frames/2||Frame==Frames-1)Comparison->Report();
                if(Scatter&&Frame>=0){
                    // Find living examples in this run. The lens and ancestry use the same controls as the player.
                    const double PhaseS=(At-Span)/G.TourS;
                    const int Shot=PhaseS<0?0:PhaseS<.18?1:PhaseS<.38?2:PhaseS<.58?3:PhaseS<.73?4:PhaseS<.84?5:PhaseS<.92?6:7;
                    if(Shot!=Tour){
                        Tour=Shot;
                        if(Shot==1)Comparison->Site=FMath::Max(0,Comparison->PumpSite());
                        else if(Shot<4){
                            double Best=-1.;
                            int Most=-1;
                            for(int I=0;I<Comparison->Plots.Num();I++){
                                const auto& Site=Comparison->Plots[I];
                                if(Site.Focus<0)continue;
                                const auto& Body=*Site.Beds[Site.Focus].Line.Animal.Body;
                                const auto& Kit=Body.Organs;
                                const double Score=Shot==0?Site.Soil:
                                    Shot==2?Body.FinLength*Body.Pairs(Primordial::EPart::Fin):Body.Lens*Body.Pairs(Primordial::EPart::Eye);
                                const int Trait=Shot==2?int(Kit.Regrows):Shot==3?int(Kit.Venom):0;
                                if(Trait>Most||(Trait==Most&&Score>Best)){
                                    Comparison->Site=I;Best=Score;Most=Trait;
                                }
                            }
                        }else if(Shot==4)World->PondAction(EKeys::Enter);
                        else if(Shot==7)World->PondAction(EKeys::Escape);
                        else for(int Back=0;Back<3;Back++)World->PondAction(EKeys::Left);
                    }
                }
            }else if(Watch==TEXT("shorewalk")){
                if(Frame==-WarmupFrames){
                    if(!World->OpenPond()){Test->AddError(TEXT("Shore walk needs a living basin"));return true;}
                    World->PondTick(Primordial::PondRules.DiveSeconds);
                    World->PondAction(EKeys::SpaceBar);
                    World->PondTick(Primordial::PondRules.DiveSeconds);
                    World->PondAction(EKeys::F);
                }
                const double From=42.*FMath::Max(Frame-1,0)/FMath::Max(1,Frames-1);
                const double Until=42.*FMath::Max(Frame,0)/FMath::Max(1,Frames-1);
                double Cursor=From;
                auto Press=[&](double At,FKey Key){
                    if(From<At&&At<=Until){
                        World->PondTick(At-Cursor);World->PondAction(Key);Cursor=At;
                    }
                };
                Press(2.,EKeys::B);
                Press(13.,EKeys::B);
                Press(28.,EKeys::B);
                Press(31.5,EKeys::B);
                Press(32.,EKeys::G);
                World->PondTick(Until-Cursor);
                if(Frame>=0&&(Frame%FMath::Max(1,Frames/42)==0||Frame==Frames-1)){
                    const auto& Garden=*World->Forest;
                    Garden.Now.Samples[World->Bank]->Report(Garden.Pools[World->Bank].Site);
                }
            }else if(Watch==TEXT("pond")){
                if(Frame==-WarmupFrames&&!World->OpenPond()){Test->AddError(TEXT("No wet pond on this orbit"));return true;}
                // Same keys as flight. Normalize the tour clock for quick preview takes.
                // Show the first two seconds inside the field in 3:1 slow motion.
                auto ShotTime=[](double Fraction){
                    const double Screen=48.*Fraction;
                    return Screen-FMath::Clamp(Screen-15.,0.,6.)*(2./3.);
                };
                const double From=ShotTime(double(FMath::Max(Frame-1,0))/FMath::Max(1,Frames-1));
                const double Until=ShotTime(T);
                double Cursor=From;
                auto Press=[&](double At,FKey Key){
                    if(From<At&&At<=Until){
                        World->PondTick(At-Cursor);World->PondAction(Key);Cursor=At;
                    }
                };
                Press(8.,EKeys::SpaceBar);
                Press(15.,EKeys::B);
                Press(33.,EKeys::P);
                Press(34.,EKeys::SpaceBar);
                World->PondTick(Until-Cursor);
                if(Frame>=0&&(Frame%(FramesPerSecond*4)==0||Frame==Frames-1)){
                    const auto& Garden=*World->Forest;
                    Garden.Now.Samples[World->Bank]->Report(Garden.Pools[World->Bank].Site);
                }
            }else if(Watch==TEXT("breath")||Watch==TEXT("cambrian")){
                if(Frame==-WarmupFrames&&(!World->States.IsValidIndex(World->Destination)||
                    !Primordial::FClimate::Read(World->States[World->Destination]).Hospitable()||!World->BeginBreath())){
                    Test->AddError(TEXT("Breath of Life needs an orbit with an open sea"));return true;
                }
                const bool Atlas=Watch==TEXT("cambrian");
                World->BreathSeek((Atlas?FMath::Min(1.,T/.79):T)*Primordial::BreathRules.DurationSeconds);
                if(Atlas){
                    auto& Run=*World->Breath;
                    if(Run.Gallery!=(T>.28&&T<.96))World->BreathAction(EKeys::G);
                    if(Run.Gallery){
                        const int Ocean=T<.36?-1:T<.48?0:T<.64?1:T<.82?2:-1;
                        const FKey Seas[]={EKeys::One,EKeys::Two,EKeys::Three};
                        if(Run.Ocean!=Ocean)World->BreathAction(Seas[Ocean>=0?Ocean:Run.Ocean]);
                        if(Run.Silhouette!=(T>.83&&T<.90))World->BreathAction(EKeys::S);
                        if(Run.Ocean>=0&&Frame>0&&Frame%(FramesPerSecond*2)==0)World->BreathAction(EKeys::Down);
                    }
                }
                if(World->Breath->Details!=(T>.64&&T<.84))World->BreathAction(EKeys::N);
                if(Frame>=0&&(Frame%(FramesPerSecond*5)==0||Frame==Frames-1))World->Breath->Report();
            }else if(Watch==TEXT("landfall")){
                if(Frame==-WarmupFrames){
                    if(!World->BeginTide()){Test->AddError(TEXT("No sea for Landfall"));return true;}
                    World->TideTick(Primordial::Rules.DiveSeconds+Primordial::Rules.FocusSeconds);
                    World->TideAction(EKeys::P);
                    World->TideTick(Primordial::Rules.Epochs/Primordial::Rules.EpochsPerSecond);
                    World->TideTick(2.);
                    World->Microcosm->Report(*World);
                    World->TideAction(EKeys::Tab);
                }
                auto Hit=[&](int S){return Frame==S*FramesPerSecond;};
                if(Hit(2))World->TideAction(EKeys::M);
                if(Hit(7)||Hit(11)||Hit(15)||Hit(33)||Hit(37))World->TideAction(EKeys::Right);
                if(Hit(20)||Hit(22))World->TideAction(EKeys::N);
                if(Hit(24)||Hit(32))World->TideAction(EKeys::K);
                if(Hit(22)||Hit(40))World->Microcosm->LifeReport(*World);
                if(Hit(40))World->TideAction(EKeys::Tab);
                World->TideTick(Frame>0?1./FramesPerSecond:0.);
            }else if(Watch==TEXT("tide")){
                if(Frame==-WarmupFrames&&!World->BeginTide()){Test->AddError(TEXT("No sea for First Tide"));return true;}
                auto Hit=[&](int S){return Frame==S*FramesPerSecond;};
                if(Hit(11))World->TideAction(EKeys::P);
                if(Hit(13)||Hit(18))World->TideAction(EKeys::G);
                if(Hit(38))World->TideAction(EKeys::Tab);
                if(Hit(20)||Hit(25)||Hit(30)||Hit(34)||Hit(36))World->TideAction(EKeys::Right);
                if(Hit(32)||Hit(33))World->TideAction(EKeys::SpaceBar);
                World->TideTick(Frame>0?1./FramesPerSecond:0.);
                if(Frame==Frames-1)World->Microcosm->Report(*World);
            }else if(Watch==TEXT("diverge")||Watch==TEXT("rivals")){
                const bool Paired=Watch==TEXT("rivals");
                if(Frame==-WarmupFrames){
                    if(!World->OpenGarden()||!World->OpenLakes()){Test->AddError(TEXT("No lake"));return true;}
                    auto& G=*World->Forest;
                    G.Transfer(0,Botany::Lakes.CapacityM3());
                    G.Transfer(1,-Botany::Lakes.CapacityM3());
                    for(int J=0;J<22;J++)G.Advance();
                    if(!World->BeginRadiation(Paired)){Test->AddError(TEXT("No living family"));return true;}
                }
                auto Hit=[&](int At){return Frame==At*FramesPerSecond;};
                if(Hit(2))World->RadiationAction(EKeys::P);
                if(Paired){
                    if(Hit(5)||Hit(22)||Hit(26)||Hit(31)||Hit(38))World->RadiationAction(EKeys::Right);
                    if(Hit(5))World->RadiationAction(EKeys::R);
                    if(Hit(22)&&World->Radiation->PauseOnLead)World->RadiationAction(EKeys::R);
                    if(LeadFrame!=INDEX_NONE&&Frame==LeadFrame+4*FramesPerSecond)World->RadiationAction(EKeys::P);
                    if(Hit(27)||Hit(28)||Hit(32)||Hit(33)||Hit(39)||Hit(40))World->RadiationAction(EKeys::SpaceBar);
                }else{
                    if(Hit(8)||Hit(15)||Hit(22)||Hit(27)||Hit(32))World->RadiationAction(EKeys::Right);
                    if(Hit(23)||Hit(24)||Hit(28)||Hit(29)||Hit(33)||Hit(34))World->RadiationAction(EKeys::SpaceBar);
                }
                World->RadiationTick(Frame>0?1./FramesPerSecond:0.);
                const auto& Run=*World->Radiation;
                if(Paired&&LeadFrame==INDEX_NONE&&Run.Paused&&Run.Elapsed>0&&Run.Elapsed<Botany::Evolution.Generations){
                    LeadFrame=Frame;
                    const auto& Site=Run.Branches[Run.Selected];
                    UE_LOG(LogTemp,Display,TEXT("Rivals reversal frame=%d world=%s year=%d kills=%d/%d"),Frame,
                        *World->SolarWorlds[Site.World].Name,Run.Elapsed*Botany::Rules.YearsPerStep,Site.Recent.Elk,Site.Recent.Wolves);
                }
                if(Frame==Frames-1){
                    const auto& R=*World->Radiation;
                    if(Paired)for(const auto& Site:R.Branches)
                        UE_LOG(LogTemp,Display,TEXT("Rivals %s steps=%d elk_kills=%d wolf_kills=%d first_turn_year=%d last=%d/%d"),
                            *World->SolarWorlds[Site.World].Name,R.Elapsed,Site.Pack.Stock.Now.Herd.Predated,
                            Site.Stock.Now.Herd.Predated,Site.FirstReversal*Botany::Rules.YearsPerStep,Site.Recent.Elk,Site.Recent.Wolves);
                    for(const auto& C:R.Branches)UE_LOG(LogTemp,Display,TEXT("Radiation %s founder=%d start=%d steps=%d meat=%.3f defence=%.3f"),
                        *World->SolarWorlds[C.World].Name,R.Founder+1,R.SourceGen,R.Elapsed,C.Meat,C.Defense);
                }
            }else if(Watch==TEXT("witness")||Watch==TEXT("mooncast")||Watch==TEXT("moonfall")||Watch==TEXT("moonring")){
                using namespace Nursery;
                const FVector2D Well(.74,1.8),Bubble(-.9,-1.55);
                if(Frame==-WarmupFrames){
                    if(!World->BeginBirth()){Test->AddError(TEXT("No disk"));return true;}
                    auto& BrushHand=World->Birth->Hand;
                    BrushHand.Open(*World);
                    BrushHand.Tool=ETouch::Throw;
                    BrushHand.Pin(*World,Well,false,false);
                    BrushHand.Pin(*World,Bubble,true,false);
                }
                auto& S=*World->Birth;
                auto& Shot=S.Sling;
                const double Dt=(Watch==TEXT("witness")?34.5:28.)/FMath::Max(1,Frames-1);
                if(S.Cloud.Sculpting){
                    if(T<.125){
                        S.Hand.Visible=true;
                        if(T>=.087&&S.Hand.Pins.Num()>1)S.Hand.Unpin(*World,Bubble);
                        const auto At=Bubble+FVector2D(.31,.09)*FMath::SmoothStep(.025,.062,T);
                        S.Hand.Stroke(*World,At,T>.015&&T<.066,false,Frame>0?Dt:0.);
                    }else if(!S.Hand.Condense(*World)){
                        Test->AddError(TEXT("Insufficient dust for a satellite"));return true;
                    }
                }else if(Shot.Stage==EStage::Aim){
                    const double Speed=(Watch==TEXT("moonfall")||Watch==TEXT("witness"))?Fields.HitPull:Watch==TEXT("moonring")?Fields.GrazePull:Fields.DefaultPull;
                    Shot.Pull=Speed*FMath::SmoothStep(.235,.281,T);
                    if(T>=.3&&!Shot.Release(*World,Watch==TEXT("witness"))){Test->AddError(TEXT("Launch rejected"));return true;}
                }else if(Shot.Active())Shot.Advance(*World,Dt);
                else if(Watch!=TEXT("mooncast")){
                    const auto& Remnant=World->SolarWorlds[S.Target].Debris;
                    if(!S.Landed||Remnant.Mass<=0.||((Watch==TEXT("moonring"))!=(Remnant.RingRadius>0.))){
                        Test->AddError(TEXT("Wrong lunar outcome"));return true;
                    }
                    World->Refresh();
                }else{
                    if(World->Observatory.View!=Aurum::EView::Shore){Test->AddError(TEXT("Missing moon coast"));return true;}
                    World->LookUp(FMath::Clamp((T-.70)/.30,0.,1.));
                    if(Frame%10==0||Frame==Frames-1)
                        UE_LOG(LogTemp,Display,TEXT("Moon shore frame=%d date=%.7f with_m=%.4f without_m=%.4f delta_m=%.4f"),
                            Frame,World->SystemDays,World->Reading.Tide,World->Reading.UnassistedTide,World->Reading.Tide-World->Reading.UnassistedTide);
                }
            }else if(Watch==TEXT("sculpt")){
                if(Frame==-WarmupFrames){
                    if(!World->BeginBirth()){Test->AddError(TEXT("No disk"));return true;}
                    World->Birth->Hand.Open(*World);
                }
                auto& S=*World->Birth;
                auto& Hand=S.Hand;
                if(T<.5){
                    using namespace Nursery;
                    Hand.Visible=true;
                    const FVector2D Direction(.38,.925);
                    const auto From=Direction*1.95,To=Direction*Hand.Original[S.Target].OrbitAU;
                    Hand.Tool=T<.155?ETouch::Gather:T<.32?ETouch::Throw:T<.435?ETouch::Time:ETouch::Scatter;
                    const auto Aim=T<.155?From:T<.32?FMath::Lerp(From,To,FMath::Clamp((T-.18)/.089,0.,1.)):
                        T<.435?To:FVector2D(-.66,-1.47);
                    const bool Press=(T>.025&&T<.14)||(T>.168&&T<.255)||(T>.33&&T<.41)||(T>.448&&T<.487);
                    Hand.Stroke(*World,Aim,Press,false,1./FramesPerSecond);
                }else{
                    if(S.Cloud.Sculpting){
                        const int Slot=S.Target;
                        UE_LOG(LogTemp,Display,TEXT("Sculpt %s mass_delta_pct=%+.3f sea_delta_m=%+.3f radius_km=%.3f"),
                            *S.Cloud.Worlds[Slot].Name,100.*(S.Cloud.Zones[Slot].Total/Hand.OriginalMass[Slot]-1.),
                            S.Cloud.Worlds[Slot].SeaDatumM-Hand.Original[Slot].SeaDatumM,S.Cloud.Worlds[Slot].RadiusKm);
                        Hand.Close(*World,true);
                    }
                    if(World->Forming)World->SeekBirth(FMath::Lerp(Nursery::Rules.ApproachAt*Nursery::Brush.Epoch,1.,2.*T-1.));
                }
            }else if(Watch==TEXT("birth")){
                if(Frame==-WarmupFrames&&!World->BeginBirth()){
                    Test->AddError(TEXT("No nursery"));return true;
                }
                if(World->Forming)World->SeekBirth(T);
            }else if(BeltFlight||Moon||QuarryView||Tunnel||Watch==TEXT("rock")){
                if(Frame==-WarmupFrames){
                    if(QuarryView&&!World->WatchHabitat(TEXT("prospect"))){
                        Test->AddError(TEXT("No mineral outcrop"));return true;
                    }
                    const auto Kind=QuarryView?Strata::EBody::Ground:Moon?Strata::EBody::Moon:Strata::EBody::Belt;
                    if(!World->TravelTo(Kind,QuarryView||Tunnel)){
                        Test->AddError(TEXT("No celestial terrain"));return true;
                    }
                    auto& Trip=*World->VisitSite;
                    if(Watch==TEXT("rock"))Trip.Place(*World,Celestial::Rules.Hover);
                    if(Moon&&Frames==1)Trip.Place(*World,.67);
                    if(Tunnel||QuarryView){
                        Trip.Boring=true;
                        const int Steps=QuarryView?65:227;
                        for(int K=0;K<Steps;K++)Trip.Step(*World,1./FramesPerSecond);
                        if(Tunnel){
                            Trip.Boring=false;
                            Trip.Move(*World,-Trip.View.GetAxisX()*12.);
                            Trip.Show(*World);
                        }
                    }
                }
                if(Frame>=0&&Frames>1){
                    auto& Trip=*World->VisitSite;
                    if(BeltFlight&&Frame==FMath::CeilToInt(Celestial::Rules.TransferS*FramesPerSecond)+1)Trip.Boring=true;
                    Trip.Step(*World,1./FramesPerSecond);
                }
                if(Frame==Frames-1){
                    const auto& Site=*World->Mines.Section.Site;
                    UE_LOG(LogTemp,Display,TEXT("Celestial %s cut=%d mass=%lld kg eye=%s"),
                        *Site.Body.Name,Site.Removed.Num(),Site.Stock.Total(),*World->VisitSite->Eye.ToString());
                }
            }else if(Mine>=0){
                if(Frame==-WarmupFrames){
                    using namespace Strata;
                    const bool Quarry=Watch==TEXT("quarry");
                    const auto Kind=Quarry?EBody::Ground:EBody(Mine);
                    if((Kind==EBody::Ground&&!World->WatchHabitat(TEXT("prospect")))||!World->Mines.Open(*World,Kind)){
                        Test->AddError(TEXT("No suitable mine on this world"));return true;
                    }
                    auto& Survey=World->Mines;
                    auto& F=Survey.Section;
                    if(Quarry){
                        for(int K=0;K<4;K++)for(int J=-2;J<=2;J++)for(int I=-2;I<=2;I++){
                            if(I*I+J*J>6-K)continue;
                            F.X=W/2+I;F.Y=D/2+J;F.Z=K;
                            if(F.Exposed(F.Cursor()))Survey.Act(EKeys::Enter);
                        }
                        World->CloseMine();
                    }else{
                        for(int K=0;K<7;K++)if(!Survey.Act(EKeys::Enter))break;
                        if(!Survey.Act(EKeys::SpaceBar)){
                            Test->AddError(TEXT("Empty extraction"));return true;
                        }
                        if(F.Site->Stock.Sorted.Rare>=Rules.MinRunKg)Survey.Act(EKeys::F);
                        UE_LOG(LogTemp,Display,TEXT("Mining %s  %s  %s  mass=%lld kg  cells=%d"),
                            *F.Site->Body.Name,*F.Name,F.Uses[F.Process]->Property,F.Site->Stock.Total(),F.Site->Removed.Num());
                    }
                }else if(Frames>1&&Frame>=0&&World->Mines.Active()){
                    if(Frame==0)World->Mines.Act(EKeys::A);
                    World->Mines.Fly(1./FramesPerSecond);
                }
            }else if(Watch==TEXT("oasis")||Watch==TEXT("exodus")||Watch==TEXT("lineage")||Watch==TEXT("stay")){
                if(Frame==-WarmupFrames&&(!World->OpenGarden()||!World->OpenLakes())){
                    Test->AddError(TEXT("No suitable lake and desert"));return true;
                }
                const double Dt=Frame>0?1./FramesPerSecond:0.;
                const double Seconds=Frame*Dt;
                auto& F=*World->Forest;
                const auto& R=F.Now.Reservoir;
                const double Lift=.95,Fly=Lift+Botany::Lakes.SiphonSeconds+.65;
                const double Pour=Fly+Botany::Lakes.TravelSeconds+.75;
                const double Grow=Pour+Botany::Lakes.SiphonSeconds+.45;
                const bool Stay=Watch==TEXT("stay");
                const bool Lineage=Watch==TEXT("lineage")||Stay;
                const bool Exodus=Watch==TEXT("exodus")||Lineage;
                if(Stay&&Frame==-WarmupFrames){
                    World->LakeAction(EKeys::B);
                    World->LakeAction(EKeys::C);
                    World->LakeAction(EKeys::T);
                }
                if(Exodus&&!F.Corridor.Members){Test->AddError(TEXT("No overland herd route"));return true;}
                const double ResumeAt=Stay?Lift:Exodus?Grow+Botany::Lakes.TravelSeconds+.25:Grow;
                const double Home=Exodus?ResumeAt+22./Botany::Trail.WatchStepsPerSecond:Grow+5.52;
                auto Hit=[&](double At){return Frame==FMath::RoundToInt(At*FramesPerSecond);};
                if(Hit(Grow)&&Exodus&&!Stay){
                    if(Lineage)World->LakeAction(EKeys::B);
                    World->LakeAction(EKeys::C);
                }
                if(Hit(ResumeAt))World->GardenPaused=false;
                if(Hit(Home)&&!Lineage)World->GardenPaused=true;
                if(Lineage&&F.Now.Herd.Generation==22&&!F.Now.Herd.Monsoon){
                    World->LakeAction(EKeys::R);
                    if(!World->FastYears)World->LakeAction(EKeys::T);
                }
                if(Lineage&&F.Now.Herd.Generation>=300){
                    World->GardenPaused=true;
                    if(!Stay&&Hit(Home+12.))World->LakeAction(EKeys::Left);
                    if(!Stay&&Hit(Home+13.))World->LakeAction(EKeys::Right);
                }
                World->LakeTick(Dt,!Stay&&Seconds>=Lift&&Seconds<Fly-.2,!Stay&&Seconds>=Pour&&Seconds<Grow-.15,
                    (!Stay&&Hit(Fly))||(!Exodus&&Hit(Home)));
                if(Frame>=0&&(Frame%15==0||Frame==Frames-1)){
                    const auto& W=F.Now.Wildlife;
                    if(Lineage){
                        const auto& H=F.Now.Herd;
                        UE_LOG(LogTemp,Display,TEXT("Life frame=%d generation=%d count=%d founder=%d heir=%d thrift=%.5f reserve=%.3f rain=%d drunk=%.4f individual=%.5f root=%d"),
                            Frame,H.Generation,H.Count,H.Founder,H.Focus,H.Mean,H.Reserve,H.Monsoon,R.DrunkM3,H.Focus>=0?F.Ledger[H.Focus].Thrift:0.f,F.Ancestor(H.Generation));
                    }
                    UE_LOG(LogTemp,Display,TEXT("Trail frame=%d home=%d checked=%d moving=%d herd=%d pack=%d"),
                        Frame,W.Home,W.Checked,W.Moving,W.Herd,W.Pack);
                }
                if(Frame>=0&&(Frame%15==0||Frame==Frames-1))
                    UE_LOG(LogTemp,Display,TEXT("Oasis frame=%d bank=%d years=%d water=%.1f/%.1f hand=%.1f cover=%.4f/%.4f trees=%d balance_m3=%.9f"),
                        Frame,World->Bank,F.Now.Age*Botany::Rules.YearsPerStep,R.Water[0],R.Water[1],R.Held,
                        F.Now.Cells[F.Pools[0].Site].Cover(),F.Now.Cells[F.Pools[1].Site].Cover(),World->GroveCount,
                        R.Stock()+R.DrunkM3-R.WeatherExchange-Botany::Lakes.CapacityM3());
            }else if(Watch==TEXT("firstday")||Watch==TEXT("portrait")||Watch==TEXT("stalk")||Watch==TEXT("bloodline")){
                if(Frame==-WarmupFrames&&(!World->WatchMigration()||!World->BeginFirstDay())){
                    Test->AddError(TEXT("Need a live herd"));return true;
                }
                if(Frame==-WarmupFrames){
                    int32 Set=1;
                    FParse::Value(FCommandLine::Get(),TEXT("SoulSet="),Set);
                    for(int32 J=1;J<FMath::Clamp(Set,1,100);J++)World->DayWatch->ChangeSouls();
                }
                const bool Portrait=Watch==TEXT("portrait");
                World->DayWatch->TrackHunt=!Portrait&&Watch!=TEXT("firstday");
                World->DayWatch->Journal=World->DayWatch->TrackHunt||T>.17;
                World->Expanded=T>.13&&T<.72;
                const bool Family=Watch==TEXT("bloodline");
                const float Cut=.28f;
                if(Portrait){
                    // A tracking lens on the living dam. Only the camera is directed.
                    int Subject=Biosphere::FFirstDay::Dam;
                    constexpr double StartS=1.,EndS=22.,DistanceM=3.45;
                    World->SeekFirstDay(FMath::Lerp(StartS,EndS,T));
                    const auto& D=*World->DayWatch;
                    // A cutaway follows one already feeding neighbour, if present.
                    if(D.Seconds>=6.&&D.Seconds<11.){
                        if(Forager<0)for(int I=Biosphere::FFirstDay::Herd;I<D.Now.Count;I++){
                            const auto& Other=D.Now.Life[I];
                            if(!Other.Local()&&Other.Act==Biosphere::EAct::Graze&&Other.Speed==0&&Other.Head>.5){
                                Forager=I;break;
                            }
                        }
                        if(Forager>=0)Subject=Forager;
                    }
                    const auto Animal=D.Pose(*World,Subject);
                    const auto& Life=D.Now.Life[Subject];
                    const auto Up=Animal.Position.GetSafeNormal();
                    const auto Ahead=Subject==Forager?((Up^Animal.Forward)-Animal.Forward*.39).GetSafeNormal():
                        Life.Act==Biosphere::EAct::Regroup?D.Along:(Up^D.Along).GetSafeNormal();
                    const auto Focus=Animal.Position+Animal.Forward*(Animal.Scale*.76);
                    World->Axis=(Focus-Ahead*DistanceM).GetSafeNormal();
                    const auto North=FVector::VectorPlaneProject(FVector::UpVector,World->Axis).GetSafeNormal();
                    World->Heading=FMath::RadiansToDegrees(FMath::Atan2(Ahead|(World->Axis^North),Ahead|North));
                    World->Altitude=World->Requested=Subject==Forager?1.65:World->FloorMetres;
                    const double EyeHeight=World->Radius()+World->Sample(World->Axis,false).Height+World->Altitude;
                    const double AimM=Animal.Scale*(1.49-1.03*Life.Head-.72*Life.Down);
                    World->PitchOffset=FMath::RadiansToDegrees(FMath::Atan2(DistanceM,EyeHeight-Animal.Position.Size()-AimM))-World->BasePitch();
                    World->Camera->GetCameraComponent()->SetFieldOfView(53.f);
                    World->Refresh();
                    if(Frame>=0&&Frame%15==0)UE_LOG(LogTemp,Display,TEXT("Portrait frame=%d seconds=%.2f subject=%d action=%d alarm=%.2f speed=%.2f head=%.2f"),Frame,D.Seconds,Subject,int(Life.Act),Life.Alarm,Life.Speed,Life.Head);
                }else if(!Family||!World->PackHistory)
                    World->SeekFirstDay(FMath::Clamp(double(T)/(Family?Cut:1.f),0.,1.)*Biosphere::NurseryLaw.Duration);
                if(Family&&T>=Cut){
                    if(!World->PackHistory&&!World->OpenFamily(FString{})){
                        Test->AddError(TEXT("Could not trace the pack"));return true;
                    }
                    auto& Book=*World->PackHistory;
                    Book.Seek(FMath::Clamp((float(T)-Cut)/(.96f-Cut),0.f,1.f)*Book.EndTime());
                    World->FamilyView();
                    if(Frame%60==0||Frame==Frames-1)
                        UE_LOG(LogTemp,Display,TEXT("Den frame=%d year=%d pups=%d generation=%d relatives=%d"),
                            Frame,Book.Year,Book.Litter,Book.Generation,Book.History[Book.Generation].Relatives);
                }
            }else if(Watch==TEXT("twilight")){
                if(Frame==-WarmupFrames&&!World->BeginTwilight()){Test->AddError(TEXT("No moving herd at twilight"));return true;}
                World->TwilightCamera(T);
                if(Frame>=0&&(Frame%30==0||Frame==Frames-1))UE_LOG(LogTemp,Display,TEXT("Lights frame=%d motes=%d day=%.9f"),Frame,World->MoteCount,World->SystemDays);
            }else if(Watch==TEXT("blessing")||Watch==TEXT("ripple")){
                if(Frame==-WarmupFrames&&Watch==TEXT("ripple")){
                    if(!World->WatchHeavens(Aurum::EView::Shore)){Test->AddError(TEXT("No coast"));return true;}
                    World->LookUp(.5);
                }
                if(Frame==-WarmupFrames&&!World->BeginBlessing()){Test->AddError(TEXT("No blessing site"));return true;}
                const double Dt=Frame>0?1./FramesPerSecond:0.;
                const double Elapsed=FMath::Max(0,Frame)/double(FramesPerSecond);
                World->TickDay(Dt);World->TickEcology(Dt);World->Refresh();
                const double Glide=FMath::SmoothStep(2.4,4.,Elapsed);
                World->TickBlessing(Dt,FVector2D(.39+.24*Glide,.55-.14*Glide),
                    (Elapsed>.43&&Elapsed<1.96)||(Elapsed>4.05&&Elapsed<5.48));
                if(Frame>=0&&(Frame%15==0||Frame==Frames-1))UE_LOG(LogTemp,Display,TEXT("Blessing frame=%d casts=%d flowers=%d charge=%.2f water=%d"),
                    Frame,World->Blessing.Casts.Num(),World->Blessing.Flowers,World->Blessing.Charge,int(World->Blessing.Water));
            }else if(SkyIndex>=0){
                if(Frame==-WarmupFrames&&!World->WatchHeavens(Aurum::EView(SkyIndex+1))){
                    Test->AddError(TEXT("No matching celestial event or coast"));return true;
                }
                World->LookUp(T);
                if(Frame>=0&&(Frame%15==0||Frame==Frames-1)){
                    const auto& R=World->Reading;
                    UE_LOG(LogTemp,Display,TEXT("Heavens frame=%d date=%.7f shadow=%.6f sun_cover=%.6f tide_m=%.4f pair_deg=%.4f"),
                        Frame,World->SystemDays,R.Shadow[FMath::Clamp(World->Observatory.Target,0,1)],R.Occulted,R.Tide,R.Separation);
                }
            }else if(Watch==TEXT("forest")||Watch==TEXT("grove")||Watch==TEXT("transplant")){
                if(Frame==-WarmupFrames){
                    if(!World->OpenGarden()){Test->AddError(TEXT("No planet for germination"));return true;}
                    if(Watch==TEXT("transplant")&&!World->GardenAction(2)){
                        Test->AddError(TEXT("No suitable soil for planting"));return true;
                    }
                    const auto* Args=FCommandLine::Get();
                    if(FParse::Param(Args,TEXT("Gardenrain")))World->GardenAction(3);
                    if(FParse::Param(Args,TEXT("Gardencompost")))World->GardenAction(4);
                    if(FParse::Param(Args,TEXT("Gardenwarm")))World->GardenAction(5);
                    if(FParse::Param(Args,TEXT("Gardencool"))){World->GardenAction(5);World->GardenAction(5);}
                    World->GardenPaused=false;
                    World->GardenAction(Watch==TEXT("grove")?6:9);
                }
                World->GardenTick(Frame>0?1./FramesPerSecond:0.);
                World->Refresh();
                if(Frame>=0&&(Frame%30==0||Frame==Frames-1)){
                    const auto& G=*World->Forest;
                    UE_LOG(LogTemp,Display,TEXT("Succession frame=%d year=%d trees_drawn=%d stands=%d/%d/%d cover_pct=%.6f/%.6f/%.6f"),
                        Frame,G.Now.Age*Botany::Rules.YearsPerStep,World->GroveCount,G.Sites[0],G.Sites[1],G.Sites[2],G.Percent(0),G.Percent(1),G.Percent(2));
                }
            }else if(Watch==TEXT("memory")){
                if(Frame==-WarmupFrames){
                    if(!World->WatchMigration()||!Biosphere::FWinter::Start(*World,true)){
                        Test->AddError(TEXT("No surviving population for thaw"));return true;
                    }
                    World->Migration->Winter->River->Divert(FMath::RoundToInt(Biosphere::Banks.FilmDiversion*Biosphere::Banks.Hz));
                }
                auto& Field=*World->Migration->Winter->River;
                Field.Lens=1.-FMath::SmoothStep(.04,.18,T)+FMath::SmoothStep(.84,.98,T);
                Field.View(*World,T*Biosphere::Banks.Duration);
                if(Frame==Frames-1)UE_LOG(LogTemp,Display,TEXT("River film range=%d found=%d calls=%d parent=%d misses=%d"),Field.Route+1,Field.Found,Field.ByCall,Field.ByParent,Field.Wrong);
            }else if(Watch==TEXT("iceage")){
                if(Frame==-WarmupFrames&&(!World->WatchMigration()||!Biosphere::FWinter::Start(*World))){
                    Test->AddError(TEXT("Ice age requires a populated migration survey"));return true;
                }
                auto& Era=*World->Migration->Winter;
                Era.Pack=T<Biosphere::WinterLaw.Map;
                Era.Seek(*World,T);
                if(Frame>=0&&Frame%60==0){
                    const auto& A=Era.At(World->Follow);
                    UE_LOG(LogTemp,Display,TEXT("Glacier frame=%d gen=%d route=%d elk=%d wolves=%d km=%.1f"),Frame,Era.Generation,World->Follow,A.Elk,A.Wolves,A.TravelKm);
                }
            }else if(Watch==TEXT("homecoming")){
                if(Frame==-WarmupFrames){
                    if(!World->WatchMigration()){Test->AddError(TEXT("No live migration"));return true;}
                    World->Examine(EKeys::Enter);
                    auto& Route=World->Migration->Tracks[World->Follow];
                    FParse::Value(FCommandLine::Get(),TEXT("SoulSet="),Route.FamilySeed);
                    World->Examine(EKeys::W);
                    World->Examine(EKeys::K);
                    UE_LOG(LogTemp,Display,TEXT("Homecoming seed=%d route=%u members=%d"),Route.FamilySeed,Route.Key,Route.Members);
                    if(World->FamilyRoot<0){Test->AddError(TEXT("No marked elk"));return true;}
                }
                // Fixed lighting rigs for paired visual reviews. Keep the same
                // date, animal and camera by directing the sky after tracking.
                constexpr const TCHAR* Conditions[]={TEXT("noon"),TEXT("gold"),TEXT("storm"),TEXT("aurora")};
                const bool Study=Lighting==TEXT("study");
                const int Block=Study?FMath::Max(1,Frames/int(UE_ARRAY_COUNT(Conditions))):Frames;
                const int At=FMath::Max(0,Frame)%Block;
                const FString Rig=Study?Conditions[FMath::Min(3,FMath::Max(0,Frame)/Block)]:Lighting;
                const double Cursor=Study?double(At)/FMath::Max(1,Block-1):T;
                World->SeekReturn(FMath::Max(0.,Cursor));
                if(!Rig.IsEmpty()){
                    const auto Up=World->Axis;
                    const auto North=FVector::VectorPlaneProject(FVector::UpVector,Up).GetSafeNormal().RotateAngleAxis(World->Heading,Up);
                    const auto Side=Up^North;
                    const bool Storm=Rig==TEXT("storm"),Polar=Rig==TEXT("aurora");
                    const double Height=Storm?-.18:Polar?-.65:Rig==TEXT("gold")?.13:.89;
                    const double SideLight=Rig==TEXT("noon")?-.88:.42;
                    const auto Sunward=(North+SideLight*Side).GetSafeNormal();
                    World->Light=Up*Height+Sunward*FMath::Sqrt(1.-Height*Height);
                    auto& Sky=World->States[World->ActiveWorld];
                    Sky.Storm=Storm?1.:0.;
                    Sky.Aurora=Polar?1.:0.;
                    Sky.Flash=0.;
                    const double Sec=double(At)/FramesPerSecond;
                    Sky.LocalTurns=Sec/180.;
                    if(Storm){
                        Sky.Front=(Up+North*.012+Side*.004).GetSafeNormal();
                        Sky.StrikeNumber=FMath::FloorToDouble(Sec/1.5);
                        Sky.StrikeAge=FMath::Frac(Sec/1.5);
                        Sky.Flash=FMath::Exp(-Sky.StrikeAge*14.);
                    }
                    if(Polar)Sky.MagneticPole=Up*Sky.OvalSin+North*FMath::Sqrt(FMath::Max(0.,1.-FMath::Square(Sky.OvalSin)));
                }
                World->Refresh();
            }else if(Watch==TEXT("wolfkin")){
                if(Frame==-WarmupFrames){
                    World->LiveRanges=true;
                    if(!World->WatchMigration()){Test->AddError(TEXT("No live migration"));return true;}
                    int Years=0;uint32 Home=0,Native=0;
                    FParse::Value(FCommandLine::Get(),TEXT("RangeYears="),Years);
                    FParse::Value(FCommandLine::Get(),TEXT("WolfHome="),Home);
                    FParse::Value(FCommandLine::Get(),TEXT("WolfNative="),Native);
                    const auto& Map=*World->Migration;
                    double AdvanceS=0;
                    FParse::Value(FCommandLine::Get(),TEXT("WolfSeconds="),AdvanceS);
                    if(!FMath::IsFinite(AdvanceS)||AdvanceS<0||AdvanceS>Biosphere::TrailLaw.SecondsPerDay){
                        Test->AddError(TEXT("Invalid observation time"));return true;
                    }
                    World->SetDay(Map.Epoch+Map.Year*FMath::Clamp(Years,0,50)+AdvanceS/Biosphere::TrailLaw.SecondsPerDay,true);
                    if(!World->WatchWolf((uint64(Home)<<32)|Native)){Test->AddError(TEXT("No matching wolf record"));return true;}
                    int Kin=0;
                    if(FParse::Value(FCommandLine::Get(),TEXT("WolfKin="),Kin)){
                        if(Kin<0){World->WolfAction(EKeys::Tab);Kin=-Kin;}
                        if(Kin<1||Kin>World->WolfLens->List().Num()){Test->AddError(TEXT("Missing relative"));return true;}
                        for(int K=1;K<Kin;K++)World->WolfAction(EKeys::Down);
                        if(!World->WolfAction(EKeys::Enter)){Test->AddError(TEXT("Could not follow relative"));return true;}
                    }
                    if(FParse::Param(FCommandLine::Get(),TEXT("WolfDaylight"))&&!World->WolfAction(EKeys::T)){
                        Test->AddError(TEXT("No daylight for this wolf"));return true;
                    }
                    FString Group;
                    if(FParse::Value(FCommandLine::Get(),TEXT("TrailScope="),Group)){
                        if(!World->WolfAction(EKeys::E)){Test->AddError(TEXT("No local observatory"));return true;}
                        const auto& Scope=World->WolfLens->Scope;
                        if(Scope.Hunter!=(Group==TEXT("hunters")))World->WolfAction(EKeys::Tab);
                        if(Scope.Track==INDEX_NONE||Scope.Hunter!=(Group==TEXT("hunters"))){
                            Test->AddError(TEXT("Could not select local population"));return true;
                        }
                    }
                    World->ClockPaused=Frames==1;
                }
                if(Frame>0){World->TickDay(1.f/FramesPerSecond);World->TickEcology(1./FramesPerSecond);}
                World->TrackMigration(-1);World->Refresh();
                if(Frame==0||Frame==Frames-1){
                    const auto& Lens=*World->WolfLens;
                    const auto& S=Lens.Wolf;
                    UE_LOG(LogTemp,Display,TEXT("WolfLens frame=%d birth=%u/%u range=%d home=%d slot=%d local=%d step=%d children=%d living=%d died=%d"),
                        Frame,uint32(S.Key>>32),uint32(S.Key),S.Track+1,S.Home+1,S.Slot,S.LocalId,Lens.Step,Lens.Children.Num(),Lens.Living.Num(),S.Died);
                }
            }else if(Watch==TEXT("anatomy")||Watch==TEXT("migration")||Watch==TEXT("year")||Watch==TEXT("wolves")||Watch==TEXT("biomes")||Watch==TEXT("minerals")||Watch==TEXT("population")){
                if(Frame==-WarmupFrames){
                    if(Watch==TEXT("year"))World->LiveRanges=true;
                    if(!World->WatchMigration()){Test->AddError(TEXT("No live migration"));return true;}
                    if(Watch==TEXT("year")&&FParse::Param(FCommandLine::Get(),TEXT("RemoveWolves")))World->RemoveWolves();
                    using Biosphere::EAtlas;
                    if(Watch==TEXT("anatomy")){
                        World->TrackMigration(1);
                        World->Examine(EKeys::Enter);
                        World->Examine(EKeys::W);
                        World->Examine(EKeys::D);
                        World->Examine(EKeys::Down);
                        World->Examine(EKeys::A);
                    }
                    if(Watch==TEXT("year"))World->WatchYear();
                    if(Watch==TEXT("wolves"))World->PackView=true;
                    if(Watch==TEXT("biomes"))World->Atlas=EAtlas::Biomes;
                    if(Watch==TEXT("minerals"))World->Atlas=EAtlas::Minerals;
                    if(Watch==TEXT("population"))World->Atlas=EAtlas::Population;
                }
                const double Flight=Watch==TEXT("migration")?T:Watch==TEXT("wolves")?1.:0.;
                int Years=0;
                if(Watch==TEXT("year")&&FParse::Value(FCommandLine::Get(),TEXT("RangeYears="),Years)){
                    auto& Map=*World->Migration;
                    World->SetDay(Map.Epoch+T*Map.Year*FMath::Clamp(Years,1,50));
                    if(Frame>=0&&(Frame%30==0||Frame==Frames-1)){
                        const auto& C=Map.Tracks[World->Follow];
                        UE_LOG(LogTemp,Display,TEXT("Range frame=%d tick=%d elk=%d wolves=%d grass=%.3f starved=%d"),Frame,C.Life.Step,C.GrazersAlive(),C.WolvesAlive(),C.Life.Cover(),C.Life.Starved);
                    }
                }else if(Frame>0){World->TickDay(1.f/FramesPerSecond);World->TickEcology(1./FramesPerSecond);}
                if(Watch==TEXT("anatomy")&&Frames>1&&Frame==Frames*2/3)World->Examine(EKeys::B);
                World->TrackMigration(Watch==TEXT("anatomy")?-1.:Flight);
                World->Refresh();
                if(Frame>=0&&(Frame%30==0||Frame==Frames-1)){
                    const auto H=World->Migration->Locate(*World,World->Follow);
                    UE_LOG(LogTemp,Display,TEXT("Passage frame=%d route=%d day=%.8f distance_m=%.2f speed_mpd=%.1f biome=%s"),
                        Frame,World->Follow,World->SystemDays,H.Distance,H.Speed,World->Here.Habitat().Name);
                }
            }else if(Watch.StartsWith(TEXT("land"))&&Watch!=TEXT("landfall")){
                // The hand's land (ValeFilm.cpp): a scripted hand on live state of its own.
                if(Frame==-WarmupFrames){
                    World->LiveRanges=true;World->Refresh();
                    if(!World->VisitVillage(0)||!World->OpenLand(World->FolkVisit)){Test->AddError(TEXT("No land to open on this world"));return true;}
                }
                World->OpenVale->Film(Watch,FMath::Max(Frame,0)/double(FramesPerSecond),Frame>0?1.f/FramesPerSecond:1.f/120);
            }else if(Watch==TEXT("folkatlas")){
                // The atlas population layer over the villages of the live folk map.
                if(Frame==-WarmupFrames){
                    World->LiveRanges=true;
                    if(!World->WatchMigration()){Test->AddError(TEXT("No live migration"));return true;}
                    World->Atlas=Biosphere::EAtlas::Population;
                    World->Refresh();
                    if(!World->Folk||World->Folk->Villages.IsEmpty()){Test->AddError(TEXT("No folk villages on this world"));return true;}
                }
                World->AdvanceFolk(World->SystemDays);
                World->Axis=World->Folk->Villages[0].Direction;
                World->Altitude=World->Requested=World->Radius()*1.5;World->Heading=World->PitchOffset=0;
                World->Refresh();
                if(Frame>=0)UE_LOG(LogTemp,Display,TEXT("Folk atlas frame=%d villages=%d living=%d"),Frame,World->Folk->Villages.Num(),World->FolkLiving);
            }else if(Watch==TEXT("folk")){
                // Live folk with isolated state: visit the first village, let local days pass
                // on the live path, give a meteor gift through the live act, open the journal.
                const auto& Acts=Biosphere::FFolkRules::Shared().Acts;
                if(Frame==-WarmupFrames){
                    World->LiveRanges=true;World->Refresh();
                    if(!World->VisitVillage(0)){Test->AddError(TEXT("No folk villages on this world"));return true;}
                    World->PlaceVillageCamera(1.);
                    // Some 40 local days on, at the hour of that day when the sun stands
                    // nearest 35 degrees over the village, so the still is in daylight.
                    const auto& Map=*World->Folk;
                    const FVector Village=Map.Villages[0].Direction;
                    double Best=.5,Miss=1e9;
                    for(int K=0;K<48;K++){
                        const double Hour=(K+.5)/48.;
                        World->SetDay(Map.Epoch+(Map.Day+40+Hour)*Map.LocalDay);
                        const double Off=FMath::Abs((World->Poses[World->ActiveWorld].LocalSun|Village)-.57);
                        if(Off<Miss){Miss=Off;Best=Hour;}
                    }
                    World->SetDay(Map.Epoch+(Map.Day+40+Best)*Map.LocalDay);
                    UE_LOG(LogTemp,Display,TEXT("Folk capture hour_of_local_day=%.3f sun_height_sin=%.2f"),Best,World->Poses[World->ActiveWorld].LocalSun|Village);
                }
                World->AdvanceFolk(World->SystemDays);
                if(Frame==-2){
                    const int Gift=Acts.IndexOfByPredicate([](const auto& A){return A.Id==TEXT("meteor-gift");});
                    if(!World->GiveVillage(Gift)){Test->AddError(TEXT("Meteor gift refused"));return true;}
                    // Read an adult at work who weighed a runner-up.
                    const auto& V=World->Folk->Villages[World->FolkVisit];
                    for(int I=0;I<V.Folk.Num();I++){
                        const auto& F=V.Folk[I];
                        if(F.Alive()&&F.Days&&F.Runner!=255&&World->Folk->Day-F.Life.Born>=Biosphere::FolkLaw.AdultYears*World->Folk->DaysPerYear){World->FolkPerson=I;break;}
                    }
                    World->FolkJournal=true;
                }
                World->PlaceVillageCamera(1.);World->Refresh();
                if(Frame>=0){
                    const auto& Panel=World->BuildVillagePanel();
                    UE_LOG(LogTemp,Display,TEXT("Folk capture frame=%d day=%d village=%d living=%d person=%d panel_build_ms=%.3f altitude=%.0f"),Frame,World->Folk->Day,
                        World->FolkVisit,World->Folk->Villages[World->FolkVisit].Living,World->FolkPerson,Panel.BuildMs,World->Altitude);
                }
            }else if(Watch==TEXT("folkcircles")||Watch==TEXT("folkcircleshouse")||Watch==TEXT("folkcirclesfar")){
                // Folk up close with isolated state: the first village at the close height (or the overview),
                // the clock running, a person at work selected, coloured by doing (or by house). The take starts three seconds
                // before a local day ends on a day whose end falls in daylight, so new tasks set people walking.
                using namespace Biosphere;
                if(Frame==-WarmupFrames){
                    World->LiveRanges=true;World->Refresh();
                    World->FolkClose=Watch!=TEXT("folkcirclesfar");World->FolkPanels=false;
                    if(!World->VisitVillage(0)){Test->AddError(TEXT("No folk villages on this world"));return true;}
                    World->FolkTint=uint8(Watch==TEXT("folkcircles")?EFolkTint::Doing:EFolkTint::House);
                    const auto& Map=*World->Folk;
                    const FVector Village=Map.Villages[0].Direction;
                    const double Rate=FMath::Abs(World->SolarWorlds[World->ActiveWorld].SpinHours)/(24.*World->RotationSeconds); // Earth days per real second
                    const double Ahead=3.*Rate;
                    int Best=1;double Miss=1e9;
                    for(int D=1;D<=Map.DaysPerYear+1;D++){
                        World->SetDay(Map.Epoch+(Map.Day+D)*Map.LocalDay-Ahead);
                        const double Off=FMath::Abs((World->Poses[World->ActiveWorld].LocalSun|Village)-.55);
                        if(Off<Miss){Miss=Off;Best=D;}
                    }
                    World->SetDay(Map.Epoch+(Map.Day+Best)*Map.LocalDay-Ahead);
                    UE_LOG(LogTemp,Display,TEXT("Folk circles start day=%d lead_s=3 sun_height_sin=%.2f close=%d"),Map.Day+Best,World->Poses[World->ActiveWorld].LocalSun|Village,World->FolkClose);
                }
                if(Frame>0)World->TickDay(1.f/FramesPerSecond);
                World->AdvanceFolk(World->SystemDays);
                if(Frame==-2){
                    // Select an adult at work at the commons (teaching, making or building), else any adult at work.
                    const auto& V=World->Folk->Villages[World->FolkVisit];
                    int Pick=INDEX_NONE;
                    for(int Pass=0;Pass<2&&Pick<0;Pass++)for(int I=0;I<V.Folk.Num()&&Pick<0;I++){
                        const auto& F=V.Folk[I];
                        if(!F.Alive()||!World->Folk->Adult(F))continue;
                        const auto A=FFolkNear::Act(*World->Folk,F);
                        if(Pass==0?(A==EFolkAct::Teach||A==EFolkAct::Make||A==EFolkAct::Build):(A!=EFolkAct::None&&A!=EFolkAct::Rest))Pick=I;
                    }
                    if(Pick>=0)World->FolkPerson=Pick;
                    World->FolkJournal=true;
                }
                // Profile takes hide the circles for the second half, to compare frame cost.
                World->FolkCirclesOff=Profile&&Frame>=Frames/2;
                World->TickFolkNear(Frame>0?1.f/FramesPerSecond:0.f);
                World->PlaceVillageCamera(1.);World->Refresh();
#if WITH_EDITOR
                if(Frame==-WarmupFrames&&GShaderCompilingManager)GShaderCompilingManager->FinishAllCompilation();
#endif
                if(Frame>=0&&(Frame%30==0||Frame==Frames-1)&&World->FolkNear){
                    const auto& N=*World->FolkNear;
                    int OnScreen=0,Under=0,Crowded=0;World->MeasureFolkNear(OnScreen,Under,Crowded); // panels as drawn in the previous frame
                    UE_LOG(LogTemp,Display,TEXT("Folk circles frame=%d day=%d living=%d circles=%d walking=%d night=%d person=%d near_ms=%.4f altitude=%.0f shown=%d on_screen=%d under_panel=%d overlap_over_half=%d share=%.3f"),Frame,World->Folk->Day,
                        World->Folk->Villages[World->FolkVisit].Living,N.Living,N.Walking,N.Night,World->FolkPerson,World->FolkNearMs,World->Altitude,!World->FolkCirclesOff,
                        OnScreen,Under,Crowded,OnScreen?double(Crowded)/OnScreen:0.);
                }
            }else if(Watch==TEXT("folkfollow")||Watch==TEXT("folkhover")){
                // Watching one person, the first village in daylight, close up and coloured by doing. folkfollow selects an adult
                // with a living partner and a living child, follows them at the near zoom with their family lines and house rings;
                // the take starts three seconds before a local day ends and, halfway, skips one whole local day (daylight to
                // daylight, so the sun stands where it stood), which turns the day a second time. folkhover stays in the fitted
                // view with nobody selected and sets the pointer on the adult nearest the open area's centre, so their tag shows.
                using namespace Biosphere;
                const bool Follow=Watch==TEXT("folkfollow");
                if(Frame==-WarmupFrames){
                    World->LiveRanges=true;World->Refresh();
                    World->FolkClose=true;World->FolkPanels=false;
                    if(!World->VisitVillage(0)){Test->AddError(TEXT("No folk villages on this world"));return true;}
                    World->FolkTint=uint8(EFolkTint::Doing);
                    const auto& Map=*World->Folk;
                    const FVector Village=Map.Villages[0].Direction;
                    const double Rate=FMath::Abs(World->SolarWorlds[World->ActiveWorld].SpinHours)/(24.*World->RotationSeconds); // Earth days per real second
                    const double Ahead=3.*Rate;
                    int Best=1;double Miss=1e9;
                    for(int D=1;D<=Map.DaysPerYear+1;D++){
                        World->SetDay(Map.Epoch+(Map.Day+D)*Map.LocalDay-Ahead);
                        const double Off=FMath::Abs((World->Poses[World->ActiveWorld].LocalSun|Village)-.55);
                        if(Off<Miss){Miss=Off;Best=D;}
                    }
                    World->SetDay(Map.Epoch+(Map.Day+Best)*Map.LocalDay-Ahead);
                    UE_LOG(LogTemp,Display,TEXT("Folk follow start day=%d lead_s=3 sun_height_sin=%.2f follow=%d"),Map.Day+Best,World->Poses[World->ActiveWorld].LocalSun|Village,Follow);
                }
                if(Frame>0)World->TickDay(1.f/FramesPerSecond);
                if(Follow&&Frames>1&&Frame==Frames/2){
                    World->SetDay(World->SystemDays+World->Folk->LocalDay);
                    UE_LOG(LogTemp,Display,TEXT("Folk follow skips one local day at frame=%d"),Frame);
                }
                World->AdvanceFolk(World->SystemDays);
                if(Frame==-2){
                    const auto& Map=*World->Folk;
                    const auto& V=Map.Villages[World->FolkVisit];
                    // Of the adults at work with a living partner and child, the one whose partner and children stand
                    // nearest them now (so the family lines land on screen); anyone with a partner and child otherwise.
                    int Pick=INDEX_NONE;
                    if(!World->FolkNear){Test->AddError(TEXT("No close view"));return true;}
                    const auto& Marks=World->FolkNear->Marks;
                    if(Follow)for(int Pass=0;Pass<2&&Pick<0;Pass++){
                        double Nearest=1e18;
                        for(int I=0;I<V.Folk.Num();I++){
                            const auto& F=V.Folk[I];
                            if(!F.Alive()||!Map.Adult(F)||!Marks.IsValidIndex(I))continue;
                            const auto A=FFolkNear::Act(Map,F);
                            if(Pass==0&&(A==EFolkAct::None||A==EFolkAct::Rest))continue;
                            bool Partner=false,Child=false;double Spread=0;
                            for(int B=0;B<V.Folk.Num();B++){
                                const bool P=FFolkNear::Stored(Map,V,EFolkLink::Partner,I,B),C=FFolkNear::Stored(Map,V,EFolkLink::Child,I,B);
                                Partner|=P;Child|=C;
                                if(P||C)Spread=FMath::Max(Spread,FVector2D::Distance(Marks[I].Goal,Marks[B].Goal));
                            }
                            if(Partner&&Child&&Spread<Nearest){Nearest=Spread;Pick=I;}
                        }
                    }
                    if(Follow&&Pick<0){Test->AddError(TEXT("Nobody with a living partner and child"));return true;}
                    World->FolkPerson=Pick;World->FolkJournal=Follow;World->FolkFollow=Follow;
                    if(Follow&&World->FolkNearHeight>0)World->Requested=World->FolkNearHeight;
                }
                World->TickFolkNear(Frame>0?1.f/FramesPerSecond:0.f);
                // The hover take points at the adult whose disc (as last drawn) is nearest the open area's centre.
                if(!Follow&&Frame>=-1&&World->FolkPointer.X<0&&World->FolkNear){
                    const FVector2D Open=World->FolkOpenCentre();
                    double Near=1e18;
                    for(const auto& D:World->FolkNear->Discs){
                        const auto& F=World->Folk->Villages[World->FolkVisit].Folk[D.Slot];
                        if(World->Folk->Adult(F)&&FVector2D::DistSquared(D.C,Open)<Near){Near=FVector2D::DistSquared(D.C,Open);World->FolkPointer=D.C+FVector2D(2,1);}
                    }
                }
                World->PlaceVillageCamera(1.);World->Refresh();
#if WITH_EDITOR
                if(Frame==-WarmupFrames&&GShaderCompilingManager)GShaderCompilingManager->FinishAllCompilation();
#endif
                if(Frame>=0&&(Frame%30==0||Frame==Frames-1)&&World->FolkNear){
                    // Where the selected person stands on screen through the real camera, against the open area's centre.
                    const auto& N=*World->FolkNear;
                    double Off=-1;
                    if(N.Marks.IsValidIndex(World->FolkPerson)&&N.Marks[World->FolkPerson].Id&&World->FolkScreen.X>0){
                        const auto Cam=World->Camera->GetActorQuat();
                        const double F=.5*World->FolkScreen.X/FMath::Tan(FMath::DegreesToRadians(World->Camera->GetCameraComponent()->FieldOfView*.5));
                        const auto P=Cam.UnrotateVector(N.Ground.Point(N.Marks[World->FolkPerson].At,0)-World->EyeMetres);
                        if(P.X>0)Off=FVector2D::Distance(FVector2D(.5*World->FolkScreen.X+F*P.Y/P.X,.5*World->FolkScreen.Y-F*P.Z/P.X),World->FolkOpenCentre());
                    }
                    int OnScreen=0,Under=0,Crowded=0;World->MeasureFolkNear(OnScreen,Under,Crowded);
                    UE_LOG(LogTemp,Display,TEXT("Folk follow frame=%d day=%d night=%d living=%d person=%d following=%d walking_person=%d off_centre_px=%.1f altitude=%.0f lines=%d house=%d children=%d line_dead=%d hover=%d near_ms=%.4f draw_ms=%.3f on_screen=%d under_panel=%d"),
                        Frame,World->Folk->Day,N.Night,N.Living,World->FolkPerson,World->FolkFollow,
                        N.Marks.IsValidIndex(World->FolkPerson)&&N.Marks[World->FolkPerson].At!=N.Marks[World->FolkPerson].Goal,Off,World->Altitude,
                        N.Kin.Lines.Num(),N.Kin.Members.Num(),N.Kin.Children,N.Kin.LineDead,World->FolkHover,World->FolkNearMs,World->FolkDrawMs,OnScreen,Under);
                }
            }else if(Watch==TEXT("folkweb")){
                // Ties and things happening, the first village in daylight in the fitted view. The village's most regarded adult
                // is selected with their regard lines; the circles show standing for the first 8 seconds, then regard toward that
                // person; from 16 seconds local days pass at the village rate x16 (a local day in about 11 s, so the light does
                // not flicker), and each day turn's events show as marks.
                using namespace Biosphere;
                const int Regard=Frames*8/30,Faster=Frames*16/30;
                if(Frame==-WarmupFrames){
                    World->LiveRanges=true;World->Refresh();
                    World->FolkClose=true;World->FolkPanels=false;World->ClockPaused=false;World->FolkRate=0;
                    if(!World->VisitVillage(0)){Test->AddError(TEXT("No folk villages on this world"));return true;}
                    World->FolkTint=uint8(EFolkTint::Standing);World->FolkLines=uint8(EFolkLines::Regard);
                    const auto& Map=*World->Folk;
                    const FVector Village=Map.Villages[0].Direction;
                    const double Rate=FMath::Abs(World->SolarWorlds[World->ActiveWorld].SpinHours)/(24.*World->RotationSeconds); // Earth days per real second
                    const double Ahead=20.*Rate; // the first day turn falls just after the clock speeds up
                    int Best=1;double Miss=1e9;
                    for(int D=1;D<=Map.DaysPerYear+1;D++){
                        World->SetDay(Map.Epoch+(Map.Day+D)*Map.LocalDay-Ahead);
                        const double Off=FMath::Abs((World->Poses[World->ActiveWorld].LocalSun|Village)-.55);
                        if(Off<Miss){Miss=Off;Best=D;}
                    }
                    World->SetDay(Map.Epoch+(Map.Day+Best)*Map.LocalDay-Ahead);
                    UE_LOG(LogTemp,Display,TEXT("Folk web start day=%d lead_s=20 sun_height_sin=%.2f"),Map.Day+Best,World->Poses[World->ActiveWorld].LocalSun|Village);
                }
                if(Frame>0)World->TickVillageDay(1.f/FramesPerSecond);
                World->AdvanceFolk(World->SystemDays);
                if(Frame==-2){
                    // The most regarded living adult; of equals, the one with the most stored ties either way.
                    const auto& Map=*World->Folk;
                    const auto& V=Map.Villages[World->FolkVisit];
                    int Pick=INDEX_NONE,Most=-1;
                    for(int I=0;I<V.Folk.Num();I++){
                        const auto& F=V.Folk[I];
                        if(!F.Alive()||!Map.Adult(F))continue;
                        FFolkWeb W;FFolkNear::Webs(Map,World->FolkVisit,I,W);
                        const int Score=F.Standing*1000+W.Lines.Num();
                        if(Pick<0||Score>Most){Most=Score;Pick=I;}
                    }
                    if(Pick<0){Test->AddError(TEXT("No adult in the first village"));return true;}
                    World->FolkPerson=Pick;World->FolkJournal=true;
                }
                if(Frame==Regard)World->FolkTint=uint8(EFolkTint::Regard);
                if(Frame==Faster)World->FolkRate=uint8(FMath::Min(2,FFolkNearLaw::Rates-1));
                World->TickFolkNear(Frame>0?1.f/FramesPerSecond:0.f);
                World->PlaceVillageCamera(1.);World->Refresh();
#if WITH_EDITOR
                if(Frame==-WarmupFrames&&GShaderCompilingManager)GShaderCompilingManager->FinishAllCompilation();
#endif
                if(Frame>=0&&World->FolkNear){
                    const auto& N=*World->FolkNear;
                    const bool Turn=N.Arrived.Num()>0;
                    if(Frame%30==0||Frame==Frames-1||Turn){
                        int OnScreen=0,Under=0,Crowded=0;World->MeasureFolkNear(OnScreen,Under,Crowded);
                        UE_LOG(LogTemp,Display,TEXT("Folk web frame=%d day=%d night=%d living=%d person=%d tint=%d rate=x%d regard_lines=%d warm=%d cold=%d standing=%d rank=%d leaders=%d arrived=%d marks=%d waiting=%d taken=%lld shown=%lld unseen=%lld nobody=%lld dropped=%lld near_ms=%.4f draw_ms=%.3f on_screen=%d under_panel=%d"),
                            Frame,World->Folk->Day,N.Night,N.Living,World->FolkPerson,World->FolkTint,FolkNearLaw.DayRates[World->FolkRate],N.Web.Lines.Num(),N.Web.Warm,N.Web.Cold,
                            N.Web.Standing,N.Web.Rank,N.Leading.Num(),N.Arrived.Num(),N.Happenings.Num(),N.Queue.Num(),N.Taken,N.Shown,N.Unseen,N.Nobody,N.Dropped,
                            World->FolkNearMs,World->FolkDrawMs,OnScreen,Under);
                    }
                }
            }else if(Watch==TEXT("folkhouse")){
                // Houses and dynasties: the first village after HouseYears local years (the map advanced on the live clock path,
                // AdvanceFolk), in daylight, fitted view coloured by house with the leading houses list. The adult with a living
                // child whose house is deepest is selected; at 3 s the house opens (tree panel, ground lines, card); at 8 s and
                // 13 s a living person in the tree is clicked through the game's click path; from 18 s the pointer rests on a
                // dead member of the line; at 23 s the circles show regard toward the house.
                using namespace Biosphere;
                constexpr int HouseYears=80; // local years the village has lived before the take
                const int Open=Frames*3/30,First=Frames*8/30,Second=Frames*13/30,Point=Frames*18/30,Regard=Frames*23/30;
                if(Frame==-WarmupFrames){
                    World->LiveRanges=true;World->Refresh();
                    World->FolkClose=true;World->FolkPanels=false;World->ClockPaused=false;World->FolkRate=0;World->FolkHouseShown=false;
                    if(!World->VisitVillage(0)){Test->AddError(TEXT("No folk villages on this world"));return true;}
                    {
                        auto& Map=*World->Folk;
                        const int Goal=Map.Day+HouseYears*Map.DaysPerYear;
                        const double T0=FPlatformTime::Seconds();
                        World->SetDay(Map.Epoch+(Goal+.5)*Map.LocalDay);
                        for(int K=0;K<1000000&&Map.Day<Goal;K++)World->AdvanceFolk(World->SystemDays);
                        UE_LOG(LogTemp,Display,TEXT("Folk house aged years=%d day=%d living=%d seconds=%.1f"),HouseYears,Map.Day,Map.Living(),FPlatformTime::Seconds()-T0);
                    }
                    World->FolkTint=uint8(EFolkTint::House);
                    const auto& Map=*World->Folk;
                    const FVector Village=Map.Villages[0].Direction;
                    const double Rate=FMath::Abs(World->SolarWorlds[World->ActiveWorld].SpinHours)/(24.*World->RotationSeconds);
                    const double Ahead=31.*Rate; // no day turn during the take
                    int Best=1;double Miss=1e9;
                    for(int D=1;D<=Map.DaysPerYear+1;D++){
                        World->SetDay(Map.Epoch+(Map.Day+D)*Map.LocalDay-Ahead);
                        const double Off=FMath::Abs((World->Poses[World->ActiveWorld].LocalSun|Village)-.55);
                        if(Off<Miss){Miss=Off;Best=D;}
                    }
                    World->SetDay(Map.Epoch+(Map.Day+Best)*Map.LocalDay-Ahead);
                    World->AdvanceFolk(World->SystemDays);
                    World->VisitVillage(0);
                    UE_LOG(LogTemp,Display,TEXT("Folk house start day=%d sun_height_sin=%.2f"),Map.Day,World->Poses[World->ActiveWorld].LocalSun|Village);
                }
                if(Frame>0)World->TickVillageDay(1.f/FramesPerSecond);
                World->AdvanceFolk(World->SystemDays);
                auto& Near=World->FolkNear;
                if(Frame==-2){
                    // Of the adults with a living child, one whose house is at least DeepGenerations deep, with the most ties toward it.
                    const auto& Map=*World->Folk;
                    const auto& V=Map.Villages[World->FolkVisit];
                    constexpr int DeepGenerations=5; // generations that count as deep for the pick
                    int Pick=INDEX_NONE,Gens=-1,Size=-1,Most=-1;
                    for(int I=0;I<V.Folk.Num();I++){
                        const auto& F=V.Folk[I];
                        if(!F.Alive()||!Map.Adult(F))continue;
                        bool Child=false;for(int B=0;B<V.Folk.Num()&&!Child;B++)Child=FFolkNear::Stored(Map,V,EFolkLink::Child,I,B);
                        if(!Child)continue;
                        FFolkTree Tr;FFolkNear::Trees(Map,World->FolkVisit,I,Tr);
                        const int Deep=FMath::Min(Tr.Generations,DeepGenerations),Held=Tr.Warm+Tr.Cold; // deep enough, then most regarded, then largest
                        if(Deep>Gens||(Deep==Gens&&(Held>Size||(Held==Size&&Tr.Members>Most)))){Gens=Deep;Size=Held;Most=Tr.Members;Pick=I;}
                    }
                    if(Pick<0){Test->AddError(TEXT("No adult with a living child"));return true;}
                    World->FolkPerson=Pick;World->FolkJournal=true;
                }
                if(Frame==Open){World->FolkHouseShown=true;World->EnterFolkClose(false);}
                // A click on a living member of the tree as last drawn: first the selected person's eldest living kin in the
                // tree above them (else a living child), then a living member in another generation.
                if((Frame==First||Frame==Second)&&Near&&Near->TreeAt.Num()==Near->Tree.Nodes.Num()){
                    const auto& Tr=Near->Tree;
                    int Pick=INDEX_NONE;
                    const int Me=Tr.Find(Tr.Id);
                    const int MyGen=Me>=0?Tr.Nodes[Me].Gen:0;
                    for(int K=0;K<Tr.Nodes.Num();K++){
                        const auto& N=Tr.Nodes[K];
                        if(N.Slot<0||N.Outside||N.Slot==World->FolkPerson)continue;
                        const bool Good=Frame==First?N.Gen<MyGen:N.Gen!=MyGen;
                        if(Pick<0||(Good&&(Tr.Nodes[Pick].Gen==MyGen||(Frame==First?N.Gen<Tr.Nodes[Pick].Gen:FMath::Abs(N.Gen-MyGen)>FMath::Abs(Tr.Nodes[Pick].Gen-MyGen)))))Pick=K;
                    }
                    if(Pick>=0){
                        const int16 Was=World->FolkPerson;
                        World->FolkPanelClick(Near->TreeAt[Pick]*Near->TreeUnit);
                        UE_LOG(LogTemp,Display,TEXT("Folk house click frame=%d node=%d id=%d gen=%d selected_before=%d after=%d"),Frame,Pick,Tr.Nodes[Pick].Id,Tr.Nodes[Pick].Gen,Was,World->FolkPerson);
                    }
                }
                // The pointer on the dead member of the line drawn nearest the tree's middle.
                if(Frame==Point&&Near){
                    const auto& Tr=Near->Tree;
                    int Pick=INDEX_NONE;double Best=1e18;
                    const FVector2D Mid=Near->TreeBox.bIsValid?Near->TreeBox.GetCenter():FVector2D::ZeroVector;
                    for(int K=0;K<Tr.Nodes.Num()&&K<Near->TreeAt.Num();K++)if(Tr.Nodes[K].Row>=0&&FVector2D::DistSquared(Near->TreeAt[K],Mid)<Best){Best=FVector2D::DistSquared(Near->TreeAt[K],Mid);Pick=K;}
                    if(Pick>=0){
                        World->FolkMouse=Near->TreeAt[Pick]*Near->TreeUnit;
                        UE_LOG(LogTemp,Display,TEXT("Folk house points at the dead id=%d words=%s"),Tr.Nodes[Pick].Id,*FFolkNear::TreeWords(*World->Folk,World->Folk->Villages[World->FolkVisit],Tr,Pick));
                    }
                }
                if(Frame==Regard){World->FolkMouse=FVector2D(-1,-1);World->FolkTint=uint8(EFolkTint::HouseRegard);}
                World->TickFolkNear(Frame>0?1.f/FramesPerSecond:0.f);
                World->PlaceVillageCamera(1.);World->Refresh();
#if WITH_EDITOR
                if(Frame==-WarmupFrames&&GShaderCompilingManager)GShaderCompilingManager->FinishAllCompilation();
#endif
                if(Frame>=0&&(Frame%30==0||Frame==Frames-1)&&Near){
                    const auto& Tr=Near->Tree;
                    int OnScreen=0,Under=0,Crowded=0;World->MeasureFolkNear(OnScreen,Under,Crowded);
                    UE_LOG(LogTemp,Display,TEXT("Folk house frame=%d day=%d person=%d house=%d shown=%d tint=%d generations=%d members=%d living=%d dead=%d not_shown=%d nodes=%d descent=%d standing=%lld rank=%d of %d warm=%d cold=%d resents=%d resented_by=%d heirs=%d tree_ms=%.3f draw_ms=%.3f parts_read_ground_marks_house_legend=%.3f/%.3f/%.3f/%.3f/%.3f on_screen=%d under_panel=%d"),
                        Frame,World->Folk->Day,World->FolkPerson,Tr.House,World->FolkHouseShown,World->FolkTint,Tr.Generations,Tr.Members,Tr.Living,Tr.Dead,Tr.Hidden,Tr.Nodes.Num(),Tr.Descent.Num(),
                        Tr.Standing,Tr.Rank,Tr.Houses,Tr.Warm,Tr.Cold,Tr.Resents.Num(),Tr.ResentedBy.Num(),Tr.Heirs.Num(),Tr.Ms,World->FolkDrawMs,Near->DrawParts[0],Near->DrawParts[1],Near->DrawParts[2],Near->DrawParts[3],Near->DrawParts[4],OnScreen,Under);
                }
            }else if(Watch==TEXT("folkmind")){
                // The mind on the circles: after MindYears local years (the live clock path), the village of the adult who still
                // feels memories about the most living people (then whose felt memories sum lowest), in daylight; they are selected:
                // the card shows mood, needs and what they remember. The lines cycle family, regard, both, memories (3, 5,
                // 7 s); at 12 s the circles show mood; at 15 s the person in the village's deepest house is selected, the house
                // opens and the wheel zooms the tree about them (names under the nodes); at 21 s the house closes, the first
                // person is selected again and a whole local day passes (daylight to daylight), and
                // again at 25 s, so the day turns' events come through the queue as named marks.
                using namespace Biosphere;
                constexpr int MindYears=20; // local years the village has lived before the take
                static int MindVillage=0,MindPerson=-1;
                const int Regard=Frames*3/30,Both=Frames*5/30,Memory=Frames*7/30,Mood=Frames*12/30,House=Frames*15/30,Zoom=Frames*16/30,Close=Frames*21/30,Day2=Frames*25/30;
                if(Frame==-WarmupFrames){
                    World->LiveRanges=true;World->Refresh();
                    World->FolkClose=true;World->FolkPanels=false;World->ClockPaused=false;World->FolkRate=0;World->FolkHouseShown=false;
                    World->FolkLines=uint8(EFolkLines::Family);World->FolkTint=uint8(EFolkTint::House);
                    if(!World->VisitVillage(0)){Test->AddError(TEXT("No folk villages on this world"));return true;}
                    {
                        auto& Map=*World->Folk;
                        const int Goal=Map.Day+MindYears*Map.DaysPerYear;
                        const double T0=FPlatformTime::Seconds();
                        World->SetDay(Map.Epoch+(Goal+.5)*Map.LocalDay);
                        for(int K=0;K<1000000&&Map.Day<Goal;K++)World->AdvanceFolk(World->SystemDays);
                        UE_LOG(LogTemp,Display,TEXT("Folk mind aged years=%d day=%d living=%d seconds=%.1f"),MindYears,Map.Day,Map.Living(),FPlatformTime::Seconds()-T0);
                    }
                    const auto& Map=*World->Folk;
                    {
                        int Lined=-1,Lowest=MAX_int32;
                        for(int Vi=0;Vi<Map.Villages.Num();Vi++)for(int I=0;I<Map.Villages[Vi].Folk.Num();I++){
                            const auto& F=Map.Villages[Vi].Folk[I];
                            if(!F.Alive()||!Map.Adult(F))continue;
                            FFolkRecall R;FFolkNear::Recalls(Map,Vi,I,R);
                            int Sum=0;for(const auto& It:R.Felt)Sum+=It.Felt;
                            if(R.Lines.Num()>Lined||(R.Lines.Num()==Lined&&Sum<Lowest)){Lined=R.Lines.Num();Lowest=Sum;MindVillage=Vi;}
                        }
                    }
                    const FVector Village=Map.Villages[MindVillage].Direction;
                    const double Rate=FMath::Abs(World->SolarWorlds[World->ActiveWorld].SpinHours)/(24.*World->RotationSeconds);
                    const double Ahead=31.*Rate; // no day turn of its own during the take; the two are jumps of a whole local day
                    int Best=1;double Miss=1e9;
                    for(int D=1;D<=Map.DaysPerYear+1;D++){
                        World->SetDay(Map.Epoch+(Map.Day+D)*Map.LocalDay-Ahead);
                        const double Off=FMath::Abs((World->Poses[World->ActiveWorld].LocalSun|Village)-.55);
                        if(Off<Miss){Miss=Off;Best=D;}
                    }
                    World->SetDay(Map.Epoch+(Map.Day+Best)*Map.LocalDay-Ahead);
                    World->AdvanceFolk(World->SystemDays);
                    World->VisitVillage(MindVillage);
                    UE_LOG(LogTemp,Display,TEXT("Folk mind start day=%d village=%d sun_height_sin=%.2f"),Map.Day,MindVillage,World->Poses[World->ActiveWorld].LocalSun|Village);
                }
                if(Frame>0)World->TickVillageDay(1.f/FramesPerSecond);
                if(Frame==Close||Frame==Day2){
                    World->SetDay(World->SystemDays+World->Folk->LocalDay);
                    if(Frame==Close){World->FolkHouseShown=false;World->FolkPerson=MindPerson;World->EnterFolkClose(false);}
                }
                World->AdvanceFolk(World->SystemDays);
                auto& Near=World->FolkNear;
                if(Frame==-2){
                    const auto& Map=*World->Folk;
                    const auto& V=Map.Villages[World->FolkVisit];
                    int Pick=INDEX_NONE,Lowest=MAX_int32,Most=0,Lined=0;
                    for(int I=0;I<V.Folk.Num();I++){
                        const auto& F=V.Folk[I];
                        if(!F.Alive()||!Map.Adult(F))continue;
                        FFolkRecall R;FFolkNear::Recalls(Map,World->FolkVisit,I,R);
                        if(R.Lines.IsEmpty())continue;
                        int Sum=0;for(const auto& It:R.Felt)Sum+=It.Felt;
                        if(R.Lines.Num()>Lined||(R.Lines.Num()==Lined&&Sum<Lowest)){Lined=R.Lines.Num();Lowest=Sum;Most=R.Felt.Num();Pick=I;}
                    }
                    if(Pick<0){Test->AddError(TEXT("No adult with a memory about someone living"));return true;}
                    World->FolkPerson=Pick;World->FolkJournal=true;MindPerson=Pick;
                    UE_LOG(LogTemp,Display,TEXT("Folk mind picks slot=%d %s memory_lines=%d felt_sum=%d remembered=%d"),Pick,*FolkLabel(Map,V,V.Folk[Pick].Life.Id),Lined,Lowest,Most);
                }
                if(Frame==Regard)World->FolkLines=uint8(EFolkLines::Regard);
                if(Frame==Both)World->FolkLines=uint8(EFolkLines::Both);
                if(Frame==Memory)World->FolkLines=uint8(EFolkLines::Memory);
                if(Frame==Mood)World->FolkTint=uint8(EFolkTint::Mood);
                if(Frame==House){
                    // The adult in the village whose house is deepest, then largest.
                    const auto& Map=*World->Folk;
                    const auto& V=Map.Villages[World->FolkVisit];
                    int Deep=INDEX_NONE,Gens=-1,Members=-1;
                    for(int I=0;I<V.Folk.Num();I++){
                        if(!V.Folk[I].Alive()||!Map.Adult(V.Folk[I]))continue;
                        FFolkTree Tr;FFolkNear::Trees(Map,World->FolkVisit,I,Tr);
                        if(Tr.Generations>Gens||(Tr.Generations==Gens&&Tr.Members>Members)){Gens=Tr.Generations;Members=Tr.Members;Deep=I;}
                    }
                    if(Deep>=0)World->FolkPerson=Deep;
                    World->FolkHouseShown=true;World->EnterFolkClose(false);
                    UE_LOG(LogTemp,Display,TEXT("Folk mind opens house of slot=%d generations=%d members=%d"),Deep,Gens,Members);
                }
                // The wheel over the tree panel, about the selected person's node, a notch every few frames.
                if(Frame>=Zoom&&Frame<Zoom+40&&(Frame-Zoom)%4==0&&Near&&Near->TreeAt.Num()==Near->Tree.Nodes.Num()){
                    const int Me=Near->Tree.Find(Near->Tree.Id);
                    if(Me>=0){
                        const FVector2D At=Near->TreeAt[Me];
                        const FVector2D Px=FVector2D(FMath::Clamp(At.X,Near->TreeBox.Min.X+1,Near->TreeBox.Max.X-1),Near->TreeBox.GetCenter().Y)*Near->TreeUnit;
                        World->FolkTreeWheel(Px,1);
                    }
                }
                World->TickFolkNear(Frame>0?1.f/FramesPerSecond:0.f);
                World->PlaceVillageCamera(1.);World->Refresh();
#if WITH_EDITOR
                if(Frame==-WarmupFrames&&GShaderCompilingManager)GShaderCompilingManager->FinishAllCompilation();
#endif
                if(Frame>=0&&(Frame%30==0||Frame==Frames-1)&&Near){
                    const auto& R=Near->Recall;
                    int Pressing=0;for(const auto& N:R.Needs)Pressing+=N.Pressing;
                    int OnScreen=0,Under=0,Crowded=0;World->MeasureFolkNear(OnScreen,Under,Crowded);
                    UE_LOG(LogTemp,Display,TEXT("Folk mind frame=%d day=%d person=%d tint=%d lines=%d house=%d tree_zoom=%.2f mood=%d pressing=%d remembered=%d memory_lines=%d about_dead=%d marks=%d waiting=%d shown=%lld unseen=%lld dropped=%lld draw_ms=%.3f parts=%.3f/%.3f/%.3f/%.3f/%.3f on_screen=%d under_panel=%d"),
                        Frame,World->Folk->Day,World->FolkPerson,World->FolkTint,World->FolkLines,World->FolkHouseShown,Near->TreeZoom,R.Mood,Pressing,R.Felt.Num(),R.Lines.Num(),R.AboutDead,
                        Near->Happenings.Num(),Near->Queue.Num(),Near->Shown,Near->Unseen,Near->Dropped,World->FolkDrawMs,Near->DrawParts[0],Near->DrawParts[1],Near->DrawParts[2],Near->DrawParts[3],Near->DrawParts[4],OnScreen,Under);
                }
            }else if(Watch==TEXT("folktour")){
                // The aquarium tour (about 90 s): every person is picked by a stories row, never by id, so it runs again after later
                // steps. After TourYears local years, the village whose grief story is strongest, in daylight.
                //  1 (0 s)  the village from above, coloured by doing;
                //  2 (8 s)  stories open; the grief row is clicked: selected and followed;
                //  3 (16 s) their card and memory lines; (21 s) their stat sheet and calling, the village coloured by Might;
                //  4 (27 s) their house (at least three generations, by the village pick): the tree zooms, then the nearest dead relative;
                //  5 (40 s) regard lines with esteem cores, standing colours; the pointer on the most esteemed person;
                //  6 (48 s) circles: colour by circle, the circles panel, feud lines; (52 s) souls: the village soul panel, colour by
                //           Warlike / Peaceful, the card's soul sheet, kindred lines;
                //  7 (56 s) the whole village by mood;
                //  8 (62 s) days at x64 with the headline and named marks; back at x1 in daylight, their log on the card.
                using namespace Biosphere;
                constexpr int TourYears=20;
                static int TourVillage=0,TourPerson=-1;
                auto At=[&](double S){return int(Frames*S/90.);};
                const int Stories=At(8),Click=At(11),Card=At(16),Sheet=At(21),House=At(27),Zoom=At(29),Dead=At(35),Regard=At(40),Circles=At(48),Souls=At(52),Mood=At(56),Fast=At(62),Slow=At(76);
                auto Row=[&](const TCHAR* Id){
                    if(!World->FolkNear)return (const FFolkStory*)nullptr;
                    for(const auto& S:World->FolkNear->Stories.List)if(FCString::Strcmp(FolkNearLaw.Stories[S.Row].Id,Id)==0)return &S;
                    return (const FFolkStory*)nullptr;
                };
                if(Frame==-WarmupFrames){
                    World->LiveRanges=true;World->Refresh();
                    World->FolkClose=true;World->FolkPanels=false;World->ClockPaused=false;World->FolkRate=0;World->FolkHouseShown=false;World->FolkStories=false;
                    World->FolkLines=uint8(EFolkLines::Family);World->FolkTint=uint8(EFolkTint::Doing);World->FolkPerson=INDEX_NONE;World->FolkFollow=false;
                    if(!World->VisitVillage(0)){Test->AddError(TEXT("No folk villages on this world"));return true;}
                    {
                        auto& Map=*World->Folk;
                        const int Goal=Map.Day+TourYears*Map.DaysPerYear;
                        World->SetDay(Map.Epoch+(Goal+.5)*Map.LocalDay);
                        for(int K=0;K<1000000&&Map.Day<Goal;K++)World->AdvanceFolk(World->SystemDays);
                    }
                    const auto& Map=*World->Folk;
                    {
                        // The strongest grief whose griever's house has at least TourGenerations generations (for the tree), else any.
                        constexpr int TourGenerations=3;
                        int64 Strongest=-1;bool Deep=false;
                        for(int Vi=0;Vi<Map.Villages.Num();Vi++){
                            FFolkStories St;FFolkNear::Story(Map,Vi,{},St);
                            for(const auto& S:St.List)if(FolkNearLaw.Stories[S.Row].Read==EStoryRead::Grief){
                                FFolkTree Tr;FFolkNear::Trees(Map,Vi,S.Slot,Tr);
                                const bool D=Tr.Generations>=TourGenerations;
                                if((D&&!Deep)||(D==Deep&&S.Value>Strongest)){Strongest=S.Value;TourVillage=Vi;Deep=D;}
                            }
                        }
                        UE_LOG(LogTemp,Display,TEXT("Folk tour grief house at least %d generations=%d"),TourGenerations,Deep);
                        UE_LOG(LogTemp,Display,TEXT("Folk tour village=%d strongest_grief=%lld living=%d"),TourVillage,Strongest,Map.Villages[TourVillage].Living);
                    }
                    const FVector Village=Map.Villages[TourVillage].Direction;
                    const double Rate=FMath::Abs(World->SolarWorlds[World->ActiveWorld].SpinHours)/(24.*World->RotationSeconds);
                    const double Ahead=64.*Rate; // no day turn before the fast days
                    int Best=1;double Miss=1e9;
                    for(int D=1;D<=Map.DaysPerYear+1;D++){
                        World->SetDay(Map.Epoch+(Map.Day+D)*Map.LocalDay-Ahead);
                        const double Off=FMath::Abs((World->Poses[World->ActiveWorld].LocalSun|Village)-.55);
                        if(Off<Miss){Miss=Off;Best=D;}
                    }
                    // The time of day whose sun stays highest over the slow part (0 to 68 s), so it is daylight throughout.
                    double Back=Ahead,High=-2;
                    for(int K=0;K<96;K++){
                        const double B=Ahead+K*Map.LocalDay/96.;
                        double Low=2;
                        for(const double S:{0.,31.,62.}){World->SetDay(Map.Epoch+(Map.Day+Best)*Map.LocalDay-B+S*Rate);Low=FMath::Min(Low,double(World->Poses[World->ActiveWorld].LocalSun|Village));}
                        if(Low>High){High=Low;Back=B;}
                    }
                    World->SetDay(Map.Epoch+(Map.Day+Best)*Map.LocalDay-Back);
                    World->AdvanceFolk(World->SystemDays);
                    World->VisitVillage(TourVillage);
                    World->FolkPerson=INDEX_NONE;World->FolkJournal=false;
                    UE_LOG(LogTemp,Display,TEXT("Folk tour start day=%d lowest_sun_over_slow_part=%.2f"),Map.Day,High);
                    World->FolkCaption=TEXT("A village from above: one circle per living person, coloured by what they are doing");
                }
                static bool Slowed=false;
                if(Frame==-WarmupFrames)Slowed=false;
                if(Frame==Fast){World->FolkRate=uint8(FFolkNearLaw::SlowRates-1);World->FolkCaption=TEXT("Days at x64: today in the village heads the legend; each day's events come up as sentences");}
                // Back to x1 once the sun is up again, so the person's log is read in daylight.
                if(Frame>=Slow&&!Slowed&&World->Folk){
                    const double Sun=World->Poses[World->ActiveWorld].LocalSun|World->Folk->Villages[World->FolkVisit].Direction;
                    if(Sun>.4||Frame>=Frames-At(4)){Slowed=true;World->FolkRate=0;World->FolkLines=uint8(EFolkLines::Family);World->FolkTint=uint8(EFolkTint::House);
                        if(World->FolkPerson>=0){World->FolkFollow=true;if(World->FolkNearHeight>0)World->Requested=World->FolkNearHeight;}
                        World->FolkCaption=TEXT("Back at x1: the card keeps every day of theirs since they were picked");}
                }
                if(Frame>0)World->TickVillageDay(1.f/FramesPerSecond);
                World->AdvanceFolk(World->SystemDays);
                auto& Near=World->FolkNear;
                if(Frame==Stories){World->FolkStories=true;World->EnterFolkClose(false);World->FolkCaption=TEXT("Stories to watch (O): people picked by a rule over their own state, each with the fact");}
                if(Frame==Click&&Near){
                    // Click the grief row as drawn (the first row if nobody grieves).
                    int16 Want=-1;
                    if(const FFolkStory* G=Row(TEXT("grief")))Want=G->Slot;
                    else if(Near->Stories.List.Num())Want=Near->Stories.List[0].Slot;
                    for(const auto& R:Near->StoryRows)if(R.Value==Want){World->FolkPanelClick(R.Key.GetCenter()*Near->TreeUnit);break;}
                    TourPerson=World->FolkPerson;
                    World->FolkCaption=TEXT("Freshest grief, clicked: selected and followed as they walk");
                    UE_LOG(LogTemp,Display,TEXT("Folk tour picks slot=%d follow=%d"),TourPerson,World->FolkFollow);
                }
                if(Frame==Card){World->FolkStories=false;World->EnterFolkClose(false);
                    // Memory lines if they remember someone living; else family and regard (the card lists memories of the dead).
                    World->FolkLines=uint8(Near&&Near->Recall.Lines.Num()?EFolkLines::Memory:EFolkLines::Both);
                    World->FolkCaption=TEXT("Their card: mood, the needs they feel, what they still remember; lines to whom");}
                if(Frame==Sheet){World->FolkTint=uint8(EFolkTint::Stat);World->FolkStat=0;
                    World->FolkCaption=TEXT("Their sheet: six stats now and inborn, the mark that costs most, their calling; the village by Might (N)");}
                if(Frame==House){World->FolkHouseShown=true;World->FolkLines=uint8(EFolkLines::Family);World->FolkTint=uint8(EFolkTint::Doing);World->EnterFolkClose(false);
                    World->FolkCaption=TEXT("Their house: the family tree, the living and the dead");}
                if(Frame>=Zoom&&Frame<Zoom+40&&(Frame-Zoom)%4==0&&Near&&Near->TreeAt.Num()==Near->Tree.Nodes.Num()){
                    const int Me=Near->Tree.Find(Near->Tree.Id);
                    if(Me>=0){
                        const FVector2D P=Near->TreeAt[Me];
                        World->FolkTreeWheel(FVector2D(FMath::Clamp(P.X,Near->TreeBox.Min.X+1,Near->TreeBox.Max.X-1),Near->TreeBox.GetCenter().Y)*Near->TreeUnit,1);
                    }
                }
                if(Frame>=Dead&&Frame<Regard&&Near&&Near->TreeAt.Num()==Near->Tree.Nodes.Num()){
                    // The pointer on the dead relative nearest them in the tree, as drawn (inside the panel).
                    const int Me=Near->Tree.Find(Near->Tree.Id);
                    int Pick=-1;double Gap=1e18;
                    for(int K=0;K<Near->Tree.Nodes.Num();K++){
                        if(Near->Tree.Nodes[K].Slot>=0||Me<0||!Near->TreeBox.IsInsideOrOn(Near->TreeAt[K]))continue;
                        const double D=FVector2D::DistSquared(Near->TreeAt[K],Near->TreeAt[Me]);
                        if(D<Gap){Gap=D;Pick=K;}
                    }
                    if(Frame==Dead)World->FolkCaption=Pick>=0?TEXT("Pointing at a dead relative: their row in the ledger of the dead"):TEXT("Their house has no dead relative in view");
                    if(Pick>=0)World->FolkMouse=Near->TreeAt[Pick]*Near->TreeUnit;
                }
                if(Frame==Regard){
                    // The fitted view (follow let go) so the most regarded stands in the open, not under a panel.
                    World->FolkHouseShown=false;World->FolkMouse=FVector2D(-1,-1);World->FolkLines=uint8(EFolkLines::Regard);World->FolkTint=uint8(EFolkTint::Standing);
                    World->FolkFollow=false;World->EnterFolkClose(false);
                    World->FolkCaption=TEXT("Regard: warm and cold ties, the pale core their esteem; colour by earned standing; the pointer on the most esteemed");
                }
                if(Frame>=Regard&&Frame<Circles&&Near){
                    // The pointer on the most regarded person's circle as last drawn (their stories row, built here if closed).
                    if(Near->Stories.Day!=World->Folk->Day)FFolkNear::Story(*World->Folk,World->FolkVisit,Near->Household,Near->Stories,&Near->Circles);
                    World->FolkPointer=FVector2D(-1,-1);
                    if(const FFolkStory* Top=Row(TEXT("most-esteemed")))for(const auto& D:Near->Discs)if(D.Slot==Top->Slot&&!World->FolkCovers.ContainsByPredicate([&](const FBox2D& B){return B.IsInsideOrOn(D.C);})){World->FolkPointer=D.C;break;}
                }
                if(Frame==Circles){
                    World->FolkPointer=FVector2D(-1,-1);World->FolkTint=uint8(EFolkTint::Circle);World->FolkCirclesShown=true;World->FolkStories=false;World->EnterFolkClose(false);
                    World->FolkCaption=TEXT("Circles (G): groups read from mutual close regard; dashed lines count grudges between them");
                }
                if(Frame==Souls){
                    World->FolkCirclesShown=false;World->FolkSoulShown=true;World->FolkPointer=FVector2D(-1,-1);World->FolkTint=uint8(EFolkTint::Soul);World->FolkSoulAxis=0;
                    World->FolkLines=uint8(EFolkLines::Kindred);World->FolkCardSoul=true;World->EnterFolkClose(false);
                    World->FolkCaption=TEXT("Souls (M): the village's ten axes; colour by Warlike / Peaceful (K); lines to the nearest and furthest souls");
                }
                if(Frame==Mood){World->FolkCirclesShown=false;World->FolkSoulShown=false;World->FolkCardSoul=false;World->EnterFolkClose(false);World->FolkPointer=FVector2D(-1,-1);World->FolkTint=uint8(EFolkTint::Mood);World->FolkLines=uint8(EFolkLines::Family);
                    World->FolkCaption=TEXT("Mood across the village: dark is low, bright is high; a light bar marks the very low");}
                // Keep the picked person selected (the log is theirs) unless they die.
                World->TickFolkNear(Frame>0?1.f/FramesPerSecond:0.f);
                World->PlaceVillageCamera(1.);World->Refresh();
#if WITH_EDITOR
                if(Frame==-WarmupFrames&&GShaderCompilingManager)GShaderCompilingManager->FinishAllCompilation();
#endif
                if(Frame>=0&&(Frame%30==0||Frame==Frames-1)&&Near){
                    int OnScreen=0,Under=0,Crowded=0;World->MeasureFolkNear(OnScreen,Under,Crowded);
                    UE_LOG(LogTemp,Display,TEXT("Folk tour frame=%d day=%d rate=%d person=%d follow=%d stories=%d story_builds=%d headline_day=%d run_days=%d log_since=%d log_events=%d marks=%d draw_ms=%.3f on_screen=%d under_panel=%d caption=%s"),
                        Frame,World->Folk->Day,World->FolkRate,World->FolkPerson,World->FolkFollow,Near->Stories.List.Num(),Near->Stories.Builds,Near->Headline.Day,Near->Headline.RunDays,
                        Near->Log.Since,Near->Log.Events.Num(),Near->Happenings.Num(),World->FolkDrawMs,OnScreen,Under,*World->FolkCaption);
                }
            }else if(Watch==TEXT("folkhistory")){
                // A village's history at speed (use --seconds 60): the largest village at founding, in daylight, the close view
                // with the history panel, days at the fastest rate (each the simulation's own Advance, as many as the frame's
                // budget allows) until 30 local years have passed since watching began; a meteor (act 1) at year 10 and
                // plenty (act 2) at year 20, as a god would give them; then x1 for 3 s; then all villages from orbit, coloured
                // by starvation, then by mood.
                using namespace Biosphere;
                constexpr int HistoryYears=30;
                static int HVillage=0,Reached=-1,MeteorDay=-1,PlentyDay=-1;
                auto& Near=World->FolkNear;
                if(Frame==-WarmupFrames){
                    World->LiveRanges=true;World->Refresh();
                    World->FolkClose=true;World->FolkPanels=false;World->ClockPaused=false;World->FolkRate=0;World->FolkHouseShown=false;World->FolkStories=false;
                    World->FolkCirclesShown=false;World->FolkSoulShown=false;World->FolkCardSoul=false;World->FolkLines=uint8(EFolkLines::Family);World->FolkFollow=false;
                    World->FolkTableShown=false;World->FolkHistoryShown=false;Reached=MeteorDay=PlentyDay=-1;
                    if(!World->VisitVillage(0)){Test->AddError(TEXT("No folk villages on this world"));return true;}
                    const auto& Map=*World->Folk;
                    int Most=-1;for(int Vi=0;Vi<Map.Villages.Num();Vi++)if(Map.Villages[Vi].Living>Most){Most=Map.Villages[Vi].Living;HVillage=Vi;}
                    // The time of day whose sun stands highest at the village (the fast rates keep the time of day).
                    const FVector Village=Map.Villages[HVillage].Direction;
                    double High=-2,Back=0;
                    for(int K=0;K<96;K++){
                        const double B=K*Map.LocalDay/96.;
                        World->SetDay(Map.Epoch+(Map.Day+1)*Map.LocalDay-B);
                        const double Sun=World->Poses[World->ActiveWorld].LocalSun|Village;
                        if(Sun>High){High=Sun;Back=B;}
                    }
                    World->SetDay(Map.Epoch+(Map.Day+1)*Map.LocalDay-Back);
                    World->AdvanceFolk(World->SystemDays);
                    World->VisitVillage(HVillage);World->FolkPerson=INDEX_NONE;World->FolkJournal=false;World->FolkTint=uint8(EFolkTint::Doing);
                    World->FolkHistoryShown=true;World->EnterFolkClose(true);
                    World->FolkRate=uint8(FFolkNearLaw::Rates-1);
                    World->FolkCaption=TEXT("A village's history (Z): every local day counted as it is lived, at the fastest rate the frame allows");
                    UE_LOG(LogTemp,Display,TEXT("Folk history village=%d living=%d planet=%d day=%d days_per_year=%d"),HVillage,Most,Map.Living(),Map.Day,Map.DaysPerYear);
                }
                const int Per=FMath::Max(1,World->Folk?World->Folk->DaysPerYear:1);
                const int Since=Near?Near->History.Since:-1;
                const int Lived=World->Folk&&Since>=0?World->Folk->Day-Since:0;
                if(Frame>0){
                    if(MeteorDay<0&&Lived>=10*Per){World->GiveVillage(0);MeteorDay=World->Folk->Day;World->FolkCaption=TEXT("Year 10: a meteor (key 1); its day is marked on every chart");}
                    if(PlentyDay<0&&Lived>=20*Per){World->GiveVillage(1);PlentyDay=World->Folk->Day;World->FolkCaption=TEXT("Year 20: plenty (key 2) into the granary; its day is marked on every chart");}
                    if(Reached<0&&(Lived>=HistoryYears*Per||Frame>=Frames-12*FramesPerSecond)){ // 30 years, or the film's last 12 s
                        Reached=Frame;World->FolkRate=0;
                        World->FolkCaption=FString::Printf(TEXT("%.1f local years since watching began: the history as counted, day by day"),Lived/double(Per));
                    }
                    if(Reached>=0&&Frame==Reached+3*FramesPerSecond){
                        World->FolkTableShown=true;World->FolkClose=World->FolkFollow=false;World->Requested=World->OrbitHeight();World->FolkMeasure=uint8(EFolkMeasure::Starved);World->FolkMeasureUp=false;
                        World->FolkCaption=TEXT("All villages (T): sorted and coloured by starvation over the last local year, per 1,000 living");
                    }
                    if(Reached>=0&&Frame==Reached+9*FramesPerSecond){World->FolkMeasure=uint8(EFolkMeasure::Mood);World->FolkCaption=TEXT("Q: by mean mood");}
                    World->TickVillageDay(1.f/FramesPerSecond);
                }
                World->TickFolkNear(Frame>0?1.f/FramesPerSecond:0.f);
                World->PlaceVillageCamera(World->FolkTableShown?.15:1.);World->Refresh();
#if WITH_EDITOR
                if(Frame==-WarmupFrames&&GShaderCompilingManager)GShaderCompilingManager->FinishAllCompilation();
#endif
                if(Frame>=0&&(Frame%30==0||Frame==Frames-1)&&Near&&World->Folk){
                    const auto& H=Near->History;
                    UE_LOG(LogTemp,Display,TEXT("Folk history frame=%d day=%d lived=%d years=%.1f living=%d planet=%d rows=%d missed=%lld rate=%d achieved_days_per_s=%.1f budget_bound=%d draw_ms=%.3f table_ms=%.3f count_ms=%.4f meteor=%d plenty=%d sun=%.2f"),
                        Frame,World->Folk->Day,Lived,Lived/double(Per),World->Folk->Villages[World->FolkVisit].Living,World->Folk->Living(),H.Days.Num(),H.Missed,World->FolkRate,World->FolkRateAchieved,
                        World->FolkBudgetBound,World->FolkDrawMs,Near->Table.Ms,H.Ms,MeteorDay,PlentyDay,World->Poses[World->ActiveWorld].LocalSun|World->Folk->Villages[World->FolkVisit].Direction);
                }
            }else if(Watch==TEXT("folksoul")||Watch==TEXT("folkdrift")){
                // Souls on the circles (30 s), picked by rule after SoulYears local years: the village whose least-like-their-village
                // story has the largest distance, in daylight, fitted:
                //  0 s coloured by Warlike / Peaceful; 5 s the village soul panel opens and a year passes, YearStep days a frame,
                //  the time of day kept, so the traces move; 15 s the person least like their village (picked then) with the
                //  card's soul sheet; 21 s their kindred lines; 26 s colour by Good / Evil. folkdrift picks instead the living person
                //  whose soul moved furthest from the one they were born with (current minus inborn over the ten axes).
                using namespace Biosphere;
                constexpr int SoulYears=20;
                static int SoulVillage=0;static double SoulBack=0;
                auto At=[&](double S){return int(Frames*S/30.);};
                const int Panel=At(5),Pick=At(15),Kin=At(21),Good=At(26);
                auto StoryOf=[&](EStoryRead Read)->int16{
                    if(!World->FolkNear)return -1;
                    FFolkStories St;FFolkNear::Story(*World->Folk,World->FolkVisit,World->FolkNear->Household,St,&World->FolkNear->Circles);
                    for(const auto& S:St.List)if(FolkNearLaw.Stories[S.Row].Read==Read)return S.Slot;
                    return -1;
                };
                // The time of day whose sun stays highest over the next 15 s at the village, set on the folk map's next day.
                auto Daylight=[&](){
                    auto& Map=*World->Folk;
                    const FVector Village=Map.Villages[SoulVillage].Direction;
                    const double Rate=FMath::Abs(World->SolarWorlds[World->ActiveWorld].SpinHours)/(24.*World->RotationSeconds);
                    double High=-2;
                    for(int K=0;K<96;K++){
                        const double B=K*Map.LocalDay/96.;
                        double Low=2;
                        for(const double S:{0.,7.5,15.}){World->SetDay(Map.Epoch+(Map.Day+1)*Map.LocalDay-B+S*Rate);Low=FMath::Min(Low,double(World->Poses[World->ActiveWorld].LocalSun|Village));}
                        if(Low>High){High=Low;SoulBack=B;}
                    }
                    World->SetDay(Map.Epoch+(Map.Day+1)*Map.LocalDay-SoulBack);
                    World->AdvanceFolk(World->SystemDays);
                };
                if(Frame==-WarmupFrames){
                    World->LiveRanges=true;World->Refresh();
                    World->FolkClose=true;World->FolkPanels=false;World->ClockPaused=false;World->FolkRate=0;World->FolkHouseShown=false;World->FolkStories=false;World->FolkCirclesShown=false;
                    World->FolkSoulShown=false;World->FolkCardSoul=false;World->FolkLines=uint8(EFolkLines::Family);World->FolkFollow=false;World->FolkSoulAxis=0;
                    if(!World->VisitVillage(0)){Test->AddError(TEXT("No folk villages on this world"));return true;}
                    {
                        auto& Map=*World->Folk;
                        const int Goal=Map.Day+SoulYears*Map.DaysPerYear;
                        World->SetDay(Map.Epoch+(Goal+.5)*Map.LocalDay);
                        for(int K=0;K<1000000&&Map.Day<Goal;K++)World->AdvanceFolk(World->SystemDays);
                    }
                    const auto& Map=*World->Folk;
                    int64 Most=-1;
                    for(int Vi=0;Vi<Map.Villages.Num();Vi++){
                        FFolkStories St;FFolkNear::Story(Map,Vi,{},St);
                        for(const auto& S:St.List)if(FolkNearLaw.Stories[S.Row].Read==EStoryRead::Unlike&&S.Value>Most){Most=S.Value;SoulVillage=Vi;}
                    }
                    UE_LOG(LogTemp,Display,TEXT("Folk soul village=%d furthest_from_mean=%lld days_per_year=%d"),SoulVillage,Most,Map.DaysPerYear);
                    Daylight();
                    World->VisitVillage(SoulVillage);World->FolkPerson=INDEX_NONE;World->FolkJournal=false;World->FolkTint=uint8(EFolkTint::Soul);
                    World->FolkCaption=TEXT("Colour by a soul axis (K steps): Warlike green, Peaceful purple, pale between");
                }
                // A year at speed: YearStep days a frame from Panel to Pick, the time of day kept (one sample of the trace a frame).
                if(Frame>=Panel&&Frame<Pick&&World->Folk){
                    auto& Map=*World->Folk;
                    const int YearStep=FMath::Max(1,(Map.DaysPerYear+(Pick-Panel)-1)/(Pick-Panel));
                    World->SetDay(Map.Epoch+(Map.Day+YearStep+1)*Map.LocalDay-SoulBack);
                    World->AdvanceFolk(World->SystemDays);
                }else if(Frame>0)World->TickVillageDay(1.f/FramesPerSecond);
                World->AdvanceFolk(World->SystemDays);
                auto& Near=World->FolkNear;
                if(Frame==Panel){World->FolkSoulShown=true;World->EnterFolkClose(false);World->FolkCaption=TEXT("The village's souls (M), and a year passing: each trace is its mean by day since watching began");}
                if(Frame==Pick&&Near){
                    for(int K=0;K<64&&World->Folk->Day+1<int((World->SystemDays-World->Folk->Epoch)/World->Folk->LocalDay);K++)World->AdvanceFolk(World->SystemDays); // the folk map catches up with the clock
                    Daylight();World->TickFolkNear(0);
                    int16 Who=StoryOf(EStoryRead::Unlike);
                    if(Watch==TEXT("folkdrift")){
                        const auto& V=World->Folk->Villages[World->FolkVisit];int64 Far=-1;
                        for(int S=0;S<V.Folk.Num();S++)if(V.Folk[S].Alive()){int64 D2=0;for(int A=0;A<SoulAxes;A++){const int64 D=V.Folk[S].Soul.Q[A]-V.Folk[S].Born.Q[A];D2+=D*D;}if(D2>Far){Far=D2;Who=int16(S);}}
                        UE_LOG(LogTemp,Display,TEXT("Folk soul moved_most slot=%d distance=%.0f"),Who,FMath::Sqrt(double(Far)));
                        World->FolkCaption=TEXT("The person whose soul moved furthest from the one they were born with: grey marks born, white now");
                    }
                    World->FolkPerson=Who;World->FolkJournal=true;World->FolkCardSoul=true;World->FolkLines=uint8(EFolkLines::Family);
                    World->FolkSteer=false;World->EnterFolkClose(false);
                    if(Watch!=TEXT("folkdrift"))World->FolkCaption=TEXT("The person least like their village: their soul against the village's middle half and mean");
                    UE_LOG(LogTemp,Display,TEXT("Folk soul unlike slot=%d"),Who);
                }
                if(Frame==Kin){World->FolkLines=uint8(EFolkLines::Kindred);World->FolkCaption=TEXT("Kindred: lines to the souls nearest theirs (solid) and furthest (dashed), with the distance");}
                if(Frame==Good){World->FolkSoulAxis=uint8(ESoulAxis::Good);World->FolkCaption=TEXT("K steps the axis: Good / Evil");}
                World->TickFolkNear(Frame>0?1.f/FramesPerSecond:0.f);
                World->PlaceVillageCamera(1.);World->Refresh();
#if WITH_EDITOR
                if(Frame==-WarmupFrames&&GShaderCompilingManager)GShaderCompilingManager->FinishAllCompilation();
#endif
                if(Frame>=0&&(Frame%30==0||Frame==Frames-1)&&Near){
                    int OnScreen=0,Under=0,Crowded=0;World->MeasureFolkNear(OnScreen,Under,Crowded);
                    const auto& Tr=Near->Trace;
                    UE_LOG(LogTemp,Display,TEXT("Folk soul frame=%d day=%d living=%d person=%d tint=%d axis=%d draw_ms=%.3f on_screen=%d near_panel=%d trace_samples=%d trace_days=%d war_mean=%.2f war_move=%.2f alike=%.3f kindred=%d"),
                        Frame,World->Folk->Day,Near->Living,World->FolkPerson,World->FolkTint,World->FolkSoulAxis,World->FolkDrawMs,OnScreen,Under,Tr.Samples.Num(),Tr.Samples.Num()?Tr.Samples.Last().Day-Tr.Since:0,
                        Tr.Samples.Num()?Tr.Samples.Last().Mean[0]:0.,Tr.Samples.Num()?Tr.Samples.Last().Mean[0]-Tr.Samples[0].Mean[0]:0.,Near->Soul.Alike,Near->Kindred.Lines.Num());
                }
            }else if(Watch==TEXT("folkself")){
                // The self on the circles (30 s), picked by rule after SelfYears local years: the village whose worn-or-wounded story
                // has the largest gap between a stat now and inborn, in daylight, fitted:
                //  0 s coloured by Might (N steps the stat); 6 s Wits; 9 s the stories panel with the stat, skill and wear rows;
                //  14 s the worn person selected from it: card with the sheet, the reason under it, the calling; 20 s the most
                //  esteemed person with regard lines (the pale core is esteem) and their esteemers on the card; 26 s colour by standing.
                using namespace Biosphere;
                constexpr int SelfYears=20;
                static int SelfVillage=0;
                auto At=[&](double S){return int(Frames*S/30.);};
                const int Wits=At(6),Panel=At(9),Worn=At(14),Esteem=At(20),Standing=At(26);
                auto StoryOf=[&](EStoryRead Read)->int16{
                    if(!World->FolkNear)return -1;
                    FFolkStories St;FFolkNear::Story(*World->Folk,World->FolkVisit,World->FolkNear->Household,St,&World->FolkNear->Circles);
                    for(const auto& S:St.List)if(FolkNearLaw.Stories[S.Row].Read==Read)return S.Slot;
                    return -1;
                };
                if(Frame==-WarmupFrames){
                    World->LiveRanges=true;World->Refresh();
                    World->FolkClose=true;World->FolkPanels=false;World->ClockPaused=false;World->FolkRate=0;World->FolkHouseShown=false;World->FolkStories=false;World->FolkCirclesShown=false;
                    World->FolkLines=uint8(EFolkLines::Family);World->FolkFollow=false;World->FolkStat=0;
                    if(!World->VisitVillage(0)){Test->AddError(TEXT("No folk villages on this world"));return true;}
                    {
                        auto& Map=*World->Folk;
                        const int Goal=Map.Day+SelfYears*Map.DaysPerYear;
                        World->SetDay(Map.Epoch+(Goal+.5)*Map.LocalDay);
                        for(int K=0;K<1000000&&Map.Day<Goal;K++)World->AdvanceFolk(World->SystemDays);
                    }
                    const auto& Map=*World->Folk;
                    int64 Most=-1;
                    for(int Vi=0;Vi<Map.Villages.Num();Vi++){
                        FFolkStories St;FFolkNear::Story(Map,Vi,{},St);
                        for(const auto& S:St.List)if(FolkNearLaw.Stories[S.Row].Read==EStoryRead::Worn&&S.Value>Most){Most=S.Value;SelfVillage=Vi;}
                    }
                    UE_LOG(LogTemp,Display,TEXT("Folk self village=%d worst_stat_gap=%lld"),SelfVillage,Most);
                    const FVector Village=Map.Villages[SelfVillage].Direction;
                    const double Rate=FMath::Abs(World->SolarWorlds[World->ActiveWorld].SpinHours)/(24.*World->RotationSeconds);
                    double Back=0,High=-2;
                    for(int K=0;K<96;K++){
                        const double B=K*Map.LocalDay/96.;
                        double Low=2;
                        for(const double S:{0.,15.,30.}){World->SetDay(Map.Epoch+(Map.Day+1)*Map.LocalDay-B+S*Rate);Low=FMath::Min(Low,double(World->Poses[World->ActiveWorld].LocalSun|Village));}
                        if(Low>High){High=Low;Back=B;}
                    }
                    World->SetDay(Map.Epoch+(Map.Day+1)*Map.LocalDay-Back);
                    World->AdvanceFolk(World->SystemDays);
                    World->VisitVillage(SelfVillage);World->FolkPerson=INDEX_NONE;World->FolkJournal=false;World->FolkTint=uint8(EFolkTint::Stat);
                    World->FolkCaption=TEXT("Colour by a stat (N steps): Might now, around 10 at an average body");
                }
                if(Frame>0)World->TickVillageDay(1.f/FramesPerSecond);
                World->AdvanceFolk(World->SystemDays);
                auto& Near=World->FolkNear;
                if(Frame==Wits&&World->Folk){
                    for(int K=0;K<World->Folk->Catalogue().Sheet.Stats.Num();K++)if(World->Folk->Catalogue().Sheet.Stats[K].Id==TEXT("wits"))World->FolkStat=uint8(K);
                    World->FolkCaption=TEXT("Wits now: learning and memory, held back by any mark on thought");
                }
                if(Frame>=Panel&&Frame<Worn&&(Frame-Panel)%10==0)World->FolkStoryFirst=(Frame-Panel)/10; // scroll down a row at a time, as the wheel does
                if(Frame==Panel){World->FolkStories=true;World->FolkStoryFirst=0;World->EnterFolkClose(false);World->FolkCaption=TEXT("Stories (O) add the strongest, the sharpest, the most skilled and the most worn");}
                if(Frame==Worn&&Near){
                    const int16 Pick=StoryOf(EStoryRead::Worn);
                    World->FolkStories=false;World->FolkStoryFirst=0;World->FolkPerson=Pick;World->FolkJournal=true;World->FolkTint=uint8(EFolkTint::Doing);World->FolkLines=uint8(EFolkLines::Family);
                    World->FolkSteer=false;World->EnterFolkClose(false);
                    World->FolkCaption=TEXT("Their sheet: now, inborn where a mark holds it lower, and the mark in the simulation's words");
                    UE_LOG(LogTemp,Display,TEXT("Folk self worn slot=%d"),Pick);
                }
                if(Frame==Esteem&&Near){
                    const int16 Pick=StoryOf(EStoryRead::Regarded);
                    World->FolkPerson=Pick;World->FolkJournal=true;World->FolkLines=uint8(EFolkLines::Regard);World->FolkTint=uint8(EFolkTint::Standing);
                    World->FolkSteer=false;World->EnterFolkClose(false);
                    World->FolkCaption=TEXT("The most esteemed: dashed lines are others' regard, the pale core its esteem; the card names the deeds");
                    UE_LOG(LogTemp,Display,TEXT("Folk self esteemed slot=%d"),Pick);
                }
                if(Frame==Standing){World->FolkCaption=TEXT("Colour by standing: earned esteem, not liking; the pips are the most esteemed");}
                World->TickFolkNear(Frame>0?1.f/FramesPerSecond:0.f);
                World->PlaceVillageCamera(1.);World->Refresh();
#if WITH_EDITOR
                if(Frame==-WarmupFrames&&GShaderCompilingManager)GShaderCompilingManager->FinishAllCompilation();
#endif
                if(Frame>=0&&(Frame%30==0||Frame==Frames-1)&&Near){
                    int OnScreen=0,Under=0,Crowded=0;World->MeasureFolkNear(OnScreen,Under,Crowded);
                    UE_LOG(LogTemp,Display,TEXT("Folk self frame=%d day=%d person=%d tint=%d stat=%d draw_ms=%.3f card_ms=%.3f on_screen=%d near_panel=%d esteemers=%d"),
                        Frame,World->Folk->Day,World->FolkPerson,World->FolkTint,World->FolkStat,World->FolkDrawMs,Near->DrawParts[2],OnScreen,Under,Near->Web.Esteemers.Num());
                }
            }else if(Watch==TEXT("folkcircles2")){
                // Circles read from ties (30 s), picked by rule: after CircleYears local years, the village with the most grudges
                // between two of its circles (then the most circles), in daylight, fitted, coloured by circle:
                //  0 s the village coloured by circle with feud lines; 7 s the circles panel; 14 s its first row clicked (the view
                //  fits the largest circle); 21 s the bridge between circles (the stories row) selected, their card shows their circle.
                using namespace Biosphere;
                constexpr int CircleYears=20;
                static int CircleVillage=0;
                auto At=[&](double S){return int(Frames*S/30.);};
                const int Panel=At(7),Fit=At(14),Bridge=At(21);
                if(Frame==-WarmupFrames){
                    World->LiveRanges=true;World->Refresh();
                    World->FolkClose=true;World->FolkPanels=false;World->ClockPaused=false;World->FolkRate=0;World->FolkHouseShown=false;World->FolkStories=false;World->FolkCirclesShown=false;
                    World->FolkLines=uint8(EFolkLines::Family);World->FolkTint=uint8(EFolkTint::Circle);World->FolkFollow=false;
                    if(!World->VisitVillage(0)){Test->AddError(TEXT("No folk villages on this world"));return true;}
                    {
                        auto& Map=*World->Folk;
                        const int Goal=Map.Day+CircleYears*Map.DaysPerYear;
                        World->SetDay(Map.Epoch+(Goal+.5)*Map.LocalDay);
                        for(int K=0;K<1000000&&Map.Day<Goal;K++)World->AdvanceFolk(World->SystemDays);
                    }
                    const auto& Map=*World->Folk;
                    int Most=-1,Many=-1;
                    for(int Vi=0;Vi<Map.Villages.Num();Vi++){
                        World->VisitVillage(Vi);World->TickFolkNear(0);World->PlaceVillageCamera(1.);World->TickFolkNear(0);
                        if(!World->FolkNear)continue;
                        const auto& Cs=World->FolkNear->Circles;
                        const int Cold=Cs.Links.Num()?Cs.Links[0].Cold:0;
                        if(Cold>Most||(Cold==Most&&Cs.List.Num()>Many)){Most=Cold;Many=Cs.List.Num();CircleVillage=Vi;}
                    }
                    UE_LOG(LogTemp,Display,TEXT("Folk circles2 village=%d most_grudges_between_circles=%d circles=%d"),CircleVillage,Most,Many);
                    const FVector Village=Map.Villages[CircleVillage].Direction;
                    const double Rate=FMath::Abs(World->SolarWorlds[World->ActiveWorld].SpinHours)/(24.*World->RotationSeconds);
                    double Back=0,High=-2;
                    for(int K=0;K<96;K++){
                        const double B=K*Map.LocalDay/96.;
                        double Low=2;
                        for(const double S:{0.,15.,30.}){World->SetDay(Map.Epoch+(Map.Day+1)*Map.LocalDay-B+S*Rate);Low=FMath::Min(Low,double(World->Poses[World->ActiveWorld].LocalSun|Village));}
                        if(Low>High){High=Low;Back=B;}
                    }
                    World->SetDay(Map.Epoch+(Map.Day+1)*Map.LocalDay-Back);
                    World->AdvanceFolk(World->SystemDays);
                    World->VisitVillage(CircleVillage);World->FolkPerson=INDEX_NONE;World->FolkJournal=false;World->FolkTint=uint8(EFolkTint::Circle);
                    World->FolkCaption=TEXT("Colour by circle: groups read from mutual close regard; grey is on their own");
                }
                if(Frame>0)World->TickVillageDay(1.f/FramesPerSecond);
                World->AdvanceFolk(World->SystemDays);
                auto& Near=World->FolkNear;
                if(Frame==Panel){World->FolkCirclesShown=true;World->EnterFolkClose(false);World->FolkCaption=TEXT("The circles panel (G): hub, size, houses, mood, what each leans toward, its hungriest");}
                if(Frame==Fit&&Near&&Near->CircleRows.Num()){
                    const auto& R=Near->CircleRows[0];
                    World->FolkPanelClick(FVector2D(R.Row.Max.X-8,R.Row.GetCenter().Y)*Near->TreeUnit);
                    World->FolkCaption=TEXT("A circle's row clicked: the view shows its members and the close ties between them");
                }
                if(Frame==Bridge&&Near){
                    FFolkStories St;FFolkNear::Story(*World->Folk,World->FolkVisit,Near->Household,St,&Near->Circles);
                    int16 Pick=-1;
                    for(const auto& S:St.List)if(FolkNearLaw.Stories[S.Row].Read==EStoryRead::Bridge)Pick=S.Slot;
                    if(Pick<0&&Near->Circles.List.Num())Pick=Near->Circles.List[0].Hub;
                    World->FolkCirclesShown=false;World->FolkNear->CircleFocus=0;World->FolkPerson=Pick;World->FolkJournal=true;World->FolkLines=uint8(EFolkLines::Family);
                    World->FolkSteer=false;World->EnterFolkClose(false);
                    World->FolkCaption=TEXT("A bridge: close ties in two circles; the card names their circle and the ties inside it");
                    UE_LOG(LogTemp,Display,TEXT("Folk circles2 bridge slot=%d"),Pick);
                }
                World->TickFolkNear(Frame>0?1.f/FramesPerSecond:0.f);
                World->PlaceVillageCamera(1.);World->Refresh();
#if WITH_EDITOR
                if(Frame==-WarmupFrames&&GShaderCompilingManager)GShaderCompilingManager->FinishAllCompilation();
#endif
                if(Frame>=0&&(Frame%30==0||Frame==Frames-1)&&Near){
                    int OnScreen=0,Under=0,Crowded=0;World->MeasureFolkNear(OnScreen,Under,Crowded);
                    const auto& Cs=Near->Circles;
                    UE_LOG(LogTemp,Display,TEXT("Folk circles2 frame=%d day=%d circles=%d alone=%d edges=%d feud_top=%d builds=%d person=%d draw_ms=%.3f on_screen=%d near_panel=%d"),
                        Frame,World->Folk->Day,Cs.List.Num(),Cs.Alone,Cs.Edges.Num(),Cs.Links.Num()?Cs.Links[0].Cold:0,Cs.Builds,World->FolkPerson,World->FolkDrawMs,OnScreen,Under);
                }
            }else if(Watch==TEXT("bloodscar")||Watch.StartsWith(TEXT("bloodwater"))||Watch.StartsWith(TEXT("bloodland"))){
                if(!TrailShot(*World)){Test->AddError(TEXT("Trail setup or replay failed"));return true;}
            }else if(Watch.StartsWith(TEXT("wake"))){
                if(Frame==-WarmupFrames&&!SetCourse(*World)){Test->AddError(TEXT("No viable reef course"));return true;}
                if(!WaterFrame(*World)){Test->AddError(TEXT("School replay diverged"));return true;}
            }else if(!Watch.IsEmpty()){
                const bool Hunt=Watch.StartsWith(TEXT("spine"))||Watch.StartsWith(TEXT("schoolhunt"))||Watch.StartsWith(TEXT("refuge"))||Watch.StartsWith(TEXT("rivalhunt"));
                if(Frame==-WarmupFrames){
                    if(Watch==TEXT("crater")&&World->Comparing){
                        World->RunLab(T);World->CloseLab(1);
                    }
                    const bool SkyView=Watch==TEXT("storm")||Watch==TEXT("aurora");
                    Trial=Watch==TEXT("ecology");
                    const bool Materials=Watch==TEXT("materials")||Watch==TEXT("prospect");
                    if(Trial||Watch==TEXT("materials"))Watch=TEXT("wildlife");
                    if(!(SkyView?World->WatchSky(Watch==TEXT("aurora")):World->WatchHabitat((Hunt||Watch==TEXT("nursery"))?FString(TEXT("shallows")):Watch))){
                        Test->AddError(TEXT("No matching site for this camera on the selected world"));return true;
                    }
                    if(Hunt&&!FrameHunt(*World)){Test->AddError(TEXT("No witnessed strike"));return true;}
                    if(!Evolution.IsEmpty()){
                        ShowLineage(*World,Frame,Biosphere::AxialLaw.PortraitS*FramesPerSecond);
                        World->Refresh();
                    }
                    if(Materials){
                        auto* Plot=World->Plot.Get();
                        if(!Plot||!Plot->Gather(Plot->Selected,Plot->Centre)||!Plot->Gather(Plot->Selected,Plot->Centre)){
                            Test->AddError(TEXT("Field notes require two available samples"));return true;
                        }
                        Plot->Notebook=true;
                        World->Refresh();
                    }
                }else{
                    if(!Hunt&&Frame>0&&World->Inspect<0)World->TickDay(1.f/FramesPerSecond);
                    if(Watch==TEXT("nursery")&&World->Plot&&Frame>=0){
                        using namespace Biosphere;
                        auto& Garden=*World->Plot;
                        const bool Pick=Frame>=FramesPerSecond&&Frame<FramesPerSecond+Reef.Samples*FramesPerSecond/2&&Frame%(FramesPerSecond/2)==0;
                        const bool Sow=Frame==FramesPerSecond*2;
                        const bool Pulse=Frame==FramesPerSecond*9;
                        if(Pick||Sow||Pulse){
                            const auto Action=Pick?EReefAction::Gather:Sow?EReefAction::Plant:EReefAction::Bloom;
                            if(!Garden.Tend(Action,Garden.Centre)){
                                Test->AddError(TEXT("Reef action unavailable on this shore"));return true;
                            }
                            UE_LOG(LogTemp,Display,TEXT("Reef frame=%d action=%d samples=%d beds=%d stock=%.6f"),
                                Frame,int(Action),Garden.Now.Samples[Garden.SeaFruit],Garden.Now.Gardens.Num(),Garden.Now.Stock());
                        }
                    }
                    if(Trial&&World->Plot&&(Frame==2*FramesPerSecond||Frame==7*FramesPerSecond))
                        World->Plot->CycleWeather();
                    const int LeadIn=Evolution.IsEmpty()?0:Biosphere::AxialLaw.PortraitS*FramesPerSecond;
                    const int LocalFrame=Frame-LeadIn;
                    if(LeadIn&&LocalFrame<=0)ShowLineage(*World,Frame,LeadIn);
                    if(LocalFrame>0)World->TickEcology(1./FramesPerSecond);
                    if(Hunt&&World->Plot&&LocalFrame>=0&&LocalFrame%3==0&&Replay.IsValidIndex(LocalFrame/3)){
                        if(Fingerprint(World->Plot->Now)!=Replay[LocalFrame/3]){
                            Test->AddError(FString::Printf(TEXT("Shore replay diverged at frame %d"),Frame));return true;
                        }
                        if(LocalFrame==897)UE_LOG(LogTemp,Display,TEXT("Shore replay matched 300 samples end=%u"),Replay.Last());
                    }
                    if(Hunt&&World->Plot&&LocalFrame>=0&&LocalFrame%FramesPerSecond==0){
                        using namespace Biosphere;
                        auto& S=World->Plot->Now;
                        int Flee=0,Hide=0,Bunch=0,Contest=0;
                        for(const auto& A:S.Animals){
                            Flee+=A.Activity==EActivity::Flee;Hide+=A.Activity==EActivity::Hide;
                            Bunch+=A.Activity==EActivity::Cluster;
                            Contest+=A.Activity==EActivity::Yield||A.Activity==EActivity::Contest;
                        }
                        auto* M=S.Motion.Find(Victim);
                        UE_LOG(LogTemp,Display,TEXT("Hunt replay tick=%d flee=%d duck=%d bunch=%d rival=%d scraps=%d held=%d"),S.Ticks,Flee,Hide,Bunch,Contest,S.Scraps.Num(),M&&M->Owner!=MAX_uint32);
                        if(S.Ticks==BiteTick&&(!M||M->Owner==MAX_uint32)){Test->AddError(TEXT("Strike diverged"));return true;}
                    }
                    if(World->Plot&&Frame>=0&&(Frame%15==0||Frame==Frames-1)){
                        const auto& S=World->Plot->Now;
                        UE_LOG(LogTemp,Display,TEXT("Ecology frame=%d weather=%d ticks=%d forage=%.3f soil=%.3f litter=%.3f grazers=%d hunters=%d grazed=%d hunts=%d born=%d starved=%d stock=%.6f waterMeals=%d waterKills=%d crossings=%d flightMeals=%d landings=%d"),
                            Frame,int(S.Weather),S.Ticks,S.Forage(),S.Soil,S.Litter,S.Animals.Num()-S.Hunters(),S.Hunters(),S.Meals,S.Kills,S.Births,S.Lost,S.Stock(),S.WaterMeals,S.WaterKills,S.Crossings,S.AirMeals,S.Landings);
                    }
                    World->Refresh();
                }
            }else if(Tour>=0&&T<.4){
                if(T<=.12){
                    World->SetDay(StartDay+T*World->DaysPerSecond*Frames/FramesPerSecond);
                }else{
                    if(World->Zoom==0){
                        World->SetDay(StartDay+.12*World->DaysPerSecond*Frames/FramesPerSecond,true);
                        World->SetFocus(Tour);
                    }
                    World->SetApproach((T-.12)/.28);
                }
            }else if(Tour>=0){
                if(World->InSystem){
                    if(World->Zoom==0){
                        World->SetDay(StartDay+.12*World->DaysPerSecond*Frames/FramesPerSecond,true);
                        World->SetFocus(Tour);
                    }
                    World->SetApproach(1.);
                }
                World->Route((T-.4)/.6);World->Refresh();
            }else if(World->InSystem){
                World->RotationDeg=T*180.;
                if(DeepTime&&World->Survey){
                    // Hold the orbital date fixed so a take and one jump see identical climates.
                    World->AdvanceSystem(T*SurveyAge-World->AgeMyr);
                    if(Frame==-WarmupFrames||Frame==Frames-1||(Frame>0&&Frame%15==0))World->UpdateGlobes();
                    else World->PositionGlobes();
                    if(Frame==Frames-1)for(int I=0;I<World->Tides.Num();I++){
                        const auto& Life=World->Tides[I];
                        UE_LOG(LogTemp,Display,TEXT("Survey life %s age=%.1f form=%s nodes=%d"),
                            *World->SolarWorlds[I].Name,World->AgeMyr,Life.Status(Primordial::FClimate::Read(World->States[I])),
                            Life.Native.Animal.History.Num());
                    }
                }else World->SetDay(StartDay+T*World->DaysPerSecond*Frames/FramesPerSecond,Frame>0&&Frame%15==0);
            }
            else if(World->Comparing)World->RunLab(T);
            else{World->Route(T);World->Refresh();}
            World->AdvanceUI(Frame>0?1./FramesPerSecond:0.);
            if(Frame>=0)World->Chimes.Update(*World,Frame,FramesPerSecond);
            if(Frame<=0)World->UIAge=Frames==1?1.:0.;
            if(!World->InSystem&&!World->Comparing&&(Frame%30==0||Frame==Frames-1))
                UE_LOG(LogTemp,Display,TEXT("Genesis frame %d altitude %.2fm LOD %d tiles %d"),Frame,World->Altitude,World->Deepest,World->Tiles.Num());
        }else{
        auto& G=*Level;
        if(Frame>=0){
            Direct(G);
            if(Orbit)G.Azimuth=-10+Frame*3.f/FramesPerSecond;
            G.Step();G.Step();
        }
        G.Display(1.f/FramesPerSecond);
        }
        if(Profile&&Frame>=0){
            int Stage=Globe.IsValid()&&Globe->Birth?int(Globe->Birth->Sling.Stage):-1;
            UE_LOG(LogTemp,Display,TEXT("FrameCost frame=%d phase=%d interval_ms=%.4f update_ms=%.4f game_ms=%.4f render_ms=%.4f gpu_ms=%.4f animals=%d review=%d triangles=%d"),Frame,Stage,
                1000.*(Start-PreviousStart),1000.*(FPlatformTime::Seconds()-Start),FPlatformTime::ToMilliseconds(GGameThreadTime),
                FPlatformTime::ToMilliseconds(GRenderThreadTime),FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles()),Globe.IsValid()?Globe->HerdDrawn:0,
                Globe.IsValid()?Globe->HerdReview:0,Globe.IsValid()?Globe->HerdTriangles:0);
        }else if(Frame>=0){
            Previous=Folder/FString::Printf(TEXT("view_%05d.png"),Frame);
            FScreenshotRequest::RequestScreenshot(Previous,false,false);
        }
        PreviousStart=Start;
        ++Frame;
        return false;
    }
};
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHearthTake,"Godgame.Media.Offscreen",EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FHearthTake::RunTest(const FString& Parameters)
{
    FString Id;int32 Frames=0;
    const auto* Args=FCommandLine::Get();
    if(!FParse::Value(Args,TEXT("HearthTake="),Id)){
        AddInfo(TEXT("Offscreen capture is opt-in via Tools/capture.py"));return true;
    }
    FGuid Guid;
    if(!FGuid::ParseExact(Id,EGuidFormats::Digits,Guid)||!FParse::Param(Args,TEXT("RenderOffscreen"))||
        !FApp::CanEverRender()||!FParse::Value(Args,TEXT("HearthFrames="),Frames)||Frames<1||
        Frames>HearthCapture::FTake::MaxTakeSeconds*HearthCapture::FTake::FramesPerSecond){
        AddError(TEXT("Use Tools/capture.py with a rendering device"));return false;
    }
    AFirstLight* Level=nullptr;
    for(const auto& Context:GEngine->GetWorldContexts())
        if(Context.WorldType==EWorldType::Game&&Context.World())
            Level=Cast<AFirstLight>(UGameplayStatics::GetActorOfClass(Context.World(),AFirstLight::StaticClass()));
    FString Dir=FPaths::ProjectSavedDir()/TEXT("HearthTakes")/Id;
    if(!IFileManager::Get().MakeDirectory(*Dir,true)){AddError(TEXT("Failed to create take directory"));return false;}
    if(!Level){
        for(const auto& C:GEngine->GetWorldContexts()){
            if(C.WorldType!=EWorldType::Game||!C.World())continue;
            auto* P=Cast<AGenesis>(UGameplayStatics::GetActorOfClass(C.World(),AGenesis::StaticClass()));
            if(!P||!P->Camera)continue;
#if WITH_EDITOR
            // A cold launch can still be compiling the planet at the end of
            // the interactive frame-rate wait. Don't record the fallback.
            if(GShaderCompilingManager)GShaderCompilingManager->FinishAllCompilation();
#endif
            P->Director=true;
            if(P->InSystem)P->CloseSystem(-1);
            P->HasSystem=false;
            if(FParse::Value(Args,TEXT("PlanetSeed="),P->Seed))P->Home();
            FString Mode;
            FParse::Value(Args,TEXT("WatchSky="),Mode);
            if(FParse::Param(Args,TEXT("StarAtlas"))){
                P->OpenSystem();
                if(!P->InSystem){AddError(TEXT("Invalid system"));return false;}
                int32 Visit=0;double Star=1,Age=P->InitialAgeMyr;
                FParse::Value(Args,TEXT("VisitOrbit="),Visit);
                FParse::Value(Args,TEXT("StarPower="),Star);
                FParse::Value(Args,TEXT("StarAge="),Age);
                if(!FMath::IsWithinInclusive(Star,.1,4.)||!FMath::IsWithinInclusive(Age,0.,10000.)||Visit<0||Visit>P->States.Num()){
                    AddError(TEXT("Invalid star or world"));return false;
                }
                if(Star!=1.||Age!=P->AgeMyr){
                    P->Luminosity=Star;P->AdvanceSystem(Age-P->AgeMyr);P->UpdateGlobes();
                }
                double Day=0;FParse::Value(Args,TEXT("SystemDay="),Day);
                if(!FMath::IsFinite(Day)){AddError(TEXT("Invalid orbital date"));return false;}
                int Source=0;
                if(FParse::Value(Args,TEXT("HarvestWorld="),Source)){
                    if(!P->States.IsValidIndex(Source-1)||Source==Visit){AddError(TEXT("Invalid seed source"));return false;}
                    P->CloseSystem(Source-1);
                    if(!P->OpenGarden()){AddError(TEXT("Invalid seed garden"));return false;}
                    for(int K=0;K<12;K++)P->Forest->Advance();
                    if(!P->GardenAction(1)){AddError(TEXT("Source tree did not bear seed"));return false;}
                    UE_LOG(LogTemp,Display,TEXT("Seed transfer species=%s source=%d target=%d"),Botany::Flora[P->SeedPouch].Name,Source,Visit);
                    P->OpenSystem();
                }
                P->Survey=Mode==TEXT("cambrian")||Mode==TEXT("breath")||FParse::Param(Args,TEXT("SurveyStrip"));
                if(P->Survey)P->ReleaseSatellites();
                P->SetDay(Day,true);
                if(Visit&&(Mode==TEXT("cambrian")||Mode==TEXT("breath")||Mode==TEXT("birth")||Mode==TEXT("sculpt")||Mode==TEXT("witness")||Mode==TEXT("mooncast")||Mode==TEXT("moonfall")||Mode==TEXT("moonring")||FParse::Param(Args,TEXT("SystemFlight"))))P->Destination=Visit-1;
                else if(Visit)P->CloseSystem(Visit-1);
            }
            if(FParse::Param(Args,TEXT("TwinWorlds"))){
                P->Watershed=FParse::Param(Args,TEXT("Watershed"));
                P->OpenLab();
            }
            P->CleanView=FParse::Param(Args,TEXT("HearthClean"));
            P->GetWorld()->GetFirstPlayerController()->GetHUD()->bShowHUD=!P->CleanView||Mode.StartsWith(TEXT("blood"))||P->InSystem||Mode==TEXT("tide")||Mode==TEXT("landfall")||Mode==TEXT("pond")||Mode==TEXT("shorewalk")||Mode==TEXT("inheritance")||Mode==TEXT("genome")||Mode==TEXT("depths")||Mode==TEXT("firstday");
            float Phase=0;FParse::Value(Args,TEXT("PlanetPhase="),Phase);
            ADD_LATENT_AUTOMATION_COMMAND(HearthCapture::FTake(P,this,Dir,Frames,Phase));
            return true;
        }
        AddError(TEXT("No capture level"));return false;
    }
    if(Level->SavedGrip.Num()!=18){AddError(TEXT("Invalid island"));return false;}
    auto& G=*Level;
    // Restore initial state after automation's variable-length startup delay.
    G.Cancel();G.State=FValley();G.State.People=G.SavedGrip;G.Past.Reset();G.Pause=true;G.Burst=0;
    G.GetWorld()->GetFirstPlayerController()->GetHUD()->bShowHUD=!FParse::Param(Args,TEXT("HearthClean"));
    float Hour=9;FParse::Value(Args,TEXT("HearthHour="),Hour);
    G.State.Hour=FMath::Clamp(Hour,0.f,23.99f);
    ADD_LATENT_AUTOMATION_COMMAND(HearthCapture::FTake(Level,this,Dir,Frames,FParse::Param(Args,TEXT("HearthShowcase")),FParse::Param(Args,TEXT("HearthOrbit"))));
    return true;
}
#endif
