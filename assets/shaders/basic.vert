#version 410 core

//locations match the vertex attributes configured by the C++ upload code.
layout(location = 0) in vec3 aPosition;

uniform float uYaw;

uniform float uAspect;

uniform float uCameraZ;
uniform bool uHeldSword;
uniform bool uHeldFist;
uniform bool uHeldShield;
uniform bool uShieldGrip;

uniform vec3 uMapEye;

uniform float uMapYaw;

uniform float uMapPitch;

out vec3 vPosition;

layout(location = 1) in vec2 aUV;
out vec2 vUV;

layout(location = 2) in vec4 aMapColor;
out vec3 vMapColor;
out vec4 vHandSurface;
out float vBloodAlpha;
layout(location = 3) in vec3 aSurfaceNormal;
out vec3 vSurfaceNormal;
layout(location = 4) in vec4 aGrassRootScale;
layout(location = 5) in vec4 aGrassTurnColor;
layout(location = 6) in vec2 aGrassGroundSlope;
layout(location = 7) in uvec4 aJoints;
layout(location = 8) in vec4 aJointWeights;
uniform bool uSkinned;
uniform mat4 uJointPalette[48];
layout(location = 9) in vec4 aWoodlandRowX;
layout(location = 10) in vec4 aWoodlandRowY;
layout(location = 11) in vec4 aWoodlandRowZ;
uniform bool uWoodlandInstances;
uniform bool uMapInstances;
uniform bool uGrassPass;
uniform bool uCropPass;
uniform vec2 uCropSize;
uniform bool uBloodPass;
uniform int uFlamePass;
uniform float uGrassTime;
uniform float uSkyTime;
uniform vec3 uFoliageBend; // Mesh-local base, inverse bend height, maximum horizontal sway.
uniform int uMapTextureMode;
const int FOREST_CARD = 14;
const int BUSH_CARD = 20;

uniform bool uMapPreview;
uniform mat4 uModel;
uniform bool uShadowPass;
uniform bool uOcclusionPass;
uniform vec3 uCellCentre;
uniform vec3 uCellHalf;
uniform mat4 uLightViewProjection;
uniform bool uSkyPass;
uniform bool uCloudBakePass;
uniform int uGroundBakePass;
uniform bool uTerrainGridPass;
uniform sampler2D uWaterTerrain;
uniform ivec2 uTerrainChunkOrigin;
uniform vec4 uTerrainGrid;
uniform vec4 uTerrainPaintRegion;

uniform float uViewSlope;
const float focalScale = 1.7320508;
float worldFocal() { return uViewSlope > 0.0 ? 1.0 / uViewSlope : focalScale; }

float windGust(vec2 root, float seconds)
{
    return sin(1.8 * seconds + dot(root, vec2(0.18, 0.11)));
}

vec3 rotateYaw(vec3 direction, float angle)
{
    float c = cos(angle);
    float s = sin(angle);
    return vec3(c * direction.x + s * direction.z, direction.y,
        -s * direction.x + c * direction.z);
}

vec3 rotatePitch(vec3 direction, float angle)
{
    float c = cos(angle);
    float s = sin(angle);
    return vec3(direction.x, c * direction.y - s * direction.z,
        s * direction.y + c * direction.z);
}

vec4 mapClipPosition(vec3 world)
{
    // Forward is negative Z in view space. Positive pitch looks down.
    vec3 view = rotatePitch(rotateYaw(world - uMapEye, uMapYaw), uMapPitch);
    const float nearPlane = 0.1;
    const float farPlane = 4500.0;
    return vec4(view.x * worldFocal() / uAspect, view.y * worldFocal(),
        -(farPlane + nearPlane) / (farPlane - nearPlane) * view.z
            - (2.0 * farPlane * nearPlane) / (farPlane - nearPlane), -view.z);
}

float gridHeight(ivec2 point)
{
    // The PhysX heightfield stores centimetres and splits cells along the same diagonal.
    return round(texelFetch(uWaterTerrain, point, 0).r * 100.0) * .01;
}

vec3 terrainPosition(vec2 grid, ivec2 size)
{
    ivec2 cell = min(ivec2(grid), size - 2);
    vec2 f = grid - vec2(cell);
    float east = gridHeight(cell + ivec2(1, 0));
    float south = gridHeight(cell + ivec2(0, 1));
    float y;
    if (f.x + f.y <= 1.0) {
        float top = gridHeight(cell);
        y = top + (east - top) * f.x + (south - top) * f.y;
    } else {
        float bottom = gridHeight(cell + ivec2(1, 1));
        y = bottom + (south - bottom) * (1.0 - f.x) + (east - bottom) * (1.0 - f.y);
    }
    vec2 world = uTerrainGrid.xy + grid * uTerrainGrid.zw;
    return vec3(world.x, y, world.y);
}

void main()
{
    if (uTerrainGridPass) {
        const int tilePoints = 33;
        ivec2 local = ivec2(gl_VertexID % tilePoints, gl_VertexID / tilePoints);
        ivec2 size = textureSize(uWaterTerrain, 0);
        vec2 grid = min(vec2(uTerrainChunkOrigin + local) * .5, vec2(size - 1));
        vec3 world = terrainPosition(grid, size);
        if (uShadowPass) {
            gl_Position = uLightViewProjection * vec4(world, 1.0);
            return;
        }
        vec2 spacing = 1.0 / vec2(size);
        vec2 uv = (grid + .5) * spacing;
        float left = textureLod(uWaterTerrain, uv - vec2(spacing.x, 0.0), 0.0).r;
        float right = textureLod(uWaterTerrain, uv + vec2(spacing.x, 0.0), 0.0).r;
        float back = textureLod(uWaterTerrain, uv - vec2(0.0, spacing.y), 0.0).r;
        float front = textureLod(uWaterTerrain, uv + vec2(0.0, spacing.y), 0.0).r;
        vSurfaceNormal = normalize(vec3((left - right) / (2.0 * uTerrainGrid.z), 1.0,
            (back - front) / (2.0 * uTerrainGrid.w)));
        vPosition = world;
        vUV = (world.xz - uTerrainPaintRegion.xy) * uTerrainPaintRegion.zw;
        vMapColor = vec3(1.0);
        gl_Position = mapClipPosition(world);
        return;
    }
    if (uFlamePass != 0) {
        vec2 corner = vec2(gl_VertexID & 1, gl_VertexID >> 1);
        vec3 across = aMapColor.xyz;
        if (uFlamePass != 3) {
            vec2 delta = uMapEye.xz - aPosition.xz;
            across = vec3(delta.y, 0.0, -delta.x) * length(across) / max(length(delta), 0.001);
        }
        // Extend the quad past the tip so wind never cuts the flame off.
        vUV = vec2(corner.x, corner.y * 1.32);
        vPosition = aPosition + across * (corner.x - 0.5);
        vPosition.y += aMapColor.w * vUV.y;
        vMapColor = aPosition;
        gl_Position = mapClipPosition(vPosition);
        return;
    }
    if (uBloodPass) {
        vUV = aUV;
        vMapColor = aMapColor.rgb;
        vBloodAlpha = aMapColor.a;
        gl_Position = mapClipPosition(aPosition);
        return;
    }
    if (uOcclusionPass) {
        // A closed box drawn as a strip. Its depth is tested but never written.
        const int corners[14] = int[14](0, 1, 2, 3, 7, 1, 5, 0, 4, 2, 6, 7, 4, 5);
        int i = corners[gl_VertexID];
        vec3 corner = vec3(i & 1, (i >> 1) & 1, (i >> 2) & 1) * 2.0 - 1.0;
        gl_Position = mapClipPosition(uCellCentre + corner * uCellHalf);
        return;
    }
    vec4 localPosition = vec4(aPosition, 1.0);
    vec3 localNormal = aSurfaceNormal;
    if (uSkinned && dot(aJointWeights, vec4(1.0)) > 0.0) {
        mat4 skin = uJointPalette[aJoints.x] * aJointWeights.x
                  + uJointPalette[aJoints.y] * aJointWeights.y
                  + uJointPalette[aJoints.z] * aJointWeights.z
                  + uJointPalette[aJoints.w] * aJointWeights.w;
        localPosition = skin * localPosition;
        localNormal = mat3(skin) * localNormal;
    }
    if (uShadowPass) {
        vUV = aUV;
        vec4 world = uWoodlandInstances ? vec4(dot(aWoodlandRowX, localPosition),
            dot(aWoodlandRowY, localPosition), dot(aWoodlandRowZ, localPosition), 1.0) : uModel * localPosition;
        gl_Position = uLightViewProjection * world;
        return;
    }

    if (uSkyPass || uCloudBakePass || uGroundBakePass != 0) {
        // One triangle covers the texture during baking and the viewport when drawing the sky.
        vec2 screen = vec2(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0);
        vUV = screen * 0.5 + 0.5;
        if (uSkyPass) {
            vec3 viewRay = vec3(screen.x * uAspect, screen.y, -worldFocal());
            vPosition = rotateYaw(rotatePitch(viewRay, -uMapPitch), -uMapYaw);
        }
        gl_Position = vec4(screen, 1.0, 1.0);
        return;
    }

    vMapColor = aMapColor.rgb;
    vSurfaceNormal = vec3(0.0);

    if (uCropPass) {
        float c = aGrassTurnColor.x, s = aGrassTurnColor.y;
        vec2 offset = aPosition.xz * uCropSize.x;
        offset = vec2(c * offset.x - s * offset.y, s * offset.x + c * offset.y);
        vec3 world = aGrassRootScale.xyz +
            vec3(offset.x, aPosition.y * uCropSize.y, offset.y) * aGrassRootScale.w;
        float sway = sin(uSkyTime * 2.2 + dot(aGrassRootScale.xz, vec2(.42, .31)));
        world.xz += vec2(1.0, .44) * (.055 * sway * aPosition.y * aPosition.y);
        vPosition = world;
        vUV = aUV;
        vMapColor = vec3(.90 + .13 * (c * .5 + .5));
        gl_Position = mapClipPosition(world);
        return;
    }

    //map vertices go from mesh-local space to world space, then to camera space.
    if (uMapPreview) {
        vec3 world;
        if (uGrassPass) {
            float c = aGrassTurnColor.x;
            float s = aGrassTurnColor.y;
            vec3 local = vec3(c * aPosition.x - s * aPosition.z, aPosition.y,
                s * aPosition.x + c * aPosition.z);
            vec3 root = aGrassRootScale.xyz;
            float gust = windGust(root.xz, uGrassTime);
            float flutter = sin(3.4 * uGrassTime + dot(root.xz, vec2(-0.63, 0.37)));
            local.xz += vec2(0.7, 0.4) * (0.035 + 0.032 * gust + 0.012 * flutter)
                * aUV.y * aUV.y * min(aPosition.y * 2.5, 1.0);
            local *= aGrassRootScale.w;
            local.y += dot(aGrassGroundSlope, local.xz) * (1.0 - aUV.y);
            world = root + local;

            // Light the clump as a whole so intersecting planes share the same shading.
            vSurfaceNormal = vec3(-aGrassGroundSlope.x, 1.0, -aGrassGroundSlope.y);
            float dry = smoothstep(0.78, 1.0, aGrassTurnColor.w);
            vMapColor = mix(vec3(.32, .53, .82), vec3(.66, .94, 1.12), aGrassTurnColor.z)
                * mix(vec3(1.0), vec3(1.22, .95, .78), dry);
        } else if (uWoodlandInstances || uMapInstances) {
            world = vec3(dot(aWoodlandRowX, localPosition), dot(aWoodlandRowY, localPosition),
                dot(aWoodlandRowZ, localPosition));
            if (uMapTextureMode == FOREST_CARD || uMapTextureMode == BUSH_CARD) {
                vec3 base = vec3(aWoodlandRowX.w, aWoodlandRowY.w, aWoodlandRowZ.w);
                vec2 eye = uMapEye.xz - base.xz;
                vec2 right = normalize(vec2(eye.y, -eye.x));
                world = base + vec3(right.x * aPosition.x * aWoodlandRowX.x,
                    aPosition.y * aWoodlandRowY.y, right.y * aPosition.x * aWoodlandRowX.x);
            }
            if (uWoodlandInstances) {
                vec2 root = vec2(aWoodlandRowX.w, aWoodlandRowZ.w);
                float leafTone = fract(dot(fract(root * vec2(0.037, 0.061)), vec2(7.13, 3.71)));
                vMapColor *= mix(vec3(0.79, 0.88, 1.12), vec3(1.05, 0.96, 0.87), leafTone);
            }
            if (dot(localNormal, localNormal) > 0.0) {
                mat3 inverseTranspose = inverse(mat3(aWoodlandRowX.xyz, aWoodlandRowY.xyz, aWoodlandRowZ.xyz));
                vSurfaceNormal = inverseTranspose * localNormal;
            }
        } else {
            world = (uModel * localPosition).xyz;
            if (dot(localNormal, localNormal) > 0.0) {
                vSurfaceNormal = transpose(inverse(mat3(uModel))) * localNormal;
            }
        }

        if (!uGrassPass && uFoliageBend.z > 0.0) {
            vec2 root = uWoodlandInstances || uMapInstances
                ? vec2(aWoodlandRowX.w, aWoodlandRowZ.w) : uModel[3].xz;
            float height = clamp((aPosition.y - uFoliageBend.x) * uFoliageBend.y, 0.0, 1.0);
            float gust = windGust(root, uSkyTime);
            world.xz += vec2(0.7, 0.4) * (0.18 + 0.82 * gust)
                * height * height * uFoliageBend.z;
        }
        vPosition = world;
        vUV = aUV;
        if (uMapInstances && uMapTextureMode == BUSH_CARD)
            vUV.x = (aUV.x + aWoodlandRowZ.z) / 3.0;

        gl_Position = mapClipPosition(world);
        return;
    }

    vec3 viewPosition;
    if (uHeldFist || uHeldShield || uHeldSword) {
        if (uHeldFist) vHandSurface = vec4(aPosition, aMapColor.a);
        if (uShieldGrip && localPosition.z > 0.16) {
            // Carry the sleeve out of frame while keeping the fist on the grip.
            float sleeve = localPosition.z - 0.16;
            localPosition.y -= 0.68 * sleeve;
            localPosition.z += 0.65 * sleeve;
            localNormal.z = (localNormal.z + 0.68 * localNormal.y) / 1.65;
        }
        viewPosition = (uModel * localPosition).xyz;
        vSurfaceNormal = mat3(uModel) * localNormal;
    } else {
        vec3 turned = rotateYaw(aPosition, uYaw);
        vec3 tilted = rotatePitch(turned, radians(20.0));
        viewPosition = tilted - vec3(0.0, 0.0, uCameraZ);
    }

    vPosition = viewPosition;
    vUV = aUV;

    float nearPlane = 0.1;
    float farPlane = 100.0;

    gl_Position = vec4(
        viewPosition.x * focalScale / uAspect,
        viewPosition.y * focalScale,
        -(farPlane + nearPlane) / (farPlane - nearPlane) * viewPosition.z - (2.0 * farPlane * nearPlane) / (farPlane - nearPlane),
        -viewPosition.z
    );
}
