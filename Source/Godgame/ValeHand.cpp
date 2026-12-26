#include "Vale.h"

// The hand: pick up, put down, throw, pour, lay out, draw a road, work a miracle. Every change to the village goes through
// FVale::Do, one logged god act; what flies, burns and glows in between is the land's.
namespace Vale
{
namespace
{
constexpr int Wood(){return Matter::SubstanceIndex(&Matter::Wood);}
FVector2D XY(const FVector& A){return {A.X,A.Y};}
}
bool FVale::Shielded(FVector2D At) const
{
    for(const auto& D:Domes)if(FVector2D::Distance(D.At,At)<D.Radius)return true;
    return false;
}
void FVale::Pick(ETool Tool,int Row)
{
    if(Over&&Next){Next->Pick(Tool,Row);return;}
    if(Hand.Held&&Hand.Holds!=EThing::None)return; // finish the throw first
    const bool Same=Hand.Tool==Tool&&Hand.Row==Row&&Tool!=ETool::Hand;
    Hand.Tool=Same?ETool::Hand:Tool;Hand.Row=Row;Hand.Drawing=false;
}
bool FVale::CanPlace(int Row,FVector2D At) const
{
    const auto& Rows=Folk().Works.Rows;
    if(!Rows.IsValidIndex(Row))return false;
    const double Q=Rows[Row].RadiusM;
    if(!Ours()||!Mine(At,Q))return false;
    if(At.Size()<Q+7||FVector2D::Distance(At,Store())<Q+4)return false;
    double Low=1e9,High=-1e9;
    for(int K=0;K<8;K++){
        const FVector2D P=At+FVector2D(FMath::Cos(K*PI/4),FMath::Sin(K*PI/4))*Q;
        if(!Ground.Dry(P.X,P.Y))return false;
        const double H=Ground.Height(P.X,P.Y);Low=FMath::Min(Low,H);High=FMath::Max(High,H);
    }
    if(High-Low>Q*.55)return false;
    for(const auto& W:V().Works)if(W.Stands()&&FVector2D::Distance(At,{W.X,W.Y})<(Q+Rows[W.Kind].RadiusM)*.95)return false;
    return true;
}
uint8 FVale::CallAt(FVector2D At,int32 Person,ENear& Near) const
{
    const auto& Rows=Folk().Works.Rows;
    if(!Ours()){Near=ENear::None;const int I=SlotOf(Person);return I>=0?V().Folk[I].Calling:0;} // a god calls only its own
    auto WorkNear=[&](double Reach,auto Fits){
        for(const auto& W:V().Works)if(W.Stands()&&Fits(W,Rows[W.Kind].Effect)&&FVector2D::Distance(At,{W.X,W.Y})<Rows[W.Kind].RadiusM+Reach)return true;
        return false;
    };
    for(const auto& D:FRules::Shared().Drops){
        bool Is=false;
        switch(D.Near){
        case ENear::Site: Is=WorkNear(D.ReachM,[](const FFolkWork& W,EWorkEffect){return !W.Done;});break;
        case ENear::Shrine: Is=WorkNear(D.ReachM,[](const FFolkWork&,EWorkEffect E){return E==EWorkEffect::Altar;});break;
        case ENear::School: Is=WorkNear(D.ReachM,[](const FFolkWork&,EWorkEffect E){return E==EWorkEffect::Learn;});break;
        case ENear::Field: Is=WorkNear(D.ReachM,[](const FFolkWork&,EWorkEffect E){return E==EWorkEffect::Field;});break;
        case ENear::Home:
            Is=WorkNear(D.ReachM,[](const FFolkWork&,EWorkEffect E){return E==EWorkEffect::Beds;});
            for(const auto& H:Huts)Is|=H.Stands&&FVector2D::Distance(At,H.At)<D.ReachM;
            break;
        case ENear::Tree: for(const auto& T:Trees)Is|=T.Stands&&FVector2D::Distance(At,T.At)<D.ReachM;break;
        case ENear::Rock: for(const auto& K:Rocks)Is|=K.Stands&&FVector2D::Distance(At,K.At)<D.ReachM;break;
        case ENear::Hearth: Is=At.Size()<D.ReachM;break;
        case ENear::Meadow: Is=At.Size()>30&&Ground.Dry(At.X,At.Y);break;
        default: break;
        }
        if(Is){Near=D.Near;return D.Call;}
    }
    // Nowhere in particular: they keep the calling they had.
    Near=ENear::None;
    const int I=SlotOf(Person);
    return I>=0?V().Folk[I].Calling:0;
}
void FVale::Seek()
{
    // What a grab here would take: a person first, then a heap, a rock, a tree.
    Hand.Hovers=EThing::None;Hand.HoverIndex=-1;Hand.Site=-1;
    const FVector2D At=XY(Hand.Point);
    if(const int W=WorkAt(At,2);W>=0&&!V().Works[W].Done)Hand.Site=W;
    if(Hand.Tool!=ETool::Hand||Hand.Holds!=EThing::None)return;
    // Over a heap only someone right under the fingers is meant.
    double Best=FVector2D::Distance(At,Store())<6.5?.9:2.4;
    for(int I=0;I<People.Num();I++){
        const auto& P=People[I];
        if(!P.Id||P.Pose==EPose::Held||P.Pose==EPose::Flying)continue;
        const double D=FVector2D::Distance(At,XY(P.P));
        if(D<Best){Best=D;Hand.Hovers=EThing::Person;Hand.HoverIndex=I;}
    }
    if(Hand.HoverIndex>=0)return;
    // The store: three heaps side by side, wood, stone and food.
    if(FVector2D::Distance(At,Store())<6.5){
        const double Dx=At.X-Store().X;
        Hand.Hovers=EThing::Pile;Hand.HoverIndex=Dx<-1.8?-1:Dx>1.8?-3:-2;
        return;
    }
    for(int I=0;I<Piles.Num();I++)if(FVector2D::Distance(At,Piles[I].At)<2.6){Hand.Hovers=EThing::Pile;Hand.HoverIndex=I;return;}
    if(WorkAt(At)>=0)return;
    Best=2.8;
    for(int I=0;I<Rocks.Num();I++)if(Rocks[I].Stands){const double D=FVector2D::Distance(At,Rocks[I].At)-Rocks[I].Size*.7;if(D<Best){Best=D;Hand.Hovers=EThing::Rock;Hand.HoverIndex=I;}}
    for(int I=0;I<Trees.Num();I++)if(Trees[I].Stands){const double D=FVector2D::Distance(At,Trees[I].At);if(D<Best){Best=D;Hand.Hovers=EThing::Tree;Hand.HoverIndex=I;}}
}
static uint8 HeapOf(const FVale& L,int Index)
{
    // Which substance a store heap gives: the stone heap gives what it holds most of.
    if(Index>=0)return L.Piles[Index].What;
    if(Index==-1)return uint8(Wood());
    if(Index==-3)return FGodAct::Food;
    int Best=Matter::SubstanceIndex(&Matter::Stone);
    for(int S=0;S<Matter::SubstanceCount;S++)if(FFolkWorks::Bin(S)==1&&L.V().Goods[S]>L.V().Goods[Best])Best=S;
    return uint8(Best);
}
void FVale::Grab()
{
    const auto& R=FRules::Shared();
    auto& S=V();
    switch(Hand.Hovers){
    case EThing::Person:{
        auto& P=People[Hand.HoverIndex];
        P.Pose=EPose::Held;P.Way.Reset();P.Load=0;
        Hand.Holds=EThing::Person;Hand.Id=P.Id;Hand.Size=P.Size;
        break;
    }
    case EThing::Tree:{
        auto& T=Trees[Hand.HoverIndex];
        const double N=FMath::Min<double>(R.WoodPerTree,S.Ground[Wood()]);
        if(N<=0||!Do(EFolkGift::Take,N,int32(EHandPlace::Land),uint8(Wood())))return;
        T.Stands=false;T.Grown=0;
        Hand.Holds=EThing::Tree;Hand.What=uint8(Wood());Hand.Amount=N;Hand.Look=T.Look;Hand.Size=T.Size;
        Flash(EFlash::Puff,Ground.At(T.At.X,T.At.Y),1.4f,FLinearColor(.45f,.32f,.2f));
        break;
    }
    case EThing::Rock:{
        auto& K=Rocks[Hand.HoverIndex];
        const double N=FMath::Min<double>(R.StonePerRock,S.Ground[K.Substance]);
        if(N<=0||!Do(EFolkGift::Take,N,int32(EHandPlace::Land),K.Substance))return;
        K.Stands=false;K.Grown=0;
        Hand.Holds=EThing::Rock;Hand.What=K.Substance;Hand.Amount=N;Hand.Size=K.Size;
        Flash(EFlash::Puff,Ground.At(K.At.X,K.At.Y),1.4f,FLinearColor(.5f,.45f,.4f));
        break;
    }
    case EThing::Pile:{
        const uint8 What=HeapOf(*this,Hand.HoverIndex);
        const bool Food=What==FGodAct::Food;
        const double N=FMath::Min(Food?S.Granary:double(S.Goods[What]),Food?R.ScoopFood:R.ScoopSamples);
        if(N<.5||!Do(EFolkGift::Take,N,int32(EHandPlace::Store),What)){Say(Food?TEXT("No food in store"):TEXT("None in store"));return;}
        if(Hand.HoverIndex>=0)Piles[Hand.HoverIndex].Amount-=N;
        Hand.Holds=EThing::Pile;Hand.What=What;Hand.Amount=N;Hand.Owed=0;
        break;
    }
    default: return;
    }
    Hand.Grabbed=true;
}
void FVale::Pour(double Dt)
{
    const auto& R=FRules::Shared();
    auto& S=V();
    const bool Food=Hand.What==FGodAct::Food;
    const FVector2D At=XY(Hand.Point);
    // Over a heap of the same thing, holding on scoops more; over an open site it pours and the walls go up.
    if(Hand.Site>=0&&!Food&&FFolkWorks::Bin(Hand.What)>=0&&Hand.Amount>0){
        Hand.Owed+=Dt*R.PourPerSecond;
        if(Hand.Owed>=1||Hand.Amount<1){
            const double N=FMath::Min(FMath::Max(1.,FMath::FloorToDouble(Hand.Owed)),Hand.Amount);
            auto& W=S.Works[Hand.Site];
            const float Before=W.In(FFolkWorks::Bin(Hand.What));
            const uint8 Kind=W.Kind;
            if(Do(EFolkGift::Pour,N,Hand.Site,Hand.What)){
                Hand.Owed=FMath::Max(0.,Hand.Owed-N);
                Hand.Amount-=S.Works[Hand.Site].In(FFolkWorks::Bin(Hand.What))-Before;
                Flash(EFlash::Puff,Ground.At(At.X,At.Y,1),.8f,Hand.What==Wood()?FLinearColor(.75f,.5f,.25f):FLinearColor(.7f,.68f,.62f));
                if(Hand.Amount<.05)Hand.Amount=0;
                Hand.Pouring=true;
                if(S.Works[Hand.Site].Done)WalksStale=true;
            }else{
                // This site has all it takes of that; it wants the other.
                Hand.Owed=0;
                const bool Timber=FFolkWorks::Bin(Hand.What)==0;
                Say(FString::Printf(TEXT("%s has all the %s it needs"),*Folk().Works.Rows[Kind].Label,Timber?TEXT("wood"):TEXT("stone")));
            }
        }else Hand.Pouring=true;
        return;
    }
    // Trees and rocks: held over more of the same, the hand gathers them into the bundle.
    if((Hand.Holds==EThing::Tree||Hand.Holds==EThing::Rock)&&Hand.Site<0){
        const bool Timber=Hand.Holds==EThing::Tree;
        if((Hand.Owed+=Dt)<R.SweepSeconds||Hand.Amount>=R.HandSamples)return;
        int Best=-1;double Q=R.SweepM;
        if(Timber){for(int I=0;I<Trees.Num();I++)if(Trees[I].Stands)if(const double D=FVector2D::Distance(Trees[I].At,At);D<Q){Q=D;Best=I;}}
        else for(int I=0;I<Rocks.Num();I++)if(Rocks[I].Stands&&Rocks[I].Substance==Hand.What)if(const double D=FVector2D::Distance(Rocks[I].At,At);D<Q){Q=D;Best=I;}
        if(Best<0)return;
        Hand.Owed=0;
        const double N=FMath::Min3(Timber?R.WoodPerTree:R.StonePerRock,double(S.Ground[Hand.What]),R.HandSamples-Hand.Amount);
        if(N<=0||!Do(EFolkGift::Take,N,int32(EHandPlace::Land),Hand.What))return;
        Hand.Amount+=N;Hand.Gathered=true;
        const FVector2D From=Timber?Trees[Best].At:Rocks[Best].At;
        if(Timber){Trees[Best].Stands=false;Trees[Best].Grown=0;}else{Rocks[Best].Stands=false;Rocks[Best].Grown=0;}
        Flash(EFlash::Puff,Ground.At(From.X,From.Y),1.4f,FLinearColor(.45f,.32f,.2f));
        return;
    }
    int Heap=INT_MIN;
    if(FVector2D::Distance(At,Store())<6.5)Heap=Food?-3:Hand.What==Wood()?-1:-2;
    for(int I=0;I<Piles.Num();I++)if(Piles[I].What==Hand.What&&FVector2D::Distance(At,Piles[I].At)<2.6)Heap=I;
    const double Most=Food?R.HandFood:R.HandSamples;
    if(Heap!=INT_MIN&&Hand.Amount<Most){
        Hand.Owed+=Dt*(Food?R.ScoopFoodPerSecond:R.ScoopPerSecond);
        const double Step=Food?20:1;
        if(Hand.Owed>=Step){
            double N=FMath::Min3(FMath::FloorToDouble(Hand.Owed),Most-Hand.Amount,Food?S.Granary:double(S.Goods[Hand.What]));
            if(Heap>=0)N=FMath::Min(N,Piles[Heap].Amount);
            Hand.Owed=0;
            if(N>=.5&&Do(EFolkGift::Take,N,int32(EHandPlace::Store),Hand.What)){Hand.Amount+=N;if(Heap>=0)Piles[Heap].Amount-=N;}
        }
    }
}
void FVale::Release(bool Throws)
{
    if(Hand.Holds==EThing::None)return;
    FBody B;
    B.Kind=Hand.Holds;B.P=Hand.P;B.Id=Hand.Id;B.What=Hand.What;B.Amount=Hand.Amount;B.Look=Hand.Look;B.Size=Hand.Size;
    if(Throws){
        const auto& R=FRules::Shared();
        FVector Out=Hand.V*R.ThrowGain;
        Out.Z=FMath::Max(Out.Z,0.)+Out.Size2D()*.42; // a flick of the wrist lifts
        B.V=Out.GetClampedToMaxSize(R.ThrowMostMps);
        Thrown++;
    }else B.P=FVector(Hand.Point.X,Hand.Point.Y,FMath::Max(Hand.Point.Z+1.2,Hand.P.Z-2.5));
    if(B.Kind==EThing::Person){const int I=SlotOf(B.Id);if(I<0){Hand.Holds=EThing::None;return;}People[I].Pose=EPose::Flying;}
    Bodies.Add(B);
    Hand.Holds=EThing::None;Hand.Amount=0;Hand.Id=0;Hand.Pouring=false;Hand.Calls=0;Hand.Near=ENear::None;
}
void FVale::MoveHand(double Dt,const FHandInput& In)
{
    const auto& R=FRules::Shared();
    if(Dt<=0)return;
    FVector At;
    if(Ground.Hit(In.Origin,In.Direction,At)){
        const double E=Ground.Extent-3;
        Hand.Point=FVector(FMath::Clamp(At.X,-E,E),FMath::Clamp(At.Y,-E,E),0);
        Hand.Point.Z=FMath::Max(0.,Ground.Height(Hand.Point.X,Hand.Point.Y));
    }
    const bool Down=In.Hold&&!Hand.Held,Up=!In.Hold&&Hand.Held;
    const double Lift=Hand.Holds!=EThing::None?R.LiftM:Hand.Tool==ETool::Miracle?R.LiftM*.9:1.8;
    const FVector To=Hand.Point+FVector(0,0,Lift);
    const FVector Go=FMath::Lerp(Hand.P,To,1-FMath::Exp(-Dt*16));
    Hand.V=FMath::Lerp(Hand.V,(Go-Hand.P)/Dt,1-FMath::Exp(-Dt*12)); // the last tenth of a second is the throw
    Hand.P=Go;
    Hand.Grip=FMath::FInterpTo(Hand.Grip,Hand.Holds!=EThing::None?1.f:In.Hold?.8f:Hand.Hovers!=EThing::None?.25f:0.f,float(Dt),14);
    Hand.Held=In.Hold;Hand.Pouring=false;
    if(In.Hold)Hand.HeldFor+=Dt;
    Seek();
    const FVector2D G=XY(Hand.Point);
    const bool Quick=Hand.HeldFor<R.TapSeconds;
    switch(Hand.Tool){
    case ETool::Hand:{
        if(Down){Hand.HeldFor=0;Hand.Grabbed=Hand.Gathered=false;if(Hand.Holds==EThing::None)Grab();}
        if(Hand.Holds==EThing::Person)Hand.Calls=CallAt(G,Hand.Id,Hand.Near);
        if(In.Hold&&Hand.Holds==EThing::Pile&&Hand.HeldFor>R.TapSeconds)Pour(Dt);
        else if(In.Hold&&(Hand.Holds==EThing::Tree||Hand.Holds==EThing::Rock)&&Hand.HeldFor>R.TapSeconds)Pour(Dt);
        if((Hand.Holds==EThing::Tree||Hand.Holds==EThing::Rock||Hand.Holds==EThing::Pile)&&Hand.Amount<=.05){Hand.Holds=EThing::None;Hand.Amount=0;}
        if(Up&&Hand.Holds!=EThing::None){
            // A flick throws. A tap that took something keeps it; the next tap sets it down. Material held over a site or heap, or just gathered, stays in the hand.
            const bool Flick=Hand.V.Size2D()>R.SafeMps*.8;
            const bool Handling=Hand.Holds==EThing::Pile||(Hand.Site>=0&&Hand.Holds!=EThing::Person);
            if(Hand.Gathered){}
            else if(Flick)Release(true);
            else if(!(Hand.Grabbed&&(Quick||Handling))&&!(Handling&&!Quick&&(Hand.Site>=0||FVector2D::Distance(G,Store())<6.5)))Release(false);
        }
        if(Up)Hand.HeldFor=0;
        break;
    }
    case ETool::Road:{
        // Hold and draw: a road follows the hand in short pieces, joining an end or a building it starts beside.
        if(Down&&!Theirs()){
            Hand.Drawing=Ground.Dry(G.X,G.Y);Hand.RoadFrom=G;
            double Best=5;
            for(const auto& Q:V().Roads)for(const FVector2D& P:{FVector2D(Q.X,Q.Y),FVector2D(Q.X2,Q.Y2)})if(const double D=FVector2D::Distance(P,G);D<Best){Best=D;Hand.RoadFrom=P;}
        }
        if(Hand.Drawing&&(In.Hold||Up)){
            const double D=FVector2D::Distance(Hand.RoadFrom,G);
            if(D>=R.RoadStepM||(Up&&D>2)){
                const FVector2D To2=D>R.RoadStepM*1.5?Hand.RoadFrom+(G-Hand.RoadFrom)/D*R.RoadStepM:G;
                if(Ground.Dry(To2.X,To2.Y)&&Do(EFolkGift::Road,1,0,0,Hand.RoadFrom,To2)){
                    Hand.RoadFrom=To2;Flash(EFlash::Puff,Ground.At(To2.X,To2.Y),.9f,FLinearColor(.75f,.62f,.42f));
                    Reconcile(false);
                }else if(!Ground.Dry(To2.X,To2.Y))Hand.Drawing=false;
            }
        }
        if(Up){Hand.Drawing=false;Hand.HeldFor=0;}
        break;
    }
    case ETool::Place:{
        // A building turns its door to the nearest road, else to the hearth.
        double Best=26;FVector2D Face=-G;
        for(const auto& Q:V().Roads)if(const double D=Q.Off(G.X,G.Y);D<Best){
            const FVector2D A(Q.X,Q.Y),B(Q.X2,Q.Y2);
            const double T=FMath::Clamp(FVector2D::DotProduct(G-A,B-A)/FMath::Max(.01,(B-A).SizeSquared()),0.,1.);
            Best=D;Face=FMath::Lerp(A,B,T)-G;
        }
        Hand.Turn=float(FMath::RadiansToDegrees(FMath::Atan2(Face.Y,Face.X)));
        Hand.Fits=CanPlace(Hand.Row,G);
        if(Down){
            Hand.HeldFor=0;
            if(Hand.Fits&&Do(EFolkGift::Place,1,0,uint8(Hand.Row),G,FVector2D(Hand.Turn,0))){
                Shown.SetNumZeroed(V().Works.Num());
                for(auto& T:Trees)if(T.Stands&&WorkAt(T.At,1)>=0)T.Stands=false;
                Reconcile(false);PaintRoads();
                Flash(EFlash::Raised,Ground.At(G.X,G.Y),float(Folk().Works.Rows[Hand.Row].RadiusM)*.7f);
                Say(Folk().Works.Rows[Hand.Row].Label+TEXT(" laid out"));
                Hand.Tool=ETool::Hand;Hand.Held=true;Hand.Grabbed=true;
            }else if(!Theirs())Say(TEXT("No room here"));
        }
        break;
    }
    case ETool::Raze:
        if(Down)if(const int W=WorkAt(G);W>=0&&!Theirs()){
            const FVector At3=Ground.At(V().Works[W].X,V().Works[W].Y);
            if(Do(EFolkGift::Raze,1,W)){Flash(EFlash::Puff,At3,5,FLinearColor(.7f,.6f,.5f));Shown[W]=0;WalksStale=true;Paint.Init(FColor(0,0,0,0),Splat*Splat);PaintRoads();Reconcile(false);Hand.Tool=ETool::Hand;}
        }
        if(Up)Hand.HeldFor=0;
        break;
    case ETool::Miracle:{
        const auto& M=R.Miracles[Hand.Row];
        const double Reach=M.RadiusM;
        if(Down){Hand.HeldFor=0;Hand.Owed=0;Hand.Fits=Prayer()>=M.Cost&&(M.Pour<=0||Spend(M.Cost));if(!Hand.Fits)Say(TEXT("Not enough prayer"));}
        if(M.Pour>0&&In.Hold&&Hand.Fits){
            // Poured: rain falls where the hand goes, for as long as there is prayer to pay for it.
            Hand.Owed+=Dt;Hand.Pouring=true;
            bool Near=false;
            for(auto& C:Rains)if(FVector2D::Distance(C.At,G)<Reach*.5){C.Left=FMath::Max(C.Left,2.5f);C.At=FMath::Lerp(C.At,G,FMath::Min(1.,Dt*3));Near=true;}
            if(!Near)Rains.Add({G,2.5f});
            if(Hand.Owed>=.5){
                if(!Spend(M.Pour*Hand.Owed)){Hand.Fits=false;Say(TEXT("The prayer has run out"));}
                else Do(EFolkGift::Rain,M.Amount*Hand.Owed);
                Hand.Owed=0;
            }
        }
        if(Up){
            if(M.Pour<=0&&Hand.Fits){
                const bool Flick=Hand.V.Size2D()>R.SafeMps*.8;
                if(Flick&&Spend(M.Cost)){
                    FBody B;B.Kind=EThing::Orb;B.Id=Hand.Row;B.P=Hand.P;
                    FVector Out=Hand.V*R.ThrowGain;Out.Z=FMath::Max(Out.Z,0.)+Out.Size2D()*.42;
                    B.V=Out.GetClampedToMaxSize(R.ThrowMostMps);
                    Bodies.Add(B);Thrown++;
                }else if(!Flick&&Spend(M.Cost))Cast(Hand.Row,Hand.Point);
            }
            Hand.Fits=false;Hand.HeldFor=0;
        }
        break;
    }
    }
    if(!In.Hold)Hand.HeldFor=0;
}
// ---- Miracles ----
void FVale::Cast(int Row,const FVector& At3)
{
    const auto& R=FRules::Shared();
    const auto& M=R.Miracles[Row];
    const FVector2D At=XY(At3);
    if(!Mine(At)){Across()->Cast(Row,At3-FVector(Other,0));return;}
    if(M.Id==TEXT("rain")){Rains.Add({At,6});Do(EFolkGift::Rain,M.Amount*5);}
    else if(M.Id==TEXT("fire")){
        if(Shielded(At)){Flash(EFlash::Spark,At3+FVector(0,0,3),3,M.Colour);return;}
        Flash(EFlash::Crater,At3,3,M.Colour);Ignite(At,M.RadiusM);Frighten(At,M.RadiusM*4);
    }else if(M.Id==TEXT("heal")){
        Flash(EFlash::Heal,At3,float(M.RadiusM),M.Colour);
        int Eased=0;
        for(int I=0;I<People.Num();I++){
            auto& P=People[I];
            if(!P.Id||FVector2D::Distance(XY(P.P),At)>M.RadiusM)continue;
            P.Glow=1.6f;
            if((V().Folk[I].Flags&FFolk::BodyFlag)&&Do(EFolkGift::Ease,M.Amount,P.Id))Eased++;
        }
        if(Eased){Witness(At,true);Say(FString::Printf(TEXT("%d healed"),Eased));}
    }else if(M.Id==TEXT("bolt")){
        Flash(EFlash::Bolt,At3,float(M.RadiusM),M.Colour);
        if(Shielded(At))return;
        Flash(EFlash::Crater,At3,1.6f,M.Colour);
        Ignite(At,M.RadiusM*.7);
        bool Hit=false;
        for(int I=0;I<People.Num();I++)if(People[I].Id&&People[I].Pose!=EPose::Held&&FVector2D::Distance(XY(People[I].P),At)<M.RadiusM*.7){Hurt(People[I].Id,M.Amount);Hit=true;}
        if(const int W=WorkAt(At);W>=0)Break(W,M.Amount*.4);
        Frighten(At,30);
        if(Hit)Witness(At,false);
    }else if(M.Id==TEXT("shield"))Domes.Add({At,float(M.Amount),float(M.RadiusM)});
    else if(M.Id==TEXT("plenty")){
        const int Act=Folk().Gift(TEXT("plenty"));
        if(Act>=0&&Map->Give(Village,Act)){
            Piles.Add({At,FGodAct::Food,Folk().Acts[Act].Amount});
            Flash(EFlash::Gold,At3,float(M.RadiusM),M.Colour);
        }
    }else if(M.Id==TEXT("meteor")){
        FBody B;B.Kind=EThing::Meteor;B.Id=Row;B.Size=2.6f;
        const FVector From(-70,95,150);
        B.P=At3+From;B.V=-From.GetSafeNormal()*85;
        Bodies.Add(B);Frighten(At,M.RadiusM*3);
    }
}
void FVale::Hurt(int32 Id,double Percent)
{
    const int I=SlotOf(Id);
    if(I<0||Percent<1)return;
    Do(EFolkGift::Harm,FMath::Min(Percent,100.),Id);
    if(People.IsValidIndex(I)&&People[I].Pose!=EPose::Held){People[I].Pose=EPose::Down;People[I].Dwell=2.5f;}
}
void FVale::Break(int Work,double Percent)
{
    if(!V().Works.IsValidIndex(Work)||!V().Works[Work].Stands()||Percent<3)return;
    const auto& W=V().Works[Work];
    const bool Whole=W.Done;
    const auto Lived=Whole?Residents(Work):TArray<int32>();
    Do(EFolkGift::Break,FMath::Min(Percent,100.),Work);
    Flash(EFlash::Puff,Ground.At(W.X,W.Y,1.5),3,FLinearColor(.7f,.62f,.5f));
    if(Whole&&!W.Done)for(const int32 Id:Lived)Sign(TEXT("home-lost"),Id); // whose roof it was remember it for themselves
    if(Whole&&Ours())Say(Folk().Works.Rows[W.Kind].Label+TEXT(" broken; it needs rebuilding"));
    WalksStale=true;
}
TArray<int32> FVale::Residents(int Work) const
{
    TArray<int32> Out;
    const auto& W=V().Works[Work];
    const auto& Row=Folk().Works.Rows[W.Kind];
    if(W.Done&&Row.Effect==EWorkEffect::Beds)for(int I=0;I<V().Folk.Num();I++)
        if(V().Folk[I].Alive()&&FVector2D::Distance(HomeOf(I),{W.X,W.Y})<Row.RadiusM+2)Out.Add(V().Folk[I].Life.Id);
    return Out;
}
void FVale::Rescue(const FFire& F)
{
    // A fire some other god set, put out by our rain or under our dome: whoever it was coming for knows who saved them.
    const FVector2D At=XY(F.P);
    TArray<int32> Who;
    if(F.Kind==EThing::None&&V().Works.IsValidIndex(F.Index))Who=Residents(F.Index);
    for(const auto& P:People)if(P.Id&&FVector2D::Distance(XY(P.P),At)<FRules::Shared().SaveM)Who.AddUnique(P.Id);
    int N=0;
    for(const int32 Id:Who){
        bool Told=false;
        Saved.Add(Id,&Told);
        if(Told||!Sign(TEXT("save"),Id))continue;
        N++;
        if(const int I=SlotOf(Id);People.IsValidIndex(I))People[I].Glow=2;
    }
    if(N)Say(FString::Printf(TEXT("%d saved from the fire"),N));
}
void FVale::Frighten(FVector2D At,double Radius)
{
    for(auto& P:People){
        if(!P.Id||P.Pose==EPose::Held||P.Pose==EPose::Flying||P.Pose==EPose::Down)continue;
        const FVector2D D=XY(P.P)-At;
        if(D.Size()>Radius)continue;
        P.Fear=float(FRules::Shared().FearSeconds);
        const FVector2D To=XY(P.P)+D.GetSafeNormal()*24;
        P.Goal=Ground.Dry(To.X,To.Y)?To:FVector2D(Dice.FRandRange(-10,10),Dice.FRandRange(-10,10));
        P.Seeks=true;P.Dwell=0;P.Load=0;P.Pose=EPose::Walk;
    }
}
void FVale::Witness(FVector2D At,bool Kind)
{
    // Only a deed someone was near enough to see is talked of; then the whole village hears.
    int Saw=0;
    for(const auto& P:People)Saw+=P.Id&&FVector2D::Distance(XY(P.P),At)<FRules::Shared().WitnessM;
    if(Saw>1)if(const int Row=Folk().Gift(Kind?TEXT("kindness"):TEXT("cruelty"));Row>=0)Map->Give(Village,Row,Blame);
}
// ---- Flight ----
void FVale::Impact(FBody& B,double Fast)
{
    const auto& R=FRules::Shared();
    const FVector2D At=XY(B.P);
    if(B.Kind==EThing::Rock||B.Kind==EThing::Tree){
        const double Force=B.Kind==EThing::Rock?1.:.45;
        for(int I=0;I<People.Num();I++){
            auto& P=People[I];
            if(!P.Id||P.Pose==EPose::Held||P.Pose==EPose::Flying||P.Pose==EPose::Down||FVector::Distance(P.P,B.P)>R.HitRadiusM*(.6+.4*B.Size))continue;
            if(Fast>R.SafeMps*.6){Hurt(P.Id,(Fast-R.SafeMps*.6)*2.4*Force);Witness(At,false);}
        }
        if(const int W=WorkAt(At,.5);W>=0&&Fast>R.SafeMps)Break(W,Fast*R.RockCrushPerMps*Force*B.Size);
        if(Fast>R.SafeMps)Frighten(At,12);
    }
}
void FVale::Settle(FBody& B)
{
    const auto& R=FRules::Shared();
    const FVector2D At=XY(B.P);
    const bool Wet=Ground.Height(At.X,At.Y)<.3;
    const bool ByStore=FVector2D::Distance(At,Store())<9;
    switch(B.Kind){
    case EThing::Person:{
        const int I=SlotOf(B.Id);
        if(I<0)break;
        auto& P=People[I];
        P.P=B.P;P.V=FVector::ZeroVector;
        if(P.Pose==EPose::Flying){P.Pose=EPose::Walk;P.Seeks=true;P.Leg=0;}
        if(Wet){
            // They swim for the nearest shore.
            P.P=Ground.At(ShoreAt.X,ShoreAt.Y+3);
            break;
        }
        P.P=Ground.At(At.X,At.Y);
        break;
    }
    case EThing::Tree:
        // Set down on open ground it takes root there; by the store it is timber.
        if(ByStore||Wet||WorkAt(At)>=0){Do(EFolkGift::Put,B.Amount,int32(EHandPlace::Store),B.What);if(Wet)Say(TEXT("The tide brings the timber in"));break;}
        if(Do(EFolkGift::Put,B.Amount,int32(EHandPlace::Land),B.What)){
            const int Count=FMath::Max(1,FMath::RoundToInt(B.Amount/R.WoodPerTree));
            for(int K=0;K<Count;K++){
                const FVector2D P=At+FVector2D(FMath::Cos(K*2.4),FMath::Sin(K*2.4))*(2.1*FMath::Sqrt(double(K)));
                if(!Ground.Dry(P.X,P.Y)||WorkAt(P,1)>=0)continue;
                int Spot=-1;
                for(int I=0;I<Trees.Num();I++)if(!Trees[I].Stands&&Trees[I].Grown<=0&&(Spot<0||Trees[I].At.SizeSquared()>Trees[Spot].At.SizeSquared()))Spot=I;
                if(Spot<0)break;
                Trees[Spot].At=P;Trees[Spot].Look=B.Look;Trees[Spot].Size=B.Size;Trees[Spot].Stands=true;Trees[Spot].Grown=1;
            }
        }
        break;
    case EThing::Rock:
        if(ByStore||Wet){Do(EFolkGift::Put,B.Amount,int32(EHandPlace::Store),B.What);break;}
        if(Do(EFolkGift::Put,B.Amount,int32(EHandPlace::Land),B.What)){
            for(auto& K:Rocks)if(!K.Stands){K.At=At;K.Substance=B.What;K.Size=B.Size;K.Stands=true;K.Grown=1;break;}
        }
        break;
    case EThing::Pile:
        if(Do(EFolkGift::Put,B.Amount,int32(EHandPlace::Store),B.What)&&!ByStore&&!Wet){
            for(auto& P:Piles)if(P.What==B.What&&FVector2D::Distance(P.At,At)<3){P.Amount+=B.Amount;return;}
            Piles.Add({At,B.What,B.Amount});
        }
        break;
    default: break;
    }
    // Goods brought over from the other town and left with people who pray to someone else: seen, it is a kindness.
    if(Given>=1&&(B.Kind==EThing::Pile||B.Kind==EThing::Tree||B.Kind==EThing::Rock)){Given=0;if(!Ours())Witness(At,true);}
}
void FVale::MoveBodies(double Dt)
{
    const auto& R=FRules::Shared();
    for(int K=Bodies.Num()-1;K>=0;K--){
        FBody B=Bodies[K];
        B.Age+=float(Dt);
        const FVector Was=B.P;
        if(B.Kind!=EThing::Meteor)B.V.Z-=R.Gravity*Dt;
        B.P+=B.V*Dt;B.Spin+=float(Dt*FMath::Min(14.,B.V.Size()*.5));
        const double E=Ground.Extent-2;
        for(int A=0;A<2;A++)if(FMath::Abs(B.P[A])>E){B.P[A]=FMath::Clamp(B.P[A],-E,E);B.V[A]*=-.3;}
        // A dome turns away what comes in from outside.
        if(B.Kind==EThing::Rock||B.Kind==EThing::Orb||B.Kind==EThing::Meteor)for(const auto& D:Domes){
            const FVector C=Ground.At(D.At.X,D.At.Y);
            if(FVector::Distance(Was,C)>=D.Radius&&FVector::Distance(B.P,C)<D.Radius){
                const FVector N=(B.P-C).GetSafeNormal();
                Flash(EFlash::Spark,B.P,3,FLinearColor(.6f,.9f,1));
                if(B.Kind!=EThing::Rock){B.Kind=EThing::None;break;}
                B.V=(B.V-N*2*(B.V|N))*.7;B.P=C+N*(D.Radius+.3);Caught++;
            }
        }
        if(B.Kind==EThing::None){Bodies.RemoveAt(K);continue;}
        const double Floor=FMath::Max(-.4,Ground.Height(B.P.X,B.P.Y));
        const double Rest=B.Kind==EThing::Rock?B.Size*.45:B.Kind==EThing::Person?0:.2;
        bool Gone=false;
        if(B.P.Z<=Floor+Rest){
            const bool Sea=Floor<.1;
            const FVector N=Sea?FVector::UpVector:Ground.Normal(B.P.X,B.P.Y);
            const double Into=-(B.V|N),Fast=B.V.Size();
            B.P.Z=Floor+Rest;
            if(B.Kind==EThing::Orb){Cast(B.Id,FVector(B.P.X,B.P.Y,FMath::Max(0.,Floor)));Gone=true;}
            else if(B.Kind==EThing::Meteor){
                const auto& M=R.Miracles[B.Id];
                const FVector2D At=XY(B.P);
                Flash(EFlash::Crater,B.P,float(M.RadiusM),M.Colour);
                Flash(EFlash::Bolt,B.P,1,M.Colour);
                const int Act=Folk().Gift(TEXT("meteor-gift"));
                if(Act>=0)Map->Give(Village,Act);
                for(int I=0;I<People.Num();I++)if(People[I].Id&&People[I].Pose!=EPose::Held)if(const double D=FVector2D::Distance(XY(People[I].P),At);D<M.RadiusM*.7)Hurt(People[I].Id,M.Amount*(1-D/M.RadiusM));
                for(int I=0;I<V().Works.Num();I++)if(const double D=FVector2D::Distance({V().Works[I].X,V().Works[I].Y},At);D<M.RadiusM)Break(I,M.Amount*(1-D/M.RadiusM));
                Ignite(At,M.RadiusM*.7);Brush(At,M.RadiusM*.5,1,1);
                // Its metal lies where it struck.
                const int Metal=Matter::SubstanceIndex(&Matter::NickelIron);
                int Need=FMath::CeilToInt(V().Ground[Metal]/R.StonePerRock-.01);
                for(const auto& Q:Rocks)Need-=Q.Stands&&Q.Substance==Metal;
                for(auto& Q:Rocks)if(!Q.Stands&&Need>0){
                    const double A=Dice.FRand()*2*PI,D=M.RadiusM*Dice.FRandRange(.25f,.95f);
                    const FVector2D P=At+FVector2D(FMath::Cos(A),FMath::Sin(A))*D;
                    if(!Ground.Dry(P.X,P.Y)||WorkAt(P,1)>=0)continue;
                    Q.At=P;Q.Substance=uint8(Metal);Q.Size=Dice.FRandRange(.6f,1.3f);Q.Stands=true;Q.Grown=.2f;Need--;
                }
                Gone=true;
            }else{
                if(Sea&&B.Bounces==0)Flash(EFlash::Splash,FVector(B.P.X,B.P.Y,.2),2);
                if(!Sea&&Into>5)Flash(EFlash::Puff,B.P,float(FMath::Min(3.,Into*.12)),FLinearColor(.72f,.62f,.45f));
                if(B.Bounces==0||Into>8)Impact(B,Fast);
                if(B.Kind==EThing::Person&&B.Bounces==0){
                    const FVector2D At=XY(B.P);
                    if(Fast<=R.SafeMps&&!Sea){
                        // Set down, not thrown: the place says what they are called to.
                        ENear Near=ENear::None;
                        const uint8 Call=CallAt(At,B.Id,Near);
                        const int I=SlotOf(B.Id);
                        if(I>=0&&Near!=ENear::None&&V().Folk[I].Calling!=Call&&Do(EFolkGift::Call,1,B.Id,Call)){
                            const auto& D=Folk().Works.Disciplines;
                            Flash(EFlash::Called,B.P+FVector(0,0,1),1.5f,Call?D[Call-1].Colour:FLinearColor(1,.95f,.8f));
                            Say(FolkName(Folk(),V(),B.Id,false)+(Call?TEXT(": ")+D[Call-1].Label:FString(TEXT(": free again"))));
                            People[I].Glow=2;
                        }
                    }else if(Fast>R.SafeMps){
                        const double Share=FMath::Clamp((Fast-R.SafeMps)/(R.DeadlyMps-R.SafeMps),0.,1.)*(Sea?.35:1.);
                        Hurt(B.Id,FMath::Max(4.,100*Share*Share+20*Share));
                        Witness(At,false);
                    }
                }
                B.Bounces++;
                const double Spring=B.Kind==EThing::Rock?.42:B.Kind==EThing::Person?.38:.12;
                const FVector Along=B.V+N*Into;
                B.V=Along*(B.Kind==EThing::Rock?.88:.55)+N*FMath::Max(0.,Into)*Spring;
                if(Sea){B.V*=.2;Gone=true;}
                if(B.V.Size()<1.6||B.Bounces>14||B.Age>14||(B.Kind==EThing::Pile))Gone=true;
                if(Gone)Settle(B);
            }
        }
        if(!Gone&&B.Kind==EThing::Person)if(const int I=SlotOf(B.Id);I>=0){People[I].P=B.P;People[I].V=B.V;}else if(I<0)Gone=true;
        if(Gone)Bodies.RemoveAt(K);else Bodies[K]=B;
    }
    if(Hand.Holds==EThing::Person)if(const int I=SlotOf(Hand.Id);I>=0){People[I].Pose=EPose::Held;People[I].P=Hand.P-FVector(0,0,1.1);}else Hand.Holds=EThing::None;
}
// ---- Fire: it eats what it stands on and leaps to what is near; rain and domes stop it. ----
void FVale::Ignite(FVector2D At,double Radius)
{
    const auto& R=FRules::Shared();
    auto Lit=[&](EThing Kind,int Index){for(const auto& F:Fires)if(F.Kind==Kind&&F.Index==Index)return true;return false;};
    if(Shielded(At))return;
    for(int I=0;I<Trees.Num()&&Fires.Num()<R.MostFires;I++)if(Trees[I].Stands&&FVector2D::Distance(Trees[I].At,At)<Radius&&!Lit(EThing::Tree,I))
        Fires.Add({EThing::Tree,I,Ground.At(Trees[I].At.X,Trees[I].At.Y),0,Dice.FRand(),Blame});
    if(const int W=WorkAt(At,Radius*.4);W>=0&&V().Works[W].Wood>0&&!Lit(EThing::None,W))Fires.Add({EThing::None,W,Ground.At(V().Works[W].X,V().Works[W].Y,2),0,0,Blame});
    if(Radius>2&&Fires.Num()<R.MostFires)Fires.Add({EThing::Orb,-1,Ground.At(At.X,At.Y),0,0,Blame}); // a patch of grass
}
void FVale::Burn(double Dt)
{
    const auto& R=FRules::Shared();
    for(int I=Fires.Num()-1;I>=0;I--){
        FFire F=Fires[I];
        const TGuardValue<int32> Whose(Blame,F.God);
        F.Age+=float(Dt);F.Next-=float(Dt);
        const FVector2D At=XY(F.P);
        bool Out=Shielded(At);
        for(const auto& C:Rains)Out|=FVector2D::Distance(C.At,At)<R.Miracles[FMath::Max(0,R.Miracle(TEXT("rain")))].RadiusM;
        if(Out&&F.God!=Us){const TGuardValue<int32> Ours_(Blame,Us);Rescue(F);}
        const double Last=F.Kind==EThing::Orb?R.BurnSeconds*.45:R.BurnSeconds;
        if(!Out&&F.Next<=0){
            F.Next=1;
            Brush(At,2.6,1,.22);
            for(auto& P:People)if(P.Id&&P.Pose!=EPose::Held&&P.Pose!=EPose::Flying&&P.Pose!=EPose::Down&&FVector2D::Distance(XY(P.P),At)<1.9)Hurt(P.Id,R.FireHarm);
            if(F.Kind!=EThing::Orb&&Dice.FRand()<R.SpreadPerSecond*3){
                const double A=Dice.FRand()*2*PI;
                Ignite(At+FVector2D(FMath::Cos(A),FMath::Sin(A))*R.SpreadM*.7,1.9);
            }
        }
        if(!Out&&F.Age>=Last){
            if(F.Kind==EThing::Tree&&Trees[F.Index].Stands){
                const double N=FMath::Min<double>(R.WoodPerTree,V().Ground[Wood()]);
                if(N>0)Do(EFolkGift::Burn,N,int32(EHandPlace::Land),uint8(Wood()));
                Trees[F.Index].Stands=false;
            }else if(F.Kind==EThing::None)Break(F.Index,R.HouseBurn);
            Out=true;
        }
        if(F.Kind==EThing::Tree&&!Trees[F.Index].Stands)Out=true;
        if(Out)Fires.RemoveAt(I);else Fires[I]=F;
    }
    // Rain greens the ground and washes the scorch away.
    for(const auto& C:Rains){Brush(C.At,14,2,Dt*.5);Brush(C.At,14,1,-Dt*.35);}
}
}
