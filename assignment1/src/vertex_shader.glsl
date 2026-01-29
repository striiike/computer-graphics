#version 330 core

in vec4 aPosition;
in vec3 aNormal;

out vec4 vColor;

uniform mat4 uModelToWorld;
uniform mat4 uWorldToClip;
uniform mat3 uNormalMatrix;
uniform int bShading;

const vec3 distinctColors[6] = vec3[6](
    vec3(0, 0, 1), vec3(0, 1, 0), vec3(0, 1, 1),
    vec3(1, 0, 0), vec3(1, 0, 1), vec3(1, 1, 0));
const vec3 directionToLight = normalize(vec3(0.5, 0.5, -0.6));

void main()
{
    if (bShading == 0)
        vColor = vec4(distinctColors[gl_VertexID % 6], 1);
    else
    {
        // EXTRA: oops, someone forgot to transform normals here...

        vec3 worldNormal = normalize(uNormalMatrix * aNormal);

        float clampedCosine = clamp(dot(worldNormal, directionToLight), 0.0, 1.0);
        vColor = vec4(vec3(clampedCosine), 1);
    }

    // gl_Position is a built-in output variable that marks the final position
    // of the vertex in clip space. Vertex shaders must write in it.
    gl_Position = uWorldToClip * uModelToWorld * aPosition;
}
