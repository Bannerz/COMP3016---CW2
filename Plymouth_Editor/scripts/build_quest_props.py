"""Run with Blender --background --python build_quest_props.py. One vertex-coloured mesh per clue."""
from pathlib import Path
from math import pi, sin, cos
import bpy
import bmesh
from mathutils import Matrix, Vector

out = Path(__file__).resolve().parents[2] / 'assets/objects/quests'
out.mkdir(parents=True, exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
oak, dark, iron, brass = '87532e', '412716', '484545', 'd9a544'
linen, paper, red, ink = 'c7ae7e', 'efdbac', 'a1251b', '40251e'
blue, rope = '355569', 'af834e'
mesh = bmesh.new()
col = mesh.loops.layers.color.new('Colour')


def part(vertices, pos, size, colour, turn=0, tilt=0):
    rot = Matrix.Rotation(turn, 3, 'Z') @ Matrix.Rotation(tilt, 3, 'Y')
    for v in vertices:
        v.co = rot @ Vector([a*b for a,b in zip(v.co,size)]) + Vector(pos)
    rgb = [int(colour[i:i+2],16)/255 for i in (0,2,4)]
    for face in {f for v in vertices for f in v.link_faces}:
        if len(vertices)>60:
            face.smooth=True
        for loop in face.loops:
            loop[col] = (*rgb,1)


def box(pos, size, colour, turn=0, tilt=0):
    part(bmesh.ops.create_cube(mesh,size=1)['verts'],pos,size,colour,turn,tilt)


def oval(pos, size, colour, turn=0, tilt=0):
    part(bmesh.ops.create_uvsphere(mesh,u_segments=12,v_segments=8,radius=.5)['verts'],
         pos,size,colour,turn,tilt)


def drum(pos, radius, height, colour, top=1, tilt=0):
    part(bmesh.ops.create_cone(mesh,cap_ends=True,segments=14,radius1=radius,
        radius2=radius*top,depth=height)['verts'],pos,(1,1,1),colour,0,tilt)


def save(name):
    global mesh, col
    data=bpy.data.meshes.new(name)
    mesh.to_mesh(data)
    mesh.free()
    obj=bpy.data.objects.new(name,data)
    bpy.context.collection.objects.link(obj)
    obj.select_set(True)
    bpy.context.view_layer.objects.active=obj
    bpy.ops.export_scene.gltf(filepath=str(out/(name+'.glb')),use_selection=True,
        export_materials='NONE',export_vertex_color='ACTIVE',export_animations=False)
    bpy.data.objects.remove(obj,do_unlink=True)
    mesh=bmesh.new()
    col=mesh.loops.layers.color.new('Colour')


def note(z, seal=True):
    box((0,0,z+.009),(.43,.3,.018),paper)
    for i in range(6 if seal else 0):
        box((-.04,.10-i*.034,z+.019),(.23+.045*sin(i*4),.006,.002),ink)
    if seal:
        box((.129,0,z+.02),(.045,.303,.004),red)
        drum((.129,-.05,z+.03),.046,.019,red)
        drum((.129,-.05,z+.041),.025,.004,brass)


def crate():
    box((0,0,.23),(.85,.52,.46),dark)
    for j in range(5):
        box((0,0,.05+j*.09),(.87,.54,.084),oak if j%2 else '724226')
    for x in (-.31,.31):
        box((x,0,.24),(.055,.57,.48),iron)
        for side in (-1,1):
            for z in (.06,.39):
                oval((x,.287*side,z),(.027,.014,.027),brass)
    box((0,0,.48),(.91,.57,.055),dark)


crate()
note(.509)
for x in (-.32,.32):
    drum((x,0,.59),.078,.16,iron)
    drum((x,0,.676),.08,.016,brass)
save('Stores')
crate()
box((0,.256,.74),(.92,.067,.49),oak)
for x in (-.31,.31):
    box((x,.256,.74),(.053,.09,.49),iron)
for i in range(3):
    box((-.19+.13*i,-.12,.517),(.056,.34,.016),red)
box((.065,-.299,.434),(.12,.03,.16),brass,0,.6)
drum((.31,0,.595),.061,.17,'bfc3bf',1.55)
drum((.31,0,.683),.079,.005,'605849')
for z in (.575,.716,.857):
    box((0,.219,z),(.891,.007,.009),dark)
save('ParishChest')
for i in range(5):
    oval((.08*cos(i*1.3),.06*sin(i*1.3),.017),(.19,.12,.032),red,i)
drum((0,0,.034),.084,.026,'bd3521')
for a in (-.5,.5):
    box((0,0,.05),(.113,.013,.009),brass,a)
box((.17,.1,.013),(.38,.041,.018),red,.44)
save('Wax')
note(.012)
box((0,0,.009),(.49,.36,.018),dark)
save('Letters')
oval((0,0,.20),(.83,.65,.55),'77766a')
for x in (-.087,0,.087):
    box((x,0,.473),(.049,.15,.02),brass,-x*3)
box((0,-.08,.472),(.24,.038,.027),brass)
save('Crown')
oval((0,0,.047),(.53,.37,.11),dark)
for i in range(10):
    x,y=.13*cos(2*i),.096*sin(2*i)
    drum((x,y,.107+.004*i),.05,.012,'c8d2cf')
    drum((x,y,.114+.004*i),.029,.005,'8a9695')
save('Silver')
for i in range(4):
    box((0,.03*i,.052+i*.097),(1.45,.225,.093),oak if i%2 else dark,.22*i-.3)
for x in (-.42,.42):
    box((x,.04,.406),(.046,.49,.031),rope)
save('Boards')
oval((0,0,.35),(.57,.49,.8),linen)
drum((0,0,.716),.084,.19,linen,1.55)
drum((0,0,.68),.11,.049,dark)
oval((.22,0,.026),(.77,.51,.059),paper)
for i in range(5):
    box((.06*i-.145,-.239,.38+i*.026),(.063,.022,.014),dark,.7)
drum((0,0,.814),.114,.008,'80522e')
save('Sack')
for i in range(7):
    oval((.09*cos(i*2),.19*sin(i*2),.013),(.16,.25,.022),'eee1c3',i)
save('Flour')
for i in range(13):
    a=i*.48
    box((.21*cos(a),.16*sin(a),.03+i*.004),(.122,.038,.04),rope,a+pi/2)
oval((.19,-.21,.074),(.17,.39,.14),dark,.38)
drum((.14,-.1,.116),.084,.11,oak)
drum((.14,-.1,.175),.066,.012,ink)
save('Shoe')
box((0,0,.155),(.69,.44,.3),blue)
for i in (-1,1):
    box((.205*i,0,.16),(.041,.47,.32),rope)
box((0,0,.16),(.714,.05,.33),rope)
for a in (-.54,.54):
    oval((0,0,.344),(.166,.052,.026),rope,a)
save('Parcel')
oval((0,0,.09),(.91,1.38,.21),'593622')
box((0,.57,.41),(.115,.1,.84),'685138')
box((0,.57,.62),(.51,.11,.082),oak)
for i in range(8):
    x,y=.14*sin(i*4),.079*cos(i*4)
    box((x,y,.195),(.025,.43,.023),'426134',x)
    oval((x,.17+y,.227),(.092,.092,.085),red if i%2 else paper)
save('Grave')
for i in range(3):
    drum((0,.17*i-.17,.155),.148,.86,blue if i==1 else linen,1,pi/2)
    for x in (-.26,.26):
        drum((x,.17*i-.17,.155),.154,.046,rope,1,pi/2)
save('Bedding')
for i in range(6):
    oval((.13*sin(i),.1*cos(i),.053),(.21,.18,.12),'f5e8cd')
save('Wool')
for i in (-1,1):
    oval((i*.027,0,.014),(.041,.117,.02),dark,.15*i)
save('Hoof')
for y in (-.074,.074):
    oval((0,y,.012),(.15,.126,.02),dark)
save('Print')
for i in range(2):
    box((i*.09,0,.71),(.1,.11,1.42),oak,0,.08*i)
for z in (1.14,1.28):
    box((.04,0,z),(.72,.13,.117),dark)
box((.04,-.072,1.21),(.25,.02,.225),red)
for a in (-.74,.74):
    box((.04,-.086,1.21),(.22,.015,.026),paper,a)
save('Post')

# Field clues are raised on cut wood so the grass cards don't conceal them.
drum((0,0,.2),.31,.4,dark,.88)
drum((0,0,.407),.275,.017,oak)
note(.416,False)
for i in range(10):
    box((-.17+i*.029,.055*cos(i*.52),.438),(.025,.009,.004),ink,-.67*sin(i*.52))
for x,y in [(-.14,-.086),(-.087,-.073),(-.046,-.106),(.05,.084),(.011,.106)]:
    for a in (-.57,.57):
        box((x,y,.438),(.033,.006,.004),ink,a)
for a in (-.7,.7):
    box((.13,-.04,.44),(.12,.019,.006),red,a)
save('Map')
drum((0,0,.17),.27,.34,dark)
drum((0,0,.346),.274,.017,oak)
note(.355)
save('Roll')
for x in (-.205,.205):
    for y in (-.115,.115):
        drum((x,y,.205),.047,.38,dark,1.25)
        drum((x,y,.042),.054,.08,ink)
oval((0,0,.488),(.79,.45,.51),'e6d9ba')
for i in range(8):
    oval((.245*cos(.785*i),.119*sin(.785*i),.606),(.33,.27,.30),'e4d6b6')
oval((.376,0,.54),(.239,.245,.36),'554437',0,-.55)
for sign in (-1,1):
    oval((.39,.113*sign,.579),(.039,.032,.039),ink)
    oval((.305,.161*sign,.632),(.109,.161,.063),dark,.3*sign)
oval((-.37,0,.47),(.158,.151,.24),linen)
save('Ewe')

chestnut='894727'
oval((0,0,1.17),(1.74,.658,.766),chestnut)
for side in (-1,1):
    for end in (-1,1):
        x,y=end*.59,side*.199
        oval((x,y,1.09),(.457,.317,.88),chestnut)
        drum((x,y,.762),.082,.495,chestnut,1.55,end*.13)
        oval((x-.035*end,y,.529),(.172,.149,.179),dark)
        drum((x,y,.322),.063,.455,dark,1.05,-end*.13)
        oval((x+.034,y,.074),(.206,.152,.148),ink)
oval((.698,0,1.573),(.502,.458,1.116),chestnut,0,.48)
oval((.534,0,1.678),(.178,.243,1.014),dark,0,.48)
oval((1.038,0,1.909),(.342,.353,.732),chestnut,0,-.731)
oval((1.241,0,1.69),(.242,.286,.254),dark)
for side in (-1,1):
    oval((.861,side*.105,2.172),(.087,.089,.248),dark,0,.222)
    oval((1.085,side*.163,1.979),(.072,.052,.063),ink)
    box((1.054,side*.167,1.876),(.46,.026,.039),rope,0,.731)
    drum((1.171,.167*side,1.768),.041,.026,brass,1,pi/2)
oval((-.872,0,.922),(.286,.249,1.182),dark,0,.209)
save('Mare')

# Churchyard plots face east in game. The head of each plot is local +Y.
stone, edge, shade = '89867b', 'aba594', '575850'
for kind in ('ChurchCross', 'ChurchSlab', 'ChurchWood'):
    if kind == 'ChurchSlab':
        box((0,0,.042),(.83,1.8,.15),shade)
        box((0,0,.13),(.77,1.74,.068),stone)
        box((0,0,.17),(.09,1.43,.025),edge)
        box((0,.35,.17),(.54,.1,.027),edge)
        for y in (-.7,.7):
            for x in (-.3,.3):
                drum((x,y,.168),.033,.018,shade)
    else:
        oval((0,0,.016),(.85,1.75,.23),'626239' if kind=='ChurchCross' else '736642')
        if kind == 'ChurchCross':
            box((0,.67,.07),(.61,.46,.21),shade)
            box((0,.67,.216),(.5,.37,.09),edge)
            box((0,.67,.64),(.16,.16,.76),stone)
            box((0,.67,.794),(.56,.17,.147),stone)
            for y in (.577,.763):
                box((0,y,.67),(.052,.03,.62),edge)
                box((0,y,.794),(.46,.032,.04),edge)
        else:
            box((0,.67,.375),(.093,.094,.89),'604632')
            box((0,.61,.586),(.49,.064,.094),'805a38',0,.043)
            for z in (.563,.61):
                oval((0,.573,z),(.021,.016,.021),iron)
    save(kind)

# Three-metre runs of dressed coping over staggered rubble courses.
box((0,0,.25),(2.99,.34,.65),shade)
for row in range(3):
    widths = [.6]*5 if row!=1 else [.3,.6,.6,.6,.6,.3]
    x=-1.5
    for i,w in enumerate(widths):
        box((x+w/2,0,.09+.19*row),(w-.012,.37,.177),
            [stone,'77756b','888477','737368'][(i+row*3)%4])
        x+=w
for x in (-1,0,1):
    box((x,0,.61),(.989,.432,.104),edge)
save('ChurchWall')


# Upright memorials. Follow the same profile around the back bevel, rim
# and recessed panel. The west end of the grave is local +Y.
def carving(outline, centre, layers):
    def face(points, colour):
        f = mesh.faces.new(points)
        rgb = [int(colour[i:i+2], 16)/255 for i in (0, 2, 4)]
        for loop in f.loops:
            loop[col] = (*rgb, 1)

    previous = []
    for y, scale, colour in layers:
        ring = [mesh.verts.new((x*scale, y, centre+(z-centre)*scale)) for x,z in outline]
        if not previous:
            face(ring[::-1], colour)
        else:
            for i in range(len(ring)):
                face([previous[i-1], previous[i], ring[i], ring[i-1]], colour)
        previous = ring
    face(previous, layers[-1][2])


def headstone(name, crown, base, light, panel, emblem, centre):
    oval((0,0,.016),(.88,1.73,.22),'67613f')
    box((0,.67,.043),(.78,.39,.17),shade)
    box((0,.67,.156),(.71,.32,.065),base)
    outline = [(-.315,.14),(.315,.14)] + crown
    carving(outline,.53,[(.764,.955,base),(.745,1,light),(.595,1,base),
                          (.574,.95,light),(.574,.84,base),(.599,.78,shade),
                          (.599,.75,panel)])
    carving(emblem,centre,[(.604,1,shade),(.58,1,base),(.57,.91,light)])
    bmesh.ops.recalc_face_normals(mesh,faces=list(mesh.faces))
    save(name)


# Round limestone arch with a flared cross.
arm = [(-.033,.042),(-.065,.18),(.065,.18),(.033,.042)]
cross = [(x*cos(a)+z*sin(a),.652+z*cos(a)-x*sin(a))
         for a in (0,pi/2,pi,3*pi/2) for x,z in arm]
headstone('HeadstoneRound',
          [(.315*cos(i*pi/12),.76+.315*sin(i*pi/12)) for i in range(13)],
          '938b77','c2b79e','716958',cross,.652)

# A pointed arch with three lobes cut into the relief.
lancet = [(.315,.76),(.29,.865),(.23,.977),(.14,1.075),(0,1.19)]
trefoil = []
for lobe in range(3):
    a = pi/2 + lobe*2*pi/3
    for i in range(12):
        b = a + (i-6)*pi/9
        trefoil.append((.098*(cos(a)+cos(b)), .68+.098*(sin(a)+sin(b))))
headstone('HeadstoneGothic',lancet+[(-x,z) for x,z in lancet[-2::-1]],
          '747b7b','acb3ad','51595b',trefoil,.68)

# A shouldered tablet with an eight-pointed star.
shoulder = [(.315,.72),(.27,.765),(.19,.765),(.15,.88),(.09,.94),(0,.966)]
star = [(r*cos(i*pi/8),.556+r*sin(i*pi/8))
        for i,r in enumerate([.19,.078,.148,.078]*4)]
headstone('HeadstoneStar',shoulder+[(-x,z) for x,z in shoulder[-2::-1]],
          '897a66','bbab8b','685b4a',star,.556)

# Local +X points towards the destination. The game supplies a readable label.
box((0,0,1.07),(.15,.15,2.24),dark)
box((0,0,.15),(.23,.23,.36),shade)
box((0,0,2.17),(.21,.21,.085),oak)
for y in (-.1,.1):
    box((.28,y,1.91),(1.18,.055,.235),oak)
    box((.875,y,1.91),(.18,.054,.18),oak,0,pi/4)
    box((.37,1.3*y,1.91),(.77,.012,.024),paper)
    for side in (-1,1):
        box((.7,1.3*y,1.91+.04*side),(.154,.014,.027),paper,0,side*.58)
    for z in (1.85,1.97):
        oval((0,1.3*y,z),(.035,.02,.035),iron)
save('Fingerpost')
