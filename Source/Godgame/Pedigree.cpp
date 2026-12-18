#include "Genesis.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"

namespace Botany
{
// Choose one unbroken path to the founder. Both parents remain on record.
int FForest::Ancestor(int Steps) const
{
    int Id=Now.Herd.Focus;
    while(Id>=0&&Steps>0){
        --Steps;
        const auto& Elk=Ledger[Id];
        if(Elk.ParentA<0)break;
        Id=Ledger[Elk.ParentA].Family?Elk.ParentA:Elk.ParentB;
    }
    return Id;
}

void FForest::FoundHerd()
{
    auto& H=Now.Herd;
    H.Count=Corridor.Members;
    H.Focus=H.Founder=FMath::Min(H.Count-1,Biosphere::RangeRules.Columns/2);
    FRandomStream Dice(Corridor.Key);
    for(int I=0;I<H.Count;I++){
        auto& Elk=Ledger.AddDefaulted_GetRef();
        Elk.Body=Rivals.Grazers.Start;
        Elk.Thrift=Dice.FRandRange(Kin.InitialLow,Kin.InitialHigh);
        Elk.Family=I==H.Focus;
        H.Mean+=Elk.Thrift/H.Count;
    }
    H.OriginalMean=H.Mean;
    ThriftHistory.Add(H.Mean);
}

void FForest::Breed(FStand& Next)
{
    const auto& Old=Now.Herd;
    auto& H=Next.Herd;
    H.Generation++;
    H.First=Old.End();H.Count=0;H.Mean=0;H.Focus=-1;
    const auto& W=Next.Wildlife;
    const bool Crossing=W.Herd>0&&W.Herd<Trail.MarchSteps;
    const int Side=W.Herd==Trail.MarchSteps?1:0;
    auto& Basin=Next.Reservoir;
    // No access to the destination from the trail. Range reserves represent
    // regional refuges between sites, never a source of reservoir water.
    float Demand=0;
    for(int I=Old.First;I<Old.End();I++)Demand+=Ledger[I].Demand();
    float Pressure=1.f;
    if(Crossing){
        H.Drink=H.Food=0;
        H.Reserve=FMath::Max(0.f,H.Reserve-Kin.RefugeLoss*Kin.TransitCost);
    }else{
        auto& Cell=Next.Cells[Pools[Side].Site];
        const float Cover=Cell.Cover();
        const float Need=Old.Count*Kin.BrowseCover;
        const float Grazed=FMath::Min(Need,Cover);
        H.Food=Grazed/Need;
        if(Cover>0)for(auto& Leaf:Cell.Leaf)Leaf*=1.f-Grazed/Cover;
        // A decade includes decomposition. Return grazed biomass to the
        // same litter pool used by forest succession.
        Cell.Detritus+=Grazed;
        const double Wanted=Kin.DrinkM3*Demand;
        const double Taken=FMath::Min(Basin.Water[Side],Wanted);
        Basin.Water[Side]-=Taken;Basin.DrunkM3+=Taken;
        H.Drink=float(Taken/Wanted);
        const float Fed=H.Drink*H.Food;
        H.Reserve=FMath::Clamp(H.Reserve+Kin.Recovery*Fed-Kin.RefugeLoss*(1.f-Fed),0.f,1.f);
        const float Supply=FMath::Min(1.f,float(Basin.Water[Side]/Lakes.CapacityM3())/Kin.AccessibleShare);
        Pressure=1.f-Supply*Fed;
    }
    if(H.Reserve<=0)return;
    Recruit(H,Old,Pressure,W.Pack==W.Herd,nullptr);
}

void FForest::Recruit(FCohort& H,const FCohort& Old,float Pressure,bool Wolves,const FNiche* Range,TConstArrayView<float> Success,int PairBirths)
{
    // Evaluate all parents before drawing offspring. No newborn can breed
    // in the same turn. A dry crossing favours thrift, lush banks favour mass.
    FRandomStream Dice(Corridor.Key^(uint32(H.Generation)*0x9E3779B9u));
    TArray<float,TInlineAllocator<32>> Weights;
    // Keep the body mutation stream independent of water inheritance.
    FRandomStream Morph(Corridor.Key^(uint32(H.Generation)*0xB5297A4Du));
    check(Success.IsEmpty()||Success.Num()==Old.Count);
    float Total=0;
    for(int I=Old.First;I<Old.End();I++){
        const float Trait=Ledger[I].Thrift;
        const auto& Form=Ledger[I].Body;
        const float Risk=Range?Evolution.Strike*Range->Packs*(1.f-Range->Protection(Form))*(1.f-Range->GroupCover):
            Kin.Predation+Kin.Vulnerable*Pressure*(1.f-Trait);
        const bool Caught=Dice.FRand()<Risk&&Wolves;
        H.Predated+=int(Caught);
        const float Weight=Caught?0.f:FMath::Exp(ThriftScore(Trait,Pressure)
            +(Range?Range->Fitness(Form):0.f));
        const float Merit=Success.IsEmpty()?Weight:Weight*Success[I-Old.First];
        Weights.Add(Merit);
        Total+=Merit;
    }
    auto Parent=[&](int Except){
        const float Sum=Total-(Except<0?0.f:Weights[Except-Old.First]);
        float Draw=Dice.FRand()*Sum;
        int Last=-1;
        for(int I=Old.First;I<Old.End();I++){
            if(I==Except||Weights[I-Old.First]<=0)continue;
            Last=I;
            Draw-=Weights[I-Old.First];
            if(Draw<=0)break;
        }
        return Last;
    };
    // In a live contest, survivors constrain how many places can be filled.
    const int Limit=Range&&Range->Lineage?FMath::FloorToInt((Old.Count-H.Predated+Old.Predated)*Rivals.Refill):Corridor.Members;
    const int Places=FMath::Min(Limit,FMath::CeilToInt(
        Corridor.Members*FMath::Min(1.f,H.Reserve/Kin.Recruitment)));
    int Priority=0;
    for(int K=0;K<Places;K++){
        // Known pair occupies the first two parent slots. The rest of the range
        // recruits independently of this litter, using the same inheritance path.
        const bool Paired=K<PairBirths&&Old.Count>=2;
        const int A=Paired?Old.First:Parent(-1),B=Paired?Old.First+1:Parent(A);
        if(A<0||B<0)break;
        FPedigree Young;
        Young.ParentA=A;Young.ParentB=B;
        Young.InheritThrift(Ledger[A].Thrift,Ledger[B].Thrift,Dice);
        Young.Family=Ledger[A].Family||Ledger[B].Family;
        const float Spread=Success.IsEmpty()?Evolution.Mutation:Evolution.FamilyVariation;
        auto Inherit=[&](float X,float Y){
            return FMath::Clamp((X+Y)*.5f+float(Morph.FRandRange(-Spread,Spread)),0.f,1.f);
        };
        const auto& X=Ledger[A].Body;
        const auto& Y=Ledger[B].Body;
        Young.Body={Inherit(X.Leg,Y.Leg),Inherit(X.Coat,Y.Coat),Inherit(X.Crown,Y.Crown),
            Inherit(X.Jaw,Y.Jaw),Inherit(X.Fin,Y.Fin)};
        const int Id=Ledger.Add(Young);
        H.Mean+=Young.Thrift;
        H.Count++;
        const int Rank=A==Old.Focus||B==Old.Focus?2:int(Young.Family);
        if(Rank>Priority){Priority=Rank;H.Focus=Id;}
    }
    if(H.Count)H.Mean/=H.Count;
    // Place the highlighted descendant in the middle of its new cohort.
    // This changes neither parent selection nor the number of offspring.
    if(H.Focus>=0){
        const int Centre=H.First+FMath::Min(H.Count-1,Biosphere::RangeRules.Columns/2);
        Ledger.Swap(H.Focus,Centre);
        H.Focus=Centre;
    }
}
}

void AGenesis::LakeAction(FKey Key)
{
    if(!Forest||Forest->Corridor.Members<=0)return;
    if(Key==EKeys::C)WatchTrail=!WatchTrail;
    if(Key==EKeys::B){
        AncestorSteps=0;BookOpen=!BookOpen;
        if(!BookOpen)FastYears=false;
    }
    if(!BookOpen)return;
    if(Key==EKeys::T)FastYears=!FastYears;
    if((Key==EKeys::Left||Key==EKeys::Right)&&Forest->Now.Herd.Focus>=0){
        GardenPaused=true;
        AncestorSteps=FMath::Clamp(AncestorSteps+(Key==EKeys::Left?1:-1),0,Forest->Now.Herd.Generation);
    }
    if(Key==EKeys::R){
        Forest->Remember();
        auto& H=Forest->Now.Herd;
        H.Monsoon=!H.Monsoon;
    }
}

void AGenesis::DrawPedigree(Illumination::FSheet& UI)
{
    using namespace Illumination;
    using namespace Botany;
    const auto& G=*Forest;
    const auto& H=G.Now.Herd;
    const auto& Founder=G.Ledger[H.Founder];
    const int Selected=G.Ancestor(AncestorSteps);
    const bool Living=Selected>=0;
    const float L=UI.W*.5f-382,Y=UI.H-232;
    UI.Card(L,Y,764,134,Gold);
    UI.Icon(EGlyph::Leaf,L+27,Y+24,20,Gold);
    UI.Text(FString::Printf(TEXT("%s    /    GEN %d"),AncestorSteps?TEXT("ANCESTOR"):TEXT("BOOK OF LIFE"),H.Generation-AncestorSteps),L+49,Y+24,Theme.Caption,Gold);
    UI.Text(Living?FString::Printf(TEXT("Elk  #%d"),Selected+1):FString(TEXT("Line ended")),
        L+18,Y+59,Theme.Head);
    if(Living){
        const auto& Heir=G.Ledger[Selected];
        FString Parents=Heir.ParentA>=0?FString::Printf(TEXT("Parents  #%d  +  #%d"),Heir.ParentA+1,Heir.ParentB+1):TEXT("Founding generation");
        UI.Text(Parents,L+19,Y+92,Theme.Small,Ivory,0,210);
        UI.Text(TEXT("Water thrift"),L+256,Y+25,Theme.Small,Slate);
        UI.Text(FString::Printf(TEXT("%.0f%%"),100.f*Heir.Thrift),L+421,Y+25,Theme.Body,Aqua,1);
        UI.Bar(L+257,Y+46,164,Heir.Thrift,Aqua);
        UI.Text(FString::Printf(TEXT("Size    %.0f%% of founder"),100.f*Heir.Scale()/Founder.Scale()),L+256,Y+75,Theme.Small,Ivory,0,179);
    }else{
        UI.Text(H.Count?TEXT("No living descendants"):TEXT("No surviving elk"),L+19,Y+94,Theme.Small,Rose);
        UI.Text(TEXT("Water consumed"),L+256,Y+25,Theme.Small,Slate);
        UI.Text(FString::Printf(TEXT("%.0f m³"),G.Now.Reservoir.DrunkM3),L+256,Y+52,Theme.Body,Aqua);
        UI.Text(FString::Printf(TEXT("%d lost to wolves"),H.Predated),L+256,Y+78,Theme.Small,Ivory,0,176);
    }
    UI.Text(FString::Printf(TEXT("Founder  #%d    /    %.0f%% thrift"),H.Founder+1,100.f*Founder.Thrift),
        L+19,Y+115,Theme.Caption,Slate,0,212);
    UI.Text(H.Monsoon?(H.Wet()?TEXT("Rain cycle   /   wet"):TEXT("Rain cycle   /   dry")):TEXT("Local weather"),
        L+256,Y+107,Theme.Small,H.Wet()?Aqua:Gold);
    UI.Line(L+238,Y+16,L+238,Y+118,Slate.CopyWithNewOpacity(.25f));
    UI.Line(L+446,Y+16,L+446,Y+118,Slate.CopyWithNewOpacity(.25f));
    UI.Text(TEXT("Herd thrift"),L+465,Y+25,Theme.Body,Ivory);
    UI.Text(FString::Printf(TEXT("%.0f%%  to  %.0f%%"),100.f*H.OriginalMean,100.f*H.Mean),L+744,Y+25,Theme.Body,Aqua,1);
    const float X=L+466,Width=276;
    auto Level=[&](float Value){return Y+94-Value*54;};
    UI.Line(X,Level(H.OriginalMean),X+Width,Level(H.OriginalMean),Slate.CopyWithNewOpacity(.55f));
    const int Last=G.ThriftHistory.Num()-1;
    const int Segments=FMath::Min(Last,int(Width));
    for(int I=1;I<=Segments;I++){
        const int A=int64(I-1)*Last/Segments,B=int64(I)*Last/Segments;
        UI.Line(X+Width*(I-1)/Segments,Level(G.ThriftHistory[A]),
            X+Width*I/Segments,Level(G.ThriftHistory[B]),Aqua,2);
    }
    if(AncestorSteps&&Last>0){
        const float Cursor=X+Width*(Last-AncestorSteps)/Last;
        UI.Line(Cursor,Y+40,Cursor,Y+94,Gold,2);
    }
    UI.Text(FString::Printf(TEXT("Refuge reserves   %.0f%%"),100.f*H.Reserve),X,Y+112,Theme.Small,Slate);
    UI.Text(GardenPaused?TEXT("Paused"):FastYears?TEXT("Fast"):TEXT("Live"),L+744,Y+112,Theme.Small,Gold,1);
    if(!AncestorSteps&&Living&&!KinMarker.IsZero()&&Crossing==0.){
        const auto Local=Camera->GetActorQuat().UnrotateVector(KinMarker-EyeMetres);
        const double F=.5*UI.W/FMath::Tan(FMath::DegreesToRadians(Camera->GetCameraComponent()->FieldOfView*.5));
        if(Local.X>0){
            float A=UI.W*.5+F*Local.Y/Local.X,B=UI.H*.5-F*Local.Z/Local.X;
            if(A>28&&A<UI.W-28&&B>180&&B<Y){
                UI.Plate(A-14,B-28,28,28,14,Ink,Ink);
                UI.Icon(EGlyph::Spark,A,B-14,19,Gold);
                UI.Line(A-5,B,A,B+6,Gold,3);UI.Line(A,B+6,A+5,B,Gold,3);
            }
        }
    }
    UI.Dock({{TEXT("W"),Living&&H.Count>=2?TEXT("Arms race"):TEXT("No pair")},{TEXT("E"),TEXT("Elk only")},{TEXT("B"),TEXT("Close")},{TEXT("Left"),TEXT("Parent")},{TEXT("Right"),TEXT("Child")},{TEXT("C"),WatchTrail?TEXT("Wide"):TEXT("Follow")},
        {TEXT("Space"),TEXT("Cross")},{TEXT("R"),H.Monsoon?TEXT("End rain cycle"):TEXT("Rain cycle")},
        {TEXT("T"),FastYears?TEXT("Slow"):TEXT("Fast years")},{TEXT("P"),GardenPaused?TEXT("Play"):TEXT("Pause")},
        {TEXT("J"),ReverseGarden?TEXT("Forward"):TEXT("Rewind")},{TEXT("F"),TEXT("Garden")}});
}
