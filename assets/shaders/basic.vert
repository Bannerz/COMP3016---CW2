#version 410 core

//locations match the vertex attributes configured by the C++ upload code.
layout(location = 0) in vec3 aPosition;

uniform float uYaw;

uniform float uAspect;

uniform float uCameraZ;

uniform vec3 uMapEye;

uniform float uMapYaw;

uniform float uMapPitch;

out vec3 vPosition;

layout(location = 1) in vec2 aUV;
out vec2 vUV;

layout(location = 2) in vec3 aMapColor;
out vec3 vMapColor;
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
uniform float uGrassTime;
uniform float uSkyTime;
uniform int uMapTextureMode;
const int FIRE_AMBER = 10;
const int FIRE_GOLD = 11;
const int FOREST_CARD = 14;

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

uniform bool uStaminaHud;
uniform vec4 uStaminaRect;

const float focalScale = 1.0 / tan(radians(60.0) * 0.5);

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

void main()
{
    if (uOcclusionPass) {
        // A closed box drawn as a strip. Its depth is tested but never written.
        const int corners[14] = int[14](0, 1, 2, 3, 7, 1, 5, 0, 4, 2, 6, 7, 4, 5);
        int i = corners[gl_VertexID];
        vec3 corner = vec3(i & 1, (i >> 1) & 1, (i >> 2) & 1) * 2.0 - 1.0;
        vec3 p = uCellCentre + corner * uCellHalf - uMapEye;
        vec3 view = rotatePitch(rotateYaw(p, uMapYaw), uMapPitch);
        const float nearZ = 0.5, farZ = 4500.0;
        gl_Position = vec4(view.x * focalScale / uAspect, view.y * focalScale,
            -((farZ + nearZ) * view.z + 2.0 * farZ * nearZ) / (farZ - nearZ), -view.z);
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
            vec3 viewRay = vec3(screen.x * uAspect, screen.y, -focalScale);
            vPosition = rotateYaw(rotatePitch(viewRay, -uMapPitch), -uMapYaw);
        }
        gl_Position = vec4(screen, 1.0, 1.0);
        return;
    }

    if (uStaminaHud) {
        vUV = vec2(float(gl_VertexID / 2), float(gl_VertexID % 2));
        vec2 position = uStaminaRect.xy + vec2(vUV.x, -vUV.y) * uStaminaRect.zw;
        gl_Position = vec4(position, 0.0, 1.0);
        return;
    }

    vMapColor = aMapColor;
    vSurfaceNormal = vec3(0.0);

    //map vertices go from mesh-local space to world space, then to camera space.
    if (uMapPreview) {
        if (uMapTextureMode == FIRE_AMBER || uMapTextureMode == FIRE_GOLD) {
            vec2 origin = uMapInstances ? vec2(aWoodlandRowX.w, aWoodlandRowZ.w) : uModel[3].xz;
            float phase = dot(origin, vec2(0.78, 1.13));
            float tip = clamp(aPosition.y * 2.56, 0.0, 1.0);
            localPosition.xz += tip * tip * vec2(sin(8.7 * uSkyTime + phase),
                sin(11.3 * uSkyTime + phase)) * 0.085;
            localPosition.y *= 0.95 + 0.18 * sin(9.2 * uSkyTime + phase);
        }
        vec3 world;
        if (uGrassPass) {
            float c = aGrassTurnColor.x;
            float s = aGrassTurnColor.y;
            vec3 local = vec3(c * aPosition.x - s * aPosition.z, aPosition.y,
                s * aPosition.x + c * aPosition.z);
            vec3 root = aGrassRootScale.xyz;
            float gust = sin(1.8 * uGrassTime + dot(root.xz, vec2(0.18, 0.11)));
            float flutter = sin(3.4 * uGrassTime + dot(root.xz, vec2(-0.63, 0.37)));
            local.xz += vec2(0.7, 0.4) * (0.035 + 0.032 * gust + 0.012 * flutter)
                * aUV.y * aUV.y * min(aPosition.y * 2.5, 1.0);
            local *= aGrassRootScale.w;
            local.y += dot(aGrassGroundSlope, local.xz) * (1.0 - aUV.y);
            world = root + local;

            vec3 fresh = mix(vec3(0.059, 0.108, 0.025), vec3(0.149, 0.224, 0.059),
                aGrassTurnColor.z);
            float dry = smoothstep(0.78, 1.0, aGrassTurnColor.w);
            vec3 blades = mix(fresh, vec3(0.25, 0.225, 0.093), dry * 0.55);
            vMapColor = mix(blades, vec3(0.49, 0.373, 0.151), aUV.x);
        } else if (uWoodlandInstances || uMapInstances) {
            world = vec3(dot(aWoodlandRowX, localPosition), dot(aWoodlandRowY, localPosition),
                dot(aWoodlandRowZ, localPosition));
            if (uMapTextureMode == FOREST_CARD) {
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

        vPosition = world;
        vUV = aUV;

        // Forward is negative Z in view space. Positive pitch looks down.
        vec3 view = rotatePitch(rotateYaw(world - uMapEye, uMapYaw), uMapPitch);
        float nearPlane = 0.1;
        float farPlane = 4500.0;

        // The perspective divide uses -view.z, so distant geometry appears smaller.
        gl_Position = vec4(
            view.x * focalScale / uAspect,
            view.y * focalScale,
            -(farPlane + nearPlane) / (farPlane - nearPlane) * view.z
                - (2.0 * farPlane * nearPlane) / (farPlane - nearPlane),
            -view.z
        );
        return;
    }

    float yaw = uYaw;
    float pitch = radians(20.0);

    //spin the sword around Y, leaving its vertical coordinate unchanged.
    vec3 turned = vec3(
        cos(yaw) * aPosition.x + sin(yaw) * aPosition.z,
        aPosition.y,
        -sin(yaw) * aPosition.x + cos(yaw) * aPosition.z
    );

    //apply a fixed tilt around X so the preview shows more than one side.
    vec3 tilted = vec3(
        turned.x,
        cos(pitch) * turned.y - sin(pitch) * turned.z,
        sin(pitch) * turned.y + cos(pitch) * turned.z
    );

    vPosition = tilted;
    vUV = aUV;

    //the sword camera translates along Z and uses a shorter viewing range.
    vec3 viewPosition = tilted - vec3(0.0,0.0, uCameraZ);

    float nearPlane = 0.1;
    float farPlane = 100.0;

    gl_Position = vec4(
        viewPosition.x * focalScale / uAspect,
        viewPosition.y * focalScale,
        -(farPlane + nearPlane) / (farPlane - nearPlane) * viewPosition.z - (2.0 * farPlane * nearPlane) / (farPlane - nearPlane),
        -viewPosition.z
    );
}
