# NPC combat animation sources

The left jab, right cross, and chest hit come from the Quaternius Universal Animation Library. The GLBs here use KinemIQ's CC0 1.0 exports. `source_bind.json` contains the skeleton bind transforms extracted from the companion mannequin.

[Quaternius Universal Animation Library](https://quaternius.com/packs/universalanimationlibrary.html) · [KinemIQ export and licence](https://huggingface.co/datasets/Kinemiq/free-game-animations)

The Plymouth export bakes the upper-body rotations onto the existing NPC rigs. The gameplay timer sets the moment the punch connects, and movement and ragdolls use the existing skeleton.
