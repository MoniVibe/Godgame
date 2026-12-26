#include "Vale.h"
#include "Genesis.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "HAL/PlatformTime.h"
#include "Misc/ScopeExit.h"
#include "Serialization/MemoryWriter.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/Engine.h"

// The land and the hand, run bare: no window, no planet, the same Step the game calls with the mouse's words.
namespace
{
using namespace Vale;
constexpr double Frame=1./60;
const AGenesis* LandWorld=nullptr;
struct FRig
{
    FFolkMap Map;
    FVale L;
    explicit FRig(int Members=120,int Towns=1){
        Map.Found(*LandWorld,Towns,Members,0,nullptr,Towns);
        L.Open(Map,0);
    }
    FHandInput Over(FVector2D At,bool Hold) const{
        FHandInput In;In.Origin=FVector(At.X,At.Y,200);In.Direction=FVector(0,0,-1);In.Hold=Hold;return In;
    }
    void Run(double Seconds,FVector2D At,bool Hold=false){for(double T=0;T<Seconds;T+=Frame)L.Step(Frame,Over(At,Hold));}
    void Tap(FVector2D At){Run(.8,At);Run(.1,At,true);Run(.1,At);}
    double Matter() const{
        double N=0;
        for(const auto& V:Map.Villages){
            for(int S=0;S<Biosphere::Matter::SubstanceCount;S++)N+=double(V.Ground[S])+V.Goods[S]+V.Hand[S];
            for(const auto& W:V.Works)if(W.Stands())N+=W.Wood+W.Stone;
        }
        return N;
    }
    FVector2D Clear(int Row) const{
        for(double Q=26;Q<80;Q+=3)for(int K=0;K<24;K++){
            const FVector2D P(FMath::Cos(K*PI/12)*Q,FMath::Sin(K*PI/12)*Q);
            if(L.CanPlace(Row,P))return P;
        }
        return FVector2D::ZeroVector;
    }
};
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLandCheck,"Godgame.Genesis.Land",EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FLandCheck::RunTest(const FString& Params)
{
    AGenesis* World=nullptr;
    for(const auto& Context:GEngine->GetWorldContexts())
        if(Context.WorldType==EWorldType::Game&&Context.World())
            World=Cast<AGenesis>(UGameplayStatics::GetActorOfClass(Context.World(),AGenesis::StaticClass()));
    if(!World)return false;
    const bool Directed=World->Director,Was=World->LiveRanges;
    World->Director=true;
    ON_SCOPE_EXIT{World->LiveRanges=Was;World->OpenSystem();World->Director=Directed;};
    if(!World->InSystem)World->OpenSystem();
    World->SetDay(0,true);World->CloseSystem(2);
    LandWorld=World;
    const auto& R=FRules::Shared();
    if(!TestTrue(FString::Printf(TEXT("Land rules load (%s)"),*R.Error),R.Valid))return false;
    const auto& Rules=FFolkRules::Shared();
    const int WoodS=Biosphere::Matter::SubstanceIndex(&Biosphere::Matter::Wood);

    // a. The land lays out the same way twice, dry where people live, and stands for the stocks.
    {
        FRig A,B;
        if(!TestTrue(TEXT("The land opens"),A.L.Map&&A.L.People.Num()>0))return false;
        TestTrue(TEXT("The same village is the same land"),A.L.Ground.Heights==B.L.Ground.Heights&&A.L.Trees.Num()==B.L.Trees.Num());
        int Dry=0;for(int K=0;K<24;K++)Dry+=A.L.Ground.Dry(FMath::Cos(K*PI/12)*20,FMath::Sin(K*PI/12)*20);
        TestEqual(TEXT("The village stands on dry land"),Dry,24);
        int Trees=0;for(const auto& T:A.L.Trees)Trees+=T.Stands;
        const int Want=FMath::Min(A.L.Trees.Num(),FMath::CeilToInt(A.L.V().Ground[WoodS]/R.WoodPerTree-.01));
        TestEqual(TEXT("Standing trees are the land's wood"),Trees,Want);
        UE_LOG(LogTemp,Display,TEXT("Land laid people=%d trees=%d/%d rocks=%d huts=%d shore=%.0f"),A.L.V().Living,Trees,A.L.Trees.Num(),A.L.Rocks.Num(),A.L.Huts.Num(),A.L.Shore().Y);
    }
    // b. Up with a tree, down on the store: nothing made or lost.
    {
        FRig A;
        const double Before=A.Matter();
        int I=INDEX_NONE;
        for(int K=0;K<A.L.Trees.Num()&&I<0;K++)if(A.L.Trees[K].Stands&&A.L.WorkAt(A.L.Trees[K].At)<0){
            bool Lonely=true;for(const auto& P:A.L.People)Lonely&=!P.Id||FVector2D::Distance(FVector2D(P.P.X,P.P.Y),A.L.Trees[K].At)>12;
            if(Lonely)I=K;
        }
        if(TestTrue(TEXT("A tree stands to be picked"),I>=0)){
            const float Goods=A.L.V().Goods[WoodS];
            A.Tap(A.L.Trees[I].At);
            TestTrue(TEXT("The hand holds the tree"),A.L.Hand.Holds==EThing::Tree&&A.L.V().Hand[WoodS]>0);
            A.Run(1.2,A.L.Store()+FVector2D(0,3));A.Tap(A.L.Store()+FVector2D(0,3));A.Run(1.5,{0,30});
            TestTrue(TEXT("Set down by the store it is timber"),A.L.Hand.Holds==EThing::None&&A.L.V().Goods[WoodS]>Goods&&A.L.V().Hand[WoodS]==0);
            TestTrue(TEXT("Nothing is made or lost by the hand"),FMath::Abs(A.Matter()-Before)<.05);
        }
    }
    // c. A person set down gently by the trees is called to them; thrown hard they are hurt; both are logged.
    {
        FRig A;
        const int Slot=A.L.People.IndexOfByPredicate([](const FPerson& P){return P.Id!=0&&P.Size>.95f;});
        const int32 Id=A.L.People[Slot].Id;
        auto Take=[&]{
            for(int K=0;K<240&&A.L.Hand.Holds!=EThing::Person;K++){
                const int S=A.L.SlotOf(Id);const FVector2D At(A.L.People[S].P.X,A.L.People[S].P.Y);
                A.L.Step(Frame,A.Over(At,K%12<4&&K>30));
            }
            A.Run(.1,{A.L.Hand.Point.X,A.L.Hand.Point.Y});
            return A.L.Hand.Holds==EThing::Person;
        };
        FVector2D Wood=FVector2D::ZeroVector;
        for(const auto& T:A.L.Trees)if(T.Stands){Wood=T.At+FVector2D(1.5,0);break;}
        if(TestTrue(TEXT("A person can be picked up"),Take())){
            const int32 Held=A.L.Hand.Id;
            A.Run(1.5,Wood);
            TestTrue(TEXT("Over the trees the hand says forester"),A.L.Hand.Calls==Rules.Works.Discipline(TEXT("forester")));
            A.Tap(Wood);A.Run(1.5,Wood+FVector2D(20,0));
            const int S=A.L.SlotOf(Held);
            TestTrue(TEXT("Set down by the trees they are a forester, unhurt"),S>=0&&A.L.V().Folk[S].Calling==Rules.Works.Discipline(TEXT("forester"))&&!(A.L.V().Folk[S].Flags&FFolk::BodyFlag));
        }
        if(Take()){
            const int32 Held=A.L.Hand.Id;
            const auto Acts=A.Map.Acts.Num();
            // A flick: the ray sweeps 60 m in a fifth of a second and the button lets go mid-sweep.
            const FVector2D From(A.L.Hand.Point.X,A.L.Hand.Point.Y),To=From.Size()>30?FVector2D::ZeroVector:From+FVector2D(40,20);
            for(int K=0;K<14;K++)A.L.Step(Frame,A.Over(FMath::Lerp(From,To,K/13.),K<11));
            TestTrue(TEXT("A flick throws"),A.L.Thrown==1);
            A.Run(8,{0,40});
            const int S=A.L.SlotOf(Held);
            TestTrue(TEXT("A hard throw is a logged harm"),A.Map.Acts.Num()>Acts);
            UE_LOG(LogTemp,Display,TEXT("Land thrown person alive=%d hurt=%d acts=%d"),S>=0,S>=0&&(A.L.V().Folk[S].Flags&FFolk::BodyFlag),A.Map.Acts.Num()-Acts);
        }
    }
    // A bundle swept up in one hold stays in the hand when it is let go, and the next tap sets it down.
    {
        FRig A;
        int Best=-1,Most=0;
        for(int I=0;I<A.L.Trees.Num();I++)if(A.L.Trees[I].Stands){int N=0;for(const auto& T:A.L.Trees)N+=T.Stands&&FVector2D::Distance(T.At,A.L.Trees[I].At)<4;if(N>Most){Most=N;Best=I;}}
        if(TestTrue(TEXT("Trees grow in groves"),Most>1)){
            const FVector2D At=A.L.Trees[Best].At;
            const double Before=A.Matter();
            for(int K=0;K<1200&&A.L.Hand.Hovers!=EThing::Tree;K++)A.L.Step(Frame,A.Over(At,false));
            A.Run(1.5,At,true);
            const double Has=A.L.Hand.Amount;
            A.Run(.5,At);
            TestTrue(TEXT("The hand gathers and keeps a bundle"),Has>FRules::Shared().WoodPerTree&&A.L.Hand.Holds==EThing::Tree&&A.L.Hand.Amount==Has);
            A.Tap(At);A.Run(3,At);
            TestTrue(TEXT("A tap sets it down and nothing is lost"),A.L.Hand.Holds==EThing::None&&FMath::Abs(A.Matter()-Before)<.05);
        }
    }
    // d. A site laid out, poured full by the hand, stands; the village's people can also finish one alone.
    {
        FRig A;
        const int Row=Rules.Works.Row(TEXT("house"));
        const FVector2D At=A.Clear(Row);
        A.L.V().Goods[WoodS]=60;A.L.V().Goods[Biosphere::Matter::SubstanceIndex(&Biosphere::Matter::Stone)]=60; // a village with a full store
        const double Beds=A.L.V().Beds,Before=A.Matter();
        A.L.Pick(ETool::Place,Row);A.Run(.4,At);A.Run(.1,At,true);A.Run(.2,At);
        if(TestTrue(TEXT("A house is laid out"),A.L.V().Works.Num()==1&&A.L.V().Works[0].Stands()&&!A.L.V().Works[0].Done)){
            for(int Heap:{0,1})for(int Try=0;Try<3&&!A.L.V().Works[0].Done;Try++){
                const FVector2D From=A.L.Store()+FVector2D(Heap?0:-3.5,0);
                const int Bin=Heap;
                if(A.L.V().Works[0].In(Bin)>=Rules.Works.Rows[Row].Needs(Bin))continue;
                // Whoever stands on the heap would be taken first: wait for them to move off.
                for(int K=0;K<1200&&A.L.Hand.Hovers!=EThing::Pile;K++)A.L.Step(Frame,A.Over(From,false));
                A.Run(1,From,true);A.Run(.1,From);
                A.Run(1.2,At);A.Run(4,At,true);A.Run(.1,At);
                if(A.L.Hand.Holds!=EThing::None){A.Run(1,A.L.Store());A.Tap(A.L.Store());A.Run(1,A.L.Store());}
            }
            const auto& W=A.L.V().Works[0];
            UE_LOG(LogTemp,Display,TEXT("Land poured wood=%.1f stone=%.1f labour=%.1f done=%d beds=%.1f->%.1f matter=%.2f->%.2f day=%d"),W.Wood,W.Stone,W.Labour,W.Done,Beds,double(A.L.V().Beds),Before,A.Matter(),A.Map.Day);
            TestTrue(TEXT("Poured full it stands and gives its beds"),W.Done&&A.L.V().Beds>Beds);
        }
        FRig B;
        const FVector2D Site=B.Clear(Row);
        B.L.Pick(ETool::Place,Row);B.Run(.4,Site);B.Run(.1,Site,true);B.Run(.2,Site);
        int Days=0;while(Days<240&&!B.L.V().Works[0].Done){B.Map.Advance(B.Map.Day+1);Days++;}
        UE_LOG(LogTemp,Display,TEXT("Land villagers built a house in days=%d done=%d"),Days,B.L.V().Works[0].Done);
        TestTrue(TEXT("The circles finish a site alone"),B.L.V().Works[0].Done);
        B.Map.Advance(B.Map.Day+200);
        TestTrue(TEXT("Its people leave the seed trees standing"),B.L.V().Kept[WoodS]>0&&B.L.V().Ground[WoodS]>=B.L.V().Kept[WoodS]*.999f);
        B.Run(.2,Site);
        TestTrue(TEXT("Its people leave the great boulders"),B.L.Rocks.ContainsByPredicate([](const auto& K){return K.Stands;}));
    }
    // e. Roads: drawn by the hand, kept by the village, and quicker to walk.
    {
        FRig A;
        const double Haul=A.L.V().Haul;
        A.L.Pick(ETool::Road);A.Run(.4,{14,14});
        for(int K=0;K<=120;K++)A.L.Step(Frame,A.Over(FMath::Lerp(FVector2D(14,14),FVector2D(44,26),K/120.),true));
        A.Run(.2,{44,26});
        TestTrue(TEXT("A drawn road is the village's"),A.L.V().Roads.Num()>=4&&A.L.V().Haul>=Haul);
        TestTrue(TEXT("The road shows on the ground"),A.L.PaintAt({29,20},0)>.8f);
    }
    // f. Fire takes trees and rain puts it out; a dome turns a rock.
    {
        FRig A;
        auto& V=A.L.V();V.Prayer=1000;
        FVector2D Wood=FVector2D::ZeroVector;for(const auto& T:A.L.Trees)if(T.Stands&&T.At.Size()>50){Wood=T.At;break;}
        const float Trees=V.Ground[WoodS];
        A.L.Cast(R.Miracle(TEXT("fire")),A.L.Ground.At(Wood.X,Wood.Y));
        TestTrue(TEXT("Fire takes hold"),A.L.Fires.Num()>1);
        A.Run(14,{0,0});
        TestTrue(TEXT("What burned is gone from the land"),V.Ground[WoodS]<Trees);
        for(const auto& F:TArray<FFire>(A.L.Fires))A.L.Cast(R.Miracle(TEXT("rain")),F.P);
        A.L.Cast(R.Miracle(TEXT("rain")),A.L.Ground.At(Wood.X,Wood.Y));A.Run(.5,{0,0});
        TestEqual(TEXT("Rain puts it out"),A.L.Fires.Num(),0);
        A.L.Cast(R.Miracle(TEXT("shield")),A.L.Ground.At(0,0));
        FBody B;B.Kind=EThing::Rock;B.P=FVector(60,0,14);B.V=FVector(-45,0,6);B.What=uint8(Biosphere::Matter::SubstanceIndex(&Biosphere::Matter::Stone));
        A.L.Bodies.Add(B);A.Run(2,{0,40});
        TestTrue(TEXT("The dome turns the rock"),A.L.Caught>0);
        const float Metal=V.Ground[Biosphere::Matter::SubstanceIndex(&Biosphere::Matter::NickelIron)];
        A.L.Cast(R.Miracle(TEXT("meteor")),A.L.Ground.At(70,40));A.Run(4,{0,0});
        TestTrue(TEXT("A meteor leaves its metal"),V.Ground[Biosphere::Matter::SubstanceIndex(&Biosphere::Matter::NickelIron)]>Metal);
    }
    // g. Everything the hand did replays: the same acts on the same days give the same village.
    {
        FRig A,B;
        A.L.V().Prayer=B.L.V().Prayer=400;
        A.Tap(A.L.Store()+FVector2D(-3.5,0));A.Tap(A.L.Store()+FVector2D(0,4));A.Run(1,{0,0});
        A.L.Pick(ETool::Place,Rules.Works.Row(TEXT("field")));A.Tap(A.Clear(Rules.Works.Row(TEXT("field"))));
        A.L.Cast(R.Miracle(TEXT("rain")),A.L.Ground.At(30,30));
        A.Map.Advance(A.Map.Day+20);
        for(const auto& Act:TArray<FGodAct>(A.Map.Acts))if(!Act.Day)B.Map.Give(Act);
        B.Map.Advance(A.Map.Day);
        auto Bytes=[](FFolkMap& M){TArray<uint8> Out;FMemoryWriter W(Out);M.Write(W);return Out;};
        TestTrue(TEXT("The hand's acts replay to the same village"),A.Map.Acts.Num()==B.Map.Acts.Num()&&Bytes(A.Map)==Bytes(B.Map));
        TestTrue(TEXT("The map stays valid"),A.Map.Valid());
    }
    // i. Two towns on one land: one ground, a hand that crosses with what it holds, people who walk over, and whose doing a fire is.
    {
        FRig A(120,2);
        if(!TestTrue(TEXT("The land holds both towns"),A.L.Next&&A.L.Next->Map&&A.L.Next->People.Num()>0))return false;
        FVale& B=*A.L.Next;
        const auto& G=A.L.Ground;
        const int Di=FMath::RoundToInt(A.L.Other.X/G.Cell),Dj=FMath::RoundToInt(A.L.Other.Y/G.Cell),Row=FGround::Cells+1;
        int Met=0,Off=0;
        for(int J=0;J<Row;J++)for(int I=0;I<Row;I++)if(I-Di>=0&&I-Di<Row&&J-Dj>=0&&J-Dj<Row){Met++;Off+=FMath::Abs(G.Heights[J*Row+I]-B.Ground.Heights[(J-Dj)*Row+I-Di])>.001f;}
        int Dry=0;for(int K=0;K<24;K++)Dry+=B.Ground.Dry(FMath::Cos(K*PI/12)*20,FMath::Sin(K*PI/12)*20);
        TestTrue(TEXT("Both towns stand on the same ground"),Met>10000&&!Off);
        TestEqual(TEXT("The other town stands on dry land"),Dry,24);
        int Both=0;
        for(const auto& T:A.L.Trees)Both+=!A.L.Mine(T.At);
        for(const auto& T:B.Trees)Both+=!B.Mine(T.At);
        TestEqual(TEXT("Each tree is one town's"),Both,0);
        // A bundle taken from our store and set down by theirs.
        const double Before=A.Matter();
        const FVector2D Heap=A.L.Store()+FVector2D(-3.5,0),There=A.L.Other+B.Store()+FVector2D(0,3);
        A.L.V().Goods[WoodS]+=40;
        for(int K=0;K<1200&&A.L.Hand.Hovers!=EThing::Pile;K++)A.L.Step(Frame,A.Over(Heap,false));
        A.Run(1,Heap,true);A.Run(.1,Heap);
        const double Has=A.L.Hand.Amount;
        const float Theirs=B.V().Goods[WoodS];
        A.Run(1.5,There);
        TestTrue(TEXT("The hand crosses with what it holds"),Has>0&&A.L.Over&&B.Hand.Holds!=EThing::None&&B.Hand.Amount==Has&&A.L.V().Hand[WoodS]==0&&FMath::Abs(B.V().Hand[WoodS]-Has)<.01);
        A.Tap(There);A.Run(2,There+FVector2D(0,12));
        TestTrue(TEXT("Set down there it is theirs"),B.Hand.Holds==EThing::None&&B.V().Goods[WoodS]>Theirs+Has*.9);
        TestTrue(TEXT("Nothing is made or lost between them"),FMath::Abs(A.Matter()-Before-40)<.1);
        // Miracles over them are paid by those who pray to us; what stands there is not ours to order.
        A.L.V().Prayer=200;B.V().Prayer=50;
        const int Rain=R.Miracle(TEXT("rain")),Bolt=R.Miracle(TEXT("bolt"));
        A.L.Pick(ETool::Miracle,Bolt);A.Run(.6,A.L.Other+FVector2D(40,20));A.Tap(A.L.Other+FVector2D(40,20));
        TestTrue(TEXT("Our people pay for a miracle over theirs"),A.L.V().Prayer<200&&B.V().Prayer>=50);
        A.L.Pick(ETool::Hand);
        int Room=0;for(int K=0;K<200;K++)Room+=B.CanPlace(Rules.Works.Row(TEXT("house")),{K%20*6.-60,K/20*8.-20});
        TestEqual(TEXT("Nothing is laid out for people who pray to another"),Room,0);
        A.Run(1,{0,20});
        TestTrue(TEXT("The hand comes home"),!A.L.Over);
        // What is thrown over the line lands there.
        FBody Stone;Stone.Kind=EThing::Rock;Stone.P=FVector(A.L.Other*.5-FVector2D(12,0),20);Stone.V=FVector(30,0,6);Stone.What=uint8(Biosphere::Matter::SubstanceIndex(&Biosphere::Matter::Stone));Stone.Amount=0;
        A.L.Bodies.Add(Stone);A.Run(.8,{0,20});
        TestTrue(TEXT("A thrown rock flies over the line"),A.L.Bodies.IsEmpty()&&B.Bodies.Num()==1);
        A.Run(6,{0,20});
        // Someone moves: they set out from where they stood, with a pack, and reach a new door.
        const int Slot=B.V().Folk.IndexOfByPredicate([&](const FFolk& F){return F.Alive()&&A.Map.Adult(F);});
        const int32 Id=B.V().Folk[Slot].Life.Id;
        const FVector2D Stood=FVector2D(B.People[Slot].P)+A.L.Other;
        const int All=A.Map.Living(),Went=A.Map.Cross(1,0,Id);
        A.Map.Advance(A.Map.Day+1);A.L.Step(Frame,A.Over({0,20},false));
        const int New=A.L.SlotOf(Id);
        if(TestTrue(TEXT("Who moves lives here now"),Went>0&&New>=0&&B.SlotOf(Id)<0&&FMath::Abs(A.Map.Living()-All)<6)){
            TestTrue(TEXT("They set out from where they stood"),A.L.People[New].Moving&&A.L.People[New].Load==4&&FVector2D::Distance(FVector2D(A.L.People[New].P),Stood)<12);
            double Took=0;
            for(;Took<200&&A.L.People[New].Moving;Took+=1)A.Run(1,{0,20});
            UE_LOG(LogTemp,Display,TEXT("Land moved household=%d walked_s=%.0f from=%.0f m"),Went,Took,Stood.Size());
            TestTrue(TEXT("They reach their new door"),!A.L.People[New].Moving&&A.L.Mine(FVector2D(A.L.People[New].P)));
        }
        // The other god's sign sets fires among us; our rain puts them out, and those near remember who came.
        const int Sign=A.Map.Catalogue().Gift(TEXT("omen")),Save=A.Map.Catalogue().Gift(TEXT("save"));
        int Kept=0,Lit=0;
        for(int Try=0;Try<6&&!Kept;Try++){
            FGodAct Omen;Omen.Act=uint8(Sign);Omen.Village=0;Omen.God=2;Omen.Amount=1;Omen.Day=A.Map.Day;
            A.L.Herald(Omen);
            Lit+=A.L.Fires.Num();
            for(const auto& F:A.L.Fires)TestEqual(TEXT("A fire knows who set it"),F.God,2);
            const auto Burning=A.L.Fires;
            for(const auto& F:Burning)A.L.Cast(Rain,F.P);
            A.Run(.5,{0,20});
            for(const auto& Act:A.Map.Acts)Kept+=Act.Act==Save&&Act.God==FVale::Us;
            A.Run(8,{0,20});
        }
        UE_LOG(LogTemp,Display,TEXT("Land omen fires=%d saved=%d"),Lit,Kept);
        TestTrue(TEXT("Those near a fire we put out know who saved them"),Kept>0);
        TestTrue(TEXT("Both towns stay valid"),A.Map.Valid());
        double Cost=FPlatformTime::Seconds();
        for(int K=0;K<300;K++)A.L.Step(Frame,A.Over({K*.3,0},false));
        Cost=(FPlatformTime::Seconds()-Cost)*1000/300;
        UE_LOG(LogTemp,Display,TEXT("Land pair step mean_ms=%.3f"),Cost);
        TestTrue(TEXT("A frame of two towns stays small"),Cost<6);
    }
    // h. What a frame costs with a full village (reported; only a wide guard is asserted).
    {
        FRig A(300);
        A.Run(3,{0,0});
        double Worst=0;const double T0=FPlatformTime::Seconds();
        for(int K=0;K<600;K++){const double T=FPlatformTime::Seconds();A.L.Step(Frame,A.Over({K*.1,0},false));Worst=FMath::Max(Worst,FPlatformTime::Seconds()-T);}
        const double Ms=(FPlatformTime::Seconds()-T0)*1000/600;
        UE_LOG(LogTemp,Display,TEXT("Land step cost folk=%d mean_ms=%.3f worst_ms=%.3f"),A.L.V().Living,Ms,Worst*1000);
        TestTrue(TEXT("A frame of land stays small"),Ms<4);
    }
    return !HasAnyErrors();
}
#endif
