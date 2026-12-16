# Battle for Plymouth

## Game assets and build

Open `PlymBattle/Battle For Plymouth/Battle For Plymouth.sln` in **Visual Studio 2022 or 2026** with **Desktop development with C++**, the MSVC x64 tools, a Windows SDK and **C++ CMake tools for Windows**. The build uses the CMake included with Visual Studio when available. On lab PCs, use a writable local checkout. Build **Release | x64** for playtesting or **Debug | x64** for debugging.

If double-clicking the solution opens Visual Studio 2019, start Visual Studio 2022 or 2026 from the Start menu and open the solution from **File > Open > Project/Solution**. On a fresh checkout, build once to install the Assimp headers used by IntelliSense.

The first build compiles Assimp and PhysX from the source in the repository, restores the SDL3 x64 development files and caches dependencies under `build/dependencies`. vcpkg also restores the pinned libwebp package into `build/dependencies/vcpkg_installed`; all downloaded and compiled dependencies stay under the ignored `build` folder and are regenerated for the local machine. This uses the local Visual Studio toolset and may take several minutes. For an offline build, place the official [SDL3-devel-3.4.16-VC.zip](https://github.com/libsdl-org/SDL/releases/tag/release-3.4.16) at `build/dependencies/downloads/SDL3-devel-3.4.16-VC.zip` before building. The setup verifies its SHA-256 checksum. vcpkg must be available through the Visual Studio C++ installation, and the first restore requires network access. The decoder is statically linked, so the game bundle does not need an extra WebP DLL. Streamed chunk textures are stored as WebP; the loader resolves them through the existing texture paths in packed models.

The build uses the runtime map in `assets/world`. Streamed-world textures, embedded GLB textures, UI and other color artwork use WebP; grayscale terrain and path masks remain lossless PNG data. Blender GLB export scripts emit WebP textures so regenerated models retain the same compact format. If your checkout is missing the map folder, copy it from a working checkout or export it in Blender as described below. The lab assets ZIP can also restore the map and the SDL3 download cache when extracted at the repository root.

Edit the files in the repository's `assets` folder. It contains `ui` for menus and HUD art, `weapons` for the sword preview, `people` for character models, `shaders` for GLSL, `terrain` for the grass mask, and `world` for the generated map, collision, metadata and ambience.

The build writes the game and its DLLs to `build/x64/Release` or `build/x64/Debug` and copies assets into the matching `assets` subfolder. Run `Battle_For_Plymouth.exe` from that bundle. It resolves assets beside the executable, including when launched from another folder.

To create one ZIP containing the compilable game source and a portable Release build, first build **Release | x64**, then run `.\Package-Submission.ps1` from the repository root. By default this creates `build/Plymouth-Release-Source.zip`. The package puts the Release executable and required DLLs at the source root, alongside the single `assets` folder, so the game works without duplicating assets. It omits generated build/dependency directories, Visual Studio state, debug symbols, temporary files and the large Blender authoring tree, which is not needed to compile the game. Add `-IncludeBlenderEditor` if the Blender scripts and templates are also required. The source can be rebuilt after extraction using the prerequisites above; vcpkg and SDL3 may need network access on the destination machine.

## Menus and HUD

The startup screen credits OpenGL, PhysX, SDL and C++. Press a key or click to skip it. The title screen uses the Sutton Harbour painting from `assets/loading`. Choose **New Game** to start at Brookfield Farm or **Load Game** to open the saved checkpoint. The loading screens cycle through the numbered paintings with the progress ring and rotating tips. Use the mouse or the arrow keys and Enter in menus. Press **Escape** to pause or resume. **Quit to Menu** keeps the current world available through **Resume**.

**F5** or **Save Game** writes the manual save. **F9** asks before loading it. **Load autosave** on the title screen uses a separate file. Quest steps and successful travel queue a checkpoint that waits for normal play outside combat. A new campaign can replace that autosave. Use a manual save to keep a particular point in the story.

**F10** hides or restores the HUD. A red arc shows the direction of incoming damage. The short bar below the crosshair shows the last enemy hit. Doors close after five seconds with the player more than six metres away.

In melee, gold brackets beside the crosshair show when the camera is tracking an attacker. Press **Q** to toggle the assist. Turning the mouse or sprinting lets you look away.

Guards and bandits carry their weapons at the hip until alerted. They draw before striking and stow them when they stand down.

Look down at a fallen enemy from close range and press **E** once the body settles. Bandits and raiders carry a penny each. Town guards carry a brass buckle you can sell at market. Practice bouts give no loot. Recent bodies stay in the world during the session. Save before quitting to keep collected loot. Uncollected loot does not carry over when you reload.

### Crouch and sneak

Tap **C** to toggle crouching or hold **Ctrl** for a temporary crouch. You move more slowly, with less camera bob and a lower collision capsule. Jumping and sprinting are disabled until you stand. If a low ceiling blocks you, move into the open to stand automatically. In fly mode left Ctrl still descends.

Watch the small eye above the crosshair while crouched. A **closed eye** means you’re hidden. A **half-open gold eye** means enemies are searching. An **open red eye** means you’ve been detected. Movement, direction and cover affect detection. Crouching alone will not break an active pursuit.

A hit while **Hidden** deals **2× damage** with either a sword or a punch. You can also earn the bonus while standing. You must remain undetected from the start of the swing until contact. Practice bouts are excluded. A successful surprise hit flashes **2x** and can alert nearby enemies.

### Campaign

Start **Blood and Iron** with Will at the Harbour Smithy. Follow the red trail to the camp, clear the four bandits and search the chest. The shield comes from **The Fallen Watchman** at Brookfield and the armour from **Earn Your Colours** at the castle. Existing saves retain owned equipment.

- In **The Fallen Watchman**, inspect the broken strap near the stable and follow the bloody tracks to Kit’s lantern. Speak to Kit against the house wall. His pursuers arrive when you finish the conversation. After withdrawing, leave the lane and return to retry.
- **J** opens the journal. Click a tab or press Left and Right to browse Available, Active, Done and Missed quests. Select with the mouse, wheel or arrows. Double-click or press **E** to track, return to the main story or hide its marker. Switching quests preserves progress.
- The compass shows metres to the tracked objective. Blue diamonds mark visible speakers and clues. A gold **!** indicates an available quest. Approach the speaker and press **G** to review it in the journal. Nearby doors and tracked clues also have a blue edge light.
- Press **E** to talk on foot, or **F** when a door shares the prompt. The conversation pauses play until you leave. Use **W/S** or the arrows to highlight a reply and **E** or **Enter** to choose it. You can also click a reply or press its number. **Esc** or **Leave** returns to play. Hold **Space** after a reply to leave without selecting another topic. Choices marked **[Leave]** exit to perform the action.
- Press **E** to inspect clues, collect items or start a practice bout. Look for physical evidence such as the broken parish chest, the flour trail at Westbrook and the crowned stone. The compass and map point to the same spot.
- Captain Rous stays at the castle. After his rescue Kit stands by the practice yard. The sexton and Father Hugh have separate places outside St Andrew’s.
- The mill and invasion encounters start on approach. During a fight the marker follows the nearest remaining opponent. Press **R** to withdraw and **E** at the marker to retry. You can also leave the area and return.
- **1** draws or stows your gear. Hold **right click** to block. Talk to Will and choose the repair option for worn equipment. **I** shows equipment condition.
- **I** opens the inventory. Click a row or use the wheel or arrow keys to select an item. Double-click it, click **Eat one** or **Sell one**, or press **E** or **Enter**. Sell valuables at Nell’s market. Click **Close** or press **I** or **Esc** to return. Quest items stay separate. The purse counts 12 pennies to a shilling and 20 shillings to a pound.
- Grooming, harvesting, mill work, landing fish, dice and fish deliveries each have their own 10-minute cooldown. Timers count active play and resume on load.
- Talk to residents at the main buildings. Earn pennies through work and deliveries, buy food, rest, play dice, visit the church or pay for armour lining. **H** consumes a provision to restore health.
- In **A Town Worth Saving**, prepare the refuge and muster the watch. The other five jobs remain available through **The Last Quiet Night**. Track that quest and report at the castle to commit to battle. Unfinished preparations then close. Side quests resume after the fighting.

Save format 10 adds elapsed play time, enemies defeated and pennies earned. The game reads formats 1 through 9 and starts the new counters at zero for existing saves. The final summary also counts completed quests and discovered destinations. Older builds cannot open format 10.

**Options → Display mode** is available from the title and pause menus. Use Left and Right or click the arrows to switch immediately. **Fullscreen** is the default and requests exclusive fullscreen at the desktop resolution. **Borderless window** fills the desktop. **Windowed** opens a resizable window. The game remembers your choice and applies it before the next splash screen.

**Options** lets you adjust vertical field of view (50–90 degrees), head bob, hold or toggle sprint, sensitivity, VSync, FPS, shadows, draw distances and audio levels. **Controls** remaps twelve gameplay actions. Assigning an occupied key swaps the two actions. Inventory and dialogue keep their menu shortcuts. Settings are stored per Windows user.

Press **M** or choose **Map** while paused. Scroll to zoom and right-drag to pan. Right-click to place a gold waypoint or right-click it again to clear it. Its distance is approximate because the map is hand illustrated. A custom pin gives directions only. Discover the twelve fast travel stops on foot, then double-click a discovered stop or select it and press **Enter**. The game checks the landing against live collision. See `Exploration.h` for destinations and map coordinates.

OpenGL and its oval logo are trademarks or registered trademarks of Hewlett Packard Enterprise. [Khronos OpenGL logo pack](https://www.khronos.org/legal/trademarks/)

The NVIDIA PhysX logo identifies the physics SDK. [NVIDIA PhysX](https://developer.nvidia.com/physx-sdk) · [Logo file](https://commons.wikimedia.org/wiki/File:NVIDIA_PhysX_Logo.png)

Arne Claus designed the SDL logo. Jeremy Kratz designed the C++ logo for the Standard C++ Foundation. [SDL logo credit](https://wiki.libsdl.org/SDL2/FAQGeneral) · [C++ logo source](https://github.com/isocpp/logos)

## Music

`assets/audio/music` contains the MP3 tracks re-encoded at 128 kbps to reduce the package size; their metadata and embedded cover art are retained. Windows Media Foundation decodes the files and SDL streams them in the background. This reduced the five tracks by about 6.9 MiB (31%). **Stone-Hall Resonance 1** loops on the title screen and during initial loading. **Stone-Hall Resonance 2** loops in the world. **Aah** plays once when the player walks into St Andrews Minster and fades back to the exploration track at the end of the cue or on exit. **The Charge at Dawn** is assigned to the battle state on `GameAudio::update` for future combat integration. Track changes crossfade over 1.1 seconds. Transitions away from the church cue use a 0.4-second fade. [Media Foundation Source Reader](https://learn.microsoft.com/en-us/windows/win32/medfound/processing-media-data-with-the-source-reader)

## Sound effects

**Options → Effects volume** controls footsteps, the campaign bell, running water, fire and waves independently of music. Set it to zero to mute effects. The eight MP3s in `assets/audio/sound effects` are level-matched 24 kHz mono at 48 kbps. The original filenames identify the supplied recordings. The river and fire use 14 and 18 second excerpts. The audio thread overlaps the last half-second of each ambience with its beginning.

Footfalls follow distance travelled while grounded. Crouching softens them and sprinting increases cadence. Each impact varies in pitch and gain. The game checks nearby floor triangles for boards, masonry and gravel, uses the indoor clip for the church and covered non-wood floors, then checks exposed rock and path masks. Grass and earth share the dirt clip. Water and flame sounds fade with distance from the mapped shore, streams, hearths, forges and torches.

## Townsfolk

The townsfolk use rigs from the [CraftPix medieval people pack](https://craftpix.net/freebies/free-medieval-3d-people-low-poly-models/). The game loads the six textured GLBs in `assets/people/runtime` and reuses their actor slots. The grouped coordinates in `assets/people/SettlementSpawns.txt` set the population of each settlement and town district. Add one X and Z coordinate pair to add a resident. PhysX checks the floor and clearance when the player comes within 105 m of a spot. Residents unload past 135 m, so crossing the spawn radius repeatedly does not flicker.

`ResidentIdentity.h` pairs the numbered models with stable names based on the settlement entry. Models 1, 3 and 5 use the men's list and 2, 4 and 6 use the women's list. When the preferred model is busy, another compatible model can take the slot. Quest speakers use the dialogue identity. The town watch uses a separate uniformed variant of model 3, including Kit's seated pose.

The townsfolk follow nearby painted roads, field lanes and building approaches using the masks read by `PaintedPaths.h`. Residents without a reachable route still wander near their spawn. They pause between walks and turn towards a player who approaches on foot. `PeasantBrain.h` controls those states, and PhysX checks ground and obstacles along the routes. `SkeletalAnimation.h` blends the standing idle and walk loops. `basic.vert` skins both the visible character and its shadow with up to four joint weights per vertex.

To change the models or animation, keep your local copy of the pack's `fbx` and `texture` folders inside `assets/people`, edit `Plymouth_Editor/scripts/export_peasants.py`, and run the Blender command below. Build again to copy the GLBs into the game bundle. Keep the original CraftPix downloads local under the [pack's license](https://craftpix.net/file-licenses/).

```powershell
& "C:\Program Files\Blender Foundation\Blender 5.1\blender.exe" --background --python-exit-code 1 --python "Plymouth_Editor/scripts/export_peasants.py"
```

## Plymouth map source

Run **Open_Map_Editor 5_1.cmd** for Blender 5.1 or **Open_Map_Editor 5_3.cmd** for Blender 5.3. The **Plymouth** tab in the 3D View sidebar lets you open a selected template, preview it and edit the lightweight layout. Save individual templates before using **Save layout and Export Map**.

**Save layout and Export Map** publishes the completed runtime world to `assets/world` and writes its diagnostics to `Plymouth_Editor/export`. Build the game again to copy the updated world into the playable bundle. Include the finished `assets/world` export when committing an updated playable map. Temporary export folders and diagnostics are ignored by Git.

The world export stores shared model libraries and compact placement records in `assets/world/chunks`. The game warms the spawn area, then reads nearby scenery packs on a worker and uploads them on the OpenGL thread. Terrain, doors, water, mill parts and lighting anchors load first. Physics collision stays loaded across the world, so travel and door state remain available while scenery streams. Loaded scenery packs stay cached for the session. The loader also accepts an existing `assets/world/world.glb` when a packed export is absent.

The world packer checks the painted grid against `assets/world/terrain.bin` and stores only its material and bounds in `core.glb`. The terrain renderer generates the surface from the height samples at load time. Keep these files together. Collision triangles use an indexed, lossless format. The player can also read older uncompressed exports.

To repack existing runtime assets after exporting standalone models, run the following from the repository root with Blender on your PATH. This updates the runtime files in place and leaves the Blender templates untouched.

```sh
blender -b --factory-startup --python-exit-code 1 -P Plymouth_Editor/scripts/optimize_assets.py -- assets
```

The packer rounds static positions to a 1/2048 m grid where safe, normals to 1/1024 and UVs to 1/8192. It skips rigged and animated geometry. When available, meshoptimizer reorders triangles and vertices offline. Set `MESHOPT_LIBRARY` to the native library path if Blender does not bundle it. The game needs no additional decoder. Repeated WebP images are shared by content hash under `assets/shared`. Rebuild the game to copy the complete asset tree.

The smithy trail reads `assets/terrain/Smithy_Trail.txt`. Each row gives an X coordinate, a Z coordinate and the worn half-width in metres. The loader uses the route to shade the ground, thin the grass and position the visible markers and verge plants. Run `Plymouth_Editor/scripts/export_smithy_trail_plants.py` in background Blender to refresh the bundled plant models from their templates. Build again to copy route or plant changes into the game bundle.

`Map_Layout.blend` is the editable map. `Templates` contains the models and their materials in `Buildings`, `Trees`, `Grass`, `Flowers` and `Props`. `World_Environment.blend` supplies the detailed terrain and static scenery during export. Keep these files and `catalog.json` together. Update the corresponding path in `catalog.json` if you move a template.

`Plymouth_Editor/Terrain_Paint.png` is the shared ground texture for roads, tracks, fields and yards. To edit it in Blender, select the terrain in `Map_Layout.blend` and use Texture Paint. Save the image with **Image > Save** before exporting the map.

The game draws the main terrain from the exported heightfield using four mesh resolutions. Nearby tiles use 2.5 m spacing, and flatter distant tiles reach 20 m spacing. Adjacent tiles share the same edge vertices. `assets/terrain/Terrain_Relief.txt` adds finer local verges and rock shelves at authored positions. Each row sets the form, X and Z, half-length, half-width, rise and bearing. The game fits those surfaces to the current export and creates PhysX collision from the same triangles.

## Ground materials and texture tiles

The renderer uses the terrain paint for the layout of roads, fields and yards. It bakes nearby 256 m ground tiles at 2048 × 2048 texels, adding world-space colour variation. Up to four tiles are cached on the GPU, with overlapping borders to blend cleanly across edges. At walking distance, GLSL blends repeating grass, packed earth, gravel and town cobbles and shades their surface relief. `basic.frag` controls the material mix and `GroundDetail.h` controls tile size and coverage.

## Procedural grass

The game reads `assets/terrain/Grass_Density.png`, a grayscale image aligned with the entire painted terrain. Use black for paths, yards and building footprints, white for full coverage, and intermediate values to thin the grass. Build again to copy the mask into the playable bundle.

The grass renderer generates repeatable patches in 16 m chunks and takes their heights and slopes from the terrain heightfield. It mixes short turf, meadow blades, swept clumps and seed heads, with taller grasses more common along the edges of grass patches. Each type transitions to a simpler mesh roughly 12–18 m from the camera. The grass thins towards 40 m, where the painted ground supplies the distant detail. `GrassRenderer.h` controls density, blade shapes and distances. `basic.vert` controls wind motion and colour.

To regenerate the mask after changing the layout or ground paint, export the map and run this from the repo root. The script uses the terrain paint, exported heights and layout footprints. It fills muted green paint more densely near clusters of buildings. Add `-- --output "path/to/preview.png"` to generate a separate image if you want to preserve hand-painted mask edits.

```powershell
& "C:\Program Files\Blender Foundation\Blender 5.1\blender.exe" --background "Plymouth_Editor/Map_Layout.blend" --python-exit-code 1 --python "Plymouth_Editor/scripts/build_grass_mask.py"
```

## Building materials

Map export uses each template's authored materials by default. The weaver's cottage and unfinished merchant house trial a small shared palette of repeating UV textures. [building_palette.py](Plymouth_Editor/scripts/building_palette.py) controls the colour swatches and tile patterns. Edit the `material_palette` entries in `catalog.json` to select which templates use them.

The earlier 4K UV trial is kept in `Plymouth_Editor/Templates/Building_Textures` as WebP atlases. To compare it with the current palette, pass `--building-atlases` to the map assembly script. The atlas must match the version of the building template. Rebuild an atlas for that comparison with this command; Blender's WebP image support is required.

```powershell
& "C:\Program Files\Blender Foundation\Blender 5.1\blender.exe" --background "Plymouth_Editor/Templates/Buildings/House_Weavers_Cottage.blend" --python-exit-code 1 --python "Plymouth_Editor/scripts/bake_building_atlas.py" -- --key House_Weavers_Cottage
```

The four construction plots use `House_Merchant_House_Under_Construction.blend`. Two are on the west approach and two are on the north road. Their placement markers are in `Map_Layout.blend`.

## Building plots

**Export Map** grades dry building plots from the current template footprints. The exporter cuts or fills a level pad, blends the edges into the surrounding terrain and seats the building on the pad. The same heights feed the visible terrain and PhysX. On steep or waterfront sites, the exporter fits a stone footing to the rotated building footprint where the support surface falls away. Sutton's shops and sheds use the quay deck, and moored boats use the tide level. The generated entry stairs stop short of the painted road lane.

The graded pads are generated on export. Edit the original terrain and placement markers in `Map_Layout.blend` as usual. To preserve the support at a particular building, set the Boolean custom property `editor_keep_foundation` on its placement marker, then export again. Regenerate the woodland cover with the new terrain heights after making changes that affect the ground.

## Water

The ocean and streams use separate material modes in `basic.frag`. The ocean combines moving waves, sky reflections and foam in the shallows. **Export Map** fits the banks along Westbrook and Eastburn and writes flow coordinates that speed up the current through narrows. The stream shader uses those coordinates and the terrain depth to show gravel in the shallows, calmer pools and foam below the waterwheels. The authored ribbons in Blender still set the route and water elevation.

## Interior fire

Export Map builds `assets/world/Interior_Fire.glb` alongside the main map. The [interior fire script](Plymouth_Editor/scripts/interior_fire.py) builds the shared iron sconce and torch mesh, finds mounting positions against the building templates, and locates the church flames using their candle materials. Its light anchors drive the nearby orange point lights in game.

## Woodland cover

The 22 editable [tree templates](Plymouth_Editor/Templates/Trees) have separate UV-mapped bark and leaf materials. Oaks have lobed leaves, willows have narrow hanging sprays, yews have needles, and other broadleaves share the hazel spray. Birches and aspens use pale bark. The map exporter varies height and width by placement and scales trunk collision with the tree. To change the proportions of the whole population, edit `tree_growth` in [editor_common.py](Plymouth_Editor/scripts/editor_common.py), export the world, and regenerate the woodland cover below.

The game loads woodland prototypes from `assets/terrain/Woodland_Cover.glb`, their transforms from `Woodland_Cover.bin` and the density mask from `Woodland_Cover.png`. Keep all three together. Curved sprays of leaves form the crowns, shrubs and ground cover around existing tree groups. Their shared texture is authored in [Hazel_Branch.png](Plymouth_Editor/Templates/Shrubs/Hazel_Branch.png) and stored as WebP. Distant canopy sprays use one quad each, with the full three curved sections retained close up. The colour and shadow passes both use its alpha channel to leave gaps between the twigs. The grass renderer uses the woodland mask to favour broad leaves on shaded ground. The original grass mask excludes paths, yards, buildings and water. The renderer draws groups of plants with instancing and culls groups outside the view.

Farther away, the renderer draws groups of trees as cutout cards from `assets/terrain/Forest_Impostor.webp`. The card is baked from the English oak template by `build_forest_impostor.py`. The scenery distance setting controls how far these cards and other scenery remain visible. The export also generates `Access_Paths.png` beside the world files to clear procedural grass from new painted approaches.

The low berry scrub points in the layout place textured shrubs in `Woodland_Cover.glb`. Their catalogue entry uses `woodland_cover_only` so the base world export skips the old solid mesh.

The map export also plants groves and scrub on eligible countryside grass. [Planting_Exclusions.json](Plymouth_Editor/Planting_Exclusions.json) lists the Hoe, the built-up Plymouth area, and the farm parcels traced from the original field meshes. Its polygons use Blender world X and Y in metres. The exporter also leaves space around buildings, enclosed farmyards, streams and paths. Edit the polygons and export again if a field or protected area changes.

[Woodland_Lanes.json](Plymouth_Editor/Woodland_Lanes.json) records selected country lanes for roadside planting. Each point gives Blender world X, Y and the half-width of the painted track in metres. Rebuild the woodland assets after editing a route. The bake samples grassy shoulders and leaves space around gates, buildings and painted building approaches.

Field walls and open gates are in **FARM FIELDS | walls and gates**. Their edges follow the source polygons used to bake the fields into `Terrain_Paint.png`. The curves in **FARM FIELDS | painted access lanes** control where dirt tracks are painted on the ground during export. Edit a curve to adjust its route, or change its `editor_field_lane_width` property to set its width in metres. The hedges are in **Inferred hedgerows | editable**, and the stone crossings are in **MAP MARKUP | stone bridges**. The hedge lines use three staggered rows on the field side where space allows. Export after editing these collections. The exporter seats hedges on the terrain and uses shorter hedge sections to join breaks between field wall ends and within the outer hedge row. It checks gates, lanes and scenery for clearance before adding those sections.

After changing tree or shrub placements or the terrain, export the map and regenerate the grass mask first. Rebuild the woodland assets from the same layout, then build the game to copy them into the bundle.

```powershell
& "C:\Program Files\Blender Foundation\Blender 5.1\blender.exe" --background "Plymouth_Editor/Map_Layout.blend" --python-exit-code 1 --python "Plymouth_Editor/scripts/build_woodland_cover.py"
```

### Brookfield pilot collection

The pilot layers heavier grass clumps at the track edge, new bramble, hawthorn and gorse bushes behind them, and a group of hazels and small hawthorn trees farther back. The reusable meshes are in `Templates/Shrubs` and `Templates/Grass`. The tree placements reuse the existing templates.

1. Open the map editor and choose **File > Append**.
2. Open `Plymouth_Editor/Brookfield_Foliage_Pilot.blend`, open **Collection**, and append **Brookfield | foliage pilot**.
3. Inspect or edit the placement points around Blender coordinates `(-560, 190)`, on the approach to Brookfield Farm. Use **Save layout and Export Map**, then build again to see the pilot in the game.

## Sunlight and shadows

The game builds a directional shadow map around the camera wherever you are on the terrain. Coverage widens in flight and the distant edge fades into the regular lighting. Opaque scenery, including moving doors, can cast shadows on terrain, buildings and grass.

Roofs and walls block the direct sun. Ambient light keeps rooms readable, and sunlight can reach the floor through open doorways when the opening faces the sun. For a lighting check, enter the Brookfield farmhouse and open and close the front door with **E**. `ShadowMap.h` sets the sun direction and coverage. `basic.frag` controls the colours of the sky fill and direct sun.

The low southwest sun gives Plymouth a late-afternoon look. The procedural sky uses the same direction as the shadow map. Visible clouds and their shadows sample the same layer 1,500 m above the map. Cloud cover dims direct sunlight on terrain, buildings and grass. In `basic.frag`, `skyColor` controls the sky gradient, `bakeCloudField` sets cloud coverage, and `cloudUV` sets the wind.

`outdoorColor` starts blending world surfaces into the horizon colour beyond 36 m. The haze is strongest along low sightlines, and the horizon warms towards the sun. The sky and haze share the same horizon colours.

## Hoe coastal stretch

In the layout Outliner, open **HOE | coastal cliffs and planting**. Select **Place | Hoe | limestone cliffs and shore shelf** to preview or open the cliff template. Edit the grass, fern, and sea thrift placement clouds in that same collection, or open their source models in `Templates/Grass` and `Templates/Flowers`. The **Hoe Coastal Overlook** is near Blender coordinates `(-195, -736)` just north of the cliff edge.

## Sutton harbour and exposed coast

Open **SUTTON | western quay and harbour** in the layout Outliner. The **Sutton Western Quay** landmark sits near Blender coordinates `(269, -134)`. The quay template contains the stonework, jetties, and town approaches. The stores, fish sheds, boats, and cargo have their own templates. **COAST | extended rock shores** contains the added sections around West Hoe, Lambhay Point, Cattedown, and Mount Batten.
