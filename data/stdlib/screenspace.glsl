// hypershader Standard Library - Screen-Space Effects
// Depth-based and screen-coordinate effects

#ifndef _STDLIB_SCREENSPACE_H_
#define _STDLIB_SCREENSPACE_H_

// === DEPTH UTILITIES ===

// Linear eye depth from raw depth buffer value
float linearEyeDepth(float rawDepth, float4 zBufferParams) {
    return 1.0 / (zBufferParams.z * rawDepth + zBufferParams.w);
}

// Linear 01 depth (0 at camera, 1 at far plane)
float linear01Depth(float rawDepth, float4 zBufferParams) {
    return 1.0 / (zBufferParams.x * rawDepth + zBufferParams.y);
}

// === DEPTH RIM / EDGE DETECTION ===

// Scale rim width based on depth (consistent appearance at any distance)
float scaleRimByDepth(float rimWidth, float depth, float2 screenSize) {
    float scale = 1.0 / max(depth, 0.0001);
    return rimWidth * 50.0 / max(screenSize.y, 1.0) * scale;
}

// Depth-based rim/outline detection
// Returns 0-1 edge intensity
float depthRim(sampler2D depthTex, float2 screenUV, float modelDepth, 
               float rimWidth, float threshold, float sharpness, float2 texelSize) {
    float depthStatus = 0.0;
    float scaledWidth = scaleRimByDepth(rimWidth, modelDepth, 1.0 / max(texelSize, float2(0.0001, 0.0001)));
    
    for (int y = -1; y <= 1; y++) {
        for (int x = -1; x <= 1; x++) {
            float2 offset = float2(float(x), float(y)) * scaledWidth * texelSize;
            float sampleDepth = linearEyeDepth(texture(depthTex, screenUV + offset).r, _ZBufferParams);
            depthStatus += step(modelDepth + threshold, sampleDepth);
        }
    }
    
    float edgeFactor = depthStatus / 9.0;
    return pow(max(edgeFactor, 0.0), sharpness);
}

// === TOUCH/INTERSECTION REACTIVE ===

// Depth intersection effect (glows where objects intersect)
float touchIntersection(float sceneDepth, float fragmentDepth, float radius, float hardness) {
    float depthDiff = sceneDepth - fragmentDepth;
    float intersect = 1.0 - smoothstep(0.0, radius, depthDiff);
    return pow(max(intersect, 0.0), hardness);
}

// Rainbow touch effect
float3 touchRainbow(float depthDiff, float time, float speed, float spread) {
    float hue = depthDiff * spread + time * speed;
    return 0.5 + 0.5 * cos(TAU * (hue + float3(0.0, 0.33, 0.67)));
}

// === SCREEN-SPACE REFLECTIONS (SSR) ===

// Planar SSR - simple screen-space reflection
float2 ssrPlanarUV(float2 screenUV, float3 reflectDir, float3x3 viewMatrix, float parallax) {
    float3 viewRefl = mul(viewMatrix, reflectDir);
    float parallaxAmount = parallax * saturate(1.0 - viewRefl.z);
    return screenUV + viewRefl.xy * parallaxAmount;
}

// SSR with distortion
float2 ssrDistortedUV(float2 screenUV, float3 reflectDir, float3x3 viewMatrix, 
                       float parallax, float2 distortion) {
    float2 baseUV = ssrPlanarUV(screenUV, reflectDir, viewMatrix, parallax);
    return baseUV + distortion;
}

// SSR blur sampling (radial)
float3 ssrBlurred(sampler2D grabTex, float2 uv, float2 texelSize, float blurAmount, int samples) {
    float3 color = texture(grabTex, uv).rgb;
    float2 blurOffset = texelSize * blurAmount;
    
    int count = clamp(samples, 1, 64);
    for (int i = 0; i < 64; i++) {
        if (i >= count) break;
        float angle = float(i) / float(count) * TAU;
        float2 offset = float2(cos(angle), sin(angle)) * blurOffset;
        color += texture(grabTex, uv + offset).rgb;
    }
    
    return color / float(count + 1);
}

// === REFRACTION ===

// Basic refraction UV offset
float2 refractionUV(float2 screenUV, float3 normal, float ior) {
    return screenUV + normal.xy * ior;
}

// Chromatic aberration for refraction
float3 refractionChromatic(sampler2D grabTex, float2 uv, float caOffset) {
    float3 color;
    color.r = texture(grabTex, uv + float2(caOffset, 0.0)).r;
    color.g = texture(grabTex, uv).g;
    color.b = texture(grabTex, uv - float2(caOffset, 0.0)).b;
    return color;
}

// Refraction with zoom effect
float2 refractionZoom(float2 uv, float3 normal, float zoom) {
    float normalFactor = frac(dot(normal, float3(12.9898, 78.233, 37.719))) * 2.0 - 1.0;
    float zoomFactor = 1.0 - (normalFactor * zoom);
    float2 center = float2(0.5);
    return (uv - center) * zoomFactor + center;
}

// === DISTANCE FADE ===

// Calculate fade factor based on camera distance
float distanceFade(float3 worldPos, float3 cameraPos, float nearStart, float nearEnd, 
                   float farStart, float farEnd, bool useNear, bool useFar) {
    float dist = distance(worldPos, cameraPos);
    float fade = 1.0;
    
    if (useNear && nearStart > nearEnd) {
        fade *= 1.0 - smoothstep(nearEnd, nearStart, dist);
    }
    
    if (useFar && farEnd > farStart) {
        fade *= 1.0 - smoothstep(farStart, farEnd, dist);
    }
    
    return fade;
}

// === DITHERING PATTERNS ===

// Tilted checkerboard pattern (stylized dithering)
float tiltedCheckerboard(float2 screenPos, float scale) {
    float u = screenPos.x + screenPos.y;
    float v = screenPos.x - screenPos.y;
    float2 gridPos = floor(float2(u, v) / scale);
    return fmod(gridPos.x + gridPos.y, 2.0);
}

// Apply dithered transparency
float applyDither(float alpha, float2 screenPos, float amount, float scale) {
    float pattern = tiltedCheckerboard(screenPos, scale);
    return lerp(alpha, alpha * pattern, amount);
}

// Screen-door transparency (useful for VR/stereo)
float screenDoor(float2 screenPos, int level) {
    // Level 0-4 for different transparency amounts
    int x = int(fmod(floor(screenPos.x), 4.0));
    int y = int(fmod(floor(screenPos.y), 4.0));
    int index = y * 4 + x;
    
    // Bayer 4x4 thresholds
    int threshold = 0;
    if (index == 0) threshold = 0;
    else if (index == 1) threshold = 8;
    else if (index == 2) threshold = 2;
    else if (index == 3) threshold = 10;
    else if (index == 4) threshold = 12;
    else if (index == 5) threshold = 4;
    else if (index == 6) threshold = 14;
    else if (index == 7) threshold = 6;
    else if (index == 8) threshold = 3;
    else if (index == 9) threshold = 11;
    else if (index == 10) threshold = 1;
    else if (index == 11) threshold = 9;
    else if (index == 12) threshold = 15;
    else if (index == 13) threshold = 7;
    else if (index == 14) threshold = 13;
    else threshold = 5;
    return (threshold < level * 4) ? 1.0 : 0.0;
}

// === SCREEN EFFECTS ===

// Vignette based on screen coordinates
float screenVignette(float2 uv, float intensity, float smoothness) {
    float2 centered = uv - 0.5;
    float dist = length(centered);
    float low = max(0.0, 0.5 - max(smoothness, 0.0001));
    return 1.0 - smoothstep(low, max(low + 0.0001, 0.5), dist * intensity);
}

// Screen-space scanlines
float screenScanlines(float2 screenPos, float density, float intensity) {
    float line = sin(screenPos.y * density * PI) * 0.5 + 0.5;
    return 1.0 - (1.0 - line) * intensity;
}

#endif
