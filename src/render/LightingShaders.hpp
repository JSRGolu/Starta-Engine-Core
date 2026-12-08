#pragma once
namespace starta::shaders {
inline constexpr auto vertex = R"(#version 330 core
layout(location=0) in vec3 position;
layout(location=1) in vec3 normal;
layout(location=2) in vec3 color;
layout(location=3) in vec2 uv;
layout(location=4) in vec4 instCol0;        // xyz = world col0, w = relOffset.x
layout(location=5) in vec4 instCol1;        // xyz = world col1, w = relOffset.y
layout(location=6) in vec4 instCol2;        // xyz = world col2, w = relOffset.z
layout(location=7) in vec4 instTintEm;      // rgb = combined tint, a = emission
layout(location=8) in vec4 instOriginProbe; // xyz = worldOriginMod, w = localProbeBlend
layout(location=9) in vec4 aJoints;         // 4 bone indices (0..127)
layout(location=10) in vec4 aWeights;       // 4 normalized bone weights

layout(std140) uniform FrameBlock {
    vec4 forwardAspect;
    vec4 rightFocal;
    vec4 projParams;
    vec4 sunDirTime;
    vec4 sunlightHorizon;
    vec4 ambientEnv;
    vec4 groundFillFlags;
    vec4 fogShadowFlags;
    vec4 clipPlane;
    vec4 lightX0SnapX;
    vec4 lightY0SnapY;
    vec4 lightZ0SnapZ;
    vec4 lightX1SnapX;
    vec4 lightY1SnapY;
    vec4 lightZ1SnapZ;
    vec4 lampPosRange[8];
    vec4 lampColInner[8];
    vec4 lampDirOuter[8];
    vec4 lightMeta;
};

layout(std140) uniform BoneBlock {
    mat4 bones[128];
};

uniform vec3 offset, col0, col1, col2, worldOriginMod, tint;
uniform float emission, localProbeBlend;
uniform int depthPass, instanced, skinned;

out vec3 p, surfaceNormal, localNormal, localPos, worldTexPos, albedo, vTint, shadowClip0, shadowClip1;
out vec2 fragUv;
out float depth, vEmission, vProbeBlend;

void main() {
    vec3 c0, c1, c2, off, originMod;
    if (instanced != 0) {
        c0 = instCol0.xyz;
        c1 = instCol1.xyz;
        c2 = instCol2.xyz;
        off = vec3(instCol0.w, instCol1.w, instCol2.w);
        vTint = instTintEm.rgb;
        vEmission = instTintEm.a;
        originMod = instOriginProbe.xyz;
        vProbeBlend = instOriginProbe.w;
    } else {
        c0 = col0;
        c1 = col1;
        c2 = col2;
        off = offset;
        vTint = tint;
        vEmission = emission;
        originMod = worldOriginMod;
        vProbeBlend = localProbeBlend;
    }

    vec3 pos = position;
    vec3 nrm = normal;
    if (skinned != 0) {
        ivec4 j = clamp(ivec4(aJoints + 0.5), ivec4(0), ivec4(127));
        mat4 skinMat = bones[j.x] * aWeights.x
                     + bones[j.y] * aWeights.y
                     + bones[j.z] * aWeights.z
                     + bones[j.w] * aWeights.w;
        pos = (skinMat * vec4(position, 1.0)).xyz;
        nrm = mat3(skinMat) * normal;
    }

    vec3 rotated = c0 * pos.x + c1 * pos.y + c2 * pos.z;
    p = rotated + off;
    gl_ClipDistance[0] = dot(vec4(p, 1.), clipPlane);

    vec3 snap0 = vec3(lightX0SnapX.w, lightY0SnapY.w, lightZ0SnapZ.w);
    shadowClip0 = vec3(dot(p, lightX0SnapX.xyz), dot(p, lightY0SnapY.xyz), dot(p, lightZ0SnapZ.xyz)) + snap0;
    if (depthPass == 1) {
        gl_Position = vec4(shadowClip0, 1.);
        return;
    }

    vec3 forward = forwardAspect.xyz;
    float aspect = forwardAspect.w;
    vec3 right = rightFocal.xyz;
    float focal = rightFocal.w;
    depth = dot(p, forward);
    gl_Position = vec4(dot(p, right) * focal / aspect, dot(p, cross(right, forward)) * focal,
                       projParams.x * depth + projParams.y, depth);
    if (depthPass == 2) {
        return;
    }

    vec3 snap1 = vec3(lightX1SnapX.w, lightY1SnapY.w, lightZ1SnapZ.w);
    shadowClip1 = vec3(dot(p, lightX1SnapX.xyz), dot(p, lightY1SnapY.xyz), dot(p, lightZ1SnapZ.xyz)) + snap1;

    // Exact cofactor normal matrix handles arbitrary nested rotations, non-uniform and negative scales.
    vec3 adj0 = cross(c1, c2);
    vec3 adj1 = cross(c2, c0);
    vec3 adj2 = cross(c0, c1);
    float det = dot(c0, adj0);
    float invDet = det < 0. ? -1. / max(-det, 1e-12) : 1. / max(det, 1e-12);
    surfaceNormal = (adj0 * nrm.x + adj1 * nrm.y + adj2 * nrm.z) * invDet;

    localNormal = nrm;
    localPos = pos * vec3(length(c0), length(c1), length(c2));
    worldTexPos = rotated + originMod;
    albedo = color;
    fragUv = uv;
})";

inline constexpr auto depthFragment = R"(#version 330 core
void main() {}
)";

inline constexpr auto fragment = R"(#version 330 core
layout(std140) uniform FrameBlock {
    vec4 forwardAspect;
    vec4 rightFocal;
    vec4 projParams;
    vec4 sunDirTime;
    vec4 sunlightHorizon;
    vec4 ambientEnv;
    vec4 groundFillFlags;
    vec4 fogShadowFlags;
    vec4 clipPlane;
    vec4 lightX0SnapX;
    vec4 lightY0SnapY;
    vec4 lightZ0SnapZ;
    vec4 lightX1SnapX;
    vec4 lightY1SnapY;
    vec4 lightZ1SnapZ;
    vec4 lampPosRange[8];
    vec4 lampColInner[8];
    vec4 lampDirOuter[8];
    vec4 lightMeta;
};

in vec3 p, surfaceNormal, localNormal, localPos, worldTexPos, albedo, vTint, shadowClip0, shadowClip1;
in vec2 fragUv;
in float depth, vEmission, vProbeBlend;

uniform sampler2D sunDepth0, sunDepth1;
uniform sampler2D albedoMap, roughnessMap, detailMap, planarTex;
uniform sampler2D normalMap, heightMap, emissiveMap, aoMap;
uniform samplerCube skyEnv, localEnv;
uniform float roughness, metallic, uvScale, normalStrength, heightScale, aoStrength;
uniform vec3 emissiveColor;
uniform int pbrEnabled, terrainMode, useTriplanar, hasAlbedoMap, hasRoughnessMap, hasUv, planarWater;
uniform int hasNormalMap, hasHeightMap, hasEmissiveMap, hasAoMap, packedMr;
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
vec3 sampleTriplanarNormal(sampler2D tex, vec3 pos, vec3 n, float scale, float strength) {
    vec3 w = pow(abs(n), vec3(4.));
    w /= max(w.x + w.y + w.z, 1e-4);
    vec3 tnX = texture(tex, pos.zy * scale).xyz * 2. - 1.;
    vec3 tnY = texture(tex, pos.xz * scale).xyz * 2. - 1.;
    vec3 tnZ = texture(tex, pos.xy * scale).xyz * 2. - 1.;
    tnX.xy *= strength;
    tnY.xy *= strength;
    tnZ.xy *= strength;
    vec3 nX = vec3(n.x, tnX.y + n.y, tnX.x + n.z);
    vec3 nY = vec3(tnY.x + n.x, n.y, tnY.y + n.z);
    vec3 nZ = vec3(tnZ.x + n.x, tnZ.y + n.y, n.z);
    return normalize(nX * w.x + nY * w.y + nZ * w.z);
}
bool buildCotangentFrame(vec3 N, vec3 pos, vec2 uv, out mat3 TBN) {
    vec3 dp1 = dFdx(pos);
    vec3 dp2 = dFdy(pos);
    vec2 duv1 = dFdx(uv);
    vec2 duv2 = dFdy(uv);
    vec3 dp2perp = cross(dp2, N);
    vec3 dp1perp = cross(N, dp1);
    vec3 T = dp2perp * duv1.x + dp1perp * duv2.x;
    vec3 B = dp2perp * duv1.y + dp1perp * duv2.y;
    float maxLen2 = max(dot(T, T), dot(B, B));
    if (maxLen2 < 1e-10) {
        TBN = mat3(1.0);
        return false;
    }
    float invmax = inversesqrt(maxLen2);
    TBN = mat3(T * invmax, B * invmax, N);
    return true;
}
vec2 parallaxUv(vec2 uv, vec3 viewDirTs, float scale) {
    const float numLayers = 8.0;
    float layerDepth = 1.0 / numLayers;
    float currentLayerDepth = 0.0;
    vec2 P = viewDirTs.xy / max(viewDirTs.z, 0.25) * scale;
    vec2 deltaUv = P / numLayers;
    vec2 currentUv = uv;
    float currentDepthMap = 1.0 - texture(heightMap, currentUv).r;
    for (int i = 0; i < 8; ++i) {
        if (currentLayerDepth >= currentDepthMap) break;
        currentUv -= deltaUv;
        currentDepthMap = 1.0 - texture(heightMap, currentUv).r;
        currentLayerDepth += layerDepth;
    }
    vec2 prevUv = currentUv + deltaUv;
    float afterDepth = currentDepthMap - currentLayerDepth;
    float beforeDepth = (1.0 - texture(heightMap, prevUv).r) - (currentLayerDepth - layerDepth);
    float denom = afterDepth - beforeDepth;
    float weight = abs(denom) > 1e-5 ? clamp(afterDepth / denom, 0.0, 1.0) : 0.0;
    return mix(currentUv, prevUv, weight);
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
        lit += weights[x + 1].x * weights[y + 1].y * step(receiver - .00005, texelFetch(map, tap, 0).r);
    }
    return lit;
}
float visibility(int shadowEnabled, int cascadeCount, vec3 dx0, vec3 dy0, vec3 dx1, vec3 dy1) {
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
    vec3 dx0 = dFdx(shadowClip0), dy0 = dFdy(shadowClip0);
    vec3 dx1 = dFdx(shadowClip1), dy1 = dFdy(shadowClip1);

    vec3 sunDirection = sunDirTime.xyz;
    float timeSec = sunDirTime.w;
    vec3 sunlight = sunlightHorizon.xyz;
    float horizon = sunlightHorizon.w;
    vec3 ambient = ambientEnv.xyz;
    float envIntensity = ambientEnv.w;
    vec3 groundFill = groundFillFlags.xyz;
    int linearOutput = int(groundFillFlags.w + .5);
    vec3 fogColor = fogShadowFlags.xyz;
    int sFlags = int(fogShadowFlags.w + .5);
    int shadowEnabled = sFlags & 1;
    int cascadeCount = sFlags >> 1;
    int lightCount = int(lightMeta.x + .5);
    vec2 invViewport = projParams.zw;

    vec3 baseLinear = srgbToLinear(albedo) * srgbToLinear(vTint);
    float effRoughness = clamp(roughness, .04, 1.);
    float effMetallic = clamp(metallic, 0., 1.);
    float matAo = 1.;
    vec3 emissiveTerm = vec3(0.);

    if (terrainMode != 0) {
        vec3 grassCol = sampleTriplanar(albedoMap, worldTexPos, n, uvScale);
        vec3 cliffCol = sampleTriplanar(roughnessMap, worldTexPos, n, uvScale * .75);
        vec3 dirtCol = sampleTriplanar(detailMap, worldTexPos, n, uvScale * 1.05);
        float cliffW = 1. - smoothstep(.56, .85, n.y);
        float dryW = smoothstep(.02, .24, albedo.r - albedo.g * .88);
        vec3 surface = mix(mix(grassCol, dirtCol, dryW), cliffCol, cliffW);
        float macro = .90 + .16 * sin(worldTexPos.x * .11) * cos(worldTexPos.z * .11);
        baseLinear *= mix(vec3(1.), surface * 1.45 * macro, .78);
        effRoughness = mix(.88, .82, cliffW);
    } else if (hasAlbedoMap != 0 || hasRoughnessMap != 0 || hasNormalMap != 0 ||
               hasHeightMap != 0 || hasEmissiveMap != 0 || hasAoMap != 0) {
        if (useTriplanar != 0) {
            vec3 geomN = n;
            if (hasAlbedoMap != 0)
                baseLinear *= sampleTriplanar(albedoMap, worldTexPos, geomN, uvScale);
            if (hasRoughnessMap != 0) {
                vec3 rm = sampleTriplanar(roughnessMap, worldTexPos, geomN, uvScale);
                effRoughness = clamp(effRoughness * rm.r, .04, 1.);
                if (packedMr != 0)
                    effMetallic = clamp(effMetallic * rm.g, 0., 1.);
            }
            if (hasAoMap != 0) {
                float aoSample = sampleTriplanar(aoMap, worldTexPos, geomN, uvScale).r;
                matAo = mix(1., aoSample, aoStrength);
            }
            if (hasEmissiveMap != 0)
                emissiveTerm = sampleTriplanar(emissiveMap, worldTexPos, geomN, uvScale) * emissiveColor;
            if (hasNormalMap != 0 && normalStrength > .0001)
                n = sampleTriplanarNormal(normalMap, worldTexPos, geomN, uvScale, normalStrength);
        } else {
            vec2 boxUv = abs(localNormal.y) > .5 ? localPos.xz
                       : abs(localNormal.x) > .5 ? localPos.zy : localPos.xy;
            vec2 tc = (hasUv != 0 ? fragUv : boxUv) * uvScale;
            mat3 TBN;
            bool hasTbn = (hasHeightMap != 0 || hasNormalMap != 0)
                              ? buildCotangentFrame(n, p, tc, TBN)
                              : false;
            if (hasHeightMap != 0 && heightScale > .0001 && hasTbn) {
                vec3 viewTs = normalize(vec3(dot(V, TBN[0]), dot(V, TBN[1]), dot(V, TBN[2])));
                tc = parallaxUv(tc, viewTs, heightScale);
            }
            if (hasAlbedoMap != 0)
                baseLinear *= texture(albedoMap, tc).rgb;
            if (hasRoughnessMap != 0) {
                vec4 rm = texture(roughnessMap, tc);
                effRoughness = clamp(effRoughness * rm.r, .04, 1.);
                if (packedMr != 0)
                    effMetallic = clamp(effMetallic * rm.g, 0., 1.);
            }
            if (hasAoMap != 0)
                matAo = mix(1., texture(aoMap, tc).r, aoStrength);
            if (hasEmissiveMap != 0)
                emissiveTerm = texture(emissiveMap, tc).rgb * emissiveColor;
            if (hasNormalMap != 0 && normalStrength > .0001 && hasTbn) {
                vec3 tn = texture(normalMap, tc).xyz * 2. - 1.;
                tn.xy *= normalStrength;
                n = normalize(TBN * tn);
            }
        }
    }

    vec3 fill = mix(groundFill, ambient, clamp(.5 + .5 * n.y, 0., 1.));
    float sunVis = visibility(shadowEnabled, cascadeCount, dx0, dy0, dx1, dy1);
    vec3 lit;
    if (pbrEnabled == 0) {
        float incidence = max(dot(n, sunDirection), 0.);
        vec3 lighting = fill * matAo + sunlight * (incidence * sunVis);
        for (int i = 0; i < lightCount; ++i) {
            vec3 delta = lampPosRange[i].xyz - p;
            float d = length(delta);
            vec3 L = delta / max(d, .0001);
            float fade = max(1. - d / lampPosRange[i].w, 0.);
            float outerCos = lampDirOuter[i].w;
            float innerCos = lampColInner[i].w;
            float spot = outerCos > -.99 ? smoothstep(outerCos, innerCos, dot(-L, lampDirOuter[i].xyz)) : 1.;
            lighting += lampColInner[i].xyz * max(dot(n, L), 0.) * fade * fade * spot;
        }
        lit = baseLinear * (lighting + vEmission) + emissiveTerm;
    } else {
        float NdotV = max(dot(n, V), 1e-4);
        vec3 F0 = mix(vec3(.04), baseLinear, effMetallic);
        vec3 Fenv = F0 + (max(vec3(1. - effRoughness), F0) - F0) * pow(1. - NdotV, 5.);
        vec3 diffuseAmbient = (1. - Fenv) * (1. - effMetallic) * baseLinear * fill * matAo;
        vec3 direct = evalBrdf(baseLinear, n, V, sunDirection, effRoughness, effMetallic) * sunlight * sunVis;
        for (int i = 0; i < lightCount; ++i) {
            vec3 delta = lampPosRange[i].xyz - p;
            float d = length(delta);
            vec3 L = delta / max(d, .0001);
            float fade = max(1. - d / lampPosRange[i].w, 0.);
            float outerCos = lampDirOuter[i].w;
            float innerCos = lampColInner[i].w;
            float spot = outerCos > -.99 ? smoothstep(outerCos, innerCos, dot(-L, lampDirOuter[i].xyz)) : 1.;
            direct += evalBrdf(baseLinear, n, V, L, effRoughness, effMetallic) * lampColInner[i].xyz * fade * fade * spot;
        }
        vec3 R = reflect(-V, n);
        float mip = effRoughness * 6.;
        vec3 env = textureLod(skyEnv, R, mip).rgb;
        if (vProbeBlend > .001)
            env = mix(env, textureLod(localEnv, R, mip).rgb, vProbeBlend);
        float gloss = (1. - effRoughness) * (1. - effRoughness);
        vec3 envSpec = env * Fenv * envIntensity * mix(.12, 1., gloss) * matAo;
        lit = diffuseAmbient + direct + envSpec + baseLinear * vEmission + emissiveTerm;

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
