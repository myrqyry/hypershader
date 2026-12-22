// hypershader Standard Library - Blur Functions
// Mathematical implementations of standard blur algorithms

#ifndef _STDLIB_BLUR_H_
#define _STDLIB_BLUR_H_

// --- Gaussian Distribution ---
// The mathematical Gaussian function: g(x) = (1/σ√2π) * e^(-x²/2σ²)
// Common knowledge from probability/statistics, not copyrightable
float gaussian1D(float x, float sigma) {
    if (sigma < 0.0001) return 1.0; // Avoid division by zero
    float twoSigmaSq = 2.0 * sigma * sigma;
    return exp(-(x * x) / twoSigmaSq) / (sqrt(TAU) * sigma);
}

// 2D Gaussian (separable property: G2D(x,y) = G1D(x) * G1D(y))
float gaussian2D(float2 offset, float sigma) {
    return gaussian1D(offset.x, sigma) * gaussian1D(offset.y, sigma);
}

// --- Box Blur (Simple Average) ---
// Samples in a square kernel
float4 boxBlur(texture2d tex, float2 uv, float2 texelSize, int radius) {
    int r = clamp(radius, 0, 8);
    float4 sum = float4(0.0, 0.0, 0.0, 0.0);
    float count = 0.0;
    
    for (int y = -8; y <= 8; y++) {
        if (y < -r || y > r) continue;
        for (int x = -8; x <= 8; x++) {
            if (x < -r || x > r) continue;
            float2 offset = float2(float(x), float(y)) * texelSize;
            sum += texture(tex, uv + offset);
            count += 1.0;
        }
    }
    return sum / max(count, 1.0);
}

// --- Separable Gaussian Blur (Single Direction) ---
// Run twice (horizontal then vertical) for full blur
// direction: float2(1,0) for horizontal, float2(0,1) for vertical
float4 gaussianBlur1D(texture2d tex, float2 uv, float2 texelSize, float2 direction, float sigma, int samples) {
    int count = clamp(samples, 0, 32);
    float4 result = float4(0.0, 0.0, 0.0, 0.0);
    float weightSum = 0.0;
    
    // Center sample
    float centerWeight = gaussian1D(0.0, sigma);
    result += texture(tex, uv) * centerWeight;
    weightSum += centerWeight;
    
    // Symmetric samples on both sides
    for (int i = 1; i <= 32; i++) {
        if (i > count) break;
        float weight = gaussian1D(float(i), sigma);
        float2 offset = direction * texelSize * float(i);
        
        result += texture(tex, uv + offset) * weight;
        result += texture(tex, uv - offset) * weight;
        weightSum += weight * 2.0;
    }
    
    return result / max(weightSum, 0.0001);
}

// --- Directional Blur (Motion Blur Style) ---
// angle in radians, strength is blur distance
float4 directionalBlur(texture2d tex, float2 uv, float2 texelSize, float angle, float strength, int samples) {
    float n = float(clamp(samples, 2, 64));
    float2 direction = float2(cos(angle), sin(angle));
    float4 result = float4(0.0);
    float weightSum = 0.0;
    
    for (int i = 0; i < 64; i++) {
        if (i >= int(n)) break;
        float t = float(i) / (n - 1.0) - 0.5; // -0.5 to 0.5
        float2 offset = direction * t * strength * texelSize;
        float weight = gaussian1D(t * 2.0, 0.4); // Weight by gaussian for smooth falloff
        
        result += texture(tex, uv + offset) * weight;
        weightSum += weight;
    }
    
    return result / weightSum;
}

// --- Radial Blur (Zoom Effect) ---
// center: blur origin (0.5, 0.5 for screen center)
// strength: intensity of blur
float4 radialBlur(texture2d tex, float2 uv, float2 center, float strength, int samples) {
    int count = clamp(samples, 1, 64);
    float n = float(count);
    float4 result = float4(0.0);
    float2 dir = uv - center;
    
    for (int i = 0; i < 64; i++) {
        if (i >= count) break;
        float t = float(i) / n;
        float scale = 1.0 - strength * t;
        float2 sampleUV = center + dir * scale;
        result += texture(tex, sampleUV);
    }
    
    return result / n;
}

// --- Kawase Blur (Fast Approximation) ---
// Efficient blur using bilinear filtering exploitation
// Pass multiple times with increasing offset for stronger blur
float4 kawaseBlur(texture2d tex, float2 uv, float2 texelSize, float offset) {
    float4 result = float4(0.0);
    
    result += texture(tex, uv + float2(-offset - 0.5, -offset - 0.5) * texelSize);
    result += texture(tex, uv + float2(-offset - 0.5,  offset + 0.5) * texelSize);
    result += texture(tex, uv + float2( offset + 0.5, -offset - 0.5) * texelSize);
    result += texture(tex, uv + float2( offset + 0.5,  offset + 0.5) * texelSize);
    
    return result * 0.25;
}

// --- Dual Kawase Downsample ---
// For efficient two-pass blur: downsample then upsample
float4 dualKawaseDown(texture2d tex, float2 uv, float2 texelSize) {
    float4 sum = texture(tex, uv) * 4.0;
    sum += texture(tex, uv - texelSize);
    sum += texture(tex, uv + texelSize);
    sum += texture(tex, uv + float2(texelSize.x, -texelSize.y));
    sum += texture(tex, uv + float2(-texelSize.x, texelSize.y));
    return sum / 8.0;
}

// --- Dual Kawase Upsample ---
float4 dualKawaseUp(texture2d tex, float2 uv, float2 texelSize) {
    float4 sum = float4(0.0);
    sum += texture(tex, uv + float2(-texelSize.x * 2.0, 0.0));
    sum += texture(tex, uv + float2(-texelSize.x, texelSize.y)) * 2.0;
    sum += texture(tex, uv + float2(0.0, texelSize.y * 2.0));
    sum += texture(tex, uv + float2(texelSize.x, texelSize.y)) * 2.0;
    sum += texture(tex, uv + float2(texelSize.x * 2.0, 0.0));
    sum += texture(tex, uv + float2(texelSize.x, -texelSize.y)) * 2.0;
    sum += texture(tex, uv + float2(0.0, -texelSize.y * 2.0));
    sum += texture(tex, uv + float2(-texelSize.x, -texelSize.y)) * 2.0;
    return sum / 12.0;
}

#endif
