#include "media/lua50.hpp"
#include <cstring>
namespace kc {
const char* luaOpName(LuaOp op) {
  static const char* n[] = {"MOVE", "LOADK", "LOADBOOL", "LOADNIL", "GETUPVAL", "GETGLOBAL", "GETTABLE", "SETGLOBAL", "SETUPVAL", "SETTABLE", "NEWTABLE", "SELF", "ADD", "SUB", "MUL", "DIV", "POW", "UNM", "NOT", "CONCAT", "JMP", "EQ", "LT", "LE", "TEST", "CALL", "TAILCALL", "RETURN", "FORLOOP", "TFORLOOP", "TFORPREP", "SETLIST", "SETLISTO", "CLOSE", "CLOSURE"};
  return size_t(op) < size_t(LuaOp::Count) ? n[size_t(op)] : "?";
}
namespace {
struct R {
  const uint8_t* p; size_t n; size_t pos = 0; bool bad = false; size_t budget;   // budget bounds total allocation by input size
  bool need(size_t k) { if (bad || k > n - pos) { bad = true; return false; } return true; }
  uint32_t u8() { return need(1) ? p[pos++] : 0; }
  uint32_t u32() { if (!need(4)) return 0; uint32_t v = p[pos] | p[pos + 1] << 8 | p[pos + 2] << 16 | uint32_t(p[pos + 3]) << 24; pos += 4; return v; }
  uint32_t count(size_t elemMin) { const uint32_t c = u32(); if (bad) return 0; if (elemMin && c > (n - pos) / elemMin) { bad = true; return 0; } return c; }   // a count can never exceed what the remaining bytes could hold
  std::string str() { const uint32_t len = u32(); if (bad || len == 0) return {}; if (!need(len)) return {}; std::string s(reinterpret_cast<const char*>(p + pos), len - 1); pos += len; return s; }
};
void func(R& r, LuaProto& f, int depth, size_t& fcount, size_t& icount) {
  if (depth > 32 || ++fcount > 100000) { r.bad = true; return; }
  f.source = r.str(); f.lineDefined = r.u32(); f.nups = uint8_t(r.u8()); f.numParams = uint8_t(r.u8()); f.isVararg = uint8_t(r.u8()); f.maxStack = uint8_t(r.u8());
  const uint32_t nl = r.count(4); if (r.need(size_t(nl) * 4)) { f.lineInfo.resize(nl); for (uint32_t i = 0; i < nl; i++) f.lineInfo[i] = r.u32(); }
  const uint32_t nv = r.count(12); for (uint32_t i = 0; i < nv && !r.bad; i++) { f.localNames.push_back(r.str()); r.u32(); r.u32(); }
  const uint32_t nu = r.count(4); for (uint32_t i = 0; i < nu && !r.bad; i++) f.upvalueNames.push_back(r.str());
  const uint32_t nk = r.count(1);
  for (uint32_t i = 0; i < nk && !r.bad; i++) {
    LuaConst c; const uint32_t t = r.u8();
    if (t == 3) { c.type = LuaConst::Number; if (r.need(4)) { float x; std::memcpy(&x, r.p + r.pos, 4); r.pos += 4; c.num = x; } }
    else if (t == 4) { c.type = LuaConst::String; c.str = r.str(); }
    else if (t == 0) c.type = LuaConst::Nil;
    else { r.bad = true; break; }
    f.k.push_back(std::move(c));
  }
  const uint32_t np = r.count(20); f.protos.reserve(np);
  for (uint32_t i = 0; i < np && !r.bad; i++) { f.protos.emplace_back(); func(r, f.protos.back(), depth + 1, fcount, icount); }
  const uint32_t nc = r.count(4);
  if (r.need(size_t(nc) * 4)) { f.code.resize(nc); for (uint32_t i = 0; i < nc; i++) f.code[i] = r.u32(); icount += nc; }
}
}
std::expected<LuaChunk, Err> parseLua50Bytes(const uint8_t* p, size_t n) {
  static const uint8_t hdr[] = {0x1B, 'L', 'u', 'a', 0x50, 0x01, 4, 4, 4, 6, 8, 9, 9, 4};
  if (n < sizeof hdr + 4 || std::memcmp(p, "\x1B" "Lua", 4) != 0) return std::unexpected(Err::Format);
  if (std::memcmp(p, hdr, sizeof hdr) != 0) return std::unexpected(Err::Unsupported);
  float test; std::memcpy(&test, p + sizeof hdr, 4);
  if (!(test > 31415900.0f && test < 31415960.0f)) return std::unexpected(Err::Format);   // lua_Number sanity value 3.14159265358979323846E7 as a float
  R r{p, n, sizeof hdr + 4, false, n};
  LuaChunk c; func(r, c.main, 0, c.functionCount, c.instructionCount);
  if (r.bad) return std::unexpected(Err::Format);
  if (r.pos != n) return std::unexpected(Err::Format);   // trailing bytes: not understood, do not guess
  return c;
}
std::expected<LuaChunk, Err> parseLua50(const IReadOnlySource& s) {
  constexpr uint64_t kMax = 4u << 20; const uint64_t sz = s.size();
  if (sz > kMax) return std::unexpected(Err::Format);
  std::vector<uint8_t> b(sz); auto r = s.readAt(0, b.data(), b.size());
  if (!r) return std::unexpected(r.error());
  if (*r != sz) return std::unexpected(Err::Io);
  return parseLua50Bytes(b.data(), b.size());
}
}
