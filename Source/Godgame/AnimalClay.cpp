#include "AnimalFamilies.h"
#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS && PLATFORM_WINDOWS
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "PackHistory.h"
#include "ClayStudio.h"
#include "ImageUtils.h"

namespace AnimalSkin
{
struct FClimateTrial {const TCHAR* Name; float Moisture,MeanC;};
constexpr FClimateTrial Trials[]={
    {TEXT("Haven"),0,0}, // original climate, paired post-litter stream
    {TEXT("Frost"),.78f,-12.f},
    {TEXT("Salt flats"),.08f,44.f}
};
static uint32 StartTrial(Biosphere::FPackHistory& Book,const Biosphere::FFamilySeed& Root,int Site,int Replicate)
{
    Book.Root=Root;
    Book.Start();
    if(Site){
        Book.Root.Rain=Trials[Site].Moisture;
        Book.Root.Heat=Trials[Site].MeanC;
        Book.Range.Range.SetClimate(Book.Root.Rain,Book.Root.Heat);
    }
    // Pair only the random stream after the litter. No retries on extinction.
    const uint32 Stream=Replicate?HashCombineFast(Root.Route,uint32(Replicate)):Root.Route;
    Book.Range.Stock.Corridor.Key=Stream;
    return Stream;
}
static bool Lineages(TArray<FSpecimen>& Models,FString& Report)
{
    using namespace Biosphere;
    FPackHistory Book;
    if(!Book.Load(FPaths::ProjectDir()/TEXT("Tools/ClayFounder.den"),2,48217))return false;
    UE_LOG(LogTemp,Display,TEXT("Clay original replay gen=%d lost=%d kin=%d"),Book.Generation,Book.Lost,Book.History.Last().Relatives);
    const auto Seed=Book.Root;
    FSpecimen Founder=Models[0];
    Founder.Build=Book.History[0].Pack[0].Body();
    Models[0]=Founder;
    Report=TEXT("Name,Route,Generation,Slot,AnimalID,Humidity,DegreesC,Leg,Coat,Crown,Jaw,Fin\n");
    auto Note=[&](FSpecimen& A,int G,int Slot){
        const auto& B=A.Build;
        const auto Row=FString::Printf(TEXT("%s,%u,%d,%d,%d,%.5f,%.5f,%.6f,%.6f,%.6f,%.6f,%.6f"),
            A.Name,Book.Root.Route,G,Slot,Book.Id(G,Slot),Book.Root.Rain,Book.Root.Heat,B.Leg,B.Coat,B.Crown,B.Jaw,B.Fin);
        UE_LOG(LogTemp,Display,TEXT("Clay lineage %s"),*Row);
        Report+=Row+TEXT("\n");
    };
    Note(Founder,0,0);
    for(int I=0;I<UE_ARRAY_COUNT(Trials);I++){
        // Use the first paired stream of the multi-seed trial for the plate.
        StartTrial(Book,Seed,I,0);
        Book.Select(DenLaw.Generations);
        UE_LOG(LogTemp,Display,TEXT("Clay trial %s gen=%d lost=%d kin=%d"),Trials[I].Name,Book.Generation,Book.Lost,Book.History.Last().Relatives);
        if(Book.Generation!=DenLaw.Generations||!Book.History.Last().Pack.IsValidIndex(Book.Selected))return false;
        int Slot=Book.Selected;
        for(int G=Book.Generation;G>0;--G){
            const auto& Kin=Book.History[G].Pack[Slot];
            if(!Kin.Family)return false;
            Slot=Book.History[G-1].Pack[Kin.A].Family?Kin.A:Kin.B;
        }
        if(Slot!=0)return false;
        auto& A=Models.Add_GetRef(Founder);
        A.Name=Trials[I].Name;
        A.Build=Book.History.Last().Pack[Book.Selected].Body();
        Note(A,Book.Generation,Book.Selected);
    }
    return true;
}
struct FStudyRules
{
    int ReviewFaces=42000,HerdFaces=3200,Across=260;
    int Warmup=10,Samples=48;
    int FramesPerSecond=30,CycleSamples=60;
    float SlipTolerance=.001f;
    const FBox3f LineageFrame{V(-25,-24,0),V(145,24,164)};
};
const FStudyRules Study{};
static bool Benchmark(FStudio& Studio,const FRig& Rig,const FString& ID,int Members,FString& Table)
{
    // Time a shared pose and one instanced draw. Exclude disk I/O, compilation,
    // map waits, readback and query synchronization from both measurements.
    TArray<FVertex> Frame;
    for(int K=-Study.Warmup;K<Study.Samples;K++){
        const float Phase=float(K+Study.Warmup)/Study.FramesPerSecond*Motion.Run.Rate;
        const double Start=FPlatformTime::Seconds();
        Rig.Pose(Motion.Run,Phase,Frame);
        const double Cpu=1000*(FPlatformTime::Seconds()-Start);
        if(!Studio.Upload(Frame))return false;
        double Gpu=0;
        if(!Studio.Sample(Rig.Bounds,Members,Gpu))return false;
        if(K>=0)Table+=FString::Printf(TEXT("%s,%d,%d,%d,%d,%.6f,%.6f\n"),*ID,Members,Rig.Surface.Indices.Num()/3,
            Rig.Surface.Points.Num(),K,Cpu,Gpu);
    }
    return true;
}
static bool CheckPose(const FRig& Rig,const FString& ID,FString& Audit)
{
    TArray<FVertex> Frame;
    TArray<FContact> Contacts;
    float Slip=0,Floor=0,Minimum=1;
    int ContactsChecked=0,Collapsed=0,Checks=0;
    for(auto& L:Rig.Legs)if(!FMath::IsFinite(L.Floor)||L.Floor==FLT_MAX)return false;
    for(auto G:{Motion.Idle,Motion.Walk,Motion.Run}){
        TSet<int> Planted;
        for(int S=0;S<Study.CycleSamples;S++){
            Rig.Pose(G,float(S)/Study.CycleSamples,Frame,&Contacts);
            for(auto& P:Frame)if(P.Point.ContainsNaN()||P.Normal.ContainsNaN())return false;
            for(auto& Foot:Contacts){
                const auto& P=Frame[Foot.Vertex].Point;
                const auto D=P-Rig.Surface.Points[Foot.Vertex];
                const float Ground=Foot.Travel-.5f*Rig.Height*G.Stride*G.Duty;
                Slip=FMath::Max3(Slip,FMath::Abs(D.X-Ground),FMath::Abs(D.Y));
                Floor=FMath::Max(Floor,FMath::Abs(D.Z+Rig.Legs[Foot.Chain].Floor));
                Planted.Add(Foot.Chain);ContactsChecked++;
            }
            const auto& Tri=Rig.Surface.Indices;
            if(Rig.Legs.Num())for(int T=0;T<Tri.Num();T+=3){
                const int A=Tri[T],B=Tri[T+1],C=Tri[T+2];
                const auto& R=Rig.Surface.Points;
                if(R[A].Z<Rig.Height*.5f||R[A].Z>Rig.Height*1.1f||Rig.Bindings[A].Strength<.005f)continue;
                const float Rest=((R[B]-R[A])^(R[C]-R[A])).SizeSquared();
                if(Rest<UE_SMALL_NUMBER)continue;
                const float Ratio=FMath::Sqrt(((Frame[B].Point-Frame[A].Point)^(Frame[C].Point-Frame[A].Point)).SizeSquared()/Rest);
                Minimum=FMath::Min(Minimum,Ratio);Collapsed+=Ratio<Motion.MinimumArea;Checks++;
            }
        }
        if(Planted.Num()!=Rig.Legs.Num())return false;
    }
    Audit+=FString::Printf(TEXT("%s,%d,%d,%.7f,%.7f,%d,%d,%.7f\n"),*ID,Rig.Legs.Num(),ContactsChecked,Slip,Floor,Checks,Collapsed,Minimum);
    return !Collapsed&&Slip<=Study.SlipTolerance&&Floor<=Study.SlipTolerance;
}
static bool Photograph(FStudio& Studio,const FBox3f& Box,bool Oblique,float Travel,float Spacing,const FString& File,bool Movie)
{
    Studio.Draw(Box,Oblique,Travel,1,Spacing);
    TArray<uint8> Buffer;
    if(!Studio.Snapshot(Buffer))return false;
    const int Step=Movie?2:1;
    TArray<FColor> Pixels;
    Pixels.Reserve(Studio.W*Studio.H/(Step*Step));
    for(int Y=0;Y<Studio.H;Y+=Step)for(int X=0;X<Studio.W;X+=Step){
        int J=Y*Studio.W+X;
        uint8 P=Movie?(Buffer[J]+Buffer[J+1]+Buffer[J+Studio.W]+Buffer[J+Studio.W+1]+2)/4:Buffer[J];
        Pixels.Add(FColor(P,P,P));
    }
    TArray64<uint8> Data;
    FImageUtils::PNGCompressImageArray(Studio.W/Step,Studio.H/Step,Pixels,Data);
    return !Data.IsEmpty()&&FFileHelper::SaveArrayToFile(Data,*File);
}
static bool Observe(FStudio& Studio,const FRig& Rig,const FBox3f& Box,const FString& Prefix,bool Movie)
{
    TArray<FVertex> Frame;
    int Gait=0;
    for(auto G:{Motion.Idle,Motion.Walk,Motion.Run}){
        int Samples=Movie?FMath::RoundToInt(Study.FramesPerSecond/G.Rate):1;
        for(int F=0;F<Samples;F++){
            const float T=Movie?float(F)/Samples:.125f;
            const float Distance=Rig.Pose(G,T,Frame);
            if(!Studio.Upload(Frame))return false;
            for(int View=0;View<2;View++){
                const FString File=Prefix+FString::Printf(TEXT("-%d-%d-%03d.png"),Gait,View,F);
                const float Run=Rig.Height*G.Stride;
                const float Spacing=Run>0?Run/FMath::Max(1,FMath::RoundToInt(Run/18.f)):18.f;
                if(!Photograph(Studio,Box,View!=0,Run>0?Distance:-1.f,Spacing,File,Movie))return false;
            }
        }
        Gait++;
    }
    return true;
}

}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHabitatTrial,"Godgame.Genesis.HabitatTrial",EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FHabitatTrial::RunTest(const FString& Params)
{
    using namespace AnimalSkin;
    using namespace Biosphere;
    FPackHistory Book;
    if(!TestTrue(TEXT("Open shared founder"),Book.Load(FPaths::ProjectDir()/TEXT("Tools/ClayFounder.den"),2,48217)))return false;
    const auto Root=Book.Root;
    Botany::FNiche Place;
    Botany::FAnatomy Light,Heavy;
    Light.Coat=.1f;Heavy=Light;Heavy.Coat=.9f;
    Place.SetClimate(.5f,Botany::Evolution.HotC);
    TestTrue(TEXT("Insulation costs heat"),Place.Fitness(Light)>Place.Fitness(Heavy));
    Place.SetClimate(.5f,Botany::Evolution.ColdC);
    TestTrue(TEXT("Insulation prevents exposure"),Place.Fitness(Light)<Place.Fitness(Heavy));
    Place.SetClimate(1.f,Botany::Evolution.ComfortC);
    Light.Crown=0;Heavy=Light;Heavy.Crown=.32f;
    Place.Packs=0;
    TestTrue(TEXT("An unused rack is a burden"),Place.Fitness(Light)>Place.Fitness(Heavy));
    Place.Packs=1;
    TestTrue(TEXT("A useful rack can pay for itself"),Place.Fitness(Light)<Place.Fitness(Heavy));
    constexpr int Repeats=20;
    double Mean[UE_ARRAY_COUNT(Trials)]{};
    int Survivors[UE_ARRAY_COUNT(Trials)]{};
    for(int I=0;I<UE_ARRAY_COUNT(Trials);I++){
        for(int J=0;J<Repeats;J++){
            const uint32 Seed=StartTrial(Book,Root,I,J);
            Book.Advance(DenLaw.Generations);
            const auto& Last=Book.History.Last();
            float Leg=0,Coat=0,Rack=0,Jaw=0,Fin=0;
            int Branches=0;
            for(const auto& Kid:Last.Pack)if(Kid.Family){
                const auto B=Kid.Body();
                Leg+=B.Leg;Coat+=B.Coat;Rack+=B.Crown;Jaw+=B.Jaw;Fin+=B.Fin;
                Branches+=B.Crown>=Botany::Evolution.CrestAt;
            }
            const float N=FMath::Max(1,Last.Relatives);
            if(Last.Relatives){Mean[I]+=Coat/N;++Survivors[I];}
            UE_LOG(LogTemp,Display,TEXT("HabitatRow %d,%u,%.3f,%.3f,%d,%d,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f"),
                I,Seed,Book.Root.Heat,Book.Root.Rain,Book.History.Num()-1,Last.Relatives,Leg/N,Coat/N,Rack/N,Jaw/N,Fin/N,Branches/N);
        }
    }
    return TestTrue(TEXT("Frost retains more insulation across surviving lines"),
        Survivors[1]&&Survivors[2]&&Mean[1]/Survivors[1]>Mean[2]/Survivors[2]);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FClayTest,"Godgame.Genesis.Clay",EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FClayTest::RunTest(const FString& Params)
{
    using namespace AnimalSkin;
    auto Models=Specimens();
    FString Report;
    const int Founders=Models.Num();
    if(!TestTrue(TEXT("Three heirs traced to the same founder"),Lineages(Models,Report)))return false;
    const auto Catalog=BodyFamilies();
    FStudio Studio;
    if(!Studio.Init()){AddError(Studio.Error);return false;}
    const FString Path=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("Clay")/FGuid::NewGuid().ToString());
    if(!IFileManager::Get().MakeDirectory(*Path,true)||!FFileHelper::SaveStringToFile(Report,*(Path/TEXT("Lineage.csv"))))return false;
    UE_LOG(LogTemp,Display,TEXT("Clay output %s"),*Path);
    FString Audit=TEXT("Animal,LOD,Legs,ContactSamples,SlipUnits,HeightErrorUnits,SocketSamples,Under20Percent,MinAreaRatio\n");
    FString Times=TEXT("Animal,LOD,Instances,Triangles,Vertices,Sample,PoseMs,DrawMs\n");
    const bool Film=FParse::Param(FCommandLine::Get(),TEXT("ClayFilm"));
    for(const auto& A:Models){
        FString Error;
        FMesh Raw,Near,Far;
        const double Begin=FPlatformTime::Seconds();
        if(!Build(Catalog[A.Family],A,{Study.Across},Raw,Error)||!Reduce(Raw,Study.ReviewFaces,Near,Error)||!Reduce(Near,Study.HerdFaces,Far,Error)){
            AddError(FString(A.Name)+TEXT(" ")+Error);continue;
        }
        const FBox3f Box(Near.Points.GetData(),Near.Points.Num());
        UE_LOG(LogTemp,Display,TEXT("Clay %s triangles=%d/%d buildMs=%.2f"),A.Name,Near.Indices.Num()/3,Far.Indices.Num()/3,1000*(FPlatformTime::Seconds()-Begin));
        for(int L=0;L<2;L++){
            FRig Rig;Rig.Bind(MoveTemp(L?Far:Near));
            const FString ID=FString(A.Name)+(L?TEXT(",Herd"):TEXT(",Review"));
            const FString Stem=Path/FString(A.Name)+(L?TEXT("-H"):TEXT("-R"));
            TestEqual(ID+TEXT(" one skin"),Components(Rig.Surface),1);
            TestTrue(ID+TEXT(" contacts and joint areas"),CheckPose(Rig,ID,Audit));
            if(Rig.Legs.ContainsByPredicate([](auto& Leg){return Leg.Floor==FLT_MAX;}))continue;
            const bool Kin=&A==&Models[0]||&A>=&Models[Founders];
            if(!Studio.SetMesh(Rig)||
                (!L&&Kin&&!Observe(Studio,Rig,Study.LineageFrame,Stem+TEXT("-line"),false))||
                !Observe(Studio,Rig,Box,Stem,false)||
                !Benchmark(Studio,Rig,ID,1,Times)||
                (&A==&Models[0]&&(!Benchmark(Studio,Rig,ID,Biosphere::RangeRules.PackSize,Times)||
                !Benchmark(Studio,Rig,ID,Biosphere::RangeRules.MaxMembers,Times)))||
                (Film&&!L&&!Observe(Studio,Rig,Box,Stem+TEXT("-film"),true))){
                AddError(ID+TEXT(" studio or file output failed ")+Studio.Error);return false;
            }
        }
    }
    TestTrue(TEXT("Motion audit"),FFileHelper::SaveStringToFile(Audit,*(Path/TEXT("Motion.csv"))));
    TestTrue(TEXT("Frame timing"),FFileHelper::SaveStringToFile(Times,*(Path/TEXT("Timing.csv"))));
    return !HasAnyErrors();
}
#endif
