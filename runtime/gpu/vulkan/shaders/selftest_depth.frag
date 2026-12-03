#version 450
// The driver self-test's draw that leaves nothing but its depth and drops no
// pixel (selftest.cpp, the depth state after a pipeline bind): what the
// renderer draws a title's solid surfaces with in a depth prepass, before the
// cutouts of the same pass (selftest_cutout.frag).
layout(location = 0) out vec4 colour;

void main()
{
    colour = vec4(0.0);
}
