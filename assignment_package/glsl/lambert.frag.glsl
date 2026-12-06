#version 150
// ^ Change this to version 130 if you have compatibility issues

// This is a fragment shader. If you've opened this file first, please
// open and read lambert.vert.glsl before reading on.
// Unlike the vertex shader, the fragment shader actually does compute
// the shading of geometry. For every pixel in your program's output
// screen, the fragment shader is run for every bit of geometry that
// particular pixel overlaps. By implicitly interpolating the position
// data passed into the fragment shader by the vertex shader, the fragment shader
// can compute what color to apply to its pixel based on things like vertex
// position, light position, and vertex color.

uniform sampler2D u_Texture;
uniform float u_Time; // Seconds
uniform vec3 u_SunDirection;
uniform vec3 u_SunColor;
uniform vec3 u_AmbientColor;
uniform vec3 u_FogColor;
uniform float u_FogStart;
uniform float u_FogEnd;

// These are the interpolated values out of the rasterizer, so you can't know
// their specific values without knowing the vertices that contributed to them
in vec4 fs_Nor;
in vec4 fs_Col;
in vec2 fs_UV;
in float fs_ViewDepth;

flat in float fs_Animated;
flat in float fs_StripWidth;

out vec4 out_Col; // This is the final output color that you will see on your
// screen for the pixel that is currently being processed.

void main()
{
    vec2 uv = fs_UV;
    if (fs_Animated > 0.5 && fs_StripWidth > 1.0) {
        // Fluid animation contains repeated copies of the same tile

        // Leave one tile of room for the face's own UV width
        float shiftInTiles = mod(u_Time * 0.5, fs_StripWidth - 1.0);
        uv.x += shiftInTiles / 16.0;
    }

    vec4 texel = texture(u_Texture, uv);
    texel.rgb *= fs_Col.rgb;
    // Fully transparent texels contribute nothing, including to depth
    if (texel.a <= 0.0) {
        discard;
    }

    float diffuse = max(dot(normalize(fs_Nor.xyz), normalize(u_SunDirection)), 0.0);
    vec3 illumination = u_AmbientColor + u_SunColor * diffuse;
    // Powered components stay visible at night. This is surface emission,
    // not a dynamic point light or propagation of light to nearby blocks.
    illumination = mix(illumination, vec3(1.0), clamp(fs_Col.a, 0.0, 1.0));
    // Fade lit terrain (including emissive redstone) into the current sky's
    // horizon color. Keep texture alpha so transparent blocks still blend.
    float fog = 0.0;
    if (u_FogEnd > u_FogStart) {
        fog = smoothstep(u_FogStart, u_FogEnd, max(fs_ViewDepth, 0.0));
    }
    out_Col = vec4(mix(texel.rgb * illumination, u_FogColor, fog), texel.a);
}