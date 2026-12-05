"""Replace a flower template's mesh with crossed quads using the packed wildflower atlas."""

import json
import math
from pathlib import Path
import sys

import bpy


SPECIES = {
    'Detail_Wildflower_patch_shared_0': ('Oxeye daisy', .47),
    'Detail_Wildflower_patch_shared_1': ('Meadow buttercup', .34),
    'Detail_Wildflower_patch_shared_2': ('Common poppy', .47),
    'Detail_Wildflower_patch_shared_3': ('Foxglove', .82),
    'Coast_Flower_Thrift': ('Sea thrift', .25),
}


def main():
    key, source, target = sys.argv[sys.argv.index('--')+1:]
    image_path, target = Path(source).resolve(), Path(target).resolve()
    species, height = SPECIES[key]
    tile = json.loads(image_path.with_suffix('.json').read_text(encoding='utf-8'))[species]
    root = next(obj for obj in bpy.context.scene.objects if obj.get('editor_asset_key')==key)
    body, = [obj for obj in root.children_recursive if obj.type=='MESH' and not obj.hide_render]
    mesh = bpy.data.meshes.new(species+' | crossed planes')
    vertices, faces = [], []
    placements = ((-.21,-.11,.94,.1),(.21,.13,1.,.5),(-.05,.29,.68,1.1))
    if species == 'Foxglove':
        placements = ((-.17,-.07,1.,.2),(.23,.10,.73,.7))
    for x,y,scale,yaw in placements:
        top=height*scale
        half=top*tile['aspect']*.5
        for angle in (yaw,yaw+math.pi*.5):
            dx,dy=math.cos(angle)*half,math.sin(angle)*half
            vertex=len(vertices)
            vertices.extend(((x-dx,y-dy,-.025),(x+dx,y+dy,-.025),
                             (x+dx,y+dy,top),(x-dx,y-dy,top)))
            faces.append(tuple(range(vertex,vertex+4)))
    mesh.from_pydata(vertices,[],faces)
    mesh.update()
    u0,v0,u1,v1=tile['uv']
    uv=mesh.uv_layers.new(name='Wildflower atlas')
    for index, face in enumerate(mesh.polygons):
        a,b=(u0,u1) if index % 2==0 else (u1,u0)
        for loop,point in zip(face.loop_indices,((a,v0),(b,v0),(b,v1),(a,v1))):
            uv.data[loop].uv=point

    mat=bpy.data.materials.new('Wildflower cutout | atlas')
    mat.use_nodes=True
    mat.use_backface_culling=False
    nodes=mat.node_tree.nodes
    shader=nodes.get('Principled BSDF')
    shader.inputs['Roughness'].default_value=.94
    texture=nodes.new('ShaderNodeTexImage')
    texture.image=bpy.data.images.load(str(image_path))
    texture.image.pack()
    texture.extension='CLIP'
    mat.node_tree.links.new(texture.outputs['Color'],shader.inputs['Base Color'])
    mat.node_tree.links.new(texture.outputs['Alpha'],shader.inputs['Alpha'])
    mesh.materials.append(mat)
    old_mesh=body.data
    body.data=mesh
    if old_mesh.users==0:
        bpy.data.meshes.remove(old_mesh)
    body['wildflower_species']=species
    body['collision_kind']='none'
    bpy.ops.wm.save_as_mainfile(filepath=str(target),relative_remap=False)
    print('WILDFLOWER',species,len(mesh.polygons)*2,'triangles',flush=True)


if __name__=='__main__':
    main()
