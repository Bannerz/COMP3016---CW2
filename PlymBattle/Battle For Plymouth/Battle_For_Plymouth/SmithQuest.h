#pragma once

class SmithQuest {
    enum class Stage { MeetSmith, FindStamp, ReturnStamp, Complete, Failed };
    Stage stage = Stage::MeetSmith;
    bool swordBorrowed = false;
    float targetSmithX = smithX;
    float targetSmithY = smithY;
    float targetSmithZ = smithZ;

    static bool inReach(double x, double y, double z, float targetX, float targetY, float targetZ) {
        const double dx = x - targetX;
        const double dy = y - targetY;
        const double dz = z - targetZ;
        constexpr double reach = 2.0;
        return dx * dx + dy * dy + dz * dz <= reach * reach;
    }

public:
    enum class Interaction { None, BorrowSword, ChestGuarded, SearchChest, ReturnStamp };
    int savedStage() const { return static_cast<int>(stage); }
    void restoreProgress(int savedStage, bool borrowed) {
        stage = static_cast<Stage>(savedStage);
        swordBorrowed = borrowed;
    }

    // Clear floor space beside the forge in the Harbour Smithy.
    static constexpr float smithX = -281.15f;
    static constexpr float smithY = 12.752f;
    static constexpr float smithZ = 135.0f;
    // Woodland clearing west of the smithy. The chest is at the camp origin.
    static constexpr float campX = -484.0f;
    static constexpr float campZ = 90.0f;

    void setSmithPosition(float x, float y, float z) {
        targetSmithX = x;
        targetSmithY = y;
        targetSmithZ = z;
    }

    bool hasSword() const { return swordBorrowed; }
    bool hasStamp() const { return stage == Stage::ReturnStamp; }

    bool fail() {
        if (stage == Stage::Complete || stage == Stage::Failed) return false;
        stage = Stage::Failed;
        return true;
    }

    const char* objective(bool campGuarded, bool nearCamp) const {
        switch (stage) {
        case Stage::MeetSmith: return "Talk to the smith at the Harbour Smithy";
        case Stage::FindStamp:
            if (!campGuarded) return "Search the bandit camp chest for the maker's stamp";
            if (nearCamp) return "Defeat the bandits guarding the camp";
            return "Follow the red trail markers west of the smithy";
        case Stage::ReturnStamp: return "Return the maker's stamp to the smith";
        case Stage::Failed:
        case Stage::Complete: return nullptr;
        }
        return nullptr;
    }

    bool markerPosition(float& x, float& z) const {
        if (stage == Stage::Complete || stage == Stage::Failed) return false;
        x = stage == Stage::FindStamp ? campX : targetSmithX;
        z = stage == Stage::FindStamp ? campZ : targetSmithZ;
        return true;
    }

    Interaction interactionAt(double x, double y, double z, float campY, bool campGuarded,
        bool smithAvailable = true) const {
        switch (stage) {
        case Stage::MeetSmith:
            if (smithAvailable && inReach(x, y, z, targetSmithX, targetSmithY, targetSmithZ))
                return Interaction::BorrowSword;
            break;
        case Stage::FindStamp:
            if (inReach(x, y, z, campX, campY, campZ))
                return campGuarded ? Interaction::ChestGuarded : Interaction::SearchChest;
            break;
        case Stage::ReturnStamp:
            if (smithAvailable && inReach(x, y, z, targetSmithX, targetSmithY, targetSmithZ))
                return Interaction::ReturnStamp;
            break;
        case Stage::Failed:
        case Stage::Complete:
            break;
        }
        return Interaction::None;
    }

    Interaction interactAt(double x, double y, double z, float campY, bool campGuarded,
        bool smithAvailable = true) {
        const auto action = interactionAt(x, y, z, campY, campGuarded, smithAvailable);
        switch (action) {
        case Interaction::BorrowSword:
            swordBorrowed = true;
            stage = Stage::FindStamp;
            break;
        case Interaction::SearchChest: stage = Stage::ReturnStamp; break;
        case Interaction::ReturnStamp: stage = Stage::Complete; break;
        case Interaction::ChestGuarded:
        case Interaction::None: break;
        }
        return action;
    }
};
