#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include <unordered_map>

constexpr int TILE_SIZE = 16;
constexpr int MAP_W = 144;
constexpr int MAP_H = 116;

struct Vec2 { float x = 0.0f, y = 0.0f; };
struct IVec2 { int x = 0, y = 0; };
struct Color { uint8_t r = 255, g = 255, b = 255, a = 255; };

enum class TileType : uint8_t {
    Grass = 0,
    GrassFlower,
    DirtPath,
    Cobblestone,
    StoneFloor,
    MarbleFloor,
    WoodFloor,
    CarpetRed,
    CarpetGold,
    Water,
    SandPit,
    GardenGravel,
    WallStone,
    WallKeep,
    WallWood,
    Hedge,
    DoorWood,
    DoorIron,
    GatePortcullis,
    TilledSoil,
    PrivyFloor,
    BridgeWood,
    WheatCrop,
    PastureGrass,
    FenceWood,
    RoadStone,
    RockOre,         // Iron-bearing rocky mine crag!
    PalisadeWall,    // Wooden village perimeter defensive wall!
    StableFloor,     // Straw-strewn stable cobblestones!
    COUNT
};

enum class Role : uint8_t {
    Lord = 0,
    Bodyguard,
    Captain,
    Soldier,
    Steward,
    Cook,
    Servant,
    Gardener,
    Blacksmith,
    Merchant,
    Tavernkeeper,
    Laborer,
    Farmer,
    Herdsman,
    Hauler,
    Villager,
    Woodcutter,      // Cuts mature forest trees -> wood logs!
    Miner,           // Mines iron ore at NE mountain crag!
    Collier,         // Burns wood in charcoal kiln -> coal!
    Stablemaster,    // Tends royal warhorses & draft horses in Stables!
    CaravanMerchant, // Arrives from south King's Road with spices, salt, wine & silk!
    COUNT
};

enum class ObjType : uint8_t {
    Throne = 0,
    RoyalBed,
    Bunk,
    DiningTable,
    MessTable,
    TavernTable,
    Chair,
    PrivyRoyal,
    PrivyCommon,
    Washbasin,
    Brazier,
    Hearth,
    KitchenHearth,
    PrepTable,
    WeaponRack,
    TrainingDummy,
    ArcheryTarget,
    MarketStall,
    Forge,
    TavernBar,
    Fountain,
    TreeOak,
    Bench,
    RoseBush,
    GardenWork,
    Desk,
    Statue,
    Pillar,
    Crates,
    GranaryBin,
    ButcherBlock,
    LarderRack,
    Windmill,
    Well,
    HayBale,
    IronVein,        // Mineable rocky iron seam
    CharcoalKiln,    // Smoking earthen kiln turning wood -> coal
    StoragePile,     // Castle Wood/Coal/Ore/Luxury storage yard crates & logs
    HorseTrough,     // Stable water & oats trough
    TimberRack,      // Woodcutter log yard
    COUNT
};

enum class AgentState : uint8_t {
    Idle = 0,
    Walking,
    WalkingToObj,
    Eating,
    Pissing,
    Shitting,
    Washing,
    Sleeping,
    Working,
    Drilling,
    Patrolling,
    Buying,
    ServingLord,
    SittingThrone,
    Strolling,
    TavernChill,
    Escorting,
    Harvesting,
    Herding,
    Hauling,
    Cooking,
    Socializing,
    Protesting,
    Brawling,
    ChoppingWood,    // Woodcutter felling mature tree
    MiningOre,       // Miner extracting iron ore
    BurningCoal,     // Collier making charcoal from wood
    RefuelingFire,   // Stoking hearth/brazier/forge with wood/coal!
    TendingStables,  // Grooming & feeding horses
    CaravanTrade,    // Delivering non-produced foreign luxuries!
    Bowing,          // Bowing in Awe or cowering in Terror when Lord approaches!
    Fleeing,         // Running in panic from sword-wielding Lord, murder, or wolf!
    Celebrating,     // Spontaneous festival / tavern dance!
    Collapsed,       // Exhausted or injured from accident!
    Betraying,       // Traitor drawing steel on Lord or loyalist!
    Dead             // Corpse on the ground!
};

enum class AnimalKind : uint8_t {
    Pig = 0,
    Sheep,
    Cow,
    Horse,           // Stabled warhorses & draft horses!
    Deer,            // Wild deer: needs grass & river water!
    Wolf             // Wild wolf: needs meat (hunts deer/livestock) & river water!
};

enum class Weather : uint8_t {
    Clear = 0,
    Overcast,
    Rain,
    Storm
};

struct ForestTree {
    int id = 0;
    int tx = 0, ty = 0;
    float growth = 1.0f; // 0.12 = sapling, 0.55 = young, 1.0 = mature choppable oak
    bool stump = false;  // recently felled
    float regrowTimer = 0.0f;
};

struct Animal {
    int id = 0;
    AnimalKind kind = AnimalKind::Pig;
    float x = 0.0f, y = 0.0f;
    float dir = 0.0f;
    float homeX1 = 0, homeY1 = 0, homeX2 = 0, homeY2 = 0;
    float targetX = 0.0f, targetY = 0.0f;
    float moveTimer = 0.0f;
    float growth = 1.0f;
    // Wildlife & livestock survival needs!
    float hunger = 80.0f; // 100 = full, 0 = starving
    float thirst = 80.0f; // 100 = hydrated, 0 = thirsty
    float energy = 85.0f; // 100 = rested
    bool alive = true;
    float respawnTimer = 0.0f;
    int preyAnimalId = 0;
};

struct BloodStain {
    float x, y;
    float radius;
};

struct Room {
    std::string id;
    std::string name;
    std::string desc;
    int x1, y1, x2, y2;
};

struct LightSource {
    int objId = 0;
    float x, y;
    float radius;
    Color color;
    float phase;
    bool flicker = true;
};

struct WorldObject {
    int id = 0;
    ObjType type = ObjType::Crates;
    int tx = 0, ty = 0;
    int w = 1, h = 1;
    bool solid = true;
    int interactDx = 0, interactDy = 1;
    std::string label;
    std::string roomId;
    std::string group;
    int variant = 0;
    int bunkIdx = -1;
    int ownerId = 0;
    int occupantId = 0;
    bool royalOnly = false;
    bool hasLight = false;
    float lightRadius = 100.0f;
    Color lightColor{255, 168, 76, 255};
    // FIRE LOGISTICS: Hearths, braziers, ovens & forge burn real wood/coal fuel!
    bool burnsFuel = false;
    bool usesCoal = false;
    float fuel = 100.0f; // 0 = fire is OUT!
};

// Complete Systemic Castle & Shire Resource Economy
struct CastleEconomy {
    // Raw food stocks at farms
    int farmGrain = 16;
    int farmVeg   = 14;
    int ranchMeat = 12;

    // Kitchen raw larder (hauled from farms)
    int kitchenGrain = 10;
    int kitchenVeg   = 10;
    int kitchenMeat  = 9;

    // Cooked meals (cooked in Kitchen from real raw ingredients)
    int royalMeals    = 7;
    int marketMeals   = 16;
    int tavernMeals   = 14;
    int barracksMeals = 12;

    // Timber, Fuel & Mining Logistics!
    int forestWood   = 14; // Cut logs waiting at Woodcutter camp
    int mineOre      = 10; // Mined iron ore waiting at NE Mine
    int kilnCoal     = 10; // Burned charcoal waiting at Kiln

    // Central Castle Storage Yard!
    int storeWood    = 18;
    int storeCoal    = 14;
    int storeOre     = 10;
    int ironIngots   = 8;
    int weapons      = 22;

    // Imported Non-Produced Luxuries (delivered by South King's Road Caravan!)
    int spices       = 6;
    int salt         = 8;
    int fineWine     = 8;
    int silk         = 4;
    int herbs        = 6;

    // Daily telemetry
    int harvestedToday = 0;
    int slaughteredToday = 0;
    int hauledToday = 0;
    int cookedToday = 0;
    int woodCutToday = 0;
    int coalBurnedToday = 0;
    int oreMinedToday = 0;
    int forgedToday = 0;
    int firesStokedToday = 0;
    int caravanDeliveries = 0;
};

struct Needs {
    float hunger = 80.0f;
    float thirst = 80.0f;
    float bladder = 18.0f;
    float bowel = 16.0f;
    float energy = 90.0f;
    float hygiene = 92.0f;
    float mood = 80.0f;
};

struct Emotions {
    float joy = 52.0f;
    float anger = 8.0f;
    float fear = 6.0f;
    float gratitude = 38.0f;
    float resentment = 10.0f;
    float respect = 55.0f;
};

struct Agent {
    int id = 0;
    std::string name;
    std::string title;
    Role role = Role::Laborer;
    std::string faction;
    bool isPlayer = false;
    bool alive = true;
    float health = 100.0f;
    bool swordDrawn = false; // Lord (or betrayer/guard) holding unsheathed steel!

    float x = 0.0f, y = 0.0f;
    float dir = 1.57f;
    float speed = 46.0f;
    bool moving = false;
    std::vector<IVec2> path;

    Color skinColor{225, 185, 150, 255};
    Color hairColor{65, 45, 30, 255};
    Color tunicColor{95, 86, 74, 255};
    Color accentColor{180, 150, 75, 255};

    int coins = 12;
    int foodStock = 1;
    // carrying: 0=none, 1=platter, 2=meal, 3=grain, 4=veg, 5=meat, 6=wood, 7=coal, 8=ironOre, 9=luxuries
    int carrying = 0;
    int carryAmount = 0;

    int homeBedId = 0;
    int workObjId = 0;
    int guardSlot = 0;
    int bunkIdx = -1;

    Needs needs;
    Emotions emotions;
    float digestFood = 0.0f;
    float digestDrink = 0.0f;

    // HIDDEN pairwise loyalty graph (-100..+100)
    std::unordered_map<int, float> loyalty;

    AgentState state = AgentState::Idle;
    AgentState nextState = AgentState::Idle;
    std::string pendingLordAction;
    std::string stateLabel = "Standing ready";
    std::string thought = "A fine day in the Shire of Syxhold.";
    std::string speech;
    float speechTimer = 0.0f;
    float taskTimer = 0.0f;
    float thinkCooldown = 0.5f;
    int targetObjId = 0;
    int targetAgentId = 0;
    int targetTreeId = 0;
    std::string lastRoomId;

    int servicePhase = 0;
    std::string serviceDish;
    int haulDestObjId = 0;
    float socialCooldown = 0.0f;
    float brawlCooldown = 0.0f;
    float bowCooldown = 0.0f;
};

struct Particle {
    float x, y;
    float vx, vy;
    float life, maxLife;
    int type; // 0=smoke, 1=spark, 2=water, 3=text, 4=blood, 5=woodchip
    std::string text;
};

struct LogEntry {
    std::string stamp;
    std::string text;
};

struct ScheduleEvent {
    std::string id;
    float startHour;
    float endHour;
    std::string name;
    std::string roomId;
    std::string actionId;
    std::string desc;
};

struct PetitionChoice {
    std::string label;
    int effectId;
};

struct Petition {
    std::string id;
    Role speakerRole;
    std::string title;
    std::string text;
    std::vector<PetitionChoice> choices;
};

inline float clampf(float v, float lo = 0.0f, float hi = 100.0f) {
    return v < lo ? lo : (v > hi ? hi : v);
}

inline uint32_t hash2Du(int x, int y, uint32_t seed = 9187u) {
    uint32_t h = static_cast<uint32_t>(x) * 374761393u
               + static_cast<uint32_t>(y) * 668265263u
               + seed * 1442695041u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

inline float hash2Df(int x, int y, uint32_t seed = 9187u) {
    return static_cast<float>(hash2Du(x, y, seed)) / 4294967295.0f;
}
