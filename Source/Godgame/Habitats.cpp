#include "Habitats.h"
#include "DayZero.h"
#include "PlanetLab.h"

bool Biosphere::Matter::FComposition::Valid(ESource Source) const
{
    for(float Part:{Iron,Sulfur,Silica,LeafYield,GrazerYield})
        if(!FMath::IsWithinInclusive(Part,0.f,1.f))return false;
    if(Source==ESource::Plant&&Minerals().IsNearlyZero())return false;
    return Source==ESource::Plant?LeafYield+GrazerYield>0:LeafYield+GrazerYield==0;
}
bool Biosphere::Matter::Validate(const FSubstance& Item,ESource Expected,FString& Error)
{
    auto Valid=[](const FStudy& S){
        return S.Property&&*S.Property&&S.Trade&&*S.Trade&&S.Product&&*S.Product;
    };
    if(!Item.Tissue.Valid(Expected)){
        Error=FString::Printf(TEXT("Matter.h %s: invalid mineral uptake or food yield"),Item.Name?Item.Name:TEXT("unnamed"));return false;
    }
    if(Item.Name&&*Item.Name&&Item.Source==Expected&&Item.GramsPerSample>0&&
        (Expected==ESource::Plant?Item.SamplesPerSite==0:Item.SamplesPerSite>=2)&&
        Valid(Item.First)&&Valid(Item.Second)&&FCString::Strcmp(Item.First.Trade,Item.Second.Trade)!=0)return true;
    Error=FString::Printf(TEXT("Matter.h %s: check source %d, sample grams, stock and two distinct trades"),
        Item.Name?Item.Name:TEXT("<unnamed>"),int(Expected));
    return false;
}

bool Biosphere::Validate(FString& Error)
{
    if(!FMath::IsWithinInclusive(Matter::MinimumExposure,0.f,1.f)||
        !(Matter::FoodUnitsPerSample>0&&Matter::FoodUnitsPerSample<=1&&OutcropRate>0&&OutcropRate<=1)){
        Error=TEXT("Matter / Habitats: check exposure, plant sample size and outcrop probability");return false;
    }
    if(!Strata::Validate(Error)||!Botany::Validate(Error)||!Matter::Validate(Matter::Wood,Matter::ESource::Tree,Error))return false;
    auto Rate=[](float V){return FMath::IsWithinInclusive(V,0.f,1.f);};
    for(int I=0;I<UE_ARRAY_COUNT(Table);I++){
        const auto& Row=Table[I];
        if(!Matter::Validate(Row.Mineral,Matter::ESource::Mineral,Error)||
            !Matter::Validate(Row.Loose,Matter::ESource::Mineral,Error)||
            (Row.Food&&!Matter::Validate(*Row.Food,Matter::ESource::Plant,Error)))return false;
        if(Row.Mineral.Tissue.Minerals().IsNearlyZero()||int(Row.Id)!=I||!Row.Name||!Rate(Row.Trees)||!Rate(Row.ForageRate)||!Rate(Row.HareRate)
            ||(Row.ForageRate>0)!=(Row.Food!=nullptr)||(Row.HareRate>0)!=(Row.Animal!=nullptr)
            ||(Row.Animal&&(!Row.Food||!FMath::IsWithinInclusive(Row.HareLengthM,.1f,2.f)))){
            Error=FString::Printf(TEXT("Habitats.h row %d: check ID, mineral, density, food, animal and body length"),I);
            return false;
        }
    }
    for(const auto& Row:Grazers){
        if(!Row.Name||Row.StartMin<0||Row.StartMin>=Row.StartMax||Row.EndMax<=Row.StartMax||
            Row.EndMax>1||!Rate(Row.BestRain)||!FMath::IsFinite(Row.IdealC)||Row.GreenupDays<0){
            Error=TEXT("Check the migration latitude, rain, temperature and green-up preferences");return false;
        }
    }
    const auto& R=RangeRules;
    if(R.MinMembers<1||R.MinMembers>R.MaxMembers||R.PackSize<1||R.PackCount<1||
        R.Columns<1||R.CheckSpacingKm<=0||R.MarchSeconds<=0||R.YearSeconds<=0||R.SummerRangeC<=0){
        Error=TEXT("Invalid migration population, terrain sample interval or timing");return false;
    }
    return true;
}

// Search existing terrain. Bookmarks never edit the seed, species or clock.
bool AGenesis::WatchHabitat(FStringView Kind)
{
    using namespace Biosphere;
    if(InSystem||Comparing)return false;
    const bool Next=Kind==TEXT("next-animal"),Prev=Kind==TEXT("previous-animal");
    if(Plot&&!Next&&!Prev)Plot->Tracked=INDEX_NONE;
    if(Kind==TEXT("rookery")){
        if(ActiveWorld<0)return false;
        FRandomStream Look(Seed);
        for(int I=0;I<48000;I++){
            const FVector D=Look.VRand();
            if((Light|D)<.45)continue;
            const auto Site=Sample(D);
            if(!Site.Habitat().Animal||Site.Height<FlightLaw.ProbeM)continue;
            FVector X,Y;
            D.FindBestAxisVectors(X,Y);
            const auto Point=D*(Radius()+Site.Height);
            for(const FVector& Out:{X,-X,Y,-Y}){
                const auto Below=Sample((Point+Out*FlightLaw.ProbeM).GetSafeNormal());
                if(Site.Height-Below.SurfaceHeight()<FlightLaw.MinDropM||!Below.Habitat().Animal)continue;
                Flying=false;Ascending=true;FilmTime=0;
                Axis=D;Summit=FVector::ZeroVector;
                const auto N=FVector::VectorPlaneProject(FVector::UpVector,Axis).GetSafeNormal();
                Heading=FMath::RadiansToDegrees(FMath::Atan2(Out|(Axis^N),Out|N))+48.;
                Altitude=Requested=19.;PitchOffset=6.-BasePitch();
                Refresh();
                if(Plot&&Plot->Ledges.Num()>=2){
                    UE_LOG(LogTemp,Display,TEXT("Rookery nests=%d drop_m=%.3f habitat=%s"),Plot->Ledges.Num(),Plot->Ledges[0].DropM,Site.Habitat().Name);
                    return true;
                }
                break;
            }
        }
        return false;
    }
    if(Kind==TEXT("fangs")||Next||Prev){
        const bool Predator=Kind==TEXT("fangs");
        if(Predator&&!WatchHabitat(TEXT("shallows")))return false;
        if(!Plot||Plot->Now.Animals.IsEmpty())return false;
        const auto& Actors=Plot->Now.Animals;
        const FAnimal* Target=nullptr;
        double Best=DBL_MAX;
        const int Index=Actors.IndexOfByPredicate([&](const auto& A){return int(A.Id)==Plot->Tracked;});
        if(Index>=0&&!Predator)Target=&Actors[(Index+(Next?1:-1)+Actors.Num())%Actors.Num()];
        else for(const auto& A:Actors){
            if(Predator&&(!A.Hunter||A.Mode!=ELocomotion::Swimmer))continue;
            const double Distance=FVector::DistSquared(A.Position,Axis*(Radius()+Here.SurfaceHeight()));
            if(Distance<Best){Target=&A;Best=Distance;}
        }
        if(!Target)return false;
        const auto Look=Target->Heading.RotateAngleAxis(111.,Axis);
        const auto Aim=Target->Position+Axis*(Target->DepthM+.3);
        const auto Eye=Aim-Look*4.;
        PanVelocity=TravelVelocity=HeadingDebt=PitchDebt=0.;
        Plot->Tracked=int(Target->Id);
        Plot->CameraOffset=Eye-Target->Position;
        Axis=Eye.GetSafeNormal();
        const auto N=FVector::VectorPlaneProject(FVector::UpVector,Axis).GetSafeNormal();
        Heading=FMath::RadiansToDegrees(FMath::Atan2(Look|(Axis^N),Look|N));
        const bool FlightView=Target->Mode==ELocomotion::Flyer;
        Altitude=Requested=FlightView?FloorMetres+FlightLaw.CruiseM:FloorMetres;
        PitchOffset=(FlightView?45.:56.)-BasePitch();
        Refresh();
        return true;
    }
    if(Kind==TEXT("shallows")){
        if(ActiveWorld<0)return false;
        // Bracket a real coastline, then check the local slope on both banks.
        FRandomStream Look(Seed);
        FVector Sea=FVector::ZeroVector,Land=Sea;
        for(int I=0;I<4096;I++){
            const auto D=Look.VRand();
            if((Light|D)<.48)continue;
            const auto Site=Sample(D);
            if(Site.Zone==EZone::Ocean)Sea=D;
            else if(Site.Habitat().Animal)Land=D;
            if(Sea.IsZero()||Land.IsZero())continue;
            for(int J=0;J<32;J++){
                const auto Mid=(Land+Sea).GetSafeNormal();
                if(Sample(Mid).Height>0)Land=Mid;else Sea=Mid;
            }
            const auto Target=Land;
            const auto Inland=(Land-Sea).GetSafeNormal(1.e-28);
            Sea=Land=FVector::ZeroVector;
            const auto Offshore=Sample((Target-Inland*(15./Radius())).GetSafeNormal());
            const auto Onshore=Sample((Target+Inland*(15./Radius())).GetSafeNormal());
            if(Offshore.Zone!=EZone::Ocean||Offshore.Height>=0||Offshore.Height<-Web.NurseryDepthM||
               !Onshore.Habitat().Animal||Onshore.Height>Web.NurseryDepthM||
               !FMath::IsWithinInclusive(LocalTemperature(ActiveWorld,Target.Z,0.),MinGrowingC,MaxGrowingC))continue;
            // Prefer an exposed bank near mean sea level for the overhead view.
            if(FMath::Abs(ReadSky(ActiveWorld,Target).Tide)>.15)continue;
            Flying=false;Ascending=true;FilmTime=0;
            Axis=Target;Summit=FVector::ZeroVector;
            const auto N=FVector::VectorPlaneProject(FVector::UpVector,Axis).GetSafeNormal();
            Heading=FMath::RadiansToDegrees(FMath::Atan2(Inland|(Axis^N),Inland|N))+26.;
            Altitude=Requested=16.;PitchOffset=2.-BasePitch();
            Refresh();
            if(Plot&&Plot->Now.Animals.ContainsByPredicate([](const auto& A){return A.Mode==ELocomotion::Swimmer;})){
                UE_LOG(LogTemp,Display,TEXT("Shoreline offshore_m=%.3f inland_m=%.3f animals=%d"),Offshore.Height,Onshore.Height,Plot->Now.Animals.Num());
                return true;
            }
            return false;
        }
        return false;
    }
    const bool Wild=Kind==TEXT("wildlife"),Impact=Kind==TEXT("crater");
    const bool Prospect=Kind==TEXT("prospect");
    const bool Ground=Wild||Prospect;
    if(!Ground&&!Impact&&Kind!=TEXT("volcano"))return false;
    if(Impact&&Born&&Birth&&Inspect<0&&ActiveWorld>=0&&SolarWorlds[ActiveWorld].Debris.Mass>0.){
        Flying=Ascending=false;Summit=FVector::ZeroVector;
        Birth->Sling.FrameDebris(*this,1.);
        Refresh();return true;
    }
    if(Impact&&(!Lab||Inspect!=1))return false;
    FVector Target=FVector::ZeroVector;
    double Score=-DBL_MAX;
    const FImpact* Basin=nullptr;
    auto Consider=[&](FVector D,const FImpact* Hit=nullptr){
        const double Sun=Light|D;
        if(Sun<.22&&Inspect<0)return;
        const auto S=Sample(D);
        if(S.Height<3||S.Freshwater())return;
        double Value=Inspect>=0?0.:Sun;
        if(Prospect){
            if(S.Vein<VeinMin)return;
            Value+=ExposureWeight*S.Vein+(Axis|D)-S.Cloud+(S.Habitat().Food?MixedSiteBonus:0.);
        }else if(Wild){
            if(!S.Habitat().Animal)return;
            if(ActiveWorld>=0&&(SolarWorlds[ActiveWorld].Debris.LostMask&(1u<<uint32(S.Zone))))return;
            Value=2.*(HomeAxis|D)+Sun+S.Habitat().HareRate*80.;
        }else if(Impact){
            if(S.Zone!=EZone::Ejecta&&S.Zone!=EZone::CraterGarden)return;
            Value+=S.Scar+S.Vein-.6*S.Cloud+Hit->Radius;
        }else{
            if(S.Zone!=EZone::Caldera)return;
            // Raking light reveals the lee wall and keeps the rim readable.
            Value=2.*S.Vent+S.Vein-3.*FMath::Abs(Sun-.47)-.0004*FMath::Abs(S.Height-1540.);
        }
        if(Value>Score){Score=Value;Target=D;Basin=Hit;}
    };
    if(Wild)Consider(HomeAxis);
    if(Impact){
        // Frame the real impact from a dry spot on its raised rim.
        for(const auto& Hit:Lab->Impacts){
            if(Hit.Epoch>Lab->Age)continue;
            FVector Eastward=(Hit.D^FVector::UpVector).GetSafeNormal(UE_SMALL_NUMBER,FVector::RightVector);
            for(int K=0;K<48;K++){
                const auto Along=Eastward.RotateAngleAxis(K*7.5,Hit.D);
                Consider((Hit.D+Along*(1.06*Hit.Radius)).GetSafeNormal(),&Hit);
            }
        }
    }else if(Target.IsZero()){
        FRandomStream Look(uint32(Seed)^0x379cb523u);
        for(int I=0;I<12288;I++){
            const FVector D=Look.VRand();
            const FVector Point=Ground?D:VentCentre(D);
            if(!Point.IsZero())Consider(Point);
        }
    }
    if(Target.IsZero())return false;
    if(Inspect>=0)Light=(Target+FVector::UpVector*.48-(Target^FVector::UpVector)*.45).GetSafeNormal();
    Flying=false;Ascending=true;FilmTime=0;
    Axis=Target;Heading=0;
    Summit=FVector::ZeroVector;
    Altitude=Requested=Ground?FloorMetres:Basin?Radius()*Basin->Radius*3.1:0.;
    PitchOffset=Ground?78.-BasePitch():0;
    if(!Ground&&!Basin){
        Summit=Target;
        const double Span=1000.*FMath::Min(ConeRadiusKm,.13*VolcanoSpacingKm);
        const auto Side=(Target^Light).GetSafeNormal(UE_SMALL_NUMBER,FVector::RightVector);
        const auto Back=Side.RotateAngleAxis(19.,Target);
        Axis=(Target+Back*(1.06*Span/Radius())).GetSafeNormal();
        const auto N=FVector::VectorPlaneProject(FVector::UpVector,Axis).GetSafeNormal();
        Heading=FMath::RadiansToDegrees(FMath::Atan2(Target|(Axis^N),Target|N));
        const double BaseHeight=Sample(Axis).SurfaceHeight();
        const FVector Aim=Target*(Radius()+Sample(Target).Height-.12*VolcanoHeightM);
        Altitude=Requested=FMath::Max(.26*Span,(Aim|Axis)-Radius()-BaseHeight+ .65*Span);
        PitchOffset=FMath::RadiansToDegrees(FMath::Atan2(FVector::VectorPlaneProject(Aim,Axis).Size(),
            Radius()+BaseHeight+Altitude-(Aim|Axis)))-BasePitch();
    }
    if(Basin){
        const auto N=FVector::VectorPlaneProject(FVector::UpVector,Axis).GetSafeNormal();
        Heading=FMath::RadiansToDegrees(FMath::Atan2(Basin->D|(Axis^N),Basin->D|N));
        PitchOffset=17.;
    }
    Refresh();
    int Count=0;
    if(Wild){
        // Frame an actual hare from the loaded tiles, with stable tie breaking.
        double Best=DBL_MAX;
        if(!Plot)return false;
        for(const auto& Live:Plot->Now.Animals){
            if(Live.Hunter||Live.Mode!=ELocomotion::Land)continue;
            const auto Animal=Live.Position.GetSafeNormal();
            ++Count;
            const FVector Delta=(Animal-Axis)*Radius();
            const double Dist=Delta.Size();
            if(Dist<4.||Dist>12.)continue;
            const double Rank=FMath::Abs(Dist-6.8)+.5*(Delta.GetSafeNormal()|Light);
            if(Rank>=Best)continue;
            Best=Rank;
            Heading=FMath::RadiansToDegrees(FMath::Atan2(Delta|East,Delta|North));
            const double Drop=Here.Height+Altitude-Sample(Animal).Height-.45;
            PitchOffset=90.-FMath::RadiansToDegrees(FMath::Atan2(Drop,Dist))-BasePitch();
        }
        Refresh();
    }
    const auto AtSite=Sample(Target);
    if(Prospect){
        if(!Plot)return false;
        const int Slot=Plot->Materials.IndexOfByKey(&AtSite.Habitat().Mineral);
        if(Slot==INDEX_NONE)return false;
        Plot->Notebook=true;
        Plot->Selected=Slot;
        // Aim at the closest exposed node in the same patch the notebook reads.
        const auto Find=Plot->Survey(Slot,Plot->Centre);
        if(Find.Nearest!=INDEX_NONE){
            const FVector Delta=Plot->Deposits[Find.Nearest].Base-Plot->Centre;
            Heading=FMath::RadiansToDegrees(FMath::Atan2(Delta|East,Delta|North));
            PitchOffset=90.-FMath::RadiansToDegrees(FMath::Atan2(Altitude-(Delta|Axis),
                FVector::VectorPlaneProject(Delta,Axis).Size()))-BasePitch();
            Refresh();
        }
    }
    UE_LOG(LogTemp,Display,TEXT("Field view %s habitat=%s mineral=%s vein=%.3f vent=%.3f scar=%.3f animals=%d"),
        *FString(Kind),AtSite.Habitat().Name,AtSite.Habitat().Mineral.Name,AtSite.Vein,AtSite.Vent,AtSite.Scar,Count);
    return !Wild||Count>0;
}
