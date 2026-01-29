in vec4 aPosition;
in vec3 aNormal;
in vec3 aColor;

#ifndef GROUPS
#define GROUPS ((WEIGHTS_PER_VERTEX + 3) / 4)
#endif

in ivec4 aJoints[GROUPS];
in vec4 aWeights[GROUPS];

out vec4 vColor;

uniform mat4 uWorldToClip;
uniform float uShadingMix;
uniform int uInverseTransposeNormals; // 0 = use blended rotation, 1 = use inverse-transpose

uniform mat4 uJoints[128];

const vec3 directionToLight = normalize(vec3(0.5, 0.5, 0.6));

void main()
{
    vec4 p = vec4(aPosition.xyz, 1.0);

    vec4 skinned_p = vec4(0.0);
    mat3 normal_mat = mat3(0.0);

    for (int idx = 0; idx < WEIGHTS_PER_VERTEX; ++idx) {
        int g = idx / 4;
        int comp = idx - g * 4;
        int jointIndex = aJoints[g][comp];
        float w = aWeights[g][comp];

        if (w <= 0.0) continue;

        mat4 M = uJoints[jointIndex];
        skinned_p += w * (M * p);
        normal_mat += w * mat3(M);
    }


    vec3 transformed_normal;
    if (uInverseTransposeNormals != 0) {
        mat3 invt = inverse(transpose(normal_mat));
        transformed_normal = normalize(invt * aNormal);
    } else {
        transformed_normal = normalize(normal_mat * aNormal);
    }



    float clampedCosine = clamp(dot(transformed_normal, directionToLight), 0.0, 1.0);
    vec3 litColor = vec3(clampedCosine);
    vColor = vec4(mix(aColor.xyz, litColor, uShadingMix), 1);
    gl_Position = uWorldToClip * skinned_p;
}
