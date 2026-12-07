#define GLEW_STATIC
#include "BloodSpray.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

void BloodSpray::create(GLuint program)
{
    passLocation = glGetUniformLocation(program, "uBloodPass");
    if (passLocation < 0) return;
    drops.reserve(maxDrops);
    vertices.reserve(6 * maxDrops);
    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vbo);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, 6 * maxDrops * sizeof(Vertex), nullptr, GL_STREAM_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), nullptr);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, u)));
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, red)));
    for (unsigned location = 0; location < 3; ++location) glEnableVertexAttribArray(location);
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void BloodSpray::burst(const aiVector3D& point, const aiVector3D& direction)
{
    if (!vao) return;
    const auto range = [&](float low, float high) {
        return std::uniform_real_distribution<float>(low, high)(random);
    };
    constexpr std::size_t burstCount = 22;
    if (drops.size() + burstCount > maxDrops) {
        const auto overflow = drops.size() + burstCount - maxDrops;
        drops.erase(drops.begin(), drops.begin() + overflow);
    }
    for (std::size_t i = 0; i < burstCount; ++i) {
        const aiVector3D offset(range(-0.065f, 0.065f), range(-0.08f, 0.08f), range(-0.065f, 0.065f));
        const aiVector3D spread(range(-1.15f, 1.15f), range(-0.25f, 1.55f), range(-1.15f, 1.15f));
        drops.push_back({point + offset, direction * range(0.55f, 2.3f) + spread,
            0.0f, range(0.23f, 0.54f), range(0.013f, 0.038f), range(0.52f, 1.12f)});
    }
}

void BloodSpray::update(float dt)
{
    if (dt <= 0.0f || drops.empty()) return;
    const float drag = std::exp(-3.0f * dt);
    for (auto& drop : drops) {
        drop.age += dt;
        drop.velocity *= drag;
        drop.velocity.y -= 6.0f * dt;
        drop.position += drop.velocity * dt;
    }
    drops.erase(std::remove_if(drops.begin(), drops.end(),
        [](const Drop& drop) { return drop.age >= drop.lifetime; }), drops.end());
}

void BloodSpray::draw(const aiVector3D& eye, float yaw, float pitch)
{
    if (drops.empty()) return;
    const float sy = std::sin(yaw), cy = std::cos(yaw);
    const float sp = std::sin(pitch), cp = std::cos(pitch);
    const aiVector3D right(cy, 0.0f, sy);
    const aiVector3D up(sy * sp, cp, -cy * sp);
    const aiVector3D forward(sy * cp, -sp, -cy * cp);

    // Draw translucent droplets back to front without changing the simulation order.
    std::array<const Drop*, maxDrops> sorted;
    for (std::size_t i = 0; i < drops.size(); ++i) sorted[i] = &drops[i];
    std::sort(sorted.begin(), sorted.begin() + drops.size(), [&](const Drop* a, const Drop* b) {
        return a->position * forward > b->position * forward;
    });
    vertices.clear();
    for (std::size_t i = 0; i < drops.size(); ++i) {
        const auto& drop = *sorted[i];
        if ((drop.position - eye) * forward < 0.12f) continue;
        const auto motion = right * (drop.velocity * right) + up * (drop.velocity * up);
        const float speed = motion.Length();
        const aiVector3D direction = speed > 0.05f ? motion / speed : up;
        const float life = drop.age / drop.lifetime;
        const float radius = drop.radius * (1.0f - 0.30f * life);
        const auto longAxis = direction * (radius * (1.0f + std::min(1.25f, speed * 0.52f)));
        const auto shortAxis = (direction ^ -forward) * radius;
        const float alpha = 0.88f * std::min(1.0f, (1.0f - life) * 1.65f);
        const auto corner = [&](float u, float v) {
            const auto p = drop.position + shortAxis * u + longAxis * v;
            vertices.push_back({p.x, p.y, p.z, u, v,
                0.245f * drop.shade, 0.014f * drop.shade, 0.019f * drop.shade, alpha});
        };
        corner(-1, -1); corner(1, -1); corner(1, 1);
        corner(-1, -1); corner(1, 1); corner(-1, 1);
    }
    if (vertices.empty()) return;

    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferSubData(GL_ARRAY_BUFFER, 0, vertices.size() * sizeof(Vertex), vertices.data());
    glUniform1i(passLocation, 1);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vertices.size()));
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
    glUniform1i(passLocation, 0);
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void BloodSpray::release()
{
    glDeleteVertexArrays(1, &vao);
    glDeleteBuffers(1, &vbo);
    vao = vbo = 0;
    drops.clear();
}
