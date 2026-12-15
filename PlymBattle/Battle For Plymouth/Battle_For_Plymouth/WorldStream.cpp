#define GLEW_STATIC
#include "WorldStream.h"

#include <chrono>
#include <cstring>
#include <fstream>
#include <iterator>
#include <limits>

namespace {
template<class T>
bool read(std::ifstream& file, T& item)
{
    return static_cast<bool>(file.read(reinterpret_cast<char*>(&item), sizeof(T)));
}
}

bool WorldStream::open(const std::string& directory)
{
    if (!std::ifstream(directory + "/core.glb", std::ios::binary)) return false;
    std::ifstream file(directory + "/index.bin", std::ios::binary);
    char magic[4];
    std::uint32_t size = 0, count = 0;
    if (!read(file, magic) || std::memcmp(magic, "PWC1", 4) != 0 ||
        !read(file, size) || !size || size > 4096 || !read(file, count) || !count || count > 4096)
        return false;
    std::vector<Pack> loaded(count);
    for (auto& pack : loaded) {
        std::uint32_t sectors = 0;
        if (!read(file, sectors) || !sectors || sectors > 4096 ||
            !read(file, pack.count) || !pack.count || pack.count > 500000) return false;
        pack.sectors.resize(sectors);
        for (auto& cell : pack.sectors)
            if (!read(file, cell.x) || !read(file, cell.z)) return false;
    }
    std::ifstream names(directory + "/textures.txt");
    if (!names) return false;
    for (std::string line; std::getline(names, line);) {
        const auto tab = line.find('\t');
        if (tab != std::string::npos) images.names.emplace(line.substr(tab + 1), line.substr(0, tab));
    }
    images.directory = directory;
    sectorSize = static_cast<float>(size);
    packs = std::move(loaded);
    std::printf("World stream: %zu spatial model packs\n", packs.size());
    return true;
}

std::string WorldStream::corePath() const
{
    return images.directory + "/core.glb";
}

std::string WorldStream::packPath(std::size_t index) const
{
    return images.directory + "/part_" + std::to_string(index);
}

bool MapPreview::readPlacements(const std::string& path, unsigned expected,
    std::vector<PackedPlacement>& placements)
{
    std::ifstream file(path, std::ios::binary);
    char magic[4];
    std::uint32_t models = 0, count = 0;
    if (!read(file, magic) || std::memcmp(magic, "PWP1", 4) != 0 ||
        !read(file, models) || !models || !read(file, count) || !count ||
        count > 500000 || (expected && count != expected)) return false;
    placements.reserve(count);
    for (unsigned i = 0; i < count; ++i) {
        unsigned prototype;
        float rows[12];
        if (!read(file, prototype) || prototype >= models || !read(file, rows) ||
            !std::all_of(std::begin(rows), std::end(rows), [](float value) { return std::isfinite(value); }))
            return false;
        placements.push_back({prototype,
            aiMatrix4x4(rows[0], rows[1], rows[2], rows[3], rows[4], rows[5], rows[6], rows[7],
                rows[8], rows[9], rows[10], rows[11], 0.f, 0.f, 0.f, 1.f)});
    }
    return file.peek() == std::char_traits<char>::eof();
}

WorldStream::Payload WorldStream::readPack(const std::string& base, std::uint32_t expected)
{
    Payload result;
    if (!MapPreview::readPlacements(base + ".bin", expected, result.placements)) return {};
    result.model = std::make_unique<Assimp::Importer>();
    if (!result.model->ReadFile(base + ".glb", aiProcess_Triangulate)) {
        std::fprintf(stderr, "World model pack %s: %s\n", base.c_str(), result.model->GetErrorString());
        return {};
    }
    return result;
}

float WorldStream::distanceSquared(const Pack& pack, float x, float z) const
{
    float nearest = std::numeric_limits<float>::max();
    for (const auto& sector : pack.sectors) {
        const float left = sector.x * sectorSize, bottom = sector.z * sectorSize;
        const float dx = std::max({0.0f, left - x, x - left - sectorSize});
        const float dz = std::max({0.0f, bottom - z, z - bottom - sectorSize});
        nearest = std::min(nearest, dx * dx + dz * dz);
    }
    return nearest;
}

void WorldStream::install(MapPreview& map, std::size_t index, Payload payload)
{
    glActiveTexture(GL_TEXTURE0);
    const bool ok = payload.model && map.upload(payload.model->GetScene(), {}, {}, nullptr,
        &images, &payload.placements);
    packs[index].status = ok ? Status::Loaded : Status::Failed;
    if (!ok) std::fprintf(stderr, "Could not load world pack %zu.\n", index);
}

void WorldStream::preload(MapPreview& map, float x, float z, float radius, const std::function<bool()>& poll)
{
    std::vector<std::pair<float, std::size_t>> nearby;
    for (std::size_t i = 0; i < packs.size(); ++i) {
        const auto status = packs[i].status;
        if (status == Status::Loaded || status == Status::Failed) continue;
        const float distance = distanceSquared(packs[i], x, z);
        if (distance <= radius * radius) nearby.push_back({distance, i});
    }
    std::sort(nearby.begin(), nearby.end());
    std::size_t warmed = 0;
    for (const auto& item : nearby) {
        if (poll && !poll()) break;
        const auto index = item.second;
        if (packs[index].status == Status::Reading) install(map, index, pending.get());
        else install(map, index, readPack(packPath(index), packs[index].count));
        if (packs[index].status == Status::Loaded) ++warmed;
    }
    if (poll) std::printf("World stream: %zu packs warmed at spawn\n", warmed);
}

void WorldStream::update(MapPreview& map, float x, float z, float radius)
{
    if (pending.valid()) {
        if (pending.wait_for(std::chrono::milliseconds(0)) != std::future_status::ready) return;
        install(map, reading, pending.get());
    }
    std::size_t best = packs.size();
    float closest = radius * radius;
    for (std::size_t i = 0; i < packs.size(); ++i) {
        if (packs[i].status != Status::Waiting) continue;
        const float distance = distanceSquared(packs[i], x, z);
        if (distance < closest) {
            closest = distance;
            best = i;
        }
    }
    if (best == packs.size()) return;
    reading = best;
    packs[best].status = Status::Reading;
    pending = std::async(std::launch::async, readPack, packPath(best), packs[best].count);
}
