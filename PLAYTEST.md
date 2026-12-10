# Battle for Plymouth — Playtest log

This log records my observations from playing or reviewing Battle for Plymouth during COMP3016 Coursework 2. The dates and development phases help place the reports. Several observations may come from the same session. A follow-up discussion or a successful build only counts as a retest where I reported what I saw in the game.

## Early prototype and core gameplay · 21–26 November 2026

| Playtest | What I observed | Follow-up |
| --- | --- | --- |
| Renderer smoke test | The window opened and displayed the orange triangle. After correcting the rotation, the spinning shape looked right and the camera controls worked. | Confirmed the basic renderer and camera were ready for the map. |
| Walking and terrain collision | The new movement worked in the game once PhysX terrain collision was connected. | Continued with building collision and interiors. |
| Building collision | I tried the building collision in-game and confirmed it worked in the area I checked. | The Brookfield boundary-wall landing and walk-off also received a separate automated check. |
| Farmhouse door | I tested the original Brookfield door in-game and confirmed that it opened. | The system was extended to the rest of the map. My test covered the original door. Later testing confirmed all doors behaved correctly |
| Consecutive jumps | While moving, I sometimes could not jump again for a while even with stamina left. I had seen it before stamina was added. | Jump input buffering was added. |

## Terrain, foliage and movement · late November–1 December 2026

| Playtest | What I observed | Follow-up |
| --- | --- | --- |
| Ground surfaces | Physical paths and field surfaces looked glitchy where they met the terrain. | Replace them with painted ground surfaces. |
| First cliff pass | The cliff looked good in the area I reviewed. | I asked to extend the treatment to the relevant coast and develop the harbour and quay. |
| Fly-to-walk transition | Switching between flight and walking sent me back to a previous position. Flight also felt slow for crossing the map. | Added faster flight and a transition that kept my current position. |
| Procedural grass pilot | I confirmed the first grass pass worked and asked to extend it across the map. | On further review, the grass still looked sparse and too uniform. I asked for denser, more varied blades. |
| Town grass | The grassy parts of towns looked worse than the open countryside and needed more grass. | I asked to increase coverage specifically on grassy town surfaces. |
| Woodland pilot and revisions | I could still see too much sky and ground through the trees and shrubs. A later textured foliage pass looked better. | I approved applying the improved foliage across the map and asked for more variation in trunks and tree heights. |
| Frame rate | I encountered low frame rate while playing. | Ai assisted in code optimisation and noticably improved framerate in both Debug and Release. |
| Movement feel | Walking and running bob felt glitchy. Stamina regeneration and restarting sprint after exhaustion were unreliable. | Improved the look and feel, and reliability of movement with guidance from AI. |

## Lighting, UI and world layout · 3–6 December 2026

| Playtest | What I observed | Follow-up |
| --- | --- | --- |
| Lighting and haze | The first pass looked slightly better, but the scene still felt flat. | I added more depth in the lighting and for light to pass through tree leaves. AI assisted in the subsurface scattering effect on tree and bush leaves. |
| Grass after the water update | The grass looked flat, dark and grey. | The cause was a shared shader between the grass and water models. This regression was fixed by separating them. |
| Tree placement | English oaks floated above the terrain. On a later check I still saw floating trees of other types. | Grounded all trees and double checked in game map. |
| Downhill sprint | Sprint did not work reliably while running down a slope. | Fixed as part of a broader movement and world polish pass. |
| Interaction HUD | The interactable prompt looked too large and blurry. Text also became pixelated at full screen. | Implemented window-scaled UI, clearer text and an **E** indicator with the help of AI. |
| Street near St Andrew’s | Foundation steps projected into the street and narrowed the route. | I used AI to perform a grading and threshold pass. Improved but not perfect and will come back to it at a later date. |
| Field walls and hedges | The tops of the walls were not properly textured | Fixed the texture for the walls. |
| Menu and shadows | The menus had inconsistent button styles and colours. On steep terrain I saw pixelated shadow edges and visible terrain triangles. | Used AI to generate consistent buttons and I also increased the sampling on shadows to create smoother edges. |
| NPC walk cycle | Peasants stopped moving while their legs were still in a walking pose. | Used AI to get their legs to return to a neutral stance when they stopped. |
| Quay, buildings and field boundaries | Quay buildings and boats floated. Some shrubs sat too low or looked much darker than others. I found misaligned foundations, stairs occupying paths, watermills with stairs and no supporting foundations, and gaps in field walls. | I used AI to quickly perform a map-wide grounding and placement pass. |
| Well and streams | The well texture looked stripy. Streams had straight edges and looked like moving blue slabs. | Created well texture and assigned relevant faces the new texture to remove the stripy look. I used AI for more natural looking stream edges across the map. |

## Quests, combat and later checks · December 2026

| Playtest | What I observed | Follow-up |
| --- | --- | --- |
| Blacksmith quest failure test | I killed the blacksmith and was still able to complete the quest. | Made it so his death immediately resolved the quest as a failure. |
| Ragdolls | NPCs simply laid down when they died and I found it boring | I used AI to help me create the ragdoll effect and apply it to the death of NPCs. |
| Smithy-to-camp route | The bandit camp felt far away and the walk there was boring. | I asked for a more engaging route and more bandits at the camp. |
| NPC close-up | NPCs disappeared as I approached them. I suspected collision might be involved. | With the help of AI I diagnosed and fixed the issue. Collision was a factor. |
| Terrain detail review | The latest world pass looked good to me. I wanted more variation at ground level. | I used AI to help efficiently create verges, small cliffs, outcrops and distance-based terrain detail. |
| Field-boundary comparison | After I scaled the bushes taller and wider in Blender, some came out much thinner in the game than in the Blender preview. | I reported the difference between authoring and runtime to my AI and it helped me to fix the problem. |
| Melee targeting and pursuit | I wanted soft targeting when in combat. Enemies gave up too quickly when I broke line of sight. | I added longer NPC pursuit and a search phase after enemies lost sight of me. |
| Sprint stamina | Traversing the map took too long with the current stamina drain | I reduced the stamina cost of sprinting. |

