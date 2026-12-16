#pragma once

#include <array>
#include <iterator>
#include <string>
#include <string_view>

namespace residents {
// Zero-based indices into peasant_1.glb through peasant_6.glb.
inline constexpr std::array<bool,6> female = {false, true, false, true, false, true};

inline constexpr unsigned modelFor(std::size_t home)
{
    return static_cast<unsigned>(home % female.size());
}

inline constexpr bool compatible(std::size_t home, unsigned model)
{
    return female[modelFor(home)] == female[model];
}

inline std::string nameFor(std::size_t home)
{
    static constexpr const char* men[] = {
        "Thomas","Walter","Nicholas","Giles","Francis","Edmund","John","Gilbert",
        "Peter","Simon","William","Geoffrey","Richard","Henry","James","Robert"
    };
    static constexpr const char* women[] = {
        "Marion","Edith","Margery","Beatrice","Mary","Rose","Hester","Matilda",
        "Isabel","Cecily","Eleanor","Katherine","Emma","Margaret","Lucy","Anne"
    };
    static constexpr const char* family[] = {
        "Rowe","Webb","Fry","Goodwin","Hale","Pike","Baker","Cole",
        "Dyer","Marsh","Reed","Ward","Prowse","Drake","Wren","Brook"
    };
    const auto index = home / 2;
    const auto first = index % std::size(men);
    const auto last = (home * 7 + index / std::size(men)) % std::size(family);
    return std::string(female[modelFor(home)] ? women[first] : men[first]) + " " + family[last];
}

// Select the current speaker, even when multiple characters share a quest location.
inline constexpr unsigned speakerModel(std::string_view name)
{
    name = name.substr(0, name.find(',')); // Journal entries can include a trade or settlement.
    if (name == "Agnes" || name == "Alice") return 1;
    if (name == "Nell") return 3;
    if (name == "Joan") return 5;
    if (name == "Robin" || name == "Groom" || name == "Martin") return 2;
    if (name == "Hugh" || name == "Father Hugh" || name == "Tom" || name == "The merchant") return 4;
    return 0;
}
}
