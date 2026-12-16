#pragma once
#include "Campaign.h"
#include "Exploration.h"

#include <SDL3/SDL.h>
#include <array>
#include <cmath>
#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>
#include <string>

struct GameSave {
    float x = 0.0f, y = 0.0f, z = 0.0f, yaw = 0.0f, pitch = 0.0f;
    float health = 1.0f, stamina = 1.0f, smithHealth = 150.0f;
    story::Campaign campaign;
    exploration::Progress explored;
    int questStage = 0;
    int defeated = 0, earned = 0;
    double played = 0;
    static std::string checkpoint(const std::string& path) {
        return path.empty() ? path : path+".auto";
    }
    bool crouched = false;
    bool flying = false, swordBorrowed = false, swordDrawn = false;
    bool shieldOwned = false, shieldDrawn = false;
    float shieldCondition = 0.0f;
    bool armourOwned = false;
    float armourCondition = 0.0f;
    std::array<float, 4> banditHealth{};

    bool valid() const {
        const auto inRange = [](float value, float low, float high) {
            return std::isfinite(value) && value >= low && value <= high;
        };
        if (!inRange(x, -10000, 10000) || !inRange(y, -10000, 10000) || !inRange(z, -10000, 10000) ||
            !inRange(yaw, -6.29f, 6.29f) || !inRange(pitch, -1.55f, 1.55f) ||
            !inRange(health, 0, 1) || health == 0 || !inRange(stamina, 0, 1) ||
            !inRange(smithHealth, 0, 150) || !inRange(armourCondition, 0, 1) ||
            !inRange(shieldCondition, 0, 1) || (!shieldOwned && shieldCondition != 0.0f) ||
            (!armourOwned && armourCondition != 0.0f) || questStage < 0 || questStage > 4 ||
            (questStage == 0 && swordBorrowed) ||
            (questStage >= 1 && questStage <= 3 && !swordBorrowed) ||
            (swordDrawn && !swordBorrowed) || (shieldDrawn && (!shieldOwned || shieldCondition == 0.0f))) return false;
        for (const float value : banditHealth)
            if (!inRange(value, 0, 150)) return false;
        if (defeated<0 || earned<0 || !std::isfinite(played) || played<0) return false;
        return campaign.valid() && campaign.progress[story::Iron] == questStage;
    }

    static std::string slotPath() {
        char* directory = SDL_GetPrefPath("Battle for Plymouth", "Battle for Plymouth");
        if (!directory) return {};
        const auto path = std::string(directory) + "campaign.sav";
        SDL_free(directory);
        return path;
    }

    static bool read(const std::string& path, GameSave& save) {
        if (path.empty()) return false;
        auto* file = SDL_IOFromFile(path.c_str(), "rb");
        if (!file) return false;
        const auto size = SDL_GetIOSize(file);
        char raw[8192];
        const bool readAll = size > 0 && size < static_cast<Sint64>(sizeof(raw)) &&
            SDL_ReadIO(file, raw, static_cast<std::size_t>(size)) == static_cast<std::size_t>(size);
        SDL_CloseIO(file);
        if (!readAll) return false;

        std::istringstream data(std::string(raw, static_cast<std::size_t>(size)));
        data.imbue(std::locale::classic());
        std::string magic;
        int version = 0;
        GameSave next;
        if (!(data >> magic >> version) || magic != "PLYMOUTH" || version < 1 || version > 10 ||
            !(data >> next.x >> next.y >> next.z >> next.yaw >> next.pitch >> next.flying
                >> next.health >> next.stamina >> next.smithHealth >> next.questStage
                >> next.swordBorrowed >> next.swordDrawn)) return false;
        for (float& value : next.banditHealth)
            if (!(data >> value)) return false;
        if (version >= 2 && !(data >> next.shieldOwned >> next.shieldDrawn)) return false;
        if (version >= 3 && !(data >> next.armourOwned >> next.armourCondition)) return false;
        if (version >= 4) {
            if (!(data >> next.shieldCondition)) return false;
        } else if (next.shieldOwned) {
            next.shieldCondition = 1.0f;
        }
        if (version >= 5) {
            if (!next.campaign.read(data,version<7,version<8)) return false;
        } else {
            // Legacy failed saves can resume with the smith alive.
            if (next.questStage == 4) next.questStage = next.swordBorrowed ? 1 : 0;
            if (next.questStage == 3) next.campaign.current = next.campaign.tracked = story::Watch;
            next.campaign.progress[story::Iron] = next.questStage;
        }
        if (version >= 6 && !(data >> next.crouched)) return false;
        if (version >= 9 && !next.explored.read(data)) return false;
        if (version>=10 && !(data>>next.defeated>>next.earned>>next.played)) return false;
        if (next.smithHealth == 0) next.smithHealth = 150;
        data >> std::ws;
        if (!data.eof() || !next.valid()) return false;
        save = next;
        return true;
    }

    bool write(const std::string& path) const {
        if (path.empty() || !valid()) return false;
        std::ostringstream data;
        data.imbue(std::locale::classic());
        data << std::setprecision(std::numeric_limits<float>::max_digits10)
            << "PLYMOUTH 10\n" << x << ' ' << y << ' ' << z << ' ' << yaw << ' ' << pitch << ' ' << flying
            << '\n' << health << ' ' << stamina << ' ' << smithHealth << ' ' << questStage
            << ' ' << swordBorrowed << ' ' << swordDrawn << '\n';
        for (const float value : banditHealth) data << value << ' ';
        data << '\n' << shieldOwned << ' ' << shieldDrawn << '\n';
        data << armourOwned << ' ' << armourCondition << '\n';
        data << shieldCondition << '\n';
        campaign.write(data);
        data << crouched << '\n';
        explored.write(data);
        data << defeated << ' ' << earned << ' ' << played << '\n';
        const auto bytes = data.str();
        const auto temp = path + "." + std::to_string(SDL_GetPerformanceCounter()) + ".tmp";
        // Keep the previous save until the replacement file is complete.
        if (SDL_SaveFile(temp.c_str(), bytes.data(), bytes.size()) &&
            SDL_RenamePath(temp.c_str(), path.c_str())) return true;
        SDL_RemovePath(temp.c_str());
        return false;
    }
};
