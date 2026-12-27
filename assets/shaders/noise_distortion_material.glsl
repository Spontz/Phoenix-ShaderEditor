#type vertex
#version 460 core

layout (location = 0) in vec3 aPos;
layout (location = 1) in vec3 aNormal;
layout (location = 2) in vec2 aTexCoords;
layout (location = 3) in vec3 aTangent;
layout (location = 4) in vec3 aBiTangent;
layout (location = 5) in uvec4 aBoneID;
layout (location = 6) in vec4 aBoneWeight;

const int MAX_BONES = 100;
uniform mat4 MVP;
uniform mat4 model;
uniform mat4 gBones[MAX_BONES];
uniform float t;
uniform float noiseScale = 2.5;
uniform float noiseSpeed = 0.4;
uniform vec3 noiseOffset = vec3(0.0);
uniform float distortionAmplitude = 0.12;

out vec2 vUv;
out vec3 vNormal;
out vec3 vTangent;
out vec3 vBiTangent;
out vec3 vWorldPos;
out vec3 vNoisePos;

float hash(vec3 point) {
    point = fract(point * 0.1031);
    point += dot(point, point.yzx + 33.33);
    return fract((point.x + point.y) * point.z);
}

float noise(vec3 point) {
    vec3 cell = floor(point);
    vec3 blend = fract(point);
    blend = blend * blend * (3.0 - 2.0 * blend);
    return mix(
        mix(mix(hash(cell), hash(cell + vec3(1, 0, 0)), blend.x),
            mix(hash(cell + vec3(0, 1, 0)), hash(cell + vec3(1, 1, 0)), blend.x), blend.y),
        mix(mix(hash(cell + vec3(0, 0, 1)), hash(cell + vec3(1, 0, 1)), blend.x),
            mix(hash(cell + vec3(0, 1, 1)), hash(cell + vec3(1)), blend.x), blend.y), blend.z);
}

float fractalNoise(vec3 point) {
    float value = 0.0;
    float weight = 0.5;
    for (int octave = 0; octave < 4; ++octave) {
        value += weight * noise(point);
        point = point * 2.03 + vec3(17.1, 9.2, 13.7);
        weight *= 0.5;
    }
    return value / 0.9375;
}

float displacement(vec3 position) {
    vec3 drift = vec3(0.31, 0.23, 0.17) * t * noiseSpeed;
    return (2.0 * fractalNoise(position * max(noiseScale, 0.001) + noiseOffset + drift) - 1.0)
         * distortionAmplitude;
}

void main() {
    vec3 normal = normalize(aNormal);
    vec3 helper = abs(normal.y) < 0.99 ? vec3(0, 1, 0) : vec3(1, 0, 0);
    vec3 tangent = length(aTangent) > 0.001 ? normalize(aTangent) : normalize(cross(helper, normal));
    tangent = normalize(tangent - normal * dot(tangent, normal));
    vec3 bitangent = cross(normal, tangent);
    float handedness = dot(bitangent, aBiTangent) < 0.0 ? -1.0 : 1.0;
    float height = displacement(aPos);
    // Differentiate the displacement so lighting and normal maps follow the deformed surface.
    float stepSize = 0.01 / max(noiseScale, 0.001);
    vec3 deformedTangent = tangent + normal * (displacement(aPos + tangent * stepSize) - height) / stepSize;
    vec3 deformedBitangent = bitangent + normal * (displacement(aPos + bitangent * stepSize) - height) / stepSize;
    vec3 deformedNormal = normalize(cross(deformedTangent, deformedBitangent));

    mat4 skinTransform = mat4(1.0);
    if (dot(aBoneWeight, vec4(1.0)) > 0.0) {
        skinTransform = mat4(0.0);
        for (int i = 0; i < 4; ++i) {
            if (aBoneWeight[i] > 0.0 && aBoneID[i] < uint(MAX_BONES)) {
                skinTransform += gBones[aBoneID[i]] * aBoneWeight[i];
            }
        }
    }
    vec4 position = skinTransform * vec4(aPos + normal * height, 1.0);
    mat3 surfaceTransform = mat3(model * skinTransform);
    vNormal = transpose(inverse(surfaceTransform)) * deformedNormal;
    vTangent = surfaceTransform * deformedTangent;
    vBiTangent = surfaceTransform * deformedBitangent * handedness;
    vWorldPos = vec3(model * position);
    vNoisePos = aPos;
    vUv = aTexCoords;
    gl_Position = MVP * position;
}

#type fragment
#version 460 core

in vec2 vUv;
in vec3 vNormal;
in vec3 vTangent;
in vec3 vBiTangent;
in vec3 vWorldPos;
in vec3 vNoisePos;
out vec4 FragColor;

uniform float t;
uniform float noiseScale = 2.5;
uniform float noiseSpeed = 0.4;
uniform vec3 noiseOffset = vec3(0.0);
uniform float dissolveAmount = 0.4;
uniform float edgeWidth = 0.035;
uniform vec3 edgeColor = vec3(0.85, 0.92, 1.0);
uniform float edgeStrength = 0.5;
uniform float uvDistortion = 0.025;

uniform sampler2D texture_diffuse1;
uniform sampler2D texture_normal1;
uniform sampler2D texture_height1;
uniform sampler2D texture_metalness1;
uniform sampler2D texture_roughness1;
uniform sampler2D texture_specular1;
uniform sampler2D texture_emissive1;
uniform bool hasDiffuseTexture = false;
uniform bool hasNormalMap = false;
uniform bool hasHeightMap = false;
uniform bool hasPbrTextures = false;
uniform bool hasPbrWorkflow = false;
uniform bool hasSpecularMap = false;
uniform bool hasEmissiveTexture = false;
uniform vec3 Mat_Kd = vec3(1.0);
uniform vec3 Mat_Ka = vec3(0.0);
uniform vec3 Mat_Ks = vec3(0.0);
uniform float Mat_KsStrenght = 0.0;
uniform float metallicFactor = 1.0;
uniform float roughnessFactor = 1.0;
uniform vec3 emissiveFactor = vec3(0.0);
uniform float materialOpacity = 1.0;
uniform float transmissionFactor = 0.0;
uniform vec3 lightPosition = vec3(3.0, 4.0, 5.0);
uniform vec3 lightColor = vec3(1.0);
uniform vec3 uCameraPos = vec3(0.0, 0.0, 4.0);
uniform float ambientStrength = 1.0;

// The fragment stage evaluates the same rest-space field for fine erosion independent of tessellation.
float hash(vec3 point) {
    point = fract(point * 0.1031);
    point += dot(point, point.yzx + 33.33);
    return fract((point.x + point.y) * point.z);
}

float noise(vec3 point) {
    vec3 cell = floor(point);
    vec3 blend = fract(point);
    blend = blend * blend * (3.0 - 2.0 * blend);
    return mix(
        mix(mix(hash(cell), hash(cell + vec3(1, 0, 0)), blend.x),
            mix(hash(cell + vec3(0, 1, 0)), hash(cell + vec3(1, 1, 0)), blend.x), blend.y),
        mix(mix(hash(cell + vec3(0, 0, 1)), hash(cell + vec3(1, 0, 1)), blend.x),
            mix(hash(cell + vec3(0, 1, 1)), hash(cell + vec3(1)), blend.x), blend.y), blend.z);
}

float fractalNoise(vec3 point) {
    float value = 0.0;
    float weight = 0.5;
    for (int octave = 0; octave < 4; ++octave) {
        value += weight * noise(point);
        point = point * 2.03 + vec3(17.1, 9.2, 13.7);
        weight *= 0.5;
    }
    return value / 0.9375;
}

const float PI = 3.14159265359;

void main() {
    vec3 drift = vec3(0.31, 0.23, 0.17) * t * noiseSpeed;
    vec3 noisePoint = vNoisePos * max(noiseScale, 0.001) + noiseOffset + drift;
    float field = fractalNoise(noisePoint);
    float threshold = clamp(dissolveAmount, 0.0, 1.0);
    if (threshold >= 1.0 || (threshold > 0.0 && field < threshold)) discard;

    vec2 warp = vec2(field, fractalNoise(noisePoint + vec3(5.2, 1.3, 7.1))) - 0.5;
    vec2 uv = vUv + warp * uvDistortion;
    vec3 albedo = hasDiffuseTexture ? texture(texture_diffuse1, uv).rgb : Mat_Kd;
    vec3 normal = normalize(vNormal);
    vec3 tangent = normalize(vTangent - normal * dot(vTangent, normal));
    float handedness = dot(cross(normal, tangent), vBiTangent) < 0.0 ? -1.0 : 1.0;
    mat3 tbn = mat3(tangent, cross(normal, tangent) * handedness, normal);
    if (hasNormalMap) {
        normal = normalize(tbn * (texture(texture_normal1, uv).rgb * 2.0 - 1.0));
    } else if (hasHeightMap) {
        float height = texture(texture_height1, uv).r;
        normal = normalize(normal + vec3(dFdx(height), dFdy(height), 0.0) * 0.5);
    }
    vec3 viewDirection = normalize(uCameraPos - vWorldPos);
    vec3 lightDirection = normalize(lightPosition - vWorldPos);
    vec3 halfway = normalize(viewDirection + lightDirection);
    float nDotL = max(dot(normal, lightDirection), 0.0);
    vec3 color;
    if (hasPbrWorkflow) {
        float metallic = clamp(hasPbrTextures ? texture(texture_metalness1, uv).b : metallicFactor, 0.0, 1.0);
        float roughness = clamp(hasPbrTextures ? texture(texture_roughness1, uv).g : roughnessFactor, 0.05, 1.0);
        float nDotV = max(dot(normal, viewDirection), 0.0001);
        float nDotH = max(dot(normal, halfway), 0.0);
        float a2 = pow(roughness, 4.0);
        float denominator = nDotH * nDotH * (a2 - 1.0) + 1.0;
        float distribution = a2 / (PI * denominator * denominator);
        float k = (roughness + 1.0) * (roughness + 1.0) / 8.0;
        float geometry = nDotV / (nDotV * (1.0 - k) + k)
                       * nDotL / max(nDotL * (1.0 - k) + k, 0.0001);
        vec3 f0 = mix(vec3(0.04), albedo, metallic);
        vec3 fresnel = f0 + (1.0 - f0) * pow(1.0 - max(dot(halfway, viewDirection), 0.0), 5.0);
        vec3 specular = distribution * geometry * fresnel / (4.0 * nDotV * nDotL + 0.0001);
        vec3 diffuse = (1.0 - fresnel) * (1.0 - metallic) * albedo / PI;
        color = (diffuse + specular) * lightColor * nDotL + albedo * 0.03;
        color = pow(color / (color + vec3(1.0)), vec3(1.0 / 2.2));
    } else {
        vec3 specularColor = hasSpecularMap ? texture(texture_specular1, uv).rgb * Mat_Ks : Mat_Ks;
        float specular = Mat_KsStrenght > 0.0 && nDotL > 0.0
            ? pow(max(dot(normal, halfway), 0.0), max(Mat_KsStrenght, 1.0)) : 0.0;
        color = (Mat_Ka + albedo * 0.08) * max(ambientStrength, 0.0)
              + (albedo * nDotL + specularColor * specular) * lightColor;
    }
    color += hasEmissiveTexture ? texture(texture_emissive1, uv).rgb * emissiveFactor : emissiveFactor;
    // Discarded fragments write neither color nor depth, exposing the scene behind the holes.
    float edge = threshold > 0.0 && edgeWidth > 0.0
        ? 1.0 - smoothstep(threshold, threshold + max(edgeWidth, 0.0001), field) : 0.0;
    color = mix(color, edgeColor, clamp(edge * edgeStrength, 0.0, 1.0));
    FragColor = vec4(color, min(materialOpacity, 1.0 - transmissionFactor));
}
