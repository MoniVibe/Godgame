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
    double CommonsM=30;             // radius of the open centre that holds the teaching, making and building places
    double PlaceM=18;               // distance of those three places from the centre
    double HomeSpacingM=11;         // distance between neighbouring home spots
    double HomeSlotsPerFounder=1.5; // home spots laid out per founder; households take the first free spot from a hash of their key
    double ForageGapM=10,ForageDepthM=45; // foraging ground: an annulus starting this far past the outermost home spot, this deep
    double SourceM=25;              // nearby sources stand this far past the foraging ground
    double ExploreM=20;             // explorers search this far past the sources
    double GroundSpotM=6;           // site materials lie this far inside the foraging ground's inner edge
    double SourceTurnDeg=25;        // sources stand a quarter turn apart, each turned by up to this much
    // How people share a place: each takes the free spot nearest the place, in id order, so discs at most touch.
    double PackStepM=.6;            // spacing of the spiral of candidate spots searched round a place
    double PackGapM=.4;             // gap left between neighbouring discs
    double BesideReachM=18;         // a learner, child or courting partner stands within this of whom they are beside (they touch when there is room)
    // At night a household of People is put down together, each at the free spot nearest its home. Everyone in it stands
    // within the circle that holds People discs at the disc pitch (radius pitch * sqrt(People), about twice what hexagonal
    // packing needs), moved at most one home spacing further by the households beside it. Derived from the layout.
    double HomeReach(int People) const{return HomeSpacingM+(2.*AdultMarkerM+PackGapM)*FMath::Sqrt(double(FMath::Max(1,People)));}
    double NightSunSin=-.05;        // sine of the sun's height below which it is night at the village
    int PackTriesPerFrame=12000;    // spot tests per frame when a replan is spread over frames while people walk
    double WalkMps=8;             // on-screen walking rate in metres per real second (a local day lasts RotationSeconds)
    // Markers are larger than a body so a person can be found in the close view.
    double AdultMarkerM=3,ChildMarkerShare=.6; // marker radius, child's share of it
    float RimU=1.6f;                // dark rim round every disc, in screen design units (1440 x 810)
    int DiscSides=18;               // polygon sides of one drawn disc, at most
    float DiscSidesPerPx=.75f;      // sides per pixel of a disc's width on screen, from 8 up to DiscSides
    // Camera and drawing.
    double CloseLookDeg=55;         // close view: camera tilt from straight down (the overview keeps FolkView.LookDeg)
    double MinHeightM=120,LabelAboveM=1500; // lowest zoom of the overview, the village label only above this
    float BandU=150,FitGapU=10;     // folded panels and legend share a top band this tall; the fitted village keeps this gap from band and dock
    float DockU=82;                 // the dock's band at the bottom, in design units
    double FitMarginM=6;            // the fitted view reaches this far past the outermost person (start and goal of every walk)
    // Zoom, pan, pick and follow. Pixel sizes are for a 720-line screen and scale with its height.
    float AdultFloorPx=14;          // an adult disc is drawn at least this wide at every zoom (children at ChildMarkerShare of it)
    float NearAdultPx=29;           // the near view, the wheel's closest zoom: the farthest adult in the open area is this wide
    double NearMinHeightM=15;       // the near view never goes lower than this above the ground
    float DragPx=6;                 // a press that moves this far before release pans instead of picking
    float PanPxPerS=700;            // keyboard pan rate
    double FollowRate=6;            // per real second: following closes this share of the gap between aim and person (exponential)
    float FollowSlackPx=24;         // once settled, the followed person stays within this of the open area's centre
    // Family lines and rings, in design units (1440 x 810).
    float LinkU=2.6f,LinkRimU=1.5f; // line width and its dark outline on each side
    float LinkSpreadU=3.2f;         // lines of different kinds to the same person are spread this far apart
    float HouseRingU=1.8f,HouseRingGrow=1.45f; // ring width; ring radius as a share of the drawn disc radius
    float TagU=14;                  // hover tag text height
    int GroundGrid=33;              // ground height samples per side across the layout
    // Colours are information: one plain colour, or one real value per circle. Mid to bright so the dark rim reads.
    FColor Plain{225,222,212},Rim{14,17,26};
    FColor House[Tints]{{230,25,75},{60,180,75},{255,225,25},{0,130,200},{245,130,48},{145,30,180},{70,240,240},{240,50,230},{210,245,60},{160,160,160}};
    FColor Doing[DoingKinds]{{160,160,160},{60,180,75},{245,130,48},{255,225,25},{0,130,200},{240,50,230},{70,240,240},{230,25,75}};
    FColor Hunger[HungerBands]{{60,180,75},{255,225,25},{245,130,48},{230,25,75}};
    static constexpr int LinkKinds=8;
    // EFolkLink order: partner, mother, father, child, keeper, kept, with now, asked today. Then the house ring.
    FColor Link[LinkKinds]{{255,70,170},{255,165,30},{70,150,255},{110,255,110},{190,110,255},{255,255,255},{0,235,235},{255,245,140}};
    FColor HouseRing{250,250,250};
};
inline constexpr FFolkNearLaw FolkNearLaw{};
// What the circle's colour shows: nothing, house (line of descent), what they are doing, unfed days.
enum class EFolkTint:uint8 { None,House,Doing,Hunger,Count };
// A line from the selected person. Each kind reads one stored link (FFolkNear::Stored states which).
enum class EFolkLink:uint8 { Partner,Mother,Father,Child,Keeper,Kept,With,Asked,Count };
static_assert(int(EFolkLink::Count)==FFolkNearLaw::LinkKinds,"one colour per kind of link");
// A camera for the close view: planet-frame metres in, screen pixels out.
struct FFolkNearEye
{
    FVector Eye=FVector::ZeroVector,Forward=FVector::ForwardVector,Right=FVector::RightVector,Up=FVector::UpVector;
    double Focal=0,W=0,H=0; // focal length and screen size in pixels
    bool Project(const FVector& P,FVector2D& Px,double& Depth) const;
    FVector Ray(FVector2D Px) const{return (Forward*Focal+Right*(Px.X-.5*W)-Up*(Px.Y-.5*H)).GetSafeNormal();}
};
// One drawn disc: centre and two conjugate half-axes (its east and north radius) in pixels, size floor applied.
struct FFolkNearDisc
{
    int32 Slot=-1;
    FVector2D C=FVector2D::ZeroVector,A=FVector2D::ZeroVector,B=FVector2D::ZeroVector;
    double Depth=0;
    float Floor=1; // how much the size floor grew the projected disc
    bool Holds(FVector2D Px) const;
    double WidthPx() const{return 2.*FMath::Sqrt(A.X*A.X+B.X*B.X);} // horizontal extent
};
// The selected person's family, read from stored links only; rebuilt when the person or the day changes.
struct FFolkFamily
{
    struct FLine{int32 To=-1;EFolkLink Kind=EFolkLink::Partner;};
    const FFolkMap* Map=nullptr;
    int Village=-1,Slot=-1,Day=-1;
    int32 Id=0,House=0;
    TArray<FLine> Lines;      // to living people
    TArray<int32> Members;    // living members of their house (line of descent), themselves included
    int Children=0,Parents=0,LineDead=0; // living children, living parents, dead of the house in the village ledger
    int Count(EFolkLink K) const{int N=0;for(const auto& L:Lines)N+=L.Kind==K;return N;}
};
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
    TArray<int16> Beside;     // by village slot: whom this person stands beside (provider, teacher or courting partner), -1 for none
    TArray<int32> Moved;      // slots whose circle moved in the last step
    TArray<TPair<int32,int32>> Houses; // house colour groups in order: founder id, living members here
    TArray<FFolkNearDisc> Discs; // the last drawn frame's discs, far first; a click picks from these
    FFolkFamily Kin;             // the selected person's family as last drawn
    // One step: plans goals when the village, its day, night or the colour key changes, then walks.
    void Tick(const FFolkMap& M,int Village,bool Night,EFolkTint Tint,double Seconds);
    void Reset(){*this=FFolkNear();}
    static int Doing(EFolkAct Act); // FolkNearLaw.Doing group
    static EFolkAct Act(const FFolkMap& M,const FFolk& F);
    static bool Paired(const FFolkMap& M,const FSettlement& V,int Slot,EFolkAct With); // Target is a living partner in the matching act
    // Every circle on screen through this camera, far first, each at least the size floor.
    void Screen(const FFolkNearEye& Eye,TArray<FFolkNearDisc>& Out) const;
    // The slot of the frontmost disc under a pixel, -1 for empty ground.
    static int Pick(TConstArrayView<FFolkNearDisc> Discs,FVector2D Px);
    // Whether a link of this kind is stored from slot A to slot B (both living). The definition of every line drawn.
    static bool Stored(const FFolkMap& M,const FSettlement& V,EFolkLink Kind,int A,int B);
    // A person's lines, house and counts, gathered in one walk over the village, its ledger and its event ring.
    static void Family(const FFolkMap& M,int Village,int Slot,FFolkFamily& Out);
private:
    // A replan: Begin reads the village (households, places, groups, marks and colours); Pack puts groups down, at most
    // Budget spot tests at a time, and says when all are down; Finish hands out the goals.
    void Begin(const FFolkMap& M,const FSettlement& V,bool Start);
    bool Pack(const FSettlement& V,int64 Budget);
    void Finish();
    bool Planning=false,Starting=false;
    int Packed=0,Side=1;               // groups put down so far; packing grid cells per side
    double Cell=0,Half=0;              // packing grid cell size and half its width, metres
    TMap<FVector,int32> Resume;        // per place and leader radius (x, y, r): the first spiral spot not known blocked
    // Scratch kept between replans so a day turn allocates nothing.
    TArray<FVector2D> Seed,Goal,Spot,Offset;
    TArray<double> Size,Radii,Marker;
    TArray<int32> Root,Next,Leaders,Members,Rest,Keys,GroupHead,GroupNext,Cells;
    TArray<uint8> Grown;
};
// The close view's camera: the height and aim (metres east and north of the village centre) that put everyone
// inside the open part of the screen, below the top band and above the dock; and the near view's height.
struct FFolkNearFit {double HeightM=0,EastM=0,NorthM=0,NearM=0;};
}
namespace Illumination{struct FBrush;}
namespace Biosphere
{
// The close view's picture from Near.Discs: discs, house rings, family lines and the hovered disc's outline, into one
// brush in design units (Size: the screen in design units). Returns the family lines painted.
int PaintFolkNear(Illumination::FBrush& Brush,float Unit,FVector2D Size,const FFolkNear& Near,const FFolkFamily* Family,int Hover);
}
