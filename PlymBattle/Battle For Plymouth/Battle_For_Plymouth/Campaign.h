#pragma once
#include "Inventory.h"
#include <array>
#include <cmath>
#include <istream>
#include <ostream>
#include <vector>

namespace story {
// Save IDs are append-only. The first eleven entries form the main chain.
enum Id { Iron, Watch, Colours, Bells, Mill, Stranger, Sails, Town, Night, Battle, Ashes,
    Forge, Refuge, Grain, Muster, Boats, Farms, Militia,
    Sheep, Grave, Measure, Fortune, Pint, Apprentice, Debt, Wind, Promise, Silver, Horse, Honour, Count };
enum class World { Peace, Suspicion, Preparations, Invasion, Recovery };
enum class Status { Locked, Available, Active, Completed, Failed };
enum Action { Talk, Inspect, Reach, Take, Deliver, Shield, Armour, Fight, Duel, Defend, Choice, Report };
struct Point {
    float x, z;
    bool within(float px, float pz, float radius = 4) const {
        return std::hypot(x-px,z-pz) <= radius;
    }
};
struct Objective {
    Point place;
    const char* task;
    const char* line;
    Action action = Talk;
    int enemies = 0;
    const char* alternative = nullptr;
    const char* activity = nullptr;
    const char* playerLine = nullptr;
};
inline Objective spoken(const char* playerLine, Objective step) {
    step.playerLine = playerLine;
    return step;
}
struct Quest {
    int act;
    const char* title;
    const char* giver;
    const char* description;
    std::vector<Objective> steps;
    int pay = 0;
    int requiresMain = Watch;
};
#include "CampaignData.inc"

struct Campaign {
    std::array<int,Count> progress{};
    int current = Iron, tracked = Iron, pennies = 0;
    Inventory bag;
    unsigned choices = 0;
    bool fighting = false, blessed = false, lined = false, fishOrder = false;
    int size(int id) const { return int(book[id].steps.size()); }
    bool done(int id) const { return size(id) > 0 && progress[id] == size(id); }
    bool chose(int id) const { return choices & (1u << id); }
    bool requiredReady() const { return done(Refuge) && done(Muster); }
    World world() const {
        return current < Bells ? World::Peace : current < Town ? World::Suspicion :
            current < Battle ? World::Preparations : current == Battle ? World::Invasion : World::Recovery;
    }
    Status status(int id) const {
        if (done(id)) return Status::Completed;
        if (id <= Ashes) return current == id ? Status::Active : Status::Locked;
        if (id < Sheep) {
            if (current >= Battle) return Status::Failed;
            if (current < Town) return Status::Locked;
        } else if (current < book[id].requiresMain || current == Battle || (current == Night && id == Honour)) return Status::Locked;
        return progress[id] ? Status::Active : Status::Available;
    }
    bool open(int id) const {
        return id >= 0 && id < Count && (status(id)==Status::Active || status(id)==Status::Available);
    }
    int target() const {
        if (tracked == Town && !requiredReady()) return done(Refuge) ? Muster : Refuge;
        return tracked;
    }
    const Objective* objective() const {
        const int id = target();
        return open(id) ? &book[id].steps[progress[id]] : nullptr;
    }
    bool watchAmbush() const {
        return target()==Watch && objective() && objective()->action==Fight;
    }
    bool track(int id) {
        if (fighting || !open(id)) return false;
        tracked = id;
        return true;
    }
    int preparedness() const {
        return 10*done(Watch)+10*done(Mill)+15*done(Forge)+20*done(Militia)
            +15*done(Refuge)+10*done(Farms)+20*done(Muster);
    }
    int reputation() const {
        int total = 0;
        for (int i=0;i<Count;++i) if (done(i)) ++total;
        return total;
    }
    std::array<float,4> opponents() const {
        std::array<float,4> hp{};
        const auto* step = objective();
        if (!step) return hp;
        int count = step->enemies;
        float strength = 85;
        if (step->action == Duel) strength = target()==Honour ? 55 + 40*progress[Honour] : 65;
        if (target() == Battle) {
            strength = step->action == Fight ? 150 : 125 - preparedness()/4;
            if (done(Militia) && count>=3) --count;
            if (done(Honour)) strength -= 8;
        }
        for (int i=0;i<count;++i) hp[i] = strength;
        return hp;
    }
    const char* dialogue(bool alternate) const {
        const auto& step = *objective();
        if (alternate && step.alternative) return step.alternative;
        if (target()==Ashes) {
            if (progress[Ashes]==0) return done(Boats) ?
                "Agnes: Tom got the families away. We have beds to spare." :
                "Agnes: Our boatman stayed for the last family. He never came back.";
            if (progress[Ashes]==1) return done(Farms) ?
                "Hugh: Joan brought every household in. The nave kept them safe." :
                "Hugh: Some never made it from Northwood. We buried them here.";
            if (progress[Ashes]==4 && done(Militia))
                return "Rous: For raising a watch from bakers and boys, the freedom of Plymouth!";
        }
        if (target()==Sails && progress[Sails]==0 && chose(Stranger))
            return "Tom: Your man still thinks he's unseen. Three hulls. Ask at the quay.";
        if (target()==Battle && progress[Battle]==1 && done(Boats))
            return "Kit: The ferry took most of them. That's the last family clear!";
        if (target()==Battle && progress[Battle]==6 && done(Forge))
            return "Rous: Will's kit held. A full watch stands with you!";
        return step.line;
    }
    // Carried evidence is derived from saved progress, including legacy saves.
    std::vector<const char*> questItems() const {
        std::vector<const char*> held;
        const auto carrying = [&](int id, int step, const char* name) {
            if (progress[id]==step && open(id)) held.push_back(name);
        };
        carrying(Iron,2,"Stolen iron");
        if (progress[Iron]>=2 && progress[Stranger]<3) held.push_back("Foreign silver coin");
        carrying(Stranger,5,"Merchant's letters");
        carrying(Sails,5,"Sealed pay roll");
        carrying(Ashes,3,"Salvaged boards");
        carrying(Forge,1,"Iron for the watch");
        carrying(Grain,1,"Two sacks of flour");
        carrying(Muster,1,"Muster roll");
        carrying(Fortune,2,"Oilskin parcel");
        carrying(Wind,2,"Spare sailcloth");
        carrying(Promise,1,"Carved comb");
        carrying(Silver,1,"Torn map");
        carrying(Silver,2,"Treasure map");
        if (fishOrder) held.push_back("Basket for Agnes");
        return held;
    }
    int eat(int item) {
        if (item<0 || item>=StackCount || !goods[item].healing || !bag.items[item]) return 0;
        --bag.items[item];
        return goods[item].healing;
    }
    bool sell(int item, bool atMarket) {
        if (!atMarket || item<0 || item>=StackCount || !goods[item].price ||
            !bag.items[item] || pennies>1000000-goods[item].price) return false;
        --bag.items[item];
        pennies+=goods[item].price;
        return true;
    }
    void advance(bool alternate = false) {
        const int id = target();
        if (!open(id)) return;
        if (alternate && objective()->alternative) choices |= 1u << id;
        // A single salvage award per completed encounter, never per retry or duel.
        if (objective()->enemies && objective()->action!=Duel) ++bag.items[Buckle];
        fighting = false;
        if (++progress[id] != size(id)) return;
        pennies += book[id].pay;
        if (id == Grain || id == Measure) bag.items[Bread] += 2;
        if (id == Sheep) bag.items[Meat] += 2;
        if (id == Fortune) ++bag.items[Brooch];
        if (id == Silver) ++bag.items[SilverCup];
        if (id == current) ++current;
        tracked = current > Ashes ? -1 : current;
    }
    bool valid() const {
        if (current < 0 || current > Ashes+1 || pennies < 0 || pennies > 1000000 ||
            !bag.valid() || tracked < -1 || tracked >= Count) return false;
        for (int i=0;i<Count;++i) {
            if (progress[i]<0 || progress[i]>size(i)) return false;
            if (i<=Ashes && (done(i)!=(i<current) || (i>current && progress[i]))) return false;
            if (i>Ashes && progress[i] && current<(i<Sheep ? Town : book[i].requiresMain)) return false;
        }
        if (choices & ~((1u<<Stranger)|(1u<<Pint)|(1u<<Debt))) return false;
        if (current>Town && !requiredReady()) return false;
        if (tracked == -1 ? current<=Ashes : !open(tracked)) return false;
        return !fighting || (objective() && objective()->enemies);
    }
    void write(std::ostream& out) const {
        out << current << ' ' << tracked << ' ' << pennies << ' '
            << choices << ' ' << fighting << ' ' << blessed << ' ' << lined << ' ' << fishOrder;
        for (int n:progress) out << ' ' << n;
        out << '\n';
        bag.write(out);
    }
    bool read(std::istream& in, bool legacy=false, bool beforeLantern=false) {
        bag = {};
        if (!(in >> current >> tracked >> pennies)) return false;
        if (legacy && !(in >> bag.items[Bread])) return false;
        if (!(in >> choices >> fighting >> blessed >> lined >> fishOrder)) return false;
        for (int& n:progress) if (!(in >> n)) return false;
        // Versions 5-7 had no lantern inspection between the strap and Kit.
        if (beforeLantern && progress[Watch]>=2) {
            if (progress[Watch]>=size(Watch)) return false;
            ++progress[Watch];
        }
        if (!legacy && !bag.read(in)) return false;
        return valid();
    }
};
}
