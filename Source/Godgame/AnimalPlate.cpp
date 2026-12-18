#include "AnimalFamilies.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "ImageUtils.h"

namespace AnimalSkin
{
struct FPlate
{
    static constexpr int Width=960,Height=714,AA=3,Columns=3;
    static constexpr float Border=.067f;
    TArray<FColor> Paper;
    int Rows;
    explicit FPlate(int Count):Rows(FMath::DivideAndRoundUp(Count,Columns)){
        Paper.Init(FColor::White,Width*Height*Rows*Columns);
    }
    static bool Save(const FString& File,int W,int H,const TArray<FColor>& Pixels){
        TArray64<uint8> Data;
        FImageUtils::PNGCompressImageArray(W,H,Pixels,Data);
        return !Data.IsEmpty()&&FFileHelper::SaveArrayToFile(Data,*File);
    }
    // Orthographic coverage of the actual skin. No lighting, strokes or shadows.
    bool Print(const FSpecimen& A,const FMesh& Mesh,int Index,const FString& Path){
        constexpr int W=AA*Width,H=AA*Height;
        const float Az=FMath::DegreesToRadians(A.Yaw),El=FMath::DegreesToRadians(A.Elevation);
        const V Right(FMath::Cos(Az),FMath::Sin(Az),0);
        const V Up(-FMath::Sin(Az)*FMath::Sin(El),FMath::Cos(Az)*FMath::Sin(El),FMath::Cos(El));
        TArray<FVector2f> P;
        P.Reserve(Mesh.Points.Num());
        FBox2f Bounds(ForceInit);
        for(const V& Vertex:Mesh.Points){
            const FVector2f Dot(Vertex|Right,-(Vertex|Up));
            P.Add(Dot);Bounds+=Dot;
        }
        const float Scale=FMath::Min(W/Bounds.GetSize().X,H/Bounds.GetSize().Y)*(1.f-2.f*Border);
        for(auto& U:P)U=(U-Bounds.GetCenter())*Scale+FVector2f(W,H)*.5f;
        TArray<uint8> Ink;Ink.SetNumZeroed(W*H);
        for(int T=0;T<Mesh.Indices.Num();T+=3){
            const auto& U=P[Mesh.Indices[T]];
            const auto& B=P[Mesh.Indices[T+1]];
            const auto& C=P[Mesh.Indices[T+2]];
            const auto E=B-U,F=C-U;
            if((E^F)<=0)continue;
            for(int Y=int(FMath::Min3(U.Y,B.Y,C.Y));Y<=int(FMath::Max3(U.Y,B.Y,C.Y));Y++){
                for(int X=int(FMath::Min3(U.X,B.X,C.X));X<=int(FMath::Max3(U.X,B.X,C.X));X++){
                    const auto Q=FVector2f(X+.5f,Y+.5f)-U;
                    if((E^Q)>=0&&(Q^F)>=0&&((F-E)^(Q-E))>=0)Ink[Y*W+X]=1;
                }
            }
        }
        TArray<FColor> Tile;Tile.SetNumUninitialized(Width*Height);
        int Pixels=0;
        for(int Y=0;Y<Height;Y++)for(int X=0;X<Width;X++){
            int Coverage=0;
            for(int DY=0;DY<AA;DY++)for(int DX=0;DX<AA;DX++)Coverage+=Ink[(Y*AA+DY)*W+X*AA+DX];
            const uint8 Tone=255-255*Coverage/(AA*AA);
            Pixels+=Tone<128;
            const FColor Dot(Tone,Tone,Tone);
            Tile[Y*Width+X]=Dot;
            Paper[(Index/Columns*Height+Y)*Width*Columns+Index%Columns*Width+X]=Dot;
        }
        return Pixels>0&&Save(Path/(FString(A.Name)+TEXT(".png")),Width,Height,Tile);
    }
};
int Components(const FMesh& M)
{
    TArray<int> Roots;Roots.Reserve(M.Points.Num());
    for(int I=0;I<M.Points.Num();I++)Roots.Add(I);
    auto Find=[&](int I){
        while(Roots[I]!=I){Roots[I]=Roots[Roots[I]];I=Roots[I];}
        return I;
    };
    for(int T=0;T<M.Indices.Num();T+=3){
        const int Root=Find(M.Indices[T]);
        Roots[Find(M.Indices[T+1])]=Root;
        Roots[Find(M.Indices[T+2])]=Root;
    }
    int Total=0;
    for(int I=0;I<Roots.Num();I++)Total+=Roots[I]==I;
    return Total;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAnimalPlateTest,"Godgame.Genesis.Silhouettes",EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FAnimalPlateTest::RunTest(const FString& Params)
{
    using namespace AnimalSkin;
    const auto Catalog=BodyFamilies();
    const auto Models=Specimens();
    if(!TestTrue(TEXT("Six or more silhouettes"),Models.Num()>=6))return false;
    TSet<FString> Names;
    TSet<int> Families;
    const FString Path=FPaths::ProjectSavedDir()/TEXT("Silhouettes")/FGuid::NewGuid().ToString();
    if(!IFileManager::Get().MakeDirectory(*Path,true))return false;
    FPlate Proof(Models.Num());
    for(int I=0;I<Models.Num();I++){
        const auto& Animal=Models[I];
        if(!TestTrue(Animal.Name,Catalog.IsValidIndex(Animal.Family)))return false;
        if(!TestFalse(TEXT("Duplicate specimen"),Names.Contains(Animal.Name)))return false;
        Names.Add(Animal.Name);
        Families.Add(Animal.Family);
        FMesh Skin;
        FString Error;
        if(!Build(Catalog[Animal.Family],Animal,{},Skin,Error)){AddError(Error);return false;}
        const int Islands=Components(Skin);
        UE_LOG(LogTemp,Display,TEXT("Specimen %s bones=%d vertices=%d faces=%d components=%d"),Animal.Name,
            Skin.Bones.Num(),Skin.Points.Num(),Skin.Indices.Num()/3,Islands);
        TestEqual(FString(Animal.Name)+TEXT(" one skin"),Islands,1);
        TestTrue(FString(Animal.Name)+TEXT(" projection"),Proof.Print(Animal,Skin,I,Path));
    }
    TestEqual(TEXT("All families shown"),Families.Num(),Catalog.Num());
    TestTrue(TEXT("Sheet"),FPlate::Save(Path/TEXT("Plate.png"),FPlate::Width*FPlate::Columns,FPlate::Height*Proof.Rows,Proof.Paper));
    UE_LOG(LogTemp,Display,TEXT("Animal plate %s"),*FPaths::ConvertRelativePathToFull(Path));
    return !HasAnyErrors();
}
#endif
