# Plymouth map source

Open **Open_Map_Editor.cmd** with Blender 5.1 installed. The **Plymouth** tab in the 3D View sidebar lets you open a selected template, preview it and edit the lightweight layout. Save individual templates before using **Save layout and Export Map**.

The export writes the textured world GLB, terrain, collision and placement metadata to `Plymouth_Editor/export`. The exporter also generates the original ambience clips. Your own game can use the exported files as needed.

`Map_Layout.blend` is the editable map. `Templates` contains the models and their materials in `Buildings`, `Trees`, `Grass`, `Flowers` and `Props`. `World_Environment.blend` supplies the detailed terrain and static scenery during export. Keep these files and `catalog.json` together. Update the corresponding path in `catalog.json` if you move a template.

`Plymouth_Editor/Terrain_Paint.png` is the shared ground texture for roads, tracks, fields and yards. To edit it in Blender, select the terrain in `Map_Layout.blend` and use Texture Paint. Save the image with **Image > Save** before exporting the map.

## Hoe coastal stretch

In the layout Outliner, open **HOE | coastal cliffs and planting**. Select **Place | Hoe | limestone cliffs and shore shelf** to preview or open the cliff template. Edit the grass, fern, and sea thrift placement clouds in that same collection, or open their source models in `Templates/Grass` and `Templates/Flowers`. The **Hoe Coastal Overlook** is near Blender coordinates `(-195, -736)` just north of the cliff edge.

## Sutton harbour and exposed coast

Open **SUTTON | western quay and harbour** in the layout Outliner. The **Sutton Western Quay** landmark sits near Blender coordinates `(269, -134)`. The quay template contains the stonework, jetties, and town approaches. The stores, fish sheds, boats, and cargo have their own templates. **COAST | extended rock shores** contains the added sections around West Hoe, Lambhay Point, Cattedown, and Mount Batten.
