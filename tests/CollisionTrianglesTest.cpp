// Run with the repository root as working directory. No PhysX or GPU required.
#include "CollisionTriangles.h"
#include <array>
#include <cassert>
#include <fstream>
#include <sstream>

int main()
{
    using Point = std::array<float, 3>;
    std::vector<Point> vertices;
    std::vector<std::uint32_t> indices;
    auto decode = [&](const std::string& bytes) {
        std::istringstream file(bytes);
        return CollisionTriangles::read(file, vertices, indices);
    };
    const std::uint32_t header[] = {0x80000002, 3};
    std::string packed(reinterpret_cast<const char*>(header), sizeof(header));
    // All coordinates zero except the second vertex's X, which is 1.0.
    packed.append(36, '\0');
    packed[8+7] = packed[8+8] = char(0x80);
    packed[8+10] = packed[8+11] = char(0x3f);
    packed.append("\0\1\1\0\xff\xff", 6);
    for (int i = 0; i < 3; ++i) packed.append("\0\0\0\0\xff\xff", 6);
    assert(decode(packed));
    assert((indices == std::vector<std::uint32_t>{0,1,2,2,1,0}));
    assert(vertices.size() == 3 && vertices[1][0] == 1.f && vertices[2][0] == 0.f);
    for (std::size_t i = 0; i < packed.size(); ++i) assert(!decode(packed.substr(0, i)));
    packed[44] = 3;
    assert(!decode(packed));
    std::string legacy(40, '\0');
    legacy[0] = 1;
    assert(decode(legacy) && indices.size() == 3 && indices.back() == 2);
    std::ifstream file("assets/world/colliders.bin", std::ios::binary);
    std::uint32_t boxes = 0;
    assert(file.read(reinterpret_cast<char*>(&boxes), 4));
    file.seekg(24 * boxes, std::ios::cur);
    assert(CollisionTriangles::read(file, vertices, indices));
    assert(!indices.empty() && file.peek() == std::char_traits<char>::eof());
}
