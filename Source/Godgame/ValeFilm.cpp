#include "ValeView.h"
#include "ValeArt.h"
#include "Genesis.h"

// Films of the land: the camera and the hand follow a list of cues, in the same words the mouse uses.
using namespace Vale;
struct AVale::FReel
{
    struct FCue
    {
        double For=1;
        TFunction<void()> Start;
        TFunction<FVector2D(double)> Hand;   // where the hand points, over the cue's 0..1
        TFunction<bool(double)> Hold;
        FVector2D Focus=FVector2D(1e9,0);double Distance=0,Yaw=1e9,Pitch=0; // where the camera eases to
    };
    TArray<FCue> Cues;
    int At=-1;double Gone=0;
    FVector2D Last=FVector2D(0,6);
};
void AVale::Film(const FString& Take,double Seconds,float Dt)
{
    const auto& R=FRules::Shared();
    const auto& Rows=Land.Folk().Works.Rows;
    auto RowOf=[&](const TCHAR* Id){return Land.Folk().Works.Row(Id);};
    auto Spare=[&](int Row,double A0,double Near0){
        for(double Q=Near0;Q<90;Q+=2)for(int K=0;K<13;K++){
            const double A=FMath::DegreesToRadians(A0+(K&1?1:-1)*(K+1)/2*7.);
            const FVector2D P(FMath::Cos(A)*Q,FMath::Sin(A)*Q);
            if(Land.CanPlace(Row,P))return P;
        }
        return FVector2D(30,0);
    };
    auto Road=[&](TArray<FVector2D> P){for(int I=0;I+1<P.Num();I++){const int N=FMath::Max(1,FMath::CeilToInt(FVector2D::Distance(P[I],P[I+1])/R.RoadStepM));for(int K=0;K<N;K++)Land.Do(EFolkGift::Road,1,0,0,FMath::Lerp(P[I],P[I+1],double(K)/N),FMath::Lerp(P[I],P[I+1],double(K+1)/N));}};
    auto Grown=[&](bool All){
        // A village some seasons into its god's care: works laid out by the hand's own acts and raised by its people.
        struct FPlan {const TCHAR* Id;double A,Q;};
        const FPlan Plans[]={{TEXT("shrine"),62,30},{TEXT("house"),150,27},{TEXT("storehouse"),-28,27},{TEXT("field"),200,38},{TEXT("school"),108,31},{TEXT("house"),20,30},{TEXT("field"),172,46},{TEXT("house"),-140,30}};
        TArray<FVector2D> At;
        for(const auto& P:Plans){
            const int Row=RowOf(P.Id);
            if(Row<0)continue;
            const FVector2D S=Spare(Row,P.A,P.Q);
            Land.Do(EFolkGift::Place,1,0,uint8(Row),S,FVector2D(FMath::RadiansToDegrees(FMath::Atan2(-S.Y,-S.X)),0));At.Add(S);
            Road({S*(1-(Rows[Row].RadiusM+1)/S.Size()),S.GetSafeNormal()*9});
            if(!All&&At.Num()>=2)break;
        }
        // A few set down by the rocks, the woods, the fields and the shrine.
        const TCHAR* Calls[]={TEXT("miner"),TEXT("miner"),TEXT("forester"),TEXT("builder"),TEXT("farmer"),TEXT("worshipper"),TEXT("miner"),TEXT("teacher")};
        int K=0;
        for(const auto& F:TArray<Biosphere::FFolk>(Land.V().Folk))if(F.Alive()&&Land.Map->Adult(F)&&K<48)if(const int D=Land.Folk().Works.Discipline(Calls[K++%8]);D)Land.Do(EFolkGift::Call,1,F.Life.Id,uint8(D));
        for(int D=0;D<70;D++)Land.Map->Advance(Land.Map->Day+4);
        const int Village=Land.Village;const double Part=Land.Part;
        Land.Open(*Land.Map,Village);Land.Part=Part;SavedDay=Land.Map->Day;
        int Up=0;for(const auto& W:Land.V().Works)Up+=W.Done;
        UE_LOG(LogTemp,Display,TEXT("Land film village day=%d living=%d works=%d/%d called prayer=%.0f grace=%.2f"),Land.Map->Day,Land.V().Living,Up,Land.V().Works.Num(),Land.V().Prayer,Land.Grace());
    };
    auto Still=[&](double Part,FVector2D F,double D,double Y,double P){Land.Part=Part;Focus=F;Distance=Near=D;Yaw=Y;Pitch=P;};
    // Lives on until a household packs and crosses to the side asked for (0 ours, 1 theirs, -1 either), then lets them set out.
    auto Depart=[&](int Side,int Most,int Least=1){
        if(!Land.Next)return false;
        const FVale* To[]={&Land,Land.Next.Get()};
        for(int D=0;D<Most;D++){
            const int Was[]={To[0]->V().Arrivals,To[1]->V().Arrivals};
            Land.Map->Advance(Land.Map->Day+1);
            const bool Came[]={To[0]->V().Arrivals>=Was[0]+Least,To[1]->V().Arrivals>=Was[1]+Least};
            Land.Step(.02,Aim(FVector2D(Land.Palm().Point),false));
            if(Side<0?Came[0]||Came[1]:Came[Side]){UE_LOG(LogTemp,Display,TEXT("Land film departure day=%d to_ours=%d to_theirs=%d"),Land.Map->Day,Came[0],Came[1]);return true;}
        }
        return false;
    };
    // Whom the hand looks at: someone out of doors near a place, in the first town's metres.
    auto Someone=[&](FVector2D Near0,bool Moving){
        FVector2D Best=Near0;double Q=1e9;
        for(const FVale* L:{(const FVale*)&Land,(const FVale*)Land.Next.Get()})if(L)for(const auto& P:L->People)if(P.Id&&P.Size>.9f&&(!Moving||P.Moving)){
            const FVector2D At=FVector2D(P.P)+(L==&Land?FVector2D::ZeroVector:Land.Other);
            if(const double D=FVector2D::Distance(At,Near0);D<Q){Q=D;Best=At;}
        }
        return Best;
    };
    if(!Reel){
        Reel=MakeShared<FReel>();
        Help=false;
        Land.Map->Advance(Land.Map->Day+45);
        const int Village=Land.Village;
        Land.Open(*Land.Map,Village);SavedDay=Land.Map->Day;
        if(Take!=TEXT("landnew")){Grown(true);}
        Rate=1;Land.Speed=1;
        Still(.30,{0,6},88,90,34);
        if(Take==TEXT("landsheet")||Take==TEXT("landtwo")){Reel->Cues.Add_GetRef({}).For=1e9;Reel->Cues[0].Hand=[](double){return FVector2D(9,7);};}
        else if(Take==TEXT("landdusk"))Still(.752,{-8,26},70,150,4);
        else if(Take==TEXT("landnight"))Still(.93,{4,8},70,80,30);
        else if(Take==TEXT("landclose"))Still(.24,{6,2},30,70,30);
        else if(Take==TEXT("landwide"))Still(.36,{0,20},190,96,31);
        else if(Take==TEXT("landhud")){Help=true;Still(.34,{0,2},70,82,38);}
        // A morning's walking first, so everyone is about their day and the paths are worn.
        for(const double Hour=Land.Part;Land.Seconds<150;){Land.Part=Hour;Land.Speed=1;Land.Step(.1,Aim({0,8},false));}
        auto& C=Reel->Cues;
        auto Cue=[&](double For,TFunction<FVector2D(double)> Hand,TFunction<bool(double)> Hold={},TFunction<void()> Start={})->FReel::FCue&{FReel::FCue Q;Q.For=For;Q.Hand=MoveTemp(Hand);Q.Hold=MoveTemp(Hold);Q.Start=MoveTemp(Start);return C.Add_GetRef(MoveTemp(Q));};
        auto View=[](FReel::FCue& Q,FVector2D F,double D,double Y,double P){Q.Focus=F;Q.Distance=D;Q.Yaw=Y;Q.Pitch=P;};
        auto Go=[this](FVector2D To){return [this,To](double T){return FMath::Lerp(Reel->Last,To,Rise<double>(0.,.85,T));};};
        auto Tap=[](double T){return T>.45&&T<.6;};
        if(Take==TEXT("land")||Take==TEXT("landnew")){
            // 1: over the village. 2: a person carried to the woods. 3: timber gathered and poured into a site.
            View(Cue(4.5,Go({4,10})),{0,8},74,84,33);
            auto* Who=new int32(0);
            auto Chase=[this,Who](double T){
                const int S=Land.SlotOf(*Who);
                return S>=0&&Land.Hand.Holds==EThing::None?FMath::Lerp(Reel->Last,FVector2D(Land.People[S].P.X,Land.People[S].P.Y),Rise<double>(0.,.6,T)):FVector2D(Land.Hand.Point.X,Land.Hand.Point.Y);
            };
            View(Cue(2.6,Chase,[](double T){return T>.82&&T<.90;},[this,Who]{double Q=1e9;for(const auto& P:Land.People)if(P.Id&&P.Size>.95f)if(const double D=FVector2D::Distance({P.P.X,P.P.Y},{8,16});D<Q){Q=D;*Who=P.Id;}}),{6,14},46,80,34);
            auto Woods=[this]{FVector2D Best(40,40);double Q=1e9;for(const auto& T:Land.Trees)if(T.Stands){int N=0;for(const auto& O:Land.Trees)N+=O.Stands&&FVector2D::Distance(O.At,T.At)<8;const double D=FVector2D::Distance(T.At,{0,30})-N*5;if(D<Q){Q=D;Best=T.At;}}return Best;};
            const FVector2D Trees=Woods();
            View(Cue(3.2,Go(Trees+FVector2D(-1.5,-1.5))),Trees,60,84,35);
            Cue(1.2,Go(Trees+FVector2D(-1.5,-1.5)),Tap);
            Cue(1.2,Go(Trees+FVector2D(-7,-7)));
            // The build tray: a house chosen, set down, filled by the hand.
            const int House=RowOf(TEXT("house"));
            const FVector2D Site=Spare(House,-75,24);
            View(Cue(2.6,Go(Site*.8),{},[this]{OpenMenu(EMenu::Build,FVector2D(-1,-1));}),Site*.8,62,74,36);
            Cue(1.8,Go(Site),{},[this,House]{CloseMenu();Land.Pick(ETool::Hand);Land.Pick(ETool::Place,House);});
            Cue(.9,Go(Site),Tap);
            const FVector2D Timber=Land.Store()+FVector2D(-3.5,0);
            View(Cue(2.2,Go(Timber),[](double T){return T>.55;}),(Site+Timber)*.5,54,66,34);
            Cue(1.1,Go(Site));
            Cue(2.6,Go(Site),[](double T){return T>.06&&T<.95;});
            FVector2D Stone(50,20);{double Q=1e9;for(const auto& K:Land.Rocks)if(K.Stands)if(const double D=FVector2D::Distance(K.At,Site);D<Q){Q=D;Stone=K.At;}}
            Cue(1.5,Go(Timber),[](double T){return T>.90&&T<.96;}); // the rest goes back on the heap
            View(Cue(2.0,Go(Stone),[](double T){return T>.90&&T<.97;}),(Site+Stone)*.5,FMath::Max(54.,FVector2D::Distance(Site,Stone)*1.1),58,34);
            View(Cue(1.8,Go(Site)),Site,46,52,31);
            Cue(3.0,Go(Site),[](double T){return T>.04&&T<.95;});
            View(Cue(2.4,Go(Site+FVector2D(9,9)),[this](double T){return Land.Hand.Holds!=EThing::None&&T>.80&&T<.86;}),Site,44,42,28);
            // A road drawn from it.
            const FVector2D From=Site+FVector2D(9,3),To=FVector2D(46,12);
            Cue(1.0,Go(From),{},[this]{Land.Pick(ETool::Hand);Land.Pick(ETool::Road);});
            View(Cue(3.4,[From,To](double T){return FMath::Lerp(From,To,T)+FVector2D(0,FMath::Sin(T*PI)*9);},[](double T){return T<.97;}),(From+To)*.5,62,74,42);
            Cue(1.2,Go(To+FVector2D(6,8)),{},[this]{Land.Pick(ETool::Road);});
            // A rock thrown; then the wheel: rain; fire and rain on it; a dome and a meteor beside it.
            auto Miracle=[&](const TCHAR* Id){const int M=R.Miracle(Id);return [this,M]{CloseMenu();Land.V().Prayer=FMath::Max(Land.V().Prayer,220.);Land.Pick(ETool::Hand);if(Land.Hand.Tool!=ETool::Miracle||Land.Hand.Row!=M)Land.Pick(ETool::Miracle,M);};};
            auto Wheel=[this]{Land.Pick(ETool::Hand);OpenMenu(EMenu::Miracles,FVector2D(-1,-1));};
            FVector2D Rock(50,20);{double Q=1e9;for(const auto& K:Land.Rocks)if(K.Stands&&!K.At.Equals(Stone,1))if(const double D=FVector2D::Distance(K.At,{40,26});D<Q){Q=D;Rock=K.At;}}
            const FVector2D Out=Rock.GetSafeNormal();
            View(Cue(1.9,Go(Rock),[](double T){return T>.86&&T<.93;},[this]{Land.Pick(ETool::Hand);}),Rock,54,FMath::RadiansToDegrees(FMath::Atan2(Out.Y,Out.X)),28);
            Cue(.9,[Rock,Out](double T){return Rock-Out*7*T;});
            Cue(.42,[Rock,Out](double T){return Rock-Out*7+Out*44*T*T;},[](double T){return T<.80;});
            View(Cue(2.8,Go(Rock+Out*8)),Rock+Out*22,72,FMath::RadiansToDegrees(FMath::Atan2(Out.Y,Out.X)),26);
            View(Cue(1.0,Go({-26,12})),{-26,12},62,140,30);
            Cue(2.2,Go({-26,12}),{},Wheel);
            Cue(.8,Go({-30,14}),{},Miracle(TEXT("rain")));
            View(Cue(4.0,[](double T){return FVector2D(-30+14*FMath::Sin(T*5),14+12*T);},[](double T){return T<.95;}),{-26,16},56,150,26);
            View(Cue(2.2,Go(Trees),{},Miracle(TEXT("fire"))),Trees,56,100,28);
            Cue(1.0,Go(Trees),Tap);
            View(Cue(4.6,Go(Trees+FVector2D(15,-12)),{},[this]{Land.Pick(ETool::Hand);}),Trees,42,112,24);
            Cue(1.0,Go(Trees),{},Miracle(TEXT("rain")));
            Cue(3.4,[Trees](double T){return Trees+FVector2D(FMath::Sin(T*8)*6,T*5);},[](double T){return T<.95;});
            View(Cue(1.0,Go({0,4})),{0,4},92,96,28);
            Cue(1.8,Go({0,4}),{},Wheel);
            Cue(.7,Go({0,4}),{},Miracle(TEXT("shield")));
            Cue(1.0,Go({0,4}),Tap);
            View(Cue(1.4,Go({52,34}),{},Miracle(TEXT("meteor"))),{26,16},96,74,24);
            Cue(.9,Go({52,34}),Tap);
            Cue(5.5,Go({34,14}),{},[this]{Land.Pick(ETool::Hand);});
            // Night by the fire, then morning over the village.
            View(Cue(5,Go({7,9}),{},[this]{Rate=2;}),{0,4},52,100,24);
            View(Cue(12,Go({4,12}),{},[this]{Rate=4;}),{0,6},104,122,22);
        }else if(Take==TEXT("landrival")&&Land.Next){
            const FVector2D Far=Land.Other,Mid=Far*.5;
            auto Miracle=[&](const TCHAR* Id){const int M=R.Miracle(Id);return [this,M]{CloseMenu();Land.Pick(ETool::Hand);if(Land.Grasp().Hand.Tool!=ETool::Miracle||Land.Grasp().Hand.Row!=M)Land.Pick(ETool::Miracle,M);};};
            auto Empty=[this]{Land.Pick(ETool::Hand);};
            // 1: from home over to the other town, and one of its people.
            View(Cue(4,Go({6,10})),{4,10},74,84,31);
            View(Cue(5,Go(Mid)),Mid+FVector2D(0,-6),150,88,30);
            View(Cue(4,Go(Far+FVector2D(6,14))),Far+FVector2D(0,8),70,96,30);
            View(Cue(4,[this,Someone,Far](double T){return FMath::Lerp(Reel->Last,Someone(Far+FVector2D(4,16),false),Rise<double>(0.,.4,T));}),Far+FVector2D(4,14),44,96,34);
            // 2: food from our store, carried over and set down among them.
            const FVector2D Food=Land.Store()+FVector2D(3.5,0),Gift=Far+FVector2D(4,20);
            View(Cue(3,Go(Food)),Food,48,80,34);
            Cue(1.8,Go(Food),[this](double T){const auto& H=Land.Grasp().Hand;return T<.92&&(H.Held||H.Hovers==EThing::Pile);}); // whoever stands on the heap is left alone
            View(Cue(4,Go(Gift)),Gift,58,92,30);
            Cue(.9,Go(Gift),Tap);
            View(Cue(3,Go(Gift+FVector2D(9,3))),Gift,40,98,30);
            // 3: plenty and rain over them.
            Cue(1,Go(Far+FVector2D(0,6)),{},Miracle(TEXT("plenty")));
            View(Cue(1.1,Go(Far+FVector2D(0,6)),Tap),Far+FVector2D(0,6),66,90,30);
            View(Cue(3.4,Go(Far+FVector2D(12,10)),{},Empty),Far+FVector2D(0,8),66,100,28);
            // 4: Orrun's answer over our town, and our rain on it.
            auto Lit=[this]{const FVale& L=Land;FVector2D At(20,20);if(L.Fires.Num())At=FVector2D(L.Fires[0].P);return At;};
            View(Cue(4,Go({10,6}),{},[this]{
                FGodAct Omen;Omen.Act=uint8(Land.Folk().Gift(TEXT("omen")));Omen.God=2;Omen.Village=Land.Village;Omen.Amount=1;
                if(Land.Map->Give(Omen)){Omen.Day=Land.Map->Day;Land.Herald(Omen);}
            }),{0,10},84,84,28);
            Cue(1.4,[Lit](double){return Lit();},{},[this]{Land.Pick(ETool::Hand);Land.Pick(ETool::Miracle,FRules::Shared().Miracle(TEXT("rain")));});
            View(Cue(5,[this,Lit](double T){return FMath::Lerp(FVector2D(Land.Palm().Point),Lit(),.2);},[](double T){return T<.97;}),{8,14},62,84,30);
            // 5: those who have made up their minds walk over.
            View(Cue(2,Go({20,8}),{},[this,Empty,Depart]{Empty();Depart(0,160,10);Land.Part=.30;}),Far+FVector2D(-10,6),60,150,24);
            View(Cue(7,[Someone,Far](double){return Someone(Far*.8,true)+FVector2D(-5,-5);},{},[this]{Rate=2;}),Far*.75,64,170,24);
            View(Cue(8,[Someone,Mid](double){return Someone(Mid,true)+FVector2D(-5,-5);}),Mid,66,176,24);
            View(Cue(8,[Someone](double){return Someone({20,4},true)+FVector2D(4,4);}),{24,6},70,150,26);
            View(Cue(7,Go({30,20}),{},[this]{Rate=4;Land.Part=.62;}),Mid+FVector2D(0,-10),170,92,27);
        }else if(Take==TEXT("landfire")){
            View(Cue(.1,Go({0,0}),{},[this]{const auto& Q=FRules::Shared();FVector2D T(30,30);for(const auto& K:Land.Trees)if(K.Stands&&K.At.Size()>40){T=K.At;break;}Focus=T;Distance=Near=46;Pitch=24;Land.Cast(Q.Miracle(TEXT("fire")),Land.Ground.At(T.X,T.Y));}),{1e9,0},0,1e9,0);
            Cue(100,Go({20,20}));
        }else Cue(200,[](double T){return FVector2D(7+3*FMath::Sin(T*200),6);});
    }
    if(Take==TEXT("landsheet")){
        // Many looks from one launch: a view for every ten frames, so the sky light has caught up.
        const int View=int(Seconds*30+.5)/10;
        CloseMenu();
        const double Clock=Land.Part;(void)Clock;
        switch(View%6){
        case 0:Still(.33,{0,6},84,90,34);break;
        case 1:Still(.33,{0,6},84,90,34);Snap=Menu!=EMenu::Build;Menu=EMenu::Build;break;
        case 2:Still(.33,{4,14},60,80,34);Menu=EMenu::Miracles;break;
        case 3:Still(.752,{-20,40},64,140,2);break;
        case 4:Still(.93,{4,8},64,80,28);break;
        default:Still(.24,{4,2},26,70,28);break;
        }
        if(Menu!=EMenu::None)MenuOpen=1;
    }
    if(Take==TEXT("landtwo")&&Land.Next){
        const int View=int(Seconds*30+.5)/10,Frame=int(Seconds*30+.5)%10;
        const FVector2D Far=Land.Other;
        auto& Hand=Reel->Cues[0].Hand;
        CloseMenu();
        switch(View%6){
        case 0:Still(.33,Far*.5+FVector2D(0,4),190,90,33);break;
        case 1:Still(.33,Far+FVector2D(0,6),84,90,34);break;
        case 2:Still(.33,Far+FVector2D(2,12),46,90,34);Hand=[Someone,Far](double){return Someone(Far+FVector2D(3,14),false);};break;
        case 3:if(!Frame&&Seconds>0){Hand=[](double){return FVector2D(9,7);};Depart(-1,200);for(int K=0;K<260;K++){Land.Part=.3;Land.Step(.05,Aim({9,7},false));}}
            {const FVector2D At=Someone(Far*.5,true);Still(.30,At,34,120,26);}break;
        case 4:Still(.33,Far*.5+FVector2D(0,2),70,90,30);break;
        default:Still(.93,Far*.5+FVector2D(0,6),170,84,28);break;
        }
    }
    auto& Q=*Reel;
    if(Q.At<0||(Q.Gone>=Q.Cues[Q.At].For&&Q.At+1<Q.Cues.Num())){
        if(Q.At>=0)Q.Last=FVector2D(Land.Palm().Point);
        UE_LOG(LogTemp,Display,TEXT("Land film cue=%d at=%.1f holds=%d amount=%.1f tool=%d row=%d site=%d prayer=%.0f fires=%d roads=%d thrown=%d hour=%.1f"),Q.At+1,Seconds,int(Land.Grasp().Hand.Holds),Land.Grasp().Hand.Amount,int(Land.Grasp().Hand.Tool),Land.Grasp().Hand.Row,Land.Grasp().Hand.Site,Land.V().Prayer,Land.Fires.Num(),Land.V().Roads.Num(),Land.Thrown,Land.Hour());
        Q.Gone=0;++Q.At;
        if(Q.Cues[Q.At].Start)Q.Cues[Q.At].Start();
    }
    const auto& C=Q.Cues[Q.At];
    const double T=FMath::Min(1.,Q.Gone/C.For);
    const double Ease=1-FMath::Exp(-Dt*1.5);
    if(C.Focus.X<1e8){
        Focus=FMath::Lerp(Focus,C.Focus,Ease);Distance=Near=FMath::Lerp(Near,C.Distance,Ease);Pitch=FMath::Lerp(Pitch,C.Pitch,Ease);
        Yaw+=FMath::FindDeltaAngleDegrees(Yaw,C.Yaw)*Ease;
    }
    Look();
    Land.Speed=Rate;
    Frame(Dt,Aim(C.Hand(T),C.Hold&&C.Hold(T)));
    Q.Gone+=Dt;
}
