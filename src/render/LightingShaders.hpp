#pragma once
namespace starta::shaders {
inline constexpr auto vertex = R"(#version 330 core
layout(location=0) in vec3 position;
layout(location=1) in vec3 normal;
layout(location=2) in vec3 color;
layout(location=3) in vec2 uv;
uniform vec3 offset, scale, axisX, axisY, axisZ, forward, right;
uniform vec3 lightX0, lightY0, lightZ0, snap0;
uniform vec3 lightX1, lightY1, lightZ1, snap1;
uniform vec3 worldOriginMod;
uniform vec4 clipPlane;
uniform float aspect, focal, depthScale, depthBias;
uniform int depthPass;
out vec3 p, surfaceNormal, localNormal, localPos, worldTexPos, albedo, shadowClip0, shadowClip1;
out vec2 fragUv;
out float depth;
void main() {
    mat3 rotation = mat3(axisX, axisY, axisZ);
    vec3 scaled = position * scale;
    vec3 rotated = rotation * scaled;
    p = rotated + offset;
    gl_ClipDistance[0] = dot(vec4(p, 1.), clipPlane);
    shadowClip0 = vec3(dot(p, lightX0), dot(p, lightY0), dot(p, lightZ0)) + snap0;
    if (depthPass != 0) {
        gl_Position = vec4(shadowClip0, 1.);
        return;
    }
    shadowClip1 = vec3(dot(p, lightX1), dot(p, lightY1), dot(p, lightZ1)) + snap1;
    surfaceNormal = rotation * (normal / max(abs(scale), vec3(.0001)));
    localNormal = normal;
    localPos = scaled;
    worldTexPos = rotated + worldOriginMod;
    albedo = color;
    fragUv = uv;
    depth = dot(p, forward);
    gl_Position = vec4(dot(p, right) * focal / aspect, dot(p, cross(right, forward)) * focal,
                       depthScale * depth + depthBias, depth);
})";

inline constexpr auto depthFragment = R"(#version 330 core
void main() {}
)";

inline constexpr auto fragment = R"(#version 330 core
in vec3 p, surfaceNormal, localNormal, localPos, worldTexPos, albedo, shadowClip0, shadowClip1;
in vec2 fragUv;
in float depth;
uniform vec3 sunDirection, sunlight, ambient, groundFill, fogColor, tint;
uniform sampler2D sunDepth0, sunDepth1;
uniform sampler2D albedoMap, roughnessMap, detailMap, planarTex;
uniform samplerCube skyEnv, localEnv;
uniform vec2 invViewport;
uniform float horizon, emission, roughness, metallic, uvScale, envIntensity, localProbeBlend, timeSec;
uniform int shadowEnabled, cascadeCount, lightCount, linearOutput, pbrEnabled;
uniform int terrainMode, useTriplanar, hasAlbedoMap, hasRoughnessMap, hasUv, planarWater;
uniform vec3 lampPosition[8], lampColor[8], lampDir[8];
uniform float lampRange[8];
uniform vec2 lampCone[8];
out vec4 pixel;

const float PI = 3.14159265359;

vec3 srgbToLinear(vec3 c) {
    return mix(c / 12.92, pow((c + .055) / 1.055, vec3(2.4)), step(vec3(.04045), c));
}
vec3 toDisplay(vec3 c) {
    c = max(c, vec3(0.));
    return mix(c * 12.92, 1.055 * pow(c, vec3(1. / 2.4)) - .055, step(vec3(.0031308), c));
}
vec3 sampleTriplanar(sampler2D tex, vec3 pos, vec3 n, float scale) {
    vec3 w = pow(abs(n), vec3(4.));
    w /= max(w.x + w.y + w.z, 1e-4);
    vec3 x = texture(tex, pos.zy * scale).rgb;
    vec3 y = texture(tex, pos.xz * scale).rgb;
    vec3 z = texture(tex, pos.xy * scale).rgb;
    return x * w.x + y * w.y + z * w.z;
}
float sampleCascade(sampler2D map, vec3 clip, vec3 dx, vec3 dy) {
    if (any(greaterThanEqual(abs(clip), vec3(1.)))) return 1.;
    vec3 coord = clip * .5 + .5;
    ivec2 size = textureSize(map, 0);
    vec2 texel = 1. / vec2(size);
    float det = dx.x * dy.y - dx.y * dy.x;
    vec2 slope = abs(det) > 1.e-14 ? vec2(dx.z * dy.y - dy.z * dx.y,
                                          dx.x * dy.z - dy.x * dx.z) / det : vec2(0.);
    ivec2 center = ivec2(floor(coord.xy * vec2(size)));
    vec2 f = fract(coord.xy * vec2(size)) - .5;
    vec2 weights[3] = vec2[3](.5 * (.5 - f) * (.5 - f), .75 - f * f, .5 * (.5 + f) * (.5 + f));
    float lit = 0.;
    for (int x = -1; x <= 1; ++x) for (int y = -1; y <= 1; ++y) {
        ivec2 tap = clamp(center + ivec2(x, y), ivec2(0), size - 1);
        vec2 delta = (vec2(tap) + .5) * texel - coord.xy;
        float receiver = coord.z + dot(slope, delta);
        lit += weights[x + 1].x * weights[y + 1].y * step(receiver - .000012, texelFetch(map, tap, 0).r);
    }
    return lit;
}
float visibility(vec3 dx0, vec3 dy0, vec3 dx1, vec3 dy1) {
    if (shadowEnabled == 0) return 1.;
    float edge0 = max(abs(shadowClip0.x), abs(shadowClip0.y));
    if (cascadeCount <= 1) {
        float v0 = sampleCascade(sunDepth0, shadowClip0, dx0, dy0);
        return mix(v0, 1., smoothstep(.90, 1., edge0));
    }
    float edge1 = max(abs(shadowClip1.x), abs(shadowClip1.y));
    float v1 = mix(sampleCascade(sunDepth1, shadowClip1, dx1, dy1), 1., smoothstep(.90, 1., edge1));
    if (edge0 >= 1.) return v1;
    float v0 = sampleCascade(sunDepth0, shadowClip0, dx0, dy0);
    return mix(v0, v1, smoothstep(.82, .98, edge0));
}
vec3 evalBrdf(vec3 baseColor, vec3 N, vec3 V, vec3 L, float r, float m) {
    float NdotL = max(dot(N, L), 0.);
    if (NdotL <= 0.) return vec3(0.);
    vec3 H = normalize(V + L);
    float NdotV = max(dot(N, V), 1e-4);
    float NdotH = max(dot(N, H), 0.);
    float HdotV = max(dot(H, V), 0.);
    float a = r * r;
    float a2 = a * a;
    float denom = NdotH * NdotH * (a2 - 1.) + 1.;
    float D = a2 / max(PI * denom * denom, 1e-5);
    float k = (r + 1.) * (r + 1.) / 8.;
    float G = (NdotV / (NdotV * (1. - k) + k)) * (NdotL / (NdotL * (1. - k) + k));
    vec3 F0 = mix(vec3(.04), baseColor, m);
    vec3 F = F0 + (1. - F0) * pow(clamp(1. - HdotV, 0., 1.), 5.);
    vec3 spec = (D * G * F) / max(4. * NdotV * NdotL, 1e-4);
    vec3 kD = (1. - F) * (1. - m);
    return (kD * baseColor + spec) * NdotL;
}
void main() {
    vec3 n = normalize(surfaceNormal);
    vec3 V = normalize(-p);
    // Compute shadow derivatives in uniform control flow.
    vec3 dx0 = dFdx(shadowClip0), dy0 = dFdy(shadowClip0);
    vec3 dx1 = dFdx(shadowClip1), dy1 = dFdy(shadowClip1);

    vec3 baseLinear = srgbToLinear(albedo) * srgbToLinear(tint);
    float effRoughness = clamp(roughness, .04, 1.);
    float effMetallic = clamp(metallic, 0., 1.);

    if (terrainMode != 0) {
        // World-aligned triplanar terrain blending grass, dirt/soil and steep cliff strata.
        vec3 grassCol = sampleTriplanar(albedoMap, worldTexPos, n, uvScale);
        vec3 cliffCol = sampleTriplanar(roughnessMap, worldTexPos, n, uvScale * .75);
        vec3 dirtCol = sampleTriplanar(detailMap, worldTexPos, n, uvScale * 1.05);
        float cliffW = 1. - smoothstep(.56, .85, n.y);
        float dryW = smoothstep(.02, .24, albedo.r - albedo.g * .88);
        vec3 surface = mix(mix(grassCol, dirtCol, dryW), cliffCol, cliffW);
        float macro = .90 + .16 * sin(worldTexPos.x * .11) * cos(worldTexPos.z * .11);
        // Normalize around mid-albedo so biome vertex tints guide hue while textures add detail.
        baseLinear *= mix(vec3(1.), surface * 1.45 * macro, .78);
        effRoughness = mix(.88, .82, cliffW);
    } else if (hasAlbedoMap != 0 || hasRoughnessMap != 0) {
        vec2 boxUv = abs(localNormal.y) > .5 ? localPos.xz
                   : abs(localNormal.x) > .5 ? localPos.zy : localPos.xy;
        vec2 tc = (hasUv != 0 ? fragUv : boxUv) * uvScale;
        if (hasAlbedoMap != 0) {
            vec3 tex = useTriplanar != 0 ? sampleTriplanar(albedoMap, worldTexPos, n, uvScale)
                                         : texture(albedoMap, tc).rgb;
            baseLinear *= tex;
        }
        if (hasRoughnessMap != 0) {
            float rMap = useTriplanar != 0 ? sampleTriplanar(roughnessMap, worldTexPos, n, uvScale).r
                                           : texture(roughnessMap, tc).r;
            effRoughness = clamp(effRoughness * rMap, .04, 1.);
        }
    }

    vec3 fill = mix(groundFill, ambient, clamp(.5 + .5 * n.y, 0., 1.));
    float sunVis = visibility(dx0, dy0, dx1, dy1);
    vec3 lit;
    if (pbrEnabled == 0) {
        float incidence = max(dot(n, sunDirection), 0.);
        vec3 lighting = fill + sunlight * (incidence * sunVis);
        for (int i = 0; i < lightCount; ++i) {
            vec3 delta = lampPosition[i] - p;
            float d = length(delta);
            vec3 L = delta / max(d, .0001);
            float fade = max(1. - d / lampRange[i], 0.);
            float spot = lampCone[i].y > -.99 ? smoothstep(lampCone[i].y, lampCone[i].x, dot(-L, lampDir[i])) : 1.;
            lighting += lampColor[i] * max(dot(n, L), 0.) * fade * fade * spot;
        }
        lit = baseLinear * (lighting + emission);
    } else {
        float NdotV = max(dot(n, V), 1e-4);
        vec3 F0 = mix(vec3(.04), baseLinear, effMetallic);
        vec3 Fenv = F0 + (max(vec3(1. - effRoughness), F0) - F0) * pow(1. - NdotV, 5.);
        vec3 diffuseAmbient = (1. - Fenv) * (1. - effMetallic) * baseLinear * fill;
        vec3 direct = evalBrdf(baseLinear, n, V, sunDirection, effRoughness, effMetallic) * sunlight * sunVis;
        for (int i = 0; i < lightCount; ++i) {
            vec3 delta = lampPosition[i] - p;
            float d = length(delta);
            vec3 L = delta / max(d, .0001);
            float fade = max(1. - d / lampRange[i], 0.);
            float spot = lampCone[i].y > -.99 ? smoothstep(lampCone[i].y, lampCone[i].x, dot(-L, lampDir[i])) : 1.;
            direct += evalBrdf(baseLinear, n, V, L, effRoughness, effMetallic) * lampColor[i] * fade * fade * spot;
        }
        vec3 R = reflect(-V, n);
        float mip = effRoughness * 6.;
        vec3 env = textureLod(skyEnv, R, mip).rgb;
        if (localProbeBlend > .001)
            env = mix(env, textureLod(localEnv, R, mip).rgb, localProbeBlend);
        // Subdue environment reflection on very rough matte surfaces so soil stays matte.
        float gloss = (1. - effRoughness) * (1. - effRoughness);
        vec3 envSpec = env * Fenv * envIntensity * mix(.12, 1., gloss);
        lit = diffuseAmbient + direct + envSpec + baseLinear * emission;

        if (planarWater != 0) {
            vec2 screenUv = gl_FragCoord.xy * invViewport;
            vec2 ripple = vec2(sin(worldTexPos.x * 2.4 + timeSec * 1.9),
                               cos(worldTexPos.z * 2.6 - timeSec * 1.5)) * .0035;
            vec2 refUv = clamp(vec2(screenUv.x, 1. - screenUv.y) + ripple, vec2(.002), vec2(.998));
            vec3 waterRef = texture(planarTex, refUv).rgb;
            float fresnel = .04 + .96 * pow(1. - NdotV, 5.);
            lit = mix(lit, waterRef, clamp(fresnel * .92, .08, .92));
        }
    }

    vec3 outLinear = mix(lit, fogColor, smoothstep(.13 * horizon, horizon, max(depth, 0.)));
    pixel = vec4(linearOutput != 0 ? outLinear : toDisplay(outLinear), 1.);
})";
} // namespace starta::shaders
