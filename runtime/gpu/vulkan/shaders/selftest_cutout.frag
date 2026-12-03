#version 450
// The driver self-test's cutout that leaves no colour behind (selftest.cpp,
// the depth state after a pipeline bind): its left half is discarded, by its
// coordinate alone, so that it says the same whatever the driver makes of
// textures, and no colour channel of the rest is written. What is left of it
// is its depth: a title's depth prepass of fences and leaves is drawn so.
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 colour;

void main()
{
    if (uv.x < 0.5) discard;
    colour = vec4(0.0);
}
