#version 150
// Vertex shader for the screen-spanning post-process quad.
// The quad's positions are already in NDC, so we just pass them through
// and derive [0, 1] UVs from them.
in vec4 vs_Pos;
out vec2 fs_UV;
void main()
{
    fs_UV = vs_Pos.xy * 0.5 + 0.5;
    gl_Position = vs_Pos;
}
