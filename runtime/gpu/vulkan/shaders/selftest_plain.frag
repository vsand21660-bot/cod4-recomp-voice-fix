#version 450
// The driver self-test's pixel shader of the variant that takes its textures
// out of a set of two plain combined image samplers, outside the 65,536-image
// set (selftest.cpp, Variant "plain-sampler"): whether the driver textures at
// all, with nothing bindless in the way. Mode 1 is the green texture, mode 2
// the cutout the alpha test drops half of. Drawn only after a textured draw
// has come out wrong.
layout(set = 0, binding = 0) readonly buffer Arena { uint words[]; } arena;
layout(set = 1, binding = 0) uniform sampler2D plain0;
layout(set = 1, binding = 1) uniform sampler2D plain1;

layout(location = 0) in vec2 uv;
layout(location = 1) flat in uint record;
layout(location = 0) out vec4 colour;

void main()
{
    uint base = record;  // the record's dword offset (selftest.vert)
    uint mode = arena.words[base + 2u];
    vec4 result = vec4(uintBitsToFloat(arena.words[base + 4u]), uintBitsToFloat(arena.words[base + 5u]),
                       uintBitsToFloat(arena.words[base + 6u]), uintBitsToFloat(arena.words[base + 7u]));
    if (mode == 1u)
        result *= texture(plain0, uv);
    else if (mode == 2u)
        result *= texture(plain1, uv);
    if (mode == 2u && result.a < 0.5) discard;
    colour = result;
}
