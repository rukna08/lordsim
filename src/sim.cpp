#include "sim.h"
#include <cmath>
#include <cstdio>
#include <algorithm>

static const char* MALE_NAMES[] = {
    "Alden","Bram","Cedric","Dorian","Edrick","Fendrel","Garrick","Halvard",
    "Ivor","Joran","Kaelen","Leoric","Merek","Nolan","Osric","Perrin",
    "Quentin","Rowan","Soren","Torin","Ulric","Vane","Wulfric","Yorick",
    "Beric","Corwin","Dain","Gideon","Harlan","Oswin","Balthus","Gareth","Tobald","Hobb","Willem","Hugh"
};
static const char* FEMALE_NAMES[] = {
    "Aelith","Brenna","Celia","Dahlia","Edith","Freya","Greta","Hilda",
    "Isolde","Maren","Nora","Rowena","Sybil","Tessa","Willa","Yvette","Mab","Agnes"
};
static const char* SURNAMES[] = {
    "Ashford","Blackwood","Crag","Dunmore","Fenwick","Grimshaw","Hawthorne",
    "Ironhelm","Kestrel","Marsh","Oakhart","Redmane","Stonebridge","Thorn",
    "Voss","Warden","Barrow","Flint","Holloway","Mercer","Miller","Shepherd","Hayward","Collier","Sawyer"
};

Simulation::Simulation(WorldMap& worldMap, AudioEngine* audioEngine) : map(worldMap), audio(audioEngine) {
    initSchedule();
    spawnForestTrees();
    spawnAnimalsAndWildlife();
    spawnPopulation();
    initHiddenLoyalties();
    log("Dawn breaks over the Shire of Syxhold. Woods, iron mines, farms, pastures, village, and castle awaken.");
}

void Simulation::resetFresh() {
    day = 1; hour = 7.25f; timeScale = 1; simTime = 0.0f;
    treasury = 1250; castleMorale = 78.0f; armyMorale = 82.0f;
    lordAwe = 44.0f; lordTerror = 8.0f;
    dailyWagesPaid = false; courtTriggeredToday = false;
    grandFeastUntil = -1.0f; forcedDrillUntil = -1.0f; celebrationUntil = -1.0f;
    weather = Weather::Clear; weatherTimer = 95.0f; rainIntensity = 0.0f;
    eco = CastleEconomy{};
    murdersCount = betrayalsCount = accidentsCount = celebrationsCount = 0;
    hasActivePetition = false; pendingPetitions.clear();
    attendedToday.clear(); particles.clear(); eventLog.clear(); bloodStains.clear();
    agents.clear(); animals.clear(); forestTrees.clear();
    nextAgentId = 1; nextAnimalId = 1; nextTreeId = 1;
    for (auto& o : map.objects) {
        o.occupantId = 0; o.ownerId = 0;
        if (o.burnsFuel) o.fuel = 88.0f;
    }
    rng.seed(90210);
    spawnForestTrees();
    spawnAnimalsAndWildlife();
    spawnPopulation();
    initHiddenLoyalties();
    log("A fresh systemic reign begins across Castle Syxhold and the Shire.");
}

float Simulation::randf(float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(rng); }
int Simulation::randi(int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(rng); }

void Simulation::initSchedule() {
    schedule = {
        {"breakfast",  6.5f,  8.5f, "Morning Breakfast",    "dining_hall",   "go_dining",   "Cooked royal meal from Castle Kitchen."},
        {"court",      9.0f, 12.0f, "Royal Court",          "throne_hall",   "go_throne",   "Rule on petitions from mines, farms, village & army."},
        {"inspection",12.5f, 14.5f, "Garrison Inspection",  "training_yard", "go_barracks", "Inspect your 20 soldiers drilling in the yard."},
        {"tour",      15.0f, 17.5f, "Shire & Stables Tour", "village",       "go_village",  "Tour Farms, Stables, Iron Mine or Village."},
        {"feast",     18.0f, 20.5f, "Evening Banquet",      "dining_hall",   "go_dining",   "Dine at the candelit High Table."},
        {"retire",    21.5f, 30.0f, "Retire to Bedchamber", "bedchamber",    "go_sleep",    "Sleep while your bodyguards hold night watch."}
    };
}

void Simulation::log(const std::string& text) {
    int h = static_cast<int>(hour) % 24;
    int m = static_cast<int>((hour - std::floor(hour)) * 60.0f);
    char buf[32];
    std::snprintf(buf, sizeof(buf), "Day %d %02d:%02d", day, h, m);
    eventLog.insert(eventLog.begin(), {buf, text});
    if (eventLog.size() > 55) eventLog.pop_back();
}

void Simulation::say(Agent& a, const std::string& text, float duration) { a.speech = text; a.speechTimer = duration; }

void Simulation::spawnParticle(float x, float y, int type, const std::string& text) {
    Particle p;
    p.x = x; p.y = y;
    p.vx = randf(-6.0f, 6.0f);
    p.vy = (type == 0 ? randf(-16.0f, -10.0f) : randf(-22.0f, -12.0f));
    p.maxLife = (type == 3 ? 1.9f : randf(0.8f, 1.4f));
    p.life = p.maxLife;
    p.type = type; p.text = text;
    particles.push_back(std::move(p));
}

Agent* Simulation::getAgentById(int id) {
    for (auto& a : agents) if (a.id == id) return &a;
    return nullptr;
}

Agent* Simulation::findAgentAt(float wx, float wy) {
    Agent* best = nullptr; float bestD = 15.0f;
    for (auto& a : agents) {
        if (!a.alive) continue;
        float d = std::hypot(a.x - wx, a.y - wy);
        if (d < bestD) { bestD = d; best = &a; }
    }
    return best;
}

std::string Simulation::weatherName() const {
    switch (weather) {
    case Weather::Clear: return "Clear";
    case Weather::Overcast: return "Overcast";
    case Weather::Rain: return "Rain";
    case Weather::Storm: return "Storm";
    }
    return "Clear";
}

// Spawn ~55 dynamic growing forest trees in the Northern Woods & Shire Wildwood!
void Simulation::spawnForestTrees() {
    forestTrees.clear();
    auto tryPlant = [&](int tx, int ty, float g) {
        if (!map.inBounds(tx, ty)) return;
        TileType t = map.getTile(tx, ty);
        if (t != TileType::Grass && t != TileType::GrassFlower) return;
        if (!map.isWalkable(tx, ty)) return;
        for (const auto& ft : forestTrees) if (std::abs(ft.tx - tx) < 3 && std::abs(ft.ty - ty) < 3) return;
        forestTrees.push_back({nextTreeId++, tx, ty, g, false, 0.0f});
    };
    // Dense Northern Timber Woods (x=15..42, y=2..12) + Western woods (x=3..14, y=2..4)
    for (int i = 0; i < 40; ++i) tryPlant(randi(4, 24), randi(2, 13), randf(0.45f, 1.0f));
    for (int i = 0; i < 24; ++i) tryPlant(randi(28, 114), randi(1, 3), randf(0.6f, 1.0f));
    // South-West & South-East Wildwoods (home to Wild Deer & Wolves!)
    for (int i = 0; i < 28; ++i) tryPlant(randi(4, 23), randi(82, 108), randf(0.45f, 1.0f));
    for (int i = 0; i < 26; ++i) tryPlant(randi(112, 140), randi(82, 108), randf(0.45f, 1.0f));
}

void Simulation::spawnAnimalsAndWildlife() {
    animals.clear();
    auto addGroup = [&](AnimalKind kind, int count, float x1, float y1, float x2, float y2) {
        for (int i = 0; i < count; ++i) {
            Animal an;
            an.id = nextAnimalId++; an.kind = kind;
            an.homeX1 = x1 * TILE_SIZE; an.homeY1 = y1 * TILE_SIZE;
            an.homeX2 = x2 * TILE_SIZE; an.homeY2 = y2 * TILE_SIZE;
            an.x = randf(an.homeX1 + 10, an.homeX2 - 10);
            an.y = randf(an.homeY1 + 10, an.homeY2 - 10);
            an.targetX = an.x; an.targetY = an.y;
            an.dir = randf(0.0f, 6.28f);
            an.growth = randf(0.75f, 1.0f);
            an.hunger = randf(62.0f, 92.0f);
            an.thirst = randf(62.0f, 92.0f);
            an.energy = randf(72.0f, 96.0f);
            an.moveTimer = randf(1.0f, 4.0f);
            animals.push_back(an);
        }
    };
    // 18 East Pasture Livestock
    addGroup(AnimalKind::Pig,   6, 127.5f, 31.5f, 139.0f, 42.0f);
    addGroup(AnimalKind::Sheep, 6, 127.5f, 47.5f, 139.0f, 57.0f);
    addGroup(AnimalKind::Cow,   6, 127.5f, 62.5f, 139.0f, 72.0f);
    // 4 Royal Stabled Horses inside Castle Stables!
    addGroup(AnimalKind::Horse, 4, float(CASTLE_OX + 7), float(CASTLE_OY + 9), float(CASTLE_OX + 14), float(CASTLE_OY + 17));
    // 8 Wild Deer roaming the South-West & South-East Shire meadows (need grass & River Syx water!)
    addGroup(AnimalKind::Deer,  4, 4.0f,   82.0f, 23.0f, 108.0f);
    addGroup(AnimalKind::Deer,  4, 112.0f, 82.0f, 139.0f, 108.0f);
    // 5 Wild Wolves prowling the Wildwoods (need meat & River Syx water — hunt deer & livestock!)
    addGroup(AnimalKind::Wolf,  3, 4.0f,   84.0f, 22.0f, 108.0f);
    addGroup(AnimalKind::Wolf,  2, 114.0f, 80.0f, 139.0f, 108.0f);
}

Agent& Simulation::addAgent(const std::string& name, const std::string& title, Role role, const std::string& faction,
                            bool isPlayer, int tx, int ty, float speed, Color tunic, Color accent,
                            int coins, int homeBedId, int workObjId, int guardSlot, int bunkIdx) {
    static const Color SKINS[] = {{222,182,148,255},{210,166,128,255},{192,146,110,255},{228,192,160,255}};
    static const Color HAIRS[] = {{44,32,22,255},{86,56,34,255},{126,86,46,255},{60,54,50,255},{112,48,32,255},{162,134,78,255}};
    Agent a;
    a.id = nextAgentId++;
    a.name = name; a.title = title; a.role = role; a.faction = faction; a.isPlayer = isPlayer;
    a.x = (tx + 0.5f) * TILE_SIZE; a.y = (ty + 0.5f) * TILE_SIZE;
    a.speed = speed;
    a.skinColor = SKINS[randi(0, 3)]; a.hairColor = HAIRS[randi(0, 5)];
    a.tunicColor = tunic; a.accentColor = accent;
    a.coins = coins; a.foodStock = 1;
    a.homeBedId = homeBedId; a.workObjId = workObjId;
    a.guardSlot = guardSlot; a.bunkIdx = bunkIdx;
    a.thinkCooldown = randf(0.15f, 1.4f);
    a.socialCooldown = randf(4.0f, 14.0f);

    if (isPlayer) {
        a.needs = {78, 80, 20, 16, 92, 95, 84};
        a.emotions = {70, 5, 2, 45, 5, 80};
    } else {
        a.needs = {randf(62,92), randf(62,92), randf(10,44), randf(8,38), randf(74,96), randf(70,95), randf(64,84)};
        a.emotions = {randf(42,68), randf(4,16), randf(4,18), randf(28,54), randf(6,18), randf(40,68)};
    }
    if (auto* bed = map.getObjectById(homeBedId)) bed->ownerId = a.id;
    agents.push_back(std::move(a));
    return agents.back();
}

void Simulation::spawnPopulation() {
    agents.reserve(68);
    const int OX = CASTLE_OX, OY = CASTLE_OY;
    std::set<std::string> used;
    auto pickName = [&](bool fem) -> std::string {
        for (int i = 0; i < 60; ++i) {
            std::string f = fem ? FEMALE_NAMES[randi(0, 17)] : MALE_NAMES[randi(0, 35)];
            std::string s = SURNAMES[randi(0, 24)];
            std::string full = f + " " + s;
            if (!used.count(full)) { used.insert(full); return full; }
        }
        return "Soul " + std::to_string(nextAgentId);
    };

    int royalBedId = 0, stewardDeskId = 0, gardenWorkId = 0, forgeId = 0;
    std::vector<int> guardBunks, armyBunks, staffBunks, townBunks, farmBunks, ranchBunks, villageBunks, forestBunks, mineBunks;
    std::vector<int> hearths, prepTables, stalls, tavernBars, granaries, butchers, veins, kilns, troughs;

    for (const auto& o : map.objects) {
        if (o.type == ObjType::RoyalBed) royalBedId = o.id;
        else if (o.type == ObjType::Bunk && o.group == "bodyguard") guardBunks.push_back(o.id);
        else if (o.type == ObjType::Bunk && o.group == "army") armyBunks.push_back(o.id);
        else if (o.type == ObjType::Bunk && o.group == "staff") staffBunks.push_back(o.id);
        else if (o.type == ObjType::Bunk && o.group == "town") townBunks.push_back(o.id);
        else if (o.type == ObjType::Bunk && o.group == "farm") farmBunks.push_back(o.id);
        else if (o.type == ObjType::Bunk && o.group == "ranch") ranchBunks.push_back(o.id);
        else if (o.type == ObjType::Bunk && o.group == "village") villageBunks.push_back(o.id);
        else if (o.type == ObjType::Bunk && o.group == "forest") forestBunks.push_back(o.id);
        else if (o.type == ObjType::Bunk && o.group == "mine") mineBunks.push_back(o.id);
        else if (o.type == ObjType::Desk && o.roomId == "servants_wing") stewardDeskId = o.id;
        else if (o.type == ObjType::KitchenHearth) hearths.push_back(o.id);
        else if (o.type == ObjType::PrepTable) prepTables.push_back(o.id);
        else if (o.type == ObjType::GardenWork) gardenWorkId = o.id;
        else if (o.type == ObjType::Forge) forgeId = o.id;
        else if (o.type == ObjType::MarketStall) stalls.push_back(o.id);
        else if (o.type == ObjType::TavernBar) tavernBars.push_back(o.id);
        else if (o.type == ObjType::GranaryBin) granaries.push_back(o.id);
        else if (o.type == ObjType::ButcherBlock) butchers.push_back(o.id);
        else if (o.type == ObjType::IronVein) veins.push_back(o.id);
        else if (o.type == ObjType::CharcoalKiln) kilns.push_back(o.id);
        else if (o.type == ObjType::HorseTrough) troughs.push_back(o.id);
    }
    auto getId = [](const std::vector<int>& v, size_t i) { return i < v.size() ? v[i] : 0; };

    // 1. LORD ALDRIC (id = 1)
    addAgent("Lord Aldric of Syxhold", "Lord of the Keep", Role::Lord, "keep", true, OX + 25, OY + 12, 62.0f,
             {132,30,34,255}, {214,174,64,255}, 250, royalBedId, 0, 0, -1);

    // 2. TWO ROYAL BODYGUARDS
    addAgent("Ser Roderic Ironhelm", "Royal Bodyguard", Role::Bodyguard, "keep", false, OX + 31, OY + 13, 60.0f,
             {116,28,32,255}, {206,168,64,255}, 28, getId(guardBunks, 0), 0, 0, -1);
    addAgent("Ser Vance Redmane", "Royal Bodyguard", Role::Bodyguard, "keep", false, OX + 31, OY + 15, 60.0f,
             {116,28,32,255}, {206,168,64,255}, 26, getId(guardBunks, 1), 0, 1, -1);

    // 3. ARMY OF 20 SOLDIERS
    static const char* RANKS[] = {"Pikeman","Footman","Halberdier","Archer","Man-at-Arms","Spearman"};
    for (int i = 0; i < 20; ++i) {
        int bunkId = getId(armyBunks, i);
        IVec2 sp{OX + 70 + (i % 10), OY + 52 + (i / 10)};
        if (auto* b = map.getObjectById(bunkId)) sp = map.getInteractTile(*b);
        bool cap = (i == 0);
        addAgent(cap ? "Captain Garrick Stonebridge" : pickName(false),
                 cap ? "Garrison Captain" : (std::string("Garrison ") + RANKS[i % 6]),
                 cap ? Role::Captain : Role::Soldier, "garrison", false, sp.x, sp.y, 49.0f,
                 {48,60,76,255}, {188,158,68,255}, cap ? 32 : randi(10, 22), bunkId, 0, 0, i);
    }

    // 4. KEEP HOUSEHOLD + STABLEMASTER
    addAgent("Steward Oswald Mercer", "Castle Steward", Role::Steward, "keep", false, OX + 46, OY + 15, 44.0f,
             {74,50,86,255}, {192,160,74,255}, 40, getId(staffBunks, 0), stewardDeskId, 0, -1);
    addAgent("Marta Hawthorne", "Head Royal Cook", Role::Cook, "keep", false, OX + 64, OY + 23, 44.0f,
             {184,176,160,255}, {126,64,48,255}, 18, getId(staffBunks, 1), getId(hearths, 0), 0, -1);
    addAgent("Bram Fenwick", "Kitchen Cook", Role::Cook, "keep", false, OX + 71, OY + 23, 44.0f,
             {174,166,150,255}, {118,62,46,255}, 16, getId(staffBunks, 2), getId(hearths, 1), 0, -1);
    addAgent("Tessa Holloway", "Royal Cupbearer", Role::Servant, "keep", false, OX + 66, OY + 12, 54.0f,
             {116,58,58,255}, {192,176,142,255}, 14, getId(staffBunks, 3), getId(prepTables, 0), 0, -1);
    addAgent("Perrin Ashford", "Chamber Servant", Role::Servant, "keep", false, OX + 55, OY + 18, 54.0f,
             {104,54,54,255}, {192,176,142,255}, 14, getId(staffBunks, 4), getId(prepTables, 1), 0, -1);
    addAgent("Rowan Oakhart", "Royal Gardener", Role::Gardener, "keep", false, OX + 11, OY + 37, 44.0f,
             {60,86,46,255}, {132,158,80,255}, 15, getId(staffBunks, 5), gardenWorkId, 0, -1);
    addAgent("Oswin Hayward", "Royal Stablemaster", Role::Stablemaster, "keep", false, OX + 11, OY + 13, 46.0f,
             {96,68,42,255}, {178,144,74,255}, 18, getId(staffBunks, 6), getId(troughs, 0), 0, -1);

    // 5. BAILEY ARTISANS & MERCHANTS
    addAgent("Halvard Flint", "Castle Blacksmith", Role::Blacksmith, "market", false, OX + 55, OY + 56, 44.0f,
             {58,52,48,255}, {178,98,46,255}, 25, getId(townBunks, 0), forgeId, 0, -1);
    addAgent("Edith Dunmore", "Market Baker", Role::Merchant, "market", false, OX + 35, OY + 57, 42.0f,
             {138,104,64,255}, {196,174,126,255}, 35, getId(townBunks, 1), getId(stalls, 0), 0, -1);
    addAgent("Harlan Crag", "Butcher & Provisioner", Role::Merchant, "market", false, OX + 42, OY + 57, 42.0f,
             {116,58,48,255}, {184,152,108,255}, 35, getId(townBunks, 2), getId(stalls, 1), 0, -1);
    addAgent("Wulfric Barrow", "Castle Tavernkeeper", Role::Tavernkeeper, "market", false, OX + 9, OY + 64, 42.0f,
             {98,68,42,255}, {188,152,72,255}, 42, getId(townBunks, 6), getId(tavernBars, 0), 0, -1);
    for (int i = 0; i < 3; ++i) {
        addAgent(pickName(i == 1), "Castle Laborer", Role::Laborer, "market", false, OX + 38 + i * 5, OY + 45, 44.0f,
                 {96,86,72,255}, {144,132,106,255}, randi(8, 16), getId(townBunks, 3 + i), 0, 0, -1);
    }

    // 6. WEST AGRICULTURAL FARMERS (4)
    for (int i = 0; i < 4; ++i) {
        addAgent(pickName(i % 2 == 1), (i < 2) ? "Wheat Farmer" : "Vegetable Farmer", Role::Farmer, "farm", false,
                 6 + (i % 2) * 5, 36 + i * 8, 44.0f, {102,88,52,255}, {168,144,72,255},
                 randi(10, 18), getId(farmBunks, i), getId(granaries, i % 2), 0, i);
    }

    // 7. EAST LIVESTOCK HERDSMEN (3)
    for (int i = 0; i < 3; ++i) {
        addAgent(pickName(false), (i == 0) ? "Swineherd" : (i == 1 ? "Shepherd" : "Cattleman"), Role::Herdsman, "ranch", false,
                 123, 35 + i * 14, 45.0f, {84,68,48,255}, {154,122,74,255},
                 randi(12, 20), getId(ranchBunks, i), getId(butchers, i % 2), 0, i);
    }

    // 8. WOODCUTTERS (3), IRON MINERS (2), CHARCOAL COLLIERS (2)
    for (int i = 0; i < 3; ++i) {
        addAgent(pickName(false), "Forest Woodcutter", Role::Woodcutter, "forest", false,
                 15 + i * 2, 10, 45.0f, {74,92,48,255}, {146,112,64,255},
                 randi(10, 18), getId(forestBunks, i % 2), 0, 0, i);
    }
    for (int i = 0; i < 2; ++i) {
        addAgent(pickName(false), "Iron Miner", Role::Miner, "mine", false,
                 130, 5 + i * 3, 44.0f, {64,66,72,255}, {156,144,122,255},
                 randi(12, 20), getId(mineBunks, i), getId(veins, i), 0, i);
    }
    for (int i = 0; i < 2; ++i) {
        addAgent(pickName(false), "Charcoal Collier", Role::Collier, "mine", false,
                 121 + i * 3, 7, 44.0f, {48,46,44,255}, {178,108,52,255},
                 randi(10, 18), getId(mineBunks, 2), getId(kilns, i), 0, i);
    }

    // 9. SHIRE SUPPLY HAULERS & FIRE STOKERS (5 Haulers!)
    for (int i = 0; i < 5; ++i) {
        int sx = (i == 0) ? 18 : (i == 1 ? 118 : (i == 2 ? OX + 56 : (i == 3 ? 68 : OX + 45)));
        int sy = (i == 2) ? OY + 63 : (i == 3 ? 82 : (i == 4 ? OY + 35 : 26));
        addAgent(pickName(false), (i >= 3) ? "Fire Stoker & Hauler" : "Supply Carter", Role::Hauler, "village", false,
                 sx, sy, 52.0f, {88,72,56,255}, {166,136,84,255}, randi(12, 20), getId(villageBunks, i % 4), 0, 0, i);
    }

    // 10. FOREIGN LUXURY CARAVAN MERCHANTS (2 travelling along King's Road!)
    addAgent("Soren of Osthaven", "Foreign Caravan Master", Role::CaravanMerchant, "market", false,
             OX + 47, 108, 48.0f, {92,48,88,255}, {214,178,78,255}, 95, 0, 0, 0, 0);
    addAgent("Yorick the Peddler", "Spice & Wine Merchant", Role::CaravanMerchant, "market", false,
             OX + 49, 109, 48.0f, {74,56,96,255}, {204,170,74,255}, 80, 0, 0, 0, 1);

    // 11. VILLAGE TAVERNKEEPER & 4 VILLAGERS
    addAgent("Maren Miller", "Village Bakehouse Keeper", Role::Tavernkeeper, "village", false,
             88, 88, 42.0f, {112,78,52,255}, {194,162,82,255}, 34, getId(villageBunks, 3), getId(tavernBars, 1), 0, -1);
    for (int i = 0; i < 4; ++i) {
        addAgent(pickName(i % 2 == 0), "Shire Villager", Role::Villager, "village", false,
                 62 + i * 4, 88 + (i % 2) * 4, 43.0f, {86,78,66,255}, {136,126,104,255},
                 randi(8, 18), getId(villageBunks, 4 + i), 0, 0, i);
    }
}

void Simulation::initHiddenLoyalties() {
    for (auto& a : agents) {
        a.loyalty.clear();
        for (const auto& b : agents) {
            if (a.id == b.id) continue;
            float base = randf(-5.0f, 15.0f);
            if (b.isPlayer) {
                if (a.role == Role::Bodyguard) base = randf(68.0f, 82.0f);
                else if (a.role == Role::Captain || a.role == Role::Steward) base = randf(48.0f, 65.0f);
                else if (a.role == Role::Soldier) base = randf(22.0f, 48.0f);
                else if (a.faction == "keep") base = randf(32.0f, 56.0f);
                else base = randf(8.0f, 32.0f);
            } else if (a.faction == b.faction) {
                base = randf(26.0f, 58.0f);
                if (a.role == Role::Bodyguard && b.role == Role::Bodyguard) base = 74.0f;
            }
            a.loyalty[b.id] = clampf(base, -100.0f, 100.0f);
        }
    }
}

float Simulation::getLoyalty(const Agent& a, int otherId) const {
    auto it = a.loyalty.find(otherId);
    return (it != a.loyalty.end()) ? it->second : 0.0f;
}

void Simulation::shiftLoyalty(Agent& a, int otherId, float delta) {
    if (a.id == otherId) return;
    a.loyalty[otherId] = clampf(getLoyalty(a, otherId) + delta, -100.0f, 100.0f);
}

void Simulation::shiftFactionLoyaltyToLord(const std::string& faction, float loyDelta, float joyDelta, float angerDelta, float resDelta) {
    for (auto& a : agents) {
        if (a.isPlayer || !a.alive) continue;
        if (!faction.empty() && a.faction != faction) continue;
        shiftLoyalty(a, player().id, loyDelta);
        a.emotions.joy = clampf(a.emotions.joy + joyDelta);
        a.emotions.anger = clampf(a.emotions.anger + angerDelta);
        a.emotions.resentment = clampf(a.emotions.resentment + resDelta);
        if (loyDelta > 0) a.emotions.gratitude = clampf(a.emotions.gratitude + loyDelta * 0.7f);
    }
}

std::string Simulation::describeDominantEmotion(const Agent& a) const {
    if (!a.alive) return "Deceased";
    const Emotions& e = a.emotions;
    if (e.fear > 54.0f) return "Terrified";
    if (e.anger > 58.0f) return "Furious";
    if (e.resentment > 52.0f) return "Bitter & Resentful";
    if (e.gratitude > 62.0f) return "Deeply Grateful";
    if (e.joy > 66.0f) return "Cheerful";
    if (e.respect > 65.0f) return "In Awe";
    if (e.anger > 32.0f || e.resentment > 32.0f) return "Disgruntled";
    return "Composed";
}

std::string Simulation::describeVisibleDemeanor(const Agent& a) const {
    if (!a.alive) return "Slain Corpse";
    if (a.isPlayer) return lordTerror > lordAwe + 15.0f ? "Feared Tyrant" : (lordAwe > 60.0f ? "Revered Sovereign" : "Regal Bearing");
    float l = getLoyalty(a, player().id);
    if (a.emotions.fear > 52.0f) return "Cowering in Dread";
    if (l > 65.0f) return "Steadfast & Devoted";
    if (l > 30.0f) return "Respectful";
    if (l > 0.0f)  return "Guarded";
    if (l > -30.0f) return "Cold & Distant";
    return "Hostile Glare";
}

const ScheduleEvent* Simulation::getCurrentScheduleActivity() const {
    for (const auto& ev : schedule) {
        if (ev.endHour > 24.0f) { if (hour >= ev.startHour || hour < ev.endHour - 24.0f) return &ev; }
        else if (hour >= ev.startHour && hour < ev.endHour) return &ev;
    }
    return nullptr;
}

// =========================================================================
// LORDLY SWORD DRAW, EXECUTION / KILLING & REPUTATION CONSEQUENCES!
// =========================================================================
void Simulation::togglePlayerSword() {
    Agent& p = player();
    p.swordDrawn = !p.swordDrawn;
    if (p.swordDrawn) {
        if (audio) audio->play(SfxId::SwordDraw, 0.88f);
        lordTerror = clampf(lordTerror + 3.0f);
        say(p, "Steel is drawn!", 2.4f);
        // Nearby NPCs react with alarm & fear!
        for (auto& a : agents) {
            if (a.isPlayer || !a.alive) continue;
            if (std::hypot(a.x - p.x, a.y - p.y) < 130.0f) {
                a.emotions.fear = clampf(a.emotions.fear + 22.0f);
                if (a.role != Role::Bodyguard && a.role != Role::Soldier && a.role != Role::Captain) {
                    say(a, "He's drawn his sword!!", 2.8f);
                }
            }
        }
    } else {
        if (audio) audio->play(SfxId::UiClick, 0.65f);
        say(p, "*Sheathes royal blade*", 2.0f);
    }
}

void Simulation::killAgent(Agent& killer, Agent& victim, const std::string& reason) {
    if (!victim.alive || victim.isPlayer) return;
    victim.alive = false;
    victim.health = 0.0f;
    victim.state = AgentState::Dead;
    victim.stateLabel = "Slain (" + reason + ")";
    victim.path.clear(); victim.moving = false;
    releaseObj(victim);
    bloodStains.push_back({victim.x, victim.y, randf(8.5f, 13.0f)});
    murdersCount++;

    for (int i = 0; i < 6; ++i) spawnParticle(victim.x + randf(-5, 5), victim.y + randf(-5, 5), 4);
    if (audio) {
        audio->playAt(SfxId::SwordSlash, victim.x, victim.y, listenerX, listenerY, 480.0f, 0.88f);
        audio->playAt(SfxId::DeathCry,   victim.x, victim.y, listenerX, listenerY, 480.0f, 0.82f);
    }

    if (killer.isPlayer) {
        lordTerror = clampf(lordTerror + 22.0f);
        lordAwe    = clampf(lordAwe - 10.0f);
        castleMorale = clampf(castleMorale - 8.0f);
        log("BLOODSHED: Lord Aldric struck down " + victim.name + " (" + victim.title + ")!");
    } else {
        log("MURDER: " + killer.name + " killed " + victim.name + " (" + reason + ")!");
    }

    // Systemic witness & hidden loyalty fallout!
    for (auto& w : agents) {
        if (!w.alive || w.id == killer.id || w.id == victim.id) continue;
        float d = std::hypot(w.x - victim.x, w.y - victim.y);
        float loyToVictim = getLoyalty(w, victim.id);
        if (d < 240.0f) {
            w.emotions.fear = clampf(w.emotions.fear + 36.0f);
            if (!w.isPlayer) {
                if (killer.isPlayer) {
                    shiftLoyalty(w, player().id, -(18.0f + std::max(0.0f, loyToVictim * 0.55f)));
                    w.emotions.resentment = clampf(w.emotions.resentment + 26.0f);
                    if (w.role != Role::Bodyguard) {
                        w.state = AgentState::Fleeing; w.taskTimer = 7.0f;
                        w.stateLabel = "Fleeing in terror!";
                        say(w, "Murder!! Mercy, My Lord!!", 3.6f);
                        int fx = int(w.x / TILE_SIZE) + (w.x >= victim.x ? 12 : -12);
                        int fy = int(w.y / TILE_SIZE) + (w.y >= victim.y ? 12 : -12);
                        assignPath(w, std::clamp(fx, 4, MAP_W - 5), std::clamp(fy, 4, MAP_H - 5));
                    }
                } else {
                    shiftLoyalty(w, killer.id, -45.0f);
                    w.emotions.anger = clampf(w.emotions.anger + 30.0f);
                }
            }
        } else if (loyToVictim > 30.0f && !w.isPlayer) {
            // Friends across the Shire hear of the killing and secretly lose loyalty!
            shiftLoyalty(w, killer.id, -28.0f);
            w.emotions.anger = clampf(w.emotions.anger + 20.0f);
            w.emotions.resentment = clampf(w.emotions.resentment + 24.0f);
        }
    }
}

void Simulation::playerAttackAgent(int targetAgentId) {
    Agent& p = player();
    if (!p.swordDrawn) togglePlayerSword();
    Agent* tgt = getAgentById(targetAgentId);
    if (!tgt || tgt->isPlayer || !tgt->alive) {
        float bestD = 90.0f;
        for (auto& a : agents) {
            if (a.isPlayer || !a.alive) continue;
            float d = std::hypot(a.x - p.x, a.y - p.y);
            if (d < bestD) { bestD = d; tgt = &a; }
        }
    }
    if (!tgt) { say(p, "No one within blade's reach.", 2.4f); return; }

    float dist = std::hypot(tgt->x - p.x, tgt->y - p.y);
    if (dist <= TILE_SIZE * 2.6f) {
        p.dir = std::atan2(tgt->y - p.y, tgt->x - p.x);
        say(p, "By my sword, die!", 2.4f);
        killAgent(p, *tgt, "Executed by Lord Aldric");
    } else {
        // Walk into striking range and execute!
        assignPath(p, int(tgt->x / TILE_SIZE), int(tgt->y / TILE_SIZE));
        p.targetAgentId = tgt->id;
        p.pendingLordAction = "execute_target";
        p.state = AgentState::Walking;
        p.stateLabel = "Advancing with drawn sword on " + tgt->name;
    }
}

// =========================================================================
// PETITIONS & LORDLY COMMANDS
// =========================================================================
void Simulation::generateDailyPetitions() {
    static const std::vector<Petition> POOL = {
        {"farm_seed", Role::Farmer, "West Shire Seed & Scythe Grant",
         "My Lord, our wheat fields and root beds feed the Keep and garrison. 35 silver for fresh seed and sharp scythes will fill your Kitchen Larder.",
         {{"Grant 35 Ag to West Farms (-35 Ag, +Grain/Veg, +Awe)", 1},
          {"Refuse - Tell Them to Work Harder (+Terror, Farmers resentful)", 2}}},
        {"mine_timber", Role::Miner, "Iron Mine Support Timbers",
         "Your Lordship, the deep iron seam in the NE Mine needs oak shoring beams. 30 silver for braces keeps miners safe from cave-ins and boosts ore yield.",
         {{"Fund Mine Safety Braces (-30 Ag, +Iron Ore, +Coal, +Awe)", 3},
          {"Refuse - Mine Faster Without Braces (+Terror, Miners fearful)", 4}}},
        {"garrison_ale", Role::Captain, "Garrison Ale & Forge Steel",
         "My Lord, the twenty lads in the Barracks drilled hard in the sands. A barrel of ale and fresh forged spearheads will bind their hearts to you.",
         {{"Grant Ale & Bonus Rations (-35 Ag, +10 Army Morale, +Awe)", 5},
          {"Refuse - Soldiers Drink on Their Own Coin (-5 Army Morale)", 6}}},
        {"village_tax", Role::Villager, "Syxhold Village Hearth Tax",
         "Begging your mercy, My Lord. The cottages inside the village palisade are scraping coin for bread and firewood. Ease the hearth tax today!",
         {{"Ease Village Hearth Tax (-25 Ag, +Awe, Village devoted)", 7},
          {"Enforce Double Hearth Tax (+75 Ag, +Terror, Village furious)", 8}}},
        {"caravan_wine", Role::CaravanMerchant, "Foreign Caravan Luxury Charter",
         "Greetings, Great Lord! Our Osthaven caravan brings rare spices, sea salt, fine wine & silk up King's Road. Grant a royal charter for 50 silver?",
         {{"Purchase Foreign Luxuries (-50 Ag, +Spices/Wine/Silk, +Awe)", 9},
          {"Seize Toll & Send Them Away (+40 Ag, +Terror)", 10}}},
        {"estate_rents", Role::Steward, "Shire Road Tolls & Rents",
         "My Lord! Tolls from the King's Road Bridge brought 145 silver to the South Gate. Deposit all or share silver with your folk?",
         {{"Deposit All Into Royal Treasury (+145 Ag)", 11},
          {"Keep 95 Ag & Share 50 Ag Across Castle & Shire (+95 Ag, +Awe)", 12}}}
    };
    pendingPetitions.clear();
    int i1 = randi(0, static_cast<int>(POOL.size()) - 1);
    int i2 = (i1 + randi(1, static_cast<int>(POOL.size()) - 1)) % static_cast<int>(POOL.size());
    pendingPetitions.push_back(POOL[i1]);
    pendingPetitions.push_back(POOL[i2]);
}

void Simulation::applyPetitionChoice(int effectId) {
    switch (effectId) {
    case 1: treasury = std::max(0, treasury - 35); eco.farmGrain += 8; eco.farmVeg += 6; lordAwe = clampf(lordAwe + 6); shiftFactionLoyaltyToLord("farm", 18, 16, -12, -14); log("Funded West Farms (-35 Ag); granaries swell."); break;
    case 2: lordTerror = clampf(lordTerror + 5); shiftFactionLoyaltyToLord("farm", -16, -10, 18, 20); log("Refused farm grant; bitterness spreads."); break;
    case 3: treasury = std::max(0, treasury - 30); eco.mineOre += 8; eco.kilnCoal += 6; lordAwe = clampf(lordAwe + 6); shiftFactionLoyaltyToLord("mine", 20, 14, -12, -14); log("Funded NE Iron Mine safety braces (-30 Ag)."); break;
    case 4: lordTerror = clampf(lordTerror + 7); shiftFactionLoyaltyToLord("mine", -18, -10, 18, 22); log("Refused mine braces; miners work in fear."); break;
    case 5: treasury = std::max(0, treasury - 35); armyMorale = clampf(armyMorale + 10); eco.barracksMeals += 8; lordAwe = clampf(lordAwe + 6); shiftFactionLoyaltyToLord("garrison", 16, 16, -12, -12); log("Granted garrison ale & rations (-35 Ag)."); break;
    case 6: armyMorale = clampf(armyMorale - 5); shiftFactionLoyaltyToLord("garrison", -12, -10, 14, 14); log("Refused garrison ale."); break;
    case 7: treasury = std::max(0, treasury - 25); castleMorale = clampf(castleMorale + 9); lordAwe = clampf(lordAwe + 8); shiftFactionLoyaltyToLord("village", 20, 18, -14, -16); log("Eased Village hearth taxes (-25 Ag)."); break;
    case 8: treasury += 75; castleMorale = clampf(castleMorale - 10); lordTerror = clampf(lordTerror + 10); shiftFactionLoyaltyToLord("village", -24, -16, 24, 26); log("Enforced double village tax (+75 Ag); dark anger rises!"); break;
    case 9: treasury = std::max(0, treasury - 50); eco.spices += 6; eco.salt += 6; eco.fineWine += 6; eco.silk += 4; lordAwe = clampf(lordAwe + 7); castleMorale = clampf(castleMorale + 8); log("Purchased Osthaven caravan spices, wine & silk (-50 Ag)."); break;
    case 10: treasury += 40; lordTerror = clampf(lordTerror + 6); shiftFactionLoyaltyToLord("market", -12, -8, 14, 14); log("Seized caravan toll (+40 Ag)."); break;
    case 11: treasury += 145; log("Shire tolls deposited into Treasury (+145 Ag)."); break;
    case 12: treasury += 95; castleMorale = clampf(castleMorale + 9); armyMorale = clampf(armyMorale + 7); lordAwe = clampf(lordAwe + 8); shiftFactionLoyaltyToLord("", 10, 12, -8, -10); for (auto& a : agents) if (!a.isPlayer && a.alive) a.coins += 2; log("Shared shire tolls across Castle & Shire!"); break;
    }
    if (audio) audio->play(SfxId::Coins, 0.75f);
    hasActivePetition = false;
    if (!pendingPetitions.empty() && player().state == AgentState::SittingThrone) {
        activePetition = pendingPetitions.front(); pendingPetitions.erase(pendingPetitions.begin());
        hasActivePetition = true;
        if (audio) audio->play(SfxId::Parchment, 0.75f);
    }
}

void Simulation::summonServantToPlayer(const std::string& dishName) {
    Agent* chosen = nullptr;
    for (auto& a : agents) if (a.alive && a.role == Role::Servant && a.servicePhase == 0) { chosen = &a; break; }
    if (!chosen) for (auto& a : agents) if (a.alive && (a.role == Role::Servant || a.role == Role::Cook)) { chosen = &a; break; }
    if (!chosen) return;
    chosen->servicePhase = 1; chosen->serviceDish = dishName;
    chosen->state = AgentState::ServingLord; chosen->stateLabel = "Fetching cooked " + dishName;
    if (auto* prep = findNearestObj(*chosen, ObjType::PrepTable)) { IVec2 pt = map.getInteractTile(*prep); assignPath(*chosen, pt.x, pt.y); }
    say(player(), "Servant! Bring cooked food and wine!", 3.0f);
    say(*chosen, "At once, My Lord!", 2.6f);
    if (audio) audio->play(SfxId::Bell, 0.85f);
}

void Simulation::commandPlayerAction(const std::string& actionId, int targetAgentId) {
    Agent& p = player();
    const int OX = CASTLE_OX, OY = CASTLE_OY;
    if (actionId == "toggle_sword") { togglePlayerSword(); return; }
    if (actionId == "kill_npc")     { playerAttackAgent(targetAgentId); return; }
    if (actionId == "go_sleep" && p.state == AgentState::Sleeping) { wakePlayer(); return; }

    if (actionId == "praise_npc" || actionId == "scold_npc") {
        Agent* tgt = getAgentById(targetAgentId);
        if (!tgt || tgt->isPlayer || !tgt->alive) {
            float bestD = 1e9f;
            for (auto& a : agents) { if (!a.isPlayer && a.alive) { float d = std::hypot(a.x - p.x, a.y - p.y); if (d < bestD) { bestD = d; tgt = &a; } } }
        }
        if (!tgt) return;
        if (actionId == "praise_npc") {
            int tip = (treasury >= 10) ? 10 : 0;
            treasury -= tip; tgt->coins += tip;
            lordAwe = clampf(lordAwe + 2.5f);
            tgt->emotions.joy = clampf(tgt->emotions.joy + 22); tgt->emotions.gratitude = clampf(tgt->emotions.gratitude + 28);
            tgt->emotions.respect = clampf(tgt->emotions.respect + 18); tgt->emotions.anger = clampf(tgt->emotions.anger - 18);
            tgt->emotions.resentment = clampf(tgt->emotions.resentment - 20);
            shiftLoyalty(*tgt, p.id, 20.0f);
            if (tgt->state == AgentState::Protesting) { tgt->state = AgentState::Idle; tgt->stateLabel = "Appeased"; }
            for (auto& w : agents) if (!w.isPlayer && w.alive && w.id != tgt->id && std::hypot(w.x - tgt->x, w.y - tgt->y) < 160 && getLoyalty(w, tgt->id) > 15) shiftLoyalty(w, p.id, 6.0f);
            if (audio) { audio->play(SfxId::Cheer, 0.65f); if (tip) audio->play(SfxId::Coins, 0.65f); }
            say(p, "Well done, " + tgt->name + "! Take 10 silver!", 3.2f);
            say(*tgt, "Bless Your Grace!", 3.2f);
            spawnParticle(tgt->x, tgt->y - 12, 3, "+10 Ag  Grateful");
            log("Lord Aldric praised & rewarded " + tgt->name + " (-10 Ag).");
        } else {
            lordTerror = clampf(lordTerror + 4.0f);
            tgt->emotions.fear = clampf(tgt->emotions.fear + 28); tgt->emotions.anger = clampf(tgt->emotions.anger + 26);
            tgt->emotions.resentment = clampf(tgt->emotions.resentment + 30); tgt->emotions.joy = clampf(tgt->emotions.joy - 20);
            shiftLoyalty(*tgt, p.id, -24.0f);
            for (auto& w : agents) if (!w.isPlayer && w.alive && w.id != tgt->id && std::hypot(w.x - tgt->x, w.y - tgt->y) < 170 && getLoyalty(w, tgt->id) > 20) shiftLoyalty(w, p.id, -11.0f);
            if (audio) audio->play(SfxId::Scold, 0.85f);
            say(p, "Enough sloth, " + tgt->name + "! Obey!", 3.0f);
            say(*tgt, getLoyalty(*tgt, p.id) < -35.0f ? "Tyrant! You'll bleed for this..." : "Forgive me, My Lord!", 3.4f);
            log("Lord Aldric harshly scolded " + tgt->name + ".");
        }
        return;
    }

    releaseObj(p);
    if (actionId == "summon_food") { summonServantToPlayer("roast & spiced wine"); return; }
    if (actionId == "go_privy_piss" || actionId == "go_privy_shit") {
        auto* t = findNearestObj(p, ObjType::PrivyRoyal, true); if (!t) t = findNearestObj(p, ObjType::PrivyCommon, false);
        if (!t) return;
        IVec2 pt = map.getInteractTile(*t); assignPath(p, pt.x, pt.y);
        p.targetObjId = t->id; p.pendingLordAction = (actionId == "go_privy_piss") ? "pissing" : "shitting";
        p.state = AgentState::Walking; p.stateLabel = (actionId == "go_privy_piss") ? "Walking to Privy (Piss)" : "Walking to Privy (Shit)";
        return;
    }
    if (actionId == "go_wash") {
        auto* b = findNearestObj(p, ObjType::Washbasin, true); if (!b) b = findNearestObj(p, ObjType::Washbasin, false);
        if (!b) return;
        IVec2 pt = map.getInteractTile(*b); assignPath(p, pt.x, pt.y);
        p.targetObjId = b->id; p.pendingLordAction = "washing"; p.state = AgentState::Walking; p.stateLabel = "Walking to Washbasin";
        return;
    }
    if (actionId == "go_sleep") {
        auto* bed = map.getObjectById(p.homeBedId); if (!bed) return;
        IVec2 pt = map.getInteractTile(*bed); assignPath(p, pt.x, pt.y);
        p.targetObjId = bed->id; p.pendingLordAction = "sleeping"; p.state = AgentState::Walking; p.stateLabel = "Retiring to Bedchamber";
        return;
    }
    if (actionId == "go_throne") {
        auto* th = findNearestObj(p, ObjType::Throne, true); if (!th) return;
        IVec2 pt = map.getInteractTile(*th); assignPath(p, pt.x, pt.y);
        p.targetObjId = th->id; p.pendingLordAction = "sitting_throne"; p.state = AgentState::Walking; p.stateLabel = "Approaching High Throne";
        return;
    }
    if (actionId == "go_dining") {
        auto* s = findNearestObj(p, ObjType::Chair, true); if (!s) return;
        IVec2 pt = map.getInteractTile(*s); assignPath(p, pt.x, pt.y);
        p.targetObjId = s->id; p.pendingLordAction = "royal_dining"; p.state = AgentState::Walking; p.stateLabel = "Heading to Dining Hall";
        return;
    }
    if (actionId == "go_barracks") { assignPath(p, OX + 74, OY + 53); p.pendingLordAction = "inspect_barracks"; p.state = AgentState::Walking; p.stateLabel = "Visiting Barracks (20)"; return; }
    if (actionId == "go_farms")    { assignPath(p, 16, 28); p.pendingLordAction = "tour_farms"; p.state = AgentState::Walking; p.stateLabel = "Riding to West Farms"; return; }
    if (actionId == "go_village")  { assignPath(p, 69, 86); p.pendingLordAction = "tour_village"; p.state = AgentState::Walking; p.stateLabel = "Visiting Syxhold Village"; return; }
    if (actionId == "order_drill") {
        forcedDrillUntil = simTime + 45.0f; armyMorale = clampf(armyMorale + 3);
        if (audio) audio->play(SfxId::Horn, 0.85f);
        say(p, "Sound the horn! Garrison to the Training Yard!", 3.5f);
        for (auto& s : agents) {
            if (!s.alive || (s.role != Role::Soldier && s.role != Role::Captain)) continue;
            if (getLoyalty(s, p.id) < -35.0f) { s.state = AgentState::Protesting; s.taskTimer = 14.0f; say(s, "Drill yourself, tyrant!", 3.4f); }
            else { s.state = AgentState::Idle; s.thinkCooldown = 0.1f; say(s, "Aye, My Lord!", 2.0f); }
        }
        return;
    }
    if (actionId == "decree_feast") {
        if (treasury < 65) { say(p, "Not enough silver in the treasury!", 2.5f); return; }
        if (eco.royalMeals + eco.marketMeals + eco.tavernMeals + eco.barracksMeals < 4) { say(p, "Kitchen has no cooked meals! Check farms & fuel!", 3.5f); return; }
        treasury -= 65; grandFeastUntil = simTime + 80.0f; celebrationUntil = simTime + 65.0f;
        celebrationsCount++;
        castleMorale = clampf(castleMorale + 14); armyMorale = clampf(armyMorale + 12); lordAwe = clampf(lordAwe + 10);
        shiftFactionLoyaltyToLord("", 12, 18, -14, -14);
        if (audio) { audio->play(SfxId::Horn, 0.8f, 1.08f); audio->play(SfxId::Celebrate, 0.78f); }
        say(p, "Hear ye! A Grand Feast & Celebration across the Shire!", 3.8f);
        log("Lord Aldric decreed a Grand Feast & Celebration (-65 Ag)!");
        for (auto& a : agents) if (a.alive) { a.needs.mood = clampf(a.needs.mood + 18); if (!a.isPlayer) a.foodStock++; }
        return;
    }
    if (actionId == "pay_bonus") {
        if (treasury < 100) { say(p, "Not enough silver.", 2.5f); return; }
        treasury -= 100; armyMorale = clampf(armyMorale + 12); castleMorale = clampf(castleMorale + 8); lordAwe = clampf(lordAwe + 6);
        if (audio) audio->play(SfxId::Coins, 0.9f);
        for (auto& a : agents) if (a.alive && (a.role == Role::Soldier || a.role == Role::Captain || a.role == Role::Bodyguard)) {
            a.coins += 5; a.needs.mood = clampf(a.needs.mood + 14); shiftLoyalty(a, p.id, 14.0f);
            spawnParticle(a.x, a.y - 10, 3, "+5 Ag");
        }
        log("Lord Aldric distributed 100 Ag in bonus wages.");
    }
}

void Simulation::walkPlayerTo(float wx, float wy) {
    int tx = int(std::floor(wx / TILE_SIZE)), ty = int(std::floor(wy / TILE_SIZE));
    if (!map.inBounds(tx, ty)) return;
    if (player().state == AgentState::Sleeping) wakePlayer();
    releaseObj(player());
    assignPath(player(), tx, ty);
    player().pendingLordAction.clear();
    player().state = AgentState::Walking; player().stateLabel = "Walking across Shire";
}

void Simulation::interactPlayerWithObject(WorldObject& obj) {
    Agent& p = player();
    if (p.state == AgentState::Sleeping) wakePlayer();
    releaseObj(p);
    IVec2 pt = map.getInteractTile(obj); assignPath(p, pt.x, pt.y);
    p.targetObjId = obj.id; p.state = AgentState::Walking;
    if (obj.type == ObjType::Throne) { p.pendingLordAction = "sitting_throne"; p.stateLabel = "Approaching High Throne"; }
    else if (obj.type == ObjType::RoyalBed) { p.pendingLordAction = "sleeping"; p.stateLabel = "Walking to Canopy Bed"; }
    else if (obj.type == ObjType::PrivyRoyal || obj.type == ObjType::PrivyCommon) {
        p.pendingLordAction = (p.needs.bowel >= p.needs.bladder) ? "shitting" : "pissing";
        p.stateLabel = "Walking to " + obj.label;
    } else if (obj.type == ObjType::Washbasin) { p.pendingLordAction = "washing"; p.stateLabel = "Walking to Washbasin"; }
    else if (obj.type == ObjType::DiningTable || (obj.type == ObjType::Chair && obj.roomId == "dining_hall")) { p.pendingLordAction = "royal_dining"; p.stateLabel = "Walking to Dining Hall"; }
    else if (obj.type == ObjType::Bench) { p.pendingLordAction = "strolling"; p.stateLabel = "Walking to " + obj.label; }
    else { p.pendingLordAction.clear(); p.stateLabel = "Inspecting " + obj.label; }
}

void Simulation::wakePlayer() {
    Agent& p = player();
    if (p.state != AgentState::Sleeping) return;
    p.state = AgentState::Idle; p.stateLabel = "Awake in Bedchamber";
    if (auto* bed = map.getObjectById(p.homeBedId)) { IVec2 pt = map.getInteractTile(*bed); p.x = (pt.x + 0.5f) * TILE_SIZE; p.y = (pt.y + 0.5f) * TILE_SIZE; }
}

// =========================================================================
// MAIN SYSTEMIC TICK
// =========================================================================
void Simulation::update(float realDt) {
    if (timeScale == 0) return;
    int effScale = (player().state == AgentState::Sleeping) ? std::max(timeScale, 4) : timeScale;
    float dt = std::min(realDt, 0.08f) * static_cast<float>(effScale);
    simTime += dt;

    float prevHour = hour;
    hour += dt / 30.0f;
    if (hour >= 24.0f) {
        hour -= 24.0f; day += 1;
        dailyWagesPaid = false; courtTriggeredToday = false; attendedToday.clear();
        eco.harvestedToday = eco.slaughteredToday = eco.hauledToday = eco.cookedToday = 0;
        eco.woodCutToday = eco.coalBurnedToday = eco.oreMinedToday = eco.forgedToday = eco.firesStokedToday = 0;
        int dailyTax = 215 + static_cast<int>((castleMorale - 50.0f) * 1.5f);
        treasury += dailyTax;
        autoSaveRequested = true;
        if (audio) audio->play(SfxId::Coins, 0.55f);
        log("Day " + std::to_string(day) + " dawns. Shire rents collected (+" + std::to_string(dailyTax) + " Ag).");
    }

    if (!courtTriggeredToday && hour >= 9.0f && hour < 12.0f) {
        courtTriggeredToday = true; generateDailyPetitions();
        if (audio) audio->play(SfxId::Horn, 0.62f, 1.05f);
        log("Morning Royal Court convened in Great Throne Hall!");
    }
    if (prevHour < 12.05f && hour >= 12.05f && !attendedToday.count("court") && !pendingPetitions.empty()) {
        castleMorale = clampf(castleMorale - 3); shiftFactionLoyaltyToLord("village", -4, -4, 5, 6);
        pendingPetitions.clear();
    }
    if (!dailyWagesPaid && hour >= 17.0f) { dailyWagesPaid = true; payDailyWages(); }

    // Spontaneous evening celebration when Shire morale is joyful!
    if (prevHour < 18.5f && hour >= 18.5f && castleMorale > 80.0f && simTime > celebrationUntil) {
        celebrationUntil = simTime + 55.0f;
        celebrationsCount++;
        if (audio) audio->play(SfxId::Celebrate, 0.7f);
        log("Joyful spirits! Villagers and soldiers begin a spontaneous evening celebration!");
    }

    updateWeatherAndEcology(dt);
    updateFiresAndFuel(dt);
    updateAnimals(dt);
    updateSocialAndEmergentEvents(dt);

    // Ambient smoke/sparks ONLY from LIT fires (fuel > 0)!
    if (randf(0, 1) < dt * 8.0f) {
        for (const auto& o : map.objects) {
            if (o.burnsFuel && o.fuel <= 0.5f) continue;
            if ((o.type == ObjType::Hearth || o.type == ObjType::KitchenHearth || o.type == ObjType::Forge || o.type == ObjType::CharcoalKiln) && randf(0, 1) < 0.14f)
                spawnParticle((o.tx + 0.6f) * TILE_SIZE, (o.ty + 0.4f) * TILE_SIZE, o.type == ObjType::Forge ? 1 : 0);
            else if (o.type == ObjType::Fountain && randf(0, 1) < 0.35f)
                spawnParticle((o.tx + 1.5f) * TILE_SIZE, (o.ty + 1.5f) * TILE_SIZE, 2);
        }
    }

    for (auto& a : agents) {
        if (!a.alive) continue;
        updateAgentNeeds(a, dt);
        if (a.speechTimer > 0.0f) { a.speechTimer -= realDt; if (a.speechTimer <= 0.0f) a.speech.clear(); }
        if (a.socialCooldown > 0.0f) a.socialCooldown -= dt;
        if (a.brawlCooldown > 0.0f) a.brawlCooldown -= dt;
        if (a.bowCooldown > 0.0f) a.bowCooldown -= dt;
        if (a.isPlayer) updatePlayerAutomation(a, dt);
        else updateNPC(a, dt);
        updateAgentMovement(a, dt);
    }

    for (int i = static_cast<int>(particles.size()) - 1; i >= 0; --i) {
        auto& pt = particles[i];
        pt.x += pt.vx * dt; pt.y += pt.vy * dt; pt.life -= dt;
        if (pt.life <= 0.0f) particles.erase(particles.begin() + i);
    }
}

// =========================================================================
// WEATHER (RAIN/STORM), RIVER HYDROLOGY, GRASS & GROWING FOREST TREES!
// =========================================================================
void Simulation::updateWeatherAndEcology(float dt) {
    weatherTimer -= dt;
    if (weatherTimer <= 0.0f) {
        weatherTimer = randf(55.0f, 120.0f);
        float r = randf(0.0f, 1.0f);
        Weather prev = weather;
        if (r < 0.44f) weather = Weather::Clear;
        else if (r < 0.68f) weather = Weather::Overcast;
        else if (r < 0.88f) weather = Weather::Rain;
        else weather = Weather::Storm;
        if (weather != prev) {
            if (weather == Weather::Rain) log("Soft rain begins to fall over the Shire, watering crops and meadows.");
            else if (weather == Weather::Storm) {
                log("A heavy medieval rainstorm rolls across Castle Syxhold!");
                if (audio) audio->play(SfxId::Thunder, 0.78f);
            } else if (weather == Weather::Clear && (prev == Weather::Rain || prev == Weather::Storm)) {
                log("The clouds break; clear sun warms the wet meadows of Syxhold.");
            }
        }
    }
    float targetRain = (weather == Weather::Storm) ? 1.0f : (weather == Weather::Rain ? 0.65f : 0.0f);
    rainIntensity += (targetRain - rainIntensity) * std::min(1.0f, dt * 0.6f);
    if (weather == Weather::Storm && audio && randf(0, 1) < dt * 0.06f) audio->play(SfxId::Thunder, 0.72f);

    // Periodic hydrology, grass regrowth & forest tree growth tick!
    ecoTickAccum += dt;
    if (ecoTickAccum < 2.0f) return;
    float edt = ecoTickAccum;
    ecoTickAccum = 0.0f;

    // 1. Update Soil Moisture & Grass Biomass (sample stride for speed, full coverage over ticks)
    for (int i = 0; i < map.w * map.h; i += 3) {
        int idx = (i + static_cast<int>(simTime * 7)) % (map.w * map.h);
        int tx = idx % map.w, ty = idx / map.w;
        float& m = map.soilMoisture[idx];
        if (rainIntensity > 0.1f) m = std::min(1.0f, m + edt * 0.035f * rainIntensity);
        else if (map.isWaterAdjacent(tx, ty)) m = std::min(1.0f, m + edt * 0.025f);
        else m = std::max(0.10f, m - edt * 0.0025f);

        float& g = map.grassGrowth[idx];
        if (m > 0.22f) g = std::min(1.0f, g + edt * 0.014f * m);
        else g = std::max(0.08f, g - edt * 0.004f);
    }

    // 2. Grow Living Forest Trees (saplings take real time + moisture to mature!)
    for (auto& tr : forestTrees) {
        float moist = map.inBounds(tr.tx, tr.ty) ? map.soilMoisture[map.idx(tr.tx, tr.ty)] : 0.5f;
        if (tr.stump) {
            tr.regrowTimer -= edt * (0.6f + moist);
            if (tr.regrowTimer <= 0.0f) {
                tr.stump = false;
                tr.growth = 0.14f; // New oak sapling sprouts!
            }
        } else if (tr.growth < 1.0f) {
            tr.growth = std::min(1.0f, tr.growth + edt * 0.0045f * (0.4f + moist));
        }
    }
}

// =========================================================================
// FIRE & FUEL LOGISTICS: EVERY HEARTH, BRAZIER, OVEN & FORGE BURNS FUEL!
// =========================================================================
void Simulation::updateFiresAndFuel(float dt) {
    int outFires = 0;
    for (auto& o : map.objects) {
        if (!o.burnsFuel) continue;
        float burnRate = (o.type == ObjType::Forge || o.type == ObjType::KitchenHearth) ? 0.22f : 0.12f;
        // Rain outdoors drains courtyard braziers slightly faster!
        if (rainIntensity > 0.2f && !map.indoor[map.idx(o.tx, o.ty)]) burnRate *= 1.45f;
        o.fuel = std::max(0.0f, o.fuel - dt * burnRate);
        if (o.fuel <= 0.5f) outFires++;
    }
    if (outFires > 6) castleMorale = clampf(castleMorale - dt * 0.04f);
}

// =========================================================================
// LIVING ECOSYSTEM: LIVESTOCK, ROYAL HORSES, WILD DEER (GRASS/WATER) & WOLVES (HUNT/WATER)!
// =========================================================================
void Simulation::updateAnimals(float dt) {
    for (auto& an : animals) {
        if (!an.alive) {
            an.respawnTimer -= dt;
            if (an.respawnTimer <= 0.0f) {
                an.alive = true; an.growth = 0.35f; an.hunger = 80; an.thirst = 80; an.energy = 85;
                an.x = randf(an.homeX1 + 10, an.homeX2 - 10); an.y = randf(an.homeY1 + 10, an.homeY2 - 10);
                an.targetX = an.x; an.targetY = an.y;
            }
            continue;
        }
        an.growth = std::min(1.0f, an.growth + dt * 0.01f);
        an.hunger = clampf(an.hunger - dt * 0.16f);
        an.thirst = clampf(an.thirst - dt * 0.20f);
        an.energy = clampf(an.energy - dt * 0.08f);

        // WILD DEER: Eat grass biomass & drink from River Syx!
        if (an.kind == AnimalKind::Deer) {
            int tx = std::clamp(int(an.x / TILE_SIZE), 0, map.w - 1);
            int ty = std::clamp(int(an.y / TILE_SIZE), 0, map.h - 1);
            if (an.thirst < 42.0f) {
                // Walk to River Syx (western x=3 or southern y=111)!
                if (map.isWaterAdjacent(tx, ty)) {
                    an.thirst = clampf(an.thirst + dt * 35.0f);
                } else {
                    an.targetX = (an.x < 60 * TILE_SIZE) ? 3.0f * TILE_SIZE : an.x;
                    an.targetY = (an.x < 60 * TILE_SIZE) ? an.y : 111.0f * TILE_SIZE;
                }
            } else if (an.hunger < 55.0f) {
                float& grass = map.grassGrowth[map.idx(tx, ty)];
                if (grass > 0.28f) {
                    grass = std::max(0.08f, grass - dt * 0.15f);
                    an.hunger = clampf(an.hunger + dt * 24.0f);
                }
            }
            // Flee nearby wolves!
            for (const auto& w : animals) {
                if (w.alive && w.kind == AnimalKind::Wolf && std::hypot(w.x - an.x, w.y - an.y) < 95.0f) {
                    an.targetX = std::clamp(an.x + (an.x - w.x) * 1.5f, an.homeX1, an.homeX2);
                    an.targetY = std::clamp(an.y + (an.y - w.y) * 1.5f, an.homeY1, an.homeY2);
                }
            }
        }
        // WILD WOLVES: Drink from River Syx & actively hunt Wild Deer (or sheep if starving)!
        else if (an.kind == AnimalKind::Wolf) {
            int tx = std::clamp(int(an.x / TILE_SIZE), 0, map.w - 1);
            int ty = std::clamp(int(an.y / TILE_SIZE), 0, map.h - 1);
            if (an.thirst < 38.0f) {
                if (map.isWaterAdjacent(tx, ty)) an.thirst = clampf(an.thirst + dt * 35.0f);
                else { an.targetX = (an.x < 60 * TILE_SIZE) ? 3.0f * TILE_SIZE : an.x; an.targetY = 111.0f * TILE_SIZE; }
            } else if (an.hunger < 55.0f) {
                // Find nearest living Deer!
                Animal* prey = nullptr; float bestD = 320.0f;
                for (auto& d : animals) {
                    if (!d.alive || d.kind != AnimalKind::Deer) continue;
                    float dist = std::hypot(d.x - an.x, d.y - an.y);
                    if (dist < bestD) { bestD = dist; prey = &d; }
                }
                if (prey) {
                    an.targetX = prey->x; an.targetY = prey->y;
                    if (bestD < 14.0f) {
                        prey->alive = false; prey->respawnTimer = 65.0f;
                        an.hunger = 95.0f;
                        bloodStains.push_back({prey->x, prey->y, 6.0f});
                        if (audio) audio->playAt(SfxId::WolfHowl, an.x, an.y, listenerX, listenerY, 520.0f, 0.55f);
                        log("A wild wolf hunted down a deer in the Shire wildwoods.");
                    }
                }
            }
            if ((hour >= 20.0f || hour < 5.0f) && audio && randf(0, 1) < dt * 0.015f)
                audio->playAt(SfxId::WolfHowl, an.x, an.y, listenerX, listenerY, 720.0f, 0.45f);
        }

        // Movement step
        float dx = an.targetX - an.x, dy = an.targetY - an.y;
        float dist = std::hypot(dx, dy);
        if (dist > 2.5f) {
            float spd = (an.kind == AnimalKind::Wolf ? 28.0f : (an.kind == AnimalKind::Deer ? 24.0f : (an.kind == AnimalKind::Cow ? 11.0f : 16.0f))) * dt;
            an.x += (dx / dist) * spd; an.y += (dy / dist) * spd;
            an.dir = std::atan2(dy, dx);
        } else {
            an.moveTimer -= dt;
            if (an.moveTimer <= 0.0f) {
                an.moveTimer = randf(2.0f, 6.5f);
                an.targetX = randf(an.homeX1 + 8, an.homeX2 - 8);
                an.targetY = randf(an.homeY1 + 8, an.homeY2 - 8);
                if (audio && randf(0, 1) < 0.22f) {
                    if (an.kind == AnimalKind::Pig) audio->playAt(SfxId::Pig, an.x, an.y, listenerX, listenerY, 440, 0.52f);
                    else if (an.kind == AnimalKind::Sheep) audio->playAt(SfxId::Sheep, an.x, an.y, listenerX, listenerY, 440, 0.52f);
                    else if (an.kind == AnimalKind::Cow) audio->playAt(SfxId::Cow, an.x, an.y, listenerX, listenerY, 440, 0.52f);
                    else if (an.kind == AnimalKind::Horse) audio->playAt(SfxId::HorseWhinny, an.x, an.y, listenerX, listenerY, 440, 0.52f);
                }
            }
        }
    }
}

// =========================================================================
// BOWING IN AWE/TERROR, GOSSIP, BETRAYALS, MURDERS, ACCIDENTS & CELEBRATIONS!
// =========================================================================
void Simulation::updateSocialAndEmergentEvents(float dt) {
    // 1. Live Bowing / Terror Reaction when Lord Aldric walks near NPCs!
    const Agent& lord = player();
    for (auto& a : agents) {
        if (a.isPlayer || !a.alive || a.bowCooldown > 0.0f) continue;
        if (a.state == AgentState::Sleeping || a.state == AgentState::Pissing || a.state == AgentState::Shitting ||
            a.state == AgentState::Fleeing || a.state == AgentState::Betraying || a.state == AgentState::Dead) continue;

        float dLord = std::hypot(a.x - lord.x, a.y - lord.y);
        if (dLord < 68.0f) {
            a.bowCooldown = 18.0f;
            float loy = getLoyalty(a, lord.id);
            bool terrified = (lord.swordDrawn || lordTerror > lordAwe + 15.0f || a.emotions.fear > 48.0f);
            if (terrified && a.role != Role::Bodyguard) {
                a.emotions.fear = clampf(a.emotions.fear + 12.0f);
                a.state = AgentState::Bowing; a.taskTimer = 2.6f; a.dir = std::atan2(lord.y - a.y, lord.x - a.x);
                a.stateLabel = "Cowering before Lord Aldric";
                say(a, lord.swordDrawn ? "Mercy, My Lord! Put away the blade!" : "Y-your Grace... *trembles*", 3.0f);
            } else if (loy < -45.0f) {
                a.emotions.anger = clampf(a.emotions.anger + 6.0f);
                say(a, "*Spits on the ground*", 2.6f);
            } else if (lordAwe >= 32.0f || loy > 15.0f) {
                a.state = AgentState::Bowing; a.taskTimer = 2.4f; a.dir = std::atan2(lord.y - a.y, lord.x - a.x);
                a.stateLabel = (lordAwe > 62.0f) ? "Bowing in Awe" : "Bowing respectfully";
                say(a, (lordAwe > 62.0f) ? "All hail great Lord Aldric!" : "My Lord.", 2.6f);
            }
        }
    }

    socialTickAccum += dt;
    if (socialTickAccum < 2.5f) return;
    socialTickAccum = 0.0f;

    const int lordId = lord.id;
    for (size_t i = 0; i < agents.size(); ++i) {
        Agent& a = agents[i];
        if (a.isPlayer || !a.alive || a.state == AgentState::Sleeping || a.state == AgentState::Pissing || a.state == AgentState::Shitting) continue;

        if (a.needs.hunger < 25.0f) {
            a.emotions.anger = clampf(a.emotions.anger + 3.2f);
            a.emotions.resentment = clampf(a.emotions.resentment + 3.5f);
            shiftLoyalty(a, lordId, -1.8f);
        } else if (a.needs.mood > 75.0f) {
            a.emotions.joy = clampf(a.emotions.joy + 1.4f);
            a.emotions.anger = clampf(a.emotions.anger - 1.6f);
            shiftLoyalty(a, lordId, 0.45f);
        }

        // Physical Exhaustion Collapse!
        if (a.needs.energy < 6.0f && a.state != AgentState::Collapsed) {
            a.state = AgentState::Collapsed; a.taskTimer = 7.0f; a.path.clear();
            a.stateLabel = "Collapsed from exhaustion";
            say(a, "Too tired... must catch my breath...", 3.2f);
            continue;
        }

        // Rainy mud slip accident (rare!)
        if (rainIntensity > 0.6f && a.moving && !map.indoor[map.idx(int(a.x / TILE_SIZE), int(a.y / TILE_SIZE))] && randf(0, 1) < 0.004f) {
            a.needs.hygiene = clampf(a.needs.hygiene - 18.0f);
            a.state = AgentState::Collapsed; a.taskTimer = 2.8f; a.stateLabel = "Slipped in rain mud!";
            say(a, "Curse this slippery mud!", 2.8f);
            accidentsCount++;
            continue;
        }

        float loyLord = getLoyalty(a, lordId);

        // BETRAYAL: Deeply disloyal Soldier/Bodyguard turns traitor!
        if (loyLord < -55.0f && (a.role == Role::Soldier || a.role == Role::Captain || a.role == Role::Bodyguard) &&
            a.state != AgentState::Betraying && randf(0, 1) < 0.08f) {
            a.state = AgentState::Betraying; a.swordDrawn = true; a.taskTimer = 18.0f;
            betrayalsCount++;
            say(a, "Death to the tyrant Aldric!!", 4.0f);
            if (audio) audio->playAt(SfxId::SwordDraw, a.x, a.y, listenerX, listenerY, 450, 0.8f);
            log("BETRAYAL! " + a.name + " turned traitor against Lord Aldric!");
            assignPath(a, int(lord.x / TILE_SIZE), int(lord.y / TILE_SIZE));
            continue;
        }

        // Loyal Informant whispers warnings near Lord
        if (loyLord > 55.0f && a.socialCooldown <= 0.0f && std::hypot(a.x - lord.x, a.y - lord.y) < 120.0f) {
            for (const auto& s : agents) {
                if (!s.isPlayer && s.alive && s.id != a.id && getLoyalty(s, lordId) < -22.0f) {
                    a.socialCooldown = 55.0f;
                    say(a, "My Lord, whisper says " + s.name + " plots against you...", 4.5f);
                    log(a.name + " warned Lord Aldric about " + s.name + "'s disloyalty.");
                    break;
                }
            }
        }

        // NPC-to-NPC Gossip, Loyalty Contagion, Brawls & Emergent NPC Murders!
        if (a.socialCooldown <= 0.0f) {
            for (size_t j = i + 1; j < agents.size(); ++j) {
                Agent& b = agents[j];
                if (b.isPlayer || !b.alive || b.state == AgentState::Sleeping) continue;
                if (std::hypot(a.x - b.x, a.y - b.y) > 54.0f) continue;

                a.socialCooldown = randf(14.0f, 26.0f); b.socialCooldown = randf(14.0f, 26.0f);
                if (getLoyalty(a, b.id) > -15.0f) { shiftLoyalty(a, b.id, 2.5f); shiftLoyalty(b, a.id, 2.5f); }
                float loyA = getLoyalty(a, lordId), loyB = getLoyalty(b, lordId);
                if (getLoyalty(b, a.id) > 20.0f && std::fabs(loyA - loyB) > 15.0f) {
                    shiftLoyalty(b, lordId, (loyA - loyB) * 0.09f);
                }

                // Heated Brawl -> Can escalate into an Emergent NPC Murder!
                if ((a.emotions.anger > 62.0f || (loyA < -42.0f && loyB > 35.0f)) && a.brawlCooldown <= 0.0f) {
                    if (a.emotions.anger > 80.0f && getLoyalty(a, b.id) < -35.0f && randf(0, 1) < 0.35f) {
                        killAgent(a, b, "Killed in a bloody feud by " + a.name);
                    } else {
                        a.state = AgentState::Brawling; a.taskTimer = 5.5f; a.brawlCooldown = 60.0f; a.targetAgentId = b.id;
                        b.state = AgentState::Brawling; b.taskTimer = 5.5f; b.brawlCooldown = 60.0f; b.targetAgentId = a.id;
                        shiftLoyalty(a, b.id, -22.0f); shiftLoyalty(b, a.id, -22.0f);
                        say(a, "Watch your tongue!", 3.0f); say(b, "Fight me then!", 3.0f);
                        if (audio) audio->playAt(SfxId::Brawl, a.x, a.y, listenerX, listenerY, 440, 0.85f);
                        log("A brawl broke out between " + a.name + " and " + b.name + "!");
                    }
                }
                break;
            }
        }
    }
}

void Simulation::payDailyWages() {
    int totalPaid = 0;
    for (auto& a : agents) {
        if (a.isPlayer || !a.alive || a.role == Role::CaravanMerchant) continue;
        int wage = (a.role == Role::Soldier || a.role == Role::Captain) ? 10 : (a.role == Role::Bodyguard ? 14 : (a.role == Role::Merchant || a.role == Role::Tavernkeeper ? 4 : 8));
        if (treasury >= wage) {
            treasury -= wage; a.coins += wage; totalPaid += wage;
            shiftLoyalty(a, player().id, 2.0f);
        } else {
            shiftLoyalty(a, player().id, -16.0f); a.emotions.anger = clampf(a.emotions.anger + 20);
            say(a, "No silver on payday?!", 3.4f);
        }
    }
    if (audio) audio->play(SfxId::Coins, 0.65f);
    log("Evening Payroll: Steward paid " + std::to_string(totalPaid) + " Ag across Castle & Shire.");
}

void Simulation::updateAgentNeeds(Agent& a, float dt) {
    Needs& n = a.needs;
    float actDrain = (a.state == AgentState::Drilling || a.state == AgentState::Working || a.state == AgentState::Harvesting ||
                      a.state == AgentState::Hauling || a.state == AgentState::ChoppingWood || a.state == AgentState::MiningOre)
                     ? 1.32f : (a.state == AgentState::Sleeping ? 0.35f : 1.0f);
    if (a.state != AgentState::Eating) {
        n.hunger = clampf(n.hunger - dt * 0.13f * actDrain);
        n.thirst = clampf(n.thirst - dt * 0.165f * actDrain);
    }
    float d2b = std::min(a.digestDrink, dt * 0.65f); a.digestDrink -= d2b;
    float f2b = std::min(a.digestFood,  dt * 0.45f); a.digestFood  -= f2b;
    if (a.state != AgentState::Pissing)  n.bladder = clampf(n.bladder + dt * 0.14f + d2b);
    if (a.state != AgentState::Shitting) n.bowel   = clampf(n.bowel   + dt * 0.095f + f2b);
    if (a.state != AgentState::Sleeping) n.energy  = clampf(n.energy  - dt * 0.11f * actDrain);
    if (a.state != AgentState::Washing)  n.hygiene = clampf(n.hygiene - dt * ((actDrain > 1.1f) ? 0.085f : 0.032f));

    float targetMood = n.hunger * 0.22f + n.thirst * 0.18f + (100 - n.bladder) * 0.15f + (100 - n.bowel) * 0.15f + n.energy * 0.18f + n.hygiene * 0.12f;
    if (simTime < grandFeastUntil || simTime < celebrationUntil) targetMood = std::min(100.0f, targetMood + 16.0f);
    if (eco.spices > 0 && eco.fineWine > 0 && a.isPlayer) targetMood = std::min(100.0f, targetMood + 8.0f);
    n.mood = clampf(n.mood + (targetMood - n.mood) * dt * 0.08f);

    const Room* room = map.getRoomAt(int(a.x / TILE_SIZE), int(a.y / TILE_SIZE));
    std::string rid = room ? room->id : "grounds";
    if (a.isPlayer && rid != a.lastRoomId) {
        a.lastRoomId = rid;
        if (rid == "west_farms" && !attendedToday.count("visit_farms")) { attendedToday.insert("visit_farms"); lordAwe = clampf(lordAwe + 4); shiftFactionLoyaltyToLord("farm", 8, 8, -6, -6); }
        else if (rid == "east_ranch" && !attendedToday.count("visit_ranch")) { attendedToday.insert("visit_ranch"); lordAwe = clampf(lordAwe + 4); shiftFactionLoyaltyToLord("ranch", 8, 8, -6, -6); }
        else if (rid == "village" && !attendedToday.count("tour")) { attendedToday.insert("tour"); lordAwe = clampf(lordAwe + 5); shiftFactionLoyaltyToLord("village", 9, 10, -6, -8); }
        else if (rid == "training_yard" && !attendedToday.count("inspection")) { attendedToday.insert("inspection"); armyMorale = clampf(armyMorale + 5); lordAwe = clampf(lordAwe + 4); shiftFactionLoyaltyToLord("garrison", 6, 6, -4, -4); }
    }
}

void Simulation::updatePlayerAutomation(Agent& p, float dt) {
    if (p.state == AgentState::Walking && p.pendingLordAction == "execute_target") {
        if (Agent* tgt = getAgentById(p.targetAgentId); tgt && tgt->alive) {
            if (std::hypot(tgt->x - p.x, tgt->y - p.y) <= TILE_SIZE * 2.4f) {
                p.path.clear(); p.pendingLordAction.clear(); p.state = AgentState::Idle;
                p.dir = std::atan2(tgt->y - p.y, tgt->x - p.x);
                killAgent(p, *tgt, "Executed by Lord Aldric");
                return;
            }
            if (p.path.empty()) assignPath(p, int(tgt->x / TILE_SIZE), int(tgt->y / TILE_SIZE));
            return;
        } else { p.pendingLordAction.clear(); p.state = AgentState::Idle; return; }
    }

    if (p.state == AgentState::Walking && p.path.empty()) {
        std::string act = p.pendingLordAction; p.pendingLordAction.clear();
        if (act == "pissing") { p.state = AgentState::Pissing; p.stateLabel = "Pissing in Royal Privy"; p.taskTimer = 4.5f; if (audio) audio->play(SfxId::Piss, 0.85f); }
        else if (act == "shitting") { p.state = AgentState::Shitting; p.stateLabel = "Shitting in Royal Privy"; p.taskTimer = 8.5f; if (audio) audio->play(SfxId::Shit, 0.88f); }
        else if (act == "washing") { p.state = AgentState::Washing; p.stateLabel = "Washing hands"; p.taskTimer = 3.5f; if (audio) audio->play(SfxId::Wash, 0.82f); }
        else if (act == "sleeping") { p.state = AgentState::Sleeping; p.stateLabel = "Sleeping in Canopy Bed"; if (audio) audio->play(SfxId::BedRustle, 0.85f); if (auto* bed = map.getObjectById(p.homeBedId)) { p.x = (bed->tx + 1.0f) * TILE_SIZE; p.y = (bed->ty + 1.1f) * TILE_SIZE; } attendedToday.insert("retire"); }
        else if (act == "sitting_throne") {
            p.state = AgentState::SittingThrone; p.stateLabel = "Seated upon High Throne";
            if (auto* thr = map.getObjectById(p.targetObjId)) { p.x = (thr->tx + 1.0f) * TILE_SIZE; p.y = (thr->ty + 1.0f) * TILE_SIZE; p.dir = 1.57f; }
            attendedToday.insert("court");
            if (!pendingPetitions.empty() && !hasActivePetition) {
                activePetition = pendingPetitions.front(); pendingPetitions.erase(pendingPetitions.begin()); hasActivePetition = true;
                if (audio) audio->play(SfxId::Parchment, 0.85f);
            }
        } else if (act == "royal_dining") {
            if (eco.royalMeals > 0) {
                eco.royalMeals--;
                if (eco.spices > 0) eco.spices--;
                if (eco.fineWine > 0) eco.fineWine--;
                p.state = AgentState::Eating; p.stateLabel = "Feasting on Spiced Roast & Wine"; p.taskTimer = 7.0f;
                if (audio) { audio->play(SfxId::Platter, 0.72f); audio->play(SfxId::Eat, 0.82f); }
                attendedToday.insert("breakfast"); attendedToday.insert("feast");
            } else { p.state = AgentState::Idle; say(p, "No cooked meals in Kitchen! Check farms & oven fuel!", 3.6f); }
        } else if (act == "strolling" || act == "tour_farms" || act == "tour_village") { p.state = AgentState::Strolling; p.taskTimer = 5.0f; }
        else if (act == "inspect_barracks") { p.state = AgentState::Idle; attendedToday.insert("inspection"); armyMorale = clampf(armyMorale + 4); }
        else p.state = AgentState::Idle;
        return;
    }

    if (p.state == AgentState::Pissing) { p.needs.bladder = clampf(p.needs.bladder - dt * 26); p.taskTimer -= dt; if (p.taskTimer <= 0 || p.needs.bladder <= 2) { p.needs.bladder = 0; p.needs.hygiene = clampf(p.needs.hygiene - 6); p.state = AgentState::Idle; } }
    else if (p.state == AgentState::Shitting) { p.needs.bowel = clampf(p.needs.bowel - dt * 15); p.needs.bladder = clampf(p.needs.bladder - dt * 14); p.taskTimer -= dt; if (p.taskTimer <= 0 || p.needs.bowel <= 2) { p.needs.bowel = 0; p.needs.hygiene = clampf(p.needs.hygiene - 14); p.state = AgentState::Idle; } }
    else if (p.state == AgentState::Washing) { p.needs.hygiene = clampf(p.needs.hygiene + dt * 28); p.taskTimer -= dt; if (p.taskTimer <= 0 || p.needs.hygiene >= 99) { p.needs.hygiene = 100; p.state = AgentState::Idle; } }
    else if (p.state == AgentState::Eating) { p.needs.hunger = clampf(p.needs.hunger + dt * 14); p.needs.thirst = clampf(p.needs.thirst + dt * 14); p.digestFood += dt * 4.2f; p.digestDrink += dt * 5.2f; p.taskTimer -= dt; if (p.taskTimer <= 0) p.state = AgentState::Idle; }
    else if (p.state == AgentState::Sleeping) { p.needs.energy = clampf(p.needs.energy + dt * 1.15f); if (randf(0, 1) < dt * 0.4f) spawnParticle(p.x + 4, p.y - 6, 3, "Zzz"); if (p.needs.energy >= 99 && hour >= 6 && hour < 12) wakePlayer(); }
    else if (p.state == AgentState::Strolling) { p.needs.mood = clampf(p.needs.mood + dt * 3.5f); p.taskTimer -= dt; if (p.taskTimer <= 0) p.state = AgentState::Idle; }
}

void Simulation::updateNPC(Agent& a, float dt) {
    if (a.state == AgentState::ServingLord) { updateServantDelivery(a, dt); return; }
    if (a.state == AgentState::Hauling)     { updateHaulerCycle(a, dt); return; }
    if (a.state == AgentState::CaravanTrade){ updateCaravanCycle(a, dt); return; }

    if (a.state == AgentState::Bowing || a.state == AgentState::Fleeing || a.state == AgentState::Protesting ||
        a.state == AgentState::Collapsed || a.state == AgentState::Celebrating) {
        a.taskTimer -= dt;
        if (a.state == AgentState::Collapsed) a.needs.energy = clampf(a.needs.energy + dt * 2.4f);
        if (a.state == AgentState::Celebrating) { a.needs.mood = clampf(a.needs.mood + dt * 3.0f); a.dir += dt * 2.5f; }
        if (a.taskTimer <= 0.0f) { a.state = AgentState::Idle; a.thinkCooldown = 0.4f; }
        return;
    }

    if (a.state == AgentState::Betraying) {
        a.taskTimer -= dt;
        // Loyal Bodyguards intercept traitors!
        for (auto& g : agents) {
            if (g.alive && (g.role == Role::Bodyguard || g.role == Role::Soldier) && getLoyalty(g, player().id) > 35.0f &&
                std::hypot(g.x - a.x, g.y - a.y) < 90.0f) {
                killAgent(g, a, "Slain for treason by " + g.name);
                return;
            }
        }
        if (a.taskTimer <= 0.0f) { a.swordDrawn = false; a.state = AgentState::Idle; }
        return;
    }

    if (a.state == AgentState::Brawling) {
        a.taskTimer -= dt;
        if (randf(0, 1) < dt * 2.5f) {
            spawnParticle(a.x, a.y - 4, 1);
            if (audio) audio->playAt(SfxId::Brawl, a.x, a.y, listenerX, listenerY, 380, 0.55f);
        }
        if (a.taskTimer <= 0.0f) { a.state = AgentState::Idle; a.thinkCooldown = 0.8f; }
        return;
    }

    if (a.state == AgentState::Pissing) {
        a.needs.bladder = clampf(a.needs.bladder - dt * 28); a.taskTimer -= dt;
        if (a.taskTimer <= 0 || a.needs.bladder <= 3) {
            a.needs.bladder = 0; a.needs.hygiene = clampf(a.needs.hygiene - 6); releaseObj(a);
            if (auto* b = findNearestObj(a, ObjType::Washbasin); b && distObj(a, *b) < 220) sendAgentToObj(a, *b, AgentState::Washing, "Washing hands", 3.0f);
            else { a.state = AgentState::Idle; a.thinkCooldown = 0.2f; }
        }
        return;
    }
    if (a.state == AgentState::Shitting) {
        a.needs.bowel = clampf(a.needs.bowel - dt * 16); a.needs.bladder = clampf(a.needs.bladder - dt * 16); a.taskTimer -= dt;
        if (a.taskTimer <= 0 || a.needs.bowel <= 3) {
            a.needs.bowel = 0; a.needs.hygiene = clampf(a.needs.hygiene - 12); releaseObj(a);
            if (auto* b = findNearestObj(a, ObjType::Washbasin); b && distObj(a, *b) < 240) sendAgentToObj(a, *b, AgentState::Washing, "Washing hands", 3.5f);
            else { a.state = AgentState::Idle; a.thinkCooldown = 0.2f; }
        }
        return;
    }
    if (a.state == AgentState::Washing) {
        a.needs.hygiene = clampf(a.needs.hygiene + dt * 28); a.taskTimer -= dt;
        if (a.taskTimer <= 0 || a.needs.hygiene >= 98) { a.needs.hygiene = 100; releaseObj(a); a.state = AgentState::Idle; }
        return;
    }

    if (a.state == AgentState::Buying) {
        if (!a.path.empty()) return;
        a.taskTimer -= dt;
        if (a.taskTimer <= 0.0f) {
            auto* vendor = map.getObjectById(a.targetObjId);
            bool isTavern = (vendor && vendor->type == ObjType::TavernBar);
            int price = isTavern ? 3 : 4;
            int& stock = isTavern ? eco.tavernMeals : eco.marketMeals;
            if (stock > 0 && a.coins >= price) {
                stock--; a.coins -= price; a.foodStock++;
                if (vendor) if (auto* s = findSellerAt(*vendor)) { s->coins += price; shiftLoyalty(a, s->id, 2.0f); if (audio) audio->playAt(SfxId::Coins, s->x, s->y, listenerX, listenerY, 340, 0.55f); }
                a.carrying = 2; releaseObj(a);
                a.state = AgentState::Eating; a.stateLabel = "Eating cooked meal"; a.taskTimer = 6.0f;
                if (audio) audio->playAt(isTavern ? SfxId::Drink : SfxId::Eat, a.x, a.y, listenerX, listenerY, 260, 0.45f);
            } else {
                releaseObj(a);
                if (stock <= 0) { a.emotions.anger = clampf(a.emotions.anger + 14); shiftLoyalty(a, player().id, -6.0f); say(a, "Sold out?! No food!", 3.2f); }
                else if ((a.role == Role::Soldier || a.role == Role::Captain || a.role == Role::Bodyguard) && eco.barracksMeals > 0) { eco.barracksMeals--; a.foodStock++; a.state = AgentState::Eating; a.taskTimer = 5.5f; return; }
                a.state = AgentState::Idle; a.thinkCooldown = 2.0f;
            }
        }
        return;
    }

    if (a.state == AgentState::Eating) {
        if (!a.path.empty()) return;
        a.needs.hunger = clampf(a.needs.hunger + dt * 13); a.needs.thirst = clampf(a.needs.thirst + dt * 12);
        a.digestFood += dt * 4.0f; a.digestDrink += dt * 4.5f; a.taskTimer -= dt;
        if (a.taskTimer <= 0) { a.foodStock = std::max(0, a.foodStock - 1); a.carrying = 0; releaseObj(a); a.state = AgentState::Idle; }
        return;
    }
    if (a.state == AgentState::Sleeping) {
        if (!a.path.empty()) return;
        if (auto* bed = map.getObjectById(a.homeBedId)) { a.x = (bed->tx + 0.5f) * TILE_SIZE; a.y = (bed->ty + 0.7f) * TILE_SIZE; }
        a.needs.energy = clampf(a.needs.energy + dt * 0.95f);
        float wakeH = (a.role == Role::Cook || a.role == Role::Farmer || a.role == Role::Woodcutter) ? 5.5f : 6.2f;
        if (a.needs.bladder > 88 || a.needs.bowel > 88 || (a.needs.energy > 88 && hour >= wakeH && hour < 21.0f)) {
            if (auto* bed = map.getObjectById(a.homeBedId)) { IVec2 pt = map.getInteractTile(*bed); a.x = (pt.x + 0.5f) * TILE_SIZE; a.y = (pt.y + 0.5f) * TILE_SIZE; }
            releaseObj(a); a.state = AgentState::Idle;
        }
        return;
    }
    if (a.state == AgentState::WalkingToObj) {
        if (a.path.empty()) {
            a.state = a.nextState; a.nextState = AgentState::Idle;
            if (a.state == AgentState::Pissing || a.state == AgentState::Shitting) {
                if (auto* o = map.getObjectById(a.targetObjId)) { a.x = (o->tx + 0.5f) * TILE_SIZE; a.y = (o->ty + 0.5f) * TILE_SIZE; }
                if (audio) audio->playAt(a.state == AgentState::Pissing ? SfxId::Piss : SfxId::Shit, a.x, a.y, listenerX, listenerY, 220, 0.42f);
            }
        }
        return;
    }

    // SYSTEMIC PRODUCTION STATES: HARVEST, HERD, WOODCUT, MINE, CHARCOAL, REFUEL FIRE, COOK, STABLES!
    if (a.state == AgentState::Harvesting) {
        if (!a.path.empty()) return;
        a.taskTimer -= dt;
        if (randf(0, 1) < dt * 1.1f && audio) audio->playAt(SfxId::Harvest, a.x, a.y, listenerX, listenerY, 380, 0.48f);
        if (a.taskTimer <= 0.0f) {
            int yld = (getLoyalty(a, player().id) > 60) ? 4 : 3;
            if (a.bunkIdx < 2) eco.farmGrain += yld; else eco.farmVeg += yld;
            eco.harvestedToday += yld; a.coins += 3; a.state = AgentState::Idle;
        }
        return;
    }
    if (a.state == AgentState::Herding) {
        if (!a.path.empty()) return;
        a.taskTimer -= dt;
        if (a.taskTimer <= 0.0f) {
            if (eco.ranchMeat < 18) {
                for (auto& an : animals) {
                    if (an.alive && (an.kind == AnimalKind::Pig || an.kind == AnimalKind::Sheep || an.kind == AnimalKind::Cow) && an.growth >= 0.92f) {
                        an.alive = false; an.respawnTimer = 55.0f;
                        int m = (an.kind == AnimalKind::Cow) ? 5 : 4;
                        eco.ranchMeat += m; eco.slaughteredToday += m;
                        spawnParticle(an.x, an.y - 8, 3, "+" + std::to_string(m) + " Meat");
                        break;
                    }
                }
            }
            a.coins += 3; a.state = AgentState::Idle;
        }
        return;
    }
    if (a.state == AgentState::ChoppingWood) {
        if (!a.path.empty()) return;
        a.taskTimer -= dt;
        if (randf(0, 1) < dt * 1.6f) {
            spawnParticle(a.x, a.y - 4, 5);
            if (audio) audio->playAt(SfxId::AxeChop, a.x, a.y, listenerX, listenerY, 440, 0.58f);
        }
        if (a.taskTimer <= 0.0f) {
            for (auto& tr : forestTrees) {
                if (tr.id == a.targetTreeId && !tr.stump) {
                    tr.stump = true; tr.growth = 0.0f; tr.regrowTimer = 75.0f; // Must regrow from sapling!
                    eco.forestWood += 4; eco.woodCutToday += 4;
                    if (audio) audio->playAt(SfxId::TreeFall, a.x, a.y, listenerX, listenerY, 520, 0.65f);
                    spawnParticle(a.x, a.y - 10, 3, "+4 Timber");
                    // Rare lumber accident!
                    if (randf(0, 1) < 0.025f) { accidentsCount++; a.state = AgentState::Collapsed; a.taskTimer = 5.0f; say(a, "Agh! Falling branch!", 3.0f); log("Accident: " + a.name + " was clipped by a falling oak branch!"); return; }
                    break;
                }
            }
            a.coins += 3; a.state = AgentState::Idle;
        }
        return;
    }
    if (a.state == AgentState::MiningOre) {
        if (!a.path.empty()) return;
        a.taskTimer -= dt;
        if (randf(0, 1) < dt * 1.7f) {
            spawnParticle(a.x, a.y - 4, 1);
            if (audio) audio->playAt(SfxId::Pickaxe, a.x, a.y, listenerX, listenerY, 460, 0.60f);
        }
        if (a.taskTimer <= 0.0f) {
            eco.mineOre += 3; eco.oreMinedToday += 3; a.coins += 4;
            spawnParticle(a.x, a.y - 10, 3, "+3 Iron Ore");
            if (randf(0, 1) < 0.03f) { accidentsCount++; a.state = AgentState::Collapsed; a.taskTimer = 6.0f; say(a, "Rockfall in the mine!!", 3.2f); log("Mine Accident: Falling rock injured " + a.name + " at the Iron Mine!"); return; }
            a.state = AgentState::Idle;
        }
        return;
    }
    if (a.state == AgentState::BurningCoal) {
        if (!a.path.empty()) return;
        a.taskTimer -= dt;
        if (randf(0, 1) < dt * 1.4f) spawnParticle(a.x, a.y - 8, 0);
        if (a.taskTimer <= 0.0f) {
            // Burn REAL Wood -> Charcoal/Coal!
            if (eco.forestWood >= 2) { eco.forestWood -= 2; eco.kilnCoal += 3; eco.coalBurnedToday += 3; spawnParticle(a.x, a.y - 10, 3, "+3 Coal"); }
            else if (eco.storeWood >= 2) { eco.storeWood -= 2; eco.kilnCoal += 3; eco.coalBurnedToday += 3; spawnParticle(a.x, a.y - 10, 3, "+3 Coal"); }
            else say(a, "Need wood logs to burn charcoal!", 3.2f);
            a.coins += 3; a.state = AgentState::Idle;
        }
        return;
    }
    if (a.state == AgentState::RefuelingFire) {
        if (!a.path.empty()) return;
        if (auto* f = map.getObjectById(a.targetObjId)) {
            bool ok = false;
            if (f->usesCoal && eco.storeCoal > 0) { eco.storeCoal--; ok = true; }
            else if (eco.storeWood > 0) { eco.storeWood--; ok = true; }
            else if (eco.forestWood > 0) { eco.forestWood--; ok = true; }
            if (ok) {
                f->fuel = 100.0f; eco.firesStokedToday++;
                if (audio) audio->playAt(SfxId::FireStoke, f->tx * TILE_SIZE, f->ty * TILE_SIZE, listenerX, listenerY, 380, 0.58f);
                spawnParticle(a.x, a.y - 10, 3, "Fire Stoked!");
            }
        }
        a.carrying = 0; releaseObj(a); a.state = AgentState::Idle;
        return;
    }
    if (a.state == AgentState::Cooking) {
        if (!a.path.empty()) return;
        auto* hearth = map.getObjectById(a.workObjId);
        if (hearth && hearth->fuel <= 0.5f) { say(a, "Oven fire is OUT! Need coal & wood!", 3.2f); a.state = AgentState::Idle; a.thinkCooldown = 2.0f; return; }
        a.taskTimer -= dt;
        if (randf(0, 1) < dt * 1.2f) {
            spawnParticle(a.x, a.y - 8, 0);
            if (audio) audio->playAt(SfxId::CookSizzle, a.x, a.y, listenerX, listenerY, 340, 0.48f);
        }
        if (a.taskTimer <= 0.0f) {
            bool cooked = false;
            if (eco.kitchenMeat > 0 && (eco.kitchenGrain > 0 || eco.kitchenVeg > 0)) {
                eco.kitchenMeat--;
                if (eco.kitchenGrain >= eco.kitchenVeg && eco.kitchenGrain > 0) eco.kitchenGrain--; else if (eco.kitchenVeg > 0) eco.kitchenVeg--;
                eco.royalMeals += 2; eco.marketMeals += 2; eco.barracksMeals += 2; eco.tavernMeals += 1; eco.cookedToday += 7;
                cooked = true; spawnParticle(a.x, a.y - 12, 3, "Cooked Roast!");
            } else if (eco.kitchenGrain >= 2 || eco.kitchenVeg >= 2) {
                if (eco.kitchenGrain >= 2) eco.kitchenGrain -= 2; else eco.kitchenVeg -= 2;
                eco.royalMeals += 1; eco.marketMeals += 2; eco.tavernMeals += 2; eco.cookedToday += 5;
                cooked = true; spawnParticle(a.x, a.y - 12, 3, "Baked Bread");
            }
            if (!cooked) say(a, "Kitchen Larder is bare!", 3.2f);
            a.coins += 2; a.state = AgentState::Idle;
        }
        return;
    }
    if (a.state == AgentState::TendingStables) {
        if (!a.path.empty()) return;
        a.taskTimer -= dt;
        if (a.taskTimer <= 0.0f) {
            for (auto& an : animals) if (an.kind == AnimalKind::Horse) { an.hunger = 95; an.thirst = 95; }
            a.coins += 3; a.state = AgentState::Idle;
        }
        return;
    }

    if (a.role == Role::Bodyguard && a.state == AgentState::Escorting) {
        updateBodyguardEscort(a, dt);
        a.thinkCooldown -= dt; if (a.thinkCooldown > 0.0f) return; a.thinkCooldown = 2.0f;
    }
    if (a.state == AgentState::Drilling || a.state == AgentState::Working || a.state == AgentState::Patrolling || a.state == AgentState::TavernChill) {
        if (a.path.empty()) {
            a.taskTimer -= dt;
            if (a.state == AgentState::Drilling && randf(0, 1) < dt * 1.4f) {
                spawnParticle(a.x + std::cos(a.dir) * 8, a.y + std::sin(a.dir) * 8, 1);
                if (audio && randf(0, 1) < 0.38f) audio->playAt(SfxId::Spar, a.x, a.y, listenerX, listenerY, 440, 0.58f);
            }
            if (a.state == AgentState::Working && a.role == Role::Blacksmith && randf(0, 1) < dt * 2.2f) {
                auto* fg = map.getObjectById(a.workObjId);
                if (!fg || fg->fuel > 0.5f) {
                    spawnParticle(a.x, a.y - 6, 1);
                    if (audio && randf(0, 1) < 0.48f) audio->playAt(SfxId::Anvil, a.x, a.y, listenerX, listenerY, 520, 0.68f);
                }
            }
            if (a.taskTimer <= 0.0f) {
                // Blacksmith physically smelts Iron Ore + Coal -> Steel Ingot & Forged Weapon!
                if (a.state == AgentState::Working && a.role == Role::Blacksmith) {
                    auto* fg = map.getObjectById(a.workObjId);
                    if (fg && fg->fuel > 0.5f && eco.storeOre > 0 && eco.storeCoal > 0) {
                        eco.storeOre--; eco.storeCoal--; eco.ironIngots++; eco.weapons++; eco.forgedToday++;
                        spawnParticle(a.x, a.y - 10, 3, "Forged Steel!");
                    }
                }
                if (a.state == AgentState::Working && a.role != Role::Merchant && a.role != Role::Tavernkeeper) a.coins += 2;
                releaseObj(a); a.state = AgentState::Idle; a.thinkCooldown = 0.4f;
            }
        }
        if (a.needs.bladder < 88 && a.needs.bowel < 88) return;
        releaseObj(a); a.state = AgentState::Idle;
    }

    a.thinkCooldown -= dt; if (a.thinkCooldown > 0.0f) return; a.thinkCooldown = randf(0.8f, 2.0f);

    const Needs& n = a.needs;
    if (n.bowel > 76.0f)  { if (auto* p = findFreePrivy(a)) { sendAgentToObj(a, *p, AgentState::Shitting, "Shitting at latrine", 7.5f); return; } }
    if (n.bladder > 74.0f){ if (auto* p = findFreePrivy(a)) { sendAgentToObj(a, *p, AgentState::Pissing,  "Pissing at latrine",  4.2f); return; } }

    if (n.hunger < 42.0f || n.thirst < 38.0f) {
        if (a.foodStock > 0 && a.role != Role::Merchant && randf(0, 1) < 0.35f) { a.state = AgentState::Eating; a.stateLabel = "Eating pack rations"; a.taskTimer = 5.5f; return; }
        bool preferTavern = (hour >= 17.5f || n.thirst < n.hunger || a.faction == "village");
        WorldObject* v = preferTavern ? findNearestObj(a, ObjType::TavernBar) : findNearestObj(a, ObjType::MarketStall);
        if (!v) v = findNearestObj(a, ObjType::MarketStall);
        if (v) { sendAgentToObj(a, *v, AgentState::Buying, "Buying food", 2.5f); return; }
    }

    bool isNight = (hour >= 22.0f || hour < 5.5f);
    float sSleep = (a.bunkIdx % 4 == 0) ? 23.5f : 21.8f;
    bool shouldSleep = n.energy < 22.0f || (a.role == Role::Bodyguard ? ((player().state == AgentState::Sleeping && a.guardSlot == 1) || n.energy < 28) : (a.role == Role::Soldier ? (hour >= sSleep || hour < 5.8f) : isNight));
    if (shouldSleep && n.energy < 85.0f && a.role != Role::CaravanMerchant) {
        if (auto* bed = map.getObjectById(a.homeBedId)) { sendAgentToObj(a, *bed, AgentState::Sleeping, "Sleeping in bunk", 30.0f); return; }
    }

    // Spontaneous Celebration in the evening!
    if (simTime < celebrationUntil && (a.role == Role::Villager || a.role == Role::Laborer || (a.role == Role::Soldier && hour >= 17.5f)) && randf(0, 1) < 0.25f) {
        a.state = AgentState::Celebrating; a.taskTimer = 8.0f; a.stateLabel = "Celebrating!";
        say(a, "To Castle Syxhold! Huzzah!", 3.2f);
        return;
    }

    // Disloyal Strike
    if (getLoyalty(a, player().id) < -38.0f && (a.role == Role::Farmer || a.role == Role::Herdsman || a.role == Role::Hauler || a.role == Role::Woodcutter || a.role == Role::Miner) && randf(0, 1) < 0.32f) {
        a.state = AgentState::Protesting; a.taskTimer = 14.0f; a.stateLabel = "On Strike (Disloyal!)";
        say(a, "No work for a cruel lord!", 3.5f);
        return;
    }

    const int OX = CASTLE_OX, OY = CASTLE_OY;
    if (a.role == Role::Bodyguard) { a.state = AgentState::Escorting; a.stateLabel = "Escorting Lord Aldric"; return; }
    if (a.role == Role::Soldier || a.role == Role::Captain) { decideSoldierRoutine(a); return; }

    // CARAVAN MERCHANTS: Ride up King's Road from South Bridge with Foreign Spices, Salt, Wine & Silk!
    if (a.role == Role::CaravanMerchant) {
        a.servicePhase = 1; a.carrying = 9;
        a.state = AgentState::CaravanTrade; a.stateLabel = "Delivering Foreign Luxuries to Castle";
        assignPath(a, OX + 58, OY + 64);
        return;
    }

    if (a.role == Role::Woodcutter) {
        if (auto* tr = findMatureTree(a)) {
            a.targetTreeId = tr->id;
            walkAndWork(a, tr->tx, tr->ty + 1, AgentState::ChoppingWood, "Chopping Mature Oak Timber", "Cutting firewood & timber for Kilns and Castle.", 10.0f);
        } else walkAndWork(a, 12, 8, AgentState::Working, "Waiting for Saplings to Grow", "Forest needs time & rain to regrow!", 12.0f);
        return;
    }
    if (a.role == Role::Miner) {
        if (auto* v = map.getObjectById(a.workObjId)) { IVec2 pt = map.getInteractTile(*v); walkAndWork(a, pt.x, pt.y, AgentState::MiningOre, "Mining Iron Ore Seam", "Extracting iron ore for the Castle Forge.", 11.0f); }
        return;
    }
    if (a.role == Role::Collier) {
        if (auto* k = map.getObjectById(a.workObjId)) { IVec2 pt = map.getInteractTile(*k); walkAndWork(a, pt.x, pt.y, AgentState::BurningCoal, "Burning Wood Into Coal", "Making hot charcoal for Forge & Kitchen Ovens.", 12.0f); }
        return;
    }
    if (a.role == Role::Stablemaster) {
        if (auto* tr = map.getObjectById(a.workObjId)) { IVec2 pt = map.getInteractTile(*tr); walkAndWork(a, pt.x, pt.y, AgentState::TendingStables, "Grooming & Feeding Royal Horses", "Keeping Lord Aldric's warhorses strong.", 14.0f); }
        return;
    }
    if (a.role == Role::Farmer) {
        if (hour >= 19.0f && hour < 21.8f) { sendToTavern(a); return; }
        walkAndWork(a, (a.bunkIdx % 2 == 0) ? randi(4, 7) : randi(9, 12), (a.bunkIdx < 2) ? randi(32, 48) : randi(55, 70),
                    AgentState::Harvesting, (a.bunkIdx < 2) ? "Harvesting Wheat" : "Harvesting Vegetables", "Growing food for the Shire.", 11.0f);
        return;
    }
    if (a.role == Role::Herdsman) {
        if (hour >= 19.0f && hour < 21.8f) { sendToTavern(a); return; }
        walkAndWork(a, randi(128, 136), (a.bunkIdx == 0 ? 36 : (a.bunkIdx == 1 ? 52 : 66)) + randi(-2, 2),
                    AgentState::Herding, "Tending East Livestock", "Raising pigs, sheep & cattle.", 12.0f);
        return;
    }
    // HAULERS & FIRE STOKERS: Refuel low fires OR haul Food, Wood, Coal & Iron Ore to Castle Storage/Kitchen!
    if (a.role == Role::Hauler) {
        if (auto* lowFire = findLowFuelFire(a); lowFire && (eco.storeWood > 0 || eco.storeCoal > 0 || eco.forestWood > 0)) {
            a.carrying = lowFire->usesCoal ? 7 : 6;
            sendAgentToObj(a, *lowFire, AgentState::RefuelingFire, "Stoking " + lowFire->label, 2.0f);
            return;
        }
        auto* storage = findNearestObj(a, ObjType::StoragePile);
        auto* larder  = findNearestObj(a, ObjType::LarderRack);
        if (eco.forestWood >= 3 && storage) {
            auto* rack = findNearestObj(a, ObjType::TimberRack);
            if (rack) { a.servicePhase = 1; a.serviceDish = "wood"; a.haulDestObjId = storage->id; a.state = AgentState::Hauling; a.stateLabel = "Hauling Timber to Castle"; IVec2 pt = map.getInteractTile(*rack); assignPath(a, pt.x, pt.y); return; }
        }
        if (eco.kilnCoal >= 3 && storage) {
            auto* kiln = findNearestObj(a, ObjType::CharcoalKiln);
            if (kiln) { a.servicePhase = 1; a.serviceDish = "coal"; a.haulDestObjId = storage->id; a.state = AgentState::Hauling; a.stateLabel = "Hauling Coal to Castle"; IVec2 pt = map.getInteractTile(*kiln); assignPath(a, pt.x, pt.y); return; }
        }
        if (eco.mineOre >= 3 && storage) {
            auto* vein = findNearestObj(a, ObjType::IronVein);
            if (vein) { a.servicePhase = 1; a.serviceDish = "ore"; a.haulDestObjId = storage->id; a.state = AgentState::Hauling; a.stateLabel = "Hauling Iron Ore to Forge"; IVec2 pt = map.getInteractTile(*vein); assignPath(a, pt.x, pt.y); return; }
        }
        if (eco.ranchMeat >= 2 && larder) {
            auto* bb = findNearestObj(a, ObjType::ButcherBlock);
            if (bb) { a.servicePhase = 1; a.serviceDish = "meat"; a.haulDestObjId = larder->id; a.state = AgentState::Hauling; a.stateLabel = "Hauling Raw Meat to Kitchen"; IVec2 pt = map.getInteractTile(*bb); assignPath(a, pt.x, pt.y); return; }
        }
        if ((eco.farmGrain >= 2 || eco.farmVeg >= 2) && larder) {
            auto* gr = findNearestObj(a, ObjType::GranaryBin);
            if (gr) { a.servicePhase = 1; a.serviceDish = (eco.farmGrain >= eco.farmVeg ? "grain" : "veg"); a.haulDestObjId = larder->id; a.state = AgentState::Hauling; a.stateLabel = "Hauling Crops to Kitchen"; IVec2 pt = map.getInteractTile(*gr); assignPath(a, pt.x, pt.y); return; }
        }
        walkAndWork(a, OX + 56, OY + 64, AgentState::Working, "Organizing Supply Yard", "Stacking crates & firewood.", 10.0f);
        return;
    }

    if (a.role == Role::Cook) {
        if (auto* h = map.getObjectById(a.workObjId)) { IVec2 pt = map.getInteractTile(*h); walkAndWork(a, pt.x, pt.y, AgentState::Cooking, "Cooking Farm Ingredients", "Roasting meat & baking loaves.", 11.0f); }
        return;
    }
    if (a.role == Role::Servant) {
        if (auto* lowFire = findLowFuelFire(a); lowFire && lowFire->roomId != "village" && (eco.storeWood > 0 || eco.storeCoal > 0)) {
            a.carrying = 6; sendAgentToObj(a, *lowFire, AgentState::RefuelingFire, "Stoking Keep Brazier", 2.0f); return;
        }
        static const IVec2 sp[4] = {{67,25},{47,19},{26,14},{46,35}};
        IVec2 s = sp[randi(0, 3)]; walkAndWork(a, OX + s.x, OY + s.y, AgentState::Working, "Tending the Keep", "Serving His Lordship.", 12.0f);
        return;
    }
    if (a.role == Role::Steward) {
        if (hour >= 8.5f && hour < 12.2f) walkAndWork(a, OX + 44, OY + 13, AgentState::Working, "Attending Royal Court", "Awaiting petitioners.", 16.0f);
        else if (auto* w = map.getObjectById(a.workObjId)) { IVec2 pt = map.getInteractTile(*w); walkAndWork(a, pt.x, pt.y, AgentState::Working, "Auditing Ledgers", "Tracking timber, coal, iron & taxes.", 18.0f); }
        return;
    }
    if (a.role == Role::Gardener) { static const IVec2 gs[4] = {{10,36},{22,43},{16,46},{19,54}}; IVec2 s = gs[randi(0, 3)]; walkAndWork(a, OX + s.x, OY + s.y, AgentState::Working, "Tending Royal Garden", "Pruning roses.", 15.0f); return; }
    if (a.role == Role::Blacksmith) { if (hour >= 19.5f) sendToTavern(a); else if (auto* w = map.getObjectById(a.workObjId)) { IVec2 pt = map.getInteractTile(*w); walkAndWork(a, pt.x, pt.y, AgentState::Working, "Smelting Iron & Forging Steel", "Turning Iron Ore + Coal into blades.", 16.0f); } return; }
    if (a.role == Role::Merchant || a.role == Role::Tavernkeeper) { if (auto* w = map.getObjectById(a.workObjId)) { IVec2 pt = map.getInteractTile(*w); walkAndWork(a, pt.x, pt.y, AgentState::Working, "Tending " + w->label, "Selling cooked provisions.", 22.0f); } return; }
    if (a.role == Role::Villager) {
        if (hour >= 17.5f && hour < 21.8f) sendToTavern(a);
        else { static const IVec2 vs[4] = {{67,88},{72,91},{40,94},{88,91}}; IVec2 s = vs[randi(0, 3)]; walkAndWork(a, s.x, s.y, AgentState::Working, "Working in Village", "Fetching well water & chatting.", 15.0f); }
        return;
    }
    if (a.role == Role::Laborer) {
        if (hour >= 18.0f && hour < 21.8f) sendToTavern(a);
        else { static const IVec2 ch[4] = {{36,42},{54,46},{42,62},{55,63}}; IVec2 s = ch[randi(0, 3)]; walkAndWork(a, OX + s.x, OY + s.y, AgentState::Working, "Working Bailey", "Hauling crates.", 14.0f); }
    }
}

void Simulation::updateHaulerCycle(Agent& a, float) {
    if (a.servicePhase == 1) {
        if (a.path.empty()) {
            int grabbed = 0;
            if (a.serviceDish == "wood" && eco.forestWood > 0) { grabbed = std::min(4, eco.forestWood); eco.forestWood -= grabbed; a.carrying = 6; }
            else if (a.serviceDish == "coal" && eco.kilnCoal > 0) { grabbed = std::min(4, eco.kilnCoal); eco.kilnCoal -= grabbed; a.carrying = 7; }
            else if (a.serviceDish == "ore" && eco.mineOre > 0) { grabbed = std::min(3, eco.mineOre); eco.mineOre -= grabbed; a.carrying = 8; }
            else if (a.serviceDish == "meat" && eco.ranchMeat > 0) { grabbed = std::min(3, eco.ranchMeat); eco.ranchMeat -= grabbed; a.carrying = 5; }
            else if (a.serviceDish == "grain" && eco.farmGrain > 0) { grabbed = std::min(3, eco.farmGrain); eco.farmGrain -= grabbed; a.carrying = 3; }
            else if (eco.farmVeg > 0) { grabbed = std::min(3, eco.farmVeg); eco.farmVeg -= grabbed; a.carrying = 4; }
            if (grabbed == 0) { a.servicePhase = 0; a.state = AgentState::Idle; return; }
            a.carryAmount = grabbed; a.servicePhase = 2;
            a.stateLabel = "Carting " + a.serviceDish + " to Castle";
            if (auto* dest = map.getObjectById(a.haulDestObjId)) { IVec2 pt = map.getInteractTile(*dest); assignPath(a, pt.x, pt.y); }
            else { a.servicePhase = 0; a.state = AgentState::Idle; }
        }
    } else if (a.servicePhase == 2) {
        if (a.path.empty()) {
            if (a.carrying == 6) eco.storeWood += a.carryAmount;
            else if (a.carrying == 7) eco.storeCoal += a.carryAmount;
            else if (a.carrying == 8) eco.storeOre += a.carryAmount;
            else if (a.carrying == 5) eco.kitchenMeat += a.carryAmount;
            else if (a.carrying == 3) eco.kitchenGrain += a.carryAmount;
            else if (a.carrying == 4) eco.kitchenVeg += a.carryAmount;
            eco.hauledToday += a.carryAmount; a.coins += 3;
            spawnParticle(a.x, a.y - 10, 3, "+" + std::to_string(a.carryAmount) + " " + a.serviceDish);
            a.carrying = 0; a.carryAmount = 0; a.servicePhase = 0; a.state = AgentState::Idle;
        }
    } else a.state = AgentState::Idle;
}

void Simulation::updateCaravanCycle(Agent& a, float) {
    const int OX = CASTLE_OX;
    if (a.servicePhase == 1) {
        if (a.path.empty()) {
            // Deliver foreign non-produced luxuries (Spices, Salt, Fine Wine, Silk, Herbs!)
            int cost = 24;
            if (treasury >= cost) {
                treasury -= cost; a.coins += cost;
                eco.spices += 3; eco.salt += 4; eco.fineWine += 3; eco.silk += 2; eco.herbs += 3;
                eco.caravanDeliveries++;
                if (audio) audio->playAt(SfxId::Coins, a.x, a.y, listenerX, listenerY, 450, 0.72f);
                say(a, "Foreign spices, salt, silk & fine wine delivered!", 3.8f);
                log("Foreign Caravan (" + a.name + ") delivered spices, salt, wine & silk to Castle Storage (-24 Ag).");
            }
            a.carrying = 0; a.servicePhase = 2;
            a.stateLabel = "Returning South along King's Road";
            assignPath(a, OX + 47 + a.bunkIdx, 111);
        }
    } else if (a.servicePhase == 2) {
        if (a.path.empty()) {
            a.servicePhase = 0; a.state = AgentState::Idle; a.thinkCooldown = 45.0f;
            a.stateLabel = "Resting at Shire Border";
        }
    } else a.state = AgentState::Idle;
}

void Simulation::decideSoldierRoutine(Agent& a) {
    const int OX = CASTLE_OX, OY = CASTLE_OY;
    bool forced = simTime < forcedDrillUntil;
    if (forced || (hour >= 8.0f && hour < 14.5f && (a.bunkIdx % 4 != 0 || forced))) {
        std::vector<const WorldObject*> targets;
        for (const auto& o : map.objects) if (o.type == ObjType::TrainingDummy || o.type == ObjType::ArcheryTarget) targets.push_back(&o);
        if (!targets.empty()) {
            const auto* t = targets[a.bunkIdx % targets.size()];
            IVec2 pt = map.getInteractTile(*t);
            walkAndWork(a, pt.x + ((a.bunkIdx % 3) - 1), pt.y + ((a.bunkIdx / 5) % 2), AgentState::Drilling, "Combat Drill", "Training for Syxhold.", 16.0f);
            return;
        }
    }
    if (hour >= 7.0f && hour < 17.5f) {
        static const IVec2 posts[10] = {{45,69},{50,69},{44,32},{50,32},{32,42},{58,42},{38,22},{56,22},{68,52},{78,56}};
        IVec2 p = posts[(a.bunkIdx + static_cast<int>(hour)) % 10];
        walkAndWork(a, OX + p.x, OY + p.y, AgentState::Patrolling, "Garrison Wall Patrol", "Guarding castle gates.", 18.0f);
        return;
    }
    if (hour >= 17.5f && hour < 21.8f) {
        if (simTime < grandFeastUntil || (a.coins >= 3 && a.bunkIdx % 2 == 0)) sendToTavern(a);
        else walkAndWork(a, OX + 67 + (a.bunkIdx % 10), OY + 52 + (a.bunkIdx % 2) * 4, AgentState::TavernChill, "Off-Duty in Barracks", "Warming by the Barracks hearth.", 18.0f);
        return;
    }
    walkAndWork(a, OX + 72 + (a.bunkIdx % 8), OY + 53, AgentState::Patrolling, "At Barracks Hall", "Standing ready.", 12.0f);
}

void Simulation::sendToTavern(Agent& a) {
    bool useV = (a.faction == "village" || a.faction == "farm" || a.faction == "ranch" || a.faction == "forest" || a.faction == "mine");
    std::vector<const WorldObject*> tables;
    for (const auto& o : map.objects) {
        if (o.type != ObjType::TavernTable) continue;
        if (useV && o.roomId == "village") tables.push_back(&o);
        else if (!useV && o.roomId == "tavern") tables.push_back(&o);
    }
    IVec2 pt = useV ? IVec2{94, 90} : IVec2{CASTLE_OX + 16, CASTLE_OY + 66};
    if (!tables.empty()) pt = map.getInteractTile(*tables[randi(0, static_cast<int>(tables.size()) - 1)]);
    walkAndWork(a, pt.x + randi(-1, 1), pt.y, AgentState::TavernChill, "Drinking & Gossiping", "Sharing ale and rumors.", 20.0f);
}

void Simulation::updateBodyguardEscort(Agent& a, float) {
    const int OX = CASTLE_OX, OY = CASTLE_OY;
    const Agent& p = player();
    const Room* pr = map.getRoomAt(int(p.x / TILE_SIZE), int(p.y / TILE_SIZE));
    std::string rid = pr ? pr->id : "";
    int gx, gy;
    if (rid == "royal_privy") { gx = OX + ((a.guardSlot == 0) ? 24 : 29); gy = OY + ((a.guardSlot == 0) ? 18 : 24); a.stateLabel = "Guarding Privy Door"; }
    else if (p.state == AgentState::Sleeping) { gx = OX + 35; gy = OY + ((a.guardSlot == 0) ? 12 : 15); a.stateLabel = "Night Watch outside Bedchamber"; }
    else if (p.state == AgentState::SittingThrone) { gx = OX + ((a.guardSlot == 0) ? 43 : 51); gy = OY + 10; a.stateLabel = "Flanking High Throne"; }
    else {
        float ang = p.dir + 3.14159f + ((a.guardSlot == 0) ? -0.65f : 0.65f);
        gx = int(std::round((p.x + std::cos(ang) * TILE_SIZE * 1.9f) / TILE_SIZE));
        gy = int(std::round((p.y + std::sin(ang) * TILE_SIZE * 1.9f) / TILE_SIZE));
        a.stateLabel = "Escorting Lord Aldric";
    }
    if (std::hypot((gx + 0.5f) * TILE_SIZE - a.x, (gy + 0.5f) * TILE_SIZE - a.y) > TILE_SIZE * 1.6f && a.path.empty()) assignPath(a, gx, gy);
}

void Simulation::updateServantDelivery(Agent& a, float) {
    if (a.servicePhase == 1) {
        if (a.path.empty()) {
            if (eco.royalMeals > 0) eco.royalMeals--;
            else if (eco.marketMeals > 0) eco.marketMeals--;
            else { say(a, "Forgive me, My Lord! Kitchen has no cooked meals!", 4.0f); a.servicePhase = 0; a.state = AgentState::Idle; return; }
            a.carrying = 1; a.servicePhase = 2; a.stateLabel = "Delivering cooked " + a.serviceDish;
            IVec2 pt = map.findNearestWalkable(int(player().x / TILE_SIZE), int(player().y / TILE_SIZE), 2);
            assignPath(a, pt.x, pt.y);
        }
    } else if (a.servicePhase == 2) {
        if (std::hypot(player().x - a.x, player().y - a.y) < TILE_SIZE * 2.2f) {
            a.carrying = 0; a.path.clear();
            say(a, "Freshly cooked " + a.serviceDish + ", My Lord!", 3.4f);
            player().needs.hunger = clampf(player().needs.hunger + 55); player().needs.thirst = clampf(player().needs.thirst + 60);
            player().needs.mood = clampf(player().needs.mood + 12); player().digestFood += 28; player().digestDrink += 34;
            if (audio) { audio->play(SfxId::Platter, 0.85f); audio->play(SfxId::Drink, 0.75f); }
            a.servicePhase = 0; a.state = AgentState::Idle; a.thinkCooldown = 1.5f;
        } else if (a.path.empty()) { IVec2 pt = map.findNearestWalkable(int(player().x / TILE_SIZE), int(player().y / TILE_SIZE), 2); assignPath(a, pt.x, pt.y); }
    } else a.state = AgentState::Idle;
}

void Simulation::walkAndWork(Agent& a, int tx, int ty, AgentState ws, const std::string& lbl, const std::string& th, float dur) {
    assignPath(a, tx, ty); a.state = ws; a.stateLabel = lbl; a.thought = th; a.taskTimer = dur;
}

void Simulation::sendAgentToObj(Agent& a, WorldObject& obj, AgentState ns, const std::string& lbl, float dur) {
    releaseObj(a); obj.occupantId = a.id; a.targetObjId = obj.id; a.nextState = ns;
    a.state = AgentState::WalkingToObj; a.stateLabel = lbl; a.taskTimer = dur;
    IVec2 pt = map.getInteractTile(obj); assignPath(a, pt.x, pt.y);
}

void Simulation::releaseObj(Agent& a) {
    if (auto* o = map.getObjectById(a.targetObjId)) if (o->occupantId == a.id) o->occupantId = 0;
    a.targetObjId = 0;
}

WorldObject* Simulation::findFreePrivy(const Agent& a) {
    WorldObject* best = nullptr; float bestD = 1e9f;
    for (auto& o : map.objects) {
        if (o.type != ObjType::PrivyCommon || o.royalOnly || (o.occupantId != 0 && o.occupantId != a.id)) continue;
        float d = distObj(a, o); if (d < bestD) { bestD = d; best = &o; }
    }
    return best;
}

WorldObject* Simulation::findNearestObj(const Agent& a, ObjType type, bool royalOnly) {
    WorldObject* best = nullptr; float bestD = 1e9f;
    for (auto& o : map.objects) {
        if (o.type != type || (royalOnly && !o.royalOnly)) continue;
        float d = distObj(a, o); if (d < bestD) { bestD = d; best = &o; }
    }
    return best;
}

WorldObject* Simulation::findLowFuelFire(const Agent& a) {
    WorldObject* best = nullptr; float bestScore = 1e9f;
    for (auto& o : map.objects) {
        if (!o.burnsFuel || o.fuel > 42.0f || o.occupantId != 0) continue;
        float sc = o.fuel * 6.0f + distObj(a, o);
        if (sc < bestScore) { bestScore = sc; best = &o; }
    }
    return best;
}

ForestTree* Simulation::findMatureTree(const Agent& a) {
    ForestTree* best = nullptr; float bestD = 1e9f;
    for (auto& tr : forestTrees) {
        if (tr.stump || tr.growth < 0.85f) continue;
        float d = std::hypot(tr.tx * TILE_SIZE - a.x, tr.ty * TILE_SIZE - a.y);
        if (d < bestD) { bestD = d; best = &tr; }
    }
    return best;
}

Agent* Simulation::findSellerAt(const WorldObject& obj) {
    Role want = (obj.type == ObjType::TavernBar) ? Role::Tavernkeeper : Role::Merchant;
    Agent* best = nullptr; float bestD = 1e9f;
    for (auto& a : agents) { if (!a.alive || a.role != want) continue; float d = distObj(a, obj); if (d < bestD) { bestD = d; best = &a; } }
    return best;
}

float Simulation::distObj(const Agent& a, const WorldObject& obj) const {
    return std::hypot((obj.tx + obj.w * 0.5f) * TILE_SIZE - a.x, (obj.ty + obj.h * 0.5f) * TILE_SIZE - a.y);
}

void Simulation::assignPath(Agent& a, int gx, int gy) { a.path = map.findPath(int(a.x / TILE_SIZE), int(a.y / TILE_SIZE), gx, gy); }

void Simulation::updateAgentMovement(Agent& a, float dt) {
    if (a.path.empty()) { a.moving = false; return; }
    IVec2 nxt = a.path.front();
    float tx = (nxt.x + 0.5f) * TILE_SIZE, ty = (nxt.y + 0.5f) * TILE_SIZE;
    float dx = tx - a.x, dy = ty - a.y, dist = std::hypot(dx, dy);
    float spd = a.speed;
    if (a.state == AgentState::Fleeing || a.state == AgentState::Betraying) spd *= 1.35f;
    if (a.role == Role::Bodyguard && a.state == AgentState::Escorting && std::hypot(player().x - a.x, player().y - a.y) > 90) spd = 76.0f;
    float step = spd * dt, prevX = a.x, prevY = a.y;
    if (dist <= step) { a.x = tx; a.y = ty; a.path.erase(a.path.begin()); a.moving = !a.path.empty(); }
    else { a.x += (dx / dist) * step; a.y += (dy / dist) * step; a.dir = std::atan2(dy, dx); a.moving = true; }

    if (a.isPlayer && audio && a.moving) {
        playerStepAccum += std::hypot(a.x - prevX, a.y - prevY);
        TileType under = map.getTile(int(a.x / TILE_SIZE), int(a.y / TILE_SIZE));
        bool onDoor = (under == TileType::DoorWood || under == TileType::DoorIron || under == TileType::GatePortcullis);
        if (onDoor && !wasOnDoorTile) audio->play(SfxId::Door, 0.65f, randf(0.92f, 1.08f));
        wasOnDoorTile = onDoor;
        if (playerStepAccum >= 13.5f) {
            playerStepAccum = 0.0f;
            SfxId sf = SfxId::StepStone;
            if (under == TileType::WoodFloor || under == TileType::BridgeWood) sf = SfxId::StepWood;
            else if (under == TileType::CarpetRed || under == TileType::CarpetGold) sf = SfxId::StepCarpet;
            else if (under == TileType::Grass || under == TileType::GrassFlower || under == TileType::DirtPath ||
                     under == TileType::GardenGravel || under == TileType::SandPit || under == TileType::TilledSoil ||
                     under == TileType::WheatCrop || under == TileType::PastureGrass) sf = SfxId::StepGrass;
            audio->play(sf, 0.42f, randf(0.88f, 1.14f));
        }
    }
}

void Simulation::movePlayerManual(float dx, float dy, float realDt) {
    if (dx == 0 && dy == 0) return;
    Agent& p = player();
    if (p.state == AgentState::Sleeping) wakePlayer();
    if (p.state != AgentState::Idle && p.state != AgentState::Walking) { releaseObj(p); p.state = AgentState::Idle; }
    p.path.clear(); p.pendingLordAction.clear();
    float len = std::hypot(dx, dy);
    float nx = dx / len, ny = dy / len;
    float spd = p.speed * std::min(realDt, 0.05f) * static_cast<float>(std::max(1, std::min(timeScale, 2)));
    float prevX = p.x, prevY = p.y;
    float cx = p.x + nx * spd, cy = p.y + ny * spd;
    auto canStand = [&](float wx, float wy) {
        const float r = 4.5f;
        return map.isWalkable(int((wx - r) / TILE_SIZE), int((wy - r) / TILE_SIZE)) &&
               map.isWalkable(int((wx + r) / TILE_SIZE), int((wy - r) / TILE_SIZE)) &&
               map.isWalkable(int((wx - r) / TILE_SIZE), int((wy + r) / TILE_SIZE)) &&
               map.isWalkable(int((wx + r) / TILE_SIZE), int((wy + r) / TILE_SIZE));
    };
    bool moved = false;
    if (canStand(cx, p.y)) { p.x = cx; moved = true; }
    if (canStand(p.x, cy)) { p.y = cy; moved = true; }
    p.dir = std::atan2(ny, nx); p.moving = moved;
    p.stateLabel = moved ? (p.swordDrawn ? "Striding with DRAWN SWORD" : "Striding across the Shire") : "At leisure";

    if (moved && audio) {
        playerStepAccum += std::hypot(p.x - prevX, p.y - prevY);
        TileType under = map.getTile(int(p.x / TILE_SIZE), int(p.y / TILE_SIZE));
        bool onDoor = (under == TileType::DoorWood || under == TileType::DoorIron || under == TileType::GatePortcullis);
        if (onDoor && !wasOnDoorTile) audio->play(SfxId::Door, 0.65f, randf(0.92f, 1.08f));
        wasOnDoorTile = onDoor;
        if (playerStepAccum >= 13.5f) {
            playerStepAccum = 0.0f;
            SfxId sf = SfxId::StepStone;
            if (under == TileType::WoodFloor || under == TileType::BridgeWood) sf = SfxId::StepWood;
            else if (under == TileType::CarpetRed || under == TileType::CarpetGold) sf = SfxId::StepCarpet;
            else if (under == TileType::Grass || under == TileType::GrassFlower || under == TileType::DirtPath ||
                     under == TileType::GardenGravel || under == TileType::SandPit || under == TileType::TilledSoil ||
                     under == TileType::WheatCrop || under == TileType::PastureGrass) sf = SfxId::StepGrass;
            audio->play(sf, 0.42f, randf(0.88f, 1.14f));
        }
    }
}
