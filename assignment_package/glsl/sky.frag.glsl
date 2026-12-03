#version 150

uniform mat4 u_InvViewProj;
uniform vec3 u_Eye;
uniform vec3 u_SunDirection;
uniform vec3 u_ZenithColor;
uniform vec3 u_HorizonColor;
uniform float u_Daylight;
uniform float u_Twilight;
in vec2 fs_UV;
out vec4 out_Col;

void main() {
    // Unproject a pixel on the far plane, then subtract the camera position.
    // This makes the sky rotate with the view but never move with the player.
    vec4 farPoint = u_InvViewProj * vec4(fs_UV * 2.0 - 1.0, 1.0, 1.0);
    vec3 ray = normalize(farPoint.xyz / farPoint.w - u_Eye);
    float elevation = max(ray.y, 0.0);
    vec3 color = mix(u_HorizonColor, u_ZenithColor, pow(elevation, 0.45));
    // Continue the horizon below eye level where no terrain has been generated.
    color = mix(color, u_HorizonColor * 0.45, smoothstep(0.0, 0.6, -ray.y));

    // Only the horizon near the rising/setting sun turns orange. The opposite
    // direction keeps the dusk palette instead of turning the entire sky orange.
    vec2 horizonDirection = normalize(ray.xz + vec2(0.00001));
    vec2 sunHorizonDirection = normalize(u_SunDirection.xz + vec2(0.00001));
    float towardSun = pow(max(dot(horizonDirection, sunHorizonDirection), 0.0), 8.0);
    float horizonBand = exp(-abs(ray.y) * 8.0);
    color = mix(color, vec3(1.0, 0.34, 0.09),
                0.8 * u_Twilight * towardSun * horizonBand);

    float sunAlignment = dot(ray, u_SunDirection);
    float sunVisible = smoothstep(-0.06, 0.02, u_SunDirection.y);
    vec3 sunTint = mix(vec3(1.0, 0.40, 0.12), vec3(1.0, 0.97, 0.82), u_Daylight);
    float sunDisc = smoothstep(cos(0.024), cos(0.019), sunAlignment);
    float sunGlow = pow(max(sunAlignment, 0.0), 96.0) * 0.22;
    color += sunTint * sunGlow * sunVisible;
    color = mix(color, sunTint, sunDisc * sunVisible);

    // A subdued moon opposite the sun gives night-time a visible landmark.
    float moonDisc = smoothstep(cos(0.019), cos(0.015), dot(ray, -u_SunDirection));
    float moonVisible = smoothstep(0.0, 0.1, -u_SunDirection.y);
    color = mix(color, vec3(0.67, 0.73, 0.86), moonDisc * moonVisible);
    out_Col = vec4(clamp(color, 0.0, 1.0), 1.0);
}
