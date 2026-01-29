#version 330 core

in vec4 vColor;
out vec4 fColor;

void main()
{
    // just return the color interpolated from the vertices
    fColor = vColor;
}
