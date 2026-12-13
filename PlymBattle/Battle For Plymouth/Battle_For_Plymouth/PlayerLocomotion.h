#pragma once

class PlayerLocomotion {
    static constexpr float maxStamina = 100.0f;
    static constexpr float recoveryDelay = 0.75f;
    float stamina = maxStamina;
    float recoveryDelayRemaining = 0.0f;
    bool exhausted = false;
    bool needsSprintRelease = false;

    bool moving = false;
    float bobPhase = 0.0f;
    float bobAmplitude = 0.0f;
    float bobCadence = 0.0f;

    bool spendCombatStamina(float cost);

public:
    static constexpr float sneakSpeed = 1.65f;
    bool isMoving() const { return moving; }
    static constexpr float walkSpeed = 4.0f;
    static constexpr float sprintSpeed = 10.0f;

    bool wantsSprint(bool held) const;
    bool spendAttackStamina(bool withSword);
    bool spendBlockStamina(bool armed, bool withShield);
    void updateStamina(bool sprintHeld, float sprintSeconds, bool jumped, float elapsedSeconds);
    void updateBob(float groundSpeed, float dt);
    void resetBob() { bobPhase = bobAmplitude = bobCadence = 0.0f; }

    float staminaFraction() const { return stamina / maxStamina; }
    void restoreStamina(float fraction) {
        stamina = fraction * maxStamina;
        exhausted = stamina <= 0.0f;
    }
    float verticalBob() const;
    float lateralBob() const;
};
