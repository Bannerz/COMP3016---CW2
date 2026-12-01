# Battle for Plymouth

## Game assets and build

Edit the files in the repository's `assets` folder. It contains `ui` for menus and HUD art, `weapons` for the sword preview, `people` for character models, `shaders` for GLSL, `terrain` for the grass mask, and `world` for the generated map, collision, metadata and ambience.

Build **Debug x64** in Visual Studio. The game and its DLLs are written to `build/x64/Debug`, and the build copies new and changed assets into `build/x64/Debug/assets`. Run `Battle_For_Plymouth.exe` from that bundle. It resolves assets beside the executable, including when launched from another folder.

For a game-and-source submission, use the `assets` folder from the build output. Put it, the executable and its DLLs at the root of the submitted project so the executable and Visual Studio project share the same copy.

## Townsfolk

The townsfolk use rigs from the [CraftPix medieval people pack](https://craftpix.net/freebies/free-medieval-3d-people-low-poly-models/). The game loads the textured GLBs in `assets/people/runtime`. `Peasants.h` sets each character's model, X, Z and facing in degrees. PhysX finds the floor height and skips obstructed spots.

The townsfolk loop a standing idle with breathing, slight upper-body sway and head turns. Each placement starts at a different point in the clip. `SkeletalAnimation.h` interpolates the joint poses, and `basic.vert` uses up to four joint weights per vertex to skin both the visible character and its shadow. The shadow pass combines moving character depth with the cached scenery depth.

To change the models or animation, keep your local copy of the pack's `fbx` and `texture` folders inside `assets/people`, edit `Plymouth_Editor/scripts/export_peasants.py`, and run the Blender command below. Build again to copy the GLBs into the game bundle. Keep the original CraftPix downloads local under the [pack's license](https://craftpix.net/file-licenses/).

```powershell
& "C:\Program Files\Blender Foundation\Blender 5.1\blender.exe" --background --python-exit-code 1 --python "Plymouth_Editor/scripts/export_peasants.py"
```

## Plymouth map source

Open **Open_Map_Editor.cmd** with Blender 5.1 installed. The **Plymouth** tab in the 3D View sidebar lets you open a selected template, preview it and edit the lightweight layout. Save individual templates before using **Save layout and Export Map**.

**Save layout and Export Map** publishes the completed runtime world to `assets/world` and writes its diagnostics to `Plymouth_Editor/export`. Build the game again to copy the updated world into the playable bundle. The generated world files are ignored by Git, so export the map after a fresh checkout.

`Map_Layout.blend` is the editable map. `Templates` contains the models and their materials in `Buildings`, `Trees`, `Grass`, `Flowers` and `Props`. `World_Environment.blend` supplies the detailed terrain and static scenery during export. Keep these files and `catalog.json` together. Update the corresponding path in `catalog.json` if you move a template.

`Plymouth_Editor/Terrain_Paint.png` is the shared ground texture for roads, tracks, fields and yards. To edit it in Blender, select the terrain in `Map_Layout.blend` and use Texture Paint. Save the image with **Image > Save** before exporting the map.

## Ground materials and texture tiles

The renderer uses the terrain paint for the layout of roads, fields and yards. It bakes nearby 256 m ground tiles at 2048 × 2048 texels, adding world-space colour variation. Up to four tiles are cached on the GPU, with overlapping borders to blend cleanly across edges. At walking distance, GLSL blends repeating grass, packed earth, gravel and town cobbles and shades their surface relief. `basic.frag` controls the material mix and `GroundDetail.h` controls tile size and coverage.

## Procedural grass

The game reads `assets/terrain/Grass_Density.png`, a grayscale image aligned with the entire painted terrain. Use black for paths, yards and building footprints, white for full coverage, and intermediate values to thin the grass. Build again to copy the mask into the playable bundle.

The grass renderer generates repeatable patches in 16 m chunks and takes their heights and slopes from the terrain heightfield. It mixes short turf, meadow blades, swept clumps and seed heads, with taller grasses more common along the edges of grass patches. Each type transitions to a simpler mesh roughly 12–18 m from the camera. The grass thins towards 40 m, where the painted ground supplies the distant detail. `GrassRenderer.h` controls density, blade shapes and distances. `basic.vert` controls wind motion and colour.

To regenerate the mask after changing the layout or ground paint, export the map and run this from the repo root. The script uses the terrain paint, exported heights and layout footprints. It fills muted green paint more densely near clusters of buildings. Add `-- --output "path/to/preview.png"` to generate a separate image if you want to preserve hand-painted mask edits.

```powershell
& "C:\Program Files\Blender Foundation\Blender 5.1\blender.exe" --background "Plymouth_Editor/Map_Layout.blend" --python-exit-code 1 --python "Plymouth_Editor/scripts/build_grass_mask.py"
```

## Woodland cover

The 22 editable [tree templates](Plymouth_Editor/Templates/Trees) have separate UV-mapped bark and leaf materials. Oaks have lobed leaves, willows have narrow hanging sprays, yews have needles, and other broadleaves share the hazel spray. Birches and aspens use pale bark. The map exporter varies height and width by placement and scales trunk collision with the tree. To change the proportions of the whole population, edit `tree_growth` in [editor_common.py](Plymouth_Editor/scripts/editor_common.py), export the world, and regenerate the woodland cover below.

The game loads `assets/terrain/Woodland_Cover.glb` and `Woodland_Cover.png` alongside the world export. Curved sprays of leaves form the crowns, shrubs and ground cover around existing tree groups. Their shared texture comes from [Hazel_Branch.png](Plymouth_Editor/Templates/Shrubs/Hazel_Branch.png) and is embedded in the GLB. The colour and shadow passes both use its alpha channel to leave gaps between the twigs. The grass renderer uses the woodland mask to favour broad leaves on shaded ground. The original grass mask excludes paths, yards, buildings and water. The renderer draws groups of plants with instancing and culls groups outside the view.

The low berry scrub points in the layout place textured shrubs in `Woodland_Cover.glb`. Their catalogue entry uses `woodland_cover_only` so the base world export skips the old solid mesh.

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

Look southwest and up to see the sun. The procedural sky uses the same direction as the shadow map. Visible clouds and their shadows sample the same layer 1,500 m above the map. Cloud cover dims direct sunlight on terrain, buildings and grass. In `basic.frag`, `skyColor` controls the sky gradient, `bakeCloudField` sets cloud coverage, and `cloudUV` sets the wind.

## Hoe coastal stretch

In the layout Outliner, open **HOE | coastal cliffs and planting**. Select **Place | Hoe | limestone cliffs and shore shelf** to preview or open the cliff template. Edit the grass, fern, and sea thrift placement clouds in that same collection, or open their source models in `Templates/Grass` and `Templates/Flowers`. The **Hoe Coastal Overlook** is near Blender coordinates `(-195, -736)` just north of the cliff edge.

## Sutton harbour and exposed coast

Open **SUTTON | western quay and harbour** in the layout Outliner. The **Sutton Western Quay** landmark sits near Blender coordinates `(269, -134)`. The quay template contains the stonework, jetties, and town approaches. The stores, fish sheds, boats, and cargo have their own templates. **COAST | extended rock shores** contains the added sections around West Hoe, Lambhay Point, Cattedown, and Mount Batten.
