# Plymouth map source

Open **Open_Map_Editor.cmd** with Blender 5.1 installed. The **Plymouth** tab in the 3D View sidebar lets you open a selected template, preview it and edit the lightweight layout. Save individual templates before using **Save layout and Export Map**.

The export writes the textured world GLB, terrain, collision and placement metadata to `Plymouth_Editor/export`. The exporter also generates the original ambience clips. Your own game can use the exported files as needed.

`Map_Layout.blend` is the editable map. `Templates` contains the models and their materials in `Buildings`, `Trees`, `Grass`, `Flowers` and `Props`. `World_Environment.blend` supplies the detailed terrain and static scenery during export. Keep these files and `catalog.json` together. Update the corresponding path in `catalog.json` if you move a template.

`Plymouth_Editor/Terrain_Paint.png` is the shared ground texture for roads, tracks, fields and yards. To edit it in Blender, select the terrain in `Map_Layout.blend` and use Texture Paint. Save the image with **Image > Save** before exporting the map.

## Ground materials and texture tiles

The renderer uses the terrain paint for the layout of roads, fields and yards. It bakes nearby 256 m ground tiles at 2048 × 2048 texels, adding world-space colour variation. Up to four tiles are cached on the GPU, with overlapping borders to blend cleanly across edges. At walking distance, GLSL blends repeating grass, packed earth, gravel and town cobbles and shades their surface relief. `basic.frag` controls the material mix and `GroundDetail.h` controls tile size and coverage.

## Procedural grass

The game reads `Plymouth_Editor/Grass_Density.png`, a grayscale image aligned with the entire painted terrain. Use black for paths, yards and building footprints, white for full coverage, and intermediate values to thin the grass. Save mask edits and restart the game to see them.

The grass renderer generates repeatable patches in 16 m chunks and takes their heights and slopes from the terrain heightfield. It mixes short turf, meadow blades, swept clumps and seed heads, with taller grasses more common along the edges of grass patches. Each type transitions to a simpler mesh roughly 12–18 m from the camera. The grass thins towards 40 m, where the painted ground supplies the distant detail. `GrassRenderer.h` controls density, blade shapes and distances. `basic.vert` controls wind motion and colour.

To regenerate the mask after changing the layout or ground paint, export the map and run this from the repo root. The script uses the terrain paint, exported heights and layout footprints. It fills muted green paint more densely near clusters of buildings. Add `-- --output "path/to/preview.png"` to generate a separate image if you want to preserve hand-painted mask edits.

```powershell
& "C:\Program Files\Blender Foundation\Blender 5.1\blender.exe" --background "Plymouth_Editor/Map_Layout.blend" --python-exit-code 1 --python "Plymouth_Editor/scripts/build_grass_mask.py"
```

## Sunlight and shadows

The game builds a directional shadow map around the camera wherever you are on the terrain. Coverage widens in flight and the distant edge fades into the regular lighting. Opaque scenery, including moving doors, can cast shadows on terrain, buildings and grass.

Roofs and walls block the direct sun. Ambient light keeps rooms readable, and sunlight can reach the floor through open doorways when the opening faces the sun. For a lighting check, enter the Brookfield farmhouse and open and close the front door with **E**. `ShadowMap.h` sets the sun direction and coverage. `basic.frag` controls the colours of the sky fill and direct sun.

Look southwest and up to see the sun. The procedural sky uses the same direction as the shadow map. Visible clouds and their shadows sample the same layer 1,500 m above the map. Cloud cover dims direct sunlight on terrain, buildings and grass. In `basic.frag`, `skyColor` controls the sky gradient, `bakeCloudField` sets cloud coverage, and `cloudUV` sets the wind.

## Hoe coastal stretch

In the layout Outliner, open **HOE | coastal cliffs and planting**. Select **Place | Hoe | limestone cliffs and shore shelf** to preview or open the cliff template. Edit the grass, fern, and sea thrift placement clouds in that same collection, or open their source models in `Templates/Grass` and `Templates/Flowers`. The **Hoe Coastal Overlook** is near Blender coordinates `(-195, -736)` just north of the cliff edge.

## Sutton harbour and exposed coast

Open **SUTTON | western quay and harbour** in the layout Outliner. The **Sutton Western Quay** landmark sits near Blender coordinates `(269, -134)`. The quay template contains the stonework, jetties, and town approaches. The stores, fish sheds, boats, and cargo have their own templates. **COAST | extended rock shores** contains the added sections around West Hoe, Lambhay Point, Cattedown, and Mount Batten.
