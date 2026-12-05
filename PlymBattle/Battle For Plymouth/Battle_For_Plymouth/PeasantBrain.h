#pragma once

#include <algorithm>
#include <cmath>
#include <random>
#include <vector>
#include <assimp/vector3.h>

// One local wanderer. The caller supplies terrain and crowd queries so the
// decision logic can run without either the renderer or the PhysX scene.
struct PeasantBrain {
    enum class State { Idle, Walk, Watch };

    aiVector3D home, position, destination;
    float yaw = 0.0f;
    float wait = 0.0f;
    State state = State::Idle;
    double walkSeconds = 0.0;
    float walkBlend = 0.0f;

    static float random(std::mt19937& generator, float a, float b)
    {
        return std::uniform_real_distribution<float>(a, b)(generator);
    }

    template<class Ground, class Occupied, class Plan>
    void update(float dt, const aiVector3D& player, bool canWatch, std::mt19937& rng,
        const Ground& ground, const Occupied& occupied, const Plan& plan)
    {
        if (dt <= 0.0f) return;
        const auto toPlayer = player - position;
        const float range = state == State::Watch ? 4.2f : 3.0f;
        const bool close = canWatch && std::abs(toPlayer.y) < 1.6f &&
            toPlayer.x * toPlayer.x + toPlayer.z * toPlayer.z < range * range;
        float moved = 0.0f;
        if (close) {
            state = State::Watch;
            turnTo(toPlayer, dt);
        } else {
            if (state == State::Watch) pause(rng);
            if (state == State::Idle) {
                wait -= dt;
                if (wait <= 0.0f) {
                    if (plan(position, home, rng, route)) {
                        destination = route.front();
                        nextWaypoint = 1;
                        state = State::Walk;
                    } else if (!pickDestination(rng, ground, occupied)) pause(rng);
                }
            }
            if (state == State::Walk) {
                auto ahead = destination - position;
                float remaining = std::hypot(ahead.x, ahead.z);
                while (remaining < 0.09f && nextWaypoint < route.size()) {
                    destination = route[nextWaypoint++];
                    ahead = destination - position;
                    remaining = std::hypot(ahead.x, ahead.z);
                }
                if (remaining < 0.06f) {
                    pause(rng);
                } else if (turnTo(ahead, dt) < 0.46f) {
                    const float step = std::min(remaining, 1.05f * dt);
                    auto next = position + aiVector3D(ahead.x / remaining * step, 0.0f,
                        ahead.z / remaining * step);
                    if (ground(next) && std::abs(next.y - position.y) <= 0.23f && !occupied(next)) {
                        position = next;
                        moved = step;
                    } else {
                        pause(rng);
                    }
                }
            }
        }
        // The walk cycle covers about one metre. Advance it by distance so a
        // turning or blocked character cannot appear to walk in place.
        walkSeconds += moved / 1.05f;
        if (moved > 0.0f) {
            walkBlend = std::min(1.0f, walkBlend + dt / 0.18f);
        } else {
            walkBlend = std::max(0.0f, walkBlend - dt / 0.28f);
            if (walkBlend == 0.0f) walkSeconds = 0.0;
        }
    }

private:
    static constexpr float fullTurn = 6.2831853f;
    std::vector<aiVector3D> route;
    std::size_t nextWaypoint = 0;

    void pause(std::mt19937& rng)
    {
        route.clear();
        nextWaypoint = 0;
        state = State::Idle;
        wait = random(rng, 1.3f, 4.4f);
    }

    float turnTo(const aiVector3D& target, float dt)
    {
        if (std::hypot(target.x, target.z) < 0.01f) return 0.0f;
        const float difference = std::remainder(std::atan2(target.x, target.z) - yaw, fullTurn);
        const float limit = 3.1f * dt;
        const float shift = std::max(-limit, std::min(limit, difference));
        yaw = std::remainder(yaw + shift, fullTurn);
        return std::abs(difference - shift);
    }

    template<class Ground, class Occupied>
    bool pickDestination(std::mt19937& rng, const Ground& ground, const Occupied& occupied)
    {
        for (int attempt = 0; attempt < 7; ++attempt) {
            const float bearing = random(rng, 0.0f, fullTurn);
            const float radius = random(rng, 1.8f, 6.5f);
            auto goal = home + aiVector3D(std::sin(bearing) * radius, 0.0f, std::cos(bearing) * radius);
            const auto offset = goal - position;
            const float distance = std::hypot(offset.x, offset.z);
            if (distance < 1.2f) continue;
            const int probes = static_cast<int>(std::ceil(distance / 0.65f));
            float lastHeight = position.y;
            bool clear = true;
            for (int i = 1; i <= probes; ++i) {
                auto sample = position + offset * (static_cast<float>(i) / probes);
                if (!ground(sample) || std::abs(sample.y - lastHeight) > 0.30f || occupied(sample)) {
                    clear = false;
                    break;
                }
                lastHeight = sample.y;
            }
            if (!clear) continue;
            goal.y = lastHeight;
            destination = goal;
            state = State::Walk;
            return true;
        }
        return false;
    }
};
