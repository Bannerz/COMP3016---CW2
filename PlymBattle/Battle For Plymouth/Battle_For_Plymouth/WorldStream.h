#pragma once

#include <cstdint>
#include <future>
#include "MapPreview.h"

class WorldStream {
    enum class Status { Waiting, Reading, Loaded, Failed };
    struct Sector { std::int16_t x, z; };
    struct Pack {
        std::vector<Sector> sectors;
        std::uint32_t count = 0;
        Status status = Status::Waiting;
    };
    struct Payload {
        std::unique_ptr<Assimp::Importer> model;
        std::vector<MapPreview::PackedPlacement> placements;
    };

    std::vector<Pack> packs;
    MapTextures::SharedImages images;
    std::future<Payload> pending;
    std::size_t reading = 0;
    float sectorSize = 0.0f;

    static Payload readPack(const std::string& base, std::uint32_t expected);
    std::string packPath(std::size_t index) const;
    float distanceSquared(const Pack& pack, float x, float z) const;
    void install(MapPreview& map, std::size_t index, Payload payload);

public:
    bool open(const std::string& directory);
    std::string corePath() const;
    MapTextures::SharedImages& sharedImages() { return images; }
    void preload(MapPreview& map, float x, float z, float radius, const std::function<bool()>& poll = {});
    void update(MapPreview& map, float x, float z, float radius);
};
