// Two things the translator does for a draw the console makes otherwise than a plain reading
// of the instruction says.
//
// A vector kill or predicate push with no register named for its result still acts. The
// console's vector unit computes a number for every operation, and the write mask says which
// components of the destination take it; a kill also discards the pixel, and a push also sets
// the predicate, with the mask empty: the title's compiler writes `clip()` and the test of an
// `if` so. The translator leaves a fully masked vector operation unbuilt, and left these
// unbuilt with it: World at War's sea is drawn by a program that jumps over its body past the
// fade distance and ends in `kill_gt c255.zzzz, r2.zzzz` with no destination, and the pixels
// it was to discard were written black (waw-recomp #1).
//
// A vertex program built `unclipped` clamps its depth into the clip volume. The console clips
// nothing where the title has clipping off and clamps the depth to the viewport's range; here
// a depth outside 0..w takes the primitive with it. D3D's Clear draws the strips round the
// tiles it clears whole in window coordinates at a depth a rounding below nought.
//
// The programs are written here from their fields (xenos_ucode.h), not taken from a title.
#include "shader_translator.h"

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace
{
    int g_failures = 0;

    void Check(bool ok, const std::string& what)
    {
        if (ok) return;
        g_failures++;
        std::printf("FAILED: %s\n", what.c_str());
    }

    constexpr uint32_t kVectorAdd = 0, kVectorSetpNePush = 21, kVectorKillGt = 25;

    // alloc colours; exec_end 1, 2 (two ALUs):
    //     <vector op> r6._, c255.zzzz, r2.zzzz        no component of r6 written, no scalar half
    //     max export0.xyzw, r0, r0
    std::vector<uint32_t> Pixel(uint32_t vectorOp)
    {
        return {
            0x00000000, 0x2001C400, 0x20000000,
            // retain_prev, both write masks empty; source 1 the constant 255, source 2 the temporary 2
            0xC8000006, 0x00C6C600, 0x60FF0200 | (vectorOp << 24),
            0xC80F8000, 0x00000000, 0xE2000000,
        };
    }

    // alloc position; exec_end 1, 1:
    //     max export62.xyzw, r0, r0
    const uint32_t kVertex[6] = {
        0x00000000, 0x1001C200, 0x20000000,
        0xC80F803E, 0x00000000, 0xE2000000,
    };

    constexpr uint32_t kOpExtInst = 12, kOpLogicalAnd = 167, kOpKill = 252;
    constexpr uint32_t kGlslFClamp = 43;

    struct Counts { uint32_t kills = 0, ands = 0, clamps = 0; bool valid = false; };

    Counts Read(const std::vector<uint32_t>& spirv)
    {
        Counts out;
        if (spirv.size() < 5 || spirv[0] != 0x07230203) return out;
        for (size_t at = 5; at < spirv.size();)
        {
            const uint32_t count = spirv[at] >> 16, op = spirv[at] & 0xFFFF;
            if (!count || at + count > spirv.size()) return out;
            if (op == kOpKill) out.kills++;
            if (op == kOpLogicalAnd) out.ands++;
            // result type, result, set, instruction, operands
            if (op == kOpExtInst && count >= 5 && spirv[at + 4] == kGlslFClamp) out.clamps++;
            at += count;
        }
        out.valid = true;
        return out;
    }

    // Without the alpha test, so that a module's only discard is the microcode's own.
    shader::Translation Untested(const std::vector<uint32_t>& program)
    {
        return shader::Translate(shader::Type::Pixel, program.data(), program.size(), false,
                                 shader::PixelRecord::Subgroup, shader::PixelConstants::Arena,
                                 shader::VertexOrder::Guest, shader::VertexArena::Storage,
                                 shader::PixelArena::Storage, 0, false, true);
    }

    shader::Translation Vertex(bool unclipped, shader::Type type = shader::Type::Vertex,
                               const uint32_t* words = kVertex, size_t count = std::size(kVertex))
    {
        return shader::Translate(type, words, count, false, shader::PixelRecord::Subgroup,
                                 shader::PixelConstants::Arena, shader::VertexOrder::Guest,
                                 shader::VertexArena::Storage, shader::PixelArena::Storage, 0, false, false, false,
                                 vk::bindings::kImageCount, unclipped);
    }
}

int main()
{
    // ---- a kill and a push with nowhere to write ---------------------------
    const shader::Translation plain = Untested(Pixel(kVectorAdd)), kill = Untested(Pixel(kVectorKillGt)),
                              push = Untested(Pixel(kVectorSetpNePush));
    Check(plain.ok && kill.ok && push.ok,
          "the three programs translate: " + plain.error + kill.error + push.error);
    if (!plain.ok || !kill.ok || !push.ok) return 1;
    const Counts none = Read(plain.spirv), killed = Read(kill.spirv), pushed = Read(push.spirv);
    Check(none.valid && killed.valid && pushed.valid, "the three modules are read");

    Check(!plain.kills && plain.unwrittenActs == 0 && none.kills == 0,
          "an add that writes nothing is not built, and its program discards nothing");
    Check(kill.kills && kill.unwrittenActs == 1, "a kill that names no register makes its program one that kills");
    Check(killed.kills == 1, "and the module discards");
    Check(push.unwrittenActs == 1 && !push.kills, "a push that names no register is counted, and kills nothing");
    Check(pushed.ands > none.ands, "and the module works its predicate out");
    Check(pushed.kills == 0, "without a discard");

    // ---- a depth clamped into the clip volume ------------------------------
    const shader::Translation clipped = Vertex(false), unclipped = Vertex(true);
    Check(clipped.ok && unclipped.ok, "the vertex program translates: " + clipped.error + unclipped.error);
    if (!clipped.ok || !unclipped.ok) return 1;
    Check(clipped.spirv == shader::Translate(shader::Type::Vertex, kVertex, std::size(kVertex)).spirv,
          "without the option a vertex module is what it was");
    const Counts off = Read(clipped.spirv), on = Read(unclipped.spirv);
    Check(off.valid && on.valid, "both vertex modules are read");
    Check(on.clamps == off.clamps + 1, "with it the module clamps once more: the depth");

    const std::vector<uint32_t> pixel = Pixel(kVectorAdd);
    Check(Vertex(true, shader::Type::Pixel, pixel.data(), pixel.size()).spirv ==
              Vertex(false, shader::Type::Pixel, pixel.data(), pixel.size()).spirv,
          "a pixel module is the same with the option");

    if (g_failures) { std::printf("%d failures\n", g_failures); return 1; }
    std::printf("unwritten acts and unclipped depth: ok\n");
    return 0;
}
