#version 450
#extension GL_GOOGLE_include_directive : require

layout(location = 0) in vec2 uv;
layout(location = 1) in vec4 color;
layout(location = 2) in vec3 normal;
layout(location = 3) in vec4 fog;
layout(location = 4) in float lighting;
layout(location = 5) in vec3 environmentLight;
layout(location = 7) in float shadowReception;
layout(location = 8) in vec3 viewDirection;
layout(location = 9) in vec3 worldPositionIn;
layout(location = 10) in float atmosphereEnabled;
layout(location = 11) in vec4 roadPaint;
layout(location = 0) out vec4 outColor;
layout(set = 2, binding = 0) uniform sampler2D materialTexture;
layout(set = 2, binding = 1) uniform sampler2DShadow shadowMap;
layout(set = 2, binding = 2) uniform sampler2D roadAtlas;
#include "native_scene_light.glsl"
#include "native_atmosphere.glsl"
#include "native_spot.glsl"
#include "native_sun_shadow.glsl"
struct LampPatch {
    vec4 bounds;
    vec4 emission;
};
layout(set = 3, binding = 1, std140) uniform NativeMaterial {
    vec4 baseColor;
    vec4 emissiveAndShading;
    vec4 surface;
    LampPatch lamps[8];
    vec4 roadPreview;
} material;

vec3 reflectedSky(vec3 direction) {
    if (direction.y >= 0.0)
        return mix(sceneLight.skyHorizon.rgb, sceneLight.skyTop.rgb,
                   smoothstep(0.0, 0.8, direction.y));
    return mix(sceneLight.skyHorizon.rgb, sceneLight.skyBottom.rgb,
               smoothstep(0.0, 0.55, -direction.y));
}

// Smooth variation in metres, independent of the road mesh and source UVs.
float asphaltHash(vec2 cell) {
    vec3 p = fract(vec3(cell.xyx) * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z);
}

// Continuous, overlapping bands of aggregate. Trilinear-style weighting in
// screen space keeps the centimetre-scale detail from becoming stipple.
float pavementNoise(vec2 p) {
    vec2 cell = floor(p);
    vec2 t = fract(p);
    t = t * t * (3.0 - 2.0 * t);
    return mix(mix(asphaltHash(cell), asphaltHash(cell + vec2(1, 0)), t.x),
               mix(asphaltHash(cell + vec2(0, 1)), asphaltHash(cell + 1.0), t.x), t.y);
}

float aggregateBand(vec2 p, vec2 major, float footprint, float scale) {
    float detail = 1.0 - smoothstep(0.46, 1.45, footprint * scale);
    if (detail <= 0.0) return 0.0;
    vec2 offset = major * 0.24 * scale;
    return (0.5 * (pavementNoise(p * scale - offset) +
                   pavementNoise(p * scale + offset)) - 0.5) * detail;
}

float pavementAggregate(vec2 p, vec2 dx, vec2 dy, float junction) {
    float x = length(dx), y = length(dy);
    vec2 major = x > y ? dx : dy;
    float footprint = max(min(x, y), max(x, y) * 0.39);
    return mix(0.09, 0.15, junction) * aggregateBand(p + 11.7, major, footprint, 1.3) +
           mix(0.15, 0.24, junction) * aggregateBand(p -  5.2, major, footprint, 4.7) +
           mix(0.27, 0.32, junction) * aggregateBand(p + 27.5, major, footprint, 13.9) +
           mix(0.32, 0.37, junction) * aggregateBand(p -  2.1, major, footprint, 36.3) +
           0.22 * aggregateBand(p +  9.2, major, footprint, 63.8);
}

float paintCoverage(float distance, float halfWidth, float footprint) {
    float a = max(footprint * 0.5, 0.008);
    return (clamp(distance + halfWidth + a, 0.0, 2.0 * a) -
            clamp(distance - halfWidth + a, 0.0, 2.0 * a)) / (2.0 * a);
}

vec3 sampleRoadAtlas(vec2 uv, vec2 dx, vec2 dy) {
    vec4 t = textureGrad(materialTexture, uv, dx, dy);
    return t.rgb / max(t.a, 0.001);
}

vec3 asphaltWithoutPaint(vec3 original, vec2 uv, vec2 dx, vec2 dy) {
    float column = uv.x * 256.0 - 0.5;
    // The source atlas has two white strips. Fill just those strips from
    // the asphalt immediately on either side at the same texture row.
    float edge = column < 128.0 ? 14.0 : 241.0;
    float offset = column - edge;
    if (abs(offset) >= 9.0) return original;
    // A wide filter in U would sample the stripe we are replacing.
    dx.x = dy.x = 0.0;
    vec3 left = sampleRoadAtlas(vec2((edge - 9.0 + 0.5) / 256.0, uv.y), dx, dy);
    vec3 right = sampleRoadAtlas(vec2((edge + 9.0 + 0.5) / 256.0, uv.y), dx, dy);
    vec3 asphalt = mix(left, right, smoothstep(-9.0, 9.0, offset));
    return mix(original, asphalt, 1.0 - smoothstep(5.5, 9.0, abs(offset)));
}

float wheelWear(float lateral, float centre) {
    float offset = abs(lateral - centre);
    float lane = 1.0 - smoothstep(0.75, 1.92, offset);
    float wheels = 1.0 - smoothstep(0.15, 0.56, abs(offset - 0.81));
    return 0.55 * lane + 0.45 * wheels;
}

float trafficWear(float station, float lateral, float roadWidth) {
    // Average traffic paths. The broader lane is the polished asphalt,
    // and the two narrower tracks collect more rubber over time.
    float s = station * 0.087;
    float wander = 0.26 * (pavementNoise(vec2(s, 4.7)) - 0.5);
    float bend = smoothstep(3634.0, 3687.0, station) *
                 (1.0 - smoothstep(3706.0, 3757.0, station));
    float fourLanes = smoothstep(3749.0, 3761.0, station) *
                    (1.0 - smoothstep(4298.0, 4310.0, station));
    float inner = mix(clamp(roadWidth * 0.22, 2.1, 3.65), roadWidth * 0.125, fourLanes);
    float positive = wheelWear(lateral, inner + wander - 0.96 * bend);
    float negative = wheelWear(lateral, -inner - wander + 0.66 * bend);
    float wear = max(positive, negative * 0.85);
    if (fourLanes > 0.0) {
        float outer = roadWidth * 0.375;
        wear = max(wear, 0.68 * fourLanes * max(wheelWear(lateral, outer + wander),
                                               wheelWear(lateral, -outer + wander)));
    }
    return wear * mix(0.78, 1.0, pavementNoise(vec2(s * 1.65, 6.0 + lateral * 0.19)));
}

vec3 trialAsphalt(vec3 original, vec3 position, vec2 atlasUV, out float coverage) {
    coverage = 0.0;
    vec2 p = position.xz / 32.0;
    vec2 dx = dFdx(p), dy = dFdy(p);
    vec2 uvDx = dFdx(atlasUV), uvDy = dFdy(atlasUV);
    float distanceAlong = roadPaint.x * 12.0;
    float lateral = roadPaint.y;
    float roadWidth = roadPaint.z + roadPaint.w;
    float laneDistance = abs(lateral);
    float lanesAcross = 0.25 * roadWidth;
    // Four lanes on the long seafront straight. The added lane dividers
    // start and end at complete dashes, so they can merge into the bend.
    float dashStation = floor(roadPaint.x) * 12.0;
    if (dashStation >= 3756.0 && dashStation <= 4296.0)
        laneDistance = min(laneDistance, abs(abs(lateral) - lanesAcross));
    float lane = paintCoverage(laneDistance, 0.095, fwidth(lateral));
    float dashDistance = abs(fract(roadPaint.x) - 0.5) * 12.0;
    lane *= paintCoverage(dashDistance, 2.8, fwidth(distanceAlong));
    float leftEdge = roadPaint.z - 0.92;
    float rightEdge = roadPaint.w - 0.92;
    // Leave the whole mouth of the adjoining road open, including the
    // merge taper. A continuous edge there would read as a barrier.
    float openMouth = smoothstep(3642.0, 3650.0, distanceAlong) *
                      (1.0 - smoothstep(3712.0, 3720.0, distanceAlong));
    float shoulder = max(paintCoverage(leftEdge, 0.105, fwidth(leftEdge)),
                         paintCoverage(rightEdge, 0.105, fwidth(rightEdge)) * (1.0 - openMouth));

    bool paintedRoad = roadWidth > 1.0;
    vec2 tile = (paintedRoad ? vec2(lateral, distanceAlong) : p.yx) / vec2(15.0, 11.0);
    vec2 tileDx = dFdx(tile), tileDy = dFdy(tile);
    vec2 branchEdge = min(position.xz - vec2(20675.0, -10630.0),
                          vec2(26000.0, -9420.0) - position.xz);
    bool atFork = min(branchEdge.x, branchEdge.y) >= -64.0 &&
                  abs(position.y + 6000.0) < 29.0;
    bool branch = !paintedRoad && material.roadPreview.x <= 3.5 && atFork;
    if (!paintedRoad && !branch) return original;
    coverage = 1.0;
    float materialKind = material.roadPreview.x;
    bool preserveMarkings = materialKind > 4.5;
    bool tunnel = materialKind > 5.5;
    vec3 base = original;
    float paint = 0.0;
    if (materialKind < 1.5) {
        base = asphaltWithoutPaint(original, atlasUV, uvDx, uvDy);
    } else if (!preserveMarkings || tunnel) {
        // Use the original wheel-worn pavement even where the source face
        // shares its material page with lamps, signs or special road pieces.
        vec2 atlas = 1.0 - abs(fract(tile * 0.5) * 2.0 - 1.0);
        atlas.x = 0.115 + atlas.x * 0.77;
        vec2 scale = vec2(0.77, 1.0) * sign(0.5 - fract(tile * 0.5));
        vec4 sampleColor = textureGrad(roadAtlas, atlas, tileDx * scale, tileDy * scale);
        base = sampleColor.rgb / max(sampleColor.a, 0.001);
    }
    float wear = 0.0;
    if (paintedRoad && (!preserveMarkings || tunnel)) {
        paint = max(lane, shoulder);
        const vec4 markedTurns[] = vec4[](
            vec4(151.0, 38.0, -1.0, 0.28), vec4(773.0, 61.0, -1.0, 0.38),
            vec4(2256.0, 54.0, -1.0, 0.43), vec4(3221.0, 35.0, 1.0, 0.33),
            vec4(3650.0, 63.0, 1.0, 0.26));
        for (int i = 0; i < markedTurns.length(); i++) {
            vec4 profile = markedTurns[i];
            float turn = (distanceAlong - profile.x) / profile.y;
            if (abs(turn) >= 1.0) continue;
            float drift = profile.z * (1.6 + 1.65 * sin(turn * 2.1));
            float track = min(abs(lateral - drift - 0.72), abs(lateral - drift + 0.72));
            float lengthwise = smoothstep(-1.0, -0.5, turn) *
                               (1.0 - smoothstep(0.40, 1.0, turn));
            wear = max(wear, profile.w * lengthwise *
                             (1.0 - smoothstep(0.12, 0.46, track)));
        }
    }
    // Carry one asphalt mix from the approach through the entire turn,
    // with transverse construction joints outside the merge.
    float jointStation = distanceAlong + lateral * 0.07;
    float footprint = max(fwidth(jointStation), 0.016);
    float junction = branch ? 1.0 :
        smoothstep(3629.0 - footprint, 3629.0 + footprint, jointStation) *
        (1.0 - smoothstep(3778.0 - footprint, 3778.0 + footprint, jointStation));
    if (paintedRoad && !preserveMarkings) {
        float joint = min(abs(jointStation - 3629.0), abs(jointStation - 3778.0));
        base *= 1.0 - 0.16 * paintCoverage(joint, 0.035, footprint);
    }
    float aggregate = 0.42 * pavementAggregate(p, dx, dy, junction);
    if (paintedRoad && !preserveMarkings) {
        float traffic = trafficWear(distanceAlong, lateral, roadWidth);
        // The road atlas already shows wear on its main straights.
        float response = mix(materialKind < 1.5 ? 0.24 : 0.64, 1.0, junction);
        float polish = response * traffic;
        float verge = 1.0 - smoothstep(0.45, 2.5, min(roadPaint.z, roadPaint.w));
        // Dust and loose aggregate collect where traffic rarely reaches.
        float grit = verge * (1.0 - traffic) * response;
        base *= (1.0 - 0.24 * polish) *
                (vec3(1.0) + grit * vec3(0.09, 0.071, 0.040));
        aggregate *= 1.0 - mix(0.53, 0.32, junction) * polish;
    } else if (branch) {
        // The closed arm retains its rougher, dusty finish.
        float dust = mix(0.25, 1.0, pavementNoise(p * 0.29 + 16.0));
        base *= vec3(1.0) + dust * vec3(0.059, 0.046, 0.027);
    }
    if (wear > 0.0) {
        float breakup = junction > 0.0
            ? mix(0.35, 1.0, pavementNoise(p * vec2(0.9, 4.0)))
            : mix(0.70, 1.0, asphaltHash(floor(p * vec2(1.5, 4.0))));
        base *= 1.0 - wear * breakup;
    }
    base *= 1.0 + aggregate * (1.0 - paint);
    vec3 stripe = tunnel ? vec3(0.73, 0.56, 0.26) : vec3(0.68, 0.70, 0.68);
    return mix(base, stripe, paint);
}

// Follow each channel across its rock face. All coordinates are in metres so
// the pattern continues across triangle edges and the original atlas seams.
vec3 coastalWaterfall(vec3 metres, float seconds) {
    float lateral = metres.z;
    float bed = metres.z > -1100.0 ? -184.52 : -181.57;
    float height = max(metres.y - bed, 0.0);
    float impact = 1.0 - smoothstep(0.0, 3.5, height);
    // Travelling noise at two speeds separates the falling ribbons from the
    // finer droplets. Sub-pixel strands fade before they begin to shimmer.
    float drift = pavementNoise(vec2(lateral * 0.20, metres.y * 0.065 + seconds * 0.55));
    float u = lateral + (drift - 0.5) * 1.35;
    float lane = pavementNoise(vec2(u * 0.67, metres.y * 0.10 + seconds * 1.6));
    float threads = pavementNoise(vec2(u * 3.8, metres.y * 0.35 + seconds * 4.5));
    threads = mix(threads, 0.5, smoothstep(0.25, 1.0, fwidth(u) * 3.8));
    float fine = pavementNoise(vec2(u * 8.3, metres.y * 0.86 + seconds * 9.0));
    fine = mix(fine, 0.5, smoothstep(0.25, 1.0, fwidth(u) * 8.3));
    float aeration = smoothstep(0.17, 0.83, lane * 0.45 + threads * 0.40 + fine * 0.15);
    float spray = pavementNoise(vec2(lateral * 0.82 + drift, height * 0.62 - seconds * 1.9));
    aeration = mix(aeration, 0.62 + 0.35 * spray, impact);
    vec3 water = mix(vec3(0.23, 0.34, 0.36), vec3(0.87, 0.92, 0.92), aeration);
    vec3 skyLight = mix(sceneLight.skyHorizon.rgb, sceneLight.ambient.rgb, 0.55);
    float illuminance = dot(skyLight, vec3(0.21, 0.72, 0.07));
    return water * (vec3(0.26) + mix(vec3(illuminance), skyLight, 0.28) * 0.94);
}

void main() {
    if (material.roadPreview.x == -2.0) {
        if (worldPositionIn.x < 500.0 * 32.0) discard;
        vec3 water = coastalWaterfall(worldPositionIn / 32.0, material.roadPreview.y);
        outColor = vec4(applyAtmosphere(water, worldPositionIn, environmentLight, atmosphereEnabled), 1.0);
        return;
    }
    // Only the coplanar harbour sheets share this elevation. Keep the
    // quays, buildings and boats that use neighbouring atlas regions.
    if (material.roadPreview.x < -0.5 && abs(worldPositionIn.y + 5952.0) < 8.0) discard;
    vec4 surfaceFog = sceneLight.atmosphereRange.w > 0.5 ? vec4(0.0) : fog;
    /* Material mips are stored premultiplied so transparent atlas texels do
     * not contribute a black fringe. Convert back after filtered sampling. */
    vec4 texel = texture(materialTexture, uv);
    texel.rgb /= max(texel.a, 0.001);
    float asphaltCoverage = 0.0;
    if (material.roadPreview.x > 0.5)
        texel.rgb = trialAsphalt(texel.rgb, worldPositionIn, uv, asphaltCoverage);
    if (asphaltCoverage > 0.5) texel.a = 1.0;
    if ((material.surface.z > 1.5 && material.surface.z < 2.5 &&
         texel.a < 0.5) || texel.a <= 0.001) discard;
    vec3 n = dot(normal, normal) > 0.000001
        ? normalize(normal) : vec3(0.0, 1.0, 0.0);
    bool clearGlass = material.surface.w > 2.5;
    vec3 view = normalize(viewDirection);
    /* Imported panes can retain PS1's opposite triangle winding. Orient the
     * actual shading normal toward the eye for this two-sided dielectric;
     * a winding flag alone can turn a head-on pane into an opaque Fresnel rim. */
    if (clearGlass && dot(n, view) < 0.0) n = -n;
    float diffuse = max(dot(n, normalize(sceneLight.direction.xyz)), 0.0);
    float materialLighting = lighting;
    if (material.emissiveAndShading.w >= 0.0)
        materialLighting = material.emissiveAndShading.w;
    float visibility = 1.0;
    if (shadowReception > 0.5 && materialLighting > 0.0 && surfaceFog.a < 1.0) {
        // Vegetation is represented by cutouts. Softer shadows keep their
        // silhouettes from reading as painted polygons on the new asphalt.
        visibility = sunVisibility(worldPositionIn, n, mix(1.0, 2.75, asphaltCoverage));
        visibility = mix(visibility, 1.0, asphaltCoverage * 0.28);
    }
    float shadow = mix(0.10, 1.0, visibility);
    float ambientShadow = mix(0.55, 1.0, visibility);
    vec3 light = mix(vec3(1.0),
        environmentLight * (sceneLight.ambient.rgb * ambientShadow +
            sceneLight.diffuse.rgb * diffuse * shadow),
        materialLighting);
    /* Authored vertex colours keep some baked brightness even on lit terrain,
     * so a shadow that only removes the sun term looks washed out. Darken the
     * blended result as well. */
    light *= mix(1.0, mix(0.66, 1.0, visibility), materialLighting);
    // Preserve texture contrast, but keep indirect light readable in tunnels.
    light = max(light, vec3(0.18));
    light = mix(light, vec3(1.0), surfaceFog.a);
    vec3 foggedColor = mix(color.rgb, surfaceFog.rgb, surfaceFog.a);
    vec3 modulation = min(foggedColor * 2.0, vec3(1.0));
    vec3 base = texel.rgb * modulation * light * material.baseColor.rgb;
    float roughness = clamp(material.surface.x, 0.0, 1.0);
    float metallic = clamp(material.surface.y, 0.0, 1.0);
    float gloss = 1.0 - roughness;
    float coat = smoothstep(0.18, 0.55, gloss) *
        min(material.surface.w, 1.0);
    vec3 lightDirection = normalize(sceneLight.direction.xyz);
    vec3 halfDirection = normalize(lightDirection + view);
    float ndl = max(dot(n, lightDirection), 0.0);
    float ndv = max(dot(n, view), 0.001);
    float ndh = max(dot(n, halfDirection), 0.0);
    float vdh = max(dot(view, halfDirection), 0.0);
    vec3 materialColor = texel.rgb * material.baseColor.rgb;
    vec3 f0 = mix(vec3(clearGlass ? 0.04 : 0.06), materialColor, metallic);
    vec3 fresnel = f0 + (vec3(1.0) - f0) * pow(1.0 - vdh, 5.0);
    float alpha = max(roughness * roughness, 0.025);
    float alpha2 = alpha * alpha;
    float distributionDenominator = ndh * ndh * (alpha2 - 1.0) + 1.0;
    float distribution = alpha2 /
        max(3.14159265 * distributionDenominator *
            distributionDenominator, 0.0001);
    float geometryK = (roughness + 1.0) * (roughness + 1.0) * 0.125;
    float geometryView = ndv / (ndv * (1.0 - geometryK) + geometryK);
    float geometryLight = ndl / (ndl * (1.0 - geometryK) + geometryK);
    vec3 directSpecular = sceneLight.diffuse.rgb * fresnel * distribution *
        geometryView * geometryLight * ndl / max(4.0 * ndv * ndl, 0.001);
    float rim = pow(1.0 - ndv, 5.0);
    float zoneReflection = smoothstep(0.30, 0.85,
        min(environmentLight.r, min(environmentLight.g, environmentLight.b)));
    float reflectionStrength = coat * zoneReflection * mix(0.03, 0.18, rim) *
        mix(0.85, 1.15, metallic);
    vec3 reflectionDirection = reflect(-view, n);
    vec3 reflected = reflectedSky(reflectionDirection);
    float reflectedLuminance = dot(reflected, vec3(0.2126, 0.7152, 0.0722));
    reflected = mix(vec3(reflectedLuminance), reflected, 0.65);
    if (clearGlass) reflectionStrength = zoneReflection * mix(0.28, 0.94, rim);
    if (sceneLight.skyHorizon.w > 0.5 && coat > 0.0) {
        // Long overhead softboxes leave a defined highlight on polished
        // panels. Rough paint sees the same sources spread over a wider angle.
        float blur = mix(0.06, 0.40, roughness);
        vec2 panel = abs(vec2(dot(reflectionDirection, vec3(0.8, 0.0, -0.6)),
                              dot(reflectionDirection, vec3(0.6, 0.0, 0.8))));
        float softbox = (1.0 - smoothstep(0.20, 0.20 + blur, abs(panel.x - 0.46))) *
                        (1.0 - smoothstep(0.55, 0.55 + blur, panel.y)) *
                        smoothstep(0.12, 0.35, reflectionDirection.y);
        float wallStrip = (1.0 - smoothstep(0.10, 0.10 + blur, abs(reflectionDirection.y - 0.34))) *
                          smoothstep(0.42, 0.72, panel.y);
        vec3 room = mix(vec3(0.10, 0.13, 0.16), vec3(0.41, 0.46, 0.52),
                        smoothstep(-0.25, 0.85, reflectionDirection.y));
        reflected = room + gloss * (vec3(1.26, 1.17, 1.02) * softbox +
                                    vec3(1.20, 1.32, 1.45) * wallStrip);
        if (clearGlass) {
            reflected *= vec3(0.58, 0.74, 0.87);
            reflectionStrength = mix(0.35, 0.80, rim);
        } else {
            reflectionStrength = coat * mix(0.16, 0.37, rim);
        }
        directSpecular *= clearGlass ? 0.4 : 0.75;
    }
    base = mix(base, reflected, clamp(reflectionStrength, 0.0, 0.85) * (1.0 - surfaceFog.a));
    directSpecular *= coat * zoneReflection;
    vec3 specular = directSpecular * step(0.001, materialLighting);
    base += texel.rgb * modulation * material.baseColor.rgb *
        spotLighting(worldPositionIn, n) * (1.0 - surfaceFog.a);
    vec3 emissive = texel.rgb * material.emissiveAndShading.rgb;
    for (int i = 0; i < 8; ++i) {
        vec4 bounds = material.lamps[i].bounds;
        if (material.lamps[i].emission.w > 0.5) {
            vec2 lens = (uv - (bounds.xy + bounds.zw) * 0.5) /
                        max((bounds.zw - bounds.xy) * 0.5, vec2(0.00001));
            if (material.lamps[i].emission.w > 5.5) {
                // Ceiling diffusers use a rectangular luminance mask below.
            } else if (material.lamps[i].emission.w > 4.5) {
                if (dot(lens, lens) > 1.0) continue;
            } else if (material.lamps[i].emission.w > 2.5) {
                vec2 p = lens * 0.5 + 0.5;
                if (material.lamps[i].emission.w > 3.5) p.x = 1.0 - p.x;
                float left = mix(0.0, 0.185, p.y);
                float right = mix(0.91, 1.0, p.y);
                lens.x = (p.x - left) / (right - left) * 2.0 - 1.0;
                if (length(max(abs(lens) - vec2(0.92), vec2(0.0))) > 0.08) continue;
            } else if (material.lamps[i].emission.w > 1.5) {
                if (length(max(abs(lens) - vec2(0.82), vec2(0.0))) > 0.18) continue;
            } else if (dot(lens, lens) > 1.0) continue;
        }
        if (all(greaterThanEqual(uv, bounds.xy)) &&
            all(lessThan(uv, bounds.zw))) {
            float lensMask = material.lamps[i].emission.w > 5.5
                ? smoothstep(0.45, 0.78, dot(texel.rgb, vec3(0.2126, 0.7152, 0.0722))) : 1.0;
            emissive += material.lamps[i].emission.rgb * lensMask *
                (material.lamps[i].emission.w > 1.5
                 ? clamp(dot(texel.rgb, vec3(0.2126, 0.7152, 0.0722)) * 4.0, 0.08, 1.0) : 1.0);
        }
    }
    // The preview displays the lit model directly over the UI studio gradient.
    // Lift its low and middle tones before adding highlights and lamp emission.
    if (sceneLight.skyHorizon.w > 0.5 && !clearGlass) {
        // One exposure gain keeps a saturated paint colour on the same hue.
        float peak = max(base.r, max(base.g, base.b));
        base *= mix(1.0, inversesqrt(max(peak, 0.001)), 0.65);
    }
    outColor = vec4(applyAtmosphere(base + (specular + emissive) * (1.0 - surfaceFog.a), worldPositionIn, environmentLight, atmosphereEnabled),
                    clearGlass ? mix(material.baseColor.a, 0.96, rim) : texel.a * color.a * material.baseColor.a);
}
