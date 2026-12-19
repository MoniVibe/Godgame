#pragma once
#include "CoreMinimal.h"
#include "Folk.h"

// Folk up close. The far simulation has no positions: this view derives where each living person
// stands from stored state only (what they are doing, their household, the local sun) and is
// read-only. It never writes to the folk map and never draws from its random streams; every
// spread uses a hash of the village key and the person's id.
namespace Biosphere
{
// Ground distances in metres, rates in metres per real second, heights in metres. First pass.
struct FFolkNearLaw
{
    static constexpr int Tints=10,DoingKinds=8,HungerBands=4; // colour groups at most, what-they-do groups, unfed-day bands
    // Layout: homes on a sunflower spiral round an open commons, foraging ground round the homes.
    double CommonsM=18;             // radius of the open centre that holds the teaching, making and building places
    double PlaceM=10;               // distance of those three places from the centre
    double HomeSpacingM=8;          // distance between neighbouring home spots
    double HomeSlotsPerFounder=1.5; // home spots laid out per founder; households take the first free spot from a hash of their key
    double ForageGapM=10,ForageDepthM=45; // foraging ground: an annulus starting this far past the outermost home spot, this deep
    double SourceM=35;              // nearby sources stand this far past the foraging ground
    double ExploreM=30;             // explorers search this far past the sources
    double GroundSpotM=6;           // site materials lie this far inside the foraging ground's inner edge
    double SourceTurnDeg=25;        // sources stand a quarter turn apart, each turned by up to this much
    // How people share a spot: placed by id, never by chance.
    double SpotSpreadM=5,SeatM=5,HomeSpreadM=2.5,BesideM=2.4; // shared spot disc, seats round a place, round a home, from whom they are beside
    double NightSunSin=-.05;        // sine of the sun's height below which it is night at the village
    double WalkMps=8;               // on-screen walking rate in metres per real second (a local day lasts RotationSeconds)
    // Markers are larger than a body so a person can be found at the close height.
    double AdultMarkerM=2.2,ChildMarkerShare=.6; // marker radius, child's share of it
    double MarkerHeightM=.6,MarkerLiftM=.3;      // marker thickness, gap over the sampled ground
    double PinHeightM=16,PinRadiusM=.4,PinHeadM=2.6; // pin over the selected person: height, pole radius, head radius
    // Camera and drawing.
    double CloseHeightM=380,MinHeightM=120,LabelAboveM=1500; // close view, lowest zoom, the village label only above this
    double LampLux=6;               // a light from the camera for the markers only; the planet's own art is unlit
    int GroundGrid=33;              // ground height samples per side across the layout
    // Colours are information: one plain colour, or one real value per circle.
    FColor Plain{235,228,210},Pin{255,255,255};
    FColor House[Tints]{{230,25,75},{60,180,75},{255,225,25},{0,130,200},{245,130,48},{145,30,180},{70,240,240},{240,50,230},{210,245,60},{150,150,150}};
    FColor Doing[DoingKinds]{{160,160,160},{60,180,75},{245,130,48},{255,225,25},{0,130,200},{240,50,230},{70,240,240},{230,25,75}};
    FColor Hunger[HungerBands]{{60,180,75},{255,225,25},{245,130,48},{230,25,75}};
};
inline constexpr FFolkNearLaw FolkNearLaw{};
// What the circle's colour shows: nothing, house (line of descent), what they are doing, unfed days.
enum class EFolkTint:uint8 { None,House,Doing,Hunger,Count };
// A village's ground plan, from its key and founding size. Positions are metres east and north of the centre.
struct FFolkNearLayout
{
    uint32 Key=0;
    int Slots=0;                   // home spots laid out
    double Spiral=0,Start=0,Turn=0; // spiral scale in metres, first slot index, turn in radians
    double HomesM=0,ForageInM=0,ForageOutM=0,SourceRingM=0,ExploreRingM=0,ExtentM=0;
    FVector2D Teach=FVector2D::ZeroVector,Make=FVector2D::ZeroVector,Build=FVector2D::ZeroVector;
    FVector2D Sources[FFolkLaw::NearbySources],Explore[FFolkLaw::NearbySources]; // where each nearby source stands, and where it is searched for
    FVector2D Ground[Matter::SubstanceCount]; // where a material of the site's own ground is picked up
    TMap<int32,int32> Homes;       // household key -> home slot
    void Found(const FSettlement& V);
    void House(TConstArrayView<int32> Keys); // distinct household keys in ascending order
    FVector2D Slot(int K) const;
    FVector2D Home(int32 Household) const{const int32* S=Homes.Find(Household);return S?Slot(*S):FVector2D::ZeroVector;}
};
// Where the visited village's people stand and walk. One mark per village slot; Id 0 is no circle.
struct FFolkNear
{
    struct FMark
    {
        int32 Id=0;
        FVector2D At=FVector2D::ZeroVector,Goal=FVector2D::ZeroVector;
        float Radius=0;
        uint8 Tint=0;
        int32 Instance=-1; // drawing bookkeeping
    };
    // The ground under the layout, filled by the drawing side (it needs the planet's height field).
    struct FGround
    {
        uint32 Key=0;
        int Grid=0;
        double Cell=0,Extent=0,Radius=1;
        FVector Up=FVector::UpVector,East=FVector::ForwardVector,North=FVector::RightVector,Origin=FVector::ZeroVector;
        TArray<float> Heights;
        double Height(FVector2D At) const;
        FVector Point(FVector2D At,double Lift) const; // planet-frame metres
    };
    const FFolkMap* Map=nullptr;
    int Village=-1,Day=-1,Living=0,Walking=0;
    bool Night=false,Rebuilt=false;
    EFolkTint Tint=EFolkTint::None;
    uint32 Serial=0,Drawn=0;
    FFolkNearLayout Layout;
    FGround Ground;
    TArray<FMark> Marks;      // by village slot
    TArray<int32> Household;  // by village slot: household key, 0 for none
    TArray<int16> Provider;   // by village slot: the adult who feeds this child, -1 for none
    TArray<int32> Moved;      // slots whose circle moved in the last step
    TArray<TPair<int32,int32>> Houses; // house colour groups in order: founder id, living members here
    // One step: plans goals when the village, its day, night or the colour key changes, then walks.
    void Tick(const FFolkMap& M,int Village,bool Night,EFolkTint Tint,double Seconds);
    void Reset(){*this=FFolkNear();}
    static int Doing(EFolkAct Act); // FolkNearLaw.Doing group
    static EFolkAct Act(const FFolkMap& M,const FFolk& F);
    static bool Paired(const FFolkMap& M,const FSettlement& V,int Slot,EFolkAct With); // Target is a living partner in the matching act
private:
    void Plan(const FFolkMap& M,const FSettlement& V,bool Start);
};
}
