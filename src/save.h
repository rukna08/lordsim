#pragma once

#include <string>
#include "sim.h"
#include "renderer.h"

class SaveSystem {
public:
    static constexpr const char* DEFAULT_PATH = "syxhold_save.sav";

    static bool saveToFile(const std::string& path, const Simulation& sim, const Renderer& renderer, int selectedAgentId);
    static bool loadFromFile(const std::string& path, Simulation& sim, Renderer& renderer, int& selectedAgentId);
    static bool exists(const std::string& path);
};
