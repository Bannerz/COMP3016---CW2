#pragma once
#include <array>
#include <cmath>
#include <istream>
#include <ostream>
#include <string>

namespace story {
// Append new items and jobs at the end of their save sections.
enum Item { Bread, SmokedFish, Meat, Buckle, Brooch, SilverCup, StackCount };
struct ItemInfo { const char* name; int healing, price; };
inline constexpr std::array<ItemInfo,StackCount> goods{{
    {"Bread",35,0}, {"Smoked fish",40,0}, {"Roast meat",50,0},
    {"Brass buckle",0,2}, {"Silver brooch",0,5}, {"Silver cup",0,8}
}};
enum Job { Grooming, Reaping, Milling, Fishing, Dice, FishRun, JobCount };
inline std::string money(int pennies) {
    std::string result;
    if (pennies>=240) result += std::to_string(pennies/240)+(pennies<480 ? " pound  " : " pounds  ");
    if (pennies>=12) result += std::to_string(pennies/12%20)+"s  ";
    return result + std::to_string(pennies%12)+"d";
}
inline std::string remaining(double seconds) {
    const int n = static_cast<int>(std::ceil(seconds));
    return std::to_string(n/60) + (n%60<10 ? ":0" : ":") + std::to_string(n%60);
}

struct Inventory {
    std::array<int,StackCount> items{};
    std::array<double,JobCount> wait{};
    static constexpr double cooldown = 600;
    // StackCount denotes a purse credit. Keep the last six gains, newest first.
    struct Gain { int item = StackCount, amount = 0; };
    std::array<Gain,6> recent{};
    int food() const { return items[Bread]+items[SmokedFish]+items[Meat]; }
    void tick(double dt) {
        for (auto& seconds : wait) seconds = seconds>dt ? seconds-dt : 0;
    }
    void remember(int item,int amount) {
        for (auto i=recent.size()-1; i>0; --i) recent[i]=recent[i-1];
        recent.front()={item,amount};
    }
    static std::string describe(Gain gain) {
        return gain.item==StackCount ? "+"+money(gain.amount) :
            "+"+std::to_string(gain.amount)+" "+goods[gain.item].name;
    }
    bool valid() const {
        for (int n : items) if (n<0 || n>1000000) return false;
        for (auto s : wait) if (!std::isfinite(s) || s<0 || s>cooldown) return false;
        for (auto g : recent)
            if (g.item<0 || g.item>StackCount || g.amount<0 || g.amount>1000000) return false;
        return food()<=1000000;
    }
    void write(std::ostream& out) const {
        for (auto n : items) out << n << ' ';
        for (auto seconds : wait) out << seconds << ' ';
        for (auto g : recent) out << g.item << ' ' << g.amount << ' ';
        out << '\n';
    }
    bool read(std::istream& in) {
        for (auto& n : items) if (!(in >> n)) return false;
        for (auto& s : wait) if (!(in >> s)) return false;
        for (auto& g : recent) if (!(in >> g.item >> g.amount)) return false;
        return valid();
    }
};
}
