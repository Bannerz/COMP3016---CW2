#version 410 core

in vec3 vPosition;
out vec4 fragColor;

in vec2 vUV;
uniform sampler2D uBaseColor;
uniform bool uUseTexture;
uniform bool uHeldFist;
uniform bool uHeldShield;

in vec3 vMapColor;
in vec4 vHandSurface;
in float vBloodAlpha;
uniform bool uBloodPass;
uniform int uFlamePass;
in vec3 vSurfaceNormal;
uniform bool uMapPreview;
uniform bool uGrassPass;
uniform bool uCropPass;
uniform float uCropDistance;
uniform bool uFieldPlotsReady;
uniform sampler2D uFieldMask;
uniform sampler1D uFieldPlots;
uniform bool uSmithyTrailReady;
uniform sampler2D uSmithyTrail;
uniform vec4 uSmithyTrailRegion;
uniform bool uWoodlandInstances;
uniform bool uBranchCutout;
uniform sampler2D uBranchTexture;
uniform bool uShadowPass;
uniform bool uOcclusionPass;
uniform bool uSkyPass;
uniform bool uCloudBakePass;
uniform float uSkyTime;
uniform sampler2D uCloudField;
uniform sampler2D uWaterTerrain;
uniform vec4 uWaterTerrainRegion;
uniform bool uWaterTerrainReady;
uniform int uStreamWheelCount;
uniform vec2 uStreamWheels[4];
uniform int uGroundBakePass;
uniform int uGroundMaterial;
uniform bool uGroundDetailReady;
uniform sampler2DArray uGroundMaterials;
uniform sampler2DArray uGroundTiles;
uniform int uGroundTileMask;
uniform vec2 uGroundTileSize;
uniform vec2 uGroundBakeOrigin;
uniform vec4 uGroundPaintRegion;
uniform bool uSunShadows;
uniform sampler2DShadow uShadowDepth;
uniform bool uFarSunShadows;
uniform sampler2DShadow uFarShadowDepth;
uniform mat4 uFarLightViewProjection;
uniform float uFarShadowWorldTexel;
uniform sampler2DShadow uSkyOcclusionDepth;
uniform mat4 uSkyOcclusionClip;
uniform float uSkyOcclusionStrength;
uniform mat4 uLightViewProjection;
uniform float uShadowWorldTexel;
uniform vec3 uSunDirection;
uniform vec3 uMapTint;
uniform bool uInteractable;
uniform int uMapTextureMode;
uniform mat4 uToMinster;
uniform int uFireCount;
uniform vec4 uFirePositions[24]; // xyz centre, w radius
uniform vec4 uFireDirections[24]; // xyz inward wall direction in local units, w distance fade
uniform float uFireStrengths[24];
uniform vec3 uMapEye;

const int UV_TEXTURE = 1;
const int PROJECTED_TEXTURE = 2;
const int CANVAS = 3;
const int THATCH = 4;
const int PAINTED_GROUND = 5;
const int TERRAIN_RELIEF = 21;
const int MINSTER_GLASS = 22;
const int WINDOW_GLASS = 23;
const int STILL_WATER = 24;
const int LIMESTONE = 6;
const int COASTAL_FOLIAGE = 7;
const int TREE_LEAVES = 8;
const int TREE_BARK = 9;
const int OCEAN = 12;
const int STREAM = 13;
const int FOREST_CARD = 14;
const int DEVON_BANK = 15;
const int GRASS_CLUMP = 16;
const int SHRUB_FOLIAGE = 17;
const int STREAM_BANK = 18;
const int FIRE_AUTHORED = 19;
const int BUSH_CARD = 20;
const float TREE_ALPHA_CUTOFF = 0.32;
const float CLOUD_HEIGHT = 1500.0;
const float CLOUD_PERIOD = 24.0;
const float CLOUD_SUNLIGHT = 0.66;

// OpenGL decodes sRGB albedo samples to linear. Convert the lit result for the display.
vec3 displayColor(vec3 linearColor)
{
    vec3 c = clamp(linearColor, 0.0, 1.0);
    return mix(1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, 12.92 * c,
               lessThanEqual(c, vec3(0.0031308)));
}

vec3 horizonLight(vec3 ray)
{
    float sunward = smoothstep(0.05, 0.96, dot(ray, uSunDirection));
    return mix(vec3(0.42, 0.49, 0.55), vec3(0.69, 0.55, 0.39), sunward);
}

vec4 outdoorColor(vec3 surface)
{
    vec3 ray = vPosition - uMapEye;
    float depth = length(ray);
    const float clearRange = 36.0;
    if (depth <= clearRange) return vec4(surface, 1);

    // Sample air density halfway along the sightline. Low valleys hold more haze,
    // while a distant ridge or a high flight view retains some contrast.
    float altitude = max(0.5 * (vPosition.y + uMapEye.y), 0.0);
    float density = 0.00035 + 0.00128 * exp2(-altitude / 100.0);
    float mist = 1.0 - exp2(-(depth - clearRange) * density);
    vec3 air = displayColor(horizonLight(ray / depth));
    return vec4(mix(surface, air, mist), 1);
}

float projectedDetail(vec3 normal)
{
    // Blend three planar samples so unwrapped walls, steps and roofs have no
    // stretched sides. World coordinates keep the pattern the same size across assets.
    vec3 p = vPosition * 0.65;
    vec3 weights = pow(abs(normal), vec3(6.0));
    weights /= max(dot(weights, vec3(1.0)), 0.0001);
    vec3 color = texture(uBaseColor, p.zy).rgb * weights.x
               + texture(uBaseColor, p.xz).rgb * weights.y
               + texture(uBaseColor, p.xy).rgb * weights.z;
    float lightness = sqrt(dot(color, vec3(0.2126, 0.7152, 0.0722)));
    return 0.62 + 0.76 * lightness;
}

float fibreDetail(vec3 normal, bool thatch)
{
    vec2 p = abs(normal.y) > 0.65 ? vPosition.xz :
        (abs(normal.x) > abs(normal.z) ? vPosition.zy : vPosition.xy);
    vec2 frequency = thatch ? vec2(145.0, 18.0) : vec2(125.0);
    // Fade out threads once they are too small to resolve at this distance.
    vec2 visible = 1.0 - smoothstep(vec2(1.0), vec2(3.14), fwidth(p) * frequency);
    float weft = sin(p.y * frequency.y);
    float warp = sin(p.x * frequency.x + (thatch ? weft * 0.45 : 0.0));
    return 1.0 + warp * visible.x * 0.13 + weft * visible.y * 0.06;
}

float groundRandom(vec2 cell)
{
    vec3 p = fract(vec3(cell.xyx) * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z);
}

float blendNoise(vec2 f, vec2 lower, vec2 upper)
{
    f = f * f * (3.0 - 2.0 * f);
    return mix(
        mix(groundRandom(lower), groundRandom(vec2(upper.x, lower.y)), f.x),
        mix(groundRandom(vec2(lower.x, upper.y)), groundRandom(upper), f.x), f.y);
}

float groundNoise(vec2 position)
{
    vec2 cell = floor(position);
    return blendNoise(fract(position), cell, cell + 1.0);
}

vec3 devonCoping(vec2 position, float pixelWidth)
{
    // Use a horizontal projection so joints don't turn into stripes on the wall top.
    vec2 p = position * 3.1;
    vec2 warped = p + 0.23 * vec2(groundNoise(p * 1.4), groundNoise(p * 1.4 + 23.0));
    vec2 cell = floor(warped);
    vec2 local = fract(warped);
    float nearest = 4.0;
    float next = 4.0;
    float tone = 0.5;
    for (int z = -1; z <= 1; ++z) {
        for (int x = -1; x <= 1; ++x) {
            vec2 offset = vec2(x, z);
            vec2 key = cell + offset;
            vec2 centre = 0.17 + 0.66 * vec2(groundRandom(key + 13.0), groundRandom(key + 41.0));
            vec2 delta = local - offset - centre;
            float distance = dot(delta, delta);
            if (distance < nearest) {
                next = nearest;
                nearest = distance;
                tone = groundRandom(key + 7.0);
            } else {
                next = min(next, distance);
            }
        }
    }
    float edge = sqrt(next) - sqrt(nearest);
    float visible = 1.0 - smoothstep(0.20, 0.85, pixelWidth);
    float joint = (1.0 - smoothstep(0.018, 0.09 + pixelWidth * 0.35, edge)) * visible;
    vec3 stone = mix(vec3(0.17, 0.159, 0.136), vec3(0.37, 0.350, 0.304),
        mix(0.5, tone, visible));
    stone *= 0.81 + 0.29 * groundNoise(position * 16.0) + 0.12 * groundNoise(position * 37.0);
    float moss = smoothstep(0.55, 0.78, groundNoise(position * 1.7)) * (0.15 + 0.53 * joint);
    stone = mix(stone, vec3(0.078, 0.105, 0.044), moss);
    return mix(stone, vec3(0.082, 0.073, 0.056), joint * 0.64);
}

// Uneven courses of local rubble. Use metres in world space so the stone size
// stays consistent across separately streamed wall sections and gate posts.
vec3 fieldStone(vec3 p, vec3 n)
{
    float coping = smoothstep(.47, .91, n.y);
    vec2 face = vec2(abs(n.x) > abs(n.z) ? p.z : p.x, p.y);
    vec2 uv = mix(face, p.xz, step(.83, n.y));
    vec2 dx = dFdx(uv), dy = dFdy(uv);
    float footprint = max(length(dx), length(dy));
    float detail = 1.0 - smoothstep(.034, .22, footprint);
    vec3 rock = vec3(.46);
    if (uGroundDetailReady && detail > 0.0)
        rock = textureGrad(uGroundMaterials, vec3(uv * .64, 4), dx * .64, dy * .64).rgb;
    float grain = dot(rock, vec3(.27,.61,.12));
    float weather = groundNoise(p.xz * .68 + p.y * .47);
    vec3 stone = vec3(.205,.198,.176);
    if (detail > 0.0 && coping < 1.0) {
        // Warp the bed joints, then change length and stagger on each course.
        float course = face.y * 4.7 + .49 * groundNoise(face * 1.37)
                     + .17 * groundNoise(face * 6.7) + .21 * grain;
        float row = floor(course);
        float stagger = groundRandom(vec2(row,3.0));
        float u = face.x * (1.69 + 1.29 * stagger) + 5.7 * stagger;
        u += .38 * groundNoise(vec2(face.x * 1.95, row))
           + .14 * groundNoise(face * 9.5);
        vec2 cell = vec2(floor(u), row);
        vec2 local = fract(vec2(u,course));
        vec2 edge = min(local,1.0-local) * vec2(2.0,1.0);
        float chip = groundNoise(face * 24.0);
        float seam = min(min(edge.x,edge.y), .71*(edge.x+edge.y)-.055) + .051*(chip-.5);
        float joint = 1.0 - smoothstep(.018,.091+footprint*.55,seam);
        float lip = 1.0 - smoothstep(.055,.18,seam);
        float tint = groundRandom(cell + 19.0);
        vec3 slab = mix(vec3(.115,.126,.135),vec3(.313,.274,.212),tint);
        slab *= .86 + .29*groundRandom(cell) + .33*(chip-.5);
        slab *= 1.0 + lip*(local.y-.48)*.83;
        vec3 mortar = mix(vec3(.039,.033,.025),vec3(.087,.092,.052),weather);
        stone = mix(stone, mix(slab, mortar, joint), detail);
    }
    if (coping > 0.0)
        stone = mix(stone,devonCoping(p.xz,footprint*3.1),coping);
    // Break up the colour with real rock grain and sheltered patches of lichen.
    stone *= mix(vec3(1), .46 + 1.33*rock, detail);
    float moss = smoothstep(.57,.79,weather + .34*(grain-.44));
    return mix(stone,vec3(.092,.116,.048)*(.65+grain),moss*(.34+.36*coping));
}

float materialNoise(vec2 uv, float cells)
{
    vec2 p = uv * cells;
    vec2 cell = floor(p);
    return blendNoise(fract(p), mod(cell, cells), mod(cell + 1.0, cells));
}

vec2 gravelPebble(vec2 uv)
{
    const float cells = 35.0;
    vec2 p = uv * cells;
    vec2 cell = floor(p);
    float closest = 4.0;
    float shade = 0.5;
    for (int z = -1; z <= 1; ++z) {
        for (int x = -1; x <= 1; ++x) {
            vec2 offset = vec2(x, z);
            vec2 key = mod(cell + offset, cells);
            vec2 centre = 0.22 + 0.56 * vec2(groundRandom(key + 19.0), groundRandom(key + 57.0));
            vec2 delta = fract(p) - offset - centre;
            float value = groundRandom(key + 3.0);
            float distance = length(delta * vec2(0.85 + 0.35 * value, 1.09)) / (0.74 + 0.38 * value);
            if (distance < closest) {
                closest = distance;
                shade = value;
            }
        }
    }
    return vec2(1.0 - smoothstep(0.18, 0.45, closest), shade);
}

// Each material supplies a colour modulation and a small surface relief.
vec2 groundMaterialPattern(vec2 uv, int material)
{
    float grain = materialNoise(uv + 0.279, 120.0);
    float coarse = materialNoise(uv, 24.0);
    if (material == 0) {
        float moss = smoothstep(0.28, 0.67, 0.54 * coarse + 0.46 * materialNoise(uv, 67.0));
        return vec2(0.26 + 0.49 * moss + 0.13 * grain, 0.26 * moss + 0.18 * grain);
    }
    if (material == 1) {
        float grit = materialNoise(uv + 0.134, 49.0);
        return vec2(0.25 + 0.23 * coarse + 0.22 * grit + 0.16 * grain, 0.15 * grit + 0.15 * grain);
    }
    if (material == 2) {
        vec2 pebble = gravelPebble(uv);
        return vec2(mix(0.25 + 0.12 * grain, 0.48 + 0.33 * pebble.y + 0.13 * grain, pebble.x),
            pebble.x * (0.40 + 0.17 * pebble.y) + 0.11 * grain);
    }

    if (material == 4) return vec2(.16 + .48 * coarse + .24 * grain, coarse);

    // Staggered weathered setts with uneven corners and dark joints.
    vec2 cells = vec2(12.0, 16.0);
    vec2 p = uv * cells;
    vec2 uneven = vec2(materialNoise(uv, 12.0), materialNoise(uv + 0.37, 16.0)) - 0.5;
    p += uneven * 0.27;
    float row = floor(p.y);
    float stagger = 0.5 * mod(row, 2.0) + 0.27 * (groundRandom(vec2(mod(row, cells.y), 24.0)) - 0.5);
    p.x += stagger;
    vec2 key = mod(floor(p), cells);
    float variation = groundRandom(key + 28.0);
    vec2 local = fract(p) - 0.5;
    local.x += 0.08 * (variation - 0.5) + 0.045 * (coarse - 0.5);
    local.y += 0.07 * (groundRandom(key + 6.0) - 0.5);
    vec2 outline = vec2(0.29, 0.29) + 0.054 * vec2(variation, groundRandom(key + 66.0));
    vec2 corner = max(vec2(0.0), abs(local) - outline);
    float chips = (materialNoise(uv + 0.112, 68.0) - 0.5) * 0.078;
    float pavement = 1.0 - smoothstep(0.071, 0.151, length(corner) + chips);
    float stone = 0.50 + 0.27 * variation + 0.14 * grain + 0.08 * coarse;
    return vec2(mix(0.18 + 0.16 * grain, stone, pavement),
        pavement * (0.40 + 0.15 * variation) + 0.08 * grain);
}

// Store square-root albedo and a height proxy in one mipmapped RGBA8 layer.
// The image sampler decodes sRGB. The fallback uses the same packing.
vec4 bakeGroundMaterial(vec2 uv)
{
    if (uGroundBakePass == 1) {
        vec2 pattern = groundMaterialPattern(uv, uGroundMaterial);
        const vec3 base[5] = vec3[5](vec3(.078,.14,.033), vec3(.18,.104,.055),
                                     vec3(.22,.169,.12), vec3(.15,.138,.122), vec3(.19,.18,.16));
        return vec4(sqrt(base[uGroundMaterial] * (.48 + pattern.x)), pattern.y);
    }
    vec3 albedo = textureLod(uBaseColor, uv, 0.0).rgb;
    float value = dot(albedo, vec3(.2126, .7152, .0722));
    // Soften the ochre of the soil and bring the turf towards the blade colours.
    albedo = mix(albedo, vec3(value), uGroundMaterial == 1 ? .35 : .14);
    if (uGroundMaterial == 0) albedo *= vec3(1.04, 1.14, 1.12);
    if (uGroundMaterial == 3) {
        // Join the first and last course with a narrow weathered mortar joint.
        albedo *= vec3(.88, 1.0, 1.12) * mix(.55, 1.0, smoothstep(0.0, .005, min(uv.y, 1.0-uv.y)));
        value = dot(albedo, vec3(.2126, .7152, .0722));
    }
    float height = sqrt(value);
    if (uGroundMaterial == 3) height = smoothstep(.15, .46, height);
    return vec4(sqrt(albedo), height);
}

vec4 groundMaterialWeights(vec3 paint, vec2 ground)
{
    float grass = smoothstep(0.010, 0.039, paint.g - paint.r)
        * smoothstep(0.015, 0.044, paint.g - paint.b);
    float road = smoothstep(0.009, 0.026, paint.r - paint.g)
        * smoothstep(0.012, 0.046, paint.r - paint.b);
    float streets = 1.0 - smoothstep(106.0, 346.0, length(ground - vec2(-77.0, 141.0)));
    float harbour = 1.0 - smoothstep(53.0, 153.0, length(ground - vec2(244.0, 146.0)));
    float cobbles = road * max(streets, harbour) * (1.0 - grass);
    float gravel = 0.59 * road * (1.0 - grass - cobbles);
    return vec4(grass, max(0.0, 1.0 - grass - gravel - cobbles), gravel, cobbles);
}

vec3 bakeGroundTile(vec2 uv)
{
    float tileSize = uGroundTileSize.x;
    float apron = uGroundTileSize.y;
    vec2 ground = uGroundBakeOrigin + uv * (tileSize + 2.0 * apron) - apron;
    vec2 regionUV = (ground - uGroundPaintRegion.xy) * uGroundPaintRegion.zw;
    vec2 halfTexel = 0.5 / vec2(textureSize(uBaseColor, 0));
    vec3 paint = textureLod(uBaseColor, clamp(regionUV, halfTexel, 1.0 - halfTexel), 0.0).rgb;

    // World-space weathering spans the tile edges and adds new colour detail between old paint texels.
    float broad = groundNoise(ground * 0.21);
    vec2 warp = vec2(broad, groundNoise(ground * 0.21 + 42.0)) - 0.5;
    float patches = groundNoise(ground * 0.97 + 0.78 * warp);
    float grain = groundNoise(ground * 3.15 + 19.0);
    vec4 materials = groundMaterialWeights(paint, ground);
    float damp = smoothstep(0.33, 0.7, 0.54 * broad + 0.46 * patches);
    float variation = 1.0 + 0.21 * (broad - 0.5) + 0.34 * (patches - 0.5)
        + 0.17 * (grain - 0.5) - 0.095 * damp;
    vec3 colour = paint * variation;
    return mix(colour, colour * vec3(0.90, 0.98, 1.16), (materials.z + materials.w) * 0.6);
}

float cloudNoise(vec2 position, float frequency)
{
    position *= frequency;
    vec2 cell = floor(position);
    float period = CLOUD_PERIOD * frequency;
    return blendNoise(fract(position), mod(cell, period), mod(cell + 1.0, period));
}

vec2 bakeCloudField(vec2 uv)
{
    vec2 p = uv * CLOUD_PERIOD;
    vec2 warp = vec2(cloudNoise(p + vec2(22.0, 14.0), 0.5),
        cloudNoise(p + vec2(62.0, 56.0), 0.5)) - 0.5;
    p += warp * 1.15;

    float body = cloudNoise(p, 1.0);
    float density = 0.57 * body + 0.27 * cloudNoise(p + 4.5, 2.0)
        + 0.11 * cloudNoise(p + 4.25, 4.0) + 0.05 * cloudNoise(p + 7.625, 8.0);
    return vec2(smoothstep(0.49, 0.65, density), body);
}

vec2 cloudUV(vec3 origin, vec3 direction)
{
    // Both view rays and sunlight rays intersect the same drifting layer in world space.
    vec2 layerPosition = origin.xz + direction.xz * ((CLOUD_HEIGHT - origin.y) / direction.y);
    vec2 wind = uSkyTime * vec2(0.022, 0.009);
    return (layerPosition * (1.45 / CLOUD_HEIGHT) + vec2(3.5, 14.2) - wind) / CLOUD_PERIOD;
}

vec3 skyColor(vec3 ray)
{
    vec3 horizon = horizonLight(ray);
    vec3 overhead = vec3(0.082, 0.185, 0.30);
    vec3 sky = mix(horizon, overhead, pow(max(ray.y, 0.0), 0.60));

    // The same direction lights the map, sets the shadows and locates the sun.
    float towardSun = max(dot(ray, uSunDirection), 0.0);
    float disc = smoothstep(cos(radians(0.60)), cos(radians(0.44)), towardSun);
    float halo = 0.11 * pow(towardSun, 28.0) + 0.25 * pow(towardSun, 190.0);
    sky += halo * vec3(1.0, 0.66, 0.29) + disc * vec3(1.7, 1.36, 0.78);

    float haze = smoothstep(0.035, 0.19, ray.y);
    if (haze <= 0.0 || uMapEye.y >= CLOUD_HEIGHT) return sky;

    vec2 uv = cloudUV(uMapEye, ray);
    vec2 cloud = texture(uCloudField, uv).rg;
    vec2 sunOffset = (0.22 / CLOUD_PERIOD) * uSunDirection.xz / max(length(uSunDirection.xz), 0.001);
    float sunward = texture(uCloudField, uv + sunOffset).g;
    float highlight = clamp(0.53 + 1.75 * (cloud.g - sunward), 0.0, 1.0);
    vec3 cloudLight = mix(vec3(0.90, 0.90, 0.88), vec3(1.0, 0.80, 0.58), pow(towardSun, 1.5));
    vec3 cloudColor = mix(vec3(0.40, 0.46, 0.54), cloudLight, highlight);
    cloudColor = mix(horizon, cloudColor, smoothstep(0.04, 0.35, ray.y));
    return mix(sky, cloudColor, cloud.r * haze);
}

float paintedGroundDetail(vec3 albedo)
{
    vec2 ground = vPosition.xz;
    vec2 footprint = fwidth(ground);
    float nearWeight = 1.0 - smoothstep(14.0, 50.0, distance(vPosition, uMapEye));
    if (nearWeight <= 0.0) return 1.0;

    float pixelWidth = max(footprint.x, footprint.y);
    float tufts = (groundNoise(ground * 3.7) - 0.5)
        * (1.0 - smoothstep(0.10, 0.32, pixelWidth));
    float grit = (groundNoise(ground * 21.0) - 0.5)
        * (1.0 - smoothstep(0.017, 0.065, pixelWidth));
    float grass = smoothstep(0.005, 0.052, albedo.g - albedo.r);
    return 1.0 + nearWeight * mix(0.17 * tufts + 0.30 * grit,
        0.38 * tufts + 0.16 * grit, grass);
}

vec4 smithyTrailMaterial(vec2 ground)
{
    if (!uSmithyTrailReady) return vec4(0.0);
    vec2 uv = (ground - uSmithyTrailRegion.xy) * uSmithyTrailRegion.zw;
    if (any(lessThan(uv, vec2(0.0))) || any(greaterThanEqual(uv, vec2(1.0)))) return vec4(0.0);
    return textureLod(uSmithyTrail, uv, 0.0);
}

void shadeSmithyTrail(inout vec3 albedo, vec4 trail)
{
    if (trail.r <= 0.0) return;
    float wear = groundNoise(vPosition.xz * 0.74);
    float shade = clamp(0.65 + dot(albedo, vec3(.2126, .7152, .0722)) * 1.9, 0.64, 1.43);
    vec3 packedEarth = mix(vec3(.137, .092, .054), vec3(.23, .165, .102), wear);
    vec3 cobbles = mix(vec3(.116, .109, .089), vec3(.22, .214, .181), wear);
    vec3 leafLitter = mix(vec3(.078, .051, .028), vec3(.158, .103, .045), wear);
    vec3 surface = mix(mix(packedEarth, leafLitter, trail.a), cobbles, trail.g);
    float closeDetail = 1.0 - smoothstep(17.0, 50.0, length(vPosition - uMapEye));
    float closeRuts = trail.b * closeDetail;
    surface *= 1.0 + (groundNoise(vPosition.xz * 4.6) - .5) * (.19 * closeDetail);
    surface *= mix(vec3(1.0), vec3(.59, .55, .50), closeRuts * .82);
    albedo = mix(albedo, surface * shade, trail.r * 0.83);
}

void shadeGround(inout vec3 albedo, inout vec3 surfaceNormal, vec4 trail)
{
    if (!uGroundDetailReady) {
        albedo *= paintedGroundDetail(albedo);
        shadeSmithyTrail(albedo, trail);
        return;
    }

    vec2 ground = vPosition.xz;
    vec2 footprint = fwidth(ground);
    float pixelWidth = max(footprint.x, footprint.y);
    float distanceToEye = distance(vPosition, uMapEye);
    vec4 weights = groundMaterialWeights(albedo, ground);
    float trailGravel = (1.0 - trail.g) * (1.0 - trail.a) * .24;
    weights = mix(weights, vec4(0.0, 1.0 - trail.g - trailGravel, trailGravel, trail.g), trail.r);
    float tileBlend = (1.0 - smoothstep(54.0, 90.0, distanceToEye))
        * (1.0 - smoothstep(0.14, 0.36, pixelWidth));
    if (tileBlend > 0.0) {
        float tileSize = uGroundTileSize.x;
        float apron = uGroundTileSize.y;
        ivec2 tile = ivec2(floor(ground / tileSize));
        int layer = (tile.x & 1) + 2 * (tile.y & 1);
        if ((uGroundTileMask & (1 << layer)) != 0) {
            vec2 uv = (ground - vec2(tile) * tileSize + apron) / (tileSize + 2.0 * apron);
            albedo = mix(albedo, textureLod(uGroundTiles, vec3(uv, layer), 0.0).rgb, tileBlend);
        }
    }

    // Apply route colour and ruts before fine detail so they do not cover the stones.
    shadeSmithyTrail(albedo, trail);
    vec2 uv = ground / 2.4;
    vec2 dx = dFdx(uv), dy = dFdy(uv);
    float closeDetail = 1.0 - smoothstep(18.0, 58.0, distanceToEye);
    if (closeDetail <= 0.0) return;
    // Break up repeated tile edges without moving any painted path boundaries.
    vec2 warp = vec2(groundNoise(ground * .53), groundNoise(ground * .49 + 7.1)) - .5;
    uv += warp * .054 + vec2(.29, .13);
    // Vary only the mixed part of the verge. Pure turf and the path centre stay put.
    float fringe = weights.x * (1.0 - weights.x);
    if (fringe > 0.0) {
        float flecks = groundNoise(ground * 9.0 + warp);
        float shift = (flecks - .5) * 1.65 * (1.0 - smoothstep(.03, .14, pixelWidth));
        weights.yzw *= 1.0 - shift * weights.x;
        weights.x += shift * fringe;
    }
    float relief = 1.0 - smoothstep(4.0, 16.0, distanceToEye);
    vec3 surface = vec3(0.0);
    vec2 slope = vec2(0.0);
    for (int i = 0; i < 4; ++i) {
        if (weights[i] <= 0.0) continue;
        vec3 coord = vec3(uv, i);
        vec4 sampleValue = textureGrad(uGroundMaterials, coord, dx, dy);
        surface += weights[i] * sampleValue.rgb * sampleValue.rgb;
        if (relief > 0.0) {
            float east = textureGradOffset(uGroundMaterials, coord, dx, dy, ivec2(1,0)).a;
            float south = textureGradOffset(uGroundMaterials, coord, dx, dy, ivec2(0,1)).a;
            slope += weights[i] * (vec2(east, south) - sampleValue.a);
        }
    }
    // Keep the large-scale variation and painted shade, including the smithy ruts.
    float lightness = dot(albedo, vec3(.2126, .7152, .0722));
    float reference = dot(weights, vec4(.105, .135, .17, .15));
    float shade = clamp(lightness / reference, .42, 1.65);
    float pigment = .86 - .27 * weights.y - .16 * trail.a;
    vec3 coloured = mix(albedo, surface * shade, pigment);
    albedo = mix(albedo, coloured, closeDetail);
    vec3 bump = vec3(slope.x, 0.0, slope.y) * relief * 1.35;
    surfaceNormal = normalize(surfaceNormal - (bump - surfaceNormal * dot(surfaceNormal, bump)));
}

void shadeFieldRows(inout vec3 albedo, inout vec3 normal)
{
    if (!uFieldPlotsReady) return;
    vec2 dx = dFdx(vPosition.xz), dy = dFdy(vPosition.xz);
    vec2 uv = (vPosition.xz + 1499.5) / 2995.0;
    if (any(lessThan(uv, vec2(0.0))) || any(greaterThanEqual(uv, vec2(1.0)))) return;
    int plot = int(texture(uFieldMask, uv).r * 255.0 + 0.5);
    if (plot == 0) return;
    vec4 params = texelFetch(uFieldPlots, plot, 0);
    float across = dot(vPosition.xz, params.xy) + params.z;
    float filterWidth = abs(dot(dx, params.xy)) + abs(dot(dy, params.xy));
    float strength = 1.0 - smoothstep(.19, .68, filterWidth);
    float textureGrain = groundNoise(vPosition.xz * 2.2);
    float phase = 6.2831853 * (across + (textureGrain - .5) * .08);
    float crest = .5 + .5 * cos(phase);
    int crop = clamp(int(params.w + .5), 0, 5);
    if (crop == 0) {
        vec3 earth = mix(vec3(.084, .050, .026), vec3(.25, .151, .074), crest * .78 + textureGrain * .22);
        albedo = mix(albedo, earth, .71 * strength);
        vec3 bump = vec3(params.x, 0.0, params.y) * (.29 * sin(phase) * strength);
        normal = normalize(normal + bump);
        return;
    }
    const vec3 rows[5] = vec3[5](vec3(.37,.25,.094), vec3(.33,.21,.080),
        vec3(.26,.24,.081), vec3(.11,.20,.059), vec3(.27,.20,.084));
    float betweenRows = smoothstep(.26, .79, crest);
    vec3 bank = mix(vec3(.136,.087,.043), rows[crop - 1], betweenRows);
    albedo = mix(albedo, bank * (.86 + .26 * textureGrain), .56 * strength);
}

vec2 shadowDepthSlope(mat4 clip, vec3 normal, float worldTexel)
{
    mat4 lightAxes = transpose(clip);
    vec3 lightRight = normalize(lightAxes[0].xyz);
    vec3 lightUp = normalize(lightAxes[1].xyz);
    float depthPerMetre = 0.5 * length(lightAxes[2].xyz);
    return vec2(dot(normal, lightRight), dot(normal, lightUp))
        * (worldTexel * depthPerMetre / max(0.20, dot(normal, uSunDirection)));
}

float farSunVisibility(vec3 normal, vec3 receiverNormal)
{
    if (!uFarSunShadows) return 1.0;
    vec3 biased = vPosition + normal * (0.28 * uFarShadowWorldTexel);
    vec3 p = (uFarLightViewProjection * vec4(biased, 1.0)).xyz * 0.5 + 0.5;
    vec2 edge = abs(p.xy - 0.5);
    float fade = smoothstep(0.425, 0.498, max(edge.x, edge.y));
    if (fade >= 1.0 || p.z <= 0.0 || p.z >= 1.0) return 1.0;

    vec2 size = vec2(textureSize(uFarShadowDepth, 0));
    vec2 pixel = p.xy * size;
    vec2 base = floor(pixel - 0.5) + 0.5;
    vec2 fraction = pixel - base;
    vec2 depthSlope = shadowDepthSlope(uFarLightViewProjection, receiverNormal, uFarShadowWorldTexel);
    float visibility = 0.0;
    for (int y = 0; y < 2; ++y) {
        for (int x = 0; x < 2; ++x) {
            vec2 offset = vec2(x, y);
            vec2 tap = base + offset;
            vec2 weight = mix(1.0 - fraction, fraction, offset);
            float receiver = p.z + dot(depthSlope, tap - pixel) - 0.00005;
            visibility += texture(uFarShadowDepth, vec3(tap / size, receiver)) * weight.x * weight.y;
        }
    }
    return mix(visibility, 1.0, fade);
}

float sunVisibility(vec3 normal, vec3 receiverNormal)
{
    if (!uSunShadows) return 1.0;
    vec3 biased = vPosition + normal * (0.20 * uShadowWorldTexel);
    vec3 p = (uLightViewProjection * vec4(biased, 1.0)).xyz * 0.5 + 0.5;
    vec2 edge = abs(p.xy - 0.5);
    float fade = smoothstep(0.434, 0.499, max(edge.x, edge.y));
    if (fade >= 1.0 || p.z <= 0.0 || p.z >= 1.0) return farSunVisibility(normal, receiverNormal);

    vec2 size = vec2(textureSize(uShadowDepth, 0));
    vec2 pixel = p.xy * size;
    vec2 base = floor(pixel - 0.5) + 0.5;
    vec2 depthSlope = shadowDepthSlope(uLightViewProjection, receiverNormal, uShadowWorldTexel);

    // Compare at texel centres using the depth of the receiver's plane at each tap.
    // Tent weights follow the receiver between texels. New taps enter at zero weight.
    float visibility = 0.0;
    for (int y = -1; y <= 2; ++y) {
        for (int x = -1; x <= 2; ++x) {
            vec2 tap = base + vec2(x, y);
            vec2 offset = tap - pixel;
            vec2 weight = max(vec2(0.0), 2.0 - abs(offset));
            float receiver = p.z + dot(depthSlope, offset) - 0.000045;
            visibility += texture(uShadowDepth, vec3(tap / size, receiver)) * weight.x * weight.y;
        }
    }
    // A tent of radius two sums to four per axis at any sub-texel position.
    float nearVisibility = visibility / 16.0;
    if (fade <= 0.0) return nearVisibility;
    return mix(nearVisibility, farSunVisibility(normal, receiverNormal), fade);
}

float skyVisibility()
{
    if (uSkyOcclusionStrength <= 0.0) return 1.0;
    // Compare with surfaces above this point. The offset avoids counting the ground itself.
    vec3 p = (uSkyOcclusionClip * vec4(vPosition + vec3(0.0, 0.46, 0.0), 1.0)).xyz * 0.5 + 0.5;
    vec2 edge = abs(p.xy - 0.5);
    float fade = 1.0 - smoothstep(0.38, 0.47, max(edge.x, edge.y));
    if (fade <= 0.0 || p.z <= 0.0 || p.z >= 1.0) return 1.0;
    const vec2 offsets[8] = vec2[8](
        vec2(-0.83, -0.27), vec2(0.58, -0.68), vec2(0.29, 0.91), vec2(-0.30, 0.51),
        vec2(0.93, 0.32), vec2(-0.51, -0.83), vec2(0.13, -0.24), vec2(-0.66, 0.72));
    float visible = 0.0;
    for (int i = 0; i < 8; ++i) {
        // Give nearby roofs and tree cover more influence at the same sample count.
        float radius = i < 4 ? 0.008 : 0.017;
        visible += texture(uSkyOcclusionDepth, vec3(p.xy + offsets[i] * radius, p.z));
    }
    return mix(1.0, visible * 0.125, fade * uSkyOcclusionStrength);
}

vec3 skyLighting(vec3 normal)
{
    float sky = normal.y * 0.5 + 0.5;
    vec3 bounce = vec3(0.081, 0.075, 0.065);
    vec3 skylight = mix(vec3(0.046, 0.066, 0.105), vec3(0.127, 0.160, 0.209), sky);
    float skyOpen = skyVisibility();
    return bounce * mix(0.63, 1.0, skyOpen) + skylight * skyOpen;
}

float cloudSunlight()
{
    if (vPosition.y < CLOUD_HEIGHT && uSunDirection.y > 0.01) {
        float cover = textureLod(uCloudField, cloudUV(vPosition, uSunDirection), 0.0).r;
        return mix(1.0, CLOUD_SUNLIGHT, cover);
    }
    return 1.0;
}

vec3 sunlight(vec3 shadowNormal, vec3 receiverNormal)
{
    return vec3(1.39, 1.02, 0.65) * (sunVisibility(shadowNormal, receiverNormal) * cloudSunlight());
}

vec3 mapLighting(vec3 normal, float diffuse, vec3 shadowNormal, vec3 receiverNormal)
{
    vec3 ambient = skyLighting(normal);
    if (diffuse <= 0.0) return ambient;
    return ambient + diffuse * sunlight(shadowNormal, receiverNormal);
}

vec3 mapLighting(vec3 normal, float diffuse, vec3 shadowNormal)
{
    return mapLighting(normal, diffuse, shadowNormal, shadowNormal);
}

vec3 leafLighting(vec3 normal, vec3 pigment, float diffuseFloor)
{
    float sunFacing = dot(normal, uSunDirection);
    vec3 sunNormal = sunFacing < 0.0 ? -normal : normal;
    vec3 toEye = normalize(uMapEye - vPosition);
    vec3 visibleNormal = dot(normal, toEye) < 0.0 ? -normal : normal;
    float facing = dot(visibleNormal, uSunDirection);

    // Green texels stand in for thin leaf tissue. Brown twigs reflect on both sides.
    float leaf = smoothstep(0.02, 0.24, (pigment.g - pigment.r) / max(pigment.g, 0.04));
    float twoSided = mix(diffuseFloor, 1.0, abs(sunFacing));
    float reflected = mix(twoSided, mix(0.22, 1.0, max(facing, 0.0)), leaf);
    // Forward scattering is strongest when the leaf lies between the eye and the sun.
    float alignment = max(dot(-toEye, uSunDirection), 0.0);
    float transmitted = leaf * max(-facing, 0.0) * (0.32 + 0.88 * alignment * alignment);
    vec3 response = vec3(reflected) + vec3(0.82, 1.0, 0.30) * transmitted;
    return skyLighting(sunNormal) + sunlight(sunNormal, sunNormal) * response;
}

vec3 waterWave(vec2 point, vec2 frequency, float phase, float amplitude)
{
    float angle = dot(point, frequency) - phase;
    // Drop ripples once their wavelength approaches the size of a pixel.
    float strength = amplitude * (1.0 - smoothstep(0.45, 2.6, fwidth(angle)));
    return strength * vec3(frequency * cos(angle), sin(angle));
}

/*
Ocean wave profile and octave drag adapted from "Very fast procedural ocean"
https://www.shadertoy.com/view/MdXyzX
Copyright (c) 2017-2024 afl_ext

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
*/
vec3 oceanWaves(vec2 position, float time)
{
    // Directions from the source's rotation sequence, precomputed per octave.
    const vec2 directions[9] = vec2[9](
        vec2( 0.000000,  1.000000), vec2( 0.780611,  0.625017),
        vec2( 0.975791, -0.218707), vec2( 0.439161, -0.898409),
        vec2(-0.426825, -0.904334), vec2(-0.972706, -0.232041),
        vec2(-0.789091,  0.614276), vec2(-0.013685,  0.999906),
        vec2( 0.771984,  0.635642));
    float pixelSpan = max(length(dFdx(position)), length(dFdy(position)));
    float phaseOffset = length(position) * 0.034;
    float frequency = 0.34;
    float speed = 1.10;
    float weight = 1.0;
    vec3 field = vec3(0.0);
    for (int i = 0; i < directions.length(); ++i) {
        float phaseSpan = frequency * pixelSpan;
        if (phaseSpan >= 2.5) break;
        vec2 direction = directions[i];
        float angle = dot(direction, position) * frequency - time * speed + phaseOffset;
        float crest = exp(sin(angle) - 1.0);
        float derivative = crest * cos(angle);
        float visibleWeight = weight * (1.0 - smoothstep(0.55, 2.5, phaseSpan));
        // Accumulate approximate slopes directly to avoid resampling the field.
        field += visibleWeight * vec3(direction * (frequency * derivative), crest - 0.466);
        position -= direction * derivative * visibleWeight * (0.38 / 0.34);
        frequency *= 1.40;
        speed *= 1.14;
        weight *= 0.80;
    }
    // Keep the full weight sum as octaves fade so distant crests flatten.
    return field * (1.55 / 4.32891136);
}

float foamNoiseBands(vec2 position, float pixelSpan)
{
    const mat2 octave = mat2(1.6, 1.2, -1.2, 1.6);
    float noise = 0.46875; // Mean of four bands with weights 1/2, 1/4, 1/8, 1/16.
    float weight = 0.5;
    for (int i = 0; i < 4; ++i) {
        float visible = 1.0 - smoothstep(0.35, 1.2, pixelSpan);
        if (visible <= 0.0) break;
        noise += weight * visible * (groundNoise(position) - 0.5);
        position = octave * position;
        pixelSpan *= 2.0;
        weight *= 0.5;
    }
    return noise;
}

// Alex's drifting crest patches and fine foam lace, sampled in game metres.
float whiteHorseFoam(vec2 position, float waveHeight, float distanceToEye, float time)
{
    float pixelSpan = max(length(dFdx(position)), length(dFdy(position)));
    float crest = smoothstep(0.53, 0.69, waveHeight);
    if (crest <= 0.0 || distanceToEye >= 220.0) return 0.0;
    float patches = smoothstep(0.39, 0.60,
        foamNoiseBands(position * 0.25 - time * 0.15, pixelSpan * 0.25));
    float lace = foamNoiseBands(position * 2.8 + vec2(time * 0.4, 0.0), pixelSpan * 2.8);
    float foam = smoothstep(0.15, 0.55, crest * patches * (0.4 + 1.2 * lace));
    return foam * exp(-distanceToEye * 0.009) * (1.0 - smoothstep(160.0, 220.0, distanceToEye));
}

float waterDepth(bool stream)
{
    if (!uWaterTerrainReady) return stream ? 0.55 : 5.0;
    vec2 uv = (vPosition.xz - uWaterTerrainRegion.xy) * uWaterTerrainRegion.zw;
    float bed = texture(uWaterTerrain, uv).r;
    return max(0.0, vPosition.y - bed);
}

// xy gives the wave slope in world space. z is breaker and swash coverage.
vec3 shorelineSurf(vec2 position, float depth, float time, float distanceToEye)
{
    float pixelSpan = max(length(dFdx(position)), length(dFdy(position)));
    if (!uWaterTerrainReady || depth >= 2.8 || distanceToEye >= 245.0) return vec3(0.0);

    vec2 uv = (position - uWaterTerrainRegion.xy) * uWaterTerrainRegion.zw;
    const float sampleDistance = 2.5;
    vec2 du = vec2(uWaterTerrainRegion.z, 0.0) * sampleDistance;
    vec2 dv = vec2(0.0, uWaterTerrainRegion.w) * sampleDistance;
    vec2 depthGradient = vec2(
        textureLod(uWaterTerrain, uv - du, 0.0).r - textureLod(uWaterTerrain, uv + du, 0.0).r,
        textureLod(uWaterTerrain, uv - dv, 0.0).r - textureLod(uWaterTerrain, uv + dv, 0.0).r
    ) / (2.0 * sampleDistance);
    float gradient = length(depthGradient);
    float offshore = depth / clamp(gradient, 0.085, 0.72);
    vec2 offshoreDirection = depthGradient / max(gradient, 0.085);

    // Constant-phase crests travel into shallower water and bunch up near land.
    float variation = groundNoise(position * 0.125);
    float cycle = time / 4.6 + offshore * 0.19 + 0.46 * variation
        + 0.24 * groundNoise(position * 0.36);
    float phase = cycle * 6.2831853;
    float antialias = 1.0 - smoothstep(0.32, 2.2, pixelSpan);
    float inshore = (1.0 - smoothstep(1.6, 2.8, depth))
        * smoothstep(0.018, 0.12, gradient) * (1.0 - smoothstep(135.0, 245.0, distanceToEye));
    float steepness = exp((cos(phase) - 1.0) * 2.3);
    vec2 slope = offshoreDirection * (-0.43 * steepness * sin(phase)) * antialias * inshore;

    float afterCrest = fract(cycle + 0.065);
    float breaker = smoothstep(0.0, 0.07, afterCrest) * (1.0 - smoothstep(0.08, 0.34, afterCrest));
    float lacing = groundNoise(position * 1.9 + offshoreDirection * time * 0.24);
    float breakup = smoothstep(0.22, 0.73, variation * 0.50 + lacing * 0.50);
    float washLimit = 0.19 + 0.24 * smoothstep(-0.65, 0.85, cos(phase - 0.9)) + 0.16 * variation;
    float wash = (1.0 - smoothstep(washLimit * 0.32, washLimit, depth)) * breakup;
    float retreat = groundNoise(position * 0.83 - offshoreDirection * time * 0.39);
    wash *= 0.42 + 0.58 * retreat;
    float foam = (0.95 * breaker * (0.12 + 0.88 * breakup) * antialias + 0.72 * wash) * inshore;
    return vec3(slope, clamp(foam, 0.0, 1.0));
}

vec3 reflectedSky(vec3 ray)
{
    vec3 sky = mix(horizonLight(ray), vec3(0.082, 0.185, 0.30), sqrt(max(ray.y, 0.0)));
    if (ray.y > 0.045 && vPosition.y < CLOUD_HEIGHT) {
        float cloud = textureLod(uCloudField, cloudUV(vPosition, ray), 0.0).r;
        sky = mix(sky, vec3(0.52, 0.53, 0.55), cloud * smoothstep(0.045, 0.20, ray.y));
    }
    return sky;
}

// Bank profiles are grey on gravel. On exposed beds R varies the mineral
// tone, G marks splash-zone stone and B identifies the separate rock faces.
vec3 ravineStone(vec3 p, vec3 n, vec2 profile)
{
    vec3 w = pow(abs(n), vec3(4.0));
    w /= max(.001, dot(w, vec3(1.0)));
    float nearDetail = 1.0 - smoothstep(75.0, 165.0, distance(p, uMapEye));
    vec3 grain = vec3(.45);
    if (uGroundDetailReady && nearDetail > 0.0) {
        vec3 q = p * .41;
        grain = w.x * texture(uGroundMaterials, vec3(q.zy, 4)).rgb
              + w.y * texture(uGroundMaterials, vec3(q.xz, 4)).rgb
              + w.z * texture(uGroundMaterials, vec3(q.xy, 4)).rgb;
    }
    float stain = groundNoise(p.xz * 1.32 + p.y * .34);
    float bedding = p.y + .12*p.x - .06*p.z + .14*stain + .09*grain.r;
    float joint = abs(fract(bedding*3.4)-.5);
    float split = (1.0-smoothstep(.009, .055, joint)) * (1.0-abs(n.y));
    vec3 stone = mix(vec3(.105,.124,.14), vec3(.288,.252,.198), profile.r);
    stone *= mix(vec3(1), (.33 + 3.35*grain*grain) * (1.-.44*split), nearDetail);
    float moss = smoothstep(.50,.85,stain+.35*(grain.g-.45)) * smoothstep(.06,.95,n.y);
    stone = mix(stone, vec3(.092,.116,.042) * (.48+grain.g), .73*moss);
    float wet = smoothstep(.05,.4,profile.g + .05*stain);
    return stone * (1.-.47*wet);
}

vec3 streamGravel(vec2 position, float distanceToEye)
{
    float silt = groundNoise(position * 0.56);
    vec3 bed = mix(vec3(0.115, 0.092, 0.056), vec3(0.21, 0.187, 0.136), silt);
    if (distanceToEye < 115.0) {
        vec2 pebbles = gravelPebble(position * 0.42);
        float visible = 1.0 - smoothstep(55.0, 115.0, distanceToEye);
        vec3 stone = mix(vec3(0.121, 0.112, 0.089), vec3(0.29, 0.264, 0.211), pebbles.y);
        bed = mix(bed, stone, pebbles.x * visible * 0.78);
    }
    return bed;
}

vec4 waterColor(bool stream)
{
    vec2 position = vPosition.xz;
    vec2 along = vec2(0.0, 1.0);
    vec2 across = vec2(1.0, 0.0);
    vec2 current = vec2(position.y, position.x);
    float streamWidth = 3.45;
    bool flowUV = stream && vUV.y >= 0.0;
    if (flowUV) {
        // Differentiate the ribbon UVs to find the downstream axis at each bend.
        vec2 uvX = dFdx(vUV), uvY = dFdy(vUV);
        float det = uvX.x * uvY.y - uvX.y * uvY.x;
        vec2 tangent = dFdx(position) * uvY.y - dFdy(position) * uvX.y;
        if (abs(det) > 1e-8 && dot(tangent, tangent) > 1e-12) {
            along = normalize(tangent * sign(det));
            across = vec2(along.y, -along.x);
            vec2 channelSpan = (dFdy(position) * uvX.x - dFdx(position) * uvY.x) / det;
            streamWidth = clamp(length(channelSpan), 1.4, 6.5);
        }
        current = vec2(vUV.x, vUV.y * 4.0);
    }

    float t = uSkyTime;
    float distanceToEye = length(vPosition - uMapEye);
    float depth = waterDepth(stream);
    vec3 normal;
    float foam;
    float whiteHorses = 0.0;
    float bank = 0.0;
    vec3 body;
    if (stream) {
        vec2 flowing = current - vec2(t * 0.77, 0.0);
        float edge = flowUV ? min(vUV.y, 1.0 - vUV.y) : 0.5;
        float centre = smoothstep(0.035, 0.39, edge);
        float pool = smoothstep(2.85, 4.1, streamWidth) * smoothstep(0.04, 0.42, depth);
        float riffle = (1.0 - pool) * smoothstep(0.28, 0.74, groundNoise(position * 0.35));
        float wheelWash = 0.0;
        for (int i = 0; i < uStreamWheelCount; ++i) {
            vec2 fromWheel = position - uStreamWheels[i];
            float downstream = dot(fromWheel, along);
            float sideways = abs(dot(fromWheel, across));
            float wake = smoothstep(-1.1, 0.35, downstream) * (1.0 - smoothstep(2.0, 7.5, downstream));
            wheelWash = max(wheelWash, wake * (1.0 - smoothstep(0.65, 2.0, sideways)));
        }
        vec3 ripples = waterWave(flowing, vec2(2.25, 1.10), 0.0, 0.027)
                     + waterWave(flowing, vec2(4.9, -2.4), t * 0.23, 0.014)
                     + waterWave(flowing, vec2(1.25, 4.9), -t * 0.16, 0.010)
                     + max(riffle, wheelWash) * waterWave(flowing, vec2(10.3, 4.9), t * 0.81, 0.009);
        vec2 slope = along * ripples.x + across * ripples.y;
        slope *= mix(1.0, 0.46, pool) * mix(0.46, 1.0, centre);
        normal = normalize(vec3(-slope.x, 1.0, -slope.y));
        // The collision height grid is coarse relative to the channel width.
        // The bank profile supplies the missing shallow-to-deep cross-section.
        float opticalDepth = mix(0.035, min(depth + 0.12 * pool, 0.84), centre);
        vec3 gravel = streamGravel(position + slope * opticalDepth * 0.56, distanceToEye);
        vec3 clearWater = vec3(0.033, 0.089, 0.075);
        body = mix(gravel * vec3(0.70, 0.82, 0.72), clearWater, 1.0 - exp(-2.8 * opticalDepth));
        bank = 1.0 - smoothstep(0.0, 0.18, edge);
        body *= 1.0 - 0.21 * bank;
        float streaks = groundNoise(flowing * vec2(0.79, 3.65));
        float froth = smoothstep(0.75, 0.95, streaks + 1.7 * ripples.z);
        foam = froth * (0.026 + 0.45 * riffle * centre + 0.11 * bank * riffle + 0.66 * wheelWash)
            * (1.0 - smoothstep(42.0, 130.0, distanceToEye));
    } else {
        float distanceFade = 1.0 - smoothstep(115.0, 460.0, distanceToEye);
        vec3 waves = oceanWaves(position, t);
        vec3 swell = waves * distanceFade;
        vec3 shore = shorelineSurf(position, depth, t, distanceToEye);
        swell.xy *= mix(0.45, 1.0, smoothstep(0.10, 3.0, depth));
        swell.xy += shore.xy;
        normal = normalize(vec3(-swell.x, 1.0, -swell.y));
        float shallows = 1.0 - smoothstep(0.12, 5.4, depth);
        body = mix(vec3(0.016, 0.061, 0.091), vec3(0.070, 0.167, 0.147), shallows);
        body *= 0.95 + 0.28 * swell.z;
        // Undo the wave field's centering and amplitude to recover crest height.
        whiteHorses = whiteHorseFoam(position, 0.466 + waves.z / 1.55, distanceToEye, t)
            * smoothstep(0.35, 1.60, depth);
        foam = shore.z;
    }

    vec3 toEye = normalize(uMapEye - vPosition);
    float grazing = 1.0 - clamp(dot(normal, toEye), 0.0, 1.0);
    float fresnel = (0.026 + 0.80 * pow(grazing, 5.0)) * (1.0 - 0.44 * bank);
    if (stream) fresnel *= 0.70;
    vec3 sky = reflectedSky(reflect(-toEye, normal));
    float exposure = cloudSunlight();
    if (stream || (depth < 2.5 && length(vPosition - uMapEye) < 110.0))
        exposure *= sunVisibility(vec3(0.0, 1.0, 0.0), vec3(0.0, 1.0, 0.0));
    vec3 halfVector = normalize(uSunDirection + toEye);
    float glint = pow(max(0.0, dot(normal, halfVector)), stream ? 74.0 : 110.0);
    vec3 colour = mix(body * (0.72 + 0.28 * exposure), sky, fresnel);
    colour += vec3(0.95, 0.67, 0.32) * glint * exposure * (0.32 + 0.55 * grazing);
    colour = mix(colour, vec3(0.61, 0.67, 0.63) * (0.61 + 0.39 * exposure), clamp(foam, 0.0, 1.0));
    if (!stream) {
        float foamLight = 0.36 + 0.44 * max(dot(normal, uSunDirection), 0.0) * exposure;
        colour = mix(colour, vec3(0.9, 0.95, 1.0) * foamLight, whiteHorses);
    }
    return outdoorColor(displayColor(colour));
}

vec3 distantLandscape(vec3 ray)
{
    vec3 sky = skyColor(ray);
    if (!uMapPreview) return sky;
    // Only runs in pixels left by the actual map. The sea therefore joins the
    // flat ocean mesh naturally instead of ending at the map's rectangular edge.
    float depression = -ray.y;
    if (depression > 0.0 && uMapEye.y > 0.45) {
        float seaDistance = (uMapEye.y - 0.45) / depression;
        vec3 surface = vec3(0.027, 0.090, 0.122);
        float skyReflection = 0.026 + 0.80 * pow(1.0 - depression, 5.0);
        vec3 reflection = horizonLight(vec3(ray.x, depression, ray.z));
        float air = 1.0 - exp2(-seaDistance * 0.00115);
        sky = mix(mix(surface, reflection, skyReflection), reflection, air);
    }

    // Plymouth opens to the sea in the south. Low, layered ridges continue
    // the county behind the playable terrain to the north.
    float heading = atan(ray.x, -ray.z);
    float inland = 1.0 - smoothstep(0.88, 1.52, abs(heading));
    if (inland <= 0.0) return sky;
    float crests = sin(heading * 8.1 + 0.7) * 0.26 + sin(heading * 19.0 - 1.8) * 0.12
        + sin(heading * 37.0 + 0.9) * 0.05;
    float distantRidge = ((96.0 + crests * 86.0) * inland - uMapEye.y) / 6300.0;
    float nearerRidge = ((68.0 + crests * 68.0) * inland - uMapEye.y) / 3200.0;
    float farLand = inland * (1.0 - smoothstep(distantRidge - 0.0012, distantRidge + 0.0012, ray.y));
    float nearLand = inland * (1.0 - smoothstep(nearerRidge - 0.0014, nearerRidge + 0.0014, ray.y));
    sky = mix(sky, mix(vec3(0.24, 0.31, 0.29), horizonLight(ray), 0.57), farLand);
    return mix(sky, mix(vec3(0.14, 0.20, 0.16), horizonLight(ray), 0.38), nearLand);
}

float fireFlicker(vec2 position)
{
    float phase = dot(position, vec2(0.78, 1.13));
    return 0.91 + 0.12 * sin(uSkyTime * 8.7 + phase)
                + 0.07 * sin(uSkyTime * 14.0 - 1.29 * phase);
}

// Project the visible eye-to-surface segment back onto a window along the sun.
// Integrate a soft elliptical aperture analytically, without a screen-space blur
// or ray marching. Walls and columns stop the segment at their visible surface.
vec3 windowShaft(vec3 eye, vec3 point, vec3 sun, vec3 centre, vec2 radii, vec3 colour)
{
    // In this frame +X points out through the window, Z runs along the wall.
    if (sun.x <= .04 || eye.x >= centre.x) return vec3(0.0);
    vec3 ray = point - eye;
    float end = min(1.0, (centre.x - eye.x) / max(ray.x, .0001));
    vec2 slope = sun.zy / sun.x;
    vec2 p = (eye.zy - centre.zy + (centre.x - eye.x) * slope) / radii;
    vec2 delta = (ray.zy - ray.x * slope) / radii;
    float a = max(dot(delta, delta), 1e-7);
    float mid = -dot(p, delta) / a;
    vec2 closest = p + mid * delta;
    float peak = 1.0 - dot(closest, closest);
    if (peak <= 0.0) return vec3(0.0);
    float span = sqrt(peak / a);
    float lo = max(0.0, mid - span);
    float hi = min(end, mid + span);
    if (hi <= lo) return vec3(0.0);

    float t = .5 * (lo + hi);
    float depth = (centre.x - eye.x - t * ray.x) / sun.x;
    float density = max(0.0, peak - a * ((t-mid)*(t-mid) + (hi-lo)*(hi-lo)/12.0));
    // A brighter core and a soft penumbra keep adjacent shafts distinct.
    float path = length(ray) * (hi-lo) * density * (.45 + .9 * density);
    float falloff = 1.0 - smoothstep(1.0, 21.0, depth);
    return colour * (min(path, 6.0) * falloff * smoothstep(.04, .55, sun.x));
}

vec3 minsterShafts()
{
    // An unset transform means this map has no Minster.
    if (uToMinster[3][3] == 0.0 || uSunDirection.y <= .01) return vec3(0.0);
    vec3 eye = (uToMinster * vec4(uMapEye, 1.0)).xyz;
    vec3 inset = min(eye - vec3(-14.43, 0.0, -18.1), vec3(9.51, 14.0, 25.2) - eye);
    float inside = smoothstep(0.0, 1.25, min(inset.x, min(inset.y, inset.z)));
    if (inside <= 0.0) return vec3(0.0);
    vec3 point = (uToMinster * vec4(vPosition, 1.0)).xyz;
    vec3 sun = normalize(mat3(uToMinster) * uSunDirection);
    vec3 glow = vec3(0.0);
    const vec3 ruby = vec3(1.0, .49, .34), azure = vec3(.39, .61, 1.0), amber = vec3(1.0, .79, .43);
    // Local centres measured from the leaded interior panes, excluding blind tower tracery.
    const float south[7] = float[7](-15.425, -10.575, -4.025, 2.375, 8.675, 14.975, 20.975);
    const float north[5] = float[5](-15.425, -10.125, -3.675, 2.775, 9.275);
    if (sun.x < -.04) {
        vec3 flip = vec3(-1, 1, 1);
        for (int i=0; i<7; ++i)
            glow += windowShaft(eye*flip, point*flip, sun*flip, vec3(14.43,6.65,south[i]),
                vec2(1.16,3.1), i%3 == 0 ? ruby : (i%3 == 1 ? azure : amber));
    } else if (sun.x > .04) {
        for (int i=0; i<5; ++i)
            glow += windowShaft(eye, point, sun, vec3(9.51,6.62,north[i]), vec2(1.15,3.1), i%2 == 0 ? amber : azure);
    }
    if (sun.z < -.04) {
        vec3 flip = vec3(-1, 1, 1);
        for (int i=0; i<2; ++i)
            glow += windowShaft(eye.zyx*flip, point.zyx*flip, sun.zyx*flip,
                vec3(18.1,6.68,i == 0 ? -10.66 : 5.74), vec2(1.28,3.7), amber);
    } else if (sun.z > .04) {
        glow += windowShaft(eye.zyx, point.zyx, sun.zyx, vec3(25.2,7.6,-2.465), vec2(2.35,5.0), amber);
        glow += windowShaft(eye.zyx, point.zyx, sun.zyx, vec3(24.65,7.1,-10.665), vec2(1.85,4.7), azure);
        glow += windowShaft(eye.zyx, point.zyx, sun.zyx, vec3(25.55,7.9,5.735), vec2(2.05,4.45), ruby);
    }
    return glow * (.038 * inside * smoothstep(.01, .24, sun.y) * cloudSunlight());
}

vec3 fireLighting(vec3 normal)
{
    vec3 light = vec3(0.0);
    for (int i = 0; i < uFireCount; ++i) {
        vec4 source = uFirePositions[i];
        vec3 toFlame = source.xyz - vPosition;
        float distanceSquared = dot(toFlame, toFlame);
        float fade = 1.0 - distanceSquared / (source.w * source.w);
        if (fade <= 0.0) continue;
        // The light sits forward of its sconce. Stop it behind the mounting face.
        vec4 direction = uFireDirections[i];
        float roomSide = 1.0 - smoothstep(0.48, 0.60, dot(toFlame, direction.xyz));
        if (roomSide <= 0.0) continue;
        float facing = max(dot(normal, toFlame) * inversesqrt(max(distanceSquared, 0.01)), 0.0);
        light += vec3(1.0, 0.40, 0.11) * uFireStrengths[i] * fireFlicker(source.xz) * direction.w * roomSide
            * fade * fade * (0.28 + 0.72 * facing) / (0.63 + 0.36 * distanceSquared);
    }
    return min(light, vec3(2.2, 0.88, 0.24));
}

// Fine grain stays in model space as the arms turn and the sleeves bend.
vec3 handColour(vec3 n, vec3 light)
{
    vec3 p = vHandSurface.xyz;
    vec3 view = normalize(-vPosition);
    float weave = 1.0 - smoothstep(.00065, .0022, length(fwidth(p)));
    vec2 grainUV = vec2(p.x + .72*p.y, p.z - .41*p.y);
    float grain = groundNoise(grainUV * 370.0) - .5;
    float mottling = groundNoise(grainUV * 78.0) - .5;
    float gloss = max(dot(normalize(view + light), n), 0.0);
    float diffuse = .32 + .68 * max(dot(n, light), 0.0);
    float rim = pow(1.0 - clamp(dot(n, view), .0, 1.0), 3.0);
    vec3 pigment = vMapColor;
    int finish = int(vHandSurface.w + .5);
    if (finish == 2) {
        return pigment * (.28 + diffuse + .5 * rim + .26 * mottling)
             + vec3(1.0, .75, .4) * pow(gloss, 32.0);
    }
    if (finish == 1) {
        float wear = .31 * mottling + weave * .32 * grain;
        return pigment * diffuse * (1.0 + wear) + vec3(.036 * pow(gloss, 18.0) + .016 * rim);
    }
    if (finish == 3) {
        vec2 threads = sin(grainUV * 2450.0);
        float nap = .15 * mottling + weave * (.3 * grain + .11 * threads.x * threads.y);
        return pigment * diffuse * (1.0 + nap) + vec3(.024 * rim);
    }
    float skin = .4 + .6 * max(dot(n, light), 0.0);
    return pigment * skin * (1.0 + .08 * mottling + .12 * weave * grain)
         + vec3(1.0, .81, .68) * (.027 * pow(gloss, 16.0) + .032 * rim);
}

void main()
{
    if (uFlamePass != 0) {
        bool hearth = uFlamePass == 3;
        bool candle = uFlamePass == 1;
        float phase = dot(vMapColor, vec3(2.91, 4.31, 7.13));
        float t = uSkyTime * (candle ? 5.1 : 8.6) + phase;
        float h = vUV.y;
        float x = vUV.x;
        float wave = t - 4.7*h + (hearth ? 19.0*x : 0.0);
        float rise = sin(wave) + 0.48*sin(1.73*t - 8.0*h + 8.0*x);
        float sway = sin(t*0.72) + 0.45*sin(wave);
        x += h * sway * (hearth ? 0.028 : 0.074);
        float y = h * (1.0 + (candle ? 0.033 : 0.073) * rise);
        vec2 uv = vec2(x, (hearth ? 0.905 : 0.99) - y * (hearth ? 0.84 : 0.97));
        vec4 fire = texture(uBaseColor, uv);
        vec2 edge = smoothstep(vec2(0.0), vec2(0.055, 0.038), min(uv, 1.0-uv));
        float energy = max(fire.r, max(fire.g, fire.b));
        float alpha = fire.a * edge.x * edge.y * smoothstep(0.012, 0.26, energy)
                    * (1.0-smoothstep(72.0, 100.0, distance(vMapColor,uMapEye)));
        vec3 emission = displayColor(fire.rgb * (1.18 + 0.14*rise));
        fragColor = vec4(emission * alpha, alpha * 0.82);
        return;
    }
    if (uBloodPass) {
        // Narrow the trailing end of the droplet and soften the silhouette.
        vec2 drop = vec2(vUV.x / mix(0.40, 1.0, smoothstep(-1.0, 0.55, vUV.y)), vUV.y);
        float coverage = 1.0 - smoothstep(0.40, 1.0, dot(drop, drop));
        fragColor = vec4(displayColor(vMapColor), vBloodAlpha * coverage);
        return;
    }
    if (uOcclusionPass) return;
    vec4 branch = vec4(1.0);
    if (uWoodlandInstances && uBranchCutout) {
        branch = texture(uBranchTexture, vUV);
        if (branch.a < 0.35) discard;
    }
    if (uShadowPass) {
        if (uMapTextureMode == TREE_LEAVES && texture(uBaseColor, vUV).a < TREE_ALPHA_CUTOFF) discard;
        return;
    }

    if (uCloudBakePass) {
        fragColor = vec4(bakeCloudField(vUV), 0.0, 1.0);
        return;
    }

    if (uGroundBakePass != 0) {
        fragColor = uGroundBakePass == 2 ? vec4(bakeGroundTile(vUV), 1.0) : bakeGroundMaterial(vUV);
        return;
    }

    if (uSkyPass) {
        fragColor = vec4(displayColor(distantLandscape(normalize(vPosition))), 1.0);
        return;
    }

    if (uMapPreview && !uGrassPass && (uMapTextureMode == OCEAN || uMapTextureMode == STREAM)) {
        fragColor = waterColor(uMapTextureMode == STREAM);
        return;
    }

    if (uMapPreview && !uGrassPass && uMapTextureMode == WINDOW_GLASS) {
        vec3 eye = normalize(uMapEye - vPosition);
        vec3 n = normalize(cross(dFdx(vPosition), dFdy(vPosition)));
        float grazing = pow(1.0 - min(abs(dot(n, eye)), 1.0), 4.0);
        vec3 reflection = reflectedSky(reflect(-eye, n));
        // The panes are thin boxes, so each face contributes a light tint.
        fragColor = outdoorColor(displayColor(mix(vec3(.11,.21,.23), reflection, .68)));
        fragColor.a = .085 + .24 * grazing;
        return;
    }
    if (uMapPreview && !uGrassPass && uMapTextureMode == STILL_WATER) {
        // Local containers have no connection to sea level or the terrain bed.
        vec3 eye = normalize(uMapEye - vPosition);
        vec3 ripple = waterWave(vPosition.xz, vec2(24., 13.), uSkyTime * 1.3, .0012)
                    + waterWave(vPosition.xz, vec2(-17., 32.), uSkyTime * .9, .0007);
        vec3 n = normalize(vec3(-ripple.x, 1., -ripple.y));
        vec3 ray = reflect(-eye, n);
        float fresnel = pow(1.0 - clamp(dot(n, eye), 0., 1.), 4.);
        vec3 body = mix(vec3(.035,.105,.11), uMapTint, .35);
        vec3 water = mix(body, reflectedSky(ray), .19 + .57 * fresnel);
        water += vec3(.55,.49,.38) * pow(max(dot(ray, uSunDirection), 0.), 180.);
        fragColor = outdoorColor(displayColor(water));
        return;
    }

    // Cross the position gradients to estimate a flat surface normal.
    vec3 geometricNormal = normalize(cross(dFdx(vPosition), dFdy(vPosition)));
    vec3 normal = geometricNormal;
    if (dot(vSurfaceNormal, vSurfaceNormal) > 0.0001) {
        normal = normalize(vSurfaceNormal);
    }
    if (uCropPass) {
        vec4 plant = texture(uBaseColor, vUV);
        float fade = smoothstep(uCropDistance * .73, uCropDistance, distance(vPosition, uMapEye));
        if (plant.a <= mix(.30, 1.0, fade)) discard;
        vec3 light = leafLighting(normal, plant.rgb, .37) + vec3(.08, .075, .055);
        fragColor = outdoorColor(displayColor(plant.rgb * vMapColor * light));
        return;
    }
    if (uGrassPass) {
        // PNG rows start at the top, but the vertex shader uses zero at the roots.
        vec4 clump = texture(uBaseColor, vec2(vUV.x, 1.0 - vUV.y));
        if (clump.a < .38) discard;
        vec3 light = mapLighting(normal, .36 + .64 * max(dot(normal, uSunDirection), 0.0), normal);
        fragColor = outdoorColor(displayColor(clump.rgb * vMapColor * light * mix(.68, 1.08, vUV.y)));
        return;
    }

    if (uMapPreview) {
        if (uMapTextureMode == FOREST_CARD || uMapTextureMode == BUSH_CARD) {
            vec4 card = texture(uBaseColor, vUV);
            if (card.a < 0.37) discard;
            fragColor = outdoorColor(displayColor(card.rgb * (0.82 + 0.18 * cloudSunlight())));
            return;
        }
        vec3 tint = vMapColor * uMapTint;
        if (uMapTextureMode == FIRE_AUTHORED) {
            fragColor = outdoorColor(displayColor(tint * fireFlicker(vPosition.xz) * 1.35));
            return;
        }
        if (uMapTextureMode == TREE_LEAVES) {
            vec4 spray = texture(uBaseColor, vUV);
            if (spray.a < TREE_ALPHA_CUTOFF) discard;
            vec3 light = leafLighting(normal, spray.rgb, 0.38);
            fragColor = outdoorColor(displayColor(spray.rgb * tint * (light + vec3(0.06, 0.075, 0.038))));
            return;
        }
        if (uWoodlandInstances) {
            vec3 pigment = uBranchCutout ? branch.rgb : vMapColor;
            vec3 light = leafLighting(normal, pigment, 0.31);
            // Leaves pick up light through gaps in the rest of the canopy.
            light += vec3(0.090, 0.100, 0.057);
            fragColor = outdoorColor(displayColor(tint * branch.rgb * light));
            return;
        }
        if (uMapTextureMode == PAINTED_GROUND || uMapTextureMode == TERRAIN_RELIEF) {
            vec3 albedo = texture(uBaseColor, vUV).rgb;
            vec3 surfaceNormal = normal;
            vec4 trail = smithyTrailMaterial(vPosition.xz);
            shadeGround(albedo, surfaceNormal, trail);
            shadeFieldRows(albedo, surfaceNormal);
            float weather = groundNoise(vPosition.xz * .079);
            float steepness = normal.y + .18 * (weather - .5);
            float slopeRock = (1.0 - smoothstep(.65, .89, steepness)) * smoothstep(1.3, 4.0, vPosition.y);
            float dip = vPosition.y + dot(vPosition.xz, vec2(.14, -.07)) + 1.5 * weather;
            float strata = groundNoise(vec2(dip * .76, dot(vPosition.xz, vec2(.09, .13))));
            vec3 bedrock = mix(vec3(.106, .115, .098), vec3(.26, .247, .212), strata);
            vec2 headlandOffset = (vPosition.xz - vec2(618.0, 1280.0)) / vec2(116.0, 125.0);
            float headland = 1.0 - smoothstep(0.96, 1.21, length(headlandOffset));
            if (headland > 0.0) {
                // Tilt and break the exposed limestone beds across the headland face.
                float alongCliff = dot(vPosition.xz, vec2(0.26, 0.97));
                float bedding = vPosition.y + dot(vPosition.xz - vec2(618.0, 1280.0), vec2(0.10, -0.035));
                bedding += 3.4 * (groundNoise(vPosition.xz * 0.11) - 0.5);
                vec2 rockPlane = vec2(alongCliff, bedding);
                float blocks = groundNoise(rockPlane * vec2(0.43, 0.68));
                float grit = groundNoise(rockPlane * vec2(2.9, 3.8));
                float joint = abs(fract(bedding * 0.62 + 0.21 * blocks) - 0.5);
                float crevice = 1.0 - smoothstep(0.03, 0.16, joint);
                vec3 limestone = mix(vec3(0.18, 0.174, 0.149), vec3(0.34, 0.326, 0.292), blocks);
                limestone *= (0.88 + 0.19 * grit) * (1.0 - 0.36 * crevice);
                bedrock = mix(bedrock, limestone, headland);
                float exposedFace = (1.0 - smoothstep(0.64, 0.87, normal.y)) * smoothstep(1.8, 5.8, vPosition.y);
                slopeRock = mix(slopeRock, exposedFace, headland);
            }
            if (uMapTextureMode == TERRAIN_RELIEF && vMapColor.r > 0.0) {
                float ledge = vPosition.y + .13 * vPosition.x - .07 * vPosition.z;
                float joints = groundNoise(vec2(vPosition.x * .47 + vPosition.z * .29, ledge * .88));
                float seam = 1.0 - smoothstep(.037, .18, abs(fract(ledge * 1.28 + joints * .32) - .5));
                float grit = groundNoise(vec2(vPosition.x * 3.5 + vPosition.z * 1.4, ledge * 4.7));
                float grey = (.68 + joints * .49 + grit * .14) * (1.0 - .32 * seam);
                bedrock = mix(bedrock, grey * vec3(.215, .211, .190), vMapColor.r);
                slopeRock = max(slopeRock, vMapColor.r * .97);
                vec3 face = dot(geometricNormal, normal) < 0.0 ? -geometricNormal : geometricNormal;
                surfaceNormal = normalize(mix(surfaceNormal, face, .70 * vMapColor.r));
            }
            // Project in metres on all three axes so steep walls retain their grain.
            vec3 rockUV = vPosition / 4.7;
            vec3 dx = dFdx(rockUV), dy = dFdy(rockUV);
            float detail = 1.0 - smoothstep(140.0, 310.0, distance(vPosition, uMapEye));
            if (uGroundDetailReady && slopeRock > .001 && detail > 0.0) {
                vec3 w = normal * normal;
                w *= w;
                w /= max(dot(w, vec3(1.0)), .001);
                vec3 stone = w.x * textureGrad(uGroundMaterials, vec3(rockUV.zy, 4), dx.zy, dy.zy).rgb
                           + w.y * textureGrad(uGroundMaterials, vec3(rockUV.xz, 4), dx.xz, dy.xz).rgb
                           + w.z * textureGrad(uGroundMaterials, vec3(rockUV.xy, 4), dx.xy, dy.xy).rgb;
                vec3 exposed = stone * stone * (.53 + 2.6 * bedrock);
                bedrock = mix(bedrock, exposed, .83 * detail);
            }
            albedo = mix(albedo, bedrock, slopeRock * 0.91);
            // Receiver depth follows the triangle plane while lighting and bias stay smooth.
            vec3 receiverNormal = dot(geometricNormal, normal) < 0.0 ? -geometricNormal : geometricNormal;
            vec3 light = mapLighting(surfaceNormal, max(dot(surfaceNormal, uSunDirection), 0.0), normal, receiverNormal);
            vec3 groundTint = uMapTextureMode == TERRAIN_RELIEF ? uMapTint : tint;
            fragColor = outdoorColor(displayColor(albedo * groundTint * light));
            return;
        }
        vec3 shafts = minsterShafts();
        if (uInteractable) {
            float rim = 1.0 - clamp(abs(dot(normal, normalize(uMapEye-vPosition))), 0.0, 1.0);
            shafts += vec3(.12,.32,.48) * (.12 + .88 * rim * rim);
        }
        if (uMapTextureMode == MINSTER_GLASS) {
            // Transmitted daylight keeps dark lead lines intact. Compress the brightest panes.
            vec3 pigment = texture(uBaseColor, vUV).rgb * tint;
            float daylight = smoothstep(.0, .28, uSunDirection.y);
            vec3 transmitted = pigment * (.55 + daylight * (1.5 + 1.3 * cloudSunlight()));
            fragColor = outdoorColor(displayColor(transmitted / (1.0 + transmitted) + shafts));
            return;
        }
        // Retain sharp fracture planes while softening their bevels.
        if (uMapTextureMode == STREAM_BANK && vMapColor.b - vMapColor.g > .45)
            normal = normalize(mix(normal, geometricNormal, .67));
        vec3 light = mapLighting(normal, max(dot(normal, uSunDirection), 0.0), normal) + fireLighting(normal);
        if (uMapTextureMode == DEVON_BANK) {
            vec3 stone = fieldStone(vPosition, normal);
            fragColor = outdoorColor(displayColor(stone * light));
            return;
        }
        if (uMapTextureMode == UV_TEXTURE || uMapTextureMode == LIMESTONE || uMapTextureMode == TREE_BARK) {
            vec3 albedo = texture(uBaseColor, vUV).rgb * tint;
            fragColor = outdoorColor(displayColor(albedo * light + shafts));
            return;
        }
        if (uMapTextureMode == GRASS_CLUMP) {
            float sun = dot(normal, uSunDirection);
            vec3 sunNormal = sun < 0.0 ? -normal : normal;
            vec3 bladeLight = mapLighting(sunNormal, 0.36 + 0.64 * abs(sun), sunNormal);
            vec3 pigment = mix(tint, vec3(0.19, 0.235, 0.075), 0.18);
            fragColor = outdoorColor(displayColor(pigment * (bladeLight + vec3(0.06))));
            return;
        }
        if (uMapTextureMode == COASTAL_FOLIAGE) {
            fragColor = outdoorColor(displayColor(tint * light));
            return;
        }
        if (uMapTextureMode == SHRUB_FOLIAGE) {
            float leaves = smoothstep(0.0, 0.055, tint.g - tint.r);
            vec3 pigment = mix(tint, max(tint, vec3(0.067, 0.107, 0.027)), leaves * 0.55);
            vec3 shrubLight = leafLighting(normal, pigment, 0.42) + vec3(0.06, 0.08, 0.04);
            fragColor = outdoorColor(displayColor(pigment * mix(light, shrubLight, leaves)));
            return;
        }
        if (uMapTextureMode == STREAM_BANK) {
            if (vMapColor.b - vMapColor.g > .45) {
                vec3 bed = ravineStone(vPosition, normal, vMapColor.rg);
                fragColor = outdoorColor(displayColor(bed * light));
                return;
            }
            float wet = clamp(vMapColor.r, 0.0, 1.0);
            vec3 mud = mix(vec3(0.095, 0.107, 0.039), vec3(0.15, 0.125, 0.069),
                groundNoise(vPosition.xz * 2.0));
            vec3 gravel = streamGravel(vPosition.xz, length(vPosition - uMapEye));
            vec3 bankColour = mix(mud, gravel * 0.65, smoothstep(0.02, 0.91, wet));
            fragColor = outdoorColor(displayColor(bankColour * light));
            return;
        }

        float detail = 1.0;
        if (uMapTextureMode == PROJECTED_TEXTURE) {
            detail = projectedDetail(normal);
        }
        else if (uMapTextureMode == CANVAS || uMapTextureMode == THATCH) {
            detail = fibreDetail(normal, uMapTextureMode == THATCH);
        }
        fragColor = outdoorColor(tint * light * detail + shafts);
        return;
    }

    // The sword preview uses its own BMP and orange fallback.
    vec3 lightDirection = normalize(vec3(-0.5, 0.7, 1.0));
    float brightness = 0.35 + 0.65 * max(dot(normal, lightDirection), 0.0);
    if (uHeldFist) {
        fragColor = vec4(displayColor(handColour(normal, lightDirection)), 1.0);
        return;
    }
    if (uHeldShield) {
        vec3 colour = uUseTexture ? texture(uBaseColor, vUV).rgb : vMapColor;
        fragColor = vec4(displayColor(colour * brightness), 1.0);
        return;
    }
    vec3 baseColor = uUseTexture ? texture(uBaseColor, vUV).rgb : vec3(1.0, 0.55, 0.15);
    fragColor = vec4(baseColor * brightness, 1.0);
}
