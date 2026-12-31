#include "map.h"
#include <cmath>
#include <algorithm>

WorldMap::WorldMap() {
    tiles.assign(w * h, TileType::Grass);
    solid.assign(w * h, 0);
    indoor.assign(w * h, 0);
    soilMoisture.assign(w * h, 0.55f);
    grassGrowth.assign(w * h, 0.72f);
    buildShireAndCastle();
    initHydrologyAndGrass();
    rebuildSolidGrid();
}

TileType WorldMap::getTile(int x, int y) const {
    if (!inBounds(x, y)) return TileType::WallStone;
    return tiles[idx(x, y)];
}

void WorldMap::setTile(int x, int y, TileType t) {
    if (!inBounds(x, y)) return;
    tiles[idx(x, y)] = t;
}

bool WorldMap::isWallTile(TileType t) const {
    return t == TileType::WallStone || t == TileType::WallKeep || t == TileType::WallWood || t == TileType::PalisadeWall;
}

bool WorldMap::isShadowCaster(TileType t) const {
    return isWallTile(t) || t == TileType::Hedge || t == TileType::FenceWood || t == TileType::RockOre;
}

bool WorldMap::isWaterAdjacent(int tx, int ty) const {
    for (int dy = -2; dy <= 2; ++dy)
        for (int dx = -2; dx <= 2; ++dx)
            if (getTile(tx + dx, ty + dy) == TileType::Water) return true;
    return false;
}

bool WorldMap::isWalkable(int tx, int ty) const {
    if (!inBounds(tx, ty)) return false;
    return solid[idx(tx, ty)] == 0;
}

void WorldMap::fillRect(int x1, int y1, int x2, int y2, TileType t, bool isIndoor) {
    for (int y = y1; y <= y2; ++y) {
        for (int x = x1; x <= x2; ++x) {
            if (!inBounds(x, y)) continue;
            tiles[idx(x, y)] = t;
            if (isIndoor) indoor[idx(x, y)] = 1;
        }
    }
}

void WorldMap::strokeRect(int x1, int y1, int x2, int y2, TileType t) {
    for (int x = x1; x <= x2; ++x) { setTile(x, y1, t); setTile(x, y2, t); }
    for (int y = y1; y <= y2; ++y) { setTile(x1, y, t); setTile(x2, y, t); }
}

void WorldMap::addRoom(const std::string& id, const std::string& name, int x1, int y1, int x2, int y2, const std::string& desc) {
    rooms.push_back({id, name, desc, x1, y1, x2, y2});
}

const Room* WorldMap::getRoomAt(int tx, int ty) const {
    for (const auto& r : rooms) {
        if (tx >= r.x1 && tx <= r.x2 && ty >= r.y1 && ty <= r.y2) return &r;
    }
    return nullptr;
}

WorldObject& WorldMap::addObject(ObjType type, int tx, int ty, int wt, int ht, const std::string& label, const std::string& roomId) {
    WorldObject obj;
    obj.id = nextObjId++;
    obj.type = type;
    obj.tx = tx; obj.ty = ty; obj.w = wt; obj.h = ht;
    obj.interactDx = 0; obj.interactDy = ht;
    obj.label = label; obj.roomId = roomId;
    objects.push_back(obj);
    return objects.back();
}

WorldObject* WorldMap::getObjectById(int id) {
    for (auto& o : objects) if (o.id == id) return &o;
    return nullptr;
}

const WorldObject* WorldMap::getObjectById(int id) const {
    for (const auto& o : objects) if (o.id == id) return &o;
    return nullptr;
}

WorldObject* WorldMap::getObjectAtWorld(float wx, float wy) {
    int tx = static_cast<int>(std::floor(wx / TILE_SIZE));
    int ty = static_cast<int>(std::floor(wy / TILE_SIZE));
    for (auto& o : objects) {
        if (tx >= o.tx && tx < o.tx + o.w && ty >= o.ty && ty < o.ty + o.h) return &o;
    }
    return nullptr;
}

IVec2 WorldMap::getInteractTile(const WorldObject& obj) const {
    IVec2 cands[6] = {
        {obj.tx + obj.interactDx, obj.ty + obj.interactDy},
        {obj.tx, obj.ty + obj.h}, {obj.tx, obj.ty - 1},
        {obj.tx - 1, obj.ty}, {obj.tx + obj.w, obj.ty}, {obj.tx, obj.ty}
    };
    for (const auto& c : cands) if (isWalkable(c.x, c.y)) return c;
    return {obj.tx, obj.ty};
}

IVec2 WorldMap::findNearestWalkable(int tx, int ty, int maxR) const {
    if (isWalkable(tx, ty)) return {tx, ty};
    for (int r = 1; r <= maxR; ++r) {
        for (int dy = -r; dy <= r; ++dy)
            for (int dx = -r; dx <= r; ++dx)
                if (isWalkable(tx + dx, ty + dy)) return {tx + dx, ty + dy};
    }
    return {CASTLE_OX + 47, CASTLE_OY + 36};
}

void WorldMap::buildShireAndCastle() {
    objects.reserve(380);
    const int OX = CASTLE_OX;
    const int OY = CASTLE_OY;

    // 1. Lush medieval shire countryside across 144x116
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            setTile(x, y, hash2Df(x, y, 777) > 0.80f ? TileType::GrassFlower : TileType::Grass);
        }
    }

    // 2. OUTER CASTLE CURTAIN WALL (OX+3..OX+92, OY+3..OY+72)
    strokeRect(OX + 3, OY + 3, OX + 92, OY + 72, TileType::WallStone);
    strokeRect(OX + 4, OY + 4, OX + 91, OY + 71, TileType::WallStone);
    fillRect(OX + 5, OY + 5, OX + 90, OY + 70, TileType::Grass);

    // Grand South Gatehouse -> King's Road & Village
    fillRect(OX + 45, OY + 71, OX + 50, OY + 72, TileType::GatePortcullis);
    strokeRect(OX + 42, OY + 69, OX + 44, OY + 72, TileType::WallStone);
    strokeRect(OX + 51, OY + 69, OX + 53, OY + 72, TileType::WallStone);

    // West Agricultural Postern Gate -> West Wheat & Veg Farms (at y=OY+64..66, south of garden/along tavern lane!)
    // Actually let's open West Farm Gate at y=OY+31..33? No, garden is x=5..28 y=31..60.
    // Let's open West Gate cleanly at y=OY+24..26 (north of garden, straight road into courtyard/market)
    // AND an East Livestock Gate at y=OY+36..38 right into the Training Yard / Courtyard!
    fillRect(OX + 3, OY + 22, OX + 4, OY + 25, TileType::GatePortcullis);
    fillRect(OX + 5, OY + 22, OX + 17, OY + 25, TileType::RoadStone);
    fillRect(OX + 15, OY + 25, OX + 17, OY + 30, TileType::RoadStone);
    // Open north-west lane into Courtyard along y=OY+29..30 x=OX+15..OX+32
    fillRect(OX + 15, OY + 29, OX + 32, OY + 30, TileType::Cobblestone);

    // East Livestock Gate at x=OX+91..92, y=OY+36..39 (connects East Animal Farms directly into Training Yard & Kitchen!)
    fillRect(OX + 91, OY + 36, OX + 92, OY + 39, TileType::GatePortcullis);

    // =========================================================================
    // 3. THE ROYAL KEEP (OX+18..OX+90, OY+5..OY+29)
    // =========================================================================
    fillRect(OX + 18, OY + 5, OX + 90, OY + 29, TileType::StoneFloor, true);
    strokeRect(OX + 18, OY + 5, OX + 90, OY + 29, TileType::WallKeep);

    // 3A. LORD'S BEDCHAMBER
    fillRect(OX + 19, OY + 6, OX + 33, OY + 18, TileType::WoodFloor, true);
    fillRect(OX + 23, OY + 11, OX + 30, OY + 16, TileType::CarpetRed, true);
    strokeRect(OX + 18, OY + 5, OX + 34, OY + 19, TileType::WallKeep);
    setTile(OX + 34, OY + 13, TileType::DoorIron);
    setTile(OX + 34, OY + 14, TileType::DoorIron);
    setTile(OX + 24, OY + 19, TileType::DoorWood);
    addRoom("bedchamber", "Lord's Bedchamber", OX + 19, OY + 6, OX + 33, OY + 18, "Private royal quarters with canopy bed and hearth.");
    { auto& o = addObject(ObjType::RoyalBed, OX + 20, OY + 7, 2, 3, "Lord's Canopy Bed", "bedchamber"); o.royalOnly = true; o.interactDx = 2; o.interactDy = 1; }
    { auto& o = addObject(ObjType::Desk, OX + 27, OY + 7, 2, 1, "Royal Writing Desk", "bedchamber"); o.interactDx = 0; o.interactDy = 1; }
    { auto& o = addObject(ObjType::Hearth, OX + 31, OY + 7, 2, 1, "Bedchamber Hearth", "bedchamber"); o.hasLight = true; o.lightRadius = 130.0f; }
    { auto& o = addObject(ObjType::Washbasin, OX + 20, OY + 15, 1, 1, "Royal Washbasin", "bedchamber"); o.royalOnly = true; o.interactDx = 1; o.interactDy = 0; }
    { auto& o = addObject(ObjType::Brazier, OX + 31, OY + 16, 2, 2, "Bedchamber Brazier", "bedchamber"); o.hasLight = true; o.lightRadius = 120.0f; }

    // 3B. ROYAL PRIVY
    fillRect(OX + 19, OY + 20, OX + 27, OY + 28, TileType::PrivyFloor, true);
    strokeRect(OX + 18, OY + 19, OX + 28, OY + 29, TileType::WallKeep);
    setTile(OX + 24, OY + 19, TileType::DoorWood);
    setTile(OX + 28, OY + 24, TileType::DoorWood);
    addRoom("royal_privy", "Royal Privy (Restroom)", OX + 19, OY + 20, OX + 27, OY + 28, "Private stone garderobe for Lord Aldric.");
    { auto& o = addObject(ObjType::PrivyRoyal, OX + 20, OY + 21, 1, 1, "Royal Stone Privy", "royal_privy"); o.royalOnly = true; o.solid = false; o.interactDx = 0; o.interactDy = 0; }
    { auto& o = addObject(ObjType::PrivyRoyal, OX + 20, OY + 26, 1, 1, "Royal Garderobe Seat", "royal_privy"); o.royalOnly = true; o.solid = false; o.interactDx = 0; o.interactDy = 0; }
    { auto& o = addObject(ObjType::Washbasin, OX + 25, OY + 21, 1, 1, "Perfumed Hand Basin", "royal_privy"); o.royalOnly = true; o.interactDx = 0; o.interactDy = 1; }
    { auto& o = addObject(ObjType::Brazier, OX + 25, OY + 26, 2, 2, "Incense Brazier", "royal_privy"); o.hasLight = true; o.lightRadius = 95.0f; }

    // 3C. BODYGUARDS' POST
    fillRect(OX + 29, OY + 20, OX + 33, OY + 28, TileType::WoodFloor, true);
    strokeRect(OX + 28, OY + 19, OX + 34, OY + 29, TileType::WallKeep);
    setTile(OX + 28, OY + 24, TileType::DoorWood);
    setTile(OX + 34, OY + 24, TileType::DoorIron);
    addRoom("guard_post", "Bodyguards' Post", OX + 29, OY + 20, OX + 33, OY + 28, "Quarters for your 2 sworn Royal Bodyguards.");
    { auto& o = addObject(ObjType::Bunk, OX + 29, OY + 20, 1, 2, "Bodyguard Bunk #1", "guard_post"); o.group = "bodyguard"; o.variant = 2; o.interactDx = 1; o.interactDy = 1; }
    { auto& o = addObject(ObjType::Bunk, OX + 32, OY + 20, 1, 2, "Bodyguard Bunk #2", "guard_post"); o.group = "bodyguard"; o.variant = 2; o.interactDx = -1; o.interactDy = 1; }
    addObject(ObjType::WeaponRack, OX + 30, OY + 27, 1, 1, "Halberd Rack", "guard_post");

    // 3D. GREAT THRONE HALL
    fillRect(OX + 35, OY + 6, OX + 59, OY + 28, TileType::StoneFloor, true);
    fillRect(OX + 42, OY + 7, OX + 52, OY + 12, TileType::MarbleFloor, true);
    fillRect(OX + 35, OY + 13, OX + 39, OY + 27, TileType::WoodFloor, true);
    fillRect(OX + 55, OY + 13, OX + 59, OY + 27, TileType::WoodFloor, true);
    fillRect(OX + 45, OY + 12, OX + 49, OY + 28, TileType::CarpetRed, true);
    for (int y = OY + 12; y <= OY + 28; ++y) { setTile(OX + 45, y, TileType::CarpetGold); setTile(OX + 49, y, TileType::CarpetGold); }
    strokeRect(OX + 34, OY + 5, OX + 60, OY + 29, TileType::WallKeep);
    setTile(OX + 34, OY + 13, TileType::DoorIron); setTile(OX + 34, OY + 14, TileType::DoorIron); setTile(OX + 34, OY + 24, TileType::DoorIron);
    setTile(OX + 60, OY + 13, TileType::DoorIron); setTile(OX + 60, OY + 14, TileType::DoorIron); setTile(OX + 60, OY + 24, TileType::DoorWood);
    setTile(OX + 46, OY + 29, TileType::DoorIron); setTile(OX + 47, OY + 29, TileType::DoorIron); setTile(OX + 48, OY + 29, TileType::DoorIron);
    addRoom("throne_hall", "Great Throne Hall", OX + 35, OY + 6, OX + 59, OY + 28, "Seat of rule where petitions are heard and decrees issued.");
    { auto& o = addObject(ObjType::Throne, OX + 46, OY + 8, 2, 2, "The High Throne of Syxhold", "throne_hall"); o.royalOnly = true; o.solid = false; o.interactDx = 0; o.interactDy = 1; }
    for (int by : {10, 22}) {
        auto& b1 = addObject(ObjType::Brazier, OX + 41, OY + by, 2, 2, "Grand Hall Brazier", "throne_hall"); b1.hasLight = true; b1.lightRadius = 155.0f;
        auto& b2 = addObject(ObjType::Brazier, OX + 51, OY + by, 2, 2, "Grand Hall Brazier", "throne_hall"); b2.hasLight = true; b2.lightRadius = 155.0f;
    }
    for (int sy : {16, 26}) {
        addObject(ObjType::Statue, OX + 41, OY + sy, 2, 2, "Carved Stone Guardian", "throne_hall");
        addObject(ObjType::Statue, OX + 51, OY + sy, 2, 2, "Carved Stone Guardian", "throne_hall");
    }
    for (int ty = 15; ty <= 22; ++ty) {
        auto& tl = addObject(ObjType::DiningTable, OX + 37, OY + ty, 1, 1, "Great Hall Feast Table", "throne_hall");
        if (ty == 18) { tl.hasLight = true; tl.lightRadius = 110.0f; tl.lightColor = {255, 138, 48, 255}; }
        auto& tr = addObject(ObjType::DiningTable, OX + 57, OY + ty, 1, 1, "Great Hall Feast Table", "throne_hall");
        if (ty == 18) { tr.hasLight = true; tr.lightRadius = 110.0f; tr.lightColor = {255, 138, 48, 255}; }
        if (ty % 2 == 1) {
            auto& cl = addObject(ObjType::Chair, OX + 38, OY + ty, 1, 1, "Hall Stool", "throne_hall"); cl.solid = false;
            auto& cr = addObject(ObjType::Chair, OX + 56, OY + ty, 1, 1, "Hall Stool", "throne_hall"); cr.solid = false;
        }
    }

    // 3E. ROYAL DINING HALL
    fillRect(OX + 61, OY + 6, OX + 75, OY + 18, TileType::WoodFloor, true);
    fillRect(OX + 64, OY + 7, OX + 72, OY + 10, TileType::CarpetRed, true);
    strokeRect(OX + 60, OY + 5, OX + 76, OY + 19, TileType::WallKeep);
    setTile(OX + 60, OY + 13, TileType::DoorIron); setTile(OX + 60, OY + 14, TileType::DoorIron);
    setTile(OX + 68, OY + 19, TileType::DoorWood); setTile(OX + 76, OY + 13, TileType::DoorWood);
    addRoom("dining_hall", "Royal Dining Hall", OX + 61, OY + 6, OX + 75, OY + 18, "Banquet hall stocked by cooked meals from the Castle Kitchen.");
    for (int x = 65; x <= 71; ++x) {
        auto& t = addObject(ObjType::DiningTable, OX + x, OY + 8, 1, 1, x == 68 ? "Lord's High Table" : "Royal Banquet Table", "dining_hall");
        t.royalOnly = (x == 68); t.interactDx = 0; t.interactDy = -1;
        if (x == 68) { t.hasLight = true; t.lightRadius = 115.0f; }
    }
    { auto& c = addObject(ObjType::Chair, OX + 68, OY + 7, 1, 1, "Lord's Dining Seat", "dining_hall"); c.royalOnly = true; c.solid = false; c.interactDx = 0; c.interactDy = 0; }
    for (int x = 64; x <= 72; ++x) {
        auto& t = addObject(ObjType::DiningTable, OX + x, OY + 14, 1, 1, "Banquet Table", "dining_hall"); t.interactDx = 0; t.interactDy = -1;
        if (x == 68) { t.hasLight = true; t.lightRadius = 115.0f; }
    }
    for (int cx : {65, 67, 69, 71}) {
        auto& c1 = addObject(ObjType::Chair, OX + cx, OY + 13, 1, 1, "Banquet Stool", "dining_hall"); c1.solid = false;
        auto& c2 = addObject(ObjType::Chair, OX + cx, OY + 15, 1, 1, "Banquet Stool", "dining_hall"); c2.solid = false;
    }
    { auto& b = addObject(ObjType::Brazier, OX + 61, OY + 6, 2, 2, "Dining Brazier", "dining_hall"); b.hasLight = true; b.lightRadius = 125.0f; }
    { auto& b = addObject(ObjType::Brazier, OX + 73, OY + 6, 2, 2, "Dining Brazier", "dining_hall"); b.hasLight = true; b.lightRadius = 125.0f; }

    // 3F. CASTLE KITCHEN & LARDER (Systemic Cooking Hub!)
    fillRect(OX + 61, OY + 20, OX + 75, OY + 28, TileType::StoneFloor, true);
    strokeRect(OX + 60, OY + 19, OX + 76, OY + 29, TileType::WallKeep);
    setTile(OX + 68, OY + 19, TileType::DoorWood); setTile(OX + 60, OY + 24, TileType::DoorWood);
    setTile(OX + 76, OY + 24, TileType::DoorWood); setTile(OX + 68, OY + 29, TileType::DoorWood);
    setTile(OX + 69, OY + 29, TileType::DoorWood);
    addRoom("kitchen", "Castle Kitchen & Larder", OX + 61, OY + 20, OX + 75, OY + 28, "Receives raw grain, veg & meat from farms; cooks prepare real meals here.");
    { auto& h1 = addObject(ObjType::KitchenHearth, OX + 62, OY + 21, 2, 1, "Roasting Hearth", "kitchen"); h1.hasLight = true; h1.lightRadius = 120.0f; }
    { auto& h2 = addObject(ObjType::KitchenHearth, OX + 71, OY + 21, 2, 1, "Baking Oven", "kitchen"); h2.hasLight = true; h2.lightRadius = 120.0f; }
    addObject(ObjType::PrepTable, OX + 66, OY + 24, 1, 1, "Kitchen Serving Counter", "kitchen");
    addObject(ObjType::PrepTable, OX + 67, OY + 24, 1, 1, "Kitchen Serving Counter", "kitchen");
    { auto& lr = addObject(ObjType::LarderRack, OX + 62, OY + 27, 2, 1, "Kitchen Larder (Raw Ingredients)", "kitchen"); lr.interactDx = 0; lr.interactDy = -1; }
    { auto& lr2 = addObject(ObjType::LarderRack, OX + 72, OY + 27, 2, 1, "Pantry & Wine Casks", "kitchen"); lr2.interactDx = 0; lr2.interactDy = -1; }

    // 3G. SERVANTS' WING & STEWARD'S STUDY
    fillRect(OX + 77, OY + 6, OX + 89, OY + 28, TileType::WoodFloor, true);
    strokeRect(OX + 76, OY + 5, OX + 90, OY + 29, TileType::WallKeep);
    setTile(OX + 76, OY + 13, TileType::DoorWood); setTile(OX + 76, OY + 24, TileType::DoorWood); setTile(OX + 83, OY + 29, TileType::DoorWood);
    addRoom("servants_wing", "Servants' Quarters & Study", OX + 77, OY + 6, OX + 89, OY + 28, "Quarters for Steward, cooks, and royal servants.");
    addObject(ObjType::Desk, OX + 78, OY + 7, 2, 1, "Steward's Ledger Desk", "servants_wing");
    for (int i = 0; i < 6; ++i) {
        auto& b = addObject(ObjType::Bunk, OX + 78 + (i % 3) * 4, OY + (i < 3 ? 13 : 20), 1, 2, "Household Bunk", "servants_wing");
        b.group = "staff"; b.variant = i % 4; b.interactDx = 1; b.interactDy = 1;
    }
    fillRect(OX + 87, OY + 7, OX + 89, OY + 10, TileType::PrivyFloor, true);
    { auto& p = addObject(ObjType::PrivyCommon, OX + 88, OY + 7, 1, 1, "Staff Privy", "servants_wing"); p.solid = false; p.interactDx = 0; p.interactDy = 0; }
    { auto& wb = addObject(ObjType::Washbasin, OX + 88, OY + 10, 1, 1, "Staff Washbasin", "servants_wing"); wb.interactDx = -1; wb.interactDy = 0; }
    { auto& br = addObject(ObjType::Brazier, OX + 82, OY + 16, 2, 2, "Quarters Brazier", "servants_wing"); br.hasLight = true; br.lightRadius = 115.0f; }

    // 3H. ROYAL STABLES (Fortified West Bailey Wing: OX+5..OX+17, OY+5..OY+20)
    fillRect(OX + 5, OY + 5, OX + 17, OY + 20, TileType::StableFloor, true);
    strokeRect(OX + 5, OY + 5, OX + 17, OY + 20, TileType::WallWood);
    setTile(OX + 10, OY + 20, TileType::DoorWood);
    setTile(OX + 11, OY + 20, TileType::DoorWood);
    setTile(OX + 12, OY + 20, TileType::DoorWood);
    addRoom("stables", "Royal Castle Stables", OX + 6, OY + 6, OX + 16, OY + 19, "Oak horse stalls, oat troughs & hay bales housing your warhorses & mounts.");
    addObject(ObjType::HorseTrough, OX + 7, OY + 7, 2, 1, "Royal Horse Water Trough", "stables");
    addObject(ObjType::HorseTrough, OX + 12, OY + 7, 2, 1, "Oat & Hay Trough", "stables");
    addObject(ObjType::HayBale, OX + 6, OY + 16, 1, 1, "Stable Hay Bale", "stables");
    addObject(ObjType::HayBale, OX + 15, OY + 16, 1, 1, "Stable Hay Bale", "stables");
    { auto& sb = addObject(ObjType::Bunk, OX + 15, OY + 10, 1, 2, "Stablemaster Bunk", "stables"); sb.group = "staff"; sb.variant = 3; sb.interactDx = -1; sb.interactDy = 1; }
    { auto& br = addObject(ObjType::Brazier, OX + 6, OY + 10, 2, 2, "Stables Lantern", "stables"); br.hasLight = true; br.lightRadius = 110.0f; }

    // 4. INNER COURTYARD
    fillRect(OX + 30, OY + 30, OX + 61, OY + 51, TileType::Cobblestone, false);
    addRoom("courtyard", "Inner Courtyard", OX + 30, OY + 30, OX + 61, OY + 51, "Cobblestone bailey around the carved stone fountain.");
    { auto& f = addObject(ObjType::Fountain, OX + 45, OY + 38, 3, 3, "Courtyard Stone Fountain", "courtyard"); f.interactDx = 1; f.interactDy = 3; }
    for (auto [bx, by] : std::vector<std::pair<int,int>>{{42,31},{51,31},{34,40},{57,40}}) {
        auto& br = addObject(ObjType::Brazier, OX + bx, OY + by, 2, 2, "Courtyard Brazier", "courtyard"); br.hasLight = true; br.lightRadius = 140.0f;
    }
    { auto& b1 = addObject(ObjType::Bench, OX + 40, OY + 39, 2, 1, "Courtyard Bench", "courtyard"); b1.solid = false; b1.interactDx = 0; b1.interactDy = 0; }
    { auto& b2 = addObject(ObjType::Bench, OX + 51, OY + 39, 2, 1, "Courtyard Bench", "courtyard"); b2.solid = false; b2.interactDx = 0; b2.interactDy = 0; }

    // 5. ROYAL PLEASURE GARDEN
    for (int y = OY + 31; y <= OY + 60; ++y)
        for (int x = OX + 5; x <= OX + 28; ++x)
            setTile(x, y, hash2Df(x, y, 321) > 0.65f ? TileType::GrassFlower : TileType::Grass);
    strokeRect(OX + 5, OY + 31, OX + 29, OY + 60, TileType::Hedge);
    fillRect(OX + 29, OY + 38, OX + 29, OY + 41, TileType::GardenGravel);
    fillRect(OX + 29, OY + 51, OX + 29, OY + 53, TileType::GardenGravel);
    fillRect(OX + 16, OY + 33, OX + 18, OY + 58, TileType::GardenGravel);
    fillRect(OX + 7, OY + 44, OX + 28, OY + 46, TileType::GardenGravel);
    fillRect(OX + 18, OY + 39, OX + 28, OY + 40, TileType::GardenGravel);
    fillRect(OX + 18, OY + 51, OX + 28, OY + 52, TileType::GardenGravel);
    fillRect(OX + 14, OY + 42, OX + 20, OY + 48, TileType::MarbleFloor);
    fillRect(OX + 7, OY + 49, OX + 13, OY + 57, TileType::Water);
    fillRect(OX + 10, OY + 52, OX + 10, OY + 54, TileType::BridgeWood);
    fillRect(OX + 7, OY + 33, OX + 13, OY + 39, TileType::TilledSoil);
    addRoom("royal_garden", "Royal Pleasure Garden", OX + 5, OY + 31, OX + 28, OY + 60, "Hedged gardens, marble gazebo, rose beds, and koi pond.");
    { auto& b1 = addObject(ObjType::Bench, OX + 16, OY + 43, 2, 1, "Gazebo Bench", "royal_garden"); b1.solid = false; b1.interactDx = 0; b1.interactDy = 0; }
    { auto& b2 = addObject(ObjType::Bench, OX + 16, OY + 47, 2, 1, "Gazebo Bench", "royal_garden"); b2.solid = false; b2.interactDx = 0; b2.interactDy = 0; }
    { auto& l1 = addObject(ObjType::Brazier, OX + 13, OY + 41, 2, 2, "Garden Brazier", "royal_garden"); l1.hasLight = true; l1.lightRadius = 115.0f; }
    { auto& l2 = addObject(ObjType::Brazier, OX + 19, OY + 48, 2, 2, "Garden Brazier", "royal_garden"); l2.hasLight = true; l2.lightRadius = 115.0f; }
    addObject(ObjType::TreeOak, OX + 22, OY + 33, 3, 3, "Ancient Oak", "royal_garden");
    addObject(ObjType::TreeOak, OX + 23, OY + 54, 3, 3, "Garden Oak", "royal_garden");
    addObject(ObjType::TreeOak, OX + 7, OY + 41, 3, 3, "Weeping Tree", "royal_garden");
    for (auto [rx, ry] : std::vector<std::pair<int,int>>{{21,42},{23,42},{25,42},{21,48},{23,48},{25,48},{15,55},{19,55}})
        addObject(ObjType::RoseBush, OX + rx, OY + ry, 1, 1, "Royal Rose Bush", "royal_garden");
    { auto& gw = addObject(ObjType::GardenWork, OX + 10, OY + 36, 1, 1, "Royal Herb Bed", "royal_garden"); gw.solid = false; gw.interactDx = 0; gw.interactDy = 0; }

    // 6. TRAINING YARD (East gate opens right onto north-east road!)
    fillRect(OX + 62, OY + 30, OX + 90, OY + 44, TileType::DirtPath, false);
    fillRect(OX + 65, OY + 32, OX + 86, OY + 42, TileType::SandPit, false);
    fillRect(OX + 87, OY + 36, OX + 90, OY + 39, TileType::RoadStone, false);
    addRoom("training_yard", "Garrison Training Yard", OX + 62, OY + 30, OX + 90, OY + 44, "Sparring sands and archery butts for your 20 soldiers.");
    for (int i = 0; i < 5; ++i) addObject(ObjType::TrainingDummy, OX + 67 + i * 4, OY + 34, 1, 1, "Sparring Dummy", "training_yard");
    for (int i = 0; i < 3; ++i) { auto& a = addObject(ObjType::ArcheryTarget, OX + 86, OY + 33 + i * 2, 1, 1, "Archery Target", "training_yard"); a.interactDx = -4; a.interactDy = 0; }
    addObject(ObjType::WeaponRack, OX + 64, OY + 41, 1, 1, "Yard Weapon Rack", "training_yard");
    addObject(ObjType::WeaponRack, OX + 66, OY + 41, 1, 1, "Yard Weapon Rack", "training_yard");
    { auto& b1 = addObject(ObjType::Brazier, OX + 63, OY + 32, 2, 2, "Yard Brazier", "training_yard"); b1.hasLight = true; b1.lightRadius = 130.0f; }
    { auto& b2 = addObject(ObjType::Brazier, OX + 81, OY + 41, 2, 2, "Yard Brazier", "training_yard"); b2.hasLight = true; b2.lightRadius = 130.0f; }

    // 7. BARRACKS HALL (20 Soldiers + 20 Bunks!)
    fillRect(OX + 63, OY + 45, OX + 90, OY + 63, TileType::WoodFloor, true);
    strokeRect(OX + 62, OY + 45, OX + 90, OY + 63, TileType::WallWood);
    setTile(OX + 62, OY + 53, TileType::DoorWood); setTile(OX + 62, OY + 54, TileType::DoorWood); setTile(OX + 62, OY + 55, TileType::DoorWood);
    setTile(OX + 76, OY + 45, TileType::DoorWood); setTile(OX + 77, OY + 45, TileType::DoorWood);
    setTile(OX + 70, OY + 63, TileType::DoorWood); setTile(OX + 71, OY + 63, TileType::DoorWood);
    addRoom("barracks", "Garrison Barracks Hall (20)", OX + 63, OY + 46, OX + 89, OY + 62, "20 soldier bunks, mess table, armory racks, and hearth.");
    for (int i = 0; i < 10; ++i) {
        int bx = OX + 65 + i * 2 + (i >= 5 ? 2 : 0);
        auto& bT = addObject(ObjType::Bunk, bx, OY + 47, 1, 2, "Soldier Bunk #" + std::to_string(i + 1), "barracks");
        bT.group = "army"; bT.bunkIdx = i; bT.variant = i % 4; bT.interactDx = 0; bT.interactDy = 2;
        auto& bB = addObject(ObjType::Bunk, bx, OY + 60, 1, 2, "Soldier Bunk #" + std::to_string(i + 11), "barracks");
        bB.group = "army"; bB.bunkIdx = i + 10; bB.variant = (i + 2) % 4; bB.interactDx = 0; bB.interactDy = -1;
    }
    for (int tx = 68; tx <= 75; ++tx) {
        auto& m = addObject(ObjType::MessTable, OX + tx, OY + 54, 1, 1, "Barracks Mess Table", "barracks");
        m.interactDx = 0; m.interactDy = -1;
        if (tx == 71) { m.hasLight = true; m.lightRadius = 110.0f; }
    }
    { auto& h = addObject(ObjType::Hearth, OX + 82, OY + 54, 2, 1, "Barracks Hearth", "barracks"); h.hasLight = true; h.lightRadius = 155.0f; }
    addObject(ObjType::WeaponRack, OX + 88, OY + 52, 1, 1, "Armory Rack", "barracks");
    addObject(ObjType::WeaponRack, OX + 88, OY + 56, 1, 1, "Armory Rack", "barracks");
    { auto& br = addObject(ObjType::Brazier, OX + 64, OY + 50, 2, 2, "Barracks Brazier", "barracks"); br.hasLight = true; br.lightRadius = 125.0f; }

    // 8. GARRISON LATRINE HOUSE
    fillRect(OX + 63, OY + 64, OX + 76, OY + 70, TileType::PrivyFloor, true);
    strokeRect(OX + 62, OY + 64, OX + 76, OY + 70, TileType::WallStone);
    setTile(OX + 70, OY + 64, TileType::DoorWood); setTile(OX + 71, OY + 64, TileType::DoorWood); setTile(OX + 62, OY + 67, TileType::DoorWood);
    addRoom("latrines", "Garrison Latrine House", OX + 63, OY + 65, OX + 75, OY + 69, "Communal stone latrines and washbasins.");
    for (int i = 0; i < 6; ++i) {
        auto& p = addObject(ObjType::PrivyCommon, OX + 64 + i * 2, OY + 69, 1, 1, "Latrine Stall #" + std::to_string(i + 1), "latrines");
        p.solid = false; p.interactDx = 0; p.interactDy = 0;
    }
    addObject(ObjType::Washbasin, OX + 64, OY + 65, 1, 1, "Garrison Washbasin", "latrines");
    addObject(ObjType::Washbasin, OX + 74, OY + 65, 1, 1, "Garrison Washbasin", "latrines");

    // 9. ARTISAN LODGINGS
    fillRect(OX + 77, OY + 64, OX + 90, OY + 70, TileType::WoodFloor, true);
    strokeRect(OX + 76, OY + 64, OX + 90, OY + 70, TileType::WallWood);
    setTile(OX + 83, OY + 63, TileType::DoorWood); setTile(OX + 83, OY + 64, TileType::DoorWood); setTile(OX + 76, OY + 67, TileType::DoorWood);
    addRoom("lodgings", "Artisan & Laborer Quarters", OX + 77, OY + 65, OX + 89, OY + 69, "Lodgings for merchants, smith, gardener, and laborers.");
    for (int i = 0; i < 6; ++i) {
        auto& b = addObject(ObjType::Bunk, OX + 78 + i * 2, OY + 68, 1, 2, "Artisan Bunk", "lodgings");
        b.group = "town"; b.variant = (i + 1) % 4; b.interactDx = 0; b.interactDy = -1;
    }

    // 10. MARKET SQUARE & SMITHY
    fillRect(OX + 30, OY + 52, OX + 61, OY + 70, TileType::Cobblestone, false);
    addRoom("market", "Market Square & Smithy", OX + 30, OY + 52, OX + 61, OY + 70, "Stalls selling real bread & roast cooked from farm ingredients, plus the Forge.");
    addObject(ObjType::MarketStall, OX + 34, OY + 55, 2, 1, "Baker's Bread Stall (4 Ag)", "market");
    addObject(ObjType::MarketStall, OX + 41, OY + 55, 2, 1, "Butcher's Roast Stall (4 Ag)", "market");
    { auto& fg = addObject(ObjType::Forge, OX + 54, OY + 54, 2, 1, "Blacksmith's Forge & Anvil", "market"); fg.hasLight = true; fg.lightRadius = 140.0f; fg.lightColor = {255, 118, 42, 255}; fg.interactDx = 1; fg.interactDy = 1; }
    addObject(ObjType::Crates, OX + 58, OY + 54, 1, 1, "Iron Ingots", "market");
    addObject(ObjType::Crates, OX + 32, OY + 55, 1, 1, "Grain Sacks", "market");
    // CASTLE STORAGE YARD (Wood, Coal, Iron Ore & Imported Caravan Luxuries: OX+53..OX+61, OY+60..OY+69)
    fillRect(OX + 53, OY + 60, OX + 61, OY + 69, TileType::StoneFloor, false);
    addRoom("storage_yard", "Castle Supply & Fuel Yard", OX + 53, OY + 60, OX + 61, OY + 69, "Central castle storage for timber, coal, iron ore, and imported foreign luxuries.");
    addObject(ObjType::StoragePile, OX + 54, OY + 61, 2, 1, "Timber & Firewood Stack", "storage_yard");
    addObject(ObjType::StoragePile, OX + 58, OY + 61, 2, 1, "Coal & Charcoal Bin", "storage_yard");
    addObject(ObjType::StoragePile, OX + 54, OY + 65, 2, 1, "Iron Ore & Steel Ingots", "storage_yard");
    addObject(ObjType::StoragePile, OX + 58, OY + 65, 2, 1, "Imported Spices, Salt & Wine Vault", "storage_yard");
    for (auto [bx, by] : std::vector<std::pair<int,int>>{{43,67},{51,67},{37,60}}) {
        auto& br = addObject(ObjType::Brazier, OX + bx, OY + by, 2, 2, "Market Brazier", "market"); br.hasLight = true; br.lightRadius = 135.0f;
    }

    // 11. GARRISON TAVERN
    fillRect(OX + 5, OY + 61, OX + 28, OY + 70, TileType::WoodFloor, true);
    strokeRect(OX + 5, OY + 61, OX + 29, OY + 70, TileType::WallWood);
    setTile(OX + 29, OY + 65, TileType::DoorWood); setTile(OX + 29, OY + 66, TileType::DoorWood);
    addRoom("tavern", "The Boar & Halberd Tavern", OX + 6, OY + 62, OX + 28, OY + 69, "Castle alehouse where soldiers & workers eat, drink, gossip, and shift loyalties.");
    addObject(ObjType::TavernBar, OX + 8, OY + 62, 2, 1, "Tavern Ale & Stew Bar (3 Ag)", "tavern");
    { auto& h = addObject(ObjType::Hearth, OX + 14, OY + 62, 2, 1, "Tavern Fireplace", "tavern"); h.hasLight = true; h.lightRadius = 145.0f; }
    for (auto [tx, ty] : std::vector<std::pair<int,int>>{{10,66},{16,66},{22,66},{22,63}}) {
        auto& tbl = addObject(ObjType::TavernTable, OX + tx, OY + ty, 1, 1, "Tavern Table", "tavern");
        if (tx == 16) { tbl.hasLight = true; tbl.lightRadius = 95.0f; }
        auto& c1 = addObject(ObjType::Chair, OX + tx, OY + ty + 1, 1, 1, "Tavern Stool", "tavern"); c1.solid = false;
        auto& c2 = addObject(ObjType::Chair, OX + tx, OY + ty - 1, 1, 1, "Tavern Stool", "tavern"); c2.solid = false;
    }
    { auto& b = addObject(ObjType::Bunk, OX + 6, OY + 67, 1, 2, "Tavern Bunk", "tavern"); b.group = "town"; b.variant = 3; b.interactDx = 1; b.interactDy = 1; }

    // =========================================================================
    // 12. SURROUNDING SHIRE: RIVER SYX, FOREST, IRON MINE, KILN, FARMS, RANCH & VILLAGE!
    // =========================================================================
    buildRiverAndNorthernWilds();
    buildWestFarms();
    buildEastLivestockFarms();
    buildSouthVillageAndRoads();

    // Flag fire & fuel logistics on every Brazier, Hearth, Kitchen Oven, Forge & Kiln!
    lightSources.clear();
    for (auto& o : objects) {
        if (o.type == ObjType::Brazier || o.type == ObjType::Hearth) {
            o.burnsFuel = true; o.usesCoal = false; o.fuel = 85.0f + (o.id % 15);
        } else if (o.type == ObjType::KitchenHearth || o.type == ObjType::Forge || o.type == ObjType::CharcoalKiln) {
            o.burnsFuel = true; o.usesCoal = (o.type != ObjType::CharcoalKiln); o.fuel = 90.0f;
        }
        if (o.hasLight) {
            lightSources.push_back({
                o.id,
                (o.tx + o.w * 0.5f) * TILE_SIZE,
                (o.ty + o.h * 0.5f) * TILE_SIZE,
                o.lightRadius, o.lightColor,
                std::fmod(o.id * 1.37f, 6.283f), true
            });
        }
    }
}

void WorldMap::buildRiverAndNorthernWilds() {
    // 1. RIVER SYX — Meandering freshwater river feeding shire groundwater, deer & wolves!
    // Flows along far western valley (x=0..1, y=2..114) and across southern marsh (y=112..114, x=0..143)
    for (int y = 0; y < h; ++y) {
        int rx = (y < 24) ? 1 : (y < 76 ? 0 : 1);
        setTile(rx, y, TileType::Water);
        setTile(rx + 1, y, TileType::Water);
    }
    for (int x = 0; x < w; ++x) {
        int ry = 113 + ((x / 18) % 2 == 0 ? 0 : -1);
        setTile(x, ry, TileType::Water);
        setTile(x, ry + 1, TileType::Water);
    }

    // 2. NORTHERN TIMBER WOODS & WOODCUTTER'S CAMP (x = 4..24, y = 2..13)
    addRoom("north_forest", "Northern Timber Woods", 4, 2, 24, 13, "Living growing oak forest where Woodcutters fell mature trees for timber & firewood.");
    fillRect(15, 9, 17, 23, TileType::DirtPath); // Logging trail south to West Farm Road!
    fillRect(6, 5, 13, 11, TileType::WoodFloor, true);
    strokeRect(6, 5, 13, 11, TileType::WallWood);
    setTile(13, 9, TileType::DoorWood);
    addObject(ObjType::TimberRack, 8, 6, 2, 1, "Woodcutter Timber Pile", "north_forest");
    { auto& b1 = addObject(ObjType::Bunk, 7, 9, 1, 2, "Woodcutter Bunk", "north_forest"); b1.group = "forest"; b1.variant = 0; b1.interactDx = 1; b1.interactDy = 0; }
    { auto& b2 = addObject(ObjType::Bunk, 10, 9, 1, 2, "Woodcutter Bunk", "north_forest"); b2.group = "forest"; b2.variant = 1; b2.interactDx = 1; b2.interactDy = 0; }
    { auto& h = addObject(ObjType::Hearth, 11, 6, 2, 1, "Lumberjack Hearth", "north_forest"); h.hasLight = true; h.lightRadius = 95.0f; }

    // 3. NORTH-EAST IRON MINE CRAG & CHARCOAL KILNS (x = 117..142, y = 2..14)
    addRoom("iron_mine", "North-East Iron Mine & Kilns", 117, 2, 142, 14, "Rocky iron ore seams mined by Miners and earthen kilns where Colliers burn wood into coal.");
    fillRect(128, 2, 142, 10, TileType::RockOre);
    fillRect(126, 4, 132, 12, TileType::DirtPath);
    fillRect(121, 10, 124, 28, TileType::RoadStone); // Mine Road south into East Castle Road!
    addObject(ObjType::IronVein, 133, 5, 2, 1, "Rich Iron Ore Seam", "iron_mine");
    addObject(ObjType::IronVein, 133, 8, 2, 1, "Deep Iron Ore Vein", "iron_mine");
    addObject(ObjType::IronVein, 130, 3, 2, 1, "Surface Iron Crag", "iron_mine");
    { auto& k1 = addObject(ObjType::CharcoalKiln, 119, 4, 2, 2, "Charcoal Kiln #1 (Wood -> Coal)", "iron_mine"); k1.hasLight = true; k1.lightRadius = 115.0f; k1.lightColor = {255, 110, 36, 255}; }
    { auto& k2 = addObject(ObjType::CharcoalKiln, 123, 4, 2, 2, "Charcoal Kiln #2 (Wood -> Coal)", "iron_mine"); k2.hasLight = true; k2.lightRadius = 115.0f; k2.lightColor = {255, 110, 36, 255}; }
    // Miners & Colliers Cabin
    fillRect(118, 9, 126, 14, TileType::WoodFloor, true);
    strokeRect(118, 9, 126, 14, TileType::WallWood);
    setTile(122, 14, TileType::DoorWood);
    for (int i = 0; i < 3; ++i) {
        auto& b = addObject(ObjType::Bunk, 119 + i * 2, 11, 1, 2, "Miner/Collier Bunk", "iron_mine");
        b.group = "mine"; b.variant = (i + 2) % 4; b.interactDx = 0; b.interactDy = -1;
    }
}

void WorldMap::initHydrologyAndGrass() {
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            float minWaterDist = 40.0f;
            for (int dy = -12; dy <= 12; dy += 2) {
                for (int dx = -12; dx <= 12; dx += 2) {
                    if (getTile(x + dx, y + dy) == TileType::Water) {
                        minWaterDist = std::min(minWaterDist, std::hypot(float(dx), float(dy)));
                    }
                }
            }
            float m = clampf(0.42f + (1.0f - std::min(1.0f, minWaterDist / 14.0f)) * 0.55f, 0.25f, 1.0f);
            soilMoisture[idx(x, y)] = m;
            grassGrowth[idx(x, y)] = clampf(0.55f + m * 0.4f, 0.2f, 1.0f);
        }
    }
}

void WorldMap::buildWestFarms() {
    // West Shire Agricultural Wheat & Vegetable Farms (x = 2..22, y = 14..74)
    addRoom("west_farms", "West Shire Agricultural Farms", 2, 14, 22, 74, "Golden wheat fields, root vegetable plots, gristmill, and farm granary.");

    // Trade Road connecting Farm Barn & Fields -> East through Castle West Postern Gate (x=25, y=23..26) AND South to Village Crossroads!
    fillRect(15, 23, 24, 26, TileType::RoadStone);
    fillRect(15, 26, 17, 80, TileType::RoadStone);

    // Farm Granary & Farmhouse (x = 4..14, y = 16..27)
    fillRect(4, 16, 14, 27, TileType::WoodFloor, true);
    strokeRect(4, 16, 14, 27, TileType::WallWood);
    setTile(14, 23, TileType::DoorWood);
    setTile(14, 24, TileType::DoorWood);
    setTile(9, 27, TileType::DoorWood);
    { auto& g1 = addObject(ObjType::GranaryBin, 5, 17, 2, 1, "Farm Grain Silo", "west_farms"); g1.interactDx = 0; g1.interactDy = 1; }
    { auto& g2 = addObject(ObjType::GranaryBin, 8, 17, 2, 1, "Vegetable Cellar Crates", "west_farms"); g2.interactDx = 0; g2.interactDy = 1; }
    { auto& h = addObject(ObjType::Hearth, 11, 17, 2, 1, "Farmhouse Hearth", "west_farms"); h.hasLight = true; h.lightRadius = 115.0f; }
    for (int i = 0; i < 4; ++i) {
        auto& b = addObject(ObjType::Bunk, 5 + i * 2, 24, 1, 2, "Farmer Bunk", "west_farms");
        b.group = "farm"; b.variant = i % 4; b.interactDx = 0; b.interactDy = -1;
    }
    // Farm Outhouse Privy
    fillRect(4, 12, 7, 15, TileType::PrivyFloor, true);
    strokeRect(4, 12, 7, 15, TileType::WallWood);
    setTile(7, 13, TileType::DoorWood);
    { auto& p = addObject(ObjType::PrivyCommon, 5, 13, 1, 1, "Farm Outhouse", "west_farms"); p.solid = false; p.interactDx = 0; p.interactDy = 0; }

    // Windmill / Gristmill beside the farm road
    addObject(ObjType::Windmill, 19, 17, 3, 3, "Shire Windmill & Gristmill", "west_farms");

    // Expansive Golden Wheat Fields (x=3..13, y=30..50)
    fillRect(3, 30, 13, 50, TileType::WheatCrop);
    // Dirt footpaths dividing wheat rows
    fillRect(3, 40, 13, 40, TileType::DirtPath);
    fillRect(8, 30, 8, 50, TileType::DirtPath);

    // Root Vegetable & Cabbage Plots (x=3..13, y=54..72)
    fillRect(3, 54, 13, 72, TileType::TilledSoil);
    fillRect(3, 63, 13, 63, TileType::DirtPath);
    fillRect(8, 54, 8, 72, TileType::DirtPath);

    // Roadside Brazier Lantern
    { auto& br = addObject(ObjType::Brazier, 18, 27, 2, 2, "Farm Road Lantern", "west_farms"); br.hasLight = true; br.lightRadius = 115.0f; }
    addObject(ObjType::TreeOak, 19, 44, 3, 3, "Orchard Oak", "west_farms");
    addObject(ObjType::TreeOak, 19, 62, 3, 3, "Field Oak", "west_farms");
}

void WorldMap::buildEastLivestockFarms() {
    // East Shire Animal Livestock Pastures & Butcher Barn (x = 117..141, y = 14..74)
    addRoom("east_ranch", "East Shire Livestock Farms", 117, 14, 141, 74, "Pig pens, sheep & cattle pastures, and butcher barn supplying Castle meat.");

    // Trade Road from East Castle Gate (x=113..114, y=37..40) -> Livestock Barn & South to Village Crossroads!
    fillRect(115, 37, 124, 40, TileType::RoadStone);
    fillRect(121, 28, 123, 80, TileType::RoadStone);

    // Herdsman's Barn & Butcher Shed (x = 118..136, y = 16..27)
    fillRect(118, 16, 136, 27, TileType::WoodFloor, true);
    strokeRect(118, 16, 136, 27, TileType::WallWood);
    setTile(122, 27, TileType::DoorWood);
    setTile(123, 27, TileType::DoorWood);
    setTile(130, 27, TileType::DoorWood);
    { auto& bb1 = addObject(ObjType::ButcherBlock, 120, 18, 2, 1, "Ranch Butcher Block & Meat Rack", "east_ranch"); bb1.interactDx = 0; bb1.interactDy = 1; }
    { auto& bb2 = addObject(ObjType::ButcherBlock, 124, 18, 2, 1, "Smokehouse Meat Storage", "east_ranch"); bb2.interactDx = 0; bb2.interactDy = 1; }
    { auto& h = addObject(ObjType::Hearth, 132, 17, 2, 1, "Ranch Smokehouse Hearth", "east_ranch"); h.hasLight = true; h.lightRadius = 120.0f; }
    for (int i = 0; i < 3; ++i) {
        auto& b = addObject(ObjType::Bunk, 128 + i * 2, 24, 1, 2, "Herdsman Bunk", "east_ranch");
        b.group = "ranch"; b.variant = (i + 1) % 4; b.interactDx = 0; b.interactDy = -1;
    }
    // Ranch Outhouse
    fillRect(137, 17, 140, 21, TileType::PrivyFloor, true);
    strokeRect(137, 17, 140, 21, TileType::WallWood);
    setTile(137, 19, TileType::DoorWood);
    { auto& p = addObject(ObjType::PrivyCommon, 139, 19, 1, 1, "Ranch Outhouse", "east_ranch"); p.solid = false; p.interactDx = 0; p.interactDy = 0; }

    // 1. Pig Pen (North-East Pasture: x=126..140, y=30..43)
    fillRect(126, 30, 140, 43, TileType::DirtPath);
    fillRect(127, 31, 139, 42, TileType::PastureGrass);
    strokeRect(126, 30, 140, 43, TileType::FenceWood);
    setTile(126, 36, TileType::DirtPath); setTile(126, 37, TileType::DirtPath);
    addObject(ObjType::HayBale, 133, 35, 1, 1, "Pig Trough & Straw", "east_ranch");

    // 2. Sheep Pasture (Mid-East: x=126..140, y=46..58)
    fillRect(126, 46, 140, 58, TileType::PastureGrass);
    strokeRect(126, 46, 140, 58, TileType::FenceWood);
    setTile(126, 52, TileType::DirtPath); setTile(126, 53, TileType::DirtPath);
    addObject(ObjType::HayBale, 133, 52, 1, 1, "Sheep Hay Rack", "east_ranch");

    // 3. Cattle Paddock (South-East: x=126..140, y=61..73)
    fillRect(126, 61, 140, 73, TileType::PastureGrass);
    strokeRect(126, 61, 140, 73, TileType::FenceWood);
    setTile(126, 67, TileType::DirtPath); setTile(126, 68, TileType::DirtPath);
    addObject(ObjType::HayBale, 133, 66, 1, 1, "Cattle Hay Bale", "east_ranch");

    { auto& br = addObject(ObjType::Brazier, 118, 34, 2, 2, "East Gate Road Lantern", "east_ranch"); br.hasLight = true; br.lightRadius = 115.0f; }
    addObject(ObjType::TreeOak, 117, 50, 3, 3, "Pasture Oak", "east_ranch");
    addObject(ObjType::TreeOak, 117, 64, 3, 3, "Pasture Oak", "east_ranch");
}

void WorldMap::buildSouthVillageAndRoads() {
    const int OX = CASTLE_OX;
    const int OY = CASTLE_OY;

    // 1. King's Highway from South Gatehouse -> Village Square -> Timber Bridge over River Syx!
    fillRect(OX + 45, OY + 73, OX + 50, 115, TileType::RoadStone);
    fillRect(OX + 45, 112, OX + 50, 115, TileType::BridgeWood);

    // 2. Shire East-West Trade Road linking West Farms <-> King's Road <-> East Livestock Farms!
    fillRect(15, 78, 123, 80, TileType::RoadStone);

    // 2B. Syxhold Village Defensive Timber Palisade Wall with 4 Gate Openings!
    strokeRect(26, 81, 108, 110, TileType::PalisadeWall);
    fillRect(OX + 45, 81, OX + 50, 81, TileType::RoadStone); // North Gate
    fillRect(OX + 45, 110, OX + 50, 110, TileType::RoadStone); // South Gate
    fillRect(26, 95, 26, 97, TileType::DirtPath); // West Gate
    fillRect(108, 89, 108, 91, TileType::DirtPath); // East Gate

    // 3. SYXHOLD VILLAGE SQUARE (x = 58..82, y = 83..98)
    fillRect(58, 83, 82, 98, TileType::Cobblestone);
    addRoom("village", "Syxhold Shire Village", 22, 82, 116, 112, "Peasant cottages, village well, bakehouse tavern, and shire crossroads.");
    addObject(ObjType::Well, 68, 89, 2, 2, "Syxhold Village Well", "village");
    { auto& b1 = addObject(ObjType::Brazier, 63, 85, 2, 2, "Village Square Lantern", "village"); b1.hasLight = true; b1.lightRadius = 125.0f; }
    { auto& b2 = addObject(ObjType::Brazier, 75, 93, 2, 2, "Village Square Lantern", "village"); b2.hasLight = true; b2.lightRadius = 125.0f; }
    addObject(ObjType::Bench, 63, 91, 2, 1, "Village Bench", "village");

    // 4. Village Bakehouse & Alehouse (East of Square: x = 85..103, y = 84..95)
    fillRect(85, 84, 103, 95, TileType::WoodFloor, true);
    strokeRect(85, 84, 103, 95, TileType::WallWood);
    setTile(85, 89, TileType::DoorWood); setTile(85, 90, TileType::DoorWood);
    fillRect(83, 89, 84, 90, TileType::RoadStone);
    addObject(ObjType::TavernBar, 87, 85, 2, 1, "Village Ale & Bread Counter (3 Ag)", "village");
    { auto& h = addObject(ObjType::Hearth, 94, 85, 2, 1, "Village Bakehouse Oven", "village"); h.hasLight = true; h.lightRadius = 130.0f; }
    for (int tx : {89, 95, 100}) {
        addObject(ObjType::TavernTable, tx, 90, 1, 1, "Village Tavern Table", "village");
        auto& c1 = addObject(ObjType::Chair, tx, 89, 1, 1, "Stool", "village"); c1.solid = false;
        auto& c2 = addObject(ObjType::Chair, tx, 91, 1, 1, "Stool", "village"); c2.solid = false;
    }

    // 5. Village Communal Outhouse Latrines (South of Square: x = 58..64, y = 101..106)
    fillRect(58, 101, 64, 106, TileType::PrivyFloor, true);
    strokeRect(58, 101, 64, 106, TileType::WallWood);
    setTile(61, 101, TileType::DoorWood);
    { auto& p1 = addObject(ObjType::PrivyCommon, 59, 105, 1, 1, "Village Outhouse #1", "village"); p1.solid = false; p1.interactDx = 0; p1.interactDy = 0; }
    { auto& p2 = addObject(ObjType::PrivyCommon, 62, 105, 1, 1, "Village Outhouse #2", "village"); p2.solid = false; p2.interactDx = 0; p2.interactDy = 0; }
    addObject(ObjType::Washbasin, 63, 102, 1, 1, "Village Wash Trough", "village");

    // 6. Six Timber Peasant Cottages lining the Village Lanes (West & South-East of Square)
    struct Cottage { int x, y; const char* grp; int bunks; };
    Cottage cottages[6] = {
        {30, 84, "village", 2}, {44, 84, "village", 2},
        {30, 99, "farm",    2}, {44, 99, "village", 2},
        {78, 100,"ranch",   2}, {94, 100,"village", 2}
    };
    int cottageIdx = 0;
    for (const auto& ct : cottages) {
        fillRect(ct.x, ct.y, ct.x + 10, ct.y + 8, TileType::WoodFloor, true);
        strokeRect(ct.x, ct.y, ct.x + 10, ct.y + 8, TileType::WallWood);
        setTile(ct.x + 5, ct.y, TileType::DoorWood);
        fillRect(ct.x + 5, ct.y - 3, ct.x + 5, ct.y - 1, TileType::DirtPath);
        auto& h = addObject(ObjType::Hearth, ct.x + 7, ct.y + 1, 2, 1, "Cottage Hearth", "village");
        h.hasLight = true; h.lightRadius = 95.0f;
        for (int b = 0; b < ct.bunks; ++b) {
            auto& bk = addObject(ObjType::Bunk, ct.x + 2 + b * 3, ct.y + 5, 1, 2, "Cottage Bunk", "village");
            bk.group = ct.grp; bk.variant = (cottageIdx + b) % 4; bk.interactDx = 0; bk.interactDy = -1;
        }
        // Small backyard vegetable patch
        fillRect(ct.x + 1, ct.y + 9, ct.x + 6, ct.y + 11, TileType::TilledSoil);
        cottageIdx++;
    }
    // Dirt lane connecting western cottages to Village Square
    fillRect(30, 96, 57, 97, TileType::DirtPath);

    // Scenic Wildwood Trees around the Shire
    for (auto [tx, ty] : std::vector<std::pair<int,int>>{
        {2,4},{10,4},{30,0},{60,0},{96,0},{124,4},{136,4},
        {6,86},{16,96},{22,106},{114,86},{126,96},{134,106},{72,108}
    }) {
        auto& t = addObject(ObjType::TreeOak, tx, ty, 3, 3, "Shire Wildwood Oak", "");
        t.solid = false;
    }
}

void WorldMap::rebuildSolidGrid() {
    std::fill(solid.begin(), solid.end(), 0);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            TileType t = getTile(x, y);
            if (isWallTile(t) || t == TileType::Hedge || t == TileType::Water || t == TileType::FenceWood || t == TileType::RockOre) {
                solid[idx(x, y)] = 1;
            }
        }
    }
    for (const auto& o : objects) {
        if (!o.solid) continue;
        for (int dy = 0; dy < o.h; ++dy)
            for (int dx = 0; dx < o.w; ++dx)
                if (inBounds(o.tx + dx, o.ty + dy)) solid[idx(o.tx + dx, o.ty + dy)] = 1;
    }
}

std::vector<IVec2> WorldMap::findPath(int sx, int sy, int gx, int gy, int maxNodes) const {
    IVec2 start = findNearestWalkable(sx, sy, 3);
    IVec2 goal = findNearestWalkable(gx, gy, 3);
    if (start.x == goal.x && start.y == goal.y) return {};

    const int total = w * h;
    std::vector<float> gScore(total, 1e9f);
    std::vector<int> cameFrom(total, -1);
    std::vector<uint8_t> closed(total, 0);

    int startIdx = start.y * w + start.x;
    int goalIdx = goal.y * w + goal.x;
    gScore[startIdx] = 0.0f;

    struct Node { int idx; float f; };
    std::vector<Node> heap;
    heap.reserve(512);
    auto push = [&](int i, float f) {
        heap.push_back({i, f});
        size_t pos = heap.size() - 1;
        while (pos > 0) {
            size_t p = (pos - 1) >> 1;
            if (heap[p].f <= heap[pos].f) break;
            std::swap(heap[p], heap[pos]);
            pos = p;
        }
    };
    auto pop = [&]() {
        Node top = heap[0];
        heap[0] = heap.back();
        heap.pop_back();
        size_t pos = 0, n = heap.size();
        while (true) {
            size_t sm = pos, l = (pos << 1) + 1, r = l + 1;
            if (l < n && heap[l].f < heap[sm].f) sm = l;
            if (r < n && heap[r].f < heap[sm].f) sm = r;
            if (sm == pos) break;
            std::swap(heap[pos], heap[sm]);
            pos = sm;
        }
        return top.idx;
    };

    push(startIdx, std::hypot(float(goal.x - start.x), float(goal.y - start.y)));
    static const int dirs[8][2] = {{1,0},{-1,0},{0,1},{0,-1},{1,1},{-1,1},{1,-1},{-1,-1}};
    static const float costs[8] = {1.0f,1.0f,1.0f,1.0f,1.414f,1.414f,1.414f,1.414f};

    int explored = 0;
    while (!heap.empty() && explored < maxNodes) {
        int curr = pop();
        if (curr == goalIdx) {
            std::vector<IVec2> path;
            int c = curr;
            while (c != -1 && c != startIdx) {
                path.push_back({c % w, c / w});
                c = cameFrom[c];
            }
            std::reverse(path.begin(), path.end());
            return path;
        }
        if (closed[curr]) continue;
        closed[curr] = 1;
        ++explored;

        int cx = curr % w, cy = curr / w;
        float cg = gScore[curr];
        for (int d = 0; d < 8; ++d) {
            int nx = cx + dirs[d][0], ny = cy + dirs[d][1];
            if (!isWalkable(nx, ny)) continue;
            if (d >= 4 && (!isWalkable(cx + dirs[d][0], cy) || !isWalkable(cx, cy + dirs[d][1]))) continue;
            int nIdx = ny * w + nx;
            if (closed[nIdx]) continue;
            float ng = cg + costs[d];
            if (ng < gScore[nIdx]) {
                gScore[nIdx] = ng;
                cameFrom[nIdx] = curr;
                push(nIdx, ng + std::hypot(float(goal.x - nx), float(goal.y - ny)));
            }
        }
    }
    return {};
}
