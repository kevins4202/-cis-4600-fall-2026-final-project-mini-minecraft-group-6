#version 150
// The scene is already rendered to a texture. Distort its lookup coordinates
// using smoothly interpolated noise, then apply the fluid's absorption color.
// u_Effect: 0 = air, 1 = water, 2 = lava. HUD widgets are drawn after this pass.
uniform sampler2D u_Texture;
uniform int u_Effect;
uniform float u_Time;
uniform vec2 u_Resolution;
in vec2 fs_UV;
out vec4 out_Col;

float hash21(vec2 p) {
    return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
}

float noise(vec2 p) {
    vec2 cell = floor(p);
    vec2 f = fract(p);
    // Zero slope at cell boundaries prevents visible jumps as noise moves.
    vec2 blend = f * f * (3.0 - 2.0 * f);
    float bottom = mix(hash21(cell), hash21(cell + vec2(1.0, 0.0)), blend.x);
    float top = mix(hash21(cell + vec2(0.0, 1.0)), hash21(cell + vec2(1.0)), blend.x);
    return mix(bottom, top, blend.y);
}

float fbm(vec2 p) {
    float value = 0.0;
    float amplitude = 0.5;
    // Rotating each octave avoids obvious axis-aligned repetitions.
    mat2 rotate = mat2(0.8, -0.6, 0.6, 0.8);
    for (int octave = 0; octave < 4; ++octave) {
        value += amplitude * noise(p);
        p = rotate * p * 2.03 + vec2(19.1, 7.7);
        amplitude *= 0.5;
    }
    return value / 0.9375;
}

void main() {
    // No color change, noise, or extra sampling while the camera is in air.
    if (u_Effect == 0) {
        out_Col = vec4(texture(u_Texture, fs_UV).rgb, 1.0);
        return;
    }

    vec2 resolution = max(u_Resolution, vec2(1.0));
    float aspect = resolution.x / resolution.y;
    vec2 p = (fs_UV - 0.5) * vec2(aspect, 1.0);
    bool water = u_Effect == 1;
    float t = u_Time * (water ? 0.32 : 0.18);
    vec2 drift = water ? vec2(t * 0.4, -t) : vec2(t * 0.2, -t * 1.3);
    vec2 domain = p * (water ? 5.0 : 3.5) + drift;
    float slowNoise = fbm(domain * 0.6 + vec2(7.3, t * 0.2));
    // Domain warping makes the noise bend and curl instead of just sliding.
    domain += (slowNoise - 0.5) * 1.8;
    vec2 flow = vec2(fbm(domain), fbm(domain + vec2(13.7, 8.2))) - 0.5;

    // Fade refraction at the screen border and clamp to texel centers so
    // distortion cannot sample outside the framebuffer or smear its edges.
    vec2 edge = min(fs_UV, 1.0 - fs_UV);
    float edgeFade = smoothstep(0.0, 0.075, min(edge.x, edge.y));
    vec2 offset = flow * (water ? 0.035 : 0.065) * edgeFade / vec2(aspect, 1.0);
    vec2 halfTexel = 0.5 / resolution;
    vec2 uv = clamp(fs_UV + offset, halfTexel, 1.0 - halfTexel);
    vec3 color = texture(u_Texture, uv).rgb;

    if (water) {
        // A small chromatic offset resembles light refracting through water.
        vec2 chromatic = offset * 0.08;
        color.r = texture(u_Texture, clamp(uv + chromatic, halfTexel, 1.0 - halfTexel)).r;
        color.b = texture(u_Texture, clamp(uv - chromatic, halfTexel, 1.0 - halfTexel)).b;
        color *= vec3(0.68, 0.91, 0.98);
        color = mix(color, vec3(0.025, 0.22, 0.32), 0.24);
        // Narrow bright noise contours suggest moving underwater caustics.
        float caustic = pow(1.0 - abs(2.0 * fbm(domain * 1.7) - 1.0), 12.0);
        color += vec3(0.025, 0.055, 0.065) * caustic;
    } else {
        color *= vec3(1.0, 0.48, 0.16);
        color = mix(color, vec3(0.72, 0.12, 0.015), 0.48);
        color += vec3(0.17, 0.065, 0.008) * slowNoise;
    }

    float vignette = smoothstep(0.25, 0.8, length(fs_UV - 0.5));
    color *= 1.0 - vignette * (water ? 0.12 : 0.23);
    out_Col = vec4(clamp(color, 0.0, 1.0), 1.0);
}