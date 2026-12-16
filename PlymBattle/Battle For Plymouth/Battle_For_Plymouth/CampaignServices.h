#pragma once
#include "Campaign.h"

namespace story {
enum Service { None, Chapel, Supper, Trade, Harvest, Labour, Stable, Guard, Smith, Catch, Rumour };
inline const char* workMessage(Service service) {
    switch (service) {
    case Stable: return "Grooming the horse...";
    case Harvest: return "Bringing in the harvest...";
    case Labour: return "Grinding grain at the mill...";
    case Catch: return "Hauling in the fishing nets...";
    default: return nullptr;
    }
}

// A service or a hands-on quest step waits here until the scene fades back in.
struct Activity {
    const char* message = nullptr;
    Service service = None;
    float elapsed = 0;
    static constexpr float fade = .45f, hold = 1.6f, duration = 2*fade + hold;

    bool advance(float dt) {
        if (!message) return false;
        elapsed += dt;
        return elapsed >= duration;
    }
    float opacity() const {
        const float edge = elapsed < fade ? elapsed : duration-elapsed;
        const float t = edge < 0 ? 0 : edge > fade ? 1 : edge/fade;
        return t*t*(3-2*t);
    }
};

inline Service nearby(const Campaign& c, float x, float z) {
    if (c.fighting || c.current==Battle) return None;
    if (church.within(x,z,6)) return Chapel;
    if (inn.within(x,z,6)) return Supper;
    if (market.within(x,z,6)) return Trade;
    if (farm.within(x,z,6) || barn.within(x,z,6)) return Harvest;
    if ((c.done(Mill) && (mill.within(x,z,6) || martin.within(x,z,6))) || (c.done(Wind) && wind.within(x,z,6))) return Labour;
    if (groom.within(x,z,6)) return Stable;
    if (c.done(Watch) && kitPost.within(x,z,6)) return Guard;
    if (smith.within(x,z,3)) return Smith;
    if (fish.within(x,z,6)) return Catch;
    if (porter.within(x,z,6)) return Rumour;
    return None;
}
inline Job workJob(Service service) {
    switch (service) {
    case Stable: return Grooming;
    case Harvest: return Reaping;
    case Labour: return Milling;
    case Catch: return Fishing;
    default: return JobCount;
    }
}
inline const char* extra(Campaign& c, Service service, int die) {
    if (service==Supper) {
        if (c.bag.wait[Dice]>0) return "Agnes: The next game starts later.";
        if (!c.pennies) return "Agnes: A penny to play. Four or more wins.";
        c.bag.wait[Dice]=Inventory::cooldown;
        c.pennies+=die>=4 ? 1 : -1;
        return die>=4 ? "Agnes: Four or better! A penny to you." : "Agnes: Under four. That's my penny.";
    }
    if (service==Smith && c.done(Colours) && !c.lined) {
        if (c.pennies<6) return "Will: Six pennies for a new lining.";
        c.pennies-=6;
        c.lined=true;
        return "Will: There. The lining will soften a blow.";
    }
    if (service==Catch && !c.fishOrder) {
        if (c.bag.wait[FishRun]>0) return "Tom: The next basket isn't ready yet.";
        c.fishOrder=true;
        return "Tom: Get these to Agnes at the Sutton Anchor. She'll pay you.";
    }
    return nullptr;
}
struct Benefit { const char* line; float healing = 0; };
inline Benefit serve(Campaign& c, Service service) {
    const Job job = workJob(service);
    if (job!=JobCount) {
        if (c.bag.wait[job]>0) return {"Come back later for more work."};
        c.bag.wait[job]=Inventory::cooldown;
    }
    const bool night = c.current==Night;
    switch (service) {
    case Chapel:
        if (!c.pennies) return {"Hugh: Come in. Nobody is turned away.",30};
        --c.pennies;
        c.blessed = true;
        return {night ? "Hugh: A candle for every name. Stay for the last prayer." :
            "Hugh: Peace go with you. A blessing for your next bout.",100};
    case Supper:
        if (c.fishOrder) {
            c.fishOrder=false;
            c.bag.wait[FishRun]=Inventory::cooldown;
            c.pennies+=5;
            return {"Agnes: Just in time for supper. Five pennies for the basket."};
        }
        if (c.pennies<2) return {"Agnes: Two pennies for a bowl and a bed."};
        c.pennies-=2;
        return {night ? "Agnes: Your place by the fire will be here tomorrow." :
            "Agnes: Stew and a clean bed. Mind the loose stair.",100};
    case Trade:
        if (!c.pennies) return {"Nell: A penny for a loaf. There's work at Brookfield."};
        --c.pennies;
        ++c.bag.items[Bread];
        return {night ? "Nell: No charge for the extra crust tonight." : "Nell: Fresh bread. H to eat."};
    case Labour: c.pennies+=3; return {"Three pennies for a shift grinding grain."};
    case Stable: ++c.pennies; return {"Groom: A penny for your trouble. She's settled now."};
    case Harvest: ++c.bag.items[Bread]; return {"Take a little of what you've gathered. H to eat."};
    case Catch: ++c.bag.items[SmokedFish]; c.pennies+=2; return {"Tom: Two pennies for bringing in the nets."};
    case Guard: return {night ? "Kit: A year ago I feared the dark. Tonight I fear the dawn." :
        c.done(Watch) ? "Kit: Still carrying my shield? Keep it close." : "Watch: We're short a man at Brookfield."};
    case Smith: return {night ? "Will: Bring the sword back tomorrow. With you still holding it." :
        c.done(Iron) ? "Will: Bring damaged kit here. I'll see to it." : "Will: Have you a moment?"};
    case Rumour: return {c.done(Battle) ? "Porter: First boat home gets the pick of the quay." :
        c.done(Mill) ? "Porter: Strange sails out beyond the Hoe." : "Porter: No flour carts lately."};
    default: return {""};
    }
}
}
