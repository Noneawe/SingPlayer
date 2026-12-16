#include "media/lua50.hpp"
#include <cassert>
#include <cstring>
#include <random>
using namespace kc;
using V = std::vector<uint8_t>;
static void u32(V& v, uint32_t x) { for (int i = 0; i < 4; i++) v.push_back(uint8_t(x >> (8 * i))); }
static void str(V& v, const char* s) { u32(v, s ? std::strlen(s) + 1 : 0); if (s) v.insert(v.end(), s, s + std::strlen(s) + 1); }
static V header() { V v = {0x1B, 'L', 'u', 'a', 0x50, 0x01, 4, 4, 4, 6, 8, 9, 9, 4}; float t = 31415926.0f; uint8_t b[4]; std::memcpy(b, &t, 4); v.insert(v.end(), b, b + 4); return v; }
static uint32_t ins(LuaOp op, uint32_t a, uint32_t b, uint32_t c) { return uint32_t(op) | c << 6 | b << 15 | a << 24; }
static uint32_t insBx(LuaOp op, uint32_t a, uint32_t bx) { return uint32_t(op) | bx << 6 | a << 24; }
// function: nested = number of nested protos (each a leaf with one RETURN)
static void func(V& v, int nested, int depth = 0) {
  str(v, "=t"); u32(v, depth); v.push_back(0); v.push_back(1); v.push_back(0); v.push_back(5);   // line, nups, params, vararg, maxstack
  u32(v, 2); u32(v, 1); u32(v, 2);                                                                // line info (2 ints)
  u32(v, 1); str(v, "self"); u32(v, 0); u32(v, 2);                                                // 1 local
  u32(v, 1); str(v, "up");                                                                        // 1 upvalue
  u32(v, 3); v.push_back(4); str(v, "Script"); v.push_back(3); float f = 1.5f; uint8_t b[4]; std::memcpy(b, &f, 4); v.insert(v.end(), b, b + 4); v.push_back(0);   // 3 constants: string, number, nil
  u32(v, nested); for (int i = 0; i < nested; i++) { str(v, nullptr); u32(v, 0); v.push_back(0); v.push_back(0); v.push_back(0); v.push_back(2); u32(v, 0); u32(v, 0); u32(v, 0); u32(v, 0); u32(v, 0); u32(v, 1); u32(v, ins(LuaOp::Return, 0, 1, 0)); }
  u32(v, 2); u32(v, insBx(LuaOp::GetGlobal, 1, 0)); u32(v, ins(LuaOp::GetTable, 2, 1, kLuaMaxStack + 1));
}
int main() {
  V v = header(); func(v, 2);
  auto c = parseLua50Bytes(v.data(), v.size()); assert(c && c->functionCount == 3 && c->instructionCount == 4);
  auto& m = c->main; assert(m.source == "=t" && m.nups == 0 && m.numParams == 1 && m.maxStack == 5 && m.lineInfo.size() == 2 && m.lineInfo[1] == 2 && m.localNames.size() == 1 && m.upvalueNames[0] == "up" && m.k.size() == 3 && m.protos.size() == 2);
  assert(m.k[0].type == LuaConst::String && m.k[0].str == "Script" && m.k[1].type == LuaConst::Number && m.k[1].num == 1.5 && m.k[2].type == LuaConst::Nil);
  assert(luaOp(m.code[0]) == LuaOp::GetGlobal && luaA(m.code[0]) == 1 && luaBx(m.code[0]) == 0 && luaOp(m.code[1]) == LuaOp::GetTable && luaA(m.code[1]) == 2 && luaB(m.code[1]) == 1 && luaC(m.code[1]) == kLuaMaxStack + 1);
  assert(luaSBx(insBx(LuaOp::Jmp, 0, 131071 - 3)) == -3 && std::string(luaOpName(LuaOp::Closure)) == "CLOSURE" && std::string(luaOpName(LuaOp::Count)) == "?");
  { V t = v; t.push_back(0); assert(!parseLua50Bytes(t.data(), t.size())); }                    // trailing byte
  { V t = v; t.resize(t.size() - 1); assert(!parseLua50Bytes(t.data(), t.size())); }            // truncated
  { V t = v; t[5] = 0; assert(parseLua50Bytes(t.data(), t.size()).error() == Err::Unsupported); } // big endian
  { V t = v; t[13] = 8; assert(parseLua50Bytes(t.data(), t.size()).error() == Err::Unsupported); } // double numbers
  { V t = v; t[4] = 0x51; assert(!parseLua50Bytes(t.data(), t.size())); }
  { V t = v; t[0] = 'x'; assert(parseLua50Bytes(t.data(), t.size()).error() == Err::Format); }
  { V t = v; t[14] = 0; t[15] = 0; t[16] = 0; t[17] = 0; assert(!parseLua50Bytes(t.data(), t.size())); }   // wrong test number
  { V t = header(); u32(t, 0xFFFFFFFF); assert(!parseLua50Bytes(t.data(), t.size())); }          // absurd string length
  { V t = v; /* constant count of the main function set huge */ size_t o = t.size(); (void)o; for (size_t i = 18 + 4 + 2; i + 4 < 80; i++) { V u = t; u[i] = 0xFF; u[i + 1] = 0xFF; u[i + 2] = 0xFF; u[i + 3] = 0x7F; (void)parseLua50Bytes(u.data(), u.size()); } }
  { V t = header(); for (int d = 0; d < 40; d++) { str(t, "=n"); u32(t, 0); t.push_back(0); t.push_back(0); t.push_back(0); t.push_back(2); u32(t, 0); u32(t, 0); u32(t, 0); u32(t, 0); u32(t, 1); } assert(!parseLua50Bytes(t.data(), t.size())); }   // nesting deeper than 32
  std::mt19937 g(5); for (int i = 0; i < 20000; i++) { V u = v; for (int k = 0; k < 3; k++) u[g() % u.size()] = uint8_t(g()); (void)parseLua50Bytes(u.data(), u.size()); }
}
