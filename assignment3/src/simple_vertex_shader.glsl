in vec4 aPosition;
in vec3 aNormal;
in vec3 aColor;

out vec4 vColor;

uniform mat4 uWorldToClip;
uniform float uShadingMix;

const vec3 directionToLight = normalize(vec3(0.5, 0.5, 0.6));

void main()
{
    float clampedCosine = clamp(dot(aNormal, directionToLight), 0.0, 1.0);
    vec3 litColor = vec3(clampedCosine);
    vColor = vec4(mix(aColor.xyz, litColor, uShadingMix), 1);
    gl_Position = uWorldToClip * aPosition;
}
