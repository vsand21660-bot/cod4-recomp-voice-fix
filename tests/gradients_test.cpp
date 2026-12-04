// What a pixel program's gradients instruction answers with
// (runtime/gpu/vulkan/shader_translator.cpp, TranslateGetGradients), read out
// of the module the translator emits for a program written here.
//
// The instruction names two components of its source, as a fetch names its
// coordinates, and answers with each one's change across the screen and then
// down it: (d/dx a, d/dy a, d/dx b, d/dy b). All sixteen pairs of components
// are asked for; the answer's order is the order the derivatives are emitted
// in, and each derivative is traced back to the component it is taken of.
//
// The reading this replaced took x and y of the register whatever was named
// and answered (d/dx x, d/dx y, d/dy x, d/dy y): right in the first and the
// last component for a source of .xy, wrong in the two between.
#include "shader_translator.h"

#include <cstdint>
#include <cstdio>
#include <map>
#include <vector>

namespace
{
    // alloc colours; exec_end 1, 2 (a fetch, then an ALU);
    // getGradients r0.xyzw, r0.<first><second>; max export0.xyzw, r0, r0.
    // The instruction is fetch opcode 18, with the source's components in
    // the top six bits of its first dword, two bits each.
    std::vector<uint32_t> Program(uint32_t first, uint32_t second)
    {
        return { 0x00000000, 0x2001C400, 0x20000001,
                 18u | (first | second << 2) << 26, 0x1F1FF688, 0x00000000,
                 0xC80F8000, 0x00000000, 0xE2000000 };
    }

    // SPIR-V's numbers for the instructions looked for.
    enum : uint32_t { kCompositeExtract = 81, kDPdx = 207, kDPdy = 208 };

    struct Derivative { uint32_t op, component; };

    // The module's derivatives in the order they are emitted, each with the
    // component of the register it is the derivative of.
    bool Derivatives(const std::vector<uint32_t>& spirv, std::vector<Derivative>& out)
    {
        std::map<uint32_t, uint32_t> extracted;   // a result's id, the component it is
        for (size_t at = 5; at < spirv.size();)
        {
            const uint32_t count = spirv[at] >> 16, op = spirv[at] & 0xFFFF;
            if (!count || at + count > spirv.size()) return false;
            if (op == kCompositeExtract && count == 5) extracted[spirv[at + 2]] = spirv[at + 4];
            if ((op == kDPdx || op == kDPdy) && count == 4)
            {
                const auto of = extracted.find(spirv[at + 3]);
                if (of == extracted.end()) return false;
                out.push_back({ op, of->second });
            }
            at += count;
        }
        return true;
    }
}

int main()
{
    int failures = 0;
    for (uint32_t first = 0; first < 4; first++)
        for (uint32_t second = 0; second < 4; second++)
        {
            const std::vector<uint32_t> program = Program(first, second);
            const shader::Translation module =
                shader::Translate(shader::Type::Pixel, program.data(), program.size());
            std::vector<Derivative> found;
            if (!module.ok || !Derivatives(module.spirv, found) || found.size() != 4)
            {
                failures++;
                std::printf("FAILED: source %u %u: %s, %zu derivatives\n", first, second,
                            module.ok ? "translated" : module.error.c_str(), found.size());
                continue;
            }
            const Derivative expected[4] = {
                { kDPdx, first }, { kDPdy, first }, { kDPdx, second }, { kDPdy, second } };
            for (uint32_t i = 0; i < 4; i++)
                if (found[i].op != expected[i].op || found[i].component != expected[i].component)
                {
                    failures++;
                    std::printf("FAILED: source %u %u, answer %u: %s of component %u, expected %s of %u\n",
                                first, second, i, found[i].op == kDPdx ? "d/dx" : "d/dy", found[i].component,
                                expected[i].op == kDPdx ? "d/dx" : "d/dy", expected[i].component);
                }
        }

    // A vertex program has no neighbours to take a difference with: no
    // derivative is emitted for it, and its answer is nought.
    {
        const std::vector<uint32_t> program = Program(0, 1);
        const shader::Translation module =
            shader::Translate(shader::Type::Vertex, program.data(), program.size());
        std::vector<Derivative> found;
        if (!module.ok || !Derivatives(module.spirv, found) || !found.empty())
        {
            failures++;
            std::printf("FAILED: a vertex program: %s, %zu derivatives\n",
                        module.ok ? "translated" : module.error.c_str(), found.size());
        }
    }

    if (failures) std::printf("%d failed\n", failures);
    else std::printf("gradients: sixteen pairs of components, each as the instruction names them\n");
    return failures ? 1 : 0;
}
