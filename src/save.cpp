#include "save.h"
#include <fstream>
#include <sstream>
#include <iomanip>

namespace {
std::string escapeStr(const std::string& s) {
    std::string out; out.reserve(s.size());
    for (char c : s) out.push_back((c == '\n' || c == '\r' || c == '|') ? ' ' : c);
    return out;
}
} // namespace

bool SaveSystem::exists(const std::string& path) {
    std::ifstream f(path);
    return f.good();
}

bool SaveSystem::saveToFile(const std::string& path, const Simulation& sim, const Renderer& renderer, int selectedAgentId) {
    std::ofstream out(path, std::ios::trunc);
    if (!out.is_open()) return false;

    out << std::fixed << std::setprecision(4);
    out << "SYXHOLD_SAVE_V3\n";
    out << "WORLD " << sim.day << ' ' << sim.hour << ' ' << sim.timeScale << ' ' << sim.simTime << ' '
        << sim.treasury << ' ' << sim.castleMorale << ' ' << sim.armyMorale << ' '
        << sim.lordAwe << ' ' << sim.lordTerror << ' ' << static_cast<int>(sim.weather) << ' ' << sim.rainIntensity << ' '
        << (sim.dailyWagesPaid ? 1 : 0) << ' ' << (sim.courtTriggeredToday ? 1 : 0) << ' '
        << sim.grandFeastUntil << ' ' << sim.forcedDrillUntil << ' ' << sim.celebrationUntil << '\n';

    const auto& e = sim.eco;
    out << "ECO " << e.farmGrain << ' ' << e.farmVeg << ' ' << e.ranchMeat << ' '
        << e.kitchenGrain << ' ' << e.kitchenVeg << ' ' << e.kitchenMeat << ' '
        << e.royalMeals << ' ' << e.marketMeals << ' ' << e.tavernMeals << ' ' << e.barracksMeals << ' '
        << e.forestWood << ' ' << e.mineOre << ' ' << e.kilnCoal << ' '
        << e.storeWood << ' ' << e.storeCoal << ' ' << e.storeOre << ' ' << e.ironIngots << ' ' << e.weapons << ' '
        << e.spices << ' ' << e.salt << ' ' << e.fineWine << ' ' << e.silk << ' ' << e.herbs << ' '
        << e.harvestedToday << ' ' << e.slaughteredToday << ' ' << e.hauledToday << ' ' << e.cookedToday << ' '
        << e.woodCutToday << ' ' << e.coalBurnedToday << ' ' << e.oreMinedToday << ' ' << e.forgedToday << ' '
        << e.firesStokedToday << ' ' << e.caravanDeliveries << '\n';

    out << "CAMERA " << renderer.camX << ' ' << renderer.camY << ' ' << renderer.zoom << ' '
        << (renderer.followPlayer ? 1 : 0) << ' ' << (renderer.showRoomLabels ? 1 : 0) << ' ' << selectedAgentId << '\n';

    for (const auto& evId : sim.attendedToday) out << "ATTENDED " << escapeStr(evId) << '\n';

    for (const auto& tr : sim.forestTrees) {
        out << "TREE " << tr.id << ' ' << tr.growth << ' ' << (tr.stump ? 1 : 0) << ' ' << tr.regrowTimer << '\n';
    }
    for (const auto& an : sim.animals) {
        out << "ANIMAL " << an.id << ' ' << an.x << ' ' << an.y << ' ' << an.dir << ' ' << an.growth << ' '
            << an.hunger << ' ' << an.thirst << ' ' << an.energy << ' ' << (an.alive ? 1 : 0) << ' ' << an.respawnTimer << '\n';
    }
    for (const auto& bs : sim.bloodStains) {
        out << "BLOOD " << bs.x << ' ' << bs.y << ' ' << bs.radius << '\n';
    }
    for (const auto& o : sim.map.objects) {
        if (o.occupantId != 0 || o.burnsFuel) {
            out << "OBJ " << o.id << ' ' << o.occupantId << ' ' << o.fuel << '\n';
        }
    }
    for (const auto& a : sim.agents) {
        out << "AGENT " << a.id << ' ' << (a.alive ? 1 : 0) << ' ' << (a.swordDrawn ? 1 : 0) << ' '
            << a.x << ' ' << a.y << ' ' << a.dir << ' '
            << a.coins << ' ' << a.foodStock << ' ' << a.carrying << ' ' << a.carryAmount << ' '
            << a.needs.hunger << ' ' << a.needs.thirst << ' ' << a.needs.bladder << ' '
            << a.needs.bowel << ' ' << a.needs.energy << ' ' << a.needs.hygiene << ' ' << a.needs.mood << ' '
            << a.emotions.joy << ' ' << a.emotions.anger << ' ' << a.emotions.fear << ' '
            << a.emotions.gratitude << ' ' << a.emotions.resentment << ' ' << a.emotions.respect << ' '
            << a.digestFood << ' ' << a.digestDrink << ' '
            << static_cast<int>(a.state) << ' ' << static_cast<int>(a.nextState) << ' '
            << a.taskTimer << ' ' << a.targetObjId << ' ' << a.servicePhase << ' ' << a.haulDestObjId << ' '
            << '|' << escapeStr(a.stateLabel) << '|' << escapeStr(a.thought) << '|'
            << escapeStr(a.serviceDish) << '|' << escapeStr(a.lastRoomId) << '\n';

        if (!a.loyalty.empty()) {
            out << "LOY " << a.id << ' ' << a.loyalty.size();
            for (const auto& [oid, val] : a.loyalty) out << ' ' << oid << ' ' << val;
            out << '\n';
        }
    }

    int logCount = 0;
    for (const auto& le : sim.eventLog) {
        if (++logCount > 24) break;
        out << "LOG |" << escapeStr(le.stamp) << '|' << escapeStr(le.text) << '\n';
    }
    return out.good();
}

bool SaveSystem::loadFromFile(const std::string& path, Simulation& sim, Renderer& renderer, int& selectedAgentId) {
    std::ifstream in(path);
    if (!in.is_open()) return false;
    std::string header;
    if (!std::getline(in, header) || header != "SYXHOLD_SAVE_V3") return false;

    sim.attendedToday.clear();
    sim.eventLog.clear();
    sim.bloodStains.clear();
    for (auto& o : sim.map.objects) o.occupantId = 0;

    std::string line;
    while (std::getline(in, line)) {
        if (line.empty()) continue;
        std::istringstream iss(line);
        std::string tag; iss >> tag;

        if (tag == "WORLD") {
            int wth = 0, wages = 0, court = 0;
            iss >> sim.day >> sim.hour >> sim.timeScale >> sim.simTime
                >> sim.treasury >> sim.castleMorale >> sim.armyMorale
                >> sim.lordAwe >> sim.lordTerror >> wth >> sim.rainIntensity
                >> wages >> court >> sim.grandFeastUntil >> sim.forcedDrillUntil >> sim.celebrationUntil;
            sim.weather = static_cast<Weather>(wth);
            sim.dailyWagesPaid = (wages != 0); sim.courtTriggeredToday = (court != 0);
        } else if (tag == "ECO") {
            auto& e = sim.eco;
            iss >> e.farmGrain >> e.farmVeg >> e.ranchMeat >> e.kitchenGrain >> e.kitchenVeg >> e.kitchenMeat
                >> e.royalMeals >> e.marketMeals >> e.tavernMeals >> e.barracksMeals
                >> e.forestWood >> e.mineOre >> e.kilnCoal
                >> e.storeWood >> e.storeCoal >> e.storeOre >> e.ironIngots >> e.weapons
                >> e.spices >> e.salt >> e.fineWine >> e.silk >> e.herbs
                >> e.harvestedToday >> e.slaughteredToday >> e.hauledToday >> e.cookedToday
                >> e.woodCutToday >> e.coalBurnedToday >> e.oreMinedToday >> e.forgedToday
                >> e.firesStokedToday >> e.caravanDeliveries;
        } else if (tag == "CAMERA") {
            int fol = 1, lbl = 1;
            iss >> renderer.camX >> renderer.camY >> renderer.zoom >> fol >> lbl >> selectedAgentId;
            renderer.targetZoom = renderer.zoom; renderer.followPlayer = (fol != 0); renderer.showRoomLabels = (lbl != 0);
        } else if (tag == "ATTENDED") {
            std::string ev; iss >> ev; if (!ev.empty()) sim.attendedToday.insert(ev);
        } else if (tag == "TREE") {
            int id = 0, st = 0; float gr = 1, rt = 0; iss >> id >> gr >> st >> rt;
            for (auto& tr : sim.forestTrees) if (tr.id == id) { tr.growth = gr; tr.stump = (st != 0); tr.regrowTimer = rt; break; }
        } else if (tag == "ANIMAL") {
            int id = 0, al = 1; float ax = 0, ay = 0, ad = 0, gr = 1, hu = 80, th = 80, en = 80, rt = 0;
            iss >> id >> ax >> ay >> ad >> gr >> hu >> th >> en >> al >> rt;
            for (auto& an : sim.animals) if (an.id == id) { an.x = ax; an.y = ay; an.dir = ad; an.growth = gr; an.hunger = hu; an.thirst = th; an.energy = en; an.alive = (al != 0); an.respawnTimer = rt; break; }
        } else if (tag == "BLOOD") {
            float bx = 0, by = 0, br = 8; iss >> bx >> by >> br; sim.bloodStains.push_back({bx, by, br});
        } else if (tag == "OBJ") {
            int oid = 0, occ = 0; float fl = 100; iss >> oid >> occ >> fl;
            if (auto* o = sim.map.getObjectById(oid)) { o->occupantId = occ; o->fuel = fl; }
        } else if (tag == "AGENT") {
            int id = 0, al = 1, sw = 0, st = 0, nst = 0, coins = 0, fd = 0, cy = 0, cya = 0, tobj = 0, sp = 0, hd = 0;
            float ax = 0, ay = 0, adir = 0, hu = 80, th = 80, bl = 20, bo = 20, en = 80, hy = 80, mo = 80;
            float ej = 50, ea = 10, ef = 10, eg = 30, er = 10, esp = 50, df = 0, dd = 0, tt = 0;
            iss >> id >> al >> sw >> ax >> ay >> adir >> coins >> fd >> cy >> cya
                >> hu >> th >> bl >> bo >> en >> hy >> mo >> ej >> ea >> ef >> eg >> er >> esp
                >> df >> dd >> st >> nst >> tt >> tobj >> sp >> hd;
            if (Agent* a = sim.getAgentById(id)) {
                a->alive = (al != 0); a->swordDrawn = (sw != 0);
                a->x = ax; a->y = ay; a->dir = adir;
                a->coins = coins; a->foodStock = fd; a->carrying = cy; a->carryAmount = cya;
                a->needs = {hu, th, bl, bo, en, hy, mo}; a->emotions = {ej, ea, ef, eg, er, esp};
                a->digestFood = df; a->digestDrink = dd;
                a->state = static_cast<AgentState>(st); a->nextState = static_cast<AgentState>(nst);
                a->taskTimer = tt; a->targetObjId = tobj; a->servicePhase = sp; a->haulDestObjId = hd;
                a->path.clear(); a->moving = false;
                if (a->alive && (a->state == AgentState::Walking || a->state == AgentState::WalkingToObj)) a->state = AgentState::Idle;
                size_t p1 = line.find('|');
                if (p1 != std::string::npos) {
                    size_t p2 = line.find('|', p1 + 1);
                    size_t p3 = (p2 != std::string::npos) ? line.find('|', p2 + 1) : std::string::npos;
                    size_t p4 = (p3 != std::string::npos) ? line.find('|', p3 + 1) : std::string::npos;
                    if (p2 != std::string::npos) a->stateLabel = line.substr(p1 + 1, p2 - p1 - 1);
                    if (p3 != std::string::npos) a->thought = line.substr(p2 + 1, p3 - p2 - 1);
                    if (p4 != std::string::npos) { a->serviceDish = line.substr(p3 + 1, p4 - p3 - 1); a->lastRoomId = line.substr(p4 + 1); }
                }
            }
        } else if (tag == "LOY") {
            int aid = 0, cnt = 0; iss >> aid >> cnt;
            if (Agent* a = sim.getAgentById(aid)) {
                a->loyalty.clear();
                for (int i = 0; i < cnt; ++i) { int oid = 0; float val = 0; iss >> oid >> val; a->loyalty[oid] = val; }
            }
        } else if (tag == "LOG") {
            size_t p1 = line.find('|');
            if (p1 != std::string::npos) {
                size_t p2 = line.find('|', p1 + 1);
                if (p2 != std::string::npos) sim.eventLog.push_back({line.substr(p1 + 1, p2 - p1 - 1), line.substr(p2 + 1)});
            }
        }
    }
    sim.log("Saved Shire & Castle Syxhold chronicle restored.");
    return true;
}
