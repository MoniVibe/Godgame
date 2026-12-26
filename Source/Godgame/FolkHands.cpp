#include "Folk.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

// What a god's hand does to a village, and what a village builds together (docs/GODS_HAND.md). Every deed is a logged
// FGodAct, so a history with a god in it replays. Stocks only move: what the hand holds left the land or the store, and
// goes back to one of them, into a building, or into the fire. A calling is worth added to a choice, never the choice.
namespace Biosphere
{
double FFolkRoad::Off(double AtX,double AtY) const
{
    const double Dx=X2-X,Dy=Y2-Y,Length=Dx*Dx+Dy*Dy;
    const double T=Length>0?FMath::Clamp(((AtX-X)*Dx+(AtY-Y)*Dy)/Length,0.,1.):0.;
    return FMath::Sqrt(FMath::Square(X+T*Dx-AtX)+FMath::Square(Y+T*Dy-AtY));
}
bool FFolkWorks::Parse(const FString& Text,TFunctionRef<int(const FString&)> OptionOf,FString& Error)
{
    auto Fail=[&](const FString& Row,const TCHAR* Field,const FString& Why){Error=FString::Printf(TEXT("folk-works.json: %s: %s: %s"),*Row,Field,*Why);return false;};
    TSharedPtr<FJsonObject> Root;
    if(!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Root)||!Root)return Fail(TEXT("file"),TEXT("file"),TEXT("not JSON"));
    auto Num=[&](const FJsonObject& O,const FString& Row,const TCHAR* Field,double Low,double High,double& Out){
        if(!O.TryGetNumberField(Field,Out)||!FMath::IsFinite(Out)||Out<Low||Out>High)return Fail(Row,Field,FString::Printf(TEXT("needs a number from %g to %g"),Low,High));
        Ids+=FString::Printf(TEXT("%s.%s:%g|"),*Row,Field,Out);
        return true;
    };
    double Urge=0,Site=0,Awe=0;
    const TSharedPtr<FJsonObject> *Way=nullptr,*Pray=nullptr;
    if(!Num(*Root,TEXT("file"),TEXT("urgeQ"),0,1000,Urge)||!Num(*Root,TEXT("file"),TEXT("worksUrgeQ"),0,1000,Site)||!Num(*Root,TEXT("file"),TEXT("worshipUrgeQ"),0,1000,Awe)||
       !Num(*Root,TEXT("file"),TEXT("enoughGoods"),0,1e6,Enough)||!Num(*Root,TEXT("file"),TEXT("carryPerDay"),.01,1e4,CarryPerDay))return false;
    UrgeQ=int(Urge);WorksUrgeQ=int(Site);WorshipUrgeQ=int(Awe);
    if(!Root->TryGetObjectField(TEXT("haul"),Way)||!Root->TryGetObjectField(TEXT("prayer"),Pray))return Fail(TEXT("file"),TEXT("haul, prayer"),TEXT("missing"));
    if(!Num(**Way,TEXT("haul"),TEXT("gain"),0,10,HaulGain)||!Num(**Way,TEXT("haul"),TEXT("joinM"),0,1000,JoinM)||
       !Num(**Pray,TEXT("prayer"),TEXT("start"),0,1e6,PrayerStart)||!Num(**Pray,TEXT("prayer"),TEXT("cap"),0,1e6,PrayerCap)||!Num(**Pray,TEXT("prayer"),TEXT("perAltar"),0,1e6,PrayerPerAltar)||
       !Num(**Pray,TEXT("prayer"),TEXT("worship"),0,1e4,PrayerWorship)||!Num(**Pray,TEXT("prayer"),TEXT("trickle"),0,1e4,PrayerTrickle))return false;
    const TArray<TSharedPtr<FJsonValue>>* List=nullptr;
    if(!Root->TryGetArrayField(TEXT("disciplines"),List)||List->Num()>200)return Fail(TEXT("file"),TEXT("disciplines"),TEXT("needs 0 to 200 rows"));
    for(const auto& Value:*List){
        const auto Row=Value->AsObject();
        FFolkDiscipline D;
        const TSharedPtr<FJsonObject>* Options=nullptr;
        if(!Row||!Row->TryGetStringField(TEXT("id"),D.Id)||!Row->TryGetStringField(TEXT("label"),D.Label)||!Row->TryGetObjectField(TEXT("options"),Options))return Fail(D.Id,TEXT("id, label, options"),TEXT("missing"));
        if(Discipline(*D.Id))return Fail(D.Id,TEXT("id"),TEXT("duplicate"));
        for(const auto& Entry:(*Options)->Values){
            const FString Name(Entry.Key);
            const int O=OptionOf(Name);
            // A what-if folder may lack an option; its calling then adds nothing.
            double Q=0;
            if(!Entry.Value->TryGetNumber(Q)||FMath::Abs(Q)>1000)return Fail(D.Id,TEXT("options"),TEXT("needs worth from -1000 to 1000"));
            if(O>=0)D.Options.Add({O,int(Q)});
            Ids+=FString::Printf(TEXT("%s+%s:%g|"),*D.Id,*Name,Q);
        }
        const TArray<TSharedPtr<FJsonValue>>* Names=nullptr;
        if(Row->TryGetArrayField(TEXT("gather"),Names))for(const auto& N:*Names){
            const FString Name=N->AsString();
            uint32 Bits=0;
            for(int S=0;S<Matter::SubstanceCount;S++)
                if(Name==Matter::Substances[S]->Name||(Name==TEXT("mineral")&&Matter::Substances[S]->Source==Matter::ESource::Mineral))Bits|=1u<<S;
            if(!Bits)return Fail(D.Id,TEXT("gather"),TEXT("unknown substance ")+Name);
            D.Gather|=Bits;
        }
        const TArray<TSharedPtr<FJsonValue>>* Rgb=nullptr;
        if(Row->TryGetArrayField(TEXT("colour"),Rgb)&&Rgb->Num()==3)D.Colour=FLinearColor((*Rgb)[0]->AsNumber(),(*Rgb)[1]->AsNumber(),(*Rgb)[2]->AsNumber());
        Ids+=FString::Printf(TEXT("%s:%u|"),*D.Id,D.Gather);
        Disciplines.Add(MoveTemp(D));
    }
    if(!Root->TryGetArrayField(TEXT("works"),List)||List->Num()>=FFolkWork::Razed)return Fail(TEXT("file"),TEXT("works"),TEXT("missing or too many"));
    static const TCHAR* Effects[]={TEXT("beds"),TEXT("keep"),TEXT("field"),TEXT("altar"),TEXT("learn")};
    for(const auto& Value:*List){
        const auto O=Value->AsObject();
        FFolkWorkRow W;
        FString Effect;
        if(!O||!O->TryGetStringField(TEXT("id"),W.Id)||!O->TryGetStringField(TEXT("label"),W.Label)||!O->TryGetStringField(TEXT("effect"),Effect))return Fail(W.Id,TEXT("id, label, effect"),TEXT("missing"));
        if(Row(*W.Id)>=0)return Fail(W.Id,TEXT("id"),TEXT("duplicate"));
        int Kind=-1;
        for(int K=0;K<UE_ARRAY_COUNT(Effects);K++)if(Effect==Effects[K])Kind=K;
        if(Kind<0)return Fail(W.Id,TEXT("effect"),TEXT("needs beds, keep, field, altar or learn"));
        W.Effect=EWorkEffect(Kind);
        if(!Num(*O,W.Id,TEXT("wood"),0,1e4,W.Wood)||!Num(*O,W.Id,TEXT("stone"),0,1e4,W.Stone)||!Num(*O,W.Id,TEXT("labour"),.1,1e4,W.Labour)||
           !Num(*O,W.Id,TEXT("amount"),0,1e6,W.Amount)||!Num(*O,W.Id,TEXT("radiusM"),1,100,W.RadiusM))return false;
        if(O->HasField(TEXT("beauty"))&&!Num(*O,W.Id,TEXT("beauty"),0,1000,W.Beauty))return false;
        if(W.Wood+W.Stone<=0)return Fail(W.Id,TEXT("wood, stone"),TEXT("a work needs some material"));
        Rows.Add(MoveTemp(W));
    }
    return true;
}
// The share of a work's materials that are in place: labour cannot run ahead of it.
static double Stocked(const FFolkWork& W,const FFolkWorkRow& Row){return (W.Wood+W.Stone)/(Row.Wood+Row.Stone);}
static double Slack(const FFolkWork& W,const FFolkWorkRow& Row,int Bin){return FMath::Max(0.,Row.Needs(Bin)-W.In(Bin));}
static constexpr double Whole=1.e-3; // samples and person-days under this are rounding
double FFolkMap::PrayerCap(const FSettlement& V) const{const auto& W=Catalogue().Works;return W.PrayerCap+W.PrayerPerAltar*V.Altars;}
void FFolkMap::Reckon(FSettlement& V) const
{
    const auto& W=Catalogue().Works;
    V.Altars=V.Learning=0;V.Haul=1;V.Beauty=0;
    int Standing=0,Joined=0;
    for(const auto& B:V.Works){
        if(!B.Done||!B.Stands())continue;
        const auto& Row=W.Rows[B.Kind];
        V.Beauty+=Row.Beauty;
        if(Row.Effect==EWorkEffect::Altar)V.Altars+=int(Row.Amount);
        if(Row.Effect==EWorkEffect::Learn)V.Learning+=int(Row.Amount);
        Standing++;
        for(const auto& R:V.Roads)if(R.Off(B.X,B.Y)<=W.JoinM+Row.RadiusM){Joined++;break;}
    }
    if(Joined)V.Haul=1.+W.HaulGain*Joined/Standing;
}
int FFolkMap::OpenWork(const FSettlement& V,const FFolk& F) const
{
    // Something a day's work can do here: carry a missing material the store holds, or labour the materials in place allow.
    // The site nearest done draws hands first, so sites finish one after another instead of all standing half built.
    int Best=INDEX_NONE;
    double Share=-1;
    for(int I=0;I<V.Works.Num();I++){
        const auto& W=V.Works[I];
        if(W.Done||!W.Stands())continue;
        const auto& Row=Catalogue().Works.Rows[W.Kind];
        bool Useful=W.Labour+Whole<Row.Labour*Stocked(W,Row);
        for(int S=0;S<Matter::SubstanceCount&&!Useful;S++)if(const int B=FFolkWorks::Bin(S);B>=0&&V.Goods[S]>.05f)Useful=Slack(W,Row,B)>Whole;
        const double Q=Stocked(W,Row)+W.Labour/Row.Labour;
        if(Useful&&Q>Share){Best=I;Share=Q;}
    }
    return Best;
}
int FFolkMap::CalledGather(const FSettlement& V,const FFolk& F) const
{
    const auto& W=Catalogue().Works;
    const uint32 Looks=W.Disciplines[F.Calling-1].Gather;
    int Best=INDEX_NONE;
    for(uint32 M=Looks;M;M&=M-1){
        const int S=int(FMath::CountTrailingZeros(M));
        if(V.Goods[S]<W.Enough&&V.Has(S)&&(Best<0||V.Ground[S]>V.Ground[Best]))Best=S;
    }
    return Best;
}
void FFolkMap::WorkOn(FSettlement& V,FFolk& F,double Yield,double Carry)
{
    const auto& X=Catalogue().Works;
    if(!V.Works.IsValidIndex(F.Subject))return;
    auto& W=V.Works[F.Subject];
    if(W.Done||!W.Stands())return; // finished or undone since they set out
    const auto& Row=X.Rows[W.Kind];
    double Load=X.CarryPerDay*Carry;
    for(int S=0;S<Matter::SubstanceCount&&Load>0;S++){
        const int B=FFolkWorks::Bin(S);
        if(B<0||V.Goods[S]<=0)continue;
        const double Take=FMath::Min3(Load,double(V.Goods[S]),Slack(W,Row,B));
        if(Take<=0)continue;
        V.Goods[S]-=float(Take);W.In(B)+=float(Take);Load-=Take;
    }
    const double Before=W.Labour;
    W.Labour=float(FMath::Clamp(W.Labour+Yield,Before,FMath::Max(Before,Row.Labour*Stocked(W,Row))));
    if(Worked)Worked(V,F,EFolkAct::Works,W.Labour-Before);
    Raise(V,F.Subject);
}
void FFolkMap::Raise(FSettlement& V,int Work)
{
    auto& W=V.Works[Work];
    const auto& Row=Catalogue().Works.Rows[W.Kind];
    if(W.Done||Slack(W,Row,0)>Whole||Slack(W,Row,1)>Whole||W.Labour+Whole<Row.Labour)return;
    W.Done=true;
    switch(Row.Effect){
    case EWorkEffect::Keep: V.Keep+=Row.Amount;break;
    case EWorkEffect::Field: V.ForageCap+=Row.Amount;break;
    case EWorkEffect::Beds:{
        V.Beds+=Row.Amount;
        if(!Catalogue().HouseholdBeds)break;
        Bunks(V,Row.Amount);
        break;
    }
    default: break;
    }
    Reckon(V);
}
void FFolkMap::Bunks(FSettlement& V,double Left) const
{
        // The household worst off moves in first, then the next, until the beds are given out.
        int Last=INDEX_NONE;
        for(int Turn=0;Turn<16&&Left>0;Turn++){
            Homes(V);
            int Cold=INDEX_NONE;
            for(int I=0;I<V.Folk.Num();I++)if(V.Folk[I].Alive()&&(Cold<0||V.Folk[I].Cover<V.Folk[Cold].Cover))Cold=I;
            if(Cold<0||V.Folk[Cold].Cover==255)break;
            Last=HouseholdOf(V,Cold);
            const double Bunk=FMath::Min(Left,1.);
            Bed(V,Last,Bunk);Left-=Bunk;
        }
        if(Left>0){
            if(Last<0)for(int I=0;I<V.Folk.Num()&&Last<0;I++)if(V.Folk[I].Alive())Last=HouseholdOf(V,I);
            if(Last>=0)Bed(V,Last,Left);
        }
        Homes(V);
}
void FFolkMap::Unmake(FSettlement& V,int Work)
{
    auto& W=V.Works[Work];
    if(!W.Done)return;
    W.Done=false;
    const auto& Row=Catalogue().Works.Rows[W.Kind];
    switch(Row.Effect){
    case EWorkEffect::Keep: V.Keep=FMath::Max(0.,V.Keep-Row.Amount);break;
    case EWorkEffect::Field: V.ForageCap=FMath::Max(1.,V.ForageCap-Row.Amount);V.Forage=FMath::Min(V.Forage,V.ForageCap);break;
    case EWorkEffect::Beds:{
        // Nobody records which beds were this roof's: every household loses the same share.
        const double Kept=V.Beds>0?FMath::Max(0.,V.Beds-Row.Amount)/V.Beds:0.;
        V.Beds*=Kept;
        for(auto& F:V.Folk)if(F.Alive())F.Beds*=float(Kept);
        if(Catalogue().HouseholdBeds)Homes(V);
        break;
    }
    default: break;
    }
    Reckon(V);
}
void FFolkMap::Pray(FSettlement& V) const
{
    const auto& X=Catalogue().Works;
    const int32 God=TieTarget(ETieTarget::God,V.God);
    double Sum=0;
    for(const auto& T:V.Ties)if(T.Target==God&&T.Strength>0)Sum+=T.Strength;
    V.Prayer=FMath::Clamp(V.Prayer+X.PrayerTrickle*Sum/1000.,0.,FMath::Max(PrayerCap(V),X.PrayerStart));
}
bool FFolkMap::Can(const FGodAct& A) const
{
    const auto& R=Catalogue();
    if(!R.Valid||!Villages.IsValidIndex(A.Village)||!R.Acts.IsValidIndex(A.Act)||A.God<1||A.God>=1<<28||!FMath::IsFinite(A.Amount)||A.Amount<0)return false;
    const auto& V=Villages[A.Village];
    const auto& Row=R.Acts[A.Act];
    if(!Row.Hand)return true;
    if(!FMath::IsFinite(A.X)||!FMath::IsFinite(A.Y)||!FMath::IsFinite(A.X2)||!FMath::IsFinite(A.Y2)||A.Amount<=0)return false;
    const bool Food=A.What==FGodAct::Food,Known=Food||A.What<Matter::SubstanceCount;
    auto Living=[&]{for(const auto& F:V.Folk)if(F.Alive()&&F.Life.Id==A.Who)return true;return false;};
    auto Open=[&]{return V.Works.IsValidIndex(A.Who)&&V.Works[A.Who].Stands();};
    constexpr double E=1.e-4;
    switch(Row.Effect){
    case EFolkGift::Take:
        if(!Known)return false;
        if(A.Who==int32(EHandPlace::Store))return (Food?V.Granary:V.Goods[A.What])+E>=A.Amount;
        return A.Who==int32(EHandPlace::Land)&&(Food?V.Forage:V.Ground[A.What])+E>=A.Amount;
    case EFolkGift::Put:
        return Known&&(A.Who==int32(EHandPlace::Store)||A.Who==int32(EHandPlace::Land))&&(Food?V.HandFood:V.Hand[A.What])+E>=A.Amount;
    case EFolkGift::Carry: return Known&&Villages.IsValidIndex(V.Neighbour)&&(Food?V.HandFood:V.Hand[A.What])+E>=A.Amount;
    case EFolkGift::Pour:{
        if(!Known||Food||!Open()||V.Works[A.Who].Done)return false;
        const int B=FFolkWorks::Bin(A.What);
        return B>=0&&V.Hand[A.What]+E>=A.Amount&&Slack(V.Works[A.Who],R.Works.Rows[V.Works[A.Who].Kind],B)>Whole;
    }
    case EFolkGift::Place:
        if(!R.Works.Rows.IsValidIndex(A.What)||V.Works.Num()>=FFolkWork::Most)return false;
        for(const auto& W:V.Works)if(W.Stands()&&FMath::Square(W.X-A.X)+FMath::Square(W.Y-A.Y)<FMath::Square((R.Works.Rows[W.Kind].RadiusM+R.Works.Rows[A.What].RadiusM)*.9))return false;
        return true;
    case EFolkGift::Raze: case EFolkGift::Break: return Open();
    case EFolkGift::Road: return FMath::Square(A.X2-A.X)+FMath::Square(A.Y2-A.Y)>1;
    case EFolkGift::Call: return A.What<=R.Works.Disciplines.Num()&&Living();
    case EFolkGift::Harm: case EFolkGift::Ease: return Living();
    case EFolkGift::Burn: return A.What<Matter::SubstanceCount;
    case EFolkGift::Spend: return V.Prayer+E>=A.Amount;
    default: return true;
    }
}
void FFolkMap::LandHand(FSettlement& V,const FGodAct& A,const FFolkActRow& Row,TArray<int16>& Eased)
{
    // A replay lands the same log on the same history, so every amount is there again; the clamps only guard a log that is
    // laid over another history (the act then does what it still can).
    const auto& X=Rules->Works;
    V.Touched=true;
    const bool Food=A.What==FGodAct::Food,Known=Food||A.What<Matter::SubstanceCount;
    auto SlotOfId=[&](int32 Id){for(int I=0;I<V.Folk.Num();I++)if(V.Folk[I].Alive()&&V.Folk[I].Life.Id==Id)return I;return int(INDEX_NONE);};
    const bool Site=V.Works.IsValidIndex(A.Who)&&V.Works[A.Who].Stands();
    switch(Row.Effect){
    case EFolkGift::Take: case EFolkGift::Put:{
        if(!Known)break;
        const bool Take=Row.Effect==EFolkGift::Take,Store=A.Who==int32(EHandPlace::Store);
        if(Food){
            double &Place=Store?V.Granary:V.Forage,&From=Take?Place:V.HandFood,&To=Take?V.HandFood:Place;
            const double Room=!Take&&!Store?FMath::Max(0.,V.ForageCap-V.Forage):A.Amount; // food left on the land feeds it only up to what it bears
            const double N=FMath::Min(From,A.Amount);From-=N;To+=FMath::Min(N,Room);
        }else{
            float &Place=Store?V.Goods[A.What]:V.Ground[A.What],&From=Take?Place:V.Hand[A.What],&To=Take?V.Hand[A.What]:Place;
            const float N=FMath::Clamp(float(A.Amount),0.f,FMath::Max(0.f,From));From-=N;To+=N;
        }
        break;
    }
    case EFolkGift::Carry:{
        // The hand goes over to the village next door with what it holds.
        if(!Known||!Villages.IsValidIndex(V.Neighbour))break;
        auto& N=Villages[V.Neighbour];
        N.Touched=true;
        if(Food){const double Q=FMath::Min(V.HandFood,A.Amount);V.HandFood-=Q;N.HandFood+=Q;}
        else{const float Q=FMath::Clamp(float(A.Amount),0.f,FMath::Max(0.f,V.Hand[A.What]));V.Hand[A.What]-=Q;N.Hand[A.What]+=Q;}
        break;
    }
    case EFolkGift::Pour:{
        if(!Known||Food||!Site)break;
        auto& W=V.Works[A.Who];
        const auto& Kind=X.Rows[W.Kind];
        const int B=FFolkWorks::Bin(A.What);
        if(W.Done||B<0)break;
        const double N=FMath::Min3(A.Amount,double(V.Hand[A.What]),Slack(W,Kind,B));
        if(N<=0)break;
        V.Hand[A.What]-=float(N);W.In(B)+=float(N);
        // The hand that pours also sets: labour comes with the materials it brings.
        W.Labour=float(FMath::Min(double(W.Labour)+Kind.Labour*N/(Kind.Wood+Kind.Stone),FMath::Max(double(W.Labour),Kind.Labour*Stocked(W,Kind))));
        Raise(V,A.Who);
        break;
    }
    case EFolkGift::Place:{
        if(!X.Rows.IsValidIndex(A.What)||V.Works.Num()>=FFolkWork::Most)break;
        FFolkWork W;W.Kind=A.What;W.X=A.X;W.Y=A.Y;W.Turn=A.X2;
        V.Works.Add(W);
        break;
    }
    case EFolkGift::Raze:{
        if(!Site)break;
        auto& W=V.Works[A.Who];
        Unmake(V,A.Who);
        // What was built comes apart into the store: the wood, and stone as the land's loose stone.
        V.Goods[Matter::SubstanceIndex(&Matter::Wood)]+=W.Wood;
        V.Goods[Matter::SubstanceIndex(&Rule(V.Zone).Loose)]+=W.Stone;
        W=FFolkWork{};
        Reckon(V);
        break;
    }
    case EFolkGift::Break:{
        if(!Site)break;
        auto& W=V.Works[A.Who];
        const float Left=float(1.-FMath::Clamp(A.Amount/100.,0.,1.));
        // Broken stone and timber lie about the site and can be gathered again.
        V.Ground[Matter::SubstanceIndex(&Matter::Wood)]+=W.Wood*(1-Left);
        V.Ground[Matter::SubstanceIndex(&Rule(V.Zone).Loose)]+=W.Stone*(1-Left);
        W.Wood*=Left;W.Stone*=Left;W.Labour*=Left;
        Unmake(V,A.Who);
        break;
    }
    case EFolkGift::Road: V.Roads.Add({A.X,A.Y,A.X2,A.Y2});Reckon(V);break;
    case EFolkGift::Call:
        if(const int I=SlotOfId(A.Who);I>=0&&A.What<=X.Disciplines.Num()){
            auto& F=V.Folk[I];
            F.Calling=A.What;
            F.Flags|=FFolk::WakeFlag; // they think the day over again
        }
        break;
    case EFolkGift::Harm:
        if(const int I=SlotOfId(A.Who);I>=0){
            const auto& B=Rules->Body;
            const auto& P=B.Plans[Plan(V.Folk[I])];
            FRandomStream Dice(int32(FolkMix(V.Key^uint32(Day)*0x9e3779b9u^uint32(Applied)*0x85ebca6bu)));
            const double S=FMath::Clamp(A.Amount/100.,0.,1.);
            const int Any=B.AnyRow;
            double Pick=Dice.FRand()*B.Injuries[Any].Total[Plan(V.Folk[I])];
            int Part=0;
            for(int K=0;K<P.Parts.Num();K++){
                const double W=B.Injuries[Any].Weight[Plan(V.Folk[I])][K];
                if(W<=0)continue;
                Part=K;
                if((Pick-=W)<0)break;
            }
            // Those who would grieve them, should this kill.
            const auto& F=V.Folk[I];
            const int32 Me=F.Life.Id,Up[]={F.Life.Parent,F.Father};
            TArray<int16,TInlineAllocator<16>> Close;
            for(int K=0;K<V.Folk.Num();K++)if(const auto& O=V.Folk[K];K!=I&&O.Alive()&&(K==F.Partner||O.Life.Parent==Me||O.Father==Me||O.Life.Id==Up[0]||O.Life.Id==Up[1]))Close.Add(int16(K));
            Tally().Injuries++;
            Note(V,EFolkEvent::Injured,A.Who,Part,int(S*255));
            const FFolkMark M{A.Who,Day,uint8(Part),EMark::Wound,uint8(FMath::RoundToInt(S*255)),uint8(Any)};
            if(!Hurt(V,I,M,EDeath::Injury)&&S>=B.BleedAt&&P.Pool>=0){
                const FFolkMark Blood{A.Who,Day,uint8(P.Pool),EMark::Bleed,uint8(FMath::RoundToInt(255*(S-B.BleedAt)/(1.-B.BleedAt)*B.BleedMax)),uint8(Part)};
                if(Blood.Severity)Hurt(V,I,Blood,EDeath::Injury);
            }
            if(!V.Folk[I].Alive())if(const int Bereft=Rules->Gift(TEXT("bereft"));Bereft>=0)for(const int16 K:Close)Happen(V,ETieEvent::Act,INDEX_NONE,K,A.God,0,Bereft);
        }
        break;
    case EFolkGift::Ease: if(SlotOfId(A.Who)>=0)Mend(V,FMath::Clamp(A.Amount/100.,0.,1.),Eased,A.Who);break;
    case EFolkGift::Rain:{
        const double Share=FMath::Clamp(A.Amount/100.,0.,1.);
        V.Forage=FMath::Min(V.ForageCap,V.Forage+V.ForageCap*Share);
        // Young trees take: up to the wood this land carries.
        const double Stand=Matter::Wood.SamplesPerSite*FolkLaw.StockPerSample*Rule(V.Zone).Trees*Catalogue().WoodStand;
        float& Wood=V.Ground[Matter::SubstanceIndex(&Matter::Wood)];
        if(Wood<Stand)Wood=float(FMath::Min(Stand,Wood+Stand*Share*.25));
        break;
    }
    case EFolkGift::Burn:
        if(!Known||Food)break;
        if(float& Fuel=A.Who==int32(EHandPlace::Store)?V.Goods[A.What]:V.Ground[A.What];Fuel>0)Fuel=FMath::Max(0.f,Fuel-float(A.Amount));
        break;
    case EFolkGift::Spend: V.Prayer=FMath::Max(0.,V.Prayer-A.Amount);break;
    default: break; // a sign: only seen
    }
}
}
