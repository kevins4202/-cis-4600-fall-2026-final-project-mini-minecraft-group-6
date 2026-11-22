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

// These are the interpolated values out of the rasterizer, so you can't know
// their specific values without knowing the vertices that contributed to them
in vec4 fs_Nor;
in vec4 fs_Col;
in vec2 fs_UV;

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

    vec4 texel = texture(u_Texture, uv) * fs_Col;
    // Fully transparent texels contribute nothing, including to depth
    if (texel.a <= 0.0) {
        discard;
    }

    // Just calculate light vector inside of frag shader...
    vec3 lightDirection = normalize(vec3(0.5, 1.0, 0.75));
    float diffuse = max(dot(normalize(fs_Nor.xyz), lightDirection), 0.0);
    float intensity = diffuse + 0.2;
    out_Col = vec4(texel.rgb * intensity, texel.a);
}
