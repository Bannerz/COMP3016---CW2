# AI development log

**Project** — Battle for Plymouth, COMP3016 Coursework 2  
**Log created** — 21 November 2026  
**Tool** — AI (ChatGPT), including Blender Python for scene and mesh editing\
**Approach** — Iterative map development, with AI assistance for implementation, asset integration and verification

## Development approach

I set the direction for an explorable map inspired by late medieval Plymouth and asked for a workflow that would let me edit the layout and building designs on my PC. I chose the assets to integrate, identified problems with the houses and approaches, and directed revisions. AI wrote the Blender tools, generated and repaired geometry, placed assets, and ran the checks described below.

The prompt summaries are reconstructed examples of the requests that guided the work. They are representative paraphrases. The starting point for this repository is the editable map and its offline tools. I wrote the initial C++ renderer and movement code with AI guidance. Later entries record where I asked AI to implement or fix features directly and how the results were checked.

## Development record

### AI-01 — Terrain and settlement meshes

**Objective** — Turn a modern elevation reference into an explorable landscape inspired by Plymouth around the mid to late 1400s.

**Representative prompt** — Use the terrain and research notes to suggest a medieval shoreline and settlement. Add routes, farmland and village features that make the map interesting to explore.

**AI contribution** — Used Blender scripts to adapt the modern terrain, shape hills and channels, and generate roads, paths, fields, boundaries and early building forms. Added farmyards, trade locations, bridges, streams and small scenery such as wells and vegetation. Later passes replaced selected placeholders with more detailed models.

**Refinement and verification** — My feedback expanded the initial town to include smaller settlements and more varied terrain. The landscape and fictional destinations are artistic interpretations based on the project references.

**References** — [Map layout](Plymouth_Editor/Map_Layout.blend), [detailed environment](Plymouth_Editor/World_Environment.blend).

### AI-02 — Supplied meshes and reusable templates

**Objective** — Replace simple placeholders with detailed models and keep each design editable in one place.

**Representative prompt** — Integrate the supplied houses, church, trees and trade buildings and distribute the taverns through the town. Keep a reusable source for each design.

**AI contribution** — Imported and organised the supplied house, church, tree, tavern and civic/trade packs. Reused their meshes and materials, fitted models to existing plots, preserved separate door leaves and hinge origins, and distributed variations across the map. AI generated the integration and placement work. The supplied model geometry remains attributable to the source assets, with subsequent geometry changes described below.

**Refinement and verification** — Earlier exports checked asset counts and terrain preservation. Visual review identified leftover placeholders and detached panels, which were removed from the export. The editor migration ultimately packaged 63 shared templates.

**References** — [Template catalogue](Plymouth_Editor/catalog.json), [template files](Plymouth_Editor/Templates/).

### AI-03 — Lightweight Blender map editor

**Objective** — Make the map responsive to edit and let one saved template change update every placement of that design.

**Representative prompt** — Split the crowded Blender scene into a light layout and individual design files. Let me move placements, open and preview one design, and export the full scene afterwards.

**AI contribution** — Split the world into a layout, a detailed environment and template files indexed by a catalogue. Building markers store the template identifier and placement transform. Vegetation uses point clouds with per-point rotation, scale and identity. The sidebar opens or previews a selected template, adjusts vegetation and helps place building markers on the ground. The coarse terrain grid stores its original elevations, allowing the exporter to transfer height edits onto the detailed mesh.

**Refinement and verification** — The migration recorded 16,612 placements. The layout stored about 455,000 vertices, compared with about 793 million visible vertices in the old scene when repeated instances were counted. An isolated test edit reached every instance of the chosen house template. Tests also checked duplicate identities, moving doors and foundations with their building, and a quest marker following its mill. Initial tests caught a stale parent transform and a duplicate that could claim an original door identity. AI corrected both. Opening and clearing a linked template preview was verified on the copied map kit.

**References** — [Editor sidebar](Plymouth_Editor/scripts/editor_ui.py), [shared editor helpers](Plymouth_Editor/scripts/editor_common.py), [map assembly](Plymouth_Editor/scripts/assemble_map.py).

### AI-04 — House mesh repairs

**Objective** — Repair awkward stairs and exterior framing, and connect each chimney to a usable-looking hearth.

**Representative prompt** — Inspect the townhouse, merchant house, narrow row house and weaver's cottage. Rebuild the inaccessible stair layouts and give each house a coherent fireplace and chimney.

**AI contribution** — Restored separate named meshes from the supplied geometry and preserved the existing door pivots. Used Blender Python to construct full-depth treads, risers, stringers and rails. Recut upper floorboards and joists around the stair openings in the three two-storey designs. Refitted diagonal braces and added masonry hearths, smoke hoods, hollow flues, roof openings and flashing across the four designs. The weaver's cottage remained single-storey.

**Refinement and verification** — I questioned whether the first stair layouts were accessible. AI moved the flights inward using the ground-floor footprint and checked headroom above 46 treads and a clear path through each flue. In the earlier prototype, two full-map stair failures came from neighbouring foundations whose collision boxes extended past the visible stonework. Using the actual foundation mesh for collision resolved both. The automated capsule passed standing ascent and descent on 399 placed staircases. The geometry is AI-scripted and uses the supplied materials.

**References** — [Medieval Townhouse](Plymouth_Editor/Templates/Buildings/House_Medieval_Townhouse.blend), [Merchant House](Plymouth_Editor/Templates/Buildings/House_Merchant_House.blend), [Narrow Row House](Plymouth_Editor/Templates/Buildings/House_Narrow_Row_House.blend), [Weaver's Cottage](Plymouth_Editor/Templates/Buildings/House_Weavers_Cottage.blend).

### AI-05 — Stone foundations and entrance meshes

**Objective** — Tie the foundations visually to the building bases and replace sloped entrance ramps with masonry steps suited to the setting.

**Representative prompt** — Match exposed foundation stone to the building plinth. Use shallow steps and flagstone landings at entrances, with space to open the doors.

**AI contribution** — Wrote a mesh generator for visible stone courses, recessed mortar, treads, risers and flagstones. It samples the terrain and uses the associated building's stone palette. It groups the visual geometry by map tile and exports solid step collision separately so cosmetic joints do not interrupt walking. Foundation collision follows the rotated foundation mesh.

**Refinement and verification** — AI reviewed Blender renders of a sample frontage and entrance. The earlier full map generated dressing for 934 foundations and rebuilt 949 entrance approaches. That build passed 949 automated doorway checks and 399 interior stair checks. The checks cover scripted threshold crossings and stair traversal.

**References** — [Masonry mesh generator](Plymouth_Editor/scripts/masonry.py), [door metadata](Plymouth_Editor/scripts/door_metadata.py).

### AI-06 — Standalone map export for the fresh repository

**Objective** — Carry the editable map into a clean repository so I can implement the game code myself.

**Representative prompt** — Transfer the current Blender layout, detailed environment and templates. Keep the Blender tools needed to edit and export those assets.

**AI contribution** — Adapted the sidebar to run the map assembler directly in background Blender. The assembler resolves saved template geometry and modifiers, places shared meshes, and regenerates dependent collision and masonry. The exporter writes a static GLB, terrain, collision and placement metadata. Buildings and masonry preserve compatible UV image materials. Terrain and dense vegetation use vertex colours. The transfer includes the map source files and offline tools required for this workflow.

**Refinement and verification** — The transfer was checked against file hashes and all 63 catalogue paths. Preview and clear operations were tested on the prepared copy. Textured export, door interaction and quest/render tests were exercised in the earlier project. Those results describe the prototype used to verify the assets.

**References** — [Editor launcher](Open_Map_Editor.cmd), [world exporter](Plymouth_Editor/scripts/export_world.py), [repository setup](README.md).


### AI-07 — OpenGL setup, shaders and indexed geometry (21–22 November 2026)

**Objective** — Get a small OpenGL 4.1 scene running in Visual Studio and understand the draw path before importing assets.

**Representative prompt** — Help me configure the graphics loader and work through external shaders and indexed drawing in small steps.

**AI contribution** — Inspected the project and build output, diagnosed the missing GLEW include directory and overlapping GLAD/GLEW setup, and explained repo-relative include and link paths. Supplied example code for compiling and linking the GLSL files, uploading a vertex buffer and index buffer, and enabling depth testing. I entered and integrated the examples in the new project and ran the builds.

**Refinement and verification** — I confirmed the window opened, both shaders compiled, and the orange triangle drew. The next iteration reused rectangle corners through an index buffer and used eight vertices and 36 indices to draw a box. A yaw uniform driven by SDL time rotated it. The fragment shader estimated surface normals from position derivatives and shaded the faces.

**References** — `e422c6b` (project setup) and `c8de8ca` (rotating box). The shader stages are now in the repository's assets/shaders folder.

### AI-08 — Perspective and keyboard camera controls (22–23 November 2026)

**Objective** — Replace the flat preview with perspective and move the camera along its viewing axis.

**Representative prompt** — Help me add a perspective camera and make W and S move it at a consistent speed.

**AI contribution** — Provided a GLSL perspective calculation using the viewport aspect ratio and explained the perspective divide. Helped connect the camera distance as a uniform and use elapsed frame time for keyboard movement. When the box appeared to squash, AI inspected my shader and identified a multiplication where the two terms of the Y-rotation calculation should have been added. When the keyboard state call failed to compile, AI checked the local SDL3 header and corrected the example to pass `nullptr` for the unused key count.

**Refinement and verification** — I corrected the rotation and confirmed the spinning shape looked right. After fixing the keyboard call, I reported that the camera controls worked. These were developer run checks on the new renderer.

**References** — `8294e51` (rotation and perspective) and `79841cd` (keyboard camera distance).

### AI-09 — Assimp model loading and the sword texture (23 November 2026)

**Objective** — Replace hard-coded box geometry with a Blender export and display its base colour in the shader.

**Representative prompt** — Help me build Assimp from the supplied source, draw my sword GLB and use the model's UVs to texture it.

**AI contribution** — Inspected the GLB and identified the default sword scene, geometry counts, UVs and embedded PNG maps. Provided build and link guidance for Assimp, then snippets for putting its positions and triangle indices into the existing OpenGL buffers. AI extracted the sword's base-colour PNG from the GLB and converted its RGB pixels losslessly to a BMP, allowing the first texture test to use SDL3. I integrated the vertex layout, texture upload and shader sampler. AI diagnosed the missing `swordTexture` declaration when it stopped the build.

**Refinement and verification** — My console screenshot showed one imported mesh with 2,430 vertices and 2,848 faces. I then confirmed the sword appeared and the texture worked. The preview texture was later converted from BMP to WebP to reduce asset size. Normal and metallic/roughness maps are still embedded in the GLB for future rendering work.

**References** — `675db2c` (Assimp loading), `e486d4f` (base-colour texture), [sword GLB](assets/weapons/sword_test_model.glb) and [WebP texture](assets/weapons/Sword_BaseColor.webp).

### AI-10 — Full map rendering and fly camera (24–25 November 2026)

**Objective** — Render the exported town and navigate the scene using the existing shader program.

**Representative prompt** — Generalise the sword importer to draw the Plymouth GLB and let me move and look around the result.

**AI contribution** — Supplied an example map loader in `MapPreview.h`. It uploads each Assimp mesh once, walks the node hierarchy with the accumulated parent transform, and draws the mesh at each recorded placement. The preview combines vertex colours with material tint. AI guided the change from an overhead view to a perspective fly camera and provided examples for relative mouse motion, pitch limits, keyboard movement and cursor capture. I integrated the examples and tested the scene. At my request, AI later edited comments in the four renderer source files and checked that the executable statements were unchanged.

**Refinement and verification** — I recognised the town in the overhead render and confirmed that the fly camera worked. At this stage, the map preview drew individual placements using material tint and vertex colours. The sword BMP was the first image texture in the new renderer. AI-16 records the later building texture integration.

**References** — `38add94` (overhead map preview), `303e608` (interactive perspective camera) and `1c6d0a6` (rendering comments).

### AI-11 — PhysX terrain, jumping and fly toggle (25 November 2026)

**Objective** — Add a grounded player controller and keep flight available for inspecting the map.

**Representative prompt** — Walk me through building the vendored PhysX libraries and connecting a player capsule to the camera, with jumping and a fly-mode toggle.

**AI contribution** — Provided a CPU-only CMake configuration for the vendored PhysX source, help finding the Debug x64 libraries, and example code for a `PlayerPhysics` class and its integration in `main.cpp`. The class reads the exported height samples, arranges them for PhysX and builds a heightfield. A capsule controller handles movement. The code applies gravity, uses collision flags to determine ground contact, and gives the capsule an upward velocity on a new Space press while grounded. I added the class and build setup, wired the controls, and ran the game. F2 switches from the fly camera to following the capsule's feet plus eye height. Mouse look is shared by both modes.

**Refinement and verification** — I reported that the new movement worked. AI inspected the checked-in source, confirmed that it reads `terrain.bin`, and verified that the exported terrain is a 600 × 600 grid. This stage handled terrain collision. AI-13 records the later integration of `colliders.bin` and `interiors.bin`. The earlier doorway and stair audits relate to the prototype.

**References** — `c8da488` (PhysX terrain walking controls), `PlayerPhysics.h`, and `PlymBattle/Battle For Plymouth/physics/CMakeLists.txt`.

### AI-12 — Repository troubleshooting (21 November 2026)

**Objective** — Publish the initial commit with the map and renderer sources.

**Representative prompt** — Identify why GitHub Desktop cannot publish the initial commit and help remove generated files that block the push.

**AI contribution** — Explained why Visual Studio locks files under `.vs` and distinguished the Windows line-ending warnings from the staging error. Inspected the later Git LFS failure and found 32 pointers in PhysX's unused Flow build folder. AI made a local backup branch, amended the first local commit to remove the pointers from tracking, and added a targeted ignore rule. The local Flow files were retained.

**Refinement and verification** — AI checked that no LFS pointers remained on the amended main branch and that the ignore rule matched. I handled the publish step in GitHub Desktop. Later repository inspection showed `main` tracking `origin/main`.

**References** — `e422c6b` and [.gitignore](.gitignore).

### AI-13 — Static world and building collision (26 November 2026)

**Objective** — Use the exported collision geometry to walk around walls, enter buildings and use their interiors.

**Representative prompt** — Help me load the static map colliders into PhysX, diagnose why the capsule gets stuck when landing on the boundary wall by the farm gate and add building interiors.

**AI contribution** — Provided guidance and C++ examples for loading box colliders and cooking the exported triangle meshes. I integrated the collider loading into the walking controller and tried the changes in-game. After I identified the wall by the signed Brookfield gate, AI traced the remaining failure to inward-facing collision triangles. AI corrected the triangle winding for farm enclosure segments and dry-stone field walls in the exporter and regenerated the collision data. For interiors, AI provided code and guidance to cook each shared template mesh once and create static PhysX actors with the exporter’s placement, rotation and scale. The exported shared geometry leaves openings for the separate door leaves.

**Refinement and verification** — An isolated PhysX check verified that the capsule could land on and walk off both tested sections of the Brookfield enclosure. I tested the building collision in-game and reported that it worked. The current export contains 8,115 box colliders, 1,196,042 static collision triangles and 899 interior instances built from six shared meshes.

**References** — [World exporter](Plymouth_Editor/scripts/export_world.py), [map assembly](Plymouth_Editor/scripts/assemble_map.py), [PlayerPhysics.h](<PlymBattle/Battle For Plymouth/Battle_For_Plymouth/PlayerPhysics.h>).

### AI-14 — Blender export progress (26 November 2026)

**Objective** — Show that the background map export is still running and indicate its current stage.

**Representative prompt** — Add a progress bar to the Blender map editor so I can see where a long export has reached.

**AI contribution** — Added progress updates for the background Blender process and a sidebar timer that reads them. The bar shows an approximate percentage and current stage, including template loading, collision export, render mesh preparation and GLB writing. The editor displays completion when the child process exits successfully and points to the export log on failure.

**Refinement and verification** — I re-exported the map during the wall collision investigation. The export progress comes from stage updates and template counts. The GLB writer reports its stage as a single operation.

**References** — [Editor sidebar](Plymouth_Editor/scripts/editor_ui.py), [progress reporting](Plymouth_Editor/scripts/export_progress.py), [world exporter](Plymouth_Editor/scripts/export_world.py).

### AI-15 — Interactive doors (26 November 2026)

**Objective** — Let the player open and close building doors while keeping the visible leaves and their collision aligned.

**Representative prompt** — Walk me through a single working door first. Check my integration, then use the exported metadata to enable the same interaction across the map.

**AI contribution** — Provided hinge rotation and collider code for the Brookfield farmhouse door. I added the first version and asked AI to check where I had placed the code. AI moved the callable methods into the public section of `PlayerPhysics` and added collider cleanup. After I confirmed the test door worked, AI implemented the map-wide version. It reads hinge, closed pose, collider size, swing angle and group ID from `world.json`, matches each leaf to its Assimp node, and creates a kinematic box collider. In walk mode, E toggles the nearest doorway in reach. The code checks for a player overlap on every leaf before moving the colliders and applying the same hinge rotation to the render meshes.

**Refinement and verification** — I confirmed the single-door implementation in-game. The map-wide Debug build succeeded. An automated test loaded all 949 doorways and 964 leaves from the current export. It verified the Brookfield threshold, a rotated door and a two-leaf door, including both leaves staying open when one is obstructed. AI did not exercise the map-wide E key input in the game window during that test.

**References** — [MapDoors.h](<PlymBattle/Battle For Plymouth/Battle_For_Plymouth/MapDoors.h>), [MapPreview.h](<PlymBattle/Battle For Plymouth/Battle_For_Plymouth/MapPreview.h>), [PlayerPhysics.h](<PlymBattle/Battle For Plymouth/Battle_For_Plymouth/PlayerPhysics.h>), [door metadata exporter](Plymouth_Editor/scripts/door_metadata.py).

### AI-16 — Building base-colour textures (26 November 2026)

**Objective** — Show the authored building materials in the OpenGL game and add surface detail to older meshes without UVs.

**Representative prompt** — Make the buildings use their exported image textures in-game and give the remaining foundations, steps and similar surfaces a matching finish.

**AI contribution** — AI inspected the existing GLB and found that the exporter already preserved the architectural images and UVs. AI adapted the earlier prototype’s Windows Imaging Component decoder for the current renderer, wired Assimp’s base-colour references and UVs into the mesh upload, and reused the decoded OpenGL textures across placements. The fragment shader samples the authored textures in linear colour and converts the lit result for display. Selected materials without UVs use shared images projected in world space or a shader pattern for cloth and thatch. The work reused the existing GLB and its packed images. This implementation covers base colour. Normal maps and roughness are still pending.

**Refinement and verification** — The Debug build succeeded. A hidden OpenGL 4.1 test loaded 38 GPU textures, reported 3,097 UV-textured meshes and 3,345 meshes with fallback surface detail, and rendered the same Brookfield view with texturing enabled and disabled. AI inspected the comparison images and checked that OpenGL reported no errors after rendering and cleanup.

**References** — [MapTextures.h](<PlymBattle/Battle For Plymouth/Battle_For_Plymouth/MapTextures.h>), [MapPreview.h](<PlymBattle/Battle For Plymouth/Battle_For_Plymouth/MapPreview.h>), [vertex shader](assets/shaders/basic.vert), [fragment shader](assets/shaders/basic.frag).

### AI-17 — Sprinting and stamina (26 November 2026)

**Objective** — Let the player sprint in walk mode and recover stamina between bursts of movement.

**Representative prompt** — Guide me through adding sprinting and stamina to the existing walking controller. Show me where the new code goes and how to tune the sprint speed.

**AI contribution** — Inspected the SDL input loop and PhysX controller. Supplied C++ examples for exposing the grounded state, normalising diagonal input, choosing the movement speed and updating stamina using the same capped timestep as physics. Explained where to paste the walking update. I integrated the examples and set the sprint speed to 10 game units per second, with walking at 4.

**Refinement and verification** — AI inspected the integrated source. Holding Left Shift with forward input enables sprinting while grounded. The 100-point meter drains at 20 points per second, giving about five seconds of continuous sprinting. Grounded recovery runs at 15 points per second after a 0.75-second pause. After depletion, sprinting becomes available again at 25 points. The later Debug x64 builds included this code.

**References** — [main.cpp](<PlymBattle/Battle For Plymouth/Battle_For_Plymouth/main.cpp>), [PlayerPhysics.h](<PlymBattle/Battle For Plymouth/Battle_For_Plymouth/PlayerPhysics.h>).

### AI-18 — Green stamina HUD (26 November 2026)

**Objective** — Display stamina in the supplied gold frame, with a green fill that shrinks as the player spends stamina.

**Representative prompt** — Use the stamina frame I added to the game's UI assets. Walk me through loading it and drawing a green fill tied to the stamina value.

**AI contribution** — Inspected the PNG and sampled its alpha channel to find the transparent opening. Supplied step-by-step examples for reusing the Windows Imaging Component upload path and drawing a screen-space quad with the existing GLSL program. I added the UI assets and integrated the PNG loader, shader changes and OpenGL draw call. The bar appears in the bottom-left in walk mode, with the green area sized by `stamina / maxStamina`.

**Refinement and verification** — AI checked the pasted code and identified a stray `#` in the fragment shader. When I reported a PDB write error, AI checked available disk space and exclusive write access, then reran Debug x64 successfully. The build produced a fresh executable and PDB and reported linker warnings LNK4099 and LNK4098. A visual HUD playtest remains unverified in this record.

**References** — [Stamina frame](assets/ui/stamina.png), [MapTextures.h](<PlymBattle/Battle For Plymouth/Battle_For_Plymouth/MapTextures.h>), [vertex shader](assets/shaders/basic.vert), [fragment shader](assets/shaders/basic.frag).

### AI-19 — Jump stamina cost and input buffering (26 November 2026)

**Objective** — Spend a small amount of stamina at takeoff and make follow-up jumps register when Space is tapped just before landing.

**Representative prompt** — Make jumping cost a little stamina. I sometimes miss a follow-up jump while moving, and this happened before stamina was added. Help me trace the input timing.

**AI contribution** — Suggested charging five points when the grounded controller accepts a jump. After I reported the earlier chaining issue, AI traced the one-frame Space press and the ground contact check that could discard a press on the frame the player lands. AI provided a 150 ms input buffer that consumes the queued press at takeoff and charges stamina at the same point. I integrated both changes in the walking branch.

**Refinement and verification** — AI checked the buffer, its consumption and the stamina charge in the current source. The local Debug x64 build log shows a successful link after the changes. An in-game check of consecutive jumps while moving remains pending.

**References** — [main.cpp](<PlymBattle/Battle For Plymouth/Battle_For_Plymouth/main.cpp>), [PlayerPhysics.h](<PlymBattle/Battle For Plymouth/Battle_For_Plymouth/PlayerPhysics.h>).

### AI-20 — Suno menu, exploration and battle music (26 November 2026)

**My contribution** — I supplied the Suno tracks and later assigned the two Stone-Hall Resonance versions to the menu and exploration and The Charge at Dawn to battle music.

**Representative prompt** — Generate two atmospheric medieval tracks for a first-person game set in Plymouth, one for the title screen and one for exploring, plus a more energetic track for a battle at dawn.

**AI contribution** — Suno generated the three tracks. The representative prompt is reconstructed from the track titles and their intended use.

| File | Suno creation time (GMT) | Local file creation time (GMT) | Game use |
| --- | --- | --- | --- |
| `Stone-Hall Resonance 1.mp3` | 26 November 2026, 20:07 | 26 November 2026, 20:23:46 | Title screen and initial loading |
| `Stone-Hall Resonance 2.mp3` | 26 November 2026, 20:07 | 26 November 2026, 20:24:09 | Exploration |
| `The Charge at Dawn.mp3` | 26 November 2026, 20:24 | 26 November 2026, 20:25:37 | Battle state |

**Verification** — Both embedded MP3 comment fields identify Suno as the generator and agree on the creation date for each track. The Suno times are shown to the minute. Git first recorded these files in commit `de33c27` on 3 December 2026. [Music files](assets/audio/music/)

### AI-21 — Procedural grass and distance-based detail (28 November 2026)

**Objective** — Give the ground more depth and variation with procedural grass that uses less geometry as the camera moves away.

**Representative prompt** — Can we add procedural grass with level of detail to make the world feel more realistic? Start by implementing it around Brookfield Farm.

**AI contribution** — I requested procedural grass and approved the Brookfield pilot. AI directly added a grass renderer that generates repeatable tufts in 16 m chunks and samples their root heights from the existing PhysX terrain. AI prepared a grayscale density mask using the painted terrain and building footprints to keep the tested track and farmyard clear. The renderer streams instance position, rotation, scale and colour to two shared meshes. The seven-blade tufts transition to three-blade tufts between roughly 12 and 18 m, then thin out by 40 m. AI added wind motion and blade shading in GLSL and documented how to edit the mask.

**Refinement and verification** — AI reviewed initial renders and increased the sampling density while varying tuft height. Debug x64 built successfully. An automated OpenGL check with the current world and terrain generated 70,890 grass triangles at the walking camera, 5,553 at 20 m above the same ground, and zero at 55 m. Returning to the walking camera reproduced the initial count. AI inspected the ground-level and low-flight renders and verified that the painted track stayed clear in the tested view. OpenGL reported no errors. An interactive playtest is pending.

**References** — [GrassRenderer.h](<PlymBattle/Battle For Plymouth/Battle_For_Plymouth/GrassRenderer.h>), [grass density mask](assets/terrain/Grass_Density.png), [vertex shader](assets/shaders/basic.vert), [fragment shader](assets/shaders/basic.frag).

### AI-22 — Map-wide procedural grass (28 November 2026)

**Objective** — Expand the Brookfield grass pilot to suitable ground across the whole map.

**Representative prompt** — The Brookfield grass works in-game. Can we expand it to the entire map?

**AI contribution** — I confirmed the pilot worked in-game and requested the expansion. AI directly added a Blender background script and regenerated the density mask. The script starts from the painted grass, varies coverage with repeatable noise, and thins it around the shoreline and steep ground. It clears 1,200 placed template footprints and rasterizes 340 scenery meshes, including stream surfaces and dry-stone walls. The runtime loads the resulting mask with the existing chunk and level of detail system.

**Refinement and verification** — AI inspected the map-wide density preview and checked the expanded mask with the game renderer. The automated OpenGL check generated grass at Brookfield, North Ridge, Eastmeadow, St Andrew's and the Hoe. It generated zero grass triangles at the tested Sutton Quay, open-water and high-flight cameras. Revisiting the Brookfield camera reproduced its triangle count. AI reviewed renders of the coastal turf, the market approach and the grass-free quay. An interactive playtest of the expanded coverage is pending.

**References** — [Grass mask generator](Plymouth_Editor/scripts/build_grass_mask.py), [grass density mask](assets/terrain/Grass_Density.png), [editor instructions](README.md).

### AI-23 — Denser grass and varied blade curvature (28 November 2026)

**Objective** — Fill gaps between procedural tufts and give each tuft a mix of upright and outward-curving blades.

**Representative prompt** — How can we make the grass denser and more realistic? Apply the density and blade-shape changes.

**AI contribution** — AI explained which settings to change, then directly edited the renderer at my request. The 16 m chunks now sample a 64 × 64 grid, up from 48 × 48, so full-density terrain can place up to 16 tufts per square metre. The density mask still controls local placement. Each tuft now uses three bend values across its blades, and the blade tip and intermediate vertices use the same curvature.

**Refinement and verification** — Debug x64 built successfully. The same walking camera at the Hoe generated 321,088 grass triangles, up from 180,701. AI compared the two renders and checked that the Brookfield track remained clear. The OpenGL check again generated zero grass triangles at the tested Sutton Quay, open-water and high-flight cameras. Gameplay frame rate remains unmeasured.

**References** — [GrassRenderer.h](<PlymBattle/Battle For Plymouth/Battle_For_Plymouth/GrassRenderer.h>).

### AI-24 — Sun shadows and interior ambient light (28 November 2026)

**Objective** — Add directional sunlight and shadows throughout the playable map and keep roofed rooms readable.

**Representative prompt** — Apply the proposed shadow mapping to the whole map. What happens to building interiors?

**AI contribution** — AI directly added a 2048 × 2048 directional shadow map with coverage that follows the player and widens during flight. The OpenGL depth pass reuses the game meshes and door transforms. It culls casters against the light volume and draws only the relevant index ranges of the terrain. The renderer reuses the depth texture while the light projection and door poses stay fixed. AI separated warm direct sun from cool ambient light in GLSL. Terrain, buildings and grass receive shadows, while roofs and walls block direct sun from entering covered rooms.

**Refinement and verification** — AI corrected striping in an early render by comparing the sampled depth against the receiver's plane at each filter tap. Debug x64 built successfully. OpenGL checks rendered Brookfield, St Andrew's, the Hoe, and a flight view above town using the current export. In the farmhouse test the room floor darkened with shadows enabled, and opening the door illuminated a patch of floor near the threshold. An unchanged camera reused the depth texture without submitting more shadow geometry. The automated checks reported no OpenGL errors.

**References** — [ShadowMap.h](<PlymBattle/Battle For Plymouth/Battle_For_Plymouth/ShadowMap.h>), [MapPreview.h](<PlymBattle/Battle For Plymouth/Battle_For_Plymouth/MapPreview.h>), [fragment shader](assets/shaders/basic.frag).

### AI-25 — Procedural sky, visible sun and drifting clouds (28 November 2026)

**Objective** — Give Plymouth a daylight sky with a sun that lines up with the directional shadows and clouds that move over time.

**Representative prompt** — Can we add a visible sun and some clouds? Go ahead with the shader-based sky.

**AI contribution** — AI directly added a fullscreen sky pass at the far depth after rendering the world. The vertex shader reverses the map camera's yaw and pitch to produce a world-space ray for the background. The fragment shader uses the existing sunlight direction for the solar disc and halo, and layers procedural noise to paint clouds that drift with the game clock.

**Refinement and verification** — Debug x64 built successfully. AI inspected OpenGL renders over the town and the Hoe. The sun was centred when the test camera aimed along the shared light direction. Translating that camera produced identical sky pixels at the same time. A second frame at the same town camera showed clouds moving across the sky, and the sky pass preserved every pixel already covered by world geometry in the depth check.

**References** — [Render loop](<PlymBattle/Battle For Plymouth/Battle_For_Plymouth/main.cpp>), [vertex shader](assets/shaders/basic.vert), [fragment shader](assets/shaders/basic.frag).

### AI-26 — Cloud shadows across Plymouth (28 November 2026)

**Objective** — Let the visible clouds cast moving shadows across the map while keeping existing building shadows and ambient light.

**Representative prompt** — Make these clouds cast shadows across the whole map.

**AI contribution** — AI directly added a GPU-generated periodic cloud texture and placed it on a plane 1,500 m above the map. The sky intersects that plane along the view ray, and surface lighting intersects it along the sunlight direction. Both sample the same cloud texture and wind offset. Dense coverage reduces direct sunlight to 55%, and the cloud texture is generated once at startup.

**Refinement and verification** — Debug x64 built successfully. Automated OpenGL renders at two cloud times showed surface lighting changing in Eastmeadow, around St Andrew's, at North Ridge and on the Hoe. The sampled farmhouse floor under the roof was identical at both times. The renderer reported no OpenGL errors.

**References** — [CloudField.h](<PlymBattle/Battle For Plymouth/Battle_For_Plymouth/CloudField.h>), [fragment shader](assets/shaders/basic.frag).

### AI-27 — Denser grass and four mesh profiles (28 November 2026)

**Objective** — Fill grassy areas more densely and give the grass a varied silhouette at walking height.

**Representative prompt** — The grass still looks too uniform. Create more varied models and increase the density.

**AI contribution** — AI directly replaced the single tuft profile with four procedural mesh profiles for short turf, meadow blades, swept clumps and seed heads. Each profile has a detailed and a simplified model. Taller profiles are selected more often near the edges of grassy areas. A 96 × 96 candidate grid per 16 m chunk raises the maximum from 16 to 36 placements per square metre. AI used sampled terrain slopes to settle spread-out roots and adjusted GLSL wind motion and colour for fine blades and seed heads. The renderer now culls tufts outside the camera frustum and thins the simpler meshes with distance.

**Refinement and verification** — Debug x64 built successfully. AI compared matching OpenGL renders at the Hoe, Eastmeadow and the Brookfield track. The Hoe view showed a denser mix of blade shapes and submitted 222,238 grass triangles, compared with 321,088 before view culling and the revised meshes. The tested Sutton Quay and high-flight cameras generated zero grass triangles. Gameplay frame timing remains unmeasured.

**References** — [GrassRenderer.h](<PlymBattle/Battle For Plymouth/Battle_For_Plymouth/GrassRenderer.h>), [vertex shader](assets/shaders/basic.vert).

### AI-28 — Fuller grass in town greens (28 November 2026)

**Objective** — Increase the grass in the planted areas between town buildings and keep streets and hard surfaces clear.

**Representative prompt** — Add more grass to the grassy bits in towns.

**AI contribution** — I clarified that I wanted fuller town grass. AI inspected the painted town ground and found that the original colour threshold gave its muted greens lower density. AI added a settlement weight based on clusters of houses and churches. The mask generator applies a stronger grass response and fills more of the gaps in those regions, while the existing colour cutoff and footprint exclusions clear roads, yards and buildings.

**Refinement and verification** — In the sampled town region, average mask density rose from 31.06 to 73.43 on the 0–255 scale. The tested roads, yard and quay texels were zero before and after, and the sampled rural regions had identical pixels. Matching OpenGL renders showed visibly fuller grass around St Andrew's, in town gardens and in lower town. The tested Sutton Quay view still drew zero grass triangles.

**References** — [Grass mask generator](Plymouth_Editor/scripts/build_grass_mask.py), [density mask](assets/terrain/Grass_Density.png).

### AI-29 — High-resolution ground tiles and close-up materials (28 November 2026)

**Objective** — Make the ground sharper at walking distance across Plymouth.

**Representative prompt** — Can we make the map look better by splitting the ground texture into high-resolution chunks? Apply the tiles and close-up materials across the map.

**My contribution** — I came up with the idea of splitting the ground texture into high-resolution chunks and asked for it to be implemented across the whole map.

**AI contribution** — AI directly implemented a four-slot OpenGL texture array cache that bakes 2048 × 2048 texels over each 256 m tile, with extra border texels for filtering. The shader combines the authored terrain paint with new world-space weathering and colour variation. AI also generated repeating turf, packed earth, gravel, and uneven cobble materials with surface relief. The renderer blends those materials by ground colour and location, and the existing scene lighting shades the surface normals.

**Refinement and verification** — Debug x64 built successfully. AI compared OpenGL renders at a street near St Andrew's, the harbour approach, Brookfield, Eastmeadow, and the Hoe. A readback compared both directions of the shared tile borders across 86,400 RGB channel pairs and measured an average difference below 0.001 on the 0–255 scale. Four tile bakes took about 4.4 ms in an isolated GPU timing check. The renderer reported no OpenGL errors.

**References** — [GroundDetail.h](<PlymBattle/Battle For Plymouth/Battle_For_Plymouth/GroundDetail.h>), [ground material shader](assets/shaders/basic.frag), [editor notes](README.md).

### AI-30 — Placeholder logo and startup progress (28 November 2026)

**Objective** — Show a branded loading screen as Plymouth starts and display progress while the map is prepared.

**Representative prompt** — Generate a placeholder Battle for Plymouth logo and make the loading bar.

**AI contribution** — AI generated the transparent placeholder logo with built-in ImageGen and added the loading screen directly in SDL3 and OpenGL. The screen displays the active stage and advances within the asset upload stage as meshes are processed. Assimp imports the map on a worker, and PhysX prepares collision in parallel with the OpenGL uploads. The main thread draws the screen and handles window events.

**ImageGen prompt** — A transparent, wide game-loading logo reading “BATTLE FOR PLYMOUTH” exactly, with cream-gold medieval lettering and a small coastal keep crest above it. Centered silhouette, strong small-size legibility, generous margins, no extra text.

**Refinement and verification** — Debug x64 built successfully. An instrumented SDL3 run using the current export captured the first loading frame at about 0.4 seconds, showed the bar advancing during uploads, and reached the first world frame after loading completed. A second run sent a quit event during upload. The loading screen closed, and the program joined the background work before exiting. OpenGL 4.1 reported no errors during the checked frames.

**References** — [LoadingScreen.h](<PlymBattle/Battle For Plymouth/Battle_For_Plymouth/LoadingScreen.h>), [startup code](<PlymBattle/Battle For Plymouth/Battle_For_Plymouth/main.cpp>), [placeholder logo](assets/ui/battle_for_plymouth_loading_logo.png).

### AI-31 — Shared assets and build bundling (28 November 2026)

**Objective** — Make runtime assets easy to find and automatically bundle them with the executable.

**Representative prompt** — Reorganise the repo around a dedicated assets folder and copy it with each game build.

**AI contribution** — I requested the shared assets folder and automatic bundling. AI moved the runtime UI, sword preview, shaders, grass mask and map export to the repository's `assets` folder. AI changed the game to resolve assets relative to its executable and added an MSBuild target to copy changed assets into the build folder. AI updated Blender's export workflow to publish a completed world snapshot into `assets/world` and write its diagnostics to the editor export folder.

**Refinement and verification** — Debug x64 built into `build/x64/Debug`. AI compared all 34 bundled assets with their source files and verified that an asset-only change refreshed the bundle. The Blender editor registered against the saved layout, and the grass mask reproduced its previous hash using the new terrain path. A full Blender export to a test destination published the map and ambience, preserved an existing extra file, and routed diagnostics to the editor output folder. A relocated build reached its first playable frame from a different working directory using both the migrated map and the fresh export. A size-check ZIP with one copy of the assets plus the game and project source came to 124.6 MB.

**References** — [Build instructions](README.md), [Visual Studio project](<PlymBattle/Battle For Plymouth/Battle_For_Plymouth/Battle_For_Plymouth.vcxproj>), [map exporter](Plymouth_Editor/scripts/assemble_map.py).

### AI-32 — Standing peasants in the world (28 November 2026)

**Objective** — Populate Plymouth's settlements with the peasant models I supplied.

**Representative prompt** — Check whether my FBX characters are usable, then add the peasants to the game.

**AI contribution** — I added the CraftPix character pack and chose the peasants for the first pass. AI inspected the two FBX sets, baked relaxed standing poses from the six peasant rigs in Blender, and exported GLBs with the supplied texture atlas embedded. AI reused the map renderer for the peasant meshes and their shadows, authored placements around six locations, and used PhysX to find clear ground. The build bundles the baked models. The townsfolk are stationary scenery in this pass.

**Refinement and verification** — AI checked that all six GLBs had UVs, an embedded PNG and feet aligned to their origin. Debug x64 built successfully and placed all 15 peasants. AI captured an in-game frame at St Andrew's to inspect the textures and grounding. The OpenGL error check returned zero.

**References** — [Peasant placements](<PlymBattle/Battle For Plymouth/Battle_For_Plymouth/Peasants.h>), [Blender export script](Plymouth_Editor/scripts/export_peasants.py), [CraftPix medieval people pack](https://craftpix.net/freebies/free-medieval-3d-people-low-poly-models/).

### AI-33 — Layered planting at Brookfield (30 November 2026)

**Objective** — Test whether shrubs and clumped planting make the landscape feel fuller at walking height.

**Representative prompt** — I noticed that bushes fill the gaps between grass and trees in Kingdom Come: Deliverance II. Can we make bush assets, thicker grass and denser groups of trees for Plymouth?

**My contribution** — I identified the gaps between the existing layers of planting, suggested filling them with bushes and asked for fuller grass and tree cover.

**AI contribution** — AI created original, editable hawthorn, bramble and gorse templates and a thicker verge tussock with vertex colours. AI registered the models in the map catalogue and made an optional Brookfield Blender collection with 13 bushes, 25 tussocks and five placements of existing hazel and hawthorn trees. The placements use the terrain height and preserve the approach to the gate.

**Refinement and verification** — AI reviewed the first bush render and revised the branch and leaf distribution to fill out the lower silhouettes. A glTF test kept vertex colours on all four new meshes. An OpenGL test rendered the pilot over the current world and showed a clear track with no OpenGL errors. The map exporter's assembly check picked up all 43 pilot placements on a copy of the layout. It is ready to append in the editor.

**References** — [Pilot collection](Plymouth_Editor/Brookfield_Foliage_Pilot.blend), [shrubs](Plymouth_Editor/Templates/Shrubs/), [grass template](Plymouth_Editor/Templates/Grass/Detail_Verge_Tussock.blend), [editor instructions](README.md).

### AI-34 — Peasant idle animation (30 November 2026)

**Objective** — Give the standing townsfolk visible movement through a looping skeletal animation.

**Representative prompt** — Can you animate the NPCs?

**AI contribution** — I requested animated NPCs after choosing and supplying the character pack. AI authored an eight-second standing idle for the original peasant rigs with breathing, upper-body sway and head turns. AI changed the Blender export to preserve bones, weights and keyframes, added Assimp clip playback and GLSL skinning, and used different offsets for the 15 placements. The moving shadows composite with a cached scenery depth map. The NPCs remain at their existing locations.

**Refinement and verification** — The first export started its keys one frame late, which delayed the loop. AI set the start to frame zero and verified planted feet and matching loop endpoints on all six rigs. Debug x64 built and loaded all 15 animated NPCs. A fixed-camera OpenGL capture near St Andrew's verified that both the colour image and shadow depth changed during the clip and matched their starting samples at the end. No OpenGL errors were reported.

**References** — [Idle export](Plymouth_Editor/scripts/export_peasants.py), [skeletal animation](<PlymBattle/Battle For Plymouth/Battle_For_Plymouth/SkeletalAnimation.h>), [vertex shader](assets/shaders/basic.vert), [shadow pass](<PlymBattle/Battle For Plymouth/Battle_For_Plymouth/ShadowMap.h>).

### AI-35 — Closing gaps in woodland planting (30 November 2026)

**Objective** — Cover exposed sky and bare ground within planted areas, while retaining open routes and the harbour.

**Representative prompt** — The trees and shrubs still feel too sparse. Make the planting look continuous from walking height, with very little sky or bare ground showing through.

**My contribution** — I tested the foliage pilot and identified that the visible gaps still broke the impression of dense vegetation.

**AI contribution** — AI used the tree placement clouds and grass exclusions to build a separate map-wide cover layer with fuller crowns, young hazels, dense shrubs and broad ground leaves. AI thickened the two sides of the Brookfield approach, added a woodland profile to the procedural grass, and added GLSL leaf shading and cullable instanced draw batches. AI corrected the map exporter so future exports retain the original vertex colours of the shrub templates.

**Refinement and verification** — AI inspected the first in-game pass and revised the models and lighting to break up the dark, flat surfaces. The generator exported 61,396 placements sharing nine meshes. AI generated the cover from the current saved layout and the terrain already packaged with Debug x64. The game loaded the new cover alongside the existing map and all 15 animated peasants. Matched OpenGL captures at Brookfield showed about 40% fewer pixels classified as blue sky in the hedge-side view. The centre of the track and the tested Sutton Quay frame matched the baseline pixel for pixel. An isolated Blender test verified that the exporter copied all seven authored hawthorn colours to the exported face corners.

**References** — [Woodland cover generator](Plymouth_Editor/scripts/build_woodland_cover.py), [vertex shader](assets/shaders/basic.vert), [fragment shader](assets/shaders/basic.frag), [regeneration instructions](README.md).

### AI-36 — Reworking the woodland silhouettes (30 November 2026)

**Representative prompt** — The foliage still looks bad in the game.

**My contribution** — I reviewed the denser planting in-game and asked for another visual pass. I wanted hedges and woodland to feel thick when seen from walking height.

**AI contribution** — AI reviewed the Brookfield capture and identified rounded, solid shrub outlines and a repeating surface pattern. AI generated a transparent hazel branch image and rebuilt the woodland meshes from curved, overlapping branch surfaces. The GLSL colour and shadow passes use the same alpha threshold to retain the gaps between individual leaves. AI also varied the arch, lean and colour of the branches after reviewing the first textured pass.

**Automated checks** — AI rebuilt Debug x64, verified the bundled shaders and woodland assets matched the source files, and captured four views in OpenGL. The renderer loaded 61,391 plant placements. Both Brookfield views, Northwood and Sutton Quay rendered without OpenGL errors.

**References** — [Branch image](Plymouth_Editor/Templates/Shrubs/Hazel_Branch.png), [plant geometry](Plymouth_Editor/scripts/build_woodland_cover.py), [leaf and shadow shading](assets/shaders/basic.frag).

### AI-37 — Map-wide foliage coverage (30 November 2026)

**My contribution** — I approved the textured branch appearance and asked for it across the entire map.

**Representative prompt** — The textured foliage looks better. Can you apply it across the entire map?

**AI contribution and checks** — AI extended the generator to the 35 trees missed by the grove rules and all 395 placed shrubs, including low berry scrub. Debug x64 built successfully. AI verified the bundled GLB matched the export and contained 61,821 plant placements.

### AI-38 — Textured tree species and size variation (30 November 2026)

**My contribution** — I asked for better tree meshes and textures, with visibly thicker trunks, taller trees and more variety across the map.

**Representative prompt** — Improve the tree meshes and textures. Add thicker trunks, taller trees and more variation between placements.

**AI contribution** — AI edited all 22 Blender tree templates. It kept the original branch structures and bark UVs, widened the trunk bases, and built textured leaf clusters from the original crown shapes. ImageGen supplied fissured bark, pale birch bark and oak, willow and yew sprays. Other broadleaves reuse the earlier hazel image. AI added repeatable placement sizes, resized the inner crowns and trunk colliders, and updated the renderer so leaf cutouts also shape the shadows.

**Automated checks** — AI cleaned duplicate faces from the templates, re-exported the world and rebuilt Debug x64. All 8,067 previous tree positions matched their new meshes and trunk colliders. The tallest exported tree measured 21.4 m. All 44 bark and leaf mesh sections had valid UVs and neither zero-area triangles nor duplicate index triples. Four OpenGL captures showed the final oak, birch and willow materials with no reported OpenGL errors.

**References** — [Editable tree meshes and textures](Plymouth_Editor/Templates/Trees), [placement sizing](Plymouth_Editor/scripts/editor_common.py), [leaf shader](assets/shaders/basic.frag).

### AI-39 — Skylight under roofs and canopies (30 November 2026)

**My contribution** — I asked how to make the lighting more realistic and whether the first pass would fit within the remaining session budget.

**Representative prompt** — How can we make the lighting more realistic? Can you do a first pass with the time left in this session?

**AI contribution and checks** — AI added a cached overhead depth pass that reduces skylight beneath roofs and trees while keeping a small ambient bounce term. AI rebuilt Debug x64 and compared paired OpenGL captures inside the Brookfield farmhouse, beneath a mature oak and at Sutton Quay. All six captures reported zero OpenGL errors.

### AI-40 — Improving frame rate in the populated world (1 December 2026)

**My contribution** — I reported low frame rate while playing and requested optimisation.

**Representative prompt** — I’m getting low frame rates in the populated world. Can you find the bottlenecks and optimise them?

**AI contribution** — AI profiled the render passes, grouped fixed map objects into spatial cells, and used frustum and OpenGL occlusion tests to skip hidden scenery. Visible distant placements that share a mesh now draw together with instancing. Doors use their live bounds. The grass renderer checks the terrain height range of each patch before generating its tufts, and terrain sampling reuses the static PhysX heightfield geometry.

**Automated checks** — AI rebuilt Debug x64 and compared four moving camera paths at 960 × 540 with VSync off. Each path used 20 frames with the first four excluded from the median. Median render times fell from 62.8 to 8.3 ms at Brookfield, 67.2 to 12.4 ms at Northwood, 56.4 to 12.2 ms at the quay and 60.2 to 22.1 ms in flight. Three walking captures matched the originals pixel for pixel. In flight, about 0.004% of pixels differed by more than four colour levels. All four captures reported zero OpenGL errors. The first frame after jumping the test camera into Northwood still took 114 ms, mostly to generate grass.

### AI-41 — Removing the old blocky shrubs (1 December 2026)

**My contribution** — I asked to remove the old low-poly shrubs across the map.

**Representative prompt** — Remove the old blocky low-poly shrubs across the map.

**AI contribution** — AI traced the solid green clumps to the low berry scrub template. AI marked it in the catalogue so the map exporter skips its geometry and the woodland generator still uses its Blender placement points for textured shrubs.

**Automated checks** — AI matched all 382 berry scrub locations to textured shrubs in the woodland asset. The map assembly report recorded zero base mesh parts at those locations.

AI rebuilt Debug x64 and confirmed the bundled world contained zero old berry scrub meshes. Two OpenGL captures showed the textured foliage and reported zero OpenGL errors. The export used the current saved Blender layout, which also differed from the previous bundle in other mesh placements and collision data.

### AI-42 — Separating the core game class implementations (1 December 2026)

**My contribution** — I asked whether this was a good point to split the code into separate class files and asked AI to make the change.

**Representative prompt** — Is this a good time to split the codebase into separate class files? Go ahead if it makes sense.

**AI contribution** — AI moved the map renderer, player physics and grass renderer implementations into matching `.cpp` files and registered them in Visual Studio. Their headers retain the class declarations, and `main.cpp` still coordinates the game loop.

**Automated checks** — Debug x64 built successfully. Two OpenGL captures from the same map and camera positions matched byte for byte before and after the source split, with zero OpenGL errors.

### AI-43 — Wall torches and church candlelight (1 December 2026)

**My contribution** — I asked for a wall-mounted torch model and flickering orange firelight in buildings, including light from the existing church candles.

**Representative prompt** — Add a wall-mounted torch model and orange firelight inside buildings. Make the church candles emit warm light too, with flicker if possible.

**AI contribution** — AI made a shared iron sconce, charred oak torch and flame mesh. The Blender exporter finds usable walls inside building templates and exports the torch placements. It matches the church flames to the existing candle geometry and groups their light sources by chandelier. The OpenGL renderer animates the flames and sends a bounded set of nearby lights to the GLSL shader.

**Automated checks** — The bundled export contains 3,088 wall torches across 898 houses, the church and 46 trade buildings, plus 96 candle flames grouped into 12 lights. Debug x64 built successfully. Six OpenGL captures in the Brookfield farmhouse and St Andrews Minster verified warm lighting and changes across flicker phases with zero OpenGL errors.

### AI-44 — Smoother camera bob and reliable sprint recovery (1 December 2026)

**My contribution** — I reported glitchy walk and run bobbing and unreliable stamina regeneration and sprint debouncing.

**Representative prompt** — Smooth the walking and sprinting camera bob and fix unreliable stamina regeneration and sprint input.

**AI contribution** — AI made camera bob follow actual grounded movement and blend its amplitude and cadence between walking, sprinting and stopping. Sprint drain now depends on actual movement. Stamina recovers after a 0.75-second delay, and an exhausted sprint requires a Shift release and at least 25% stamina before it can resume. AI also kept the PhysX ground check active when short frames produce gravity movement below the controller's minimum travel distance.

**Automated checks** — Debug x64 built successfully. A harness loaded the bundled terrain and colliders and verified stable ground contact and three consecutive moving jumps at each of 60, 144, 240 and 360 Hz. It also checked that the bob settles to zero and verified the stamina delay, jump cost, recovery cap and Shift release requirement.

### AI-45 — Title, pause, options and compass (3 December 2026)

**My contribution** — I asked for a compass, start screen, pause menu, options screen and an optional FPS counter. I supplied the button art used by the menus.

**Representative prompt** — Add a start screen, pause menu, options screen and compass. Include an optional FPS counter and use the button art I supplied.

**AI contribution** — AI reused the loading logo and supplied buttons, shared the OpenGL drawing code between loading and menus, and added mouse and keyboard navigation. Play starts map loading. Escape pauses movement, doors, stamina and world animation and releases the pointer. The title screen can resume the current session. Options save mouse sensitivity, VSync and FPS visibility. The compass reads the player's yaw and displays cardinal and intercardinal marks.

**Automated checks** — Debug x64 built in Visual Studio 2026 Community. A hidden OpenGL run exercised the title, options, play, pause, resume and return-to-title paths with mouse and keyboard events. It verified the world clock freezes while paused and captured all four UI views with zero OpenGL errors. A fresh process reloaded the saved sensitivity and verified the VSync setting changed the OpenGL swap interval.

### AI-46 — Technology splash and understated loading screen (3 December 2026)

**My contribution** — I asked for an OpenGL, PhysX, SDL and C++ splash before the menu, followed by a black world-loading screen with a corner ring and funny tips.

**Representative prompt** — Show the OpenGL, PhysX, SDL and C++ logos before the menu. Use a black world-loading screen with a circular progress ring in the corner and funny tips.

**AI contribution** — AI bundled the four sourced logo PNGs, added a skippable 2.4-second splash and reused the UI shader for a circular progress indicator with an animated highlight. The world loader shows six rotating tips about controls and exploration.

**Automated checks** — Debug x64 built successfully. The OpenGL smoke test verified the splash plays through and can be skipped, all four logos render, the loading backdrop is black, and the ring and tip change during the load. It then reached gameplay and returned to the title menu.

### AI-47 — Suno church cue and ambient drone (3 December 2026)

**My contribution** — I supplied Aah and Stone-Hall Drone and chose Aah to play when entering St Andrew’s Minster.

**Representative prompt** — Generate a resonant vocal cue for entering a medieval church and a separate sustained ambient drone for a stone hall.

**AI contribution** — Suno generated both tracks. The representative prompt is reconstructed from the titles and the church cue’s intended use.

| File | Suno creation time (GMT) | Local file creation time (GMT) | Game use |
| --- | --- | --- | --- |
| `Aah.mp3` | 3 December 2026, 15:39 | 3 December 2026, 15:40:20 | Church entry cue |
| `Stone-Hall Drone.mp3` | 3 December 2026, 15:41 | 3 December 2026, 15:42:39 | Bundled ambient track with no playback assignment |

**Verification** — Both embedded MP3 comment fields identify Suno as the generator and agree on the creation date. The drone’s main comment records creation at 15:41:44 and its additional comment records 15:42:03. The table uses the main comment and shows the Suno times to the minute. Git first recorded these files in commit `de33c27` on 3 December 2026. [Music files](assets/audio/music/)

### AI-48 — Menu, exploration and church music (3 December 2026)

**My contribution** — I supplied the MP3s and assigned Stone-Hall Resonance to the menu and exploration, Aah to church entry, and The Charge at Dawn to battles.

The tracks’ Suno generation is documented in AI-20 and AI-47.

**Representative prompt** — Use Stone-Hall Resonance for the menu and exploration. Play Aah only on church entry, and use The Charge at Dawn for battle music.

**AI contribution** — AI used Windows Media Foundation to decode the existing MP3s and SDL to stream them. The first Stone-Hall track plays in the menu, and the second plays during exploration. The church cue plays once per visit, using the placed Minster floor as the reference for its interior. AI connected The Charge at Dawn to the battle flag on the audio controller for the future combat code.

**Automated checks** — Debug x64 built successfully and copied the MP3s byte for byte. A smoke test loaded the exported Minster, checked the interior and all four approaches, and queued decoded PCM for each assigned track. It exercised entry, exit, re-entry, return to title, resuming inside the church and the battle hook.

### AI-49 — Music crossfades (3 December 2026)

**My contribution** — I asked for the music to fade between scenes and tracks.

**Representative prompt** — Make the music fade smoothly between scenes and tracks.

**AI contribution** — AI added overlapping SDL streams and an equal-power fade. The incoming track queues PCM before the outgoing track fades, and reversing a transition continues from the current mix. Scene transitions take 1.1 seconds. Aah fades back to exploration over 0.4 seconds on exit or at the end of the cue.

**Automated checks** — Debug x64 built successfully. An SDL smoke test measured overlapping gains with consistent total power through menu, exploration, church and battle transitions. It verified a rapid exit and re-entry reuses the active cue and that reaching Aah's natural end restores exploration without replaying the cue.

### AI-50 — Crossfading loading artwork (3 December 2026)

**My contribution** — I supplied three illustrations and asked for them to fade in and out while the map loads.

**Representative prompt** — Use the three images I added to the loading screens folder and crossfade them while the game loads.

**AI contribution** — AI put the three PNGs together in `assets/loading` and added full-window artwork with numbered ordering, aspect-preserving cropping and crossfades. A bottom gradient keeps the tips and progress ring readable.

**Automated checks** — Debug x64 built successfully and copied all three PNGs byte for byte. An OpenGL test rendered all three slides, measured a blended frame, confirmed that the slideshow loops, and verified that Escape cancels loading.

### AI-51 — Late-afternoon lighting and distance haze (3 December 2026)

**My contribution** — I chose the middle loading illustration as the visual reference and asked to start with its lighting and haze.

**Representative prompt** — Use the middle loading illustration as a visual reference. Start with the lighting and haze.

**AI contribution** — AI lowered the existing southwest sun, warmed direct light and kept the sky fill cooler. The visible sun, cloud lighting and shadow map share the sun direction. AI added altitude-sensitive distance haze to the outdoor shading paths using a colour derived from the same horizon as the sky.

**Automated checks** — Debug x64 built successfully. Matched OpenGL captures at the town overlook, west approach and inside St Andrews Minster reported zero OpenGL errors. The Minster capture retained its candlelit interior. Median warm-frame render times in that order were 34.25, 12.87 and 7.14 ms before the change and 35.81, 13.12 and 7.18 ms afterwards.

### AI-52 — Wider sun shadows and deeper shade (3 December 2026)

**My contribution** — I reviewed the first lighting and haze pass in-game and reported that the scene still looked flat.

**Representative prompt** — The lighting is a bit better, but the scene still looks flat. Give it more depth.

**AI contribution** — AI added a cached wide sun shadow map for the middle distance and blended it with the existing detailed shadow map near the player. Buildings and trees cast farther across the town, and moving doors still update the detailed shadows. AI reduced the ambient fill under cover, tuned the skylight sampling closer to walls and eaves, and eased the haze across the middle distance.

**Automated checks** — Debug x64 built in a separate preview folder because the game was running. Matched OpenGL captures at the town overlook, west approach and inside St Andrews Minster reported zero OpenGL errors. The candles still lit the Minster interior. Median warm-frame render times for the three captures were 35.81, 13.12 and 7.18 ms before the change and 42.59, 10.91 and 6.40 ms in the final run. These measurements cover fixed viewpoints.

### AI-53 — Sunlight transmission through foliage (3 December 2026)

**My contribution** — I asked for subsurface scattering to give the tree leaves a more realistic response to light.

**Representative prompt** — Give tree leaves a subsurface scattering effect so they look more natural with the sun behind them.

**AI contribution** — AI added a transmission approximation to the foliage shader for exported trees and instanced woodland. Backlighting depends on the angle between the camera, the leaf and the sun. The shader uses the leaf texture's colour as a proxy for thin tissue, and uses the existing sun and cloud shadows to control the glow. The change runs in the existing render pass with the existing foliage assets.

**Automated checks** — The normal Debug x64 build succeeded. Six matched views at Northwood and Brookfield rendered before and after the change with zero OpenGL errors. Pixel comparisons in the three backlit Northwood views found brighter green highlights at exposed canopy edges. Fixed-camera frame times varied between runs, with one of the initial woodland views measuring about 1 ms slower and two measuring faster.

### AI-54 — Illustrated map and fast travel (3 December 2026)

**My contribution** — I added the Plymouth map illustration and asked to use it as the in-game map with fast-travel points.

**Representative prompt** — Use the illustrated map I added to the UI assets as the in-game map and add fast-travel points.

**AI contribution** — AI added a map screen with zoom, pan, an approximate player marker and six numbered destinations. AI matched each pin by hand to the illustration and used the exported landmark data to choose nearby outdoor arrival spots. Travel requires confirmation and reuses the player controller's collision checks. A successful arrival resumes exploration in walk mode.

**Automated checks** — Debug x64 built successfully and copied the original map PNG. An SDL/OpenGL and PhysX smoke test rendered the map, checked zoom and pan, exercised mouse and keyboard selection, and confirmed that closing the map returns to the correct screen. The test landed the controller at all six destinations and rejected an obstructed arrival and positions more than the allowed drop above the ground.

### AI-55 — Graded ground under buildings (3 December 2026)

**My contribution** — I asked for buildings to sit flush with levelled ground so ordinary plots would rely less on generated foundations.

**Representative prompt** — Level the terrain under buildings so they sit flush and need fewer generated foundations.

**AI contribution** — AI added grading to the Blender exporter. It uses the base geometry of each building to define the plot, reconciles compatible neighbouring heights and blends the grading into the surrounding terrain. It seats the building and its attached geometry on the result and omits generated foundations and entry stairs where the terrain can provide the approach. Steep or waterfront sites can still retain their structural supports.

The walkthrough found that grading the Sutton Anchor approach interfered with its existing raised entrance. AI kept the harbour taverns on their authored supports and updated inland fast travel to sample the current terrain height. The export used the current saved layout, which omits four construction plots still present in the preceding game bundle.

AI also moved three Minster townsfolk a short distance to nearby positions with clear standing ground after the grading changed their original spots.

**Automated checks** — Blender graded 745 buildings and reduced generated foundations from 938 to 194 and generated stair approaches from 948 to 198. All 360,000 terrain positions in the GLB matched the exported heightfield. All 963 door IDs were preserved. PhysX traversal passed at 18 graded entrances and the retained Sutton Anchor approach, and all six fast-travel destinations passed clearance and landing checks. The woodland cover was regenerated from the same heightfield and Debug x64 built successfully. Three OpenGL captures reported zero errors, and the final build loaded all 15 townsfolk.


### AI-56 — Animated ocean and flowing streams (3 December 2026)

**My contribution** — I asked for separate animated ocean and stream shaders to improve Plymouth's water.

**Representative prompt** — Create separate animated shaders for the ocean and streams so each type of water looks and moves appropriately.

**AI contribution** — AI added procedural ocean swell, moving sun highlights, sky reflections and shallow surf foam. The stream shader animates ripples and flecks along the curves of Westbrook and Eastburn. The Blender exporter writes the distance along each ribbon, and the renderer samples the existing terrain heightfield to colour shallow water. The renderer draws water after opaque scenery to reduce work on hidden parts of the ocean plane.

**Automated checks** — The Blender export retained flow coordinates along Westbrook and Eastburn, and the terrain and both collision files matched the preceding export byte for byte. Debug x64 built successfully. OpenGL captured Sutton Harbour, Westbrook and Eastburn at two times one second apart, with zero errors. Pixel comparisons confirmed animation in all three water views. AI also tested the fallback for older exports without stream flow coordinates.

### AI-57 — Grass shading after the water draw (4 December 2026)

**My contribution** — I spotted the grass turning flat and grey after the water update and supplied an in-game screenshot.

**Representative prompt** — The grass looks flat and untextured since the water update. Use my screenshot to trace what changed.

**AI contribution** — AI traced the regression to the water draw leaving its material mode active between render passes. The map renderer now resets the material mode after water, and grass always uses its dedicated lighting branch.

**Automated checks** — Debug x64 built successfully. Six OpenGL captures showed zero errors and verified that the map left the default material mode active before drawing grass.

### AI-58 — World and gameplay polish (4 December 2026)

**My contribution** — I proposed PNGs for distant forests, an invisible boundary, more trees and graphics controls. I asked for better town grass, field walls and hedges, reliable building approaches, working mills, rocky ravines, richer water and believable horizons. I also reported floating English oaks, uneven building plots and sprinting cutting out downhill.

**Representative prompt** — Use PNGs for distant forests, put more trees in the explorable area, and add an invisible boundary and adjustable draw distance. Fix floating oaks, uneven plots and downhill sprinting. Improve town grass, field walls and hedges, connect houses to paths, align and animate the mills, and add rocky ravines, richer water and believable horizons.

**AI contribution** — AI baked a transparent forest card from the existing oak asset and added distance-based replacement of 3D tree groups. AI added scenery and grass draw-distance settings, a shadow toggle, an inset PhysX walking boundary and bounded downhill ground following. The exporter aligns oak bases, adds grass-mask-guided woodland, plants hawthorn along existing field walls, locates watermills beside the two stream channels and paints building approaches. AI added limestone outcrops and steep-slope shading, a dry-stone-and-moss shader for field banks, animated mill rotors, finer water ripples and distant sea and land in the sky pass.

**Automated checks** — The export added 720 trees, 787 hawthorns and 96 limestone outcrops. The bases of all 619 English oaks, including new placements, were checked against the exported heightfield. The export graded 772 buildings and connected 900 plots to the painted path network. House 044, Infill 113 and Infill 143 remained unresolved after the routing and local collision checks. Both waterwheels and the windmill sails were present in the export. In the same town flyover, the forest PNGs cut the map primitive count from 31.25 million to 29.83 million. A PhysX test kept the controller grounded for 300 downhill sprint frames, checked jumping and verified the boundary. A separate SDL test verified that the three graphics controls apply and persist.

Debug x64 built successfully with the published map. All six fast-travel spots still passed landing checks. The OpenGL captures included the open sea, distant hills and both types of mill and reported zero errors. The final rotor checks used the exported object origins as the pivots.

### AI-59 — Woodland and scrub across the countryside (4 December 2026)

**My contribution** — I asked to fill the open countryside with forests and shrubs and keep the Hoe, farm fields and towns open.

**Representative prompt** — Plant forests and shrubs across the open countryside while keeping the Hoe, farm fields and towns open.

**AI contribution** — AI recovered the field and pen outlines from the original terrain meshes and saved them with the Hoe and Plymouth boundaries. AI changed the exporter to scatter mixed groves and scrub in suitable countryside. It checks the graded terrain, grass mask and current building approaches, and leaves a buffer around fields, settlements, farm enclosures and streams. The new placements use the existing tree and shrub templates, including trunk collision and distant forest PNGs for the trees.

**Automated checks** — The published export placed 2,625 trees and 6,025 shrubs across nine species. Every new placement was checked against 81 protected polygons, nearby buildings, the painted approaches, the exported terrain and the GLB. The collision check found a trunk for every new tree and confirmed the scrub can be walked through. Debug x64 bundled the new world successfully. Ten OpenGL captures across the countryside, town and Hoe reported zero OpenGL errors. The shared-mesh world GLB grew by 2.19 MB.

### AI-60 — Window-scaled HUD and interaction prompt (4 December 2026)

**My contribution** — I asked for UI scaling, a smaller interaction prompt with an E indicator, and sharper full-screen text.

**Representative prompt** — Scale the UI with the window size. Make the interaction prompt smaller and sharper, show the E key, and keep full-screen text crisp.

**AI contribution** — AI made the stamina HUD use the same aspect-preserving scale as the menus and compass. The interaction hint uses a drawn panel with an E keycap. The canvas now rasterises and caches text at the current framebuffer size, and the game requests a high-density framebuffer. Menu art with baked lettering draws at up to its native resolution.

**Automated checks** — Debug x64 built successfully. An SDL/OpenGL resize test checked text texture sizes, the options screen and prompt visibility when near a door. It passed at five framebuffer sizes from 960×540 to 3840×2160, including ultrawide, and after returning to the original size.

### AI-61 — Grounding every tree species (4 December 2026)

**My contribution** — I reported that trees were still floating and pointed out that they were different from the English oaks fixed earlier.

**Representative prompt** — I’m still seeing floating trees of other species. Check their placements across the map too.

**AI contribution** — AI compared the exported tree models with the terrain and found 192 whitebeams with gaps greater than 25 cm, along with five trees of other species. AI replaced the oak-only adjustment with a ray cast onto the final terrain triangles for each trunk. The placement transform feeds both the visible mesh and the trunk collider. The woodland bake also uses terrain elevation for extra coastal crowns and skips crowns where the terrain is submerged.

**Automated checks** — Comparing the refreshed GLB against its terrain triangles verified 10,692 tree placements across all 22 species. Every trunk base sat about 11 cm into the surface and every rendered tree had a matching collider.

### AI-62 — Leafy verges along country lanes (4 December 2026)

**My contribution** — I shared an in-game screenshot of a path lined with dense shrubs and saplings and asked for more lanes in that style.

**Representative prompt** — Line more country paths with the leafy planting shown in my screenshot.

**AI contribution** — AI traced selected lanes from their original path meshes and extended the same foliage used on the Brookfield verge. The bake follows the track widths, staggers taller hazel behind the front row and checks grassy shoulders, field outlines, building plots and painted approaches. It reuses the existing shared leaf meshes and texture.

**Automated checks** — The published foliage export contained 1,375 new plants, including 623 young hazels. The audit checked both verges, track clearance, protected polygons and plant heights. Ten lanes received planting on both sides. Debug x64 bundled the new world and foliage files. Ten OpenGL captures, including walking-height comparisons on three of the lanes, showed no OpenGL errors.

### AI-63 — Street grade and door thresholds near St Andrew’s (4 December 2026)

**My contribution** — I supplied a map screenshot and a south-facing view of the stairs and foundations projecting into the street and asked for another pass.

**Representative prompt** — Use the map and street screenshots to locate the area near St Andrew’s. Take another pass at the grading, foundations and steps that project into the street.

**AI contribution** — AI located the lane between Middle Cross Lane and Southside. The export gives the lane and both rows of houses a common street grade, blends the surface back into the junctions, and fits the affected buildings to the new grade using their front doors. The terrain, house colliders, door hinges and interior fire placements are rebuilt from the resulting transforms.

**Automated checks** — The 20 affected thresholds ended up 11–15 cm above their approaches. The old geometry stopped the player midway down the lane on the centreline. PhysX walked the new lane in both directions at three lateral offsets and stayed grounded throughout all six passes. Debug x64 bundled the revised world, and the OpenGL before-and-after views confirmed the staircase clearance.

### AI-64 — Field hedgerow models and clearance (4 December 2026)

**My contribution** — I asked for new hedge-row models and for their placements to clear other objects.

**Representative prompt** — Make new field hedgerow models and adjust their placement so they clear nearby objects.

**AI contribution** — AI modelled four shared hedge sections with individual leaves and visible stems. The exporter aligns them with the existing field walls and tests their full bounds against the assembled scenery, gates, entrances and the separate woodland foliage. It uses the original painted road and yard outlines plus the latest building approach mask. Sections that fit are planted on one side of a wall, leaving the ends and obstructed stretches open.

**Automated checks** — The asset test checked clearance from a wall, gate, boulder and painted path. The published map contains 967 sections across 89 wall runs. Exported sections left at least 28 cm to their adjoining walls and 22 cm between neighbouring sections. The audit also checked the original road and yard mask and the generated approaches. Debug x64 bundled the map, and the OpenGL test captured five hedge locations.

### AI-65 — Stone coping on field walls (4 December 2026)

**My contribution** — I pointed out that the tops of the field walls looked wrong in the hedgerow views.

**Representative prompt** — The tops of the field walls still look wrong. Improve the stone coping so it looks like a proper wall cap.

**AI contribution** — AI gave the upward-facing wall surfaces a horizontal stone pattern in GLSL, with irregular joints, varied stone colours and small patches of moss. The shader softens the joints at a distance to reduce shimmer.

**Automated checks** — Debug x64 bundled the updated shader. The OpenGL test captured five wall locations and reported no OpenGL errors. The before-and-after views showed the stone pattern on the tops and its transition at the wall edges.

### AI-66 — Repairing wall and hedge placement in Blender (4 December 2026)

**My contribution** — I asked for the positions of the walls and hedges to be fixed in the Blender scene after the wall material pass.

**Representative prompt** — Fix the placement of all the walls and hedges in the Blender layout.

**AI contribution** — AI rebuilt the field walls and farm enclosures in `Map_Layout.blend` as closed wall runs with shared cross-sections. It trimmed overlaps and road crossings while keeping the original boundary lines and gate openings. AI refitted the field hedges to those runs and saved the placements in an editable Blender collection. The exporter checks clearance again when those placements change.

**Automated checks** — Reopening the layout verified 280 closed, outward-facing wall meshes and 980 editable hedge sections using four shared meshes. Six redundant wall fragments were disabled. The exported hedges keep at least 28 cm from their adjoining wall and clear both path masks. An inspection export from the saved Blender scene reproduced all 980 hedge placements with no clearance rejections. PhysX passed walking checks in both directions at six road openings. Debug x64 bundled the new world, and five OpenGL viewpoints rendered without errors.

### AI-67 — Converting inferred field boundaries into hedgerows (4 December 2026)

**My contribution** — I identified the remaining objects named `Field boundary | inferred visual completion` and asked to replace them with properly placed hedges.

**Representative prompt** — Replace the remaining `Field boundary | inferred visual completion` objects with real hedgerows and fix their placements.

**AI contribution** — AI traced 68 runs from the 65 placeholder meshes in the layout and removed the obsolete meshes from the layout and the detailed environment. The replacement rows use the four existing hedge meshes. The exporter follows curves, keeps breaks in the original lines, and checks the new sections against the terrain, painted routes, walls, yards and existing scenery. The fitted sections are available in a separate editable Blender collection.

**Automated checks** — The first conversion exported 3,053 replacement sections. An inspection from the saved Blender layout reproduced all of them, and the exported world had zero placeholder nodes. The next entry records the revised placement based on my annotated map.

### AI-68 — Field boundaries, stone bridges and Mount Batten (4 December 2026)

**My contribution** — I drew the field boundaries in blue, marked two bridge locations in red, and circled Mount Batten to show where the headland should be taller with a sharper cliff edge.

**Representative prompt** — Use the blue marks as a guide for the walls and hedges, put stone bridges at the two red marks, and make Mount Batten taller with a more defined cliff edge.

**AI contribution** — AI aligned my drawing with the Blender layout and used its blue lines to place dry-stone walls and hedgerows. The fitter reserved space for existing routes, gates, streams and bridge approaches. AI built stone arch bridges at Westbrook and Millbay, replaced the old Westbrook footbridge, and raised and steepened the seaward side of Mount Batten in the editable terrain. AI adjusted the GLSL terrain material locally to show broken limestone layers on the cliff.

**Automated checks** — The saved Blender layout contains 43 wall runs, two closed bridge meshes and 5,110 editable hedge sections whose placements match the runtime export. The GLB has no obsolete inferred-boundary or timber-footbridge nodes. PhysX walked across each bridge in both directions. The game heightfield puts Mount Batten’s peak at 41 m, up from 21 m, and the steepest sampled seaward slope increased from 43 to 60 degrees. Debug x64 built successfully and the bundled map and collision files matched the published export. OpenGL rendered five viewpoints covering the two bridges, the hedges and the cliff without errors.

### AI-69 — Farm boundaries and access lanes based on the painted fields (5 December 2026)

**My contribution** — I clarified that my blue marks identified the areas with missing boundaries. I asked for walls, hedges, gate entrances and paths laid out around the field shapes visible in the ground texture, then asked to triple up the new hedgerows.

**Representative prompt** — Follow the painted field outlines when placing walls, hedges, gates and paths. Treat my blue marks as rough guidance and plant the new hedges in three rows.

**AI contribution** — AI refitted the boundaries to the source outlines used to paint the 74 fields. AI built stone gateposts and open oak gates, and routed farm lanes from the gates through the gaps between plots to the existing tracks. The lane curves are editable in Blender. The new hedges have two staggered rows behind the boundary row. The export paints the lanes on the terrain and checks the lane and gate clearance for hedges, grass and existing vegetation.

**Automated checks** — PhysX passed all 148 gate approaches. The saved Blender layout matched all 19,540 exported hedge transforms. The exported lane mask covered 6,930 centreline samples across the 74 tracks. Forty-two tracks join existing roads directly and 32 connect through another field track. OpenGL rendered five viewpoints without errors. Debug x64 built and started successfully, and the six bundled map assets matched the export.

### AI-70 — Closing the gaps between the hedge rows (5 December 2026)

**My contribution** — I asked to bring the three hedge rows closer together so that they look thicker and fuller.

**Representative prompt** — Bring the three hedge rows closer together so they look thicker and fuller.

**AI contribution** — AI reduced the spacing between adjacent rows from 1.45 m to 0.66 m and kept the planting staggered. The foliage from rows of the same boundary can overlap, while the exporter still checks the lanes, gates, walls and other scenery for clearance.

**Automated checks** — All 25,808 hedge transforms matched the saved Blender layout. The updated terrain, collision and lane mask files matched the previous export, and PhysX passed all 148 gate approaches. The number of boundaries with sections in all three rows rose from 149 to 185. OpenGL rendered the same five viewpoints before and after the change without errors. Debug x64 built successfully and the bundled map matched the published export.

### AI-71 — Wildflower texture cutouts and wider planting (5 December 2026)

**My contribution** — I asked for recognisable flower species, suggested crossed image planes for performance and asked for flowers to be seeded across the wider map. I asked to generate the textures in the same way as the tree leaves.

**Representative prompt** — Replace the low-poly flowers with recognisable species on crossed image planes. Generate their textures like the tree leaves and seed them across the wider map.

**AI contribution** — The built-in ImageGen tool supplied transparent cutouts for oxeye daisy, meadow buttercup, common poppy, foxglove and sea thrift. AI packed them into a shared RGBA atlas and replaced the five existing flower template meshes with crossed planes. The existing tree cutout shader lights the flowers, and the renderer limits their draw distance. AI added repeatable planting for grassy countryside, field-lane verges and suitable coastal ground.

**ImageGen prompts**

> Create a square 2×2 texture atlas for an OpenGL game's crossed-plane British wildflower vegetation, on genuinely transparent alpha (transparent gaps between individual stems and leaves). Exactly four detached botanical cutouts, one per equal quadrant with wide empty gutters. Top left: oxeye daisy with several white ray-petal heads and mustard-gold centres, upright green stalks and natural toothed leaves. Top right: meadow buttercup with several small glossy five-petal yellow cups and deeply divided foliage. Bottom left: common field poppy with two to four scarlet paper petals, charcoal centres and a bud on vivid fine stems. Bottom right: foxglove with multiple tiers of rose-purple bell flowers, spotted interiors and lance-shaped leaves at the base. Render realistic botanical photography quality, from a near-level side view with the full plant visible, each at similar scale within its own quadrant, neutral diffuse daylight, no strong shadows, elegant asymmetrical growth. All stems and leaves are clear of the quadrant boundaries, and each plant has a common root baseline within its own cell. Absolutely no floor, soil, pot, scenery, checkerboard pixels, lines, grid, labels or text. Keep all background transparent. Output a square RGBA design.

> Generate a single photorealistic botanical texture cutout of sea thrift (Armeria maritima) as a coastal vegetation card for an OpenGL game. One isolated tuft, with four to six small softly pink rounded flower clusters made of many tiny five-petal florets, on thin upright green stems, and a compact dark-green tuft of needle-like leaves at the roots. A low, spread-out natural specimen, full plant silhouette, near-level side view, subtle diffuse neutral daylight, very sharp individual pink florets and convincing colours. All components detached from any scene, with ample transparent padding around the plant and genuine alpha between stems. No background, soil, rocky surface, ground shadow, pot, text, border or labels. Square RGBA game texture.

**Automated checks** — The five templates exported as two-sided, alpha-textured meshes at 8–12 triangles per patch. The map assembly added 8,283 patches across 76 map areas, including 241 beside field lanes, and reproduced all 25,808 existing hedge placements. The game GLB contains 10,667 flower patches sharing a single alpha atlas. OpenGL rendered all five species without errors. Debug x64 built successfully, and the bundled map and collision files matched the published export. The source texture is `Plymouth_Editor/Templates/Flowers/Wildflowers.png`.

### AI-72 — Grass and flower clumps around tree roots (5 December 2026)

**My contribution** — I asked for grass clumps and occasional flowers around existing trees to soften the exposed roots.

**Representative prompt** — Add grass clumps around existing trunks to hide exposed roots, with occasional flowers to make the woodland floor feel more alive.

**AI contribution** — AI reused the grass and wildflower templates and planted them in uneven groups around selected trunks. Larger trunks are more likely to receive grass, and on sloping ground the fitter favours the downhill side. The planting uses the terrain and route masks and keeps clear of neighbouring trees, hedges and existing flower patches.

**Automated checks** — The map pass placed 3,259 clumps of grass and 721 flower patches around 1,272 existing trees. All 10,581 tree positions matched the previous export. The terrain, collision files and lane mask also matched.

### AI-73 — Cohesive menu button artwork (5 December 2026)

**My contribution** — I pointed out the inconsistent styles and colours across the existing buttons and requested a matching set.

**Representative prompt** — The menu buttons have inconsistent colours and styles. Give them a matching set.

**AI contribution** — AI used the built-in ImageGen tool to create a transparent, text-free button plate, cropped its transparent margins, and integrated the PNG into the C++ UI. The title, pause, options and map screens share the plate for their action buttons. The game draws the labels in Georgia and highlights the selected action.

**ImageGen prompt** — Create exactly one game UI button background sprite, a wide horizontal plaque for a grounded 15th-century English medieval game menu. Transparent background. Front-on orthographic view. Approximately 5:1 width to height, centered, filling 92% of canvas width. Slim double-line aged brass bevel, subtly clipped corners, tiny restrained engraved diamond accents at the far ends, inset flat very dark warm charcoal brown panel with extremely subtle worn iron texture. Balanced and symmetrical, crisp silhouette, readable behind pale gold UI text at small sizes. Muted antique brass and almost-black brown palette. No text or letters, no icons, no flourishes outside the plaque, no cast shadow outside silhouette, no scene, no other objects. Landscape canvas.

**Verification** — AI inspected the cropped PNG, built Debug x64, and confirmed that the bundled PNG matches the source asset. In-game visual review is pending.

**Reference** — [Menu button plate](assets/ui/menu_button.png).

### AI-74 — Smoother sun shadows on slopes (5 December 2026)

**My contribution** — I reported pixelated shadow edges and visible terrain triangles on steep slopes and asked for a smoothing pass.

**Representative prompt** — Smooth the pixelated sun-shadow edges and visible triangle patterns on steep terrain.

**AI contribution** — AI added sub-texel weighting to the near-shadow filter and used the terrain triangle's geometric normal for shadow depth correction. Terrain lighting and shadow bias keep their smooth normals. Both shadow-map sizes stayed the same.

**Verification** — AI verified that the updated shader was bundled and that the game shaders compiled and linked on the VM's OpenGL driver. A before-and-after gameplay comparison is pending.

### AI-75 — Nine-slice menu backgrounds (5 December 2026)

**My contribution** — I requested background plates for the menus and asked that they use nine segments.

**Representative prompt** — Create a menu background that matches the buttons and uses nine-slice scaling.

**AI contribution** — AI used built-in ImageGen to create a dark iron plate with brass trim and trefoil corners to match the buttons. The title, pause and Options menus and the map's inventory panel share the PNG. The UI shader maps the nine regions in one draw call per panel and keeps the corners proportional at each panel size.

**ImageGen prompt** — Create ONE production-ready 2D game UI background panel sprite for a grounded 15th-century English medieval game. Square composition, one absolutely front-on rectangular plate, symmetrically centered and nearly filling the square with about 3% transparent clearance on all sides. Transparent exterior. The frame is an elegant dark aged-brass double rule with straight parallel top/bottom/left/right edges, restrained engraved trefoil corner ornaments within only the outer 13% of the plate, with modest bevel and clipped outer corners. The center is an opaque very dark warm charcoal-brown, extremely subtle and even worn iron texture that stays quiet behind pale gold text. Same medieval dark iron and antique brass palette as a slim brass-trimmed button, with a slightly finer contrast. Designed for nine-slice scaling: all distinctive decorations contained in the four corners, straight edges with a consistent cross section along their entire length, evenly toned uninterrupted center, no central decoration, no emblems, no text, no labels, no handles, no drop shadow around the plate, no perspective. Crisp clean silhouette.

**Verification** — Debug x64 built and bundled the PNG. AI rendered and inspected all four screens using OpenGL in the Windows ARM VM. The captures reported no OpenGL errors.

**Reference** — [Menu background plate](assets/ui/menu_plate.png).

### AI-76 — Compass and gameplay HUD styling (5 December 2026)

**My contribution** — I asked for the compass and other overlays to match the new menus.

**Representative prompt** — Make the compass and the other gameplay overlays match the new menu style.

**AI contribution** — AI reused the brass-and-iron nine-slice plate for the compass, stamina meter, interaction prompt and FPS counter. The compass has a fixed brass diamond and bearing labels that fade toward the edges. Stamina now draws with the same UI renderer as the other overlays, so the separate stamina pass was removed from the world shaders.

**Verification** — Debug x64 built successfully. AI inspected walking and flight HUD captures at 960 × 540 and 640 × 360, respectively, with no OpenGL errors. The bundled world shaders compiled and linked in the Windows ARM VM.

### AI-77 — More loading-screen paintings (5 December 2026)

**My contribution** — I asked for more screenshots of interesting places, repainted to match the original three Renaissance-style loading screens. I also asked for a slower rotation.

**Representative prompt** — Take more screenshots of interesting places, repaint them to match the original Renaissance-style loading screens, and slow down the slide rotation.

**AI contribution** — AI rendered six HUD-free gameplay screenshots and selected Sutton Harbour, Westbrook Mill and the limestone coast seen from the Hoe. It edited each screenshot with built-in ImageGen, using two original loading paintings as style references. The three new slides follow the originals in the numbered sequence. Each slide now lasts 6.5 seconds, with a 1.4-second crossfade.

**Shared ImageGen prompt** — Repaint the first image as a full-bleed 16:9 late Renaissance oil painting on aged linen. Use the other two images as style references for warm amber glazing, blue-grey skies, cream clouds, earthy pigments, fine craquelure and a quiet historical English atmosphere. Keep the screenshot's viewpoint, composition, horizon and landmarks. Keep the lower portion subdued for loading tips.

**Scene directions** — For Sutton Harbour, keep the pier, boat, stone quay, sheds and St Andrew's tower. For Westbrook, keep the timber mill, waterwheel, rocky stream and rising fields. For the Hoe, keep the limestone cliff on the left, open water and wooded island.

**Verification** — The six gameplay captures reported no OpenGL errors. AI inspected the paintings side by side with the original set and verified that all six PNGs are 1672 × 941. Debug x64 built successfully, and all six bundled PNGs matched their source files.

**References** — [Sutton Harbour](assets/loading/Sutton%20Harbour%20in%20Late%20Light-4.png), [Westbrook Mill](assets/loading/Westbrook%20Mill%20and%20Waterwheel-5.png), [Hoe coast](assets/loading/Limestone%20Coast%20from%20the%20Hoe-6.png).

### AI-78 — Basic townsfolk behaviour (5 December 2026)

**My contribution** — I asked for rudimentary AI for the existing NPCs.

**Representative prompt** — Give the existing NPCs some basic AI so they can walk around and react to the player.

**AI contribution** — AI added a state machine for local wandering, pauses and turning towards a nearby player on foot. PhysX checks ground and obstacles, and townsfolk give each other room. AI authored in-place walk loops for the six existing CraftPix rigs in Blender and blended them with their existing idle loops. The walk cycle follows distance travelled.

**Verification** — Debug x64 built successfully and the six bundled NPC models matched the exports. The behaviour test checked wandering limits, obstacles, slopes, pausing, player approach and a newly blocked route. All 15 townsfolk wandered on the game’s PhysX scene, a tested actor stopped and faced an approaching player, and the OpenGL capture ran without errors. All six walk clips retained the original upright root orientation and matched their first and last leg poses.

### AI-79 — Settling NPCs into a standing pose (5 December 2026)

**My contribution** — I spotted that peasants still looked mid-stride when they stopped walking.

**Representative prompt** — When an NPC pauses mid-walk, bring its legs back to a neutral standing pose.

**AI contribution** — AI inspected the original idle poses and found roughly 70 cm of front-to-back separation between the feet. It gave each of the six rigs a balanced standing pose, keyed the idle hip height, and eased the walk-to-idle blend over 0.28 seconds. The walk phase resets after the blend finishes.

**Verification** — Blender sampled both clips on all six exported rigs and confirmed that the feet are aligned and grounded throughout the idle. The behaviour test confirmed that stopping at a destination, meeting a blocked route or turning to face the player all settle within 0.30 seconds. The game-map test checked that a walking NPC stopped and settled when approached. Debug x64 built successfully and the OpenGL capture reported no errors.

### AI-80 — Nearby townsfolk across the settlements (5 December 2026)

**My contribution** — I asked to populate the settlements with an appropriate number of people and to spawn them only when the player is near.

**Representative prompt** — Populate each settlement with an appropriate number of people and spawn them only when the player is nearby.

**AI contribution** — AI used the map’s housing, roads and landmarks to distribute 197 resident spots across 34 settlement areas and town districts. Markets and dense streets have more spots than farms and mills. The game reuses up to 36 slots across the six rigs. It activates a spot within 105 m of the player and releases the resident beyond 135 m. Inactive slots skip the behaviour, animation, rendering and shadow passes.

**Verification** — PhysX checked all placement points. The game-map test visited all 34 areas and checked that residents load, leave, return and remain inactive during high flight. It also tested the gap between the activation and unload distances and checked that inactive characters cast no shadows. Debug x64 built successfully and the bundled settlement file matched the source.

### AI-81 — Townsfolk follow painted paths (5 December 2026)

**My contribution** — I asked for the NPCs to follow the painted paths.

**Representative prompt** — Let the townsfolk follow the painted roads and paths.

**AI contribution** — AI made the NPCs use the road and approach masks to pick nearby routes along painted streets, field lanes and approaches. They check terrain and obstacles, and can wander locally if they cannot reach a painted route.

**Verification** — Debug x64 built successfully. On the map used for this test, 147 of 197 resident spots connected to a painted route. The game-map check sampled 3,363 points along those routes and checked that the settlement streaming still worked.

### AI-82 — Recovering the map export after layout edits (6 December 2026)

**My contribution** — I edited the walls and bushes in Blender, then asked for help when the export failed.

**Representative prompt** — The map export started failing after I edited walls and bushes in Blender. Find the cause and recover the export while preserving my edits.

**AI contribution** — AI traced the failure to a 12.55 m Z offset on the terrain object and backed up the saved layout and edited quay template. Resetting the object let the export finish, but a PhysX check found that the terrain grid had also shifted inside the object. AI used the last working grid to remove the uniform shift, preserving nine local terrain height edits and the wall and bush placements.

**Verification** — Blender checked the placement transforms, enabled flags and mesh coordinates across all 28,599 objects. The terrain was the only object that needed repair. The quay template matched its backup byte for byte. The full export published the new map and collision, and the Debug x64 bundle matched those files. PhysX confirmed that all 197 NPC spawn points had standing clearance, and the OpenGL game-map test passed across all 34 settlement areas.

### AI-83 — Ocean waves adapted from ShaderToy (6 December 2026)

**My contribution** — I supplied the shader and asked to use it to make the ocean waves look more realistic. [Very fast procedural ocean by afl_ext](https://www.shadertoy.com/view/MdXyzX?googsrc=ai-uk)

**Representative prompt** — Adapt this ShaderToy shader for more realistic ocean waves in Plymouth and cite the original in the AI log.

**AI contribution** — AI adapted the MIT-licensed directional wave profile and octave drag to the game's GLSL 4.1 ocean material. Wave height and an approximate slope drive the crest shading, reflections and whitecaps on the existing ocean mesh. Pixel-footprint filtering fades fine ripples at a distance, and the game uses its existing depth and lighting for shallow water. AI retained the source attribution and MIT permission notice in the fragment shader.

**Verification** — Debug x64 built and bundled the updated shader. The OpenGL 4.1 check captured animated waves at the quay and offshore without GL errors. Matched before-and-after frames of the stream were pixel-identical.

### AI-84 — Grounding buildings, boats and shrubs across the map (6 December 2026)

**My contribution** — I spotted floating quay buildings and boats, shrubs that sat too low or looked too dark, misaligned foundations, steps that blocked paths, unsupported watermills and gaps in the field walls.

**Representative prompt** — Check every building site for poor grading or misaligned foundations. Ground the quay buildings, seat the boats at the waterline, support the mills and keep foundation steps clear of paths. Fix low or dark bushes and join gaps in the field boundaries with hedges.

**AI contribution** — AI extended the export pass to check building support from the current template footprints. Sutton buildings use the quay deck, boats use the exported tide and watermills retain their wheel alignment with fitted foundations under the mill body. Entry stairs check the painted road before extending outwards and can turn along the frontage. Shrubs use the exported ground level and a foliage lighting response. The field boundary pass adds hedge sections between wall ends and within long breaks in hedge runs, with checks around gates, lanes and scenery.

**Verification** — The full export and Debug x64 bundle succeeded. The support audit checked 977 building sites, including six quay buildings and both watermills, and confirmed that all seven boats meet the tide level. It found no unsupported gap over 10 cm on its building footprint samples. The export seated 6,364 main-map shrubs and the woodland audit checked 24,423 shrubs for ground contact and height. It fitted 33 hedge sections across eight stone-wall breaks and added 488 sections within hedge runs. Thirty-three stair flights turn along the frontage. House 096 and House 288 still need individual entrances because the road clearance check prevented a walkable flight. AI shifted one North Road Market spawn by 1.5 m after PhysX found it blocked by the revised layout.

The OpenGL 4.1 map check rendered five areas without GL errors. Settlement streaming passed across all 34 areas, and the path check verified 3,428 road samples.

### AI-85 — White horses and moored boat motion (6 December 2026)

**My contribution** — I edited the ShaderToy shader to add white horses using drifting patches and lace-like foam, supplied the edit, and asked for boats to move with the water. [Original procedural ocean by afl_ext](https://www.shadertoy.com/view/MdXyzX?googsrc=ai-uk)

**Representative prompt** — Implement my white-horse foam edit and make the moored boats move with the waves.

**AI contribution** — AI adapted my foam mask to the game's ocean, reusing the existing wave height for the crests and fading out fine foam bands at a distance. It added a damped response to the broad swells for the moored boats. Each boat's hull, fittings and mast share a pivot at the waterline, and their shadows follow the motion.

**Verification** — Debug x64 built and bundled the shader. OpenGL captures showed foam on offshore and harbour waves and a change in the boat's silhouette over time. Matched before-and-after stream frames were pixel-identical. The existing boat template has no collision geometry.

### AI-86 — Texturing the shared village well (6 December 2026)

**My contribution** — I asked for the well model to be textured.

**Representative prompt** — Texture the shared well and fix the striping on its stone ring.

**AI contribution** — AI UV-mapped the existing well and packed six small colour textures into the Blender template. It mapped continuous limestone courses around the ring, mottled the coping, aligned the oak grain with the frame and windlass, and added staggered slate, twisted hemp and dark water textures. The original mesh and placement transforms were preserved.

**Verification** — Blender confirmed that all nine mesh parts retained their geometry and collision properties. The game export uses the six embedded maps across all 13 well placements. Debug x64 built successfully, and OpenGL showed the corrected continuous stone courses at the market well. Settlement streaming and painted-route checks also passed on the regenerated map.

### AI-87 — Breaking waves and foam along the shoreline (6 December 2026)

**My contribution** — I asked for proper waves and foam where the sea meets the shore.

**Representative prompt** — Add waves that break into foam as they reach Plymouth’s shoreline.

**AI contribution** — AI used the exported terrain depth and its gradient to make waves approach the coast and break in shallow water. The shader adds a moving foam front, a thinner wash and drifting backwash, with irregular edges and distance filtering. The effect uses the existing ocean mesh and depth texture.

**Verification** — Debug x64 built and bundled the shader. OpenGL rendered the rocky coast, a shallow bank and the harbour without errors. At matching camera positions and times, the new shoreline frames differed and the offshore and stream frames were pixel-identical.

### AI-88 — Reworking the Westbrook and Eastburn streams (6 December 2026)

**My contribution** — I pointed out the streams' straight edges and slab-like appearance, then asked for the changes to cover the whole map.

**Representative prompt** — Rework both streams across the map so the banks have natural outlines and the water shows depth and a varied current.

**AI contribution** — AI varied each bank independently, fitted gravel and wet-earth banks into the terrain and included them in collision. The export writes downstream coordinates that make currents move faster through narrows. The stream shader shows gravel through shallow water, softens reflections in those shallows and adds patchy riffles and foam below the existing waterwheels.

**Verification** — A full export and Debug x64 build confirmed the flow coordinates on both water meshes and the wet-bank material on all 106 bank sections. Blender checked the bank collision winding and retained the authored water elevations. AI moved one Eastburn Mill NPC spawn by one metre after the new bank obstructed it. The PhysX clearance test then passed at all 197 spawn points.

The OpenGL check rendered both mills and open stretches without GL errors and confirmed two active wake locations. Settlement streaming and the painted-route checks passed on the rebuilt map.

### AI-89 — Streaming shared scenery across the whole map (7 December 2026)

**My contribution** — I proposed exporting reusable models separately and placing them in code from exported data. I asked for the change across the entire map.

**Representative prompt** — Replace the single world GLB with shared model files and placement data that the game can load by area. Apply it across the whole map and keep Blender as the scene editor.

**AI contribution** — AI added an export step that groups models into spatial packs, records their placements in binary and stores shared textures once. The game loads the core world and spawn area first, then a worker reads nearby packs while the game is running. Terrain, doors, water and other named gameplay objects load first. The renderer batches nearby copies of the same model, and terrain tiles outside the camera view are skipped. Collision stays resident across the entire map, and scenery remains cached once loaded during a session.

**Verification** — Release x64 built successfully, and the standard asset bundling target copied all 256 map pack files and removed obsolete generated files. The first conversion preserved 79,257 source placements and reduced visual map data from 203 MB to 145 MB. The OpenGL check loaded 19 of 96 scenery packs at spawn, loaded another pack asynchronously and checked all remaining packs. Three rendered views matched the original map within the test's image comparison threshold. PhysX and interaction checks exercised the Brookfield door and smith quest progression. The core export also retained the church audio zone and interior fire anchors.

A separate full export from the saved Blender layout published a new set of packs, collision assets and world metadata. The OpenGL and PhysX checks passed on those fresh outputs as well.

### AI-90 — NPC collision and close-range rendering (7 December 2026)

**My contribution** — I reported that NPCs disappeared when approached and suggested that they needed collision boxes.

**Representative prompt** — Fix NPCs disappearing close to the player and give them collision so the player cannot walk through them.

**AI contribution** — AI added PhysX controller capsules for living townsfolk, the blacksmith, guards and bandits. Capsules follow their NPCs and are removed on death or when an NPC leaves the active area. The capsule also checks clearance when switching to walk mode or fast travelling. NPC walking checks for the player, and close character meshes use GPU clipping so animation can extend beyond the renderer's estimated bounds.

**Verification** — Debug and Release x64 built successfully. In both configurations, a PhysX test sprinted into a capsule, moved it, and verified that the player could cross its former position after it was removed. It also checked that the capsules block overlapping landings while preserving ground queries and melee line of sight. OpenGL rendered the actual blacksmith mesh at the collision distance and closer.

### AI-91 — Polishing the route from the smithy to the bandit camp (7 December 2026)

**My contribution** — I used Kingdom Come: Deliverance II as a reference and pointed out how clumps of undergrowth close gaps and make the woods feel denser. I approved starting with the walk from the Harbour Smithy to the bandit camp.

**Representative prompt** — Improve the walk to the bandit camp using the existing map and plants. Show a change from worn cobbles to a country lane and then to a narrower woodland track with denser undergrowth.

**AI contribution** — AI traced a 252 m route from the smithy yard onto an existing lane and up to the camp. A local terrain mask blends cobbles, packed earth, damp ruts and leaf litter, and thins procedural grass on the worn track. AI grounded seven trail markers, added low hawthorn hedge stretches and placed 69 plants, including hazel groups with trunk collision at the woodland turn. The models reuse existing Blender templates.

**Verification** — Debug and Release x64 built successfully. In both configurations, the PhysX controller walked 1,040 consecutive samples from the smithy to the end of the trail with the new trunk colliders installed. OpenGL rendered the cobbles, country lane and woodland turn without errors. A view outside the trail area was pixel-identical with and without the new ground treatment.

### AI-92 — Terrain detail and distance-based mesh resolution (7 December 2026)

**My contribution** — I asked for more varied terrain topology, specifically verges, small cliffs and outcrops. I suggested changing terrain detail with distance to reduce rendering overhead.

**Representative prompt** — Give Plymouth more detailed ground shapes at walking height and simplify the distant terrain. Add grassy verges, limestone shelves and outcrops while keeping nearby routes usable.

**AI contribution** — AI added four reusable terrain grids driven by the exported heightfield. Nearby tiles use 2.5 m spacing and distant tiles can use 20 m spacing. The four grids share their full border, and the renderer retains more detail on steep or coastal tiles. Local forms add finer raised banks and stepped limestone. Their render and PhysX meshes use the same triangles. The form builder checks existing paths, crop plots and nearby obstacles, and procedural grass follows the changed height while thinning over exposed rock.

**Verification** — Debug and Release x64 built successfully. The tile audit checked all four grids for full coverage and the same 128 border edges. In one elevated OpenGL view, the map submitted 177,322 triangles, down from 410,578. The game installed five verges and six rock shelves in the tested export. PhysX landed on the raised shelf, and the controller still walked all 1,040 checked samples from the smithy to the camp.

### AI-93 — Detailed saplings on the field boundaries (7 December 2026)

**My contribution** — I asked to replace the bushes along the field boundaries with the detailed sapling models.

**Representative prompt** — Replace the bush meshes along all field boundaries with the detailed saplings, using the existing row positions and gate gaps.

**AI contribution** — AI reused the woodland's young hazel mesh generator and fitted its textured mesh to the dimensions of each original hedge module. It converted the editable Blender rows and applied the same model to generated modules and gap fillers. The exporter preserves the leaf cutouts and includes the field saplings in the spatial scenery packs.

**Verification** — Blender compared all 25,643 editable boundary placements against the previous layout and confirmed matching transforms, row metadata and bounds. The shipped map retained all 24,938 established boundary placements, and OpenGL rendered the new foliage in three field areas. Each sapling uses 306 triangles, compared with roughly 3,500 per old module. Debug and Release x64 bundled matching copies of the 96 map packs.

### AI-94 — Reproducible builds for the lab PCs (10 December 2026)

**My contribution** — I tried the project on an SMB lab PC and found that Visual Studio pointed to dependency folders excluded from Git.

**Representative prompt** — Fix the Visual Studio dependency paths so I can build and play the game from a fresh checkout on a lab PC.

**AI contribution** — AI configured Visual Studio to build Assimp and PhysX from the source checked into the repository. The build restores the pinned SDL3 SDK from the official release, checks its SHA-256 checksum and copies the required DLLs beside the executable. AI also prepared an offline ZIP containing the exported world and the SDL3 archive, and documented the setup in the README.

**Verification** — Visual Studio 2022 built Debug and Release x64, and Visual Studio 2026 built Release x64, with newly generated dependencies for each toolset. The 2022 Release executable started with the bundled DLLs. Automated OpenGL and PhysX checks loaded all 96 map packs, rendered three views and exercised terrain collision, the Brookfield door and the smith quest. An archive check verified the CRCs of the offline ZIP entries.

### AI-95 — Preserving edited hedgerow dimensions in the game (10 December 2026)

**My contribution** — I scaled the Blender field-boundary bushes taller and wider to fill gaps with the existing meshes. I spotted that the game showed thinner sections than the Blender preview.

**Representative prompt** — Preserve the height and width I set on the field hedges in Blender when they export to the game, using the existing bush geometry.

**AI contribution** — AI changed the exporter to use the saved dimensions for rendering and a smaller planting footprint for clearance. Adjacent leaf canopies can overlap while the base checks still protect roads and other obstacles. Gap fillers use the actual width of the edited foliage.

**Verification** — A Blender test kept three neighbouring bushes at their edited scale, rejected a duplicate planting point and kept the painted road clear. The full export packed 25,241 hedge sections, up from 14,130 in the export that followed my edits. The packed transform check matched more than 24,000 authored placements to their saved Blender dimensions. Each section still uses 306 triangles. OpenGL rendered three field areas, and AI refreshed the world data in both the Debug and Release game folders.

### AI-96 — Selecting the right CMake when Visual Studio versions coexist (10 December 2026)

**My contribution** — I shared the Visual Studio errors from Debug x64, including the dependency command and its CMake path.

**Representative prompt** — Diagnose the missing Assimp headers and fix the Debug x64 build on my PC with several Visual Studio versions installed.

**AI contribution** — AI traced the header errors to dependency setup invoking Visual Studio 2019's CMake with the Visual Studio 2026 generator. The project now finds bundled CMake relative to the active C++ build tools and gives an explicit message when hosted by Visual Studio 2019. The dependency script checks the CMake version and generator before configuring a library.

**Verification** — Visual Studio 2022 and 2026 each selected their own bundled CMake with the installation-directory property pointed at Visual Studio 2019. The old MSBuild and CMake each produced the expected guidance. Both supported versions built Debug x64. Visual Studio 2026 compiled the missing Debug dependencies, and its executable opened a window and initialized OpenGL.

### AI-97 — Soft targeting in melee combat (10 December 2026)

**My contribution** — I used Kingdom Come: Deliverance II as a reference and asked for the camera to partially lock onto the current or nearest attacker.

**Representative prompt** — Add a soft melee lock that keeps an attacker in view during a fight and lets me turn away with the mouse.

**AI contribution** — AI added gradual horizontal camera tracking for the current opponent or a nearby visible attacker. Mouse and keyboard turns temporarily suspend tracking. Sprinting and leaving walk mode clear the target. The assist uses the existing melee line-of-sight check and stops tracking opponents who die, flee or move out of range.

**Verification** — Debug and Release x64 built in Visual Studio 2026. An automated OpenGL and PhysX check loaded the four camp bandits and exercised nearest-attacker selection, target retention, manual turning, death, range limits, cover and turning across the angle wrap.

### AI-98 — Longer pursuit and searching behind cover (10 December 2026)

**My contribution** — I reported that the soft lock was hard to notice and asked for enemies to chase farther and search after losing sight of the player.

**Representative prompt** — Make the lock noticeable and let enemies investigate the player's last known location when cover breaks line of sight.

**AI contribution** — AI strengthened the horizontal assist, added a visible lock indicator and made Q toggle the assist. Bandits, guards and hostile townsfolk now retain the last visible player position and investigate nearby spots when they lose sight. They resume pursuit when they see the player again. Search uses the existing collision-aware movement and has a time limit.

**Verification** — Debug and Release x64 built in Visual Studio 2026. A controlled OpenGL and PhysX test confirmed the lock toggle, pursuit beyond the previous 18 m bandit limit, searching around a wall, reacquisition and return to patrol after the search expired.

### AI-99 — Title screen redesign and local saves (10 December 2026)

**My contribution** — I asked for a main menu redesign, New Game and Load Game options, and a background image on the title screen.

**Representative prompt** — Give the title screen an illustrated background and add New Game, Load Game and a way to save progress from the pause menu.

**AI contribution** — AI reused the Sutton Harbour loading artwork and redesigned the title navigation. The game can start a fresh world, resume the current session, or load one local checkpoint. The checkpoint records the player, sword, smith quest, blacksmith and camp bandits. The save file is validated before loading, and saving replaces the slot after the new file is written successfully.

**Verification** — Debug and Release x64 built in Visual Studio 2026. A game test drove the actual title and pause menus, saved progress, restored it in a new process and confirmed that New Game preserved the previous checkpoint. It also checked Resume, replacement of an existing save and rejection of a malformed file. The title screenshot was checked with the harbour background visible.

### AI-100 — The Watchman’s Shield quest item (10 December 2026)

**My contribution** — I asked for a shield that reduced blocking stamina, pointed out the existing textured model, and specified that the shield should be a different quest item from the smith’s sword.

**Representative prompt** — Reuse the original shield as its own quest pickup and reduce stamina spent when the equipped shield blocks a hit.

**AI contribution** — AI exposed the existing shield node in the active weapon GLB scene and reused its mesh and embedded texture for both the pickup and the held shield. The Watchman’s Shield can be tracked and collected near Brookfield Farm. The player can equip it separately from the sword. Shield blocks cost 9 stamina against armed attacks and 5 against unarmed attacks. The checkpoint tracks shield ownership and equipment separately and accepts the earlier save format.

**Verification** — Debug and Release x64 built and bundled matching weapon assets. A game test rendered the pickup and raised shield, exercised the tracking and pickup keys, confirmed the sword quest stayed at its starting stage, and verified shield equipment, stamina costs and save compatibility.

### AI-101 — Held shield orientation (10 December 2026)

**My contribution** — I spotted that the painted face pointed toward the player when the shield was held.

**Representative prompt** — Turn the held shield so the player sees its wooden back while blocking.

**AI contribution** — AI rotated the first-person model by half a turn around its local vertical axis.

**Verification** — Debug and Release x64 built. A fresh game capture showed the wooden back when raised and the painted face on the ground pickup.

### AI-102 — Shield straps and left-hand grip (10 December 2026)

**My contribution** — I asked for straps on the shield and a visible left hand because the held shield looked like it was floating.

**Representative prompt** — Add leather straps to the shield’s back and use the left-hand model to show the player holding it.

**AI contribution** — AI added riveted leather grip and forearm straps. The left hand follows the shield’s transform, and the vertex shader extends the shield-side sleeve out of view while keeping the fist on the grip.

**Verification** — Debug and Release x64 built. In-game captures showed the left hand holding the lowered and raised shield, and the shield pickup and save checks passed.

### AI-103 — Shield recoil on impact (10 December 2026)

**My contribution** — I asked for the shield to jolt back when it blocks a hit.

**Representative prompt** — Add a small backward kick to the held shield on a successful block.

**AI contribution** — A successful shield block briefly pushes and tilts the shield toward the player, then eases it back into the guard pose over 0.24 seconds. The shield, straps and hand move together.

**Verification** — Debug and Release x64 built. A combat test triggered the recoil on a successful shield block and checked sword blocks and guard breaks. OpenGL rendered distinct rest, impact and recovery poses.

### AI-104 — Quest armour and condition (10 December 2026)

**My contribution** — I asked for armour that reduces incoming damage, wears down and breaks. I specified that it should be obtained from another quest and that the player did not need a visible armour model.

**Representative prompt** — Add armour as a separate quest reward, with damage reduction, its own condition and a clear indication when it breaks.

**AI contribution** — AI added the Market Armour quest at Brookside Market, using the shared equipment pickup logic. Collecting the reward equips the armour. It absorbs up to 40% of eligible damage while consuming condition. Successful full blocks preserve condition. The HUD shows condition and breakage, and checkpoints store ownership and wear.

**Verification** — Debug and Release x64 built. A game test collected the armour independently of the sword and shield, measured damage before and after breakage, checked a full shield block, and round-tripped worn and broken armour. Both previous checkpoint versions loaded successfully.

### AI-105 — Blacksmith armour repairs and foliage sway (10 December 2026)

**My contribution** — I asked for the blacksmith to repair armour even when completely broken, and for flowers, bushes and trees to sway like the grass.

**Representative prompt** — Let the blacksmith restore worn or broken armour and give foliage a gentle wind sway.

**AI contribution** — AI added a repair interaction that restores collected armour to full condition for free when the player is within reach of the blacksmith. The vertex shader shares the grass gust with flowers, shrubs, hedges and trees, including distant foliage cards. The sway grows with height so plant bases stay anchored. The shadow cache uses the resting geometry.

**Verification** — Debug and Release x64 built. A game test used the blacksmith interaction to restore broken and worn armour and confirmed the sword quest still progressed. An OpenGL test verified that flower, shrub, tree, woodland and distant card tips sway while their bases stay in place.

### AI-106 — First-person sword grip and movement bob (10 December 2026)

**My contribution** — I asked for a visible hand holding the sword and for the sword to bob during movement.

**Representative prompt** — Add a right-hand grip to the drawn sword and make the hand and sword bob together while walking and sprinting.

**AI contribution** — AI reused the existing clenched-hand mesh and attached it to the sword hilt. Both draw from the same first-person pose through movement, attacks and blocks. The pose uses the existing locomotion bob, damped during sword guards. AI raised the resting grip to keep it visible above the combat controls.

**Verification** — Debug and Release x64 built. An in-game OpenGL test captured the borrowed sword at rest, during walking and sprinting bob, mid-swing, in a sword guard and alongside the raised shield.

### AI-107 — Sword draw and shield transitions (10 December 2026)

**My contribution** — I asked for an animation when drawing or sheathing the sword and when raising or lowering the shield.

**Representative prompt** — Animate the sword and shield as they come into and leave view, keeping each hand on its grip.

**AI contribution** — AI animated the sword and hand along an arc to and from the hip, and the shield and left hand to and from the lowered position. Toggling equipment again reverses its movement from the current pose. The shield eases in and out of its right-click guard. The sword becomes usable at the end of the draw, and the shield can block once equipped.

**Verification** — Debug and Release x64 built. An in-game OpenGL test exercised the initial sword draw at the smithy, toggled the sword and shield with their equipment keys, checked reversal partway through sheathing and captured intermediate poses.

### AI-108 — Shared equipment control and shield condition (10 December 2026)

**My contribution** — I asked for one key to draw both weapons or whichever the player owns, for the shield and armour to appear in the inventory, and for the shield to have its own condition.

**Representative prompt** — Use 1 to equip or stow the sword and shield, show owned defensive gear in the inventory, and give the shield durability.

**AI contribution** — AI wired 1 to toggle all usable held gear and kept 2 for tracking the shield quest. The map inventory shows shield and armour condition, including broken equipment. Successful shield blocks consume 10 condition against armed hits and 5 against unarmed hits. A broken shield stows automatically and stops protecting the player. The blacksmith repairs worn or broken gear. Checkpoints store shield condition, and earlier saves start owned shields at full condition.

**Verification** — Debug and Release x64 built. A game test checked the equipment key with no gear, each item alone and both items, including a mixed equipped state. It triggered shield wear and breakage, used the blacksmith to repair both items, opened the inventory and checked worn and broken shield saves alongside all three earlier checkpoint versions.

### AI-109 — Splash logo filtering (16 December 2026)

**Request** — Remove white fringing around individual technology logos while preserving the background glow.

**AI contribution** — AI added opt-in premultiplied alpha for WebP and PNG logo uploads before mipmap generation and matching UI blending during the splash fade.

**Verification** — Release x64 built and reached the title menu. A separate OpenGL comparison rendered all four logos using both paths. The PhysX fringe disappeared, leaving dark lettering with lower contrast. SDL retains a visible outline in the artwork.

### AI-110 — Display modes (16 December 2026)

**Request** — Start in fullscreen and offer windowed, borderless window and fullscreen options.

**AI contribution** — AI added a display mode selector to the title and pause menus. The game reads preferences before showing the splash, defaults to fullscreen for older settings and saves the chosen mode after the key bindings.

**Verification** — Release x64 built. A temporary SDL test with isolated preferences checked startup with legacy settings, switching by keyboard and mouse, restoring saved modes and relative mouse capture after resuming. SDL reported 2940 × 1846 for both fullscreen modes and 960 × 540 for the initial window.

### AI-111 — Window glass and container water (16 December 2026)

**Request** — Make building windows see-through and correct black water in wells and buckets.

**AI contribution** — AI identified pane and container materials in the exported world, deferred visible panes until after scenery and sky rendering, and added tinted alpha blending without depth writes. Small water surfaces use their authored colour, fine ripples and sky reflections independent of the ocean depth map.

**Verification** — Release x64 built. A temporary OpenGL test rendered sample triangles with three pane and six water material names. The panes retained background colour and left depth unchanged. Water produced visible colour and wrote depth. Three sampled openings in a house in part_1 had clear sightlines through the wall geometry. Full in-game visual review remains outstanding.

### AI-112 — Text clipping and map edges (16 December 2026)

**Request** — Fix cut-off words across the UI, fit the existing map inside its illustrated frame and show examples.

**AI contribution** — AI separated text texture margins from layout widths and switched to drawing the measured run with TextOutA. It fitted the original artwork to the frame opening and used the travel landmarks and terrain corners for a reversible coordinate mapping. It separated the neighbouring harbour pin labels and added a grid test to CampaignSaveTest.

**Verification** — Release x64 built. A temporary OpenGL test checked 2,070 labels across 69 pixel heights. Horizontal edge contacts fell from 27 to zero. The save test passed 62 round trips and 14,641 map coordinate checks. A temporary renderer captured inventory, dialogue, names and the fully revealed map with sample data. These are UI checks, not player progress or playtest evidence.

### AI-113 — Menu text (16 December 2026)

**Request** — Remove instructional tips such as the inventory selection instructions.

**AI contribution** — AI removed navigation hints and redundant instructions from the inventory, map, journal, dialogue, options and controls. Action labels and availability messages remain.

**Verification** — Release x64 built. A temporary OpenGL preview rendered the inventory, map and dialogue using sample data without GL errors.
