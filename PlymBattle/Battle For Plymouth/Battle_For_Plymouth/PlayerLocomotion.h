#pragma once

class PlayerLocomotion {
    static constexpr float maxStamina = 100.0f;
    static constexpr float recoveryDelay = 0.75f;
    float stamina = maxStamina;
    float recoveryDelayRemaining = 0.0f;
    bool exhausted = false;
    bool needsSprintRelease = false;

    float bobPhase = 0.0f;
    float bobAmplitude = 0.0f;
    float bobCadence = 0.0f;

    bool spendCombatStamina(float cost);

public:
    static constexpr float walkSpeed = 4.0f;
    static constexpr float sprintSpeed = 10.0f;

    bool wantsSprint(bool held) const;
    bool spendAttackStamina(bool withSword);
    bool spendBlockStamina(bool armed);
    void updateStamina(bool sprintHeld, float sprintSeconds, bool jumped, float elapsedSeconds);
    void updateBob(float groundSpeed, float dt);
    void resetBob() { bobPhase = bobAmplitude = bobCadence = 0.0f; }

    float staminaFraction() const { return stamina / maxStamina; }
    float verticalBob() const;
    float lateralBob() const;
};
