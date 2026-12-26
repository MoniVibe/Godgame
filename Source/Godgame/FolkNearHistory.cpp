// A village's history while a god watches, and all villages at a glance. Read-only: counted from the simulation's own
// counters, day events and records after each local day the view lives; nothing here writes to the simulation.
#include "FolkNear.h"
#include "Folk.h"
#include "FolkView.h"
#include "Genesis.h"
#include "Habitats.h"
#include "Illumination.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "HAL/PlatformTime.h"

namespace Biosphere
{
bool FFolkNear::CountDay(const FFolkMap& M,int Village,FFolkHistory& H)
{
    if(!M.Villages.IsValidIndex(Village)){H=FFolkHistory();return false;}
    const auto& V=M.Villages[Village];
    // Another map, village, or a timeline put in its place (the day or the village's counters went back) starts again.
    bool Back=H.Days.Num()&&(M.Day<H.Days.Last().Day||V.Births<H.Births);
    for(int D=0;D<int(EDeath::Count);D++)Back|=H.Days.Num()&&V.Deaths[D]<H.Deaths[D];
    const bool Fresh=H.Map!=&M||H.Village!=Village||Back;
    if(Fresh){
        H=FFolkHistory();H.Map=&M;H.Village=Village;H.Since=M.Day;
        H.Births=V.Births;for(int D=0;D<int(EDeath::Count);D++)H.Deaths[D]=V.Deaths[D];
    }
    if(H.Days.Num()&&H.Days.Last().Day==M.Day)return false;
    const double T0=FPlatformTime::Seconds();
    FFolkDayCount R;
    R.Day=M.Day;
    if(H.Days.Num()){
        R.Missed=M.Day-H.Days.Last().Day-1;H.Missed+=R.Missed;
        // Flows: the village's counters since the last row, and the day's events (the first row, the day watching began, has none).
        R.Births=V.Births-H.Births;
        for(int D=0;D<int(EDeath::Count);D++)R.Deaths[D]=V.Deaths[D]-H.Deaths[D];
        if(V.DayEventsDay==M.Day)for(const auto& E:V.DayEvents)switch(E.Kind){
        case EFolkEvent::Given:++R.Given;R.GivenFood+=E.Amount;break;
        case EFolkEvent::Refused:++R.Refused;break;
        case EFolkEvent::TakenIn:++R.TakenIn;break;
        case EFolkEvent::Taken:++R.Taken;R.TakenFood+=E.Amount;break;
        default:break;
        }
    }
    H.Births=V.Births;for(int D=0;D<int(EDeath::Count);D++)H.Deaths[D]=V.Deaths[D];
    // States at the day's end, from the records.
    const bool Household=M.Catalogue().HouseholdBeds;
    int Living=0;int Covered=0;
    for(const auto& F:V.Folk)if(F.Alive()){
        ++Living;R.Mood+=M.MoodOf(V,F);R.Pantry+=F.Food;Covered+=255-F.Cover;
    }
    R.Living=Living;
    R.Unbedded=Household?Covered/255.:FMath::Max(0.,Living-V.Beds);
    R.Granary=V.Granary;R.Hungry=V.Hungry;
    if(H.Days.Num()>=FolkNearLaw.HistoryDays){const int Drop=FMath::Max(1,FolkNearLaw.HistoryDays/40);H.Days.RemoveAt(0,Drop);H.Dropped+=Drop;}
    H.Days.Add(R);
    H.Ms=(FPlatformTime::Seconds()-T0)*1000.;
    return true;
}
void FFolkNear::Years(const FFolkHistory& H,int DaysPerYear,TArray<FFolkYear>& Out)
{
    Out.Reset();
    const int Per=FMath::Max(1,DaysPerYear);
    for(const auto& R:H.Days){
        const int Year=R.Day/Per;
        if(Out.IsEmpty()||Out.Last().Year!=Year){FFolkYear Y;Y.Year=Year;Y.First=R.Day;Y.LivingLo=Y.LivingHi=R.Living;Out.Add(Y);}
        auto& Y=Out.Last();
        Y.Last=R.Day;++Y.Days;
        Y.Births+=R.Births;for(int D=0;D<int(EDeath::Count);D++)Y.Deaths[D]+=R.Deaths[D];
        Y.Given+=R.Given;Y.Refused+=R.Refused;Y.TakenIn+=R.TakenIn;Y.Taken+=R.Taken;Y.Missed+=R.Missed;
        Y.GivenFood+=R.GivenFood;Y.TakenFood+=R.TakenFood;
        Y.Living+=R.Living;Y.LivingLo=FMath::Min(Y.LivingLo,double(R.Living));Y.LivingHi=FMath::Max(Y.LivingHi,double(R.Living));
        Y.Mood+=R.Living?double(R.Mood)/R.Living:0.;
        Y.Unbedded+=R.Living?R.Unbedded/R.Living:0.;
        Y.PantryPerHead+=R.Living?R.Pantry/R.Living:0.;
        Y.GranaryPerHead+=R.Living?R.Granary/R.Living:0.;
        Y.Hungry+=R.Hungry;
    }
    for(auto& Y:Out){const double N=FMath::Max(1,Y.Days);Y.Living/=N;Y.Mood/=N;Y.Unbedded/=N;Y.PantryPerHead/=N;Y.GranaryPerHead/=N;Y.Hungry/=N;}
}
double FFolkVillageRow::Value(EFolkMeasure Measure,int Axis) const
{
    switch(Measure){
    case EFolkMeasure::People:return Living;
    case EFolkMeasure::Starved:return StarvedPer1000;
    case EFolkMeasure::Mood:return Mood;
    case EFolkMeasure::Unbedded:return Unbedded;
    case EFolkMeasure::Soul:return SoulMean[FMath::Clamp(Axis,0,SoulAxes-1)];
    case EFolkMeasure::Alike:return Alike;
    default:return 0;
    }
}
void FFolkNear::SortVillages(FFolkVillageTable& T)
{
    T.Order.Reset();
    for(int I=0;I<T.Rows.Num();I++)T.Order.Add(I);
    T.Order.Sort([&](int A,int B){
        const double X=T.Rows[A].Value(T.Measure,T.Axis),Y=T.Rows[B].Value(T.Measure,T.Axis);
        if(X!=Y)return T.Ascending?X<Y:X>Y;
        return A<B;
    });
}
void FFolkNear::Villages(const FFolkMap& M,EFolkMeasure Measure,int Axis,bool Ascending,FFolkVillageTable& Out)
{
    const double T0=FPlatformTime::Seconds();
    Out.Map=&M;Out.Day=M.Day;Out.Applied=M.Applied;Out.Measure=Measure;Out.Axis=Axis;Out.Ascending=Ascending;
    Out.Rows.SetNum(M.Villages.Num());
    const bool Household=M.Catalogue().HouseholdBeds;
    const int Year=FMath::Max(1,M.DaysPerYear);
    for(int Vi=0;Vi<M.Villages.Num();Vi++){
        const auto& V=M.Villages[Vi];
        FFolkVillageRow R;R.Village=Vi;
        int64 Sum[SoulAxes]{},Sq[SoulAxes]{};int64 Mood=0;int Covered=0;
        for(const auto& F:V.Folk)if(F.Alive()){
            ++R.Living;Mood+=M.MoodOf(V,F);Covered+=255-F.Cover;
            for(int A=0;A<SoulAxes;A++){const int64 Q=F.Soul.Q[A];Sum[A]+=Q;Sq[A]+=Q*Q;}
        }
        // Starved over the last local year: hunger deaths in the ledger dated within it.
        for(const auto& D:V.Dead)if(D.Cause==uint8(EDeath::Starved)&&D.Died>M.Day-Year)++R.Starved;
        R.StarvedPer1000=R.Starved*1000./FMath::Max(1,R.Living);
        if(R.Living){
            R.Mood=double(Mood)/R.Living;
            R.Unbedded=(Household?Covered/255.:FMath::Max(0.,R.Living-V.Beds))/R.Living;
            double Var=0;
            for(int A=0;A<SoulAxes;A++){const double Mean=double(Sum[A])/R.Living;R.SoulMean[A]=Mean;Var+=FMath::Max(0.,double(Sq[A])/R.Living-Mean*Mean);}
            R.Alike=FMath::Max(0.,1.-FMath::Sqrt(Var/SoulAxes)/FolkNearLaw.SoulUniformRms);
        }
        Out.Rows[Vi]=R;
    }
    SortVillages(Out);
    Out.Ms=(FPlatformTime::Seconds()-T0)*1000.;
}
int FFolkNear::MeasureBand(EFolkMeasure Measure,double Value)
{
    int Band=0;
    for(int K=0;K<FFolkNearLaw::ScaleStops-1;K++){
        const double Cut=Measure==EFolkMeasure::Soul?double(FolkNearLaw.SoulCuts[K]):FolkNearLaw.TableCuts[FMath::Clamp(int(Measure),0,5)][K];
        if(Value>=Cut)Band=K+1;
    }
    return Band;
}
FColor FFolkNear::MeasureColour(EFolkMeasure Measure,double Value)
{
    const int B=MeasureBand(Measure,Value);
    return Measure==EFolkMeasure::Starved||Measure==EFolkMeasure::Unbedded?FolkNearLaw.StarveScale[B]:Measure==EFolkMeasure::Soul?FolkNearLaw.SoulScale[B]:FolkNearLaw.StatScale[B];
}
const TCHAR* FFolkNear::MeasureName(EFolkMeasure Measure)
{
    static const TCHAR* Names[]={TEXT("people"),TEXT("starved in the last year per 1,000"),TEXT("mean mood"),TEXT("share without a bed"),TEXT("soul mean"),TEXT("alikeness")};
    return Names[FMath::Clamp(int(Measure),0,int(EFolkMeasure::Count)-1)];
}
}

// The village's history panel, at the left of the close view: one chart a row. Flows are bars per local year (the first and
// the current year dim: not whole), states a band per pixel column from the lowest to the highest day in it (no smoothing:
// one bad day shows). A god's acts on this village stand as a line across every chart at the day they landed.
float AGenesis::DrawFolkHistory(Illumination::FSheet& UI,float X,float Y,float Bottom)
{
    using namespace Illumination;
    using namespace Biosphere;
    if(!FolkNear||!Folk||!Folk->Villages.IsValidIndex(FolkVisit))return 0;
    const auto& M=*Folk;
    const auto& L=FolkNearLaw;
    const auto& H=FolkNear->History;
    if(H.Map!=&M||H.Village!=FolkVisit||H.Days.IsEmpty())return 0;
    TArray<FFolkYear> Years;FFolkNear::Years(H,M.DaysPerYear,Years);
    const int Per=FMath::Max(1,M.DaysPerYear);
    const float W=L.HistoryU,Pad=12,Head=50,RowH=L.HistoryRowU,CW=L.HistoryChartU;
    constexpr int Charts=10;
    const float Hgt=FMath::Min(Bottom-Y,Pad*2+Head+Charts*RowH+18);
    UI.Card(X,Y,W,Hgt,Gold);FolkCovers.Add(FBox2D(FVector2D(X,Y)*UI.U,FVector2D(X+W,Y+Hgt)*UI.U));
    const int First=H.Days[0].Day,Last=FMath::Max(H.Days.Last().Day,First+Per); // at least a year wide
    const FFolkYear* Whole=nullptr;for(int K=Years.Num()-1;K>=0;K--)if(Years[K].Days==Per){Whole=&Years[K];break;} // the latest whole year
    UI.Text(FString::Printf(TEXT("history since day %d, when watching began:  %d days (%.1f local years)"),H.Since,H.Days.Last().Day-H.Since,(H.Days.Last().Day-H.Since)/double(Per)),
        X+Pad,Y+Pad+9,L.StoryHeadU,Ivory,0,W-Pad*2);
    UI.Text(FString::Printf(TEXT("every day counted: %lld missed;  bars a local year (dim: not a whole year),  bands the lowest to highest day;  figures: %s"),
        H.Missed,Whole?*FString::Printf(TEXT("year %d"),Whole->Year+1):TEXT("no whole year yet")),X+Pad,Y+Pad+28,L.StoryLineU,Slate*1.25f,0,W-Pad*2);
    const float CX=X+W-Pad-CW-28; // room at the right for each chart's top and bottom figure
    auto Xof=[&](double Day){return CX+CW*float((Day-First)/FMath::Max(1.,double(Last-First)));};
    // God acts on this village since watching began.
    TArray<TPair<int,int>> Gifts;for(const auto& A:M.Acts)if(A.Village==FolkVisit&&A.Day>=H.Since&&!(M.Catalogue().Acts.IsValidIndex(A.Act)&&M.Catalogue().Acts[A.Act].Hand))Gifts.Add({A.Day,A.Act});
    const FLinearColor Bar=FLinearColor::FromSRGBColor(L.HistoryBar),Line=FLinearColor::FromSRGBColor(L.HistoryInk),Gift=FLinearColor::FromSRGBColor(L.HistoryGift);
    int Row=0;
    auto Frame=[&](const FString& Label,const FString& Figure,float& RY,float& RH){
        RY=Y+Pad+Head+Row*RowH;RH=RowH-12;++Row;
        UI.Text(Label,X+Pad,RY+8,12,Slate*1.3f,0,CX-X-Pad*2);
        UI.Text(Figure,X+Pad,RY+24,13,Ivory,0,CX-X-Pad*2);
        UI.Rect(CX,RY+2,CW,RH,Ink.CopyWithNewOpacity(.6f));
        for(const auto& G:Gifts){const float GX=Xof(G.Key);UI.Rect(GX-.5f,RY+2,1.5f,RH,Gift);}
        if(Row==1)for(const auto& G:Gifts)UI.Text(FString::FromInt(G.Value+1),Xof(G.Key)+2,RY+8,10,Gift);
    };
    // A yearly flow: bars from zero, stacked parts (value, colour) per year.
    auto Bars=[&](const FString& Label,const FString& Figure,TFunctionRef<void(const FFolkYear&,TArray<TPair<double,FLinearColor>>&)> Parts){
        float RY,RH;Frame(Label,Figure,RY,RH);
        double Top=1;TArray<TPair<double,FLinearColor>> P;
        for(const auto& Yr:Years){P.Reset();Parts(Yr,P);double S=0;for(const auto& Q:P)S+=Q.Key;Top=FMath::Max(Top,S);}
        for(const auto& Yr:Years){
            P.Reset();Parts(Yr,P);
            const float X0=Xof(Yr.First),X1=FMath::Max(X0+1.f,Xof(Yr.Last+1)-1);
            const float Dim=Yr.Days==Per?1.f:.45f;
            float Base=RY+2+RH;
            for(const auto& Q:P){const float BH=RH*float(Q.Key/Top);UI.Rect(X0,Base-BH,X1-X0,BH,Q.Value*Dim);Base-=BH;}
        }
        UI.Text(FString::Printf(TEXT("%.0f"),Top),CX+CW+2,RY+6,9,Slate,0);
    };
    // A daily state: per pixel column the lowest to highest day, scaled from Lo (or the data's lowest) to the data's highest.
    auto Band=[&](const FString& Label,const FString& Figure,TFunctionRef<double(const FFolkDayCount&)> Of,bool FromZero,int Decimals){
        float RY,RH;Frame(Label,Figure,RY,RH);
        double Lo=1e18,Hi=-1e18;for(const auto& R:H.Days){const double V=Of(R);Lo=FMath::Min(Lo,V);Hi=FMath::Max(Hi,V);}
        if(FromZero)Lo=FMath::Min(Lo,0.);
        if(Hi-Lo<1e-9){Hi=Lo+1;}
        const int Cols=FMath::Max(1,int(CW));
        TArray<double> CLo,CHi;CLo.Init(1e18,Cols);CHi.Init(-1e18,Cols);
        for(const auto& R:H.Days){const int C=FMath::Clamp(int(Xof(R.Day)-CX),0,Cols-1);const double V=Of(R);CLo[C]=FMath::Min(CLo[C],V);CHi[C]=FMath::Max(CHi[C],V);}
        auto Yof=[&](double V){return RY+2+RH-RH*float((V-Lo)/(Hi-Lo));};
        if(Lo<0&&Hi>0)UI.Rect(CX,Yof(0),CW,1,Slate*.6f);
        for(int C=0;C<Cols;C++)if(CHi[C]>=CLo[C]){const float A=Yof(CHi[C]),B=Yof(CLo[C]);UI.Rect(CX+C,A,1.2f,FMath::Max(1.2f,B-A),Line);}
        UI.Text(FString::Printf(TEXT("%.*f"),Decimals,Hi),CX+CW+2,RY+6,9,Slate,0);
        UI.Text(FString::Printf(TEXT("%.*f"),Decimals,Lo),CX+CW+2,RY+RH-2,9,Slate,0);
    };
    const auto& Now=H.Days.Last();
    const double Living=FMath::Max(1,Now.Living);
    Band(TEXT("people"),FString::Printf(TEXT("%d now,  %+d since watching"),Now.Living,Now.Living-H.Days[0].Living),[](const FFolkDayCount& R){return double(R.Living);},false,0);
    Bars(TEXT("births a year"),Whole?FString::Printf(TEXT("%d  (%.0f per 1,000)"),Whole->Births,Whole->Births*1000./FMath::Max(1.,Whole->Living)):FString(TEXT("-")),
        [&](const FFolkYear& Yr,TArray<TPair<double,FLinearColor>>& P){P.Add({double(Yr.Births),Aqua});});
    {
        FString Fig=TEXT("-");
        if(Whole){
            int Top=0;for(int D=1;D<int(EDeath::Count);D++)if(Whole->Deaths[D]>Whole->Deaths[Top])Top=D;
            Fig=FString::Printf(TEXT("%d;  starved %d (%.0f per 1,000)"),Whole->DeathsAll(),Whole->Deaths[int(EDeath::Starved)],Whole->Deaths[int(EDeath::Starved)]*1000./FMath::Max(1.,Whole->Living));
        }
        Bars(TEXT("deaths a year, by cause"),Fig,[&](const FFolkYear& Yr,TArray<TPair<double,FLinearColor>>& P){for(int D=0;D<int(EDeath::Count);D++)if(Yr.Deaths[D])P.Add({double(Yr.Deaths[D]),FLinearColor::FromSRGBColor(L.DeathInk[D])});});
    }
    Bars(TEXT("answers to asks a year: given, refused"),Whole?FString::Printf(TEXT("%d given,  %d refused,  %d taken in"),Whole->Given,Whole->Refused,Whole->TakenIn):FString(TEXT("-")),
        [&](const FFolkYear& Yr,TArray<TPair<double,FLinearColor>>& P){P.Add({double(Yr.Given),FLinearColor(.4f,.85f,.5f)});P.Add({double(Yr.Refused),FLinearColor(.9f,.4f,.35f)});P.Add({double(Yr.TakenIn),Gold});});
    Bars(TEXT("takings a year"),Whole?FString::Printf(TEXT("%d,  %.0f food taken"),Whole->Taken,Whole->TakenFood):FString(TEXT("-")),
        [&](const FFolkYear& Yr,TArray<TPair<double,FLinearColor>>& P){P.Add({double(Yr.Taken),Rose});});
    Band(TEXT("mean mood"),FString::Printf(TEXT("%.1f today"),double(Now.Mood)/Living),[](const FFolkDayCount& R){return R.Living?double(R.Mood)/R.Living:0.;},false,0);
    Band(TEXT("unfed share"),FString::Printf(TEXT("%.0f%% today"),Now.Hungry*100.),[](const FFolkDayCount& R){return double(R.Hungry)*100.;},true,0);
    Band(TEXT("without a bed"),FString::Printf(TEXT("%.0f%% today"),Now.Unbedded*100./Living),[](const FFolkDayCount& R){return R.Living?R.Unbedded*100./R.Living:0.;},true,0);
    Band(TEXT("food in own pantries per head"),FString::Printf(TEXT("%.1f today"),Now.Pantry/Living),[](const FFolkDayCount& R){return R.Living?R.Pantry/R.Living:0.;},true,1);
    Band(TEXT("food in the granary per head"),FString::Printf(TEXT("%.1f today"),Now.Granary/Living),[](const FFolkDayCount& R){return R.Living?R.Granary/R.Living:0.;},true,1);
    // The causes' colours.
    {
        float LX=X+Pad;const float LY=Y+Pad+Head+Charts*RowH+4;
        static const TCHAR* Causes[]={TEXT("starved"),TEXT("cold"),TEXT("age"),TEXT("mishap"),TEXT("taken"),TEXT("injury"),TEXT("wear"),TEXT("sickness")};
        for(int D=0;D<int(EDeath::Count);D++){UI.Rect(LX,LY-4,8,8,FLinearColor::FromSRGBColor(L.DeathInk[D]));UI.Text(Causes[D],LX+11,LY,10,Slate*1.3f);LX+=UI.Measure(Causes[D],10)+22;}
        if(Gifts.Num())UI.Text(TEXT("| god's act (key)"),LX,LY,10,Gift);
    }
    return X+W;
}
// All villages at a glance: the table at the left, every village's dot on the planet in the measure's colour, a legend.
void AGenesis::DrawFolkTable(Illumination::FSheet& UI,float Left,float Top,float Bottom)
{
    using namespace Illumination;
    using namespace Biosphere;
    FolkTableHits.Reset();FolkTableBox=FBox2D(ForceInit);
    if(!FolkNear||!Folk||Folk->Villages.IsEmpty()||!Camera)return;
    const auto& M=*Folk;
    const auto& L=FolkNearLaw;
    auto& T=FolkNear->Table;
    const EFolkMeasure Measure=EFolkMeasure(FMath::Clamp<int>(FolkMeasure,0,int(EFolkMeasure::Count)-1));
    const int Ax=FMath::Clamp<int>(FolkSoulAxis,0,SoulAxes-1);
    // Counted again when the day or a god act changes (at the fast rates at most every TableRefreshSeconds); sorted again when the measure changes.
    const double Now=FPlatformTime::Seconds();
    const bool Stale=T.Map!=&M||T.Rows.Num()!=M.Villages.Num()||T.Applied!=M.Applied||(T.Day!=M.Day&&(FolkRate<FFolkNearLaw::SlowRates||Now-FolkTableAt>=L.TableRefreshSeconds));
    if(Stale){FFolkNear::Villages(M,Measure,Ax,FolkMeasureUp,T);FolkTableAt=Now;}
    else if(T.Measure!=Measure||T.Axis!=Ax||T.Ascending!=FolkMeasureUp){T.Measure=Measure;T.Axis=Ax;T.Ascending=FolkMeasureUp;FFolkNear::SortVillages(T);}
    const FString Name=Measure==EFolkMeasure::Soul?FString::Printf(TEXT("soul mean, %s / %s"),*FolkPoleWord(Ax,true),*FolkPoleWord(Ax,false)):FString(FFolkNear::MeasureName(Measure));
    // The dots: every village on the side of the planet facing the camera.
    const auto Cam=Camera->GetActorQuat();
    const double F=.5*UI.W*UI.U/FMath::Tan(FMath::DegreesToRadians(Camera->GetCameraComponent()->FieldOfView*.5));
    for(const int I:T.Order){
        const auto& V=M.Villages[I];
        const FVector World=V.Direction*(Radius()+FMath::Max(0.f,V.HeightM));
        if(((EyeMetres-World)|V.Direction)<=0)continue; // beyond the horizon
        const auto P=Cam.UnrotateVector(World-EyeMetres);
        if(P.X<=0)continue;
        const float DX=float(.5*UI.W*UI.U+F*P.Y/P.X)/UI.U,DY=float(.5*UI.H*UI.U-F*P.Z/P.X)/UI.U;
        const FLinearColor C=FLinearColor::FromSRGBColor(FFolkNear::MeasureColour(Measure,T.Rows[I].Value(Measure,Ax)));
        UI.Arc(DX,DY,L.DotU+1.5f,0,360,Ink,3);
        UI.Arc(DX,DY,L.DotU*.5f,0,360,C,L.DotU);
        if(I==FolkVisit)UI.Arc(DX,DY,L.DotU+5,0,360,Ivory,2);
        FolkTableHits.Add({FBox2D(FVector2D(DX-L.DotU-3,DY-L.DotU-3)*UI.U,FVector2D(DX+L.DotU+3,DY+L.DotU+3)*UI.U),I});
    }
    // The table.
    const float W=L.TableU,Pad=12,Head=58,RowH=L.TableRowU;
    const int Fit=FMath::Max(1,int((Bottom-Top-Pad*2-Head)/RowH));
    const int Rows=FMath::Min(T.Order.Num(),Fit);
    FolkTableFirst=FMath::Clamp(FolkTableFirst,0,FMath::Max(0,T.Order.Num()-Rows));
    const float Hgt=Pad*2+Head+Rows*RowH;
    UI.Card(Left,Top,W,Hgt,Gold);FolkCovers.Add(FBox2D(FVector2D(Left,Top)*UI.U,FVector2D(Left+W,Top+Hgt)*UI.U));
    FolkTableBox=FBox2D(FVector2D(Left,Top)*UI.U,FVector2D(Left+W,Top+Hgt)*UI.U);
    UI.Text(FString::Printf(TEXT("all %d villages:  %s,  %s first"),M.Villages.Num(),*Name,FolkMeasureUp?TEXT("lowest"):TEXT("highest")),Left+Pad,Top+Pad+9,L.StoryHeadU,Ivory,0,W-Pad*2);
    UI.Text(FString::Printf(TEXT("as of day %d    /    Q measure,  X order,  K soul axis,  click a row or a dot to visit,  wheel scrolls%s"),T.Day,
        T.Order.Num()>Rows?*FString::Printf(TEXT(" (%d to %d)"),FolkTableFirst+1,FolkTableFirst+Rows):TEXT("")),Left+Pad,Top+Pad+27,L.StoryLineU,Slate*1.25f,0,W-Pad*2);
    const float Cols[]={Left+Pad,Left+Pad+28,Left+Pad+188,Left+Pad+246,Left+Pad+316,Left+Pad+372,Left+Pad+428,Left+Pad+492};
    const TCHAR* Heads[]={TEXT("#"),TEXT("village"),TEXT("people"),TEXT("starved/1k"),TEXT("mood"),TEXT("no bed"),TEXT("soul"),TEXT("alike")};
    const int Sorted[]={-1,-1,int(EFolkMeasure::People),int(EFolkMeasure::Starved),int(EFolkMeasure::Mood),int(EFolkMeasure::Unbedded),int(EFolkMeasure::Soul),int(EFolkMeasure::Alike)};
    for(int C=0;C<8;C++)UI.Text(Heads[C],Cols[C],Top+Pad+Head-8,11,Sorted[C]==int(Measure)?Gold:Slate*1.25f);
    for(int K=0;K<Rows;K++){
        const int I=T.Order[FolkTableFirst+K];
        const auto& R=T.Rows[I];
        const float RY=Top+Pad+Head+K*RowH+RowH*.5f;
        if(I==FolkVisit)UI.Rect(Left+4,RY-RowH*.5f,W-8,RowH,Gold.CopyWithNewOpacity(.12f));
        const FLinearColor C=FLinearColor::FromSRGBColor(FFolkNear::MeasureColour(Measure,R.Value(Measure,Ax)));
        UI.Arc(Cols[0]+6,RY,3,0,360,C,6);
        const FString Texts[]={FString::FromInt(FolkTableFirst+K+1),FString::Printf(TEXT("%02d %s"),I+1,Rule(M.Villages[I].Zone).Name),FString::FromInt(R.Living),
            FString::Printf(TEXT("%.0f (%d)"),R.StarvedPer1000,R.Starved),FString::Printf(TEXT("%.1f"),R.Mood),FString::Printf(TEXT("%.0f%%"),R.Unbedded*100),
            FString::Printf(TEXT("%+.0f"),R.SoulMean[Ax]),FString::Printf(TEXT("%.0f%%"),R.Alike*100)};
        for(int Cc=1;Cc<8;Cc++)UI.Text(Texts[Cc],Cols[Cc]+(Cc==1?0:0),RY,12,Sorted[Cc]==int(Measure)?Ivory:Ivory*.8f,0,(Cc==1?156.f:60.f));
        UI.Text(Texts[0],Cols[0]+14,RY,11,Slate);
        FolkTableHits.Add({FBox2D(FVector2D(Left,RY-RowH*.5f)*UI.U,FVector2D(Left+W,RY+RowH*.5f)*UI.U),I});
    }
    // The legend: the measure's steps.
    {
        float LX=Left+W+20;const float LY=Top+14;
        UI.Card(LX-10,Top,UI.W-Theme.Margin-(LX-10),44,Gold);FolkCovers.Add(FBox2D(FVector2D(LX-10,Top)*UI.U,FVector2D(UI.W-Theme.Margin,Top+44)*UI.U));
        UI.Text(FString::Printf(TEXT("dots: %s"),*Name),LX,LY,12,Ivory);
        for(int B=0;B<FFolkNearLaw::ScaleStops;B++){
            auto Cut=[&](int K){return Measure==EFolkMeasure::Soul?double(L.SoulCuts[K]):L.TableCuts[int(Measure)][K];};
            const bool Share=Measure==EFolkMeasure::Unbedded||Measure==EFolkMeasure::Alike;
            auto Fmt=[&](double V2){return Share?FString::Printf(TEXT("%.0f%%"),V2*100):FString::Printf(TEXT("%g"),V2);};
            const FString Range=B==0?FString::Printf(TEXT("below %s"),*Fmt(Cut(0))):B==FFolkNearLaw::ScaleStops-1?FString::Printf(TEXT("%s up"),*Fmt(Cut(B-1))):FString::Printf(TEXT("%s to %s"),*Fmt(Cut(B-1)),*Fmt(Cut(B)));
            const FColor Col=Measure==EFolkMeasure::Starved||Measure==EFolkMeasure::Unbedded?L.StarveScale[B]:Measure==EFolkMeasure::Soul?L.SoulScale[B]:L.StatScale[B];
            UI.Arc(LX+5,LY+16,3,0,360,FLinearColor::FromSRGBColor(Col),6);
            UI.Text(Range,LX+13,LY+16,11,Slate*1.3f);
            LX+=UI.Measure(Range,11)+26;
        }
    }
}
