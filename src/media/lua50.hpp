#pragma once
#include "core/read_only_source.hpp"
#include <string>
#include <vector>
namespace kc {
// Precompiled Lua 5.0 chunk (`luac` output), as found in Pack_EE `scripts\*`: little endian, int/size_t/Instruction 4 bytes,
// opcode fields 6/8/9/9 bits, lua_Number 4 bytes (float). Only that header is accepted. Structure only; there is no VM here.
// Instruction layout (low to high bits): OP 6, C 9, B 9, A 8; Bx = bits 6..23 (18 bits), sBx = Bx - 131071.
// RK operands: value >= 250 selects constant K[value - 250] (MAXSTACK 250), else a register. Verified by decoding a small script by hand.
enum class LuaOp : uint8_t { Move, LoadK, LoadBool, LoadNil, GetUpval, GetGlobal, GetTable, SetGlobal, SetUpval, SetTable, NewTable, Self, Add, Sub, Mul, Div, Pow, Unm, Not, Concat, Jmp, Eq, Lt, Le, Test, Call, TailCall, Return, ForLoop, TForLoop, TForPrep, SetList, SetListO, Close, Closure, Count };
const char* luaOpName(LuaOp op);
inline LuaOp luaOp(uint32_t i) { return LuaOp(i & 63); }
inline uint32_t luaA(uint32_t i) { return i >> 24; }
inline uint32_t luaB(uint32_t i) { return (i >> 15) & 511; }
inline uint32_t luaC(uint32_t i) { return (i >> 6) & 511; }
inline uint32_t luaBx(uint32_t i) { return (i >> 6) & 0x3FFFF; }
inline int32_t luaSBx(uint32_t i) { return int32_t(luaBx(i)) - 131071; }
constexpr uint32_t kLuaMaxStack = 250;
struct LuaConst { enum Type : uint8_t { Nil, Number, String } type = Nil; double num = 0; std::string str; };
struct LuaProto {
  std::string source; uint32_t lineDefined = 0; uint8_t nups = 0, numParams = 0, isVararg = 0, maxStack = 0;
  std::vector<uint32_t> code; std::vector<LuaConst> k; std::vector<LuaProto> protos;
  std::vector<std::string> localNames, upvalueNames; std::vector<uint32_t> lineInfo;   // lineInfo[pc] = source line (may be empty)
};
struct LuaChunk { LuaProto main; size_t functionCount = 0, instructionCount = 0; };
std::expected<LuaChunk, Err> parseLua50(const IReadOnlySource& s);
std::expected<LuaChunk, Err> parseLua50Bytes(const uint8_t* p, size_t n);
}
