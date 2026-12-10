#pragma once

#include <assimp/types.h>

class EquipmentQuest {
    aiVector3D position;
    bool placed = false;
    bool collected = false;
    bool tracked = false;

public:
    void place(const aiVector3D& at) { position = at; placed = true; }
    void restore(bool owned) { collected = owned; }
    bool collectedItem() const { return collected; }
    bool available() const { return placed && !collected; }
    bool tracking() const { return tracked && available(); }
    void setTracking(bool enabled) { tracked = enabled; }
    const aiVector3D& location() const { return position; }

    bool inReach(const aiVector3D& feet) const {
        return available() && (feet - position).SquareLength() <= 4.0f;
    }
    bool collect(const aiVector3D& feet) {
        if (!inReach(feet)) return false;
        collected = true;
        return true;
    }
};
