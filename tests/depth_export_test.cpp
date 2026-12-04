// A pixel program that exports its depth writes gl_FragDepth with it.
//
// Advanced Warfare's `dof_depthhack` (code_post_gfx.ff; pixel program
// B0152EA4B37DCB0B, 15 dwords) is three ALU pairs: the interpolated z times a
// constant's y beside the reciprocal of w, their product plus the constant's
// x saturated into the x of export 61, and a colour of nothing. The
// translator refused it ("depth export 61 is not translated yet", Discord
// C0267 and C0009) and every draw made with it was skipped.
//
// The program here has that shape and is written from its fields
// (xenos_ucode.h), with other registers and another constant: not the
// title's words. Its module is then run, instruction by instruction, on the
// numbers a pixel would have, and the depth it stores is compared with the
// arithmetic above. A second program exports its depth under the predicate:
// where the export does not run, the depth is the pixel's own. A third takes
// its depth from the scalar half and exports no colour, the shape of Modern
// Warfare 2's and World at War's `particle_zdownsample` (BEB96E2441E4CF74 and
// E0FF104CD86EA111), which the same refusal kept out.
#include "bindings.h"
#include "shader_translator.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace bindings = vk::bindings;

namespace
{
    int g_failures = 0;

    void Check(bool ok, const std::string& what)
    {
        if (ok) return;
        g_failures++;
        std::printf("FAILED: %s\n", what.c_str());
    }

    // ---- the programs, from their fields ------------------------------------

    // A control flow instruction's 48 bits: word0, and the low 16 bits of word1.
    struct Flow { uint32_t word0, word1; };
    constexpr uint32_t kCfExecEnd = 2, kCfAlloc = 12, kAllocColours = 2;
    constexpr Flow Alloc(uint32_t type) { return { 0, (kCfAlloc << 12) | (type << 9) }; }
    constexpr Flow ExecEnd(uint32_t address, uint32_t count) { return { address | (count << 12), kCfExecEnd << 12 }; }
    void Emit(std::vector<uint32_t>& out, const Flow& a, const Flow& b)
    {
        out.push_back(a.word0);
        out.push_back(a.word1 | (b.word0 << 16));
        out.push_back((b.word0 >> 16) | (b.word1 << 16));
    }

    // A source: a temporary (bit 7 of its number: the absolute value) or a float constant,
    // and its swizzle, component-relative.
    struct Source { uint32_t number = 0; bool temporary = true; uint32_t swizzle = 0; bool negate = false; };
    constexpr uint32_t kXXXX = 0x6C, kYYYY = 0xB1, kZZZZ = 0xC6, kWWWW = 0x1B;
    constexpr uint32_t kAbsolute = 0x80;

    // An ALU pair's three words (xenos::Alu).
    constexpr uint32_t kScalarMaxs = 5, kScalarSgts = 8, kScalarRcp = 19, kScalarSetpEq = 27, kScalarRetainPrev = 50;
    constexpr uint32_t kVectorMul = 1, kVectorMax = 2, kVectorMad = 11;
    constexpr uint32_t kExportDepth = 61;
    struct AluFields
    {
        uint32_t vectorDest = 0, scalarDest = 0;
        bool exportTo = false;
        bool zeroRest = false;          // on an export: the components neither half writes are the literal 0
        uint32_t vectorMask = 0, scalarMask = 0;
        bool vectorClamp = false, scalarClamp = false;
        uint32_t scalarOp = kScalarRetainPrev, vectorOp = kVectorMax;
        bool predicated = false, predicateCondition = false;
        Source a, b, c;
    };
    void Emit(std::vector<uint32_t>& out, const AluFields& f)
    {
        out.push_back(f.vectorDest | (f.scalarDest << 8) | (uint32_t(f.zeroRest) << 14) | (uint32_t(f.exportTo) << 15) |
                      (f.vectorMask << 16) | (f.scalarMask << 20) | (uint32_t(f.vectorClamp) << 24) |
                      (uint32_t(f.scalarClamp) << 25) | (f.scalarOp << 26));
        out.push_back(f.c.swizzle | (f.b.swizzle << 8) | (f.a.swizzle << 16) | (uint32_t(f.c.negate) << 24) |
                      (uint32_t(f.b.negate) << 25) | (uint32_t(f.a.negate) << 26) |
                      (uint32_t(f.predicateCondition) << 27) | (uint32_t(f.predicated) << 28));
        out.push_back(f.c.number | (f.b.number << 8) | (f.a.number << 16) | (f.vectorOp << 24) |
                      (uint32_t(f.c.temporary) << 29) | (uint32_t(f.b.temporary) << 30) | (uint32_t(f.a.temporary) << 31));
    }

    constexpr uint32_t kInterpolator = 2, kScaled = 3, kReciprocal = 4, kConstant = 20;

    // alloc colours; exec_end 1, 3 (three ALU pairs):
    //     mul r3.x, r2.zzzz, c20.yyyy   +   rcp r4.x, r2.w
    //     mad_sat export61.x, r3.xxxx, r4.xxxx, c20.xxxx
    //     sgts export0.x, -|r4.x|, and 0 in export0.yzw
    std::vector<uint32_t> DepthProgram()
    {
        std::vector<uint32_t> p;
        Emit(p, Alloc(kAllocColours), ExecEnd(1, 3));
        AluFields scale;
        scale.vectorDest = kScaled;
        scale.vectorMask = 1;
        scale.vectorOp = kVectorMul;
        scale.a = { kInterpolator, true, kZZZZ };
        scale.b = { kConstant, false, kYYYY };
        scale.scalarDest = kReciprocal;
        scale.scalarMask = 1;
        scale.scalarOp = kScalarRcp;
        scale.c = { kInterpolator, true, kWWWW };
        Emit(p, scale);
        AluFields depth;
        depth.vectorDest = kExportDepth;
        depth.exportTo = true;
        depth.vectorMask = 1;
        depth.vectorClamp = true;
        depth.vectorOp = kVectorMad;
        depth.a = { kScaled, true, kXXXX };
        depth.b = { kReciprocal, true, kXXXX };
        depth.c = { kConstant, false, kXXXX };
        Emit(p, depth);
        AluFields colour;
        colour.exportTo = true;
        colour.zeroRest = true;
        colour.scalarMask = 1;
        colour.scalarOp = kScalarSgts;
        colour.c = { kReciprocal | kAbsolute, true, kXXXX, true };
        Emit(p, colour);
        p.resize(p.size() + 3, 0);
        return p;
    }

    // alloc colours; exec_end 1, 3:
    //     setp_eq r4.x, r2.x                      the predicate: r2.x is nought
    //     (p0) max export61.x, r2.yyyy, r2.yyyy   the depth, where it holds
    //     max export0.xyzw, r2, r2
    std::vector<uint32_t> PredicatedProgram()
    {
        std::vector<uint32_t> p;
        Emit(p, Alloc(kAllocColours), ExecEnd(1, 3));
        AluFields test;
        test.scalarDest = kReciprocal;
        test.scalarMask = 1;
        test.scalarOp = kScalarSetpEq;
        test.c = { kInterpolator, true, kXXXX };
        Emit(p, test);
        AluFields depth;
        depth.vectorDest = kExportDepth;
        depth.exportTo = true;
        depth.vectorMask = 1;
        depth.predicated = depth.predicateCondition = true;
        depth.a = depth.b = { kInterpolator, true, kYYYY };
        Emit(p, depth);
        AluFields colour;
        colour.exportTo = true;
        colour.vectorMask = 0xF;
        colour.a = colour.b = { kInterpolator, true, 0 };
        Emit(p, colour);
        return p;
    }

    // alloc colours; exec_end 1, 1: max export0.xyzw, r2, r2. No depth of its own.
    std::vector<uint32_t> ColourProgram()
    {
        std::vector<uint32_t> p;
        Emit(p, Alloc(kAllocColours), ExecEnd(1, 1));
        AluFields colour;
        colour.exportTo = true;
        colour.vectorMask = 0xF;
        colour.a = colour.b = { kInterpolator, true, 0 };
        Emit(p, colour);
        return p;
    }

    // alloc colours; exec_end 1, 1: maxs_sat export61.x, r2.yyyy. The depth from the scalar half and no colour at
    // all: what is left of `particle_zdownsample` without the fetch that fills its register.
    std::vector<uint32_t> ScalarProgram()
    {
        std::vector<uint32_t> p;
        Emit(p, Alloc(kAllocColours), ExecEnd(1, 1));
        AluFields depth;
        depth.vectorDest = kExportDepth;
        depth.exportTo = true;
        depth.scalarMask = 1;
        depth.scalarClamp = true;
        depth.scalarOp = kScalarMaxs;
        depth.c = { kInterpolator, true, kYYYY };
        Emit(p, depth);
        return p;
    }

    // ---- the module, read and run -------------------------------------------

    // SPIR-V's numbers for what a straight-line pixel module is made of.
    enum : uint32_t
    {
        kOpExtInst = 12, kOpEntryPoint = 15, kOpExecutionMode = 16, kOpTypeBool = 20, kOpTypeInt = 21, kOpTypeFloat = 22,
        kOpTypeVector = 23, kOpConstantTrue = 41, kOpConstantFalse = 42, kOpConstant = 43, kOpConstantComposite = 44,
        kOpConstantNull = 46, kOpFunction = 54, kOpFunctionEnd = 56, kOpVariable = 59, kOpLoad = 61, kOpStore = 62,
        kOpAccessChain = 65, kOpDecorate = 71, kOpVectorShuffle = 79, kOpCompositeConstruct = 80,
        kOpCompositeExtract = 81, kOpBitcast = 124, kOpFNegate = 127, kOpIAdd = 128, kOpFAdd = 129, kOpFSub = 131,
        kOpFMul = 133, kOpFDiv = 136, kOpVectorTimesScalar = 142, kOpLogicalOr = 166, kOpLogicalAnd = 167,
        kOpLogicalNot = 168, kOpSelect = 169, kOpIEqual = 170, kOpINotEqual = 171, kOpFOrdEqual = 180,
        kOpFOrdNotEqual = 182, kOpFOrdLessThan = 184, kOpFOrdGreaterThan = 186, kOpFOrdLessThanEqual = 188,
        kOpFOrdGreaterThanEqual = 190, kOpShiftRightLogical = 194, kOpBitwiseAnd = 199, kOpLabel = 248, kOpKill = 252,
        kOpReturn = 253,
    };
    enum : uint32_t { kGlslTrunc = 3, kGlslFAbs = 4, kGlslFMin = 37, kGlslFMax = 40, kGlslFClamp = 43, kGlslFma = 50, kGlslNClamp = 81 };
    enum : uint32_t { kStorageInput = 1, kStorageUniform = 2, kStorageOutput = 3, kStorageFunction = 7 };
    enum : uint32_t { kDecorationBuiltIn = 11, kDecorationLocation = 30, kDecorationBinding = 33 };
    enum : uint32_t { kBuiltInFragCoord = 15, kBuiltInFragDepth = 22 };
    constexpr uint32_t kExecutionModeDepthReplacing = 12;

    using Value = std::vector<uint32_t>;   // a component's bits each; a boolean is 0 or 1

    float AsFloat(uint32_t bits) { float f; std::memcpy(&f, &bits, 4); return f; }
    uint32_t AsBits(float f) { uint32_t bits; std::memcpy(&bits, &f, 4); return bits; }
    Value Floats(std::initializer_list<float> list)
    {
        Value out;
        for (float f : list) out.push_back(AsBits(f));
        return out;
    }

    struct Variable { uint32_t storage = 0, initialiser = 0; };
    struct Pointer { uint32_t variable = 0; std::vector<uint32_t> indices; };

    // The module's declarations, and one run of its function for one pixel.
    struct Machine
    {
        // What the module declares.
        std::map<uint32_t, uint32_t> components;                        // a type's, 1 for a scalar
        std::map<uint32_t, Value> constants;
        std::map<uint32_t, Variable> variables;
        std::map<uint32_t, std::map<uint32_t, uint32_t>> decorations;   // id -> decoration -> its number
        std::vector<uint32_t> interface;                                // the entry point's
        uint32_t depthReplacing = 0;                                    // execution modes that say so
        uint32_t kills = 0, function = 0;
        std::string error;

        // What a pixel is given.
        std::map<uint32_t, Value> interpolators;     // by location
        Value fragCoord = Floats({ 0.5f, 0.5f, 0.0f, 1.0f });
        std::map<uint32_t, Value> pixelConstants;    // the uniform block's vec4
        std::map<uint32_t, uint32_t> arena;          // dwords

        // What a run leaves.
        std::map<std::pair<uint32_t, std::vector<uint32_t>>, Value> memory;
        std::map<uint32_t, uint32_t> stores;         // how many, by variable
        std::vector<uint32_t> readUnwritten;         // function variables with no initialiser

        explicit Machine(const std::vector<uint32_t>& words) : m_words(words)
        {
            if (words.size() < 5 || words[0] != 0x07230203) { error = "not a module"; return; }
            for (size_t at = 5; at < words.size();)
            {
                const uint32_t count = words[at] >> 16, op = words[at] & 0xFFFF;
                if (!count || at + count > words.size()) { error = "a broken instruction"; return; }
                const uint32_t* o = &words[at + 1];
                switch (op)
                {
                case kOpTypeBool: case kOpTypeInt: case kOpTypeFloat: components[o[0]] = 1; break;
                case kOpTypeVector: components[o[0]] = o[2]; break;
                case kOpConstantTrue: constants[o[1]] = { 1 }; break;
                case kOpConstantFalse: constants[o[1]] = { 0 }; break;
                case kOpConstant: constants[o[1]] = { o[2] }; break;
                case kOpConstantComposite:
                {
                    Value all;
                    for (uint32_t i = 2; i + 1 < count; i++)
                        for (uint32_t bits : constants[o[i]]) all.push_back(bits);
                    constants[o[1]] = all;
                    break;
                }
                case kOpConstantNull: constants[o[1]] = Value(components.count(o[0]) ? components[o[0]] : 0, 0); break;
                case kOpVariable: variables[o[1]] = { o[2], count > 4 ? o[3] : 0 }; break;
                case kOpDecorate: if (count >= 4) decorations[o[0]][o[1]] = o[2]; break;
                case kOpExecutionMode: depthReplacing += o[1] == kExecutionModeDepthReplacing; break;
                case kOpEntryPoint:
                {
                    // model, function, the name's words up to its terminator, then the interface
                    uint32_t i = 2;
                    while (i + 1 < count && (o[i] & 0xFF000000) && (o[i] & 0xFF0000) && (o[i] & 0xFF00) && (o[i] & 0xFF)) i++;
                    for (i++; i + 1 < count; i++) interface.push_back(o[i]);
                    break;
                }
                case kOpKill: kills++; break;
                case kOpFunction: if (!function) function = at; break;
                }
                at += count;
            }
        }

        // The variable a built-in is, or the output or input at a location; 0 for none.
        uint32_t BuiltIn(uint32_t which) const
        {
            for (const auto& [id, list] : decorations)
                if (const auto found = list.find(kDecorationBuiltIn); found != list.end() && found->second == which)
                    return id;
            return 0;
        }
        uint32_t At(uint32_t storage, uint32_t location) const
        {
            for (const auto& [id, variable] : variables)
            {
                if (variable.storage != storage) continue;
                const auto list = decorations.find(id);
                if (list == decorations.end()) continue;
                const auto found = list->second.find(kDecorationLocation);
                if (found != list->second.end() && found->second == location) return id;
            }
            return 0;
        }
        bool Listed(uint32_t id) const
        {
            for (uint32_t listed : interface)
                if (listed == id) return true;
            return false;
        }
        Value Stored(uint32_t variable) const
        {
            const auto found = memory.find({ variable, {} });
            return found == memory.end() ? Value{} : found->second;
        }

        // Runs the function from its first block to its return. Only a module of one block:
        // a branch or a merge is an instruction this does not know.
        bool Run()
        {
            memory.clear();
            stores.clear();
            readUnwritten.clear();
            m_values.clear();
            m_pointers.clear();
            if (!error.empty()) return false;
            for (size_t at = function; at < m_words.size();)
            {
                const uint32_t count = m_words[at] >> 16, op = m_words[at] & 0xFFFF;
                const uint32_t* o = &m_words[at + 1];
                at += count;
                if (op == kOpReturn) return error.empty();
                if (op == kOpFunction || op == kOpLabel || op == kOpFunctionEnd) continue;
                if (!Step(op, o, count - 1)) return false;
            }
            error = "the function does not return";
            return false;
        }

    private:
        const std::vector<uint32_t>& m_words;
        std::map<uint32_t, Value> m_values;
        std::map<uint32_t, Pointer> m_pointers;

        Value Of(uint32_t id)
        {
            if (const auto found = m_values.find(id); found != m_values.end()) return found->second;
            if (const auto found = constants.find(id); found != constants.end()) return found->second;
            error = "a value that nothing made: " + std::to_string(id);
            return { 0 };
        }
        Pointer PointerOf(uint32_t id)
        {
            if (const auto found = m_pointers.find(id); found != m_pointers.end()) return found->second;
            if (variables.count(id)) return { id, {} };
            error = "a pointer that nothing made: " + std::to_string(id);
            return {};
        }
        uint32_t Decoration(uint32_t id, uint32_t which, uint32_t otherwise) const
        {
            const auto list = decorations.find(id);
            if (list == decorations.end()) return otherwise;
            const auto found = list->second.find(which);
            return found == list->second.end() ? otherwise : found->second;
        }

        Value Load(const Pointer& pointer, uint32_t type)
        {
            const uint32_t count = components.count(type) ? components[type] : 0;
            if (!count) { error = "a load of something that is not a scalar or a vector"; return { 0 }; }
            if (const auto found = memory.find({ pointer.variable, pointer.indices }); found != memory.end())
                return found->second;
            const Variable& variable = variables[pointer.variable];
            Value out(count, 0);
            switch (variable.storage)
            {
            case kStorageInput:
                if (Decoration(pointer.variable, kDecorationBuiltIn, ~0u) == kBuiltInFragCoord) return fragCoord;
                if (const uint32_t location = Decoration(pointer.variable, kDecorationLocation, ~0u);
                    location != bindings::kRecordLocation)
                    if (const auto given = interpolators.find(location); given != interpolators.end()) return given->second;
                return out;                              // the record is at dword 0 of the arena
            case kStorageUniform:
            {
                // A block's one member, then the element.
                if (pointer.indices.size() != 2) { error = "a block read otherwise than by its element"; return out; }
                const uint32_t binding = Decoration(pointer.variable, kDecorationBinding, ~0u);
                if (binding == bindings::kArenaBinding)
                {
                    const auto word = arena.find(pointer.indices[1]);
                    return { word == arena.end() ? 0 : word->second };
                }
                if (binding == bindings::kPixelConstants)
                {
                    const auto given = pixelConstants.find(pointer.indices[1]);
                    return given == pixelConstants.end() ? out : given->second;
                }
                error = "a load from binding " + std::to_string(binding);
                return out;
            }
            default:
                if (variable.initialiser)
                {
                    const Value& start = constants[variable.initialiser];
                    if (start.size() == count) return start;
                }
                else if (variable.storage == kStorageFunction) readUnwritten.push_back(pointer.variable);
                return out;                              // a null array's element, or an output not written yet
            }
        }

        bool Step(uint32_t op, const uint32_t* o, uint32_t operands)
        {
            const auto each = [&](const Value& a, const Value& b, auto&& f) {
                Value out(std::max(a.size(), b.size()));
                for (size_t c = 0; c < out.size(); c++) out[c] = f(a[a.size() == 1 ? 0 : c], b[b.size() == 1 ? 0 : c]);
                return out;
            };
            const auto floats = [&](auto&& f) {
                return each(Of(o[2]), Of(o[3]), [&](uint32_t a, uint32_t b) { return AsBits(f(AsFloat(a), AsFloat(b))); });
            };
            const auto compare = [&](auto&& f) {
                return each(Of(o[2]), Of(o[3]), [&](uint32_t a, uint32_t b) { return uint32_t(f(AsFloat(a), AsFloat(b))); });
            };
            const auto words = [&](auto&& f) { return each(Of(o[2]), Of(o[3]), f); };
            Value result;
            switch (op)
            {
            case kOpVariable: return true;               // read with the declarations
            case kOpStore:
            {
                const Pointer pointer = PointerOf(o[0]);
                memory[{ pointer.variable, pointer.indices }] = Of(o[1]);
                stores[pointer.variable]++;
                return error.empty();
            }
            case kOpAccessChain:
            {
                Pointer pointer = PointerOf(o[2]);
                for (uint32_t i = 3; i < operands; i++) pointer.indices.push_back(Of(o[i])[0]);
                m_pointers[o[1]] = pointer;
                return error.empty();
            }
            case kOpLoad: result = Load(PointerOf(o[2]), o[0]); break;
            case kOpVectorShuffle:
            {
                Value both = Of(o[2]);
                const Value second = Of(o[3]);
                both.insert(both.end(), second.begin(), second.end());
                for (uint32_t i = 4; i < operands; i++) result.push_back(both[o[i]]);
                break;
            }
            case kOpCompositeConstruct:
                for (uint32_t i = 2; i < operands; i++)
                    for (uint32_t bits : Of(o[i])) result.push_back(bits);
                break;
            case kOpCompositeExtract: result = { Of(o[2])[o[3]] }; break;
            case kOpBitcast: result = Of(o[2]); break;
            case kOpFNegate:
                for (uint32_t bits : Of(o[2])) result.push_back(AsBits(-AsFloat(bits)));
                break;
            case kOpFAdd: result = floats([](float a, float b) { return a + b; }); break;
            case kOpFSub: result = floats([](float a, float b) { return a - b; }); break;
            case kOpFMul: case kOpVectorTimesScalar: result = floats([](float a, float b) { return a * b; }); break;
            case kOpFDiv: result = floats([](float a, float b) { return a / b; }); break;
            case kOpIAdd: result = words([](uint32_t a, uint32_t b) { return a + b; }); break;
            case kOpShiftRightLogical: result = words([](uint32_t a, uint32_t b) { return a >> b; }); break;
            case kOpBitwiseAnd: case kOpLogicalAnd: result = words([](uint32_t a, uint32_t b) { return a & b; }); break;
            case kOpLogicalOr: result = words([](uint32_t a, uint32_t b) { return a | b; }); break;
            case kOpLogicalNot:
                for (uint32_t bits : Of(o[2])) result.push_back(bits ^ 1);
                break;
            case kOpIEqual: result = words([](uint32_t a, uint32_t b) { return uint32_t(a == b); }); break;
            case kOpINotEqual: result = words([](uint32_t a, uint32_t b) { return uint32_t(a != b); }); break;
            case kOpFOrdEqual: result = compare([](float a, float b) { return a == b; }); break;
            case kOpFOrdNotEqual: result = compare([](float a, float b) { return a < b || a > b; }); break;
            case kOpFOrdLessThan: result = compare([](float a, float b) { return a < b; }); break;
            case kOpFOrdGreaterThan: result = compare([](float a, float b) { return a > b; }); break;
            case kOpFOrdLessThanEqual: result = compare([](float a, float b) { return a <= b; }); break;
            case kOpFOrdGreaterThanEqual: result = compare([](float a, float b) { return a >= b; }); break;
            case kOpSelect:
            {
                const Value condition = Of(o[2]), yes = Of(o[3]), no = Of(o[4]);
                for (size_t c = 0; c < yes.size(); c++)
                    result.push_back(condition[condition.size() == 1 ? 0 : c] ? yes[c] : no[c]);
                break;
            }
            case kOpExtInst:
            {
                // result type, result, the set, the instruction, its operands
                const auto unary = [&](auto&& f) {
                    for (uint32_t bits : Of(o[4])) result.push_back(AsBits(f(AsFloat(bits))));
                };
                const auto three = [&](auto&& f) {
                    const Value a = Of(o[4]), b = Of(o[5]), c = Of(o[6]);
                    for (size_t i = 0; i < a.size(); i++)
                        result.push_back(AsBits(f(AsFloat(a[i]), AsFloat(b[b.size() == 1 ? 0 : i]),
                                                  AsFloat(c[c.size() == 1 ? 0 : i]))));
                };
                const auto clamp = [](float x, float low, float high) { return x < low ? low : x > high ? high : x; };
                switch (o[3])
                {
                case kGlslTrunc: unary([](float x) { return std::trunc(x); }); break;
                case kGlslFAbs: unary([](float x) { return std::fabs(x); }); break;
                case kGlslFMin: result = each(Of(o[4]), Of(o[5]), [](uint32_t a, uint32_t b) {
                                    return AsBits(std::fmin(AsFloat(a), AsFloat(b))); });
                                break;
                case kGlslFMax: result = each(Of(o[4]), Of(o[5]), [](uint32_t a, uint32_t b) {
                                    return AsBits(std::fmax(AsFloat(a), AsFloat(b))); });
                                break;
                case kGlslFma: three([](float a, float b, float c) { return std::fma(a, b, c); }); break;
                case kGlslFClamp: three(clamp); break;
                // A NaN comes out as the low bound.
                case kGlslNClamp: three([&](float x, float low, float high) { return std::isnan(x) ? low : clamp(x, low, high); }); break;
                default: error = "an extended instruction this does not know: " + std::to_string(o[3]); return false;
                }
                break;
            }
            default:
                error = "an instruction this does not know: " + std::to_string(op);
                return false;
            }
            m_values[o[1]] = result;
            return error.empty();
        }
    };

    struct Form { shader::PixelRecord record; shader::PixelConstants constants; shader::PixelArena arena; bool untested, relaxed; };

    shader::Translation Pixel(const std::vector<uint32_t>& program, const Form& form)
    {
        return shader::Translate(shader::Type::Pixel, program.data(), program.size(), false, form.record,
                                 form.constants, shader::VertexOrder::Guest, shader::VertexArena::Storage, form.arena,
                                 0, false, form.untested, form.relaxed);
    }

    // The form a module of one block comes in: each pixel its own record, no alpha test.
    constexpr Form kRun{ shader::PixelRecord::Pixel, shader::PixelConstants::Uniform, shader::PixelArena::Storage, true, false };

    bool Near(float a, float b) { return std::fabs(a - b) <= 1.0e-6f; }

    // One pixel of the module: its depth, and its colour in `colour`.
    bool Shade(Machine& machine, const Value& interpolator, const Value& constant, float rasterised, float& depth,
               Value& colour)
    {
        machine.interpolators[kInterpolator] = interpolator;
        machine.pixelConstants[kConstant] = constant;
        machine.fragCoord = Floats({ 100.5f, 50.5f, rasterised, 1.0f });
        // The record: no scale of the colour, and a target that is not the gamma form.
        machine.arena[bindings::kRecordPixel + 2] = AsBits(1.0f);
        machine.arena[bindings::kRecordPixel + 3] = 0;
        if (!machine.Run()) return false;
        const Value stored = machine.Stored(machine.BuiltIn(kBuiltInFragDepth));
        if (stored.size() != 1) { machine.error = "no depth was stored"; return false; }
        depth = AsFloat(stored[0]);
        colour = machine.Stored(machine.At(kStorageOutput, 0));
        return true;
    }
}

int main()
{
    const std::vector<uint32_t> program = DepthProgram();

    // ---- every form a device is given translates, and declares the depth ----
    for (uint32_t form = 0; form < 32; form++)
    {
        const Form f{ (form & 1) ? shader::PixelRecord::Pixel : shader::PixelRecord::Subgroup,
                      (form & 2) ? shader::PixelConstants::Uniform : shader::PixelConstants::Arena,
                      (form & 4) ? shader::PixelArena::Texels : shader::PixelArena::Storage, (form & 8) != 0,
                      (form & 16) != 0 };
        const std::string name = " (form " + std::to_string(form) + ")";
        const shader::Translation t = Pixel(program, f);
        Check(t.ok, "the program translates" + name + ": " + t.error);
        if (!t.ok) continue;
        Check(t.writesDepth && t.colourMask == 1 && !t.kills && !t.droppedExports,
              "it writes the depth and the first colour, kills nothing and drops no export" + name);
        // Every temporary below sixteen that a program reads is an interpolator to it.
        Check((t.interpolatorMask & (1u << kInterpolator)) && t.constantsRead == kConstant + 1,
              "it reads its interpolator and its one constant" + name);
        const Machine module(t.spirv);
        Check(module.error.empty(), "the module is read" + name + ": " + module.error);
        const uint32_t depth = module.BuiltIn(kBuiltInFragDepth), position = module.BuiltIn(kBuiltInFragCoord);
        Check(depth && module.variables.count(depth) && module.variables.at(depth).storage == kStorageOutput,
              "gl_FragDepth is an output" + name);
        Check(position && module.variables.count(position) && module.variables.at(position).storage == kStorageInput,
              "the pixel's position is an input" + name);
        Check(module.Listed(depth) && module.Listed(position), "the entry point lists both" + name);
        Check(module.depthReplacing == 1, "the module says once that it replaces the depth" + name);
        // No discard but the alpha test's, which a module built without it does not have.
        Check(module.kills == (f.untested ? 0u : 1u), "the microcode adds no discard" + name);
    }

    // ---- the depth a pixel gets ---------------------------------------------
    const shader::Translation built = Pixel(program, kRun);
    if (!built.ok) { std::printf("%d failures\n", g_failures + 1); return 1; }
    Machine machine(built.spirv);
    struct Case { float z, w, add, scale, expected; const char* what; };
    const Case pixels[] = {
        // The title's own constants put the whole range in the nearest sixty-fourth of the buffer.
        { 0.5f, 1.0f, 63.0f / 64.0f, 1.0f / 64.0f, 0.9921875f, "the middle of the range, with the title's constants" },
        { 0.0f, 1.0f, 63.0f / 64.0f, 1.0f / 64.0f, 0.984375f, "the far end, with the title's constants" },
        { 4.0f, 4.0f, 63.0f / 64.0f, 1.0f / 64.0f, 1.0f, "the near end, with the title's constants" },
        { 3.0f, 4.0f, 0.25f, 0.5f, 0.625f, "a z over a w that is not one" },
        { 10.0f, 1.0f, 0.9f, 1.0f, 1.0f, "a depth past one" },
        { -5.0f, 1.0f, 0.0f, 1.0f, 0.0f, "a depth below nought" },
    };
    for (const Case& pixel : pixels)
    {
        float depth = -1.0f;
        Value colour;
        const bool ran = Shade(machine, Floats({ 9.0f, 9.0f, pixel.z, pixel.w }),
                               Floats({ pixel.add, pixel.scale, 9.0f, 9.0f }), 0.125f, depth, colour);
        Check(ran, std::string("the module runs: ") + pixel.what + ": " + machine.error);
        if (!ran) continue;
        Check(Near(depth, pixel.expected), std::string(pixel.what) + ": the depth is " + std::to_string(depth) +
                                               ", not " + std::to_string(pixel.expected));
        Check(colour == Floats({ 0.0f, 0.0f, 0.0f, 0.0f }), std::string(pixel.what) + ": the colour is nothing");
        Check(machine.stores[machine.BuiltIn(kBuiltInFragDepth)] == 1, std::string(pixel.what) + ": gl_FragDepth is stored once");
        Check(machine.readUnwritten.empty(), std::string(pixel.what) + ": no variable is read before it is written");
    }
    // A depth that is not a number is nought, not the driver's guess.
    {
        float depth = -1.0f;
        Value colour;
        const bool ran = Shade(machine, Floats({ 0.0f, 0.0f, 0.0f, 0.0f }), Floats({ 0.0f, 1.0f, 0.0f, 0.0f }), 0.125f,
                               depth, colour);
        Check(ran && depth == 0.0f, "nought over nought is a depth of nought: " + machine.error);
    }

    // ---- an export under the predicate --------------------------------------
    const std::vector<uint32_t> predicated = PredicatedProgram();
    const shader::Translation conditional = Pixel(predicated, kRun);
    Check(conditional.ok && conditional.writesDepth, "the predicated program translates: " + conditional.error);
    if (conditional.ok)
    {
        Machine guarded(conditional.spirv);
        float depth = -1.0f;
        Value colour;
        bool ran = Shade(guarded, Floats({ 0.0f, 0.3f, 0.0f, 1.0f }), Floats({ 0.0f, 0.0f, 0.0f, 0.0f }), 0.75f, depth, colour);
        Check(ran && Near(depth, 0.3f), "where the predicate holds the depth is the export's: " + guarded.error);
        Check(colour == Floats({ 0.0f, 0.3f, 0.0f, 1.0f }), "and the colour is the program's");
        ran = Shade(guarded, Floats({ 5.0f, 0.3f, 0.0f, 1.0f }), Floats({ 0.0f, 0.0f, 0.0f, 0.0f }), 0.75f, depth, colour);
        Check(ran && Near(depth, 0.75f), "where it does not, the depth is the pixel's own: " + guarded.error);
        ran = Shade(guarded, Floats({ 0.0f, 7.0f, 0.0f, 1.0f }), Floats({ 0.0f, 0.0f, 0.0f, 0.0f }), 0.75f, depth, colour);
        Check(ran && depth == 1.0f, "an export that names no clamp is kept to the buffer's range: " + guarded.error);
        Check(guarded.readUnwritten.empty(), "the depth is never read before it is written");
    }

    // ---- the depth from the scalar half, and no colour ----------------------
    const std::vector<uint32_t> scalar = ScalarProgram();
    const shader::Translation alone = Pixel(scalar, kRun);
    Check(alone.ok && alone.writesDepth && alone.colourMask == 0,
          "the scalar program translates, writes the depth and no colour: " + alone.error);
    if (alone.ok)
    {
        Machine copied(alone.spirv);
        Check(!copied.At(kStorageOutput, 0), "its module has no colour output");
        float depth = -1.0f;
        Value colour;
        bool ran = Shade(copied, Floats({ 9.0f, 0.4375f, 9.0f, 9.0f }), Floats({ 0.0f, 0.0f, 0.0f, 0.0f }), 0.75f, depth, colour);
        Check(ran && Near(depth, 0.4375f), "the depth is the scalar half's: " + copied.error);
        ran = Shade(copied, Floats({ 9.0f, 3.0f, 9.0f, 9.0f }), Floats({ 0.0f, 0.0f, 0.0f, 0.0f }), 0.75f, depth, colour);
        Check(ran && depth == 1.0f, "and is kept to the buffer's range: " + copied.error);
        Check(copied.stores[copied.BuiltIn(kBuiltInFragDepth)] == 1, "gl_FragDepth is stored once by it");
        Check(copied.readUnwritten.empty(), "it reads no variable before it is written");
    }

    // ---- a program with no depth of its own is left alone -------------------
    const std::vector<uint32_t> plain = ColourProgram();
    for (uint32_t form = 0; form < 32; form++)
    {
        const Form f{ (form & 1) ? shader::PixelRecord::Pixel : shader::PixelRecord::Subgroup,
                      (form & 2) ? shader::PixelConstants::Uniform : shader::PixelConstants::Arena,
                      (form & 4) ? shader::PixelArena::Texels : shader::PixelArena::Storage, (form & 8) != 0,
                      (form & 16) != 0 };
        const shader::Translation t = Pixel(plain, f);
        Check(t.ok && !t.writesDepth, "a colour program translates and writes no depth: " + t.error);
        if (!t.ok) continue;
        const Machine module(t.spirv);
        Check(!module.BuiltIn(kBuiltInFragDepth) && !module.BuiltIn(kBuiltInFragCoord) && !module.depthReplacing,
              "its module names neither the depth nor the pixel's position (form " + std::to_string(form) + ")");
    }
    // A vertex program has no depth to export: 61 is no export of its.
    const shader::Translation vertex = shader::Translate(shader::Type::Vertex, program.data(), program.size());
    Check(!vertex.writesDepth, "a vertex program is not one that writes the depth");

    if (g_failures) { std::printf("%d failures\n", g_failures); return 1; }
    std::printf("depth export: ok\n");
    return 0;
}
