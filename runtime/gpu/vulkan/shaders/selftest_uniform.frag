#version 450
// The driver self-test's pixel shader of the variant that indexes the texture
// set without nonuniformEXT (selftest.cpp, Variant "uniform-index"): the same
// as selftest.frag otherwise. The index comes out of the draw's record, so it
// is the same for every pixel of a draw. Drawn only after a textured draw has
// come out wrong, to say whether the non-uniform indexing is what failed.
layout(set = 0, binding = 0) readonly buffer Arena { uint words[]; } arena;
layout(set = 1, binding = 0) uniform texture2D images[65536];
layout(set = 1, binding = 1) uniform sampler samplers[4096];

layout(location = 0) in vec2 uv;
layout(location = 1) flat in uint record;
layout(location = 0) out vec4 colour;

void main()
{
    uint base = record;  // the record's dword offset (selftest.vert)
    uint image = arena.words[base + 1u];
    uint mode = arena.words[base + 2u];
    uint smp = arena.words[base + 3u];
    vec4 result = vec4(uintBitsToFloat(arena.words[base + 4u]), uintBitsToFloat(arena.words[base + 5u]),
                       uintBitsToFloat(arena.words[base + 6u]), uintBitsToFloat(arena.words[base + 7u]));
    if (mode != 0u)
        result *= texture(sampler2D(images[image], samplers[smp]), uv);
    if (mode == 2u && result.a < 0.5) discard;
    colour = result;
}
