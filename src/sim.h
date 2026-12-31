#pragma once

#include "types.h"
#include "map.h"
#include "audio.h"
#include <vector>
#include <string>
#include <set>
#include <random>

class Simulation {
public:
    WorldMap& map;
    AudioEngine* audio = nullptr;
    float listenerX = 800.0f;
    float listenerY = 300.0f;
    float playerStepAccum = 0.0f;
    bool wasOnDoorTile = false;
    bool autoSaveRequested = false;
    std::mt19937 rng{90210};

    int day = 1;
    float hour = 7.25f;
    int timeScale = 1;
    float simTime = 0.0f;

    int treasury = 1250;
    float castleMorale = 78.0f;
    float armyMorale = 82.0f;
    // Lordly Reputation: Awe vs. Terror!
    float lordAwe = 44.0f;
    float lordTerror = 8.0f;

    bool dailyWagesPaid = false;
    bool courtTriggeredToday = false;
    float grandFeastUntil = -1.0f;
    float forcedDrillUntil = -1.0f;
    float celebrationUntil = -1.0f;

    // Weather & Hydrology
    Weather weather = Weather::Clear;
    float weatherTimer = 95.0f;
    float rainIntensity = 0.0f; // 0..1

    // Full Systemic Economy, Forests, Wildlife & Combat痕迹
    CastleEconomy eco;
    std::vector<ForestTree> forestTrees;
    std::vector<Animal> animals;
    std::vector<BloodStain> bloodStains;

    std::vector<Agent> agents;
    std::vector<Particle> particles;
    std::vector<LogEntry> eventLog;
    std::vector<ScheduleEvent> schedule;
    std::vector<Petition> pendingPetitions;
    bool hasActivePetition = false;
    Petition activePetition;
    std::set<std::string> attendedToday;

    // Counters for emergent systemic drama
    int murdersCount = 0;
    int betrayalsCount = 0;
    int accidentsCount = 0;
    int celebrationsCount = 0;

    explicit Simulation(WorldMap& worldMap, AudioEngine* audioEngine = nullptr);
    void resetFresh();

    Agent& player() { return agents[0]; }
    const Agent& player() const { return agents[0]; }
    Agent* getAgentById(int id);
    Agent* findAgentAt(float wx, float wy);

    void update(float realDt);
    void movePlayerManual(float dx, float dy, float realDt);
    void walkPlayerTo(float wx, float wy);
    void interactPlayerWithObject(WorldObject& obj);
    void commandPlayerAction(const std::string& actionId, int targetAgentId = 0);
    void togglePlayerSword();
    void playerAttackAgent(int targetAgentId);
    void killAgent(Agent& killer, Agent& victim, const std::string& reason);
    void summonServantToPlayer(const std::string& dishName = "hot roast & spiced wine");
    void wakePlayer();
    void applyPetitionChoice(int effectId);

    float getLoyalty(const Agent& a, int otherId) const;
    void shiftLoyalty(Agent& a, int otherId, float delta);
    void shiftFactionLoyaltyToLord(const std::string& faction, float loyDelta, float joyDelta, float angerDelta, float resDelta);
    std::string describeDominantEmotion(const Agent& a) const;
    std::string describeVisibleDemeanor(const Agent& a) const;
    std::string weatherName() const;

    const ScheduleEvent* getCurrentScheduleActivity() const;
    void log(const std::string& text);
    void say(Agent& a, const std::string& text, float duration = 3.6f);
    void spawnParticle(float x, float y, int type, const std::string& text = "");

private:
    int nextAgentId = 1;
    int nextAnimalId = 1;
    int nextTreeId = 1;
    float socialTickAccum = 0.0f;
    float ecoTickAccum = 0.0f;
    float caravanTimer = 35.0f;
    float randf(float lo, float hi);
    int randi(int lo, int hi);

    void initSchedule();
    void spawnForestTrees();
    void spawnPopulation();
    void spawnAnimalsAndWildlife();
    void initHiddenLoyalties();

    Agent& addAgent(const std::string& name, const std::string& title, Role role, const std::string& faction,
                    bool isPlayer, int tx, int ty, float speed, Color tunic, Color accent,
                    int coins, int homeBedId, int workObjId, int guardSlot, int bunkIdx);

    void generateDailyPetitions();
    void payDailyWages();
    void updateWeatherAndEcology(float dt);
    void updateFiresAndFuel(float dt);
    void updateAnimals(float dt);
    void updateSocialAndEmergentEvents(float dt);
    void updateAgentNeeds(Agent& a, float dt);
    void updatePlayerAutomation(Agent& p, float dt);
    void updateNPC(Agent& a, float dt);
    void updateServantDelivery(Agent& a, float dt);
    void updateHaulerCycle(Agent& a, float dt);
    void updateCaravanCycle(Agent& a, float dt);
    void updateBodyguardEscort(Agent& a, float dt);
    void decideSoldierRoutine(Agent& a);
    void sendToTavern(Agent& a);
    void updateAgentMovement(Agent& a, float dt);

    void assignPath(Agent& a, int gx, int gy);
    void walkAndWork(Agent& a, int tx, int ty, AgentState workState, const std::string& label, const std::string& thought, float dur);
    void sendAgentToObj(Agent& a, WorldObject& obj, AgentState nextState, const std::string& label, float dur);
    void releaseObj(Agent& a);
    WorldObject* findFreePrivy(const Agent& a);
    WorldObject* findNearestObj(const Agent& a, ObjType type, bool royalOnly = false);
    WorldObject* findLowFuelFire(const Agent& a);
    ForestTree* findMatureTree(const Agent& a);
    Agent* findSellerAt(const WorldObject& obj);
    float distObj(const Agent& a, const WorldObject& obj) const;
};
