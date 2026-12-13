#include "PlayerLocomotion.h"

#include <algorithm>
#include <cmath>

bool PlayerLocomotion::wantsSprint(bool held) const
{
    return held && !exhausted && !needsSprintRelease;
}

bool PlayerLocomotion::spendAttackStamina(bool withSword)
{
    return spendCombatStamina(withSword ? 14.0f : 7.0f);
}

bool PlayerLocomotion::spendBlockStamina(bool armed, bool withShield)
{
    const float cost = armed ? 18.0f : 10.0f;
    return spendCombatStamina(withShield ? cost * 0.5f : cost);
}

bool PlayerLocomotion::spendCombatStamina(float cost)
{
    if (stamina < cost) return false;
    stamina -= cost;
    recoveryDelayRemaining = recoveryDelay;
    exhausted = exhausted || stamina <= 0.0f;
    return true;
}

void PlayerLocomotion::updateStamina(bool sprintHeld, float sprintSeconds, bool jumped, float elapsedSeconds)
{
    constexpr float sprintDrain = 5.0f;
    constexpr float jumpCost = 5.0f;
    constexpr float recoveryRate = 15.0f;
    constexpr float minimumAfterExhaustion = 25.0f;

    const float cost = sprintSeconds * sprintDrain + (jumped ? jumpCost : 0.0f);
    if (cost > 0.0f) {
        stamina = std::max(0.0f, stamina - cost);
        recoveryDelayRemaining = recoveryDelay;
        if (stamina == 0.0f) {
            exhausted = true;
            needsSprintRelease = sprintHeld;
        }
    }
    else {
        const float recoveryTime = std::max(0.0f, elapsedSeconds - recoveryDelayRemaining);
        recoveryDelayRemaining = std::max(0.0f, recoveryDelayRemaining - elapsedSeconds);
        stamina = std::min(maxStamina, stamina + recoveryRate * recoveryTime);
        if (stamina >= minimumAfterExhaustion) exhausted = false;
    }
    if (!sprintHeld) needsSprintRelease = false;
}

void PlayerLocomotion::updateBob(float groundSpeed, float dt)
{
    moving = groundSpeed > 0.12f;
    const float walking = std::min(1.0f, groundSpeed / walkSpeed);
    const float running = std::max(0.0f, std::min(1.0f,
        (groundSpeed - walkSpeed) / (sprintSpeed - walkSpeed)));
    const float targetAmplitude = walking * (0.026f + 0.024f * running);
    const float targetCadence = walking * (5.2f + 3.0f * running);
    const float blend = 1.0f - std::exp(-11.0f * dt);
    bobAmplitude += (targetAmplitude - bobAmplitude) * blend;
    bobCadence += (targetCadence - bobCadence) * blend;
    bobPhase = std::fmod(bobPhase + bobCadence * dt, 6.2831853f);
}

float PlayerLocomotion::verticalBob() const
{
    return std::sin(2.0f * bobPhase) * bobAmplitude;
}

float PlayerLocomotion::lateralBob() const
{
    return std::sin(bobPhase) * bobAmplitude * 0.23f;
}
