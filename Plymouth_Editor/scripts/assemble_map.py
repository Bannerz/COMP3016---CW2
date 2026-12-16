"""Build a temporary detailed scene from the saved light layout and saved templates.
Never saves over authoring files. Run with Blender --background Map_Layout.blend.
"""
import bpy,os,sys,json,argparse,hashlib,runpy,collections
from pathlib import Path
from shutil import copy2
from tempfile import TemporaryDirectory
from mathutils import Matrix,Vector,Euler
from mathutils.bvhtree import BVHTree
HERE=os.path.dirname(os.path.abspath(__file__));sys.path.insert(0,HERE)
from editor_common import *
from export_progress import report_progress
from interior_fire import export_fire
from bake_building_atlas import apply_building_atlas
from building_palette import apply_building_palette
from masonry import palette,entry_steps
from site_plinth import plinth_profile,dress_footing
from terrain_grading import TerrainGrade
from terrain_variation import sculpt
from landscape_polish import add_greenery, clear_existing_field_lanes, grass_pixels, ground_woody_plants, mask_sampler, place_watermills, plant_open_countryside, streams_in
from paint_access_paths import paint_access_paths
from field_hedges import add_field_hedges
from field_crops import building_clearances, export_field_crops
from wildflowers import plant_wildflowers
from site_seating import harbour_surfaces, quay_sites, seat_sites
from stream_channels import fit_cleft, fit_stream
parser=argparse.ArgumentParser();parser.add_argument('--output',required=True);parser.add_argument('--inspect-only',action='store_true');parser.add_argument('--physics-only',action='store_true');parser.add_argument('--catalog')
parser.add_argument('--publish-world',type=Path,help='Publish the finished runtime world to this folder')
parser.add_argument('--fire-only',type=Path,help='Rebuild just the Interior_Fire.glb asset at this path')
parser.add_argument('--building-atlases',action='store_true',help='Use the archived 4K atlas trial for comparison')
args=parser.parse_args(sys.argv[sys.argv.index('--')+1:] if '--' in sys.argv else [])
if args.publish_world and (args.inspect_only or args.physics_only or args.fire_only):
 parser.error('--publish-world requires a complete export')
if args.fire_only and (args.inspect_only or args.physics_only):
 parser.error('--fire-only cannot be combined with another partial export')
ROOT=os.path.dirname(HERE);output=os.path.abspath(args.output);os.makedirs(output,exist_ok=True)
catalog_path=os.path.abspath(args.catalog or os.path.join(ROOT,'catalog.json'));catalog=json.load(open(catalog_path));base=os.path.dirname(catalog_path)
report_progress(3, 'Reading layout and placements')
layout=bpy.context.scene
assert layout.get('editor_schema')==1,'Open Map_Layout.blend, not the legacy detailed scene'
terrain=next(o for o in layout.objects if o.get('editor_terrain'))
n=int(terrain['editor_grid_size']);assert len(terrain.data.vertices)==n*n,'Terrain topology changed: undo subdivision/deletion; edit heights only'
assert terrain.data.attributes.get('BaselineHeight'),'Terrain baseline attribute is missing'
assert terrain.matrix_world==Matrix.Identity(4),'Keep the terrain object transform unchanged; edit heights in Edit/Sculpt Mode'
editor_min_x=float(terrain['editor_min']);editor_min_y=float(terrain.get('editor_min_y',editor_min_x))
editor_step=float(terrain['editor_step'])
editor_vertices=[v.co.copy() for v in terrain.data.vertices]
editor_heights=[p.z for p in editor_vertices]
misaligned=any(abs(p.x-(editor_min_x+(i%n)*editor_step))>=.005 or
               abs(p.y-(editor_min_y+(i//n)*editor_step))>=.005 for i,p in enumerate(editor_vertices))
if misaligned:
 # Sculpt brushes may also move vertices sideways. Sample the sculpted surface
 # onto the fixed heightfield grid before calculating the Z edits.
 surface=BVHTree.FromPolygons(editor_vertices,[tuple(face.vertices) for face in terrain.data.polygons])
 ceiling=max(editor_heights)+10
 down=Vector((0,0,-1))
 for i,original in enumerate(editor_vertices):
  x=editor_min_x+(i%n)*editor_step;y=editor_min_y+(i//n)*editor_step
  point,_,_,_=surface.ray_cast(Vector((x,y,ceiling)),down)
  if point is not None:editor_heights[i]=point.z
 print('Resampled sculpted terrain onto the export grid',flush=True)
baseline=terrain.data.attributes['BaselineHeight'].data
editor_deltas=[height-baseline[i].value for i,height in enumerate(editor_heights)]
delta_active=any(abs(value)>1e-5 for value in editor_deltas)
def delta(x,y):
 if not delta_active:return 0.
 u=max(0,min(n-1.00001,(x-editor_min_x)/editor_step));v=max(0,min(n-1.00001,(y-editor_min_y)/editor_step))
 i=int(u);j=int(v);a=u-i;b=v-j;k=j*n+i
 return (editor_deltas[k]*(1-a)+editor_deltas[k+1]*a)*(1-b)+(editor_deltas[k+n]*(1-a)+editor_deltas[k+n+1]*a)*b
records=[];seen_ids=set();seen_names=set()
# Blender may enumerate a newly linked duplicate before the original marker.
# Reserve original IDs/names before iteration so copies cannot steal its doors.
marker_groups=collections.defaultdict(list)
for ob in layout.objects:
 if ob.get('template_id') and not ob.get('placement_cloud') and not ob.get('editor_preview') and ob.get('editor_enabled',True):marker_groups[ob.get('placement_id',identity(ob.name))].append(ob)
marker_keepers={token:sorted(group,key=lambda o:(o.name!='Place | '+o.get('source_name',''),o.name))[0] for token,group in marker_groups.items()}
def record(key,token,name,matrix,values):
 assert key in catalog['assets'],'Unknown template '+key
 suffix=0;original=token
 while token in seen_ids:suffix+=1;token=identity(original+'|copy|'+str(suffix))
 seen_ids.add(token)
 if name in seen_names:name=name+' | copy '+token
 seen_names.add(name)
 matrix=matrix.copy();p=matrix.translation;matrix.translation.z+=delta(p.x,p.y)
 if catalog['assets'][key]['kind']=='tree':
  width,height=tree_growth(key,p.x,p.y)
  matrix=matrix@Matrix.Diagonal(Vector((width,width,height,1.)))
 records.append({'template':key,'id':token,'name':name,'matrix':matrix,'props':values})
for ob in layout.objects:
 if not ob.get('editor_enabled',True) or ob.get('editor_preview'):continue
 key=ob.get('template_id')
 if not key:continue
 if ob.get('placement_cloud'):
  mesh=ob.data;stored=json.loads(ob['placement_records']);attrs=mesh.attributes
  assert all(attrs.get(k) for k in ['PlacementId','PlacementScale','PlacementRotation']),'Missing point attributes on '+ob.name
  for i,v in enumerate(mesh.vertices):
   index=attrs['PlacementId'].data[i].value;old=stored[index-1] if 0<index<=len(stored) else {}
   scale=Vector(attrs['PlacementScale'].data[i].vector);rotation=Euler(attrs['PlacementRotation'].data[i].vector)
   assert min(scale)>0,'Point scale must be positive: '+ob.name
   m=ob.matrix_world@Matrix.LocRotScale(v.co,rotation.to_quaternion(),scale)
   record(key,old.get('id',identity(ob.name+'|'+str(i))),old.get('source_name',key+' | '+str(i)),m,old.get('props',{}))
 else:
  token=ob.get('placement_id',identity(ob.name));name=ob.get('source_name',ob.name)
  if marker_keepers[token]!=ob:token=identity(token+'|marker|'+ob.name);name=name+' | copy '+token
  values=json.loads(ob.get('placement_props','{}'))
  if ob.get('editor_keep_foundation'):values['editor_keep_foundation']=True
  record(key,token,name,ob.matrix_world,values)
ground={o['editor_environment_id']:o for o in layout.objects if o.get('editor_geometry') and o.get('editor_enabled',True)}
markers=[]
for ob in layout.objects:
 if ob.get('game_marker_type') and ob.get('editor_enabled',True):
  m=ob.matrix_world.copy();p=m.translation;m.translation.z+=delta(p.x,p.y);markers.append((ob.name,m,props(ob)))
world=bpy.data.scenes.new('PLYMOUTH | assembled for export');bpy.context.window.scene=world
def collection(name):
 c=world.collection.children.get(name)
 if not c:c=bpy.data.collections.new(name);world.collection.children.link(c)
 return c
def link(ob,col):col.objects.link(ob);return ob
def mesh_from(obj,graph):
 if obj.modifiers or obj.type!='MESH':return bpy.data.meshes.new_from_object(obj.evaluated_get(graph),preserve_all_data_layers=True,depsgraph=graph)
 return obj.data
def deform(ob,height_offset):
 if ob.type!='MESH':return
 inv=ob.matrix_world.inverted()
 for v in ob.data.vertices:
  p=ob.matrix_world@v.co;p.z+=height_offset(p.x,p.y);v.co=inv@p
def append_scene(path,asset_key=None):
 with bpy.data.libraries.load(path,link=False) as (src,dst):
  assert src.scenes,'No scene found in '+path
  dst.scenes=list(src.scenes)
 if asset_key:
  matches=[s for s in dst.scenes if any(o.get('editor_asset_key')==asset_key for o in s.objects)]
  assert matches,'ASSET_ROOT is missing in '+path
  return matches[0]
 return next((s for s in dst.scenes if any(o.get('editor_source_name') for o in s.objects)),dst.scenes[0])
report_progress(8, 'Loading the detailed environment')
environment=append_scene(os.path.join(base,catalog['environment_file']))
terrain_source=next(o for o in environment.objects if o.get('editor_source_name',o.name)==TERRAIN_NAME)
fine_terrain=terrain_source.copy();fine_terrain.data=terrain_source.data.copy()
fine_terrain.parent=None;fine_terrain.matrix_world=terrain_source.matrix_world.copy();fine_terrain.name=TERRAIN_NAME
fine_terrain['export_terrain']=True
link(fine_terrain,collection('Terrain'))
if delta_active:deform(fine_terrain,delta)
templates={};template_report={}
template_keys = sorted({record['template'] for record in records})
fire_keys = {key for key in template_keys if catalog['assets'][key]['kind'] in ('house', 'church', 'trade')}
if args.fire_only:
 template_keys = sorted(fire_keys | (set(template_keys) & {'Harbour_Sutton_Quay'}))
for template_number, key in enumerate(template_keys, 1):
 report_progress(12 + 24 * (template_number - 1) / len(template_keys),
                 f'Loading template {template_number}/{len(template_keys)}')
 entry=catalog['assets'][key];path=os.path.join(base,entry['file']);asset_scene=append_scene(path,key);bpy.context.window.scene=asset_scene;asset_scene.view_layers[0].update();graph=bpy.context.evaluated_depsgraph_get()
 col=next((c for c in asset_scene.collection.children_recursive if c.name==entry['collection'] or c.name.startswith(entry['collection']+'.')),None)
 assert col,'Keep the ASSET collection in '+path
 parts=[];bounds_points=[];parts_bounds=[];root=next((o for o in col.all_objects if o.get('editor_asset_key')==key),None)
 assert root,'ASSET_ROOT is missing in '+path
 for source in template_objects(col):
  if source.hide_render or source.get('editor_exclude'):continue
  evaluated=source.evaluated_get(graph);m=evaluated.matrix_world.copy()
  box=[m@Vector(p) for p in evaluated.bound_box];bounds_points.extend(box)
  # Keep editable shrub placements and their bounds. Woodland_Cover.glb supplies their leaves.
  if entry.get('woodland_cover_only'):continue
  mesh=mesh_from(source,graph);values=props(source)
  if source.get('editor_use_terrain_paint'):
   mesh=mesh.copy()
   mesh.materials.clear()
   mesh.materials.append(fine_terrain.data.materials[0])
  # Newly added objects work without custom properties; unique names identify parts.
  part=values.get('source_part',values.get('editor_part_id',source.name));values['source_part']=part
  if entry['kind'] in ('house','church','trade') and part not in ('Waterwheel_and_axle','Wind_Sails_and_shaft'):
   parts_bounds.append(box)
  door=bool(source.get('interactive_door') or source.get('editor_role')=='door')
  parts.append({'mesh':mesh,'matrix':m,'props':values,'part':part,'door':door,
                'asset_bounds':box if door else None})
 assert bounds_points,'No visible geometry in '+path
 # Use exact edited geometry for shared static interior collision, including modifiers.
 collision=None
 if not args.fire_only and entry['kind'] in ['house','church']:
  verts=[];faces=[]
  for part in parts:
   if part['door'] or part['props'].get('editor_collision')=='none':continue
   me=part['mesh'];offset=len(verts);verts.extend([part['matrix']@v.co for v in me.vertices]);faces.extend([tuple(offset+i for i in p.vertices) for p in me.polygons])
  collision=bpy.data.meshes.new('Shared interior | '+key);collision.from_pydata(verts,[],faces)
 bounds=[[min(p[i] for p in bounds_points) for i in range(3)],[max(p[i] for p in bounds_points) for i in range(3)]]
 footprint_base=min((p.z for box in parts_bounds for p in box),default=bounds[0][2])
 ground_parts=[p for box in parts_bounds if min(p.z for p in box)<=footprint_base+.40 for p in box]
 footprint=[bounds[0].copy(),bounds[1].copy()]
 footprint[0][2]=footprint_base
 mill_floor=next((p for p in parts if p['part']=='Floor'),None) if key=='Trade_Watermill' else None
 if mill_floor:
  # The flume and stone bearing extend below and beside the building. Use
  # the floor slab to define the masonry under the mill, clear of the wheel.
  floor_points=[mill_floor['matrix']@v.co for v in mill_floor['mesh'].vertices]
  footprint=[[extreme(p[axis] for p in floor_points) for axis in range(3)] for extreme in (min,max)]
 elif ground_parts:
  for axis in (0,1):
   low,high=min(p[axis] for p in ground_parts),max(p[axis] for p in ground_parts)
   if high-low >= .55*(bounds[1][axis]-bounds[0][axis]):
    footprint[0][axis],footprint[1][axis]=low,high
 source_hash=hashlib.sha256(Path(path).read_bytes()).hexdigest()
 has_atlas=False
 if not (args.fire_only or args.physics_only):
  if args.building_atlases:
   has_atlas=apply_building_atlas(key,source_hash,parts,Path(base)/'Templates/Building_Textures')
  else:
   apply_building_palette(parts,entry.get('material_palette'))
 stones=palette({'parts':parts}) if entry['kind'] in ('house','church','trade') and not args.fire_only else []
 plinth=plinth_profile(parts,footprint,key) if entry['kind'] in ('house','church','trade') else {}
 if stones and plinth:stones=[next(iter(plinth.values()))[1]]
 templates[key]={'plinth':plinth,'entry':entry,'parts':parts,'collision':collision,'root_props':props(root),'path':path,
                 'bounds':bounds,'footprint':footprint,'stones':stones}
 template_report[key]={'instances':sum(r['template']==key for r in records),'parts':len(parts),'vertices':sum(len(p['mesh'].vertices) for p in parts),'sha256':source_hash,'collision_vertices':len(collision.vertices) if collision else 0,'building_atlas':has_atlas,'material_palette':None if args.building_atlases else entry.get('material_palette')}
 print('ASSEMBLE_TEMPLATE',key,template_report[key]['instances'],flush=True)
report_progress(35, 'Grading building plots and approaches')
bpy.context.window.scene=world
terrain_grade=TerrainGrade(fine_terrain)
streams=streams_in(layout)
mill_moves=place_watermills(records,streams,terrain_grade)
deck,sea_level=harbour_surfaces(records,templates,layout)
deck_sites=quay_sites(records,templates,deck)
graded,grading_report=terrain_grade.apply(records,templates,deck_sites)
grading_report['relief']=sculpt(terrain_grade,streams,records,templates,Path(ROOT))
terrain_grade.grade_quay(records,templates)
print('LAND_RELIEF',grading_report['relief'],flush=True)
print('TERRAIN_GRADING', grading_report['buildings'], 'graded buildings,',
      len(grading_report['retained_sites']), 'retained sites', flush=True)
for r in records:
 if r['id'] in graded or catalog['assets'][r['template']]['kind'] not in ('tree','detail','prop'):continue
 p=r['matrix'].translation
 if abs(p.z-terrain_grade.original_height(p.x,p.y))<=1.0:
  p.z+=terrain_grade.offset(p.x,p.y);r['matrix'].translation=p
for _,m,_ in markers:
 p=m.translation;p.z+=terrain_grade.offset(p.x,p.y);m.translation=p
terrain_surface=BVHTree.FromObject(fine_terrain,bpy.context.evaluated_depsgraph_get())
terrain_ray_top=float(terrain_grade.heights.max())+5.0
footings,seating_report,walking_surface=seat_sites(records,templates,graded,deck_sites,terrain_grade,terrain_surface,deck,sea_level)
print('SITE_SEATING', len(seating_report['buildings']), 'buildings,',len(footings),'footings,',
      len(seating_report['boats']),'boats',flush=True)
if args.fire_only:
 export_fire(args.fire_only.resolve(), {key: templates[key] for key in fire_keys}, records)
 sys.exit(0)
cleared_field_lanes=clear_existing_field_lanes(records,templates,layout)
grounded=ground_woody_plants(records,templates,terrain_surface,terrain_ray_top)
grass=grass_pixels(Path(ROOT).parent/'assets/terrain/Grass_Density.png')
greenery=add_greenery(records,templates,terrain_grade,layout,streams,grass)
greenery['field_lane_vegetation_removed']=cleared_field_lanes
report_progress(36, 'Placing meshes in the map')
bpy.context.window.scene=world;placed=collection('Template placements');owners=[];report_placements=[]
devon_wall=bpy.data.materials.new('Devon field bank | hand-laid stone')
devon_wall.diffuse_color=(.31,.28,.22,1.)
stream_report={}
for source in environment.objects:
 if source==terrain_source:continue
 name=source.get('editor_source_name',source.name);support=source.get('editor_support_owner')
 cols=json.loads(source.get('editor_source_collections','["Environment"]'))
 # Rebuild from the current lower walls, dropping obsolete layout supports.
 if support:continue
 preview=ground.get(source.get('editor_environment_id'))
 if not preview:continue
 ob=preview.copy();ob.data=preview.data.copy();ob.parent=None;ob.matrix_world=preview.matrix_world.copy()
 setprops(ob,props(source))
 if hasattr(ob.data,'materials'):
  ob.data.materials.clear()
  for material in source.data.materials:ob.data.materials.append(material)
 if delta_active and not any(word in name.lower() for word in ('water |','ebb water')):deform(ob,delta)
 if any(word in name.lower() for word in ('dry stone field wall','fence','enclosure')):
  deform(ob,terrain_grade.offset)
 if ob.type=='MESH' and any(word in name.lower() for word in (
   'dry stone field wall','west and north enclosure','southern enclosure left','southern enclosure right')):
  ob.data.materials.clear();ob.data.materials.append(devon_wall)
 ob.name=name;link(ob,collection(cols[0] if cols else 'Environment'))
 if name.startswith(('Broken rock at North ridge cleft', 'Broken rock at Westwood')):
  fit_cleft(ob,terrain_grade.height)
 if name.endswith(' | artistic stream') and ob.type=='MESH':
  stream_report[name]=fit_stream(ob,collection('Stream banks'),terrain_grade.height,sea_level)
print('STREAM_CHANNELS',stream_report,flush=True)
markup=collection('Map markup | walls and bridges')
for authored in layout.objects:
 if not authored.get('editor_annotated_geometry') or not authored.get('editor_enabled',True):continue
 ob=authored.copy();ob.data=authored.data.copy();ob.parent=None;ob.matrix_world=authored.matrix_world.copy()
 if 'bridge' not in ob.name.lower():deform(ob,terrain_grade.offset)
 link(ob,markup)
def place_record(r):
 template=templates[r['template']];entry=template['entry'];kind=entry['kind'];m=r['matrix'];name=r['name']
 root=link(bpy.data.objects.new(name+' | placement',None),placed);root.matrix_world=m;setprops(root,r['props']);root['editor_placement_id']=r['id']
 if template['root_props'].get('editor_stair_route'):
  route=json.loads(template['root_props']['editor_stair_route']);root['game_stair_route']=json.dumps([list(m@Vector(p)) for p in route]);root['game_stair_asset']=r['template'];root['game_stair_owner']=name;root['game_stair_width']=float(template['root_props'].get('editor_stair_width',1.))*m.to_scale().x
 # Old per-mesh properties must not turn the placement Empty into a door/landmark twice.
 for k in ['interactive_door','door_id','door_group']:
  if k in root:del root[k]
 body_seen=False;door_count=0
 for part in template['parts']:
  body_name=name if not body_seen and not part['door'] else name+' | '+part['part']
  if not part['door']:body_seen=True
  ob=link(bpy.data.objects.new(body_name,part['mesh']),placed);ob.parent=root;ob.matrix_parent_inverse=Matrix.Identity(4);ob.matrix_basis=part['matrix'];setprops(ob,part['props']);ob['replacement_source']=template['path'];ob['asset_role']=kind
  for k in ['game_landmark_name','game_landmark_kind']:
   if k in ob:del ob[k]
  if kind in ['house','church']:ob['collision_kind']='none'
  if kind=='tree':
   scale=m.to_scale();ob['tree_collision_radius']=float(template['root_props'].get('trunk_radius',.2))*max(abs(scale.x),abs(scale.y));ob['tree_collision_height']=min(5.,max(1.,(entry['bounds'][1][2]-entry['bounds'][0][2])*abs(scale.z)*.6))
  if kind=='detail':ob['collision_kind']='none'
  if part['door']:
   ob['collision_kind']='none';owners.append((ob,name,m.translation.copy(),entry['entry_asset']));door_count+=1
  elif kind=='trade' and ob.get('collision_kind') not in ['none','well']:ob['collision_kind']='triangles'
  if part['part'] in ('Waterwheel_and_axle','Wind_Sails_and_shaft'):
   ob['collision_kind']='none'
 if template['collision']:
  ob=link(bpy.data.objects.new('Interior | '+r['id'],template['collision']),placed);ob.matrix_world=m;ob.hide_render=True;ob['collision_kind']='instanced';ob['collision_only']=True
 report_placements.append({'id':r['id'],'name':name,'template':r['template'],'position':list(m.translation),'doors':door_count,'render_parts':len(template['parts'])})
for r in records:
 place_record(r)
for name,m,values in markers:
 ob=link(bpy.data.objects.new(name,None),collection('Gameplay markers'));ob.matrix_world=m;setprops(ob,values)
world.view_layers[0].update()
fine_height=walking_surface
report_progress(46, 'Preparing doors and stonework')
verts,faces,groups=annotate_doors(world,owners,fine_height)
# Seat landings on the same triangle split as the game, including any
# neighbouring entrance affected by a shared uphill corner.
from threshold_clearance import fit_landings
fine_height=fit_landings(terrain_grade,owners,deck)
path_mask=Path(output)/'Access_Paths.png'
report_progress(47, 'Painting building approaches')
path_report,approaches=paint_access_paths(fine_terrain,terrain_grade,records,templates,owners,
                                        None if args.inspect_only or args.physics_only else path_mask,layout)
print('ACCESS_PATHS',path_report['connected'],'connected,',len(path_report['local_approaches']),
      'local approaches,',len(path_report['unresolved']),'unresolved',flush=True)
report_progress(48, 'Planting countryside woodland and scrub')
existing_placements=len(records)
greenery.update(plant_open_countryside(records,templates,terrain_grade,layout,streams,grass,approaches,
                                       Path(ROOT)/'Planting_Exclusions.json'))
new_placements=records[existing_placements:]
new_grounded=ground_woody_plants(new_placements,templates,terrain_surface,terrain_ray_top)
for kind in grounded:
 greenery[f'grounded_{kind}']=grounded[kind]+new_grounded[kind]
for r in new_placements:
 place_record(r)
world.view_layers[0].update()
print('LANDSCAPE_POLISH',greenery,mill_moves,flush=True)
palettes={None:templates['House_Gabled_Artisan_House']['stones']}
for r in records:
 template=templates[r['template']]
 if template['stones']:
  palettes[r['id']]=template['stones'];palettes[r['name']]=template['stones']
 if r['id'] in footings:
  rim,bottom=footings[r['id']]
  footing=bpy.data.meshes.new('Fitted site footing')
  footing.from_pydata([(p.x,p.y,bottom) for p in rim]+rim,[],
    [(3,2,1,0),(4,5,6,7),(0,1,5,4),(1,2,6,5),(2,3,7,6),(3,0,4,7)])
  ob=link(bpy.data.objects.new('Fitted foundation | '+r['name'],footing),collection('Site footings'))
  ob['editor_support_owner']=r['id']
  dress_footing(ob,r,template)
masonry_report={'foundations':{'foundations':len(footings),'collision':'closed fitted plinths'},
                'entrances':entry_steps(world,owners,palettes,fine_height,
                                       mask_sampler(terrain_grade,grass_pixels(Path(ROOT)/'Boundary_Roads.png')))}
report_progress(52, 'Fitting field hedgerows')
world.view_layers[0].update()
painted_routes=grass_pixels(Path(ROOT)/'Painted_Routes.png')
hedge_report=add_field_hedges(world,fine_terrain,terrain_grade,terrain_surface,
                             painted_routes,approaches,
                             owners,Path(ROOT).parent/'assets/terrain/Woodland_Cover.glb',layout)
report_progress(54, 'Planting wildflowers and tree-root grass')
flower_start=len(records)
greenery['wildflowers'],greenery['root_cover']=plant_wildflowers(records,templates,terrain_grade,layout,streams,grass,
                                         painted_routes,approaches,hedge_report,Path(ROOT)/'Planting_Exclusions.json')
for r in records[flower_start:]:
 place_record(r)
world.view_layers[0].update()
del approaches,terrain_surface,grass,painted_routes
print('WILDFLOWERS',greenery['wildflowers'],flush=True)
print('TREE_ROOT_COVER',greenery['root_cover'],flush=True)
print('FIELD_HEDGES',{k:v for k,v in hedge_report.items() if k!='placements'},flush=True)
report={'schema':1,'layout':bpy.data.filepath,'templates':template_report,'placements':report_placements,'doors':len(owners),'entry_groups':groups,'terrain_deformed':delta_active,'markers':[{'name':name,'position':list(m.translation)} for name,m,v in markers], 'door_positions':[{'id':ob['door_id'],'owner':name,'position':list(ob.matrix_world.translation)} for ob,name,center,asset in owners], 'supports':[{'owner':o['editor_support_owner'],'matrix':matrows(o.matrix_world)} for o in world.objects if o.get('editor_support_owner')]}
report['masonry']=masonry_report
report['terrain_grading']=grading_report
report['site_seating']=seating_report
report['streams']=stream_report
report['landscape_polish']={**greenery,'field_hedges':hedge_report['sections'],'aligned_watermills':mill_moves}
report['field_hedges']=hedge_report
report['access_paths']=path_report
json.dump(report,open(os.path.join(output,'editor_build.json'),'w'),indent=2)
print('ASSEMBLY_COMPLETE',len(records),'placements',len(owners),'doors',groups,'entries',flush=True)
if args.inspect_only:
 report_progress(99, 'Assembly inspection complete')
elif args.publish_world:
 destination=args.publish_world.resolve()
 destination.parent.mkdir(parents=True,exist_ok=True)
 with TemporaryDirectory(prefix='.world-export-',dir=destination.parent) as job:
  temporary=Path(job)
  staged=temporary/'world'
  staged.mkdir()
  copy2(path_mask,staged/path_mask.name)
  copy2(Path(ROOT)/'Boundary_Roads.png',staged/'Boundary_Roads.png')
  export_field_crops(staged/'Field_Plots.bin', Path(ROOT)/'Planting_Exclusions.json',
                     Path(ROOT)/'Boundary_Roads.png', path_mask, building_clearances(report_placements, catalog['assets']))
  os.environ['PLYMOUTH_EXPORT_DIR']=str(staged)
  os.environ['PLYMOUTH_EXPORT_REPORTS']=output
  os.environ['PLYMOUTH_EXPORT_AUDIO']=str(staged/'audio')
  runpy.run_path(os.path.join(HERE,'export_world.py'),run_name='__main__')
  export_fire(staged/'Interior_Fire.glb', {key:templates[key] for key in sorted(fire_keys)}, records)

  required=('chunks/index.bin','chunks/core.glb','world.json','terrain.bin','colliders.bin','interiors.bin','Interior_Fire.glb','Field_Plots.bin')
  if not all((staged/name).is_file() and (staged/name).stat().st_size for name in required):
   raise RuntimeError('The runtime world export is incomplete')
  report_progress(99, 'Publishing game assets')

  # Carry over files placed here by the developer alongside the generated world.
  for original in destination.rglob('*'):
   if original.is_file():
    relative=original.relative_to(destination)
    if relative.parts[0] in ('chunks','world.glb','world_intermediate.glb'):continue
    carried=staged/relative
    if not carried.exists():
     carried.parent.mkdir(parents=True,exist_ok=True)
     copy2(original,carried)
  previous=temporary.with_name(temporary.name+'-previous')
  if destination.exists():destination.rename(previous)
  try:
   staged.rename(destination)
  except OSError:
   if previous.exists():previous.rename(destination)
   raise
  if previous.exists():previous.rename(temporary/'previous')
  print('PUBLISHED_GAME_WORLD',destination,flush=True)
else:
 os.environ['PLYMOUTH_EXPORT_DIR']=output
 if args.physics_only:os.environ['PLYMOUTH_PHYSICS_ONLY']='1'
 runpy.run_path(os.path.join(HERE,'export_world.py'),run_name='__main__')
 if not args.physics_only:
  export_field_crops(Path(output)/'Field_Plots.bin', Path(ROOT)/'Planting_Exclusions.json',
                     Path(ROOT)/'Boundary_Roads.png', path_mask, building_clearances(report_placements, catalog['assets']))
  export_fire(Path(output)/'Interior_Fire.glb', {key:templates[key] for key in sorted(fire_keys)}, records)
