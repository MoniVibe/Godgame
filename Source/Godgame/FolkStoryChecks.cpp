#include "FolkStory.h"
#include "Genesis.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/MemoryWriter.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/Engine.h"

namespace
{
using namespace Biosphere;
TArray<uint8> StoryBytes(FFolkMap& M){TArray<uint8> Bytes;FMemoryWriter W(Bytes);M.Write(W);return Bytes;}
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFolkStoryCheck,"Godgame.Genesis.StoryLab",EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FFolkStoryCheck::RunTest(const FString& Params)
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
    const auto& R=FFolkRules::Shared();
    if(!TestTrue(R.Error,R.Valid))return false;
    FString Filter;FParse::Value(FCommandLine::Get(),TEXT("StorySheet="),Filter);
    TArray<FString> Files;
    IFileManager::Get().FindFiles(Files,*(FStoryBook::Folder()/TEXT("*.json")),true,false);
    Files.Sort();int Loaded=0;
    for(auto File:Files){
        if(File==TEXT("story-choices.json")||File==TEXT("story-rules.json")||(!Filter.IsEmpty()&&FPaths::GetBaseFilename(File)!=Filter))continue;
        FString Text,Error;
        if(!FFileHelper::LoadFileToString(Text,*(FStoryBook::Folder()/File)))return false;
        FStoryBook B;
        if(!B.Load(R,File,Text)){AddError(B.Error);return false;}
        Loaded++;
        FStoryBook Bad;
        auto Invalid=Text;Invalid.InsertAt(Invalid.Find(TEXT("{"))+1,TEXT("\"laterDay\":9,"));
        TestTrue(TEXT("Reject unknown fields"),!Bad.Load(R,File,Invalid)&&Bad.Error.Contains(TEXT("laterDay")));
        FFolkMap Fresh;
        const int N=B.Villages.Num();
        if(!Fresh.Found(*World,N,B.Law(TEXT("members")),B.Law(TEXT("salt")),nullptr,N)||!Fresh.Valid())return false;
        FFolkMap One=Fresh,Many=Fresh;One.Threads=1;
        FFolkStory Single(One,B),All(Many,B);
        Single.Advance();Many.Advance(1);
        TestTrue(TEXT("No story, same bytes"),StoryBytes(One)==StoryBytes(Many));
        One=Fresh;Many=Fresh;One.Threads=1;
        if(!Single.Cast(Error)||!All.Cast(Error)){AddError(TEXT("Casting failed ")+Error);return false;}
        for(int A=0;A<Single.People.Num();A++)for(auto& W:Single.Wants(A))
            TestFalse(TEXT("A want leads to a need"),Single.Need(A,W).Kind.IsEmpty());
        for(int D=0;D<int(B.Sheet->GetNumberField(TEXT("days")));D++){Single.Advance();All.Advance();}
        TestTrue(TEXT("Same history on one and all workers"),Single.Beats==All.Beats&&One.Valid()&&Many.Valid()&&StoryBytes(One)==StoryBytes(Many));
        for(auto V:B.Variants){
            FStoryBook Variant;
            if(!Variant.Load(R,File,Text,V->GetStringField(TEXT("id")))){AddError(Variant.Error);return false;}
            FFolkMap Copy=Fresh;FFolkStory Run(Copy,Variant);
            if(!Run.Cast(Error)){AddError(Error);return false;}
        }
    }
    return TestTrue(TEXT("At least one sheet"),Loaded>0);
}
#endif
