/* Local lights share linear scene space with the sun. Range and cone tests
 * reject fragments before normalization; no extra BVH traversal is needed. */
vec3 spotLighting(vec3 position, vec3 normal) {
    vec3 result = vec3(0.0);
    vec3 sodium = vec3(0.0);
    int firstTunnel = int(sceneLight.spotCount.y);
    int count = clamp(int(sceneLight.spotCount.x), 0, 80);
    for (int i = 0; i < count; ++i) {
        SpotLight lamp = sceneLight.spots[i];
        vec3 offset = position - lamp.positionRange.xyz;
        float distanceSquared = dot(offset, offset);
        float rangeSquared = lamp.positionRange.w * lamp.positionRange.w;
        if (distanceSquared >= rangeSquared || distanceSquared < 0.000001)
            continue;
        if (dot(normal, -offset) <= 0.0) continue;
        vec3 direction = offset * inversesqrt(distanceSquared);
        float cone = dot(direction, lamp.directionOuter.xyz);
        if (cone <= lamp.directionOuter.w) continue;
        float edge = smoothstep(lamp.directionOuter.w, lamp.colorInner.w, cone);
        float falloff = 1.0 - distanceSquared / rangeSquared;
        float facing = max(dot(normal, -direction), 0.0);
        vec3 irradiance = lamp.colorInner.rgb * edge * falloff * falloff * facing;
        if (i >= firstTunnel)
            sodium += irradiance;
        else
            result += irradiance;
    }
    /* Compress the accumulated local light before the LDR target. Bright
     * headlights can illuminate grazing road surfaces without bleaching
     * every car directly in front of them. */
    // Compress sodium lamps by peak intensity so overlapping cones retain
    // their amber spectrum. Per-channel compression turns bright pools white.
    return result / (vec3(1.0) + result) + sodium / (1.0 + 0.34 * sodium.r);
}
