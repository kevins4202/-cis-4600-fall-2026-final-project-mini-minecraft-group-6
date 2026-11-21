#version 150
// Post-process pass: samples the rendered scene and tints it depending on
// what the camera is submerged in.
// u_Effect: 0 = none, 1 = underwater (blue), 2 = in lava (red)
uniform sampler2D u_Texture;
uniform int u_Effect;
uniform float u_Time;
in vec2 fs_UV;
out vec4 out_Col;
void main()
{
    vec2 uv = fs_UV;
    if (u_Effect != 0) {
        // gentle wobble so being submerged reads as a liquid
        float strength = (u_Effect == 1) ? 0.004 : 0.008;
        uv += strength * vec2(sin(uv.y * 25.0 + u_Time * 2.0), cos(uv.x * 25.0 + u_Time * 2.0));
        uv = clamp(uv, vec2(0.0), vec2(1.0));
    }
    vec3 color = texture(u_Texture, uv).rgb;
    if (u_Effect == 1) {
        color = mix(color, vec3(0.05, 0.25, 0.85), 0.45);
    } else if (u_Effect == 2) {
        color = mix(color, vec3(0.95, 0.25, 0.02), 0.6);
    }
    out_Col = vec4(color, 1.0);
}
