#pragma once
#include "CoreMinimal.h"
#include "Folk.h"

// Folk up close. The far simulation has no positions: this view derives where each living person
// stands from stored state only (what they are doing, their household, the local sun) and is
// read-only. It never writes to the folk map and never draws from its random streams; every
// spread uses a hash of the village key and the person's id.
namespace Biosphere
{
// Stories to watch: what a row reads from stored state; a row of the table below says which and in what words.
enum class EStoryRead:uint8 { Mood,Grief,Regarded,Resented,Hungry,Orphaned,NewParent,NewPair,Ties,Lonely,Oldest,HouseHead,CircleSplit,CircleMerged,CircleNew,Bridge,Stat,Skilled,Worn,Soul,Unlike };
// Highest: the largest value fits best (else the smallest). Need: a need row by id (folk-needs.json) the row also reads.
// Stat: a stat row by id (folk-stats.json) a Stat row reads (its points now).
// Soul: the stored soul on one axis (Axis, ESoulAxis order; Highest: toward the pos pole). Unlike: distance from the village mean.
struct FStoryRow { const TCHAR* Id;EStoryRead Read;bool Highest;const TCHAR* Head;const TCHAR* Need=nullptr;const TCHAR* Stat=nullptr;int8 Axis=-1; };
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
    float RefitLegendU=4;           // design units: a legend taller or shorter by more than this refits the close view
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
    // Regard lines from and to the selected person. Warm and cold are an orange and a blue (apart for every common
    // colour blindness); lines the selected person holds are solid, lines others hold toward them dashed.
    FColor Warm{255,160,40},Cold{80,150,255};
    float WebU=3.4f,WebMinU=1.f;    // line width at full regard and at none, design units
    float WebAlphaMin=.75f;         // line opacity at no regard (full regard: 1); lower turns weak lines grey over the rim
    float DashU=7,GapU=5;           // dashes of a line someone else holds
    // Colour by standing: a sequential scale, dark (no standing) to light (the village's most); the leaders also get a
    // pip above the disc. Colour by regard toward the selected person: a diverging scale, purple (cold) through pale grey
    // (none) to orange (warm), the ends darkest; close and resent regard also get a dot and a bar in the disc.
    static constexpr int ScaleStops=5;
    FColor StandingScale[ScaleStops]{{50,20,90},{60,82,140},{33,145,140},{110,205,90},{250,230,40}};
    FColor RegardScale[ScaleStops]{{84,39,136},{178,171,210},{235,235,235},{253,184,99},{179,88,6}};
    float PipU=5.5f;                // leader pip size, design units
    int RegardNeutral=50;           // regard within this of zero is the scale's neutral middle (thousandths of full regard)
    // Things happening: a short-lived mark at the people an event of the latest day turn names. A day's events all land at
    // the day turn; they wait in a queue in HappeningOrder and come out one at a time, while fewer than HappeningsShown show.
    double HappeningSeconds=4.5;    // real seconds a mark shows
    double HappeningFadeSeconds=1.5;// the last part of that, fading out
    int HappeningsShown=10;         // at most this many at once; the queue waits while that many show
    double HappeningGapSeconds=.4;  // real seconds between two marks leaving the queue (what is out of view leaves at once)
    float HappeningU=13;            // label text height, design units
    static constexpr int EventKinds=int(EFolkEvent::Turned)+1;
    EFolkEvent HappeningOrder[EventKinds]{EFolkEvent::Death,EFolkEvent::Birth,EFolkEvent::Act,EFolkEvent::Taken,EFolkEvent::Paired,
        EFolkEvent::TakenIn,EFolkEvent::Inherited,EFolkEvent::Injured,EFolkEvent::Caught,EFolkEvent::Recovered,EFolkEvent::Given,
        EFolkEvent::Refused,EFolkEvent::Discovery,EFolkEvent::Lesson,EFolkEvent::Grudge,EFolkEvent::Bond,EFolkEvent::Made,EFolkEvent::Visited,
        EFolkEvent::Turned,EFolkEvent::Left,EFolkEvent::Arrived};
    FColor HappeningInk{255,250,235};
    // Watching time pass: the village clock's rates, multiples of the planet's own day (a local day lasts RotationSeconds
    // at 1).
    // Past SlowRates the view lives the folk map's days itself, one FFolkMap::Advance each, as many as DayBudgetMs of real
    // time a frame allows, and shows the rate it achieves; the clock then follows the map (same time of day, next days).
    static constexpr int Rates=8,SlowRates=4;
    int DayRates[Rates]{1,4,16,64,256,1024,4096,16384};
    double DayBudgetMs=10;          // real milliseconds a frame may spend living folk days at the fast rates
    double RateWindowSeconds=1;     // the achieved rate is the days lived over the last this many real seconds
    // The selection ring round the selected person, in design units, from their disc's width in design units.
    float SelectRingU(float WidthU) const{return FMath::Max(11.f,WidthU*1.1f);}
    // Houses. The selected person's house (line of descent) on the ground: a line from each living parent to each living
    // child of the house, and a mark on its founder while alive. Its family tree in a panel along the bottom: generations
    // from the founder down, the living filled in their circle's colour, the dead hollow.
    FColor Descent{255,214,150};    // parent to child among the living of the house
    float DescentU=1.7f;            // its width (with the link outline on each side)
    FColor Founder{255,200,40};     // the founder's mark, a diamond beside the disc
    float FounderU=6.5f;
    int TreeNodes=120;              // house members drawn at most (partners from other houses beside them come on top); the rest are counted
    float TreeU=236;                // the tree panel's height along the bottom, above the dock (the fitted village keeps clear of it)
    float TreeCardU=380;            // the house card at the panel's left
    float TreeHeadU=34;             // the tree's header row
    float TreeGapU=24;              // gap between neighbours in a generation at most; a wider tree narrows it to fit
    float TreeNodeU=7,TreeNodeMinU=2.6f; // node radius at the widest gap, and at least
    FColor TreeLine{170,178,196};   // parent to child in the tree
    FColor Outside{120,124,136};    // the ring of a partner from another house, drawn beside their partner
    float TreeZoomMost=8;           // the wheel over the tree panel zooms it up to this many times the fitted width
    float TreeZoomStep=1.25f;       // one wheel notch
    float TreeNameMinGapU=46;       // a node's given name shows under it once neighbours stand this far apart
    // The mind. Colour by mood: a diverging scale, low (brown) to content (teal), with steps cut at these shares of the
    // mind file's mood scale (folk-mind.json mood.scale); the lowest step also gets a dark bar in the disc.
    float MoodCuts[ScaleStops-1]{-.5f,-.15f,.05f,.25f};
    FColor MoodScale[ScaleStops]{{140,81,10},{216,179,101},{235,235,235},{90,180,172},{1,102,94}};
    // Memory lines from the selected person to each living person a memory they still feel is about (the strongest about
    // that person): fond solid green, painful dashed red, wider the stronger; the memory's words at the far end.
    FColor Fond{120,225,120},Painful{240,80,90};
    float RecallU=3.f,RecallMinU=1.2f;
    float RecallWordsU=12;          // text height of the words at the far end
    // The selected person's card at the right, below the top band: mood, every need row as a bar, what they remember.
    float CardU=300;                // width, design units
    int CardMemories=6;             // memories listed at most, strongest first; the rest are counted
    int CardLog=6;                  // lines of a watched person's days on the card, newest first
    // Stories to watch (O): one person per row, the best fit not already listed. Adding a story is a row.
    static constexpr int StoryRows=27;
    FStoryRow Stories[StoryRows]{
        {TEXT("lowest-mood"),EStoryRead::Mood,false,TEXT("lowest mood")},
        {TEXT("highest-mood"),EStoryRead::Mood,true,TEXT("highest mood")},
        {TEXT("grief"),EStoryRead::Grief,true,TEXT("freshest grief")},          // the strongest felt bereavement memory
        {TEXT("circle-split"),EStoryRead::CircleSplit,true,TEXT("a circle split")},     // the latest split; the hub of its largest part
        {TEXT("circles-merged"),EStoryRead::CircleMerged,true,TEXT("two circles merged")}, // the latest merge; the hub of the merged circle
        {TEXT("new-circle"),EStoryRead::CircleNew,true,TEXT("a new circle")},          // the latest new circle; its hub
        {TEXT("bridge"),EStoryRead::Bridge,true,TEXT("a bridge between circles")},    // close ties in two circles: the most in the second
        {TEXT("most-esteemed"),EStoryRead::Regarded,true,TEXT("most esteemed")}, // standing: others' esteem (earned)
        {TEXT("most-resented"),EStoryRead::Resented,true,TEXT("most resented")}, // stored ties toward them with cold regard
        {TEXT("hungriest-household"),EStoryRead::Hungry,true,TEXT("hungriest household")}, // unfed days summed over the household
        {TEXT("orphaned"),EStoryRead::Orphaned,true,TEXT("lost their provider")}, // a child's strongest felt orphaned memory
        {TEXT("newest-parent"),EStoryRead::NewParent,true,TEXT("newest parent")}, // the parent of the youngest living child
        {TEXT("newest-pair"),EStoryRead::NewPair,true,TEXT("newest pair")},       // the latest pairing memory of a living pair
        {TEXT("best-connected"),EStoryRead::Ties,true,TEXT("best connected")},    // stored ties held plus held toward them
        {TEXT("loneliest"),EStoryRead::Lonely,true,TEXT("loneliest adult"),TEXT("company")}, // fewest ties, then the need fullest
        {TEXT("oldest"),EStoryRead::Oldest,true,TEXT("oldest living")},
        {TEXT("house-head"),EStoryRead::HouseHead,true,TEXT("head of the leading house")}, // its founder if living, else its most regarded
        {TEXT("mightiest"),EStoryRead::Stat,true,TEXT("strongest"),nullptr,TEXT("might")},   // the highest Might now (the stat sheet)
        {TEXT("sharpest"),EStoryRead::Stat,true,TEXT("sharpest wits"),nullptr,TEXT("wits")}, // the highest Wits now
        {TEXT("most-skilled"),EStoryRead::Skilled,true,TEXT("most skilled at their calling")}, // the highest skill in their calling's trade
        {TEXT("worn"),EStoryRead::Worn,true,TEXT("worn or wounded")}, // the most points a stat now lies below inborn (any stat)
        {TEXT("most-warlike"),EStoryRead::Soul,true,TEXT("most warlike"),nullptr,nullptr,int8(ESoulAxis::War)},
        {TEXT("most-peaceful"),EStoryRead::Soul,false,TEXT("most peaceful"),nullptr,nullptr,int8(ESoulAxis::War)},
        {TEXT("most-vengeful"),EStoryRead::Soul,true,TEXT("most vengeful"),nullptr,nullptr,int8(ESoulAxis::Veng)},
        {TEXT("most-good"),EStoryRead::Soul,true,TEXT("most good"),nullptr,nullptr,int8(ESoulAxis::Good)},
        {TEXT("most-corrupt"),EStoryRead::Soul,false,TEXT("most corrupt"),nullptr,nullptr,int8(ESoulAxis::Pure)},
        {TEXT("unlike"),EStoryRead::Unlike,true,TEXT("least like their village")}}; // the largest distance of a soul from the village's mean soul
    float StoriesU=360;             // the stories panel's width, design units
    float StoryHeadU=15,StoryLineU=13,StoryRowU=40; // stories and circles panel rows: heading and fact text heights, row height
    float CircleRowU=56;            // a circles panel row: heading, mood and leanings, calling and stat
    // Circles: groups read from stored ties. An edge joins two living people of a village who each regard the other at or above
    // the simulation's "close" word (folk-ties.json words.close), kinship base included; its weight is the weaker regard.
    // Communities by weighted label propagation (Raghavan, Albert and Kumara 2007) in id order, ties to the lowest label,
    // each label split into its connected parts. A part is a circle when it has at least CircleMinPeople people from at least
    // CircleMinHouseholds households; everyone else is on their own.
    int CircleMinPeople=3,CircleMinHouseholds=2;
    int CircleRounds=50;            // label propagation passes at most (it settles in a few)
    double CircleBlobShare=.6;      // a circle holding more than this share of the living is reported as one blob
    // Identity across rebuilds: a circle that keeps more than half of an old circle's members (the largest overlap first)
    // keeps its id and colour. Events: a part holding at least CircleEventShare of a circle's members and CircleEventPeople people.
    double CircleEventShare=.25;int CircleEventPeople=2;
    int CircleHistory=64;           // circle events kept for the stories (newest last)
    float CirclesU=380;             // the circles panel's width, design units
    float CircleHaloU=3.2f;         // the soft ring round each member, design units past the disc
    float CircleEdgeU=1.2f;float CircleEdgeAlpha=.32f,FocusEdgeU=2.2f,FocusEdgeAlpha=.9f; // close ties inside a circle under the discs; a shown circle's
    int FeudLines=3,FeudMin=2;      // the strongest cold pairs of circles drawn (at least FeudMin grudges between them)
    float FeudU=2.4f,FeudDashU=10;  // feud line width and dash length
    FColor Feud{120,170,255},Alone{110,110,118}; // circles past the Tints-1 largest share Plain ("other circles")
    float CoveredAlpha=.3f;         // a disc reaching under a panel is drawn this faint; one whose centre is under a panel is not drawn
    // Today in the village: the latest day's events counted by kind, in HappeningOrder, in these words (EFolkEvent order).
    const TCHAR* KindWords[EventKinds]{TEXT("born"),TEXT("died"),TEXT("discoveries"),TEXT("lessons"),TEXT("things made"),TEXT("god acts"),
        TEXT("gifts"),TEXT("refusals"),TEXT("taken in"),TEXT("injuries"),TEXT("fell ill"),TEXT("recovered"),TEXT("thefts"),TEXT("bonds"),
        TEXT("grudges"),TEXT("inheritances"),TEXT("pairs"),TEXT("visits")};
    int HeadlineDeaths=2;           // deaths named (name, age, cause) at most
    float CaptionU=17;              // a film's caption line, text height
    FColor NeedBar{150,160,180},NeedPressing{255,170,60},WakeTick{255,255,255};
    // The self. Esteem: the esteem part of a warm regard line is a pale core along it, as wide as esteem's share of the regard.
    FColor Esteem{255,246,205};
    float EsteemMinU=.8f;           // a core is at least this wide when there is any esteem
    int CardEsteemers=3;            // the people who esteem the selected person most, listed on the card
    int CardWhy=3;                  // stats lowered by a mark explained under the sheet at most (the costliest first)
    // Colour by a stat (N picks which): a diverging scale around the stat row's points at a multiplier of 1 (folk-stats.json
    // points, 10 today), cut at these offsets in points: below -2, -2 to -1, 0, +1 to +2, +3 and up.
    int StatCuts[ScaleStops-1]{-2,0,1,3};
    FColor StatScale[ScaleStops]{{178,24,43},{239,138,98},{235,235,235},{103,169,207},{33,102,172}};
    // Souls: the ten SoulSketcher axes, signed thousandths, +1000 at the pos pole. Colour by a soul axis (K picks which) is the
    // stat colour's path with its own cuts: a diverging scale around zero, the neg pole purple and the pos pole green, these
    // the lower edges of the steps above the first (below -300, -300 to -76, -75 to 75, 76 to 300, 301 and up).
    int SoulCuts[ScaleStops-1]{-300,-75,76,301};
    FColor SoulScale[ScaleStops]{{118,42,131},{194,165,207},{235,235,235},{166,219,160},{27,120,55}};
    int SoulNeutral=50;             // a village mean within this of zero leans to neither pole
    int CardLeanings=3;             // the strongest leanings named under the name, largest magnitude first
    float SoulRowU=13,SoulBarU=84;  // the card's soul sheet: a row's height (pole word, bar, pole word, number) and the bar's width
    FColor SoulMark{255,255,255},SoulBand{110,130,165},SoulMean{255,214,150}; // where they sit; the village's middle half; its mean
    int SoulGroups=3,SoulHouseMin=3;// circles and houses listed as leaning furthest from the village; a house counts with this many living
    double SoulUniformRms=577.35;   // rms distance per axis of souls spread evenly over -1000..1000 (1000 / sqrt 3): alikeness 0
    float AlikeCuts[3]{.7f,.5f,.3f};// alikeness at least these reads very alike, alike, mixed; below them, very mixed
    int SoulTraceDays=730;          // daily samples of the village's mean soul kept while watching (the oldest drop)
    float SoulPanelU=430,SoulPanelRowU=33,SoulTraceU=96; // the village soul panel: width, a row's height, a trace's width
    float SoulTraceMinSpan=20;      // a trace spans at least this many soul points from top to bottom, so a still village draws flat
    int KindredShown=4;             // kindred lines: to the nearest souls and to the furthest, this many each
    FColor KinNear{90,230,200},KinFar{250,120,90};
    float KinU=2.4f;                // kindred line width
    // A village's history (Z): counted after every local day the view lives, from the village's own counters (births,
    // deaths by cause), the day's events (answers to asks, takings), and its records (living, MoodOf, beds, pantries).
    float HistoryU=470,HistoryRowU=46,HistoryChartU=250; // panel width, a chart row's height, a chart's width (design units)
    int HistoryDays=40000;          // daily rows kept while watching (the oldest drop past this; about 1,000 local years at 37 days)
    FColor HistoryInk{235,220,170},HistoryBar{150,170,190},HistoryGift{255,120,200};
    // The death causes' colours on the stacked deaths chart, EDeath order: starved, exposure, age, mishap, taken, injury, wear, sickness.
    FColor DeathInk[int(EDeath::Count)]{{230,80,60},{120,170,240},{200,200,200},{240,190,80},{170,110,230},{240,130,160},{150,150,110},{120,210,120}};
    // All villages at a glance (T): a table of the planet's villages by a measure, the villages coloured by it on the planet.
    float TableU=560,TableRowU=19;  // table width and row height (design units)
    double TableRefreshSeconds=.5;  // at the fast rates the table is counted again at most this often (it says the day it shows)
    float DotU=7;                   // a village's dot on the planet, radius in design units
    // Each measure's colour steps (FFolkVillageRow::Value), lowest first; the colours run from StatScale (people, mood,
    // alikeness) or a red ramp (starvation, without a bed); soul means use SoulCuts and SoulScale.
    double TableCuts[6][ScaleStops-1]{{100,200,400,800},{5,15,30,60},{-15,-5,5,15},{.05,.15,.3,.5},{0,0,0,0},{.3,.38,.46,.54}};
    FColor StarveScale[ScaleStops]{{70,90,80},{170,160,90},{230,150,60},{220,80,50},{150,20,30}};
};
inline constexpr FFolkNearLaw FolkNearLaw{};
// What the circle's colour shows: nothing, house (line of descent), what they are doing, unfed days.
// Standing: how regarded each is in the village; Regard: how each regards the selected person (offered while one is);
// HouseRegard: how each who holds a stored tie toward the shown house regards it (offered while a house is shown).
// Stat: each person's points now in one stat of the sheet (N steps through them).
// Soul: each person's stored soul on one axis (K steps through the ten), on the stat colour's path.
enum class EFolkTint:uint8 { None,House,Doing,Hunger,Standing,Regard,HouseRegard,Mood,Circle,Stat,Soul,Count };
// What the lines from the selected person show: family, regard, both, or the memories they still feel.
// Kindred: to the souls nearest theirs and the furthest (distance over the ten axes).
enum class EFolkLines:uint8 { Family,Regard,Both,Memory,Kindred,Count };
// The label of a person on screen, through the simulation's name function (FolkNames.h): "Mira Velkwick #6602", or the bare
// name without the id where there is no room. A house by its name ("Velkwick"). Words only: nothing that places, picks or
// decides reads them.
FString FolkLabel(const FFolkMap& M,const FSettlement& V,int32 Id,bool WithId=true);
FString FolkHouseLabel(const FFolkMap& M,const FSettlement& V,int32 Founder);
// A trade's word ("brewer"), as the calling names it; "worker" for a trade no study names.
FString FolkTradeWord(int Trade);
// Whether a memory row records an esteem deed: some tie event row for its event and holder moves esteem toward the other person.
bool FolkEsteemMemory(const FFolkRules& R,int MemoryRow);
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
// The selected person's mind, read from stored state only; rebuilt when the person or the day changes. Needs: every row
// of folk-needs.json with its level against the level that wakes a decision, the pressing first. Felt: the memories they
// still feel, strongest first. Lines: one per living person a felt memory is about (the strongest about them).
struct FFolkRecall
{
    struct FNeed{int Row=-1,Level=0,Wake=0;bool Pressing=false,Shown=false;}; // Shown: the needs file marks the row felt
    struct FItem{FFolkMemory Memory;int Felt=0;int16 Slot=-1;bool Person=false;}; // Person: about a person (living if Slot >= 0)
    const FFolkMap* Map=nullptr;
    int Village=-1,Slot=-1,Day=-1,Stored=-1;
    int32 Id=0;
    int Mood=0;
    TArray<FNeed> Needs;
    TArray<FItem> Felt;
    TArray<int> Lines;  // indices into Felt
    int AboutDead=0;    // felt memories about someone who has died: listed, no line
    TArray<FFolkStat> Sheet; // the stat sheet (FolkSheet), in folk-stats.json order
    TArray<FString> Why;     // per stat: the costly mark in the simulation's words (FolkStatWhy), "" when now equals inborn
    FString Calling;         // FolkCalling, "" before the first rank
    FString MoodWord;        // FolkMoodWord of Mood
    // The soul sheet: the stored soul by axis. Inborn and Moved stay empty until the simulation stores an inborn soul and
    // what moved it; the card draws a second mark and a line of words for them when they are there.
    struct FSoulRow{int Axis=0;int16 Now=0,Inborn=0;bool HasInborn=false;FString Moved;};
    TArray<FSoulRow> Soul;
    TArray<int> Leanings;    // axes by magnitude, largest first (of equals the lower axis), CardLeanings of them
    double Ms=0;
};
// A village's souls, read from the stored souls of its living: per axis the mean, the spread (standard deviation), the
// middle half (lower and upper quartile by nearest rank: sorted[(n-1)/4], sorted[3(n-1)/4]) and the range; how alike it is
// (1 - rms distance from the mean per axis / SoulUniformRms); the circles (their first leaning, from FFolkCircle) and houses
// (SoulHouseMin living or more: the axis whose members' mean differs most from the village's) leaning furthest.
// Built when the village, its day, its living, a god act or its circles change.
struct FFolkSoulVillage
{
    struct FGroup{int32 Id=0;int Size=0,Axis=-1;double By=0;int16 Hub=-1;}; // a circle's id and hub, or a house's founder
    const FFolkMap* Map=nullptr;
    int Village=-1,Day=-1,Living=-1,Applied=-1,CircleBuilds=-1,Count=0;
    double Mean[SoulAxes]{},Spread[SoulAxes]{};
    int16 Q1[SoulAxes]{},Q3[SoulAxes]{},Lo[SoulAxes]{},Hi[SoulAxes]{};
    double Rms=0,Alike=0;
    TArray<FGroup> Circles,Houses; // furthest first (of equals the lower id), SoulGroups of each
    int Builds=0;double Ms=0;
};
// The village's mean soul sampled once a day while a god watches, from the day watching started. The view's only: nothing
// is written to the simulation or the save. Starts again when the village (or the map) changes.
struct FFolkSoulTrace
{
    struct FSample{int Day=0,Living=0;int64 Sum[SoulAxes]{};double Mean[SoulAxes]{};};
    const FFolkMap* Map=nullptr;
    int Village=-1,Since=-1,Dropped=0; // the day watching started; samples dropped past SoulTraceDays
    TArray<FSample> Samples;
};
// A village's history while a god watches: one row per local day the view lived (FFolkHistory::Count after each
// FFolkMap::Advance of one day), from the day watching began. Flows come from the village's own counters (births, deaths by
// cause: differences of FSettlement::Births and Deaths) and from that day's events (FSettlement::DayEvents); states are read
// from the records at the day's end. Nothing is estimated or smoothed. The view's only: nothing is written to the simulation.
struct FFolkDayCount
{
    int32 Day=0;
    int Living=0,Births=0,Deaths[int(EDeath::Count)]{};
    int Given=0,Refused=0,TakenIn=0,Taken=0; // answers to asks (a gift, a refusal, an orphan taken in), and takings
    float GivenFood=0,TakenFood=0;           // food units moved by gifts and by takings
    int64 Mood=0;                            // the sum of MoodOf over the living
    double Unbedded=0;                       // the living without a bed: by household from each person's Cover, or the village's beds against its living
    double Pantry=0,Granary=0;               // food units in the living's own pantries, and in the village granary
    float Hungry=0;                          // the village's unfed share that day (FSettlement::Hungry)
    int Missed=0;                            // days that passed before this row without a row of their own (0 when every day is counted)
};
struct FFolkHistory
{
    const FFolkMap* Map=nullptr;
    int Village=-1,Since=-1,Dropped=0; // the day watching began; rows dropped past HistoryDays
    int64 Missed=0;                    // days that passed without being counted (the proof requires 0)
    int Births=0,Deaths[int(EDeath::Count)]{}; // the village's counters at the last row
    TArray<FFolkDayCount> Days;        // the first row is the day watching began (its flows 0)
    double Ms=0;                       // the last row's cost
};
// One local year of a history: flows summed, states averaged over the counted days, with their lowest and highest day.
struct FFolkYear
{
    int Year=0,First=0,Last=0,Days=0;  // local year (Day / DaysPerYear), its first and last counted day, days counted
    int Births=0,Deaths[int(EDeath::Count)]{},Given=0,Refused=0,TakenIn=0,Taken=0,Missed=0;
    float TakenFood=0,GivenFood=0;
    double Living=0,LivingLo=0,LivingHi=0,Mood=0,Unbedded=0,PantryPerHead=0,GranaryPerHead=0,Hungry=0; // means of the days' values
    int DeathsAll() const{int N=0;for(const int D:Deaths)N+=D;return N;}
};
// All villages at a glance: one row per village, the measures counted from records when the table is built.
enum class EFolkMeasure:uint8 { People,Starved,Mood,Unbedded,Soul,Alike,Count };
struct FFolkVillageRow
{
    int Village=-1,Living=0,Starved=0; // starved: deaths of hunger in the ledger over the last local year
    double StarvedPer1000=0,Mood=0,Unbedded=0,SoulMean[SoulAxes]{},Alike=0;
    double Value(EFolkMeasure Measure,int Axis) const;
};
struct FFolkVillageTable
{
    const FFolkMap* Map=nullptr;
    int Day=-1,Applied=-1;
    TArray<FFolkVillageRow> Rows;      // village order
    TArray<int> Order;                 // indices into Rows by the chosen measure, highest first (Ascending: lowest first); ties to the lower village
    EFolkMeasure Measure=EFolkMeasure::Starved;int Axis=0;bool Ascending=false;
    double Ms=0;
};
// Kindred: the living whose souls lie nearest the selected person's, and furthest, by distance over the ten axes (root of the
// summed squared differences, thousandths; of equals the lower slot). Built when the person, the day or the living change.
struct FFolkKindred
{
    struct FLine{int16 To=-1;int Dist=0;bool Far=false;};
    const FFolkMap* Map=nullptr;
    int Village=-1,Slot=-1,Day=-1,Living=-1;
    int32 Id=0;
    TArray<FLine> Lines; // nearest first, then furthest first
    int Builds=0;double Ms=0;
};
// Circles read from stored ties (FolkNearLaw: CircleMinPeople and the rest). Built when the village, its day, its tie list, a
// god act or the living change, never per frame. Slots index the village's folk; ids keep identity across days.
enum class ECircleEvent:uint8 { Split,Merged,New,Ended,Count };
struct FFolkCircle
{
    int32 Id=0;int Hue=0,Since=0;        // id kept across days, colour index, first day seen
    TArray<int16> Members;               // slots, by id
    TArray<int32> Ids;                   // member ids, sorted
    int16 Hub=-1;int64 HubIn=0;          // the member the others in the circle hold the most close regard toward, and that sum
    int Houses=0,Households=0,Edges=0;   // distinct houses, households, close ties inside
    double Mood=0;                       // mean MoodOf
    int Lean[2]{-1,-1};double LeanBy[2]{}; // the two soul axes where the members' mean differs most from the village's, and by how much
    int16 Hungry=-1;int Unfed=0;         // the hungriest member of the household with the most unfed days inside the circle, and those days
    int Calling=-1,CallingCount=0;       // the commonest calling's trade among members with a calling (of equals the lowest trade), how many
    int Stat=-1;double StatMean=0,StatBy=0; // the stat whose members' mean points now differ most from the village's, that mean, and by how much
    FVector2D Centre=FVector2D::ZeroVector; // mean of the members' places on the ground (metres), as last drawn
};
struct FFolkCircleEvent {ECircleEvent Kind=ECircleEvent::New;int Day=0;int32 Circle=0;TArray<int32,TInlineAllocator<4>> Parts;int Size=0;};
struct FFolkCircleLink {int A=0,B=0;int Warm=0,Cold=0;int64 WarmSum=0,ColdSum=0;}; // circle indices, A<B; directed ties across
struct FFolkCircles
{
    const FFolkMap* Map=nullptr;
    int Village=-1,Day=-1,Ties=-1,Applied=-1,Living=-1;
    TArray<FFolkCircle> List;            // largest first
    TArray<int16> Of;                    // circle index by slot, -1 on their own
    struct FEdge {int16 A,B;int16 AB,BA;}; // slots A<B and each one's regard toward the other
    TArray<FEdge> Edges;
    TArray<int> Close;                   // close ties (edges) by slot
    int Alone=0,Candidates=0,Rounds=0;
    bool Blob=false;                     // the largest circle holds more than CircleBlobShare of the living
    TArray<FFolkCircleLink> Links;       // pairs of circles with any warm or cold tie across
    TArray<FFolkCircleEvent> Events;     // events of the latest day built
    TArray<FFolkCircleEvent> History;    // the last CircleHistory events
    int32 NextId=1;
    int Builds=0;double Ms=0;
    int Find(int32 Id) const{return List.IndexOfByPredicate([&](const FFolkCircle& C){return C.Id==Id;});}
};
// Stories to watch: one person per row of FolkNearLaw.Stories that someone fits, with the fact in words. Rebuilt when the
// village, its day, its memories, its ties or a god act change, not every frame.
struct FFolkStory {int Row=-1;int16 Slot=-1;int32 Id=0;int64 Value=0;bool Again=false;FString Line;}; // Again: listed above too (nobody else fit)
struct FFolkStories
{
    const FFolkMap* Map=nullptr;
    int Village=-1,Day=-1,Memories=-1,Ties=-1,Applied=-1,Living=-1;
    TArray<FFolkStory> List;
    int Builds=0;double Ms=0;
};
// Today in the village: the latest day's events by kind, the first deaths named, and a running total since the day rate was
// raised (the days added while the rate stayed above the slowest).
struct FFolkHeadline
{
    const FFolkMap* Map=nullptr;
    int Village=-1,Day=-1;
    int Count[FFolkNearLaw::EventKinds]{};
    TArray<FFolkEvent> Deaths;     // the day's first HeadlineDeaths deaths
    int64 Run[FFolkNearLaw::EventKinds]{};
    int RunFrom=-1,RunDays=0;      // the first day counted in the run (-1: no run), days counted
    int Taken=0;bool InRun=false;  // events of the day already counted; whether the day belongs to the run
    uint8 RunRate=0;               // the fastest rate of the run
    bool Raised=false;             // the rate is above the slowest now
};
// A watched person's days: every event of each latest day that names them, from the day they were selected, newest first.
// Kept by the view, not saved; it starts again when another person is selected.
struct FFolkLog
{
    const FFolkMap* Map=nullptr;
    int Village=-1,Since=-1,LastDay=-1,Missed=0,Taken=0; // the first day watched, the latest read, days that turned unread, events of the latest read
    int32 Id=0;
    TArray<FFolkEvent> Events;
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
// The selected person's regard web, read from the village's tie list: whom they hold a stored tie toward and who holds
// one toward them, each with the regard the simulation reads (base plus stored, faded to today). Rebuilt when the
// person, the day or the tie list changes.
struct FFolkWeb
{
    struct FLine{int32 To=-1;int16 Regard=0,Esteem=0;bool Theirs=false;}; // Theirs: To holds it toward the selected person; Esteem: the tie's esteem part (FFolkMap::Esteem)
    // Those who esteem the selected person most (largest esteem first, of equals the lowest slot), with the deed in the
    // words of the one esteemed: their strongest felt memory about the selected person whose row is an esteem row (a tie
    // event row with esteem for that event and holder), "" when no such memory is held.
    struct FEsteemer{int16 Slot=-1;int Esteem=0;FString Deed;};
    TArray<FEsteemer> Esteemers;
    const FFolkMap* Map=nullptr;
    int Village=-1,Slot=-1,Day=-1,TieCount=-1,Applied=-1;
    int32 Id=0;
    TArray<FLine> Lines;
    int Warm=0,Cold=0;          // others regarding them warmly, coldly (through a stored tie)
    int Standing=0,Rank=0,Count=0; // standing, place in the village (1 = most regarded), living
    int32 God=0;int Belief=0;   // the god they believe in (regard at least the ties file's Believe), 0 none
    double Ms=0;                // the rebuild's cost
};
// One house of a village as ranked: the sum of its living members' standing (FFolkMap::HouseStanding), its living, and its
// most regarded living member (of equals, the lowest slot).
struct FFolkHouseRow {int32 House=0;int64 Standing=0;int Living=0;int16 Top=-1;};
// The selected person's house as a family tree, from stored links only: the living whose House it is, the dead of the
// village's ledger whose House it is, and the living partners of its living members who belong to another house (Outside).
// Each node's tree parent is its parent in the house (the mother if she is of the house, else the father); its row is its
// generation below the founder (or below the oldest known member of a line whose parent is not of the house). Rebuilt
// when the person, the day, the tie list or a god act changes.
struct FFolkTree
{
    struct FNode
    {
        int32 Id=0,House=0,Mother=0,Father=0;
        bool ByFather=true; // the kind takes its house from the father (else the mother)
        int16 Slot=-1;      // living: village slot
        int32 Row=-1;       // dead: index in the village's ledger (V.Dead)
        bool Outside=false; // a living partner from another house
        int Gen=0,Parent=-1;// generation; the tree parent's node, -1 for none shown
        int Beside=-1;      // Outside: the member's node they partner
        double X=0;         // place in its row, in neighbour gaps from the tree's left
    };
    struct FJoin {int A=-1,B=-1;bool Partner=false;}; // A is a parent of B, or A and B are partners
    const FFolkMap* Map=nullptr;
    int Village=-1,Slot=-1,Day=-1,TieCount=-1,Applied=-1,StandingDay=-1;
    int32 Id=0,House=0;
    TArray<FNode> Nodes;
    TArray<FJoin> Joins;
    TArray<TPair<int16,int16>> Descent; // every living parent and living child of the house, by slot (the ground's lines)
    int Members=0,Living=0,Dead=0,Hidden=0,Generations=0,Width=0; // members in all, living, dead in the ledger, members not drawn, rows, gaps across
    int32 Founder=0;int16 FounderSlot=-1;int32 FounderRow=-1; // founder id; their slot if living or ledger row if dead
    int64 Standing=0;int Rank=0,Houses=0; // the house's standing, its place among the village's houses (1 = most), houses with living
    int Warm=0,Cold=0;                    // people holding warm, cold regard toward the house (through a stored tie)
    TArray<TPair<int32,int>> Resents,ResentedBy; // houses its members resent and houses whose members resent it, with how many
    TArray<int16,TInlineAllocator<16>> Heirs; // who inherits from the selected person now, by the simulation's own rule (FFolkMap::Heirs)
    bool HeirRows=true;                   // the ties file has heir rows (none: everything goes to the granary)
    double Ms=0;
    int Find(int32 NodeId) const{return Nodes.IndexOfByPredicate([&](const FNode& N){return N.Id==NodeId&&!N.Outside;});}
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
    TArray<FFolkHouseRow> Houses;      // house colour groups, ranked by standing (the leading houses list)
    TArray<FFolkNearDisc> Discs; // the last drawn frame's discs, far first; a click picks from these
    FFolkFamily Kin;             // the selected person's family as last drawn
    FFolkWeb Web;                // the selected person's regard web as last drawn
    FFolkTree Tree;              // the shown house as last drawn
    FFolkRecall Recall;          // the selected person's mind as last read
    FFolkStories Stories;        // stories to watch as last built
    FFolkCircles Circles;        // circles read from ties as last built
    FFolkSoulVillage Soul;       // the village's souls as last built
    FFolkSoulTrace Trace;        // the village's mean soul by day since watching started
    FFolkHistory History;        // the village's days since watching started
    FFolkVillageTable Table;     // all villages at a glance, as last counted
    FFolkKindred Kindred;        // the selected person's nearest and furthest souls as last built
    TArray<FBox2D> Covers;       // screen pixels covered by panels in the last drawn frame (discs under them fade)
    struct FCircleRow {FBox2D Row,Hub;int Circle=-1;};
    TArray<FCircleRow> CircleRows; // the circles panel's rows as last drawn (design units)
    int32 CircleFocus=0;         // a circle shown from its panel row (id): its ties alone are drawn, everyone else faint
    FFolkHeadline Headline;      // today in the village
    FFolkLog Log;                // the selected person's days since they were selected
    TArray<TPair<FBox2D,int16>> StoryRows; // the stories panel's rows as last drawn (design units), by slot
    FBox2D StoryBox=FBox2D(ForceInit);     // the stories panel as last drawn (design units), invalid while closed
    // The tree panel as last drawn, in design units (Unit pixels each): the panel, each node's centre, the node radius.
    FBox2D TreeBox=FBox2D(ForceInit);TArray<FVector2D> TreeAt;float TreeRadius=0,TreeUnit=1;
    TArray<TPair<FBox2D,int32>> HouseRows; // the leading houses list's rows as last drawn (design units), by house
    TArray<uint8> Holds;         // HouseRegard: by slot, whether they hold a stored tie toward the house
    // The colour modes' values by slot: standing, or regard toward the selected person (Shaded says for whom and when).
    TArray<int16> Value;
    int32 ShadedFor=-1;int ShadedDay=-1;EFolkTint ShadedTint=EFolkTint::None;int ShadedTies=-1;
    int16 Top=0,Bottom=0;        // the village's highest and lowest standing at the last shading
    int16 CloseAt=0,ResentAt=0;  // the ties file's close and resent words, for the regard mode's dot and bar
    TArray<int16> Leading;       // the village's leaders list at the last shading
    // Things happening, from the village's every event of the latest day turn (LatestDayEvents). Each new event joins the
    // queue in HappeningOrder; it leaves as a mark if every person it names stands on screen (Shown), or is counted as out
    // of view (Unseen) or naming nobody the view can place (Nobody). Events still waiting when the next day's events land
    // are counted as Dropped. Every event is one of these exactly once, or still waiting.
    enum class EHeard:uint8 {Shown,Unseen,Nobody,Dropped};
    struct FHappening{FFolkEvent E;int32 Ids[2]{0,0};int16 Slots[2]{-1,-1};FVector2D At[2];int Count=0;double Born=0;FString Text;};
    struct FHeard{FFolkEvent E;EHeard Outcome=EHeard::Shown;};
    TArray<FHappening> Happenings;
    TMap<int32,FVector2D> Gone;  // where those whose circle the last replan removed stood (the dead), by id
    TArray<FHeard> LastHeard;    // what became of each event that left the queue (or was dropped) in the last Listen
    TArray<FFolkEvent> Arrived;  // the events the last Listen took from the latest day
    TArray<FHappening> Queue;    // waiting, in the order they will leave
    int HeardDay=-1,HeardTaken=0,HeardVillage=-1; // the latest day read (its DayEventsDay) and how many of its events
    const FFolkMap* HeardMap=nullptr;
    double NextRelease=0;
    // Since the visit: events taken from the day lists; marks made; out of view; naming nobody; dropped while waiting.
    int64 Taken=0,Shown=0,Unseen=0,Nobody=0,Dropped=0;
    double Clock=0;              // real seconds this view has ticked
    FFolkNearEye Eye;bool Eyed=false; // the last camera Screen was given
    // Takes new events from the village's latest day into the queue (before the step that may remove the dead, so they
    // are placed where they stood), lets the next leave as marks, drops marks whose time is up. Seen: a ground point is on screen.
    void Listen(const FFolkMap& M,int Village,TFunctionRef<bool(FVector2D)> Seen);
    // The colour modes' values for this mode, person and day (cheap when nothing changed).
    void Shade(const FFolkMap& M,EFolkTint Mode,int Selected);
    // The colour step of a value in the shading mode: the highest step K whose Edge(K) it reaches. Standing: equal steps
    // from the lowest to the highest standing; regard: resent, cool, neutral, warm, close by the ties file's words.
    int Band(int Value) const;
    int Edge(int K) const;
    // The selected person's regard web.
    static void Webs(const FFolkMap& M,int Village,int Slot,FFolkWeb& Out);
    // Whether the colour shows a diverging regard (toward the selected person or the shown house).
    bool Diverging() const{return ShadedTint==EFolkTint::Regard||ShadedTint==EFolkTint::HouseRegard;}
    static bool Valued(EFolkTint T){return T==EFolkTint::Standing||T==EFolkTint::Regard||T==EFolkTint::HouseRegard||T==EFolkTint::Mood||Sheeted(T);} // a value per circle
    static bool Sheeted(EFolkTint T){return T==EFolkTint::Stat||T==EFolkTint::Soul;} // one row of a sheet: a stat or a soul axis, one path
    int StatPick=0;                       // the stat colour by stat shows (folk-stats.json row)
    int SoulPick=0;                       // the axis colour by soul shows (ESoulAxis order)
    int16 StatMid=10;                     // that row's points at a multiplier of 1, at the last shading
    int16 MoodEdge[FFolkNearLaw::ScaleStops]{}; // the mood steps' lower edges at the last shading (from MoodCuts and the mood scale)
    // The selected person's mind, read from stored state: MoodOf, each need row's level, the memories still felt.
    static void Recalls(const FFolkMap& M,int Village,int Slot,FFolkRecall& Out);
    // The village's houses with living members, ranked by standing (then living, then founder id).
    static void RankHouses(const FFolkMap& M,const FSettlement& V,TArray<FFolkHouseRow>& Out);
    // The selected person's house as a tree, its ground lines and its card.
    static void Trees(const FFolkMap& M,int Village,int Slot,FFolkTree& Out);
    // Where each node of the tree stands in a panel (design units), and the node radius there.
    static void PlaceTree(const FFolkTree& Tree,FBox2D Panel,TArray<FVector2D>& At,float& Radius,float Zoom=1,double Centre=.5,float* OutGap=nullptr,float* OutLeft=nullptr);
    double DrawParts[5]{};               // CPU ms of the last drawing: reading (tree, mind), circles and lines, marks tags card, house panel, legend
    float TreeGap=0,TreeLeft=0;            // the drawn tree's gap between neighbours and its left end, design units
    float TreeZoom=1;double TreeCentre=.5; // the tree panel's zoom (1 fits it) and the share of its width at the panel's middle
    int32 TreeZoomHouse=0;                 // the house that zoom belongs to
    // The node under a point of the panel, -1 for none.
    static int PickTree(TConstArrayView<FVector2D> At,float Radius,FVector2D P);
    // The words pointing at a node shows: for the dead, born, died and what they died of, from their ledger row.
    static FString TreeWords(const FFolkMap& M,const FSettlement& V,const FFolkTree& Tree,int Node);
    // A box moved down by Step until it overlaps none of Placed (at most Tries steps).
    static FBox2D Clear(TConstArrayView<FBox2D> Placed,FBox2D Box,float Step,int Tries=12);
    // A box moved up or down in Step rows, nearest first, until it overlaps none of Placed; always ends clear.
    static FBox2D Settle(TConstArrayView<FBox2D> Placed,FBox2D Box,float Step);
    // Stories to watch for a village (Household: the view's household key by slot; empty for one each).
    static void Story(const FFolkMap& M,int Village,TConstArrayView<int32> Household,FFolkStories& Out,const FFolkCircles* Circles=nullptr);
    // Circles of a village from its tie lists; Out's previous circles (same village) give the ids and the day's events.
    static void Circle(const FFolkMap& M,int Village,TConstArrayView<int32> Household,FFolkCircles& Out);
    // A village's souls (Circles: its circles as built, for their leanings; may be null).
    static void Souls(const FFolkMap& M,int Village,const FFolkCircles* Circles,FFolkSoulVillage& Out);
    // Samples the village's mean soul if the day turned since the last sample; starts again for another village. True if sampled.
    static bool TraceSouls(const FFolkMap& M,int Village,FFolkSoulTrace& Trace);
    // The selected person's nearest and furthest souls.
    static void Kindreds(const FFolkMap& M,int Village,int Slot,FFolkKindred& Out);
    // Words for a village mean on an axis ("leans Peaceful, 120 of 1000", "leans neither way, 30") and for alikeness.
    static FString LeanWords(int Axis,double Mean);
    static const TCHAR* AlikeWord(double Alike);
    // History: adds the row of the map's current day if the day turned since the last row (a new village or map starts again;
    // days that passed uncounted are added to Missed). True if a row was added.
    static bool CountDay(const FFolkMap& M,int Village,FFolkHistory& History);
    static void Years(const FFolkHistory& History,int DaysPerYear,TArray<FFolkYear>& Out);
    // The villages table, every village's row, sorted by the measure.
    static void Villages(const FFolkMap& M,EFolkMeasure Measure,int Axis,bool Ascending,FFolkVillageTable& Out);
    static void SortVillages(FFolkVillageTable& Table);
    static int MeasureBand(EFolkMeasure Measure,double Value); // 0..ScaleStops-1 by FolkNearLaw.TableCuts (soul: SoulCuts)
    static FColor MeasureColour(EFolkMeasure Measure,double Value);
    static const TCHAR* MeasureName(EFolkMeasure Measure);
    // Today in the village, read again when the day list changes; Rate: the village's day rate step (0 slowest).
    static void Headlines(const FFolkMap& M,int Village,uint8 Rate,FFolkHeadline& H);
    static FString HeadlineWords(const FFolkMap& M,const FSettlement& V,const FFolkHeadline& H,bool Running);
    // The watched person's days: read the latest day list when it changes; a new person starts again.
    static void Logs(const FFolkMap& M,int Village,int Slot,FFolkLog& Log);
    static bool Involves(const FFolkEvent& E,int32 Id); // the event names this person (Named)
    // Who an event names, by id: up to two people. Birth names the child and its mother; Act none (it touches the village).
    static int Named(const FFolkEvent& E,int32 Ids[2]);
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
// What one painting drew: lines from the selected person (family and regard), leader pips, close and resent marks.
// Descent: parent-to-child lines of the shown house; Founder: its founder's mark; SelectedPip: where the selected person's
// leader pip went (above their selection ring), if they lead.
struct FFolkNearPainted {int Lines=0,Family=0,Regard=0,Memory=0,Kindred=0,Pips=0,Extremes=0,Descent=0,Founder=0,Rings=0,CircleEdges=0,Hidden=0,Faded=0;TArray<TPair<int32,float>> Cores;bool SelectedLeads=false;FVector2D SelectedPip=FVector2D::ZeroVector;};
// Lines says what the selected person's lines show; Web is their regard web (lines and colour modes need it); Tree is the
// shown house (its rings, descent lines and founder show whatever the lines show).
int PaintFolkNear(Illumination::FBrush& Brush,float Unit,FVector2D Size,const FFolkNear& Near,const FFolkFamily* Family,int Hover,
    EFolkLines Lines=EFolkLines::Family,const FFolkWeb* Web=nullptr,FFolkNearPainted* Out=nullptr,const FFolkTree* Tree=nullptr);
// The colour a person's circle has now (the tree's living nodes wear it too).
FColor FolkDiscColour(const FFolkNear& Near,int Slot);
FColor FolkCircleColour(int Hue); // a circle's colour index: its own up to Tints-1, then the shared "other circles" colour
// The tree in its panel (design units): joins, then nodes; the selected person highlighted, the hovered node outlined.
// Returns the nodes painted.
int PaintFolkTree(Illumination::FBrush& Brush,const FFolkNear& Near,const FFolkTree& Tree,TConstArrayView<FVector2D> At,float Radius,int Hover);
// The marks of things happening through this camera: a ring at each person, a line between two, fading out; Labels gets
// where each mark's words go (design units). Returns the marks painted (a mark with someone behind the camera is not).
struct FFolkNearLabel {FVector2D At;const FString* Text=nullptr;float Fade=1;};
int PaintHappenings(Illumination::FBrush& Brush,float Unit,const FFolkNear& Near,const FFolkNearEye& Eye,TArray<FFolkNearLabel>* Labels=nullptr);
}
