#pragma once

#include "types.h"
#include <vector>
#include <string>

constexpr int CASTLE_OX = 22;
constexpr int CASTLE_OY = 1;

class WorldMap {
public:
    int w = MAP_W;
    int h = MAP_H;
    std::vector<TileType> tiles;
    std::vector<uint8_t> solid;
    std::vector<uint8_t> indoor;
    // Systemic ecological hydrology & grass biomass per tile!
    std::vector<float> soilMoisture; // 0..1 (fed by River Syx & Rain)
    std::vector<float> grassGrowth;  // 0..1 (grows from soilMoisture, eaten by Deer!)
    std::vector<Room> rooms;
    std::vector<WorldObject> objects;
    std::vector<LightSource> lightSources;

    WorldMap();

    int idx(int x, int y) const { return y * w + x; }
    bool inBounds(int x, int y) const { return x >= 0 && y >= 0 && x < w && y < h; }
    TileType getTile(int x, int y) const;
    void setTile(int x, int y, TileType t);
    bool isWallTile(TileType t) const;
    bool isShadowCaster(TileType t) const;
    bool isWalkable(int tx, int ty) const;
    bool isWaterAdjacent(int tx, int ty) const;

    const Room* getRoomAt(int tx, int ty) const;
    WorldObject* getObjectById(int id);
    const WorldObject* getObjectById(int id) const;
    WorldObject* getObjectAtWorld(float wx, float wy);
    IVec2 getInteractTile(const WorldObject& obj) const;
    IVec2 findNearestWalkable(int tx, int ty, int maxR = 4) const;
    std::vector<IVec2> findPath(int sx, int sy, int gx, int gy, int maxNodes = 12000) const;

private:
    int nextObjId = 1;
    void fillRect(int x1, int y1, int x2, int y2, TileType t, bool isIndoor = false);
    void strokeRect(int x1, int y1, int x2, int y2, TileType t);
    void addRoom(const std::string& id, const std::string& name, int x1, int y1, int x2, int y2, const std::string& desc);
    WorldObject& addObject(ObjType type, int tx, int ty, int wt, int ht, const std::string& label, const std::string& roomId);
    void buildShireAndCastle();
    void buildRiverAndNorthernWilds();
    void buildWestFarms();
    void buildEastLivestockFarms();
    void buildSouthVillageAndRoads();
    void initHydrologyAndGrass();
    void rebuildSolidGrid();
};
