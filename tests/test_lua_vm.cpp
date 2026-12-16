#include "script/lua_vm.hpp"
#include <cstdio>
#include <cassert>
#include <cstring>
using namespace kc;
using namespace kc::lua;
using V = std::vector<uint8_t>;
using I = std::vector<uint32_t>;
static uint32_t ins(LuaOp op, uint32_t a, uint32_t b, uint32_t c) { return uint32_t(op) | c << 6 | b << 15 | a << 24; }
static uint32_t insBx(LuaOp op, uint32_t a, uint32_t bx) { return uint32_t(op) | bx << 6 | a << 24; }
static uint32_t jmp(int32_t d) { return insBx(LuaOp::Jmp, 0, uint32_t(d + 131071)); }
static uint32_t RK(uint32_t k) { return kLuaMaxStack + k; }
static LuaConst N(double d) { LuaConst c; c.type = LuaConst::Number; c.num = d; return c; }
static LuaConst S(const char* s) { LuaConst c; c.type = LuaConst::String; c.str = s; return c; }
static LuaProto proto(I code, std::vector<LuaConst> k, uint8_t nups = 0, uint8_t params = 0) { LuaProto p; p.code = std::move(code); p.k = std::move(k); p.nups = nups; p.numParams = params; p.maxStack = 20; p.lineInfo.assign(p.code.size(), 7); return p; }
static Value run(Vm& vm, LuaProto main, std::string* err = nullptr) {
  auto c = std::make_shared<LuaChunk>(); c->main = std::move(main);
  auto r = vm.call(vm.load(c, "t")); if (err) { *err = r ? "" : r.error(); } else if (!r) { std::fprintf(stderr, "vm error: %s\n", r.error().c_str()); assert(false); }
  return r && !r->empty() ? (*r)[0] : Value();
}
int main() {
  Vm vm;
  // x = 2 + 3*4 ; return x
  run(vm, proto({ins(LuaOp::Mul, 0, RK(2), RK(3)), ins(LuaOp::Add, 0, RK(1), 0), insBx(LuaOp::SetGlobal, 0, 0), ins(LuaOp::Return, 0, 1, 0)}, {S("x"), N(2), N(3), N(4)}));
  assert(vm.global("x").num() == 14);
  // closure with an upvalue counter: local n = 0; f = function() n = n + 1; return n end; f(); r = f()
  { LuaProto f = proto({ins(LuaOp::GetUpval, 0, 0, 0), ins(LuaOp::Add, 0, 0, RK(0)), ins(LuaOp::SetUpval, 0, 0, 0), ins(LuaOp::Return, 0, 2, 0)}, {N(1)}, 1);
    LuaProto m = proto({insBx(LuaOp::LoadK, 0, 0), insBx(LuaOp::Closure, 1, 0), ins(LuaOp::Move, 0, 0, 0), ins(LuaOp::Move, 2, 1, 0), ins(LuaOp::Call, 2, 1, 2), ins(LuaOp::Move, 3, 1, 0), ins(LuaOp::Call, 3, 1, 2), insBx(LuaOp::SetGlobal, 3, 1), ins(LuaOp::Return, 0, 1, 0)}, {N(0), S("r")});
    m.protos.push_back(f); run(vm, m); assert(vm.global("r").num() == 2); }
  // numeric for: s = 0; for i = 1, 4 do s = s + i end
  run(vm, proto({insBx(LuaOp::LoadK, 5, 0), insBx(LuaOp::LoadK, 0, 1), insBx(LuaOp::LoadK, 1, 2), insBx(LuaOp::LoadK, 2, 1), ins(LuaOp::Sub, 0, 0, 2), jmp(1), ins(LuaOp::Add, 5, 5, 0), insBx(LuaOp::ForLoop, 0, uint32_t(-2 + 131071)), insBx(LuaOp::SetGlobal, 5, 3), ins(LuaOp::Return, 0, 1, 0)}, {N(0), N(1), N(4), S("s")}));
  assert(vm.global("s").num() == 10);
  // if 1 < 2 then z = "yes" else z = "no" end   (and the false case with 2 < 1)
  for (int ord = 0; ord < 2; ord++) {
    run(vm, proto({ins(LuaOp::Lt, 1, RK(ord ? 1 : 0), RK(ord ? 0 : 1)), jmp(2), insBx(LuaOp::LoadK, 0, 3), jmp(1), insBx(LuaOp::LoadK, 0, 2), insBx(LuaOp::SetGlobal, 0, 4), ins(LuaOp::Return, 0, 1, 0)}, {N(1), N(2), S("yes"), S("no"), S("z")}));
    assert(vm.global("z").str() == (ord ? "no" : "yes"));
  }
  // native call, table set/get, method call (SELF), concat with number
  vm.setGlobal("add", Vm::native("add", [](Vm&, std::vector<Value>& a) { return std::vector<Value>{Value::number(a[0].num() + a[1].num())}; }));
  { auto obj = Vm::newTable(); obj.tbl()->set(Value::string("name"), Vm::native("name", [](Vm&, std::vector<Value>& a) { return std::vector<Value>{Value::string(a[0].tbl()->get(Value::string("id")).str() + "!")}; })); obj.tbl()->set(Value::string("id"), Value::string("obj")); vm.setGlobal("O", obj); }
  run(vm, proto({insBx(LuaOp::GetGlobal, 0, 0), insBx(LuaOp::LoadK, 1, 1), insBx(LuaOp::LoadK, 2, 2), ins(LuaOp::Call, 0, 3, 2), insBx(LuaOp::SetGlobal, 0, 3),
                 insBx(LuaOp::GetGlobal, 4, 4), ins(LuaOp::Self, 5, 4, RK(5)), ins(LuaOp::Call, 5, 2, 2), insBx(LuaOp::SetGlobal, 5, 6),
                 insBx(LuaOp::LoadK, 7, 7), insBx(LuaOp::LoadK, 8, 8), ins(LuaOp::Concat, 9, 7, 8), insBx(LuaOp::SetGlobal, 9, 9), ins(LuaOp::Return, 0, 1, 0)},
                {S("add"), N(40), N(2), S("y"), S("O"), S("name"), S("m"), S("n="), N(1.5), S("c")}));
  assert(vm.global("y").num() == 42 && vm.global("m").str() == "obj!" && vm.global("c").str() == "n=1.5");
  // SETLIST: t = {10, 20}
  run(vm, proto({ins(LuaOp::NewTable, 0, 0, 0), insBx(LuaOp::LoadK, 1, 0), insBx(LuaOp::LoadK, 2, 1), insBx(LuaOp::SetList, 0, 1), insBx(LuaOp::SetGlobal, 0, 2), ins(LuaOp::Return, 0, 1, 0)}, {N(10), N(20), S("t")}));
  assert(vm.global("t").tbl()->get(Value::number(2)).num() == 20 && vm.global("t").tbl()->length() == 2);
  // errors: call of a nil global names it; line is reported; arithmetic on nil; indexing a number; stack depth
  { std::string e; run(vm, proto({insBx(LuaOp::GetGlobal, 0, 0), ins(LuaOp::Call, 0, 1, 1), ins(LuaOp::Return, 0, 1, 0)}, {S("nope")}), &e); assert(e == "t:7: attempt to call a nil value (global 'nope')"); }
  { std::string e; run(vm, proto({insBx(LuaOp::GetGlobal, 0, 0), ins(LuaOp::Add, 1, 0, RK(1)), ins(LuaOp::Return, 0, 1, 0)}, {S("zz"), N(1)}), &e); assert(e.find("arithmetic on a nil value") != std::string::npos); }
  { std::string e; run(vm, proto({insBx(LuaOp::LoadK, 0, 0), ins(LuaOp::GetTable, 1, 0, RK(0)), ins(LuaOp::Return, 0, 1, 0)}, {N(5)}), &e); assert(e.find("index a number value") != std::string::npos); }
  { std::string e; LuaProto f = proto({insBx(LuaOp::GetGlobal, 0, 0), ins(LuaOp::Call, 0, 1, 1), ins(LuaOp::Return, 0, 1, 0)}, {S("rec")}); auto c = std::make_shared<LuaChunk>(); c->main = f; vm.setGlobal("rec", vm.load(c, "rec")); auto r = vm.call(vm.global("rec")); assert(!r && r.error().find("stack overflow") != std::string::npos); }
  // malformed bytecode must not crash
  { std::string e; run(vm, proto({insBx(LuaOp::LoadK, 0, 99), ins(LuaOp::Return, 0, 1, 0)}, {N(1)}), &e); assert(e.find("bad constant") != std::string::npos); }
  { std::string e; run(vm, proto({ins(LuaOp::Move, 0, 400, 0), ins(LuaOp::Return, 0, 1, 0)}, {}), &e); assert(e.find("bad register") != std::string::npos); }
  { std::string e; run(vm, proto({jmp(1000)}, {}), &e); assert(e.find("jump out of range") != std::string::npos); }
  { std::string e; run(vm, proto({ins(LuaOp::Move, 0, 0, 0)}, {}), &e); assert(e.find("off the end") != std::string::npos); }
  { std::string e; run(vm, proto({insBx(LuaOp::Closure, 0, 3), ins(LuaOp::Return, 0, 1, 0)}, {}), &e); assert(e.find("bad closure") != std::string::npos); }
  // stub exploration: unknown API does not stop the script, calls are logged
  { std::vector<std::string> log; Vm v2; v2.globals()->missing = [&](Vm&, const Value& k) { return Vm::stub(k.str(), [&](const std::string& s, const std::vector<Value>&) { log.push_back(s); }); };
    run(v2, proto({insBx(LuaOp::GetGlobal, 0, 0), ins(LuaOp::GetTable, 0, 0, RK(1)), insBx(LuaOp::LoadK, 1, 2), ins(LuaOp::Call, 0, 2, 2), ins(LuaOp::Add, 1, 0, RK(2)), ins(LuaOp::Return, 0, 1, 0)}, {S("Menus"), S("Show"), N(1)}));
    assert(log.size() == 1 && log[0] == "Menus.Show"); }
  assert(Vm::toString(Value::number(3)) == "3" && Vm::toString(Value::number(0.25)) == "0.25" && Vm::toString(Value()) == "nil");
}
