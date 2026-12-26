#include "FolkGods.h"
#include "Folk.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

// Two villages on one land, and the gods their people make up their minds about (docs/GODS_HAND.md, The other village).
// A person's opinion of a god is their own: regard from what it did to them, awe from what they still feel, and what others
// told them. Nobody is moved: they weigh packing up as they weigh any day's work, and a whole household has to agree. What
// crosses from one village to the other does so in the ordered part of the day, one village after another.
namespace Biosphere
{
bool FFolkGods::Parse(const FString& Text,const FFolkRules& R,FString& Error)
{
    *this=FFolkGods();
    auto Fail=[&](const FString& Row,const TCHAR* Field,const FString& Why){Error=FString::Printf(TEXT("folk-gods.json: %s: %s: %s"),*Row,Field,*Why);return false;};
    auto Num=[&](const FJsonObject& O,const FString& Row,const TCHAR* Field,double Low,double High,double& Out){
        if(!O.TryGetNumberField(Field,Out)||!FMath::IsFinite(Out)||Out<Low||Out>High)return Fail(Row,Field,FString::Printf(TEXT("needs a number from %g to %g"),Low,High));
        Ids+=FString::Printf(TEXT("%s.%s:%g|"),*Row,Field,Out);
        return true;
    };
    auto Whole=[&](const FJsonObject& O,const FString& Row,const TCHAR* Field,double Low,double High,int& Out){
        double V=0;
        if(!Num(O,Row,Field,Low,High,V))return false;
        if(V!=FMath::RoundToDouble(V))return Fail(Row,Field,TEXT("needs a whole number"));
        Out=int(V);
        return true;
    };
    TSharedPtr<FJsonObject> Root;
    if(!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Root)||!Root)return Fail(TEXT("file"),TEXT("file"),TEXT("not JSON"));
    const TArray<TSharedPtr<FJsonValue>>* List=nullptr;
    if(!Root->TryGetArrayField(TEXT("gods"),List)||List->IsEmpty()||List->Num()>16)return Fail(TEXT("file"),TEXT("gods"),TEXT("needs 1 to 16 rows"));
    for(const auto& Value:*List){
        const auto Row=Value->AsObject();
        FGodRow G;
        int Id=0;
        if(!Row||!Whole(*Row,TEXT("god"),TEXT("id"),1,255,Id))return Row?false:Fail(TEXT("god"),TEXT("id"),TEXT("missing"));
        G.Id=Id;
        const FString Name=FString::Printf(TEXT("god %d"),Id);
        if(Find(Id))return Fail(Name,TEXT("id"),TEXT("duplicate"));
        if(!Row->TryGetStringField(TEXT("label"),G.Label)||G.Label.IsEmpty())return Fail(Name,TEXT("label"),TEXT("missing"));
        Row->TryGetBoolField(TEXT("hand"),G.Hand);
        const TArray<TSharedPtr<FJsonValue>>* Rgb=nullptr;
        if(Row->TryGetArrayField(TEXT("colour"),Rgb)&&Rgb->Num()==3)G.Colour=FLinearColor((*Rgb)[0]->AsNumber(),(*Rgb)[1]->AsNumber(),(*Rgb)[2]->AsNumber());
        const TSharedPtr<FJsonObject>* Soul=nullptr;
        if(Row->TryGetObjectField(TEXT("soul"),Soul)==G.Hand)return Fail(Name,TEXT("soul"),TEXT("a god has a player's hand or a soul of its own"));
        if(Soul)for(const auto& E:(*Soul)->Values){
            const FString Axis(E.Key);
            const int A=FFolkTies::AxisOf(Axis);
            double Q=0;
            if(A<0||!E.Value->TryGetNumber(Q)||FMath::Abs(Q)>1000)return Fail(Name,TEXT("soul"),TEXT("needs axes from -1000 to 1000: ")+Axis);
            G.Soul.Q[A]=int16(Q);
            Ids+=FString::Printf(TEXT("%s:%g|"),*Axis,Q);
        }
        Rows.Add(MoveTemp(G));
    }
    auto Block=[&](const TCHAR* Name)->const FJsonObject*{
        const TSharedPtr<FJsonObject>* O=nullptr;
        if(Root->TryGetObjectField(Name,O))return O->Get();
        Fail(TEXT("file"),Name,TEXT("missing"));
        return nullptr;
    };
    const FJsonObject *Land=Block(TEXT("land")),*Fear=Land?Block(TEXT("awe")):nullptr,*Moving=Fear?Block(TEXT("moving")):nullptr,
        *Telling=Moving?Block(TEXT("telling")):nullptr,*Turning=Telling?Block(TEXT("turning")):nullptr,*Reigns=Turning&&Root->HasField(TEXT("reign"))?Block(TEXT("reign")):nullptr;
    if(!Turning||(!Reigns&&Root->HasField(TEXT("reign"))))return false;
    FString Name;
    if(!Whole(*Land,TEXT("land"),TEXT("perLand"),1,2,PerLand)||!Num(*Land,TEXT("land"),TEXT("apartM"),60,1000,ApartM)||!Num(*Land,TEXT("land"),TEXT("apartNorthM"),-1000,1000,ApartNorthM))return false;
    if(PerLand>Rows.Num())return Fail(TEXT("land"),TEXT("perLand"),TEXT("needs a god for each village"));
    if(!Num(*Fear,TEXT("awe"),TEXT("weight"),0,1000,AweWeight)||!Num(*Fear,TEXT("awe"),TEXT("scale"),-1,1,AweScale))return false;
    if(!Fear->TryGetStringField(TEXT("axis"),Name)||(AweAxis=FFolkTies::AxisOf(Name))<0)return Fail(TEXT("awe"),TEXT("axis"),TEXT("unknown axis ")+Name);
    Ids+=Name+TEXT("|");
    if(!Whole(*Moving,TEXT("moving"),TEXT("from"),1,1000,MoveFrom)||!Whole(*Moving,TEXT("moving"),TEXT("reviewDays"),1,1000,ReviewDays)||!Num(*Moving,TEXT("moving"),TEXT("foodDays"),1,1000,FoodDays)||!Num(*Moving,TEXT("moving"),TEXT("food"),0,1000,Food)||
       !Num(*Moving,TEXT("moving"),TEXT("beds"),0,1000,Beds)||!Num(*Moving,TEXT("moving"),TEXT("beauty"),0,1000,Beauty)||!Num(*Moving,TEXT("moving"),TEXT("beautyFull"),.1,1e4,BeautyFull)||
       !Num(*Moving,TEXT("moving"),TEXT("follow"),0,2,Follow))return false;
    if(!Num(*Telling,TEXT("telling"),TEXT("share"),0,1,TellShare)||!Num(*Telling,TEXT("telling"),TEXT("stranger"),0,1,Stranger)||!Whole(*Telling,TEXT("telling"),TEXT("least"),1,1000,TellLeast))return false;
    // told and reign may be left out: a rule set without stories, or whose gods never act for themselves. Named, they must be right.
    if(Telling->HasField(TEXT("told"))&&(!Telling->TryGetStringField(TEXT("told"),Name)||(Told=R.Mind.Memories.IndexOfByPredicate([&](const FMemoryRow& X){return X.Id==Name;}))<0))
        return Fail(TEXT("telling"),TEXT("told"),TEXT("unknown memory row ")+Name);
    if(!Num(*Turning,TEXT("turning"),TEXT("share"),.01,1,TurnShare)||!Whole(*Turning,TEXT("turning"),TEXT("lean"),0,2000,TurnLean)||!Whole(*Turning,TEXT("turning"),TEXT("days"),1,1000,TurnDays))return false;
    if(!Reigns)return true;
    if(!Whole(*Reigns,TEXT("reign"),TEXT("days"),1,1000,ReignDays)||!Num(*Reigns,TEXT("reign"),TEXT("scarceDays"),.1,1000,ScarceDays))return false;
    auto Act=[&](const FJsonObject& O,const TCHAR* Field){return O.TryGetStringField(Field,Name)?R.Gift(*Name):int(INDEX_NONE);};
    if(!Reigns->TryGetStringField(TEXT("situation"),Name)||(Situation=R.Policy.Situation(Name))<0)return Fail(TEXT("reign"),TEXT("situation"),TEXT("unknown situation ")+Name);
    if((Spend=Act(*Reigns,TEXT("spend")))<0||R.Acts[Spend].Effect!=EFolkGift::Spend)return Fail(TEXT("reign"),TEXT("spend"),TEXT("needs an act that spends prayer: ")+Name);
    const TSharedPtr<FJsonObject>* Ring=nullptr;
    if(!Reigns->TryGetObjectField(TEXT("ring"),Ring))return Fail(TEXT("reign"),TEXT("ring"),TEXT("missing"));
    if(!Num(**Ring,TEXT("ring"),TEXT("fromM"),0,500,RingFrom)||!Num(**Ring,TEXT("ring"),TEXT("toM"),RingFrom,500,RingTo)||!Whole(**Ring,TEXT("ring"),TEXT("tries"),1,1000,RingTries)||
       !Num(**Ring,TEXT("ring"),TEXT("fromDeg"),-360,360,ArcFrom)||!Num(**Ring,TEXT("ring"),TEXT("toDeg"),ArcFrom,ArcFrom+360,ArcTo))return false;
    if(!Reigns->TryGetArrayField(TEXT("deeds"),List)||List->Num()>32)return Fail(TEXT("reign"),TEXT("deeds"),TEXT("needs 0 to 32 rows"));
    static const TCHAR* Reads[]={TEXT("hunger"),TEXT("wounds"),TEXT("drought"),TEXT("beds"),TEXT("altars"),TEXT("hunger-next"),TEXT("slipping")};
    static_assert(UE_ARRAY_COUNT(Reads)==int(EReign::Count));
    for(const auto& Value:*List){
        const auto Row=Value->AsObject();
        FReignRow D;
        FString Option;
        if(!Row||!Row->TryGetStringField(TEXT("option"),Option)||(D.Option=R.Policy.Find(Option))<0)return Fail(TEXT("reign"),TEXT("option"),TEXT("unknown option ")+Option);
        if(!R.Policy.Situations[Situation].Options.ContainsByPredicate([&](const FSoulChoice& C){return C.Option==D.Option;}))return Fail(Option,TEXT("option"),TEXT("is not weighed in the reign situation"));
        if((D.Act=Act(*Row,TEXT("act")))<0)return Fail(Option,TEXT("act"),TEXT("unknown act ")+Name);
        const auto& A=R.Acts[D.Act];
        if(Row->TryGetStringField(TEXT("work"),Name)&&(D.Work=R.Works.Row(*Name))<0)return Fail(Option,TEXT("work"),TEXT("unknown work ")+Name);
        if((A.Effect==EFolkGift::Place)!=(D.Work>=0))return Fail(Option,TEXT("work"),TEXT("an act that lays something out names what, and only it does"));
        if(!Row->TryGetStringField(TEXT("at"),Name)||(Name!=TEXT("own")&&Name!=TEXT("next")))return Fail(Option,TEXT("at"),TEXT("needs own or next"));
        D.Next=Name==TEXT("next");
        int K=-1;
        if(Row->TryGetStringField(TEXT("reads"),Name))for(int I=0;I<UE_ARRAY_COUNT(Reads);I++)if(Name==Reads[I])K=I;
        if(K<0)return Fail(Option,TEXT("reads"),TEXT("unknown need ")+Name);
        D.Reads=EReign(K);
        if(!Num(*Row,Option,TEXT("cost"),0,1e6,D.Cost))return false;
        D.Amount=A.Amount;
        if(Row->HasField(TEXT("amount"))&&!Num(*Row,Option,TEXT("amount"),1.e-3,1e6,D.Amount))return false;
        Ids+=FString::Printf(TEXT("%s:%d:%d:%d:%d|"),*Option,D.Act,D.Work,D.Next,K);
        Deeds.Add(D);
    }
    return true;
}
const FFolkDeath* FSettlement::Known(int32 Id) const
{
    if(const auto* D=Buried(Id))return D;
    const int I=Algo::LowerBoundBy(Abroad,Id,&FFolkDeath::Id);
    return Abroad.IsValidIndex(I)&&Abroad[I].Id==Id?&Abroad[I]:nullptr;
}
int FFolkMap::Awe(const FSettlement& V,const FFolk& F,int32 God) const
{
    if(!(F.Flags&FFolk::MemoryFlag)||Day>=F.FeltUntil)return 0;
    const auto& R=Catalogue();
    const double K=MemoryFactor(F);
    double Sum=0;
    for(const auto& M:V.MemoriesOf(F.Life.Id)){
        const auto& Row=R.Mind.Memories[M.Row];
        if(!Row.Awe||M.About!=God)continue;
        const int L=LastsAt(K,Row.Lasts),Age=Day-Lived(M);
        if(Age<L)Sum+=Row.Awe*double(L-Age)/L;
    }
    if(Sum<=0)return 0;
    const auto& G=R.Gods;
    return FMath::RoundToInt(FMath::Min(1000.,Sum*G.AweWeight*FMath::Max(0.,1.+G.AweScale*F.Soul.Q[G.AweAxis]/1000.)));
}
int FFolkMap::Lean(const FSettlement& V,const FFolk& F,int32 God) const{return StoredToward(V,F,TieTarget(ETieTarget::God,God))+Awe(V,F,God);}
int FFolkMap::Pull(const FSettlement& V,const FFolk& F) const
{
    const auto& G=Catalogue().Gods;
    const auto &Here_=V.Look,&There=V.Beyond;
    if(!There.Living)return 0;
    auto Part=[](double Worth,double Gap){return Worth*FMath::Clamp(Gap,-1.,1.);};
    double P=Part(G.Food,(There.FoodDays-Here_.FoodDays)/G.FoodDays)+Part(G.Beds,There.Cover-F.Cover/255.)+Part(G.Beauty,(There.Beauty-Here_.Beauty)/G.BeautyFull);
    // One who believes alone looks next door; one among many who feel the same stays, and the village turns with them.
    if(There.God!=Here_.God)P+=(Lean(V,F,There.God)-Lean(V,F,Here_.God))*(1.-V.Swayed);
    return FMath::RoundToInt(P);
}
void FFolkMap::Survey()
{
    for(auto& V:Villages)if(V.Neighbour>=0){
        auto& L=V.Look;
        L={V.God,V.Living,0,0,V.Beauty,V.Hungry};
        if(!V.Living)continue;
        // Pantries as last counted; a store a god filled since is seen at once.
        L.FoodDays=FMath::Max(V.Stored,float(V.Granary))/(V.Living*FolkLaw.RationUnits);
        L.Cover=FMath::Min(1.,V.Beds/V.Living);
    }
    for(auto& V:Villages)if(Villages.IsValidIndex(V.Neighbour))V.Beyond=Villages[V.Neighbour].Look;
}
const FFolkMemory* FFolkMap::StoryOf(const FSettlement& V,const FFolk& F,int32 God) const
{
    if(!(F.Flags&FFolk::MemoryFlag)||Day>=F.FeltUntil)return nullptr;
    const auto& Rows=Catalogue().Mind.Memories;
    const FFolkMemory* Best=nullptr;
    double Most=0;
    const double K=MemoryFactor(F);
    for(const auto& M:V.MemoriesOf(F.Life.Id)){
        const auto& Row=Rows[M.Row];
        if(Row.Story<0||(God&&M.About!=God))continue;
        const int L=LastsAt(K,Row.Lasts),Age=Day-Lived(M);
        if(Age>=L)continue;
        const double S=(FMath::Abs(M.Feeling)+Row.Awe)*double(L-Age)/L;
        if(S>Most){Most=S;Best=&M;}
    }
    return Most>=Catalogue().Gods.TellLeast?Best:nullptr;
}
void FFolkMap::Tell(FSettlement& V,int Teller,int Hearer)
{
    // Opinions move by telling: the hearer goes part of the way to the teller's regard, further the more they trust them
    // (DeGroot 1974; the bound on trust after Deffuant et al. 2000).
    const auto* Found=StoryOf(V,V.Folk[Teller]);
    if(!Found)return;
    const auto& G=Catalogue().Gods;
    const FFolkMemory Story=*Found; // the list moves as memories form
    const int32 God=TieTarget(ETieTarget::God,Story.About);
    const auto& H=V.Folk[Hearer];
    const double Trust=FMath::Clamp(G.Stranger+(1.-G.Stranger)*Regard(V,H,V.Folk[Teller].Life.Id,Teller)/double(Catalogue().Ties.Max),0.,1.);
    if(Trust<=0)return; // nobody listens to one they resent
    const int Gap=StoredToward(V,V.Folk[Teller],God)-StoredToward(V,H,God);
    Tie(V,Hearer,God,G.TellShare*Trust*Gap);
    Happen(V,ETieEvent::Told,Teller,Hearer,Story.About,0,-1,Catalogue().Mind.Memories[Story.Row].Story);
}
int FFolkMap::Cross(int From,int To,int32 Id)
{
    if(From==To||!Villages.IsValidIndex(From)||!Villages.IsValidIndex(To))return 0;
    auto &A=Villages[From],&B=Villages[To];
    const int First=A.Folk.IndexOfByPredicate([Id](const FFolk& F){return F.Alive()&&F.Life.Id==Id;});
    if(Id<=0||First<0)return 0;
    // Who goes: the one who packed, their partner, and the children who live with either of them.
    TArray<int16,TInlineAllocator<16>> Go;
    Go.Add(int16(First));
    if(const int P=A.Folk[First].Partner;A.Folk.IsValidIndex(P)&&A.Folk[P].Alive()&&A.Folk[P].Partner==First)Go.Add(int16(P));
    const int Grown=Go.Num();
    for(int I=0;I<A.Folk.Num();I++){
        const auto& C=A.Folk[I];
        if(!C.Alive()||Adult(C)||C.Partner>=0||Go.Contains(int16(I)))continue; // the young who are paired already keep their own home
        // A child stays with its mother, else its father, else its keeper: whoever of them is alive here first.
        const TPair<int16,int32> Ups[]={{C.Mother,C.Life.Parent},{C.Sire,C.Father},{C.Kept,C.Keeper}};
        for(const auto& Up:Ups)if(Up.Value&&Linked(A,Up.Key,Up.Value)){
            for(int K=0;K<Grown;K++)if(Go[K]==Up.Key){Go.Add(int16(I));break;}
            break;
        }
    }
    if(B.Folk.Num()+Go.Num()>=MAX_int16)return 0;
    TMap<int16,int16> At;
    TArray<int32> Ids;
    double Beds=0;
    for(const int16 S:Go){
        const int16 New=B.Vacant.IsEmpty()?int16(B.Folk.AddDefaulted()):B.Vacant.Pop(EAllowShrinking::No);
        At.Add(S,New);
        B.Folk[New]=A.Folk[S];
        Ids.Add(A.Folk[S].Life.Id);
        if(Rules->HouseholdBeds){Beds+=A.Folk[S].Beds;B.Folk[New].Beds=0;} // the roof stays where it stands
    }
    // Someone known over there once is one of them again.
    auto Forget=[](FSettlement& V,int32 Who){if(const int I=Algo::LowerBoundBy(V.Abroad,Who,&FFolkDeath::Id);V.Abroad.IsValidIndex(I)&&V.Abroad[I].Id==Who)V.Abroad.RemoveAt(I,1,EAllowShrinking::No);};
    auto Here_=[](const FSettlement& V,int32 Who){for(const auto& F:V.Folk)if(F.Alive()&&F.Life.Id==Who)return true;return false;};
    // People in their stories and their line who stay behind keep their names and kin in the new village.
    auto Know=[&](FSettlement& V,const FSettlement& Source,int32 Who){
        if(Who<=0||Who>=Next||V.Known(Who)||Here_(V,Who))return;
        FFolkDeath E;
        if(const auto* D=Source.Known(Who))E=*D;
        else{
            const auto* F=Source.Folk.FindByPredicate([Who](const FFolk& X){return X.Alive()&&X.Life.Id==Who;});
            if(!F)return;
            E={F->Life.Id,F->Life.Parent,F->Father,F->House,F->Life.Born,Day,F->Kind,0,255,255,F->Sex};
        }
        V.Abroad.Insert(E,Algo::LowerBoundBy(V.Abroad,Who,&FFolkDeath::Id));
    };
    for(const int32 Who:Ids)Forget(B,Who);
    for(const auto& Pair:At){
        const int32 Who=A.Folk[Pair.Key].Life.Id;
        auto& F=B.Folk[Pair.Value];
        auto Slot=[&](int16& S){const int16* N=S>=0?At.Find(S):nullptr;S=N?*N:int16(-1);};
        // Links by id: a slot that once held someone else is nobody's.
        if(!Linked(A,F.Mother,F.Life.Parent))F.Mother=-1;
        if(!Linked(A,F.Sire,F.Father))F.Sire=-1;
        if(A.Folk.IsValidIndex(F.Child)&&(!A.Folk[F.Child].Alive()||(A.Folk[F.Child].Life.Parent!=Who&&A.Folk[F.Child].Father!=Who)))F.Child=-1;
        if(!Linked(A,F.Kept,F.Keeper))F.Kept=-1;
        Slot(F.Partner);Slot(F.Mother);Slot(F.Sire);Slot(F.Child);Slot(F.Kept);
        if(F.Kept<0)F.Keeper=0;
        F.Target=-1;F.Days=0;F.Option=255;F.Mouths=F.Feeding=0;
        F.Flags|=FFolk::WakeFlag;
        // Their body.
        int Last=Algo::LowerBoundBy(A.Marks,Who,&FFolkMark::Who);
        const int Mark=Last;
        while(Last<A.Marks.Num()&&A.Marks[Last].Who==Who)++Last;
        if(Last>Mark){
            B.Marks.Insert(A.Marks.GetData()+Mark,Last-Mark,Algo::LowerBoundBy(B.Marks,Who,&FFolkMark::Who));
            A.Marks.RemoveAt(Mark,Last-Mark,EAllowShrinking::No);
            A.Bodies.Remove(Who);
        }
        // Their memories.
        int Row=A.MemoryRange(Who,Last);
        if(Last>Row){
            const TArray<FFolkMemory> Moved(A.Memories.GetData()+Row,Last-Row);
            A.Memories.RemoveAt(Row,Last-Row,EAllowShrinking::No);
            for(const auto& M:Moved)if(Rules->Mind.Memories[M.Row].About==EMemoryAbout::Other)Know(B,A,M.About);
            B.Memories.Insert(Moved,Algo::LowerBoundBy(B.Memories,Who,&FFolkMemory::Who));
        }
        // Their ties, but for the one to the village they left.
        Row=A.TieRange(Who,Last);
        F.Flags&=~FFolk::TieFlag;
        if(Last>Row){
            TArray<FFolkTie> Moved(A.Ties.GetData()+Row,Last-Row);
            A.Ties.RemoveAt(Row,Last-Row,EAllowShrinking::No);
            Moved.RemoveAll([](const FFolkTie& T){return TieKind(T.Target)==ETieTarget::Village;});
            for(auto& T:Moved){
                const int32 Aim=TieId(T.Target);
                if(TieKind(T.Target)==ETieTarget::House)Know(B,A,Aim);
                if(TieKind(T.Target)!=ETieTarget::Person)continue;
                const int S=B.Folk.IndexOfByPredicate([Aim](const FFolk& X){return X.Alive()&&X.Life.Id==Aim;});
                T.Slot=int16(S);
                if(S<0)Know(B,A,Aim);
            }
            if(Moved.Num()){B.Ties.Insert(Moved,Algo::LowerBoundBy(B.Ties,Who,&FFolkTie::Who));F.Flags|=FFolk::TieFlag;}
        }
        for(auto& T:B.Ties)if(T.Target==Who)T.Slot=Pair.Value; // those who knew them from before
        for(const int32 Up:{F.Life.Parent,F.Father,F.House})Know(B,A,Up);
    }
    // The village they leave keeps their names, and nobody there waits on them.
    for(auto& F:A.Folk)if(F.Alive()&&F.Target>=0&&At.Contains(F.Target)&&!Ids.Contains(F.Life.Id)){
        F.Target=-1;
        if(Busy(F)){F.Days=0;F.Flags|=FFolk::WakeFlag;}
    }
    for(const int16 S:Go){A.Folk[S]=FFolk();A.Vacant.Add(S);}
    for(const int32 Who:Ids)Know(A,B,Who);
    const int N=Go.Num();
    A.Living-=N;A.Departures+=N;B.Living+=N;B.Arrivals+=N;
    A.TiesMoved=B.TiesMoved=1;
    for(const auto& Pair:At)Refresh(B,Pair.Value);
    if(Beds>0&&A.Living)Bunks(A,Beds);
    Rehouse(A);Rehouse(B);
    if(Rules->HouseholdBeds){Homes(A);Homes(B);}
    Note(A,EFolkEvent::Left,Id,N);
    Note(B,EFolkEvent::Arrived,Id,N);
    {
        const FHereScope Scope(B,nullptr);
        for(const auto& Pair:At)Happen(B,ETieEvent::Moved,INDEX_NONE,Pair.Value);
    }
    return N;
}
void FFolkMap::Reign(int Index)
{
    // A god that acts for itself weighs what its village needs as its people weigh their day, and pays in prayer.
    const auto& G=Rules->Gods;
    auto& V=Villages[Index];
    const auto* God=G.Find(V.God);
    if(!God||G.Situation<0||God->Hand||!V.Living||!Villages.IsValidIndex(V.Neighbour))return;
    V.Touched=true; // prayed to from its first day
    const auto& N=Villages[V.Neighbour];
    const bool Rival=N.God!=V.God&&N.Living;
    auto Hunger=[&](const FSettlement& S){return FMath::Clamp(FMath::Max(double(S.Hungry)*4,1.-FMath::Max(S.Stored,float(S.Granary))/(FMath::Max(1,S.Living)*FolkLaw.RationUnits*G.ScarceDays)),0.,1.);};
    const bool Building=V.Works.ContainsByPredicate([](const FFolkWork& W){return W.Stands()&&!W.Done;});
    auto Level=[&](const FReignRow& D){
        if(D.Next&&!Rival)return -1.;
        if(D.Work>=0&&Building)return -1.; // one site at a time
        switch(D.Reads){
        case EReign::Hunger: return Hunger(V);
        case EReign::Wounds: return FMath::Min(1.,4.*V.Bodies.Num()/V.Living);
        case EReign::Drought: return V.ForageCap>0?FMath::Clamp(1.-V.Forage/V.ForageCap,0.,1.):0.;
        case EReign::Beds: return FMath::Clamp(1.-V.Beds/V.Living,0.,1.);
        case EReign::Altars: return V.Altars?-1.:1.;
        case EReign::HungerNext: return Hunger(N);
        default:{
            // How many of its own look to the god next door.
            int Grown=0,Gone=0;
            for(const auto& F:V.Folk)if(F.Alive()&&Adult(F)){Grown++;Gone+=Lean(V,F,N.God)>Lean(V,F,V.God);}
            return Grown?double(Gone)/Grown:0.;
        }
        }
    };
    TArray<FSoulChoice,TInlineAllocator<16>> Choices;
    for(const auto& C:Rules->Policy.Situations[G.Situation].Options){
        const auto* D=G.Deeds.FindByPredicate([&](const FReignRow& X){return X.Option==C.Option;});
        if(!D){Choices.Add(C);continue;} // waiting costs nothing and needs nothing
        if(V.Prayer<D->Cost)continue;
        const double L=Level(*D);
        if(L>0)Choices.Add({C.Option,FMath::RoundToInt32(C.Worth*L)});
    }
    const auto Verdict=Rules->Policy.Evaluate(God->Soul,Choices);
    const auto* D=Verdict.HasPick?G.Deeds.FindByPredicate([&](const FReignRow& X){return X.Option==Verdict.Pick.Option;}):nullptr;
    if(!D)return;
    FGodAct Deed;
    Deed.Day=Day;Deed.Village=D->Next?V.Neighbour:Index;Deed.Act=uint8(D->Act);Deed.Amount=D->Amount;Deed.God=V.God;
    if(D->Work>=0){
        // Beside the hearth where there is room, turned to it.
        FRandomStream Dice(int32(FolkMix(V.Key^uint32(V.Works.Num()+1)*0x9e3779b9u^0x52454947u)));
        Deed.What=uint8(D->Work);
        bool Fits=false;
        for(int K=0;K<G.RingTries&&!Fits;K++){
            const double A=FMath::DegreesToRadians(FMath::Lerp(G.ArcFrom,G.ArcTo,double(Dice.FRand()))),R=FMath::Lerp(G.RingFrom,G.RingTo,(K+Dice.FRand())/G.RingTries);
            Deed.X=float(FMath::Cos(A)*R);Deed.Y=float(FMath::Sin(A)*R);
            Deed.X2=float(FMath::RadiansToDegrees(FMath::Atan2(-Deed.Y,-Deed.X)));
            Fits=Can(Deed);
        }
        if(!Fits)return;
    }
    if(!Can(Deed))return;
    if(Deeds.Num()&&Deeds[0].Day!=Day)Deeds.Reset();
    if(D->Cost>0){
        FGodAct Pay;
        Pay.Day=Day;Pay.Village=Index;Pay.Act=uint8(G.Spend);Pay.Amount=D->Cost;Pay.God=V.God;
        LandAct(Pay,INDEX_NONE);
    }
    Deeds.Add(Deed);
    LandAct(Deed,INDEX_NONE);
}
void FFolkMap::Between()
{
    const auto& G=Rules->Gods;
    for(int I=0;I<Villages.Num();I++)if(DayParts[I].Leaving.Num()){
        for(const int32 Id:DayParts[I].Leaving)Cross(I,Villages[I].Neighbour,Id);
        DayParts[I].Leaving.Reset();
    }
    // A village turns when most of its grown people have turned already. Both sides are read before either changes.
    if(Day%G.TurnDays==0){
        TArray<TPair<int,int32>> Turned;
        for(int I=0;I<Villages.Num();I++){
            auto& V=Villages[I];
            V.Swayed=0;
            if(!Villages.IsValidIndex(V.Neighbour)||Villages[V.Neighbour].God==V.God)continue;
            const int32 Other=Villages[V.Neighbour].God;
            int Grown=0,Gone=0;
            for(const auto& F:V.Folk)if(F.Alive()&&Adult(F)){Grown++;Gone+=Lean(V,F,Other)-Lean(V,F,V.God)>=FMath::Max(1,G.TurnLean);}
            V.Swayed=Grown?float(Gone)/Grown:0.f;
            if(Grown&&Gone>=Grown*G.TurnShare)Turned.Add({I,Other});
        }
        for(const auto& T:Turned){
            // Never a swap: of a pair that would each take the other's god, the first in order turns.
            if(Villages[Villages[T.Key].Neighbour].God!=T.Value)continue;
            Villages[T.Key].God=T.Value;Villages[T.Key].Swayed=0;
            Note(Villages[T.Key],EFolkEvent::Turned,0,0,T.Value);
        }
    }
    if(Day%G.ReignDays==0)for(int I=0;I<Villages.Num();I++)if(Villages[I].Neighbour>=0)Reign(I);
}
}
