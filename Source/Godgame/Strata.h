#pragma once
#include "Matter.h"
#include "InputCoreTypes.h"

class AGenesis;
namespace Strata
{
using namespace Biosphere::Matter;
enum class EBody:uint8 { Ground,Moon,Belt,Corona,Disc };
struct FRecipe
{
    static constexpr int Width=33,Layers=18,Slices=11;
    float CellM=1.5f;
    int RockDensityMin=1550,RockDensityMax=3450,CloudKg=250;
    int MinRunKg=25,OrePerRunKg=50;
    float ThermalBoost=.24f;
    float RoofMin=4.5f,RoofMax=8.f,CaveRadiusMin=2.3f,CaveRadiusMax=4.1f;
    float SeamSwing=5.4f;
    int OreRecoveryPermille=880,RecoveryMin=480,RecoveryMax=960;
    int OreBasePermille=12,OrePeakPermille=480,TraceBasePermille=1,TracePeakPermille=68;
    float SeamWidth=2.25f,PocketRadius=3.3f;
    int HistorySteps=128;
    double ProbeDrillSeconds=.54,ProbeSecondsPerCell=.067;
    int TraceValue=9,TravelCostPerCell=12;
    double SeparationM=56;
};
inline constexpr FRecipe Rules{};
inline constexpr int W=Rules.Width,H=Rules.Layers,D=Rules.Slices,Volume=W*H*D;
inline constexpr FStudy
    Chill{TEXT("Cryogenic"),TEXT("Apothecary"),TEXT("Frost ampoules")},
    Feather{TEXT("Buoyant"),TEXT("Shipwright"),TEXT("Lift cells")},
    Pulse{TEXT("Piezoelectric"),TEXT("Artificer"),TEXT("Pulse relays")},
    Phase{TEXT("Phase shifting"),TEXT("Arcanist"),TEXT("Gate anchors")},
    Echo{TEXT("Memory bearing"),TEXT("Scribe"),TEXT("Echo tablets")},
    Flare{TEXT("Radiant"),TEXT("Sunweaver"),TEXT("Solar sails")},
    Gravity{TEXT("Gravity bound"),TEXT("Voidwright"),TEXT("Gravity wells")};
inline constexpr const FStudy* Traits[]={&Lumen,&Ember,&Aura,&Wire,&Chill,&Feather,&Pulse,&Phase,&Echo,&Flare,&Gravity,&Resonance};
inline constexpr const TCHAR* Roots[]={TEXT("Sol"),TEXT("Thal"),TEXT("Eir"),TEXT("Vesper"),TEXT("Cyr"),TEXT("Nym"),TEXT("Orph"),TEXT("Pyra"),TEXT("Lys"),TEXT("Ael"),TEXT("Nyx"),TEXT("Vael")};
inline constexpr const TCHAR* Endings[]={TEXT("anite"),TEXT("olith"),TEXT("esine"),TEXT("illium"),TEXT("arine"),TEXT("glass"),TEXT("osyne"),TEXT("alum"),TEXT("ite"),TEXT("ember")};
inline constexpr FSubstance
    Regolith{TEXT("Regolith"),ESource::Mineral,200,6,Brick,Glaze},
    Frost{TEXT("Deep ice"),ESource::Mineral,200,6,Chill,Prism},
    Hydrogen{TEXT("Hydrogen"),ESource::Mineral,100,5,Feather,Ember},
    Helium{TEXT("Helium"),ESource::Mineral,100,5,Chill,Feather},
    Dust{TEXT("Disc dust"),ESource::Mineral,100,5,Gravity,Flare};
inline constexpr const FSubstance* Ores[]={&NickelIron,&Quartz,&Sulfur,&Copper,&GoldSand,&Frost};

struct FBody
{
    EBody Kind=EBody::Ground;
    uint32 Seed=0;
    int Index=0;
    FString Name;
    const FSubstance *Host=&Stone,*Ore=&Iron;
    double Heat=0,Richness=0;
    FVector OrbitAU=FVector::ZeroVector;
    bool Gas() const{return Kind==EBody::Corona||Kind==EBody::Disc;}
};
struct FBlend
{
    int64 Host=0,Ore=0,Rare=0;
    int64 Total() const{return Host+Ore+Rare;}
    FBlend& operator+=(const FBlend& B){Host+=B.Host;Ore+=B.Ore;Rare+=B.Rare;return *this;}
};
struct FAssay
{
    FBlend Feed,Sorted;
    int64 Waste=0,Made[2]={};
    int64 Total() const{return Feed.Total()+Sorted.Total()+Waste+Made[0]+Made[1];}
};
struct FStep { int Cell; FAssay Previous; };
struct FWork
{
    FBody Body;
    FVector Normal=FVector::ZeroVector,Across=FVector::ZeroVector,Along=FVector::ZeroVector;
    uint32 SiteSeed=0;
    TSet<int> Removed;
    TArray<uint8> Depth;
    TArray<FStep> History;
    FAssay Stock;
    double Cut(FVector Point,double Radius) const;
};
struct FCell
{
    FBlend Mix;
    bool Open=false,Reachable=false;
    uint32 Grain=0;
    int Parent=INDEX_NONE,Distance=0;
};
struct FSection
{
    TSharedPtr<FWork> Site;
    TArray<FCell> Cells;
    FString Name,Notice;
    const FStudy* Uses[2]={};
    int Recovery=0,Density=0,Process=0;
    float Hue=0;
    int X=W/2,Y=D/2,Z=0;
    TArray<int> Route;
    double ProbeTime=0;
    bool Dispatch();
    static int At(int I,int J,int K){return I+W*(J+D*K);}
    int Cursor() const{return At(X,Y,Z);}
    void Aim(int N){X=N%W;Y=N/W%D;Z=N/(W*D);}
    void Generate();
    void Connect();
    void UpdateDepth(int Cell);
    bool Exterior(int Cell) const;
    bool Exposed(int Cell) const;
    bool Extract();
    bool Sort();
    bool Fabricate();
    bool Undo();
    void Record(int Cell);
};
struct FSurvey
{
    TArray<TSharedPtr<FWork>> Visited;
    FSection Section;
    FVector Landing=FVector::ZeroVector;
    int MoonIndex=0,BeltIndex=0;
    bool Dirty=false;
    bool Active() const{return Section.Site.IsValid();}
    bool Open(AGenesis& Planet,EBody Kind);
    bool Excavate(int Cell);
    bool Act(FKey Command);
    void Fly(double Seconds);
    double SurfaceCut(int Seed,FVector Point,double Radius) const;
};
bool Validate(FString& Error);
}
