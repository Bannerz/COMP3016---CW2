#pragma once

class FieldCrops;
class MapPreview;
class PlayerPhysics;
class SmithyTrail;

bool installTerrainRelief(MapPreview& map, PlayerPhysics& player,
    const FieldCrops& fields, const SmithyTrail& trail);
