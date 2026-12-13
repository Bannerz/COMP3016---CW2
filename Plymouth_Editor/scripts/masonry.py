"""Build-time stone dressing: existing plinth materials, coursed bases and entry steps.
Kept out of the lightweight layout. Visual joints never become collision cracks.
"""
import bpy,math,collections
from mathutils import Vector
class Surface:
 def __init__(self):self.vertices=[];self.faces=[];self.slots=[];self.indices=[];self.uv=[]
 def quad(self,points,mat,uv=None):
  if mat not in self.slots:self.slots.append(mat)
  k=len(self.vertices);self.vertices.extend(points);self.faces.append(tuple(range(k,k+len(points))));self.indices.append(self.slots.index(mat));self.uv.extend(uv or [(0,0),(1,0),(1,1),(0,1)])
 def box(self,points,mat):
  for face in [(0,3,2,1),(4,5,6,7),(0,1,5,4),(1,2,6,5),(2,3,7,6),(3,0,4,7)]:self.quad([points[i] for i in face],mat)
 def object(self,scene,name,collision='none',bake=True,hidden=False):
  if not self.faces:return None
  me=bpy.data.meshes.new(name);me.from_pydata(self.vertices,[],self.faces)
  for mat in self.slots:me.materials.append(mat)
  for face,index in zip(me.polygons,self.indices):face.material_index=index
  uv=me.uv_layers.new(name='StoneUV')
  for i,value in enumerate(self.uv):uv.data[i].uv=value
  ob=bpy.data.objects.new(name,me);scene.collection.objects.link(ob);ob['collision_kind']=collision
  if bake:ob['replacement_source']='project-generated stone dressing';ob['asset_role']='masonry'
  ob.hide_render=hidden;return ob
def flat(name,color):
 m=bpy.data.materials.get(name)
 if not m:m=bpy.data.materials.new(name);m.diffuse_color=(*color,1);m.use_nodes=True;m.node_tree.nodes['Principled BSDF'].inputs['Base Color'].default_value=(*color,1);m.node_tree.nodes['Principled BSDF'].inputs['Roughness'].default_value=.95
 return m
def palette(template):
 parts=template['parts'];plinth=[p for p in parts if p.get('part','').startswith('02 |')];materials=[m for p in (plinth or parts) for m in p['mesh'].materials if m and any(word in m.name.lower() for word in ['stone','rubble','granite']) and not any(word in m.name.lower() for word in ['soot','mortar'])]
 return list(dict.fromkeys(materials)) or [flat('Masonry | local grey rubble',(.32,.34,.30))]
def entry_steps(scene,owners,palettes,height,road):
 groups=collections.defaultdict(list)
 for door,name,center,asset in owners:groups[door['door_group']].append((door,name))
 visuals={};collision=Surface();mortar=flat('Masonry | recessed lime mortar',(.22,.215,.19));flights=steps=pavers=shortened=side_flights=0
 restricted=[]
 for group,items in groups.items():
  doors=[item[0] for item in items];points=[door.matrix_world@Vector(p) for door in doors for p in door.bound_box];center=sum(points,Vector())/len(points);out=Vector(doors[0]['door_outward']);right=Vector((0,0,1)).cross(out);floor=float(doors[0]['entry_floor']);width=max(.85,min(4.5,max(p.dot(right) for p in points)-min(p.dot(right) for p in points)+.18));length=2.5
  def grade(run):
   return max(height(*(center+out*run+right*side*width/2)[:2]) for side in (-1,0,1))
  approach=[height(*(center+out*run+right*side*width/2)[:2]) for run in (.40,.8,1.25) for side in (-1,0,1)]
  if all(-.05<=floor-ground<=.21 for ground in approach):continue
  # Reserve the central travel lane. Sample the whole width, so a diagonal
  # doorway cannot put one edge of its flight across the street.
  route_end=8.
  for station in range(2,33):
   run=station*.25
   if any(road((center+out*run+right*side*width/2).xy)>.20 for side in (-1,-.5,0,.5,1)):
    route_end=run-.25
    break
  landing_end=min(.95,route_end)
  length=landing_end
  for station in range(math.ceil((landing_end+.30)*4),math.floor(route_end*4)+1):
   length=station*.25
   count=max(1,math.ceil(abs(floor-grade(length)-.02)/.17))
   if length-landing_end>=count*.25:break
  difference=floor-grade(length)-.02
  count=max(1,math.ceil(abs(difference)/.17))
  going=(length-landing_end)/count
  shortened+=route_end<8.
  key=(math.floor(center.x/120),math.floor(center.y/120));visual=visuals.setdefault(key,Surface());stones=palettes.get(items[0][1],palettes[None])
  def point(u,v,z):p=center+out*u+right*v;return (p.x,p.y,z)
  def slab(near,far,z):
   nonlocal pavers
   corners=[point(u,v,z) for u,v in [(near,-width/2),(far,-width/2),(far,width/2),(near,width/2)]];low=min(height(p[0],p[1]) for p in corners)-.12;low=min(low,z-.09)
   # out cross right points up: retain this winding for walkable top faces.
   ring=corners;collision.box([(p[0],p[1],low) for p in ring]+ring,mortar)
   # Wrap the same rubble as the plinth around each solid tread. Project
   # in metres so narrow risers do not stretch a complete texture vertically.
   mat=stones[0]
   visual.quad(ring,mat,[(x/2.7,y/2.7) for x,y,_ in ring])
   pavers+=1
   for a,b in zip(ring,ring[1:]+ring[:1]):
    tangent=(Vector(b)-Vector(a)).normalized()
    face=[(a[0],a[1],low),(b[0],b[1],low),b,a]
    visual.quad(face,mat,[(Vector(p).dot(tangent)/2.7,p[2]/2.7) for p in face])
  slab(-.12,landing_end,floor);flights+=1
  first_step=landing_end
  if going<.24 and abs(difference)>.24:
   # Where the street is too close, try a turn along the frontage. Keep the
   # flight in the front strip and stop at another door or the painted lane.
   options=[]
   side_width=landing_end-.12
   if side_width>=.75:
    for side in (-1,1):
     direction=right*side
     start=center+direction*width/2+out*(.12+side_width/2)
     for station in range(1,21):
      run=station*.25
      end=start+direction*run
      edge=[end+out*side_width*.5*offset for offset in (-1,0,1)]
      if any(road(p.xy)>.20 for p in edge):
       break
      if any((other-start).xy.dot(direction)>.10 and (other-end).xy.length<.85
             for door,_,_,_ in owners if door['door_group']!=group
             for other in [Vector(door['entry_outside'])]):
       break
      rise=floor-max(height(p.x,p.y) for p in edge)-.02
      risers=max(1,math.ceil(abs(rise)/.17))
      if run/risers>=.25:
       options.append((run,start,direction,rise,risers))
       break
   if options:
    length,center,out,difference,count=min(options,key=lambda item:item[0])
    right=Vector((0,0,1)).cross(out);width=side_width;first_step=0.
    going=length/count;side_flights+=1
   else:
    restricted.append({'building':items[0][1],'door':doors[0].name,'rise':round(difference,2)})
  if going>=.19:
   for i in range(count):slab(max(first_step,length-(i+1)*going),length-i*going,floor-difference+difference*(i+1)/count);steps+=1
 collision_ob=collision.object(scene,'Entry approaches | stone stair collision',collision='triangles',bake=False,hidden=True)
 # Collision-only objects are normally excluded; the exporter explicitly gathers this mesh.
 if collision_ob:
  collision_ob['collision_only']=True;collision_ob['entry_step_collision']=True
 for key,surface in visuals.items():surface.object(scene,'Entry masonry | stone steps and flagstones '+str(key))
 return {'entrances':flights,'steps':steps,'flagstones':pavers,'max_riser':.17,
         'road_limited':shortened,'turned_flights':side_flights,'tight_doorways':restricted,
         'collision':'continuous closed step meshes; cosmetic joints excluded'}
