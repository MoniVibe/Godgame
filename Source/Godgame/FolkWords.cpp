#include "FolkWords.h"
#include "FolkNames.h"

// The feed's words for events, death causes, body parts and tie targets, shared by the feed, the close view's event marks,
// its headline strip and a watched person's log, so the game says a thing one way. Words only: no rule reads them.
namespace Biosphere
{
const TCHAR* const FolkDeathWords[]={TEXT("starved"),TEXT("cold"),TEXT("old age"),TEXT("mishap"),TEXT("taken"),TEXT("injury"),TEXT("worn out"),TEXT("sickness")};
static_assert(UE_ARRAY_COUNT(FolkDeathWords)==int(EDeath::Count));

// The plan of a person by id: the living, else the ledger; the first plan if neither knows them.
int FolkPlanOf(const FFolkRules& R,const FSettlement& V,int32 Id)
{
    for(const auto& F:V.Folk)if(F.Alive()&&F.Life.Id==Id)return R.Plan[F.Kind];
    if(const auto* D=V.Known(Id))return R.Plan[D->Kind];
    return 0;
}
FString FolkPartName(const FFolkRules& R,int Plan,int Part)
{
    const auto& P=R.Body.Plans[Plan].Parts;
    return P.IsValidIndex(Part)?P[Part].Label:FString(TEXT("?"));
}

FString FolkWhole(double V){return FString::FormatAsNumber(FMath::RoundToInt(V));}
FString FolkFood(double V){return FString::Printf(TEXT("%.1f"),V);}

// A tie's target in words: a person, a house, the village or a god (names: FolkNames.h, words only).
FString FolkTieName(const FFolkRules& R,const FSettlement& V,int32 Target)
{
    const int32 Id=TieId(Target);
    switch(TieKind(Target)){
    case ETieTarget::House: return FString::Printf(TEXT("house %s"),*FolkHouse(R,V,Id));
    case ETieTarget::Village: return TEXT("the village");
    case ETieTarget::God: return FolkGod(R,Id);
    default: return FolkName(R,V,Id);
    }
}

FString FolkEventWords(const FFolkMap& M,const FSettlement& V,const FFolkEvent& E,bool WithId)
{
    const auto& R=M.Catalogue();
    auto N=[&](int32 Id){return FolkName(R,V,Id,WithId);};
    const FString Who=E.Kind==EFolkEvent::Act||E.Kind==EFolkEvent::Turned||(E.Kind==EFolkEvent::Inherited&&!E.Who)?FString():N(E.Who),Whom=N(E.Whom);
    switch(E.Kind){
    case EFolkEvent::Birth: return FString::Printf(TEXT("%s born, a %s"),*Who,E.Detail?TEXT("girl"):TEXT("boy"));
    case EFolkEvent::Death:{
        FString Line=FString::Printf(TEXT("%s died: %s"),*Who,E.Detail<UE_ARRAY_COUNT(FolkDeathWords)?FolkDeathWords[E.Detail]:TEXT("?"));
        // A body death names what failed, from the ledger.
        if(const auto* D=V.Buried(E.Who);D&&D->Failed!=255&&R.Body.Capacities.IsValidIndex(D->Failed))
            Line+=FString::Printf(TEXT(", %s failed (%s)"),*R.Body.Capacities[D->Failed].Label.ToLower(),*FolkPartName(R,R.Plan[D->Kind],D->Part).ToLower());
        return Line;
    }
    case EFolkEvent::Injured: return FString::Printf(TEXT("%s hurt: %s %d%%"),*Who,*FolkPartName(R,FolkPlanOf(R,V,E.Who),E.Detail).ToLower(),E.Whom*100/255);
    case EFolkEvent::Caught:{
        const FString Name=R.Body.Illnesses.IsValidIndex(E.Detail)?R.Body.Illnesses[E.Detail].Label.ToLower():FString(TEXT("?"));
        return E.Whom?FString::Printf(TEXT("%s caught %s from %s"),*Who,*Name,*Whom):FString::Printf(TEXT("%s fell ill: %s"),*Who,*Name);
    }
    case EFolkEvent::Recovered:
        if(E.Whom)return FString::Printf(TEXT("%s recovered from %s"),*Who,R.Body.Illnesses.IsValidIndex(E.Detail)?*R.Body.Illnesses[E.Detail].Label.ToLower():TEXT("?"));
        return FString::Printf(TEXT("%s healed: %s"),*Who,*FolkPartName(R,FolkPlanOf(R,V,E.Who),E.Detail).ToLower());
    case EFolkEvent::Discovery: return FString::Printf(TEXT("%s discovered %s"),*Who,E.Detail<Matter::StudyCount?Matter::Studies[E.Detail]->Property:TEXT("?"));
    case EFolkEvent::Lesson: return FString::Printf(TEXT("%s learned %s"),*Who,E.Detail<Matter::StudyCount?Matter::Studies[E.Detail]->Property:TEXT("?"));
    case EFolkEvent::Made: return FString::Printf(TEXT("%s made %s"),*Who,R.Products.IsValidIndex(E.Detail)?Matter::Studies[R.Products[E.Detail].Study]->Product:TEXT("?"));
    case EFolkEvent::Given: return FString::Printf(TEXT("%s gave %s food to %s"),*Who,*FolkFood(E.Amount),*Whom);
    case EFolkEvent::Refused: return E.Amount>0?FString::Printf(TEXT("%s refused %s %s food"),*Who,*Whom,*FolkFood(E.Amount)):FString::Printf(TEXT("%s refused %s food"),*Who,*Whom);
    case EFolkEvent::TakenIn: return FString::Printf(TEXT("%s took in orphan %s"),*Who,*Whom);
    case EFolkEvent::Taken: return FString::Printf(TEXT("%s took %s food from %s"),*Who,*FolkFood(E.Amount),*Whom);
    case EFolkEvent::Paired: return FString::Printf(TEXT("%s and %s paired"),*Who,*Whom);
    case EFolkEvent::Visited: return FString::Printf(TEXT("%s went to keep %s company"),*Who,*Whom);
    case EFolkEvent::Left: return E.Detail>1?FString::Printf(TEXT("%s left for the village next door, %d in all"),*Who,int(E.Detail)):Who+TEXT(" left for the village next door");
    case EFolkEvent::Arrived: return E.Detail>1?FString::Printf(TEXT("%s came to live here, %d in all"),*Who,int(E.Detail)):Who+TEXT(" came to live here");
    case EFolkEvent::Turned: return FString::Printf(TEXT("the village turned to %s"),*FolkGod(R,E.Whom));
    case EFolkEvent::Bond: case EFolkEvent::Grudge:
        return FString::Printf(TEXT("%s %s %s"),*Who,E.Kind==EFolkEvent::Bond?TEXT("grew close to"):TEXT("began to resent"),*FolkTieName(R,V,E.Whom));
    case EFolkEvent::Inherited:{
        const FString What=FString::Printf(TEXT("%s food%s%s"),*FolkWhole(E.Amount),E.Detail&15?*FString::Printf(TEXT(", %d tools"),E.Detail&15):TEXT(""),
            E.Detail>>4?*FString::Printf(TEXT(", %d baskets"),E.Detail>>4):TEXT(""));
        return E.Who?FString::Printf(TEXT("%s inherited from %s: %s"),*Who,*Whom,*What):FString::Printf(TEXT("granary inherited from %s: %s"),*Whom,*What);
    }
    case EFolkEvent::Act:{
        if(!R.Acts.IsValidIndex(E.Detail))return TEXT("A god acted");
        const auto& Row=R.Acts[E.Detail];
        if(Row.Hand){
            // A hand act names what it touched: the person, the building or the discipline.
            const FGodAct* A=M.Acts.IsValidIndex(E.Who)?&M.Acts[E.Who]:nullptr;
            FString On;
            if(A&&Row.Felt==EFolkFelt::One)On=FolkName(R,V,A->Who);
            if(A&&Row.Effect==EFolkGift::Call)On+=A->What&&R.Works.Disciplines.IsValidIndex(A->What-1)?TEXT(", ")+R.Works.Disciplines[A->What-1].Label:TEXT(", free again");
            if(A&&(Row.Effect==EFolkGift::Place)&&R.Works.Rows.IsValidIndex(A->What))On=R.Works.Rows[A->What].Label;
            return On.IsEmpty()?Row.Label:Row.Label+TEXT(": ")+On;
        }
        const double Amount=M.Acts.IsValidIndex(E.Who)?M.Acts[E.Who].Amount:Row.Amount;
        return FString::Printf(TEXT("%s: %s %s%s%s"),*Row.Label,*FolkWhole(Amount),*Row.Unit,Row.Substance>=0?TEXT(" of "):TEXT(""),
            Row.Substance>=0?Matter::Substances[Row.Substance]->Name:TEXT(""));
    }
    }
    return FString();
}
const TCHAR* FolkDeathWord(int Cause){return Cause>=0&&Cause<UE_ARRAY_COUNT(FolkDeathWords)?FolkDeathWords[Cause]:TEXT("?");}
}
