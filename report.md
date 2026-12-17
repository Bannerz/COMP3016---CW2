# Battle for Plymouth
**COMP3016 – Games Programming | Coursework 2**

**Developer:** Alex Banfield  
**Platform:** Windows PC, Windows Virtual Machine (ARM), and Steam Deck (via compatibility layer)  
**Language:** C++  
**Graphics API:** OpenGL  
**Genre:** Open-world historical action RPG  

**Video demonstration** 

[Source code](https://github.com/Bannerz/COMP3016---CW2)
| [AI Development Log](AI_DEVELOPMENT_LOG.md)
| [Playtesting Evidence](PLAYTEST.md)
| [Installation Instructions](README.md)

![A galleon in Sutton Harbour with Plymouth and St Andrew’s beyond the quay](Artwork/SuttonHarbour.webp)

*Figure 1. Sutton Harbour and St Andrew’s. Blender render of the game’s exported environment and ship models with custom lighting, sky and water.*

## 1. Introduction

Battle for Plymouth is a first-person, open-world action RPG set in
a fictionalised representation of Plymouth, England, circa 1450,
towards the end of the Hundred Years' War.

The player begins as an ordinary civilian and gradually becomes
involved in the defence of Plymouth against an impending attack by
Breton mercenaries and maritime raiders. Through exploration,
dialogue, combat and quests, the player develops familiarity with
the town and its inhabitants before being required to defend them.

The project was developed in C++ using OpenGL, with the aim of
creating a complete, playable game while exploring the underlying
systems involved in modern 3D game development.

With substantial AI assistance, I also developed a Blender editor and export tools. These let me change the town layout, edit building templates and generate the assets used by the game.

The finished prototype contains approximately one hour of gameplay
when completing the main campaign and all available side quests,
as demonstrated during my own complete playthrough on Steam Deck
using a controller.

## 2. Proposal and changes in scope

[Original Week 7 proposal (PDF)](COMP3016%20Coursework%202%20-%20Proposal.pdf)

The original idea was to give the player a short route through Plymouth, teach them to fight and then ask them to defend the harbour. The biggest change was how much time the player spends in the town before the raid. They meet the blacksmith, help an injured guard and train at the castle. When the fighting starts, they have a reason to recognise the people and places at risk.

| Original plan | What changed and why |
| --- | --- |
| A short preparation route and a bounded defence encounter | The campaign grew to 11 main quests, seven preparations and 12 side quests. Returning to familiar locations gave exploration a purpose and made it possible to show the consequences of the raid. |
| One enemy type and up to three active opponents | The game includes guards, bandits and raiders. The opening camp has four bandits. Practice bouts, crimes and the invasion needed different rules for hostility and rewards. |
| OpenGL 4.0 and terrain materials based mainly on slope and height | The application requests an OpenGL 4.1 core context. Painted masks let me position streets and paths deliberately, including where two surfaces have similar slopes. |
| irrKlang audio | The Windows build uses Media Foundation to decode music and SDL3 audio streams for playback. This makes use of the Windows media stack and the SDL dependency already in the game. |
| A standalone submission within 150 MB | Texture compression, shared models and heightfield terrain reduce duplication. The final ZIP size still needs to be measured against the proposal. |


## 3. Gameplay

The opening quest, *Blood and Iron*, starts with Will at the harbour smithy. The player follows a trail to a bandit camp, fights the bandits and searches a chest. This introduces the basic loop of talking to someone, following evidence, acting on it and returning for the outcome.

In *The Fallen Watchman*, the player finds Kit injured and can acquire a shield. *Earn Your Colours* takes the player to the castle for training and armour. Later, the player has to defend the quay, help civilians and fight through the town. The campaign continues into the aftermath of the attack.

Two preparations, *A place of safety* and *Call the watch*, are required before the defence. The other five let the player decide how much to do for the town before the attack.

Between story objectives, the player can take paid jobs, trade, investigate side quests and discover fast-travel locations. The [gameplay guide](README.md#campaign) explains controls and interactions.

## 4. Dependencies and build

| Component | Role in the project |
| --- | --- |
| C++17, Visual Studio and CMake | Compile the Windows game and build dependencies |
| SDL3 3.4.16 | Window creation, input, audio playback and file operations |
| OpenGL 4.1, GLSL and GLEW 2.2.0 | Create the rendering context, load OpenGL functions and run shaders |
| Assimp | Import models, materials and skeletal animation data |
| NVIDIA PhysX 5.4.2 | Handle terrain, character movement, collision queries and ragdolls |
| libwebp | Decode compressed textures |
| Windows Media Foundation and Windows Imaging Component | Decode music and supported image formats |
| Blender and Python | Edit the world and export runtime assets offline |

The [build instructions](README.md#game-assets-and-build) cover a fresh checkout, dependency restoration and the Release build. The [submission script](Package-Submission.ps1) packages the executable, source and assets.


## 5. Architecture and programming patterns

The [main loop][main] coordinates input, simulation and rendering. A useful example is a quest interaction. The campaign determines the current objective, the scene places its speaker or clue, and the UI presents the choices. The player's response can change the campaign state and therefore what appears in the world.

| Pattern or technique | Example in the game |
| --- | --- |
| Game loop | The application processes input, updates gameplay and draws the resulting frame. Opening a conversation suspends normal play. |
| Finite state machine | [Combat reactions][combat-h] distinguish peaceful, fighting, searching and fleeing behaviour. The campaign separately tracks peace, suspicion, preparations, invasion and recovery. |
| Data-driven design | [Quest definitions][quests] specify locations, dialogue and actions. [Campaign logic][campaign] interprets these records and tracks progress. |
| Shared resources and instancing | The [world packer](Plymouth_Editor/scripts/pack_world.py) stores a model once with multiple placement transforms. This is particularly useful for repeated houses and vegetation. |

### Simplified UML class diagram

The diagram follows the campaign and save systems. A solid diamond indicates data held by the class. Dashed arrows show where one class uses another.

```mermaid
classDiagram
    GameSave *-- Campaign : stores progress
    Campaign *-- Inventory : bag
    Quest *-- Objective : steps
    Campaign ..> Quest : reads definitions
    Scene ..> Campaign : checks progress
    Scene ..> MapPreview : places scenery
    Scene ..> PlayerPhysics : checks ground
    Scene ..> CampCombat : coordinates encounters
```

## 6. Rendering and environment

### Terrain and roads

The [terrain renderer][terrain] builds a surface from the exported heightfield. It uses four levels of detail so that nearby ground can show more relief while distant tiles use fewer triangles. PhysX reads the same height samples for collision. This matters at the quay, where changing the visible bank without changing the walking surface would leave the player stepping through it.

The [fragment shader][frag] compares the colour channels of the terrain paint to identify grass and roads. It also uses distance from the town and harbour to vary the road material. A painted route can therefore transition from a gravel track to a cobbled street as it approaches the town.

### Water, lighting and shadows

The shader combines waves at different frequencies to disturb the water surface. A Fresnel term increases the contribution of reflected sky at shallow viewing angles. Looking down from the quay shows more of the water colour, while looking towards the horizon shows more sky. The [shadow pass][shadows] adds directional shadows from buildings and scenery.


## 7. Game mechanics and implementation

### Movement, stamina and stealth

[PlayerLocomotion][move] manages stamina and movement state. [PlayerPhysics][physics] handles the character capsule. Crouching reduces its height, slows movement and disables jumping and sprinting. When the player tries to stand under an obstruction, the controller waits until there is enough headroom.

The eye icon communicates whether the player is hidden, being searched for or detected. A surprise hit deals twice the normal damage if the attacker remains undetected from the start of the swing until contact. This rewards timing and positioning. Practice fights are excluded.

### Combat, inventory and rewards

[CampCombat][combat] handles attacks, enemy reactions and looting. Once a defeated enemy settles, the player can search the body. A bandit can yield a penny, while a guard can yield a buckle that can be sold. Marking the body as looted prevents repeated collection.

[Inventory][bag] tracks item quantities and timers. The campaign stores the player’s money in pennies. [Side activities][jobs] use a 600-second cooldown to stop the player repeatedly collecting the same reward. The game saves collected items, but uncollected loot on bodies is lost when reloading.

### Quests and exploration

Quest identifiers are kept in a stable order so that existing save data continues to refer to the same quests. [CampaignScene][scene] uses the current phase to change what the player sees. For example, the harbour has a permanent ship at anchor and two additional ships appear during the invasion. [Exploration][explore] tracks map discovery and access to fast travel.

## 8. NPC behaviour and audio

Townspeople use painted roads, lanes and approaches to move through the settlement. Guards and bandits draw their weapons when alerted and put them away when they stand down. Searching gives enemies a response to losing sight of the player behind a building.

[Sound effects][sounds] use the surface underfoot to vary footsteps. [GameAudio][audio] streams music on a worker thread. Nearby water and fires contribute environmental sound. These cues help distinguish a walk along the quay from a walk through fields.

## 9. World editor and asset pipeline

The [Blender editor](Plymouth_Editor/) separates the map layout from detailed building templates. This lets me improve a repeated house in one place. During [assembly](Plymouth_Editor/scripts/assemble_map.py), the tools load the templates, grade building plots and position scenery. The [exporter](Plymouth_Editor/scripts/export_world.py) then writes visual assets, collision and terrain data for the game.

The quay exposed a weakness in this process. Its three stone approaches looked solid, but the top faces pointed downwards. Correcting their winding fixed the collision surfaces. Grading the ground along the rear edge also reduced the drop between the street and the paving.

## 10. Performance and optimisation

[World streaming][stream] divides scenery into packs. The renderer can limit distant detail, while the [asset optimiser](Plymouth_Editor/scripts/optimize_assets.py) reduces the storage cost of geometry and collision data. WebP compression targets texture size. A smaller download and a faster frame are separate outcomes, so each needs its own measurement.


| Test location | What to compare | Result |
| --- | --- | --- |
| Sutton Quay | Water and reflections from a fixed viewpoint | Pending |
| St Andrew’s and nearby streets | Dense buildings and shadows | Pending |
| Open countryside | Terrain detail and foliage distance | Pending |

## 11. Use of AI

I used ChatGPT for explanations, code generation, debugging, Blender scripting, asset preparation, and testing. I directed the design, played the builds and reported problems. AI assistance included substantial implementation work on the editor and assets.

The [AI Development Log](AI_DEVELOPMENT_LOG.md) records the tools, categories of use, representative prompts and verification work. Two examples from development show how I evaluated the output.

| Request, paraphrased | Verification and repository evidence |
| --- | --- |
| Double damage when attacking undetected | The [combat test](tests/CampaignCombatTest.cpp) checks a surprise hit and the normal follow-up attack. |
| Fix the quay paths and use the galleons | I identified both issues during my full playthrough. Subsequent checks exercised the crossings and sampled water depth beneath the ships. See the [harbour changes][harbour-commit]. |


## 12. Exception handling and test cases

[GameSave][save] checks the file identifier and version before accepting saved data. It reads into a temporary state and validates values before applying them. When saving, it writes a temporary file and renames it after a successful write. This reduces the risk of losing the previous save if writing fails.

The [model loader][map] catches import exceptions and reports the affected file. It also checks for a missing scene, root node or mesh before attempting to use imported data.

| Test | What it checks | Evidence |
| --- | --- | --- |
| World navigation | Objective locations and access across the three stone approaches and two timber jetties | [World test](tests/CampaignWorldTest.cpp) covered 108 objectives with no reported failures. All five crossings passed in both directions. |
| Dialogue and scenery | Speaker positions, clue models and ship clearance | [Scene test](tests/CampaignSceneTest.cpp) checked 61 dialogue targets and 29 clue models. |
| Combat | Encounter progression and surprise damage | [Combat test](tests/CampaignCombatTest.cpp) passed the double-damage and normal follow-up checks. |
| Save compatibility | Loading older versions and restoring saved state | [Save test](tests/CampaignSaveTest.cpp) |
| Collision data | Reading packed triangle data | [Collision test](tests/CollisionTrianglesTest.cpp) |

The headless checks exercise game logic and physics without displaying the Windows game. They cannot verify whether the lighting looks right, the controls feel comfortable or the player understands an objective.

## 13. Playtesting and reflection

[Full playtest log](PLAYTEST.md) · [Complete campaign run](PLAYTEST.md#full-campaign-and-side-quests--december-2026)

I completed the main campaign and every side quest on Steam Deck using a controller. The run took approximately one hour. An earlier attempt had stalled when the quay failed the open-ground check. Getting through the final battle on the later run confirmed that I could now complete that sequence.

The same run exposed the missing ships and the collision issues on the paths leading inland. A check at the quest marker alone would have missed those approaches. In future I would test each important location from several directions, including how the player leaves it after the objective is complete.

The updated ships and crossings still need an in-game Steam Deck retest. The original proposal also planned two external playtests. The evidence linked here records my own observations.

## 14. Sample screens


## 15. Evaluation

The strongest result is that the systems work together over a complete campaign. A player can learn the town through smaller jobs, earn equipment and then use that knowledge and equipment during the raid. My Steam Deck run took about an hour and included every side quest, which is considerably more content than the short route I originally proposed.

The hardest problems appeared where different systems met. At the quay, the visible paving, the collision mesh and the quest’s idea of suitable ground all had to agree. I would build a small test area with a sloping street, a doorway and a raised platform earlier in development, then run traversal checks after each export. I would also leave more time for independent playtesting and repeatable performance measurements.

## 16. Supporting evidence

- [Campaign design](CAMPAIGN_DESIGN.md) and [automated test sources](tests/)
- [Spatial sound effects](https://github.com/Bannerz/COMP3016---CW2/commit/311c13fe526669fddc37a911b2315ad5a90eccbc)
- [Combat looting and resident identities](https://github.com/Bannerz/COMP3016---CW2/commit/79f8170362c05bf1c03b9df4f67edc7d419e1c29)
- [Quest scenery and interactions](https://github.com/Bannerz/COMP3016---CW2/commit/0f8119afb0f1c3e6975aa91874c92e01780d2366)
- [Campaign and UI expansion](https://github.com/Bannerz/COMP3016---CW2/commit/99eaf720c8f32699499e94f8619c9478ce76dc27)
- [Sutton Quay access and harbour ships][harbour-commit]


[harbour-commit]: https://github.com/Bannerz/COMP3016---CW2/commit/1e7b6645c7cea9c51b57b6b8e16b95f26c952d98
[main]: PlymBattle/Battle%20For%20Plymouth/Battle_For_Plymouth/main.cpp
[combat-h]: PlymBattle/Battle%20For%20Plymouth/Battle_For_Plymouth/CampCombat.h
[quests]: PlymBattle/Battle%20For%20Plymouth/Battle_For_Plymouth/CampaignData.inc
[campaign]: PlymBattle/Battle%20For%20Plymouth/Battle_For_Plymouth/Campaign.h
[terrain]: PlymBattle/Battle%20For%20Plymouth/Battle_For_Plymouth/TerrainLod.cpp
[frag]: assets/shaders/basic.frag
[shadows]: PlymBattle/Battle%20For%20Plymouth/Battle_For_Plymouth/ShadowMap.h
[move]: PlymBattle/Battle%20For%20Plymouth/Battle_For_Plymouth/PlayerLocomotion.cpp
[physics]: PlymBattle/Battle%20For%20Plymouth/Battle_For_Plymouth/PlayerPhysics.cpp
[combat]: PlymBattle/Battle%20For%20Plymouth/Battle_For_Plymouth/CampCombat.cpp
[bag]: PlymBattle/Battle%20For%20Plymouth/Battle_For_Plymouth/Inventory.h
[jobs]: PlymBattle/Battle%20For%20Plymouth/Battle_For_Plymouth/CampaignServices.h
[scene]: PlymBattle/Battle%20For%20Plymouth/Battle_For_Plymouth/CampaignScene.h
[explore]: PlymBattle/Battle%20For%20Plymouth/Battle_For_Plymouth/Exploration.h
[audio]: PlymBattle/Battle%20For%20Plymouth/Battle_For_Plymouth/GameAudio.cpp
[stream]: PlymBattle/Battle%20For%20Plymouth/Battle_For_Plymouth/WorldStream.cpp
[save]: PlymBattle/Battle%20For%20Plymouth/Battle_For_Plymouth/GameSave.h
[map]: PlymBattle/Battle%20For%20Plymouth/Battle_For_Plymouth/MapPreview.cpp
[sounds]: PlymBattle/Battle%20For%20Plymouth/Battle_For_Plymouth/SoundEffects.h
