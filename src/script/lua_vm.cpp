#include "script/lua_vm.hpp"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
namespace kc::lua {
// ---- Value ----
const char* Value::typeName() const { static const char* n[] = {"nil", "boolean", "number", "string", "table", "function"}; return n[size_t(t_)]; }
bool Value::operator==(const Value& o) const {
  if (t_ != o.t_) return false;
  switch (t_) { case T::Nil: return true; case T::Bool: case T::Number: return n_ == o.n_; case T::String: return str() == o.str(); default: return p_ == o.p_; }
}
size_t Value::hash() const {
  switch (t_) { case T::Nil: return 0; case T::Bool: return n_ != 0; case T::Number: return std::hash<double>()(n_ == 0 ? 0.0 : n_); case T::String: return std::hash<std::string>()(str()); default: return std::hash<const void*>()(p_.get()); }
}
std::string Vm::toString(const Value& v) {
  char b[64];
  switch (v.type()) {
    case Value::T::Nil: return "nil";
    case Value::T::Bool: return v.boolean() ? "true" : "false";
    case Value::T::Number: if (v.num() == std::floor(v.num()) && std::fabs(v.num()) < 1e15) std::snprintf(b, sizeof b, "%.0f", v.num()); else std::snprintf(b, sizeof b, "%.7g", v.num()); return b;   // ponytail: original float formatting not checked
    case Value::T::String: return v.str();
    case Value::T::Table: std::snprintf(b, sizeof b, "table: %p", static_cast<void*>(v.tbl())); return b;
    default: std::snprintf(b, sizeof b, "function: %p", static_cast<void*>(v.fn())); return b;
  }
}
// ---- Vm helpers ----
Vm::Vm() : globals_(std::make_shared<Table>()) {}
Value Vm::native(std::string name, NativeFn f) { auto fn = std::make_shared<Function>(); fn->name = std::move(name); fn->native = std::move(f); return Value::function(fn); }
Value Vm::stub(const std::string& path, StubLog onCall) {
  auto t = std::make_shared<Table>(); t->stub = true; std::weak_ptr<Table> wt = t;
  t->missing = [path, onCall, wt](Vm&, const Value& k) {
    Value child = stub(path + "." + (k.type() == Value::T::String ? k.str() : toString(k)), onCall);
    if (auto s = wt.lock()) s->set(k, child);
    return child;
  };
  t->callFn = [path, onCall](Vm&, std::vector<Value>& a) { onCall(path, a); return std::vector<Value>{stub(path + "()", onCall)}; };
  return Value::table(t);
}
std::shared_ptr<const std::vector<Value>> Vm::constsFor(const LuaProto& p, const std::shared_ptr<const LuaChunk>& owner) {
  auto it = constCache_.find(&p); if (it != constCache_.end()) return it->second.second;
  auto v = std::make_shared<std::vector<Value>>();
  for (auto& k : p.k) v->push_back(k.type == LuaConst::Number ? Value::number(k.num) : k.type == LuaConst::String ? Value::string(k.str) : Value());
  constCache_[&p] = {owner, v}; return v;
}
Value Vm::load(std::shared_ptr<const LuaChunk> chunk, const std::string& chunkName) {
  auto fn = std::make_shared<Function>(); fn->proto = &chunk->main; fn->name = chunkName; fn->consts = constsFor(*fn->proto, chunk); fn->chunk = std::move(chunk);
  if (fn->proto->nups != 0) fn->ups.resize(fn->proto->nups, std::make_shared<UpCell>());   // main chunks have none; keep safe
  return Value::function(fn);
}
std::expected<std::vector<Value>, std::string> Vm::call(const Value& f, std::vector<Value> args) {
  const int saved = depth_;
  try { return callRaw(f, std::move(args)); } catch (const LuaError& e) { depth_ = saved; return std::unexpected(e.msg); }
}
std::vector<Value> Vm::callRaw(const Value& f, std::vector<Value> args) {
  if (f.type() == Value::T::Function) { Function& fn = *f.fn(); return fn.native ? fn.native(*this, args) : exec(fn, args); }
  if (f.type() == Value::T::Table && f.tbl()->callFn) return f.tbl()->callFn(*this, args);
  throw LuaError{std::string("attempt to call a ") + f.typeName() + " value"};
}
// ---- interpreter ----
namespace {
bool toNum(const Value& v, double& out) {
  if (v.type() == Value::T::Number) { out = v.num(); return true; }
  if (v.type() == Value::T::String) { const char* s = v.str().c_str(); char* e; out = std::strtod(s, &e); return e != s && *e == 0; }
  return false;
}
}
std::vector<Value> Vm::exec(Function& fn, std::vector<Value>& args) {
  const LuaProto& p = *fn.proto; const auto& K = *fn.consts;
  if (depth_ >= 100) throw LuaError{fn.name + ": stack overflow"};
  if (p.isVararg) throw LuaError{fn.name + ": vararg functions are not supported"};
  struct Depth { int& d; explicit Depth(int& x) : d(x) { d++; } ~Depth() { d--; } } depthGuard(depth_);
  std::vector<Value> reg(size_t(p.maxStack) + 64);
  for (size_t i = 0; i < args.size() && i < p.numParams && i < reg.size(); i++) reg[i] = args[i];
  std::vector<std::pair<uint32_t, std::shared_ptr<UpCell>>> open;   // open upvalues of this frame: register -> cell
  auto closeFrom = [&](uint32_t from) { for (size_t i = 0; i < open.size();) { if (open[i].first >= from) { open[i].second->closed = *open[i].second->open; open[i].second->open = nullptr; open.erase(open.begin() + long(i)); } else i++; } };
  struct Closer { std::function<void()> f; ~Closer() { f(); } } closer{[&] { closeFrom(0); }};
  size_t pc = 0, top = 0;
  auto where = [&]() { return fn.name + ":" + std::to_string(pc > 0 && pc - 1 < p.lineInfo.size() ? p.lineInfo[pc - 1] : 0) + ": "; };
  auto fail = [&](const std::string& m) -> LuaError { return LuaError{where() + m}; };
  auto R = [&](uint32_t i) -> Value& { if (i >= reg.size()) throw fail("bad register"); return reg[i]; };
  auto RK = [&](uint32_t i) -> const Value& { if (i >= kLuaMaxStack) { if (i - kLuaMaxStack >= K.size()) throw fail("bad constant"); return K[i - kLuaMaxStack]; } return R(i); };
  auto KS = [&](uint32_t i) -> const Value& { if (i >= K.size()) throw fail("bad constant"); return K[i]; };
  auto describe = [&](uint32_t a) -> std::string {   // name of the value in register a, found by looking back for the load
    for (size_t q = pc - 1; q-- > 0 && pc - q < 24;) { const uint32_t w = p.code[q];
      const LuaOp o = luaOp(w); if (luaA(w) != a) continue;
      if (o == LuaOp::GetGlobal && luaBx(w) < K.size() && K[luaBx(w)].type() == Value::T::String) return " (global '" + K[luaBx(w)].str() + "')";
      if ((o == LuaOp::GetTable || o == LuaOp::Self) && luaC(w) >= kLuaMaxStack && luaC(w) - kLuaMaxStack < K.size() && K[luaC(w) - kLuaMaxStack].type() == Value::T::String) return (o == LuaOp::Self ? " (method '" : " (field '") + K[luaC(w) - kLuaMaxStack].str() + "')";
      break; }
    return "";
  };
  auto index = [&](const Value& t, const Value& k, uint32_t a) -> Value {
    if (t.type() != Value::T::Table) throw fail(std::string("attempt to index a ") + t.typeName() + " value" + describe(a));
    Value v = t.tbl()->get(k); if (v.isNil() && t.tbl()->missing) v = t.tbl()->missing(*this, k); return v;
  };
  auto arith = [&](LuaOp o, const Value& x, const Value& y) -> Value {
    double a, b;
    if (!toNum(x, a) || !toNum(y, b)) {
      if ((x.type() == Value::T::Table && x.tbl()->stub) || (y.type() == Value::T::Table && y.tbl()->stub)) return stub("?arith", [](const std::string&, const std::vector<Value>&) {});
      throw fail(std::string("attempt to perform arithmetic on a ") + (toNum(x, a) ? y : x).typeName() + " value");
    }
    switch (o) { case LuaOp::Add: return Value::number(a + b); case LuaOp::Sub: return Value::number(a - b); case LuaOp::Mul: return Value::number(a * b); case LuaOp::Div: return Value::number(a / b); default: return Value::number(std::pow(a, b)); }
  };
  auto less = [&](const Value& x, const Value& y, bool orEqual) -> bool {
    if (x.type() == Value::T::Number && y.type() == Value::T::Number) return orEqual ? x.num() <= y.num() : x.num() < y.num();
    if (x.type() == Value::T::String && y.type() == Value::T::String) return orEqual ? x.str() <= y.str() : x.str() < y.str();
    if ((x.type() == Value::T::Table && x.tbl()->stub) || (y.type() == Value::T::Table && y.tbl()->stub)) return false;
    throw fail(std::string("attempt to compare ") + x.typeName() + " with " + y.typeName());
  };
  auto jumpBy = [&](int32_t d) { const int64_t t = int64_t(pc) + d; if (t < 0 || t > int64_t(p.code.size())) throw fail("jump out of range"); pc = size_t(t); };
  auto doCall = [&](uint32_t a, uint32_t b, uint32_t c) {
    const size_t nargs = b ? b - 1 : (top > a + 1 ? top - a - 1 : 0);
    if (a + 1 + nargs > reg.size()) throw fail("stack overflow");
    std::vector<Value> av(reg.begin() + long(a) + 1, reg.begin() + long(a + 1 + nargs));
    Value f = R(a);
    if (!(f.type() == Value::T::Function || (f.type() == Value::T::Table && f.tbl()->callFn))) throw fail(std::string("attempt to call a ") + f.typeName() + " value" + describe(a));
    std::vector<Value> res;
    try { res = callRaw(f, std::move(av)); } catch (LuaError& e) { if (e.msg.rfind(fn.name + ":", 0) != 0 && e.msg.find(':') == std::string::npos) e.msg = where() + e.msg; throw; }
    if (c == 0) { if (a + res.size() > reg.size()) throw fail("stack overflow"); for (size_t i = 0; i < res.size(); i++) reg[a + i] = res[i]; top = a + res.size(); }
    else for (uint32_t i = 0; i + 1 < c; i++) R(a + i) = i < res.size() ? res[i] : Value();
  };
  while (true) {
    if (pc >= p.code.size()) throw fail("ran off the end of the code");
    const uint32_t i = p.code[pc++]; const uint32_t a = luaA(i);
    switch (luaOp(i)) {
      case LuaOp::Move: R(a) = R(luaB(i)); break;
      case LuaOp::LoadK: R(a) = KS(luaBx(i)); break;
      case LuaOp::LoadBool: R(a) = Value::boolean(luaB(i) != 0); if (luaC(i)) pc++; break;
      case LuaOp::LoadNil: for (uint32_t r = a; r <= luaB(i); r++) R(r) = Value(); break;
      case LuaOp::GetUpval: if (luaB(i) >= fn.ups.size()) throw fail("bad upvalue"); R(a) = fn.ups[luaB(i)]->ref(); break;
      case LuaOp::SetUpval: if (luaB(i) >= fn.ups.size()) throw fail("bad upvalue"); fn.ups[luaB(i)]->ref() = R(a); break;
      case LuaOp::GetGlobal: { const Value& k = KS(luaBx(i)); Value v = globals_->get(k); if (v.isNil() && globals_->missing) v = globals_->missing(*this, k); R(a) = v; break; }
      case LuaOp::SetGlobal: globals_->set(KS(luaBx(i)), R(a)); break;
      case LuaOp::GetTable: { Value v = index(R(luaB(i)), RK(luaC(i)), luaB(i)); R(a) = v; break; }
      case LuaOp::SetTable: { Value& t = R(a); if (t.type() != Value::T::Table) throw fail(std::string("attempt to index a ") + t.typeName() + " value" + describe(a)); const Value& k = RK(luaB(i)); if (k.isNil()) throw fail("table index is nil"); t.tbl()->set(k, RK(luaC(i))); break; }
      case LuaOp::NewTable: R(a) = newTable(); break;
      case LuaOp::Self: { Value obj = R(luaB(i)); Value m = index(obj, RK(luaC(i)), luaB(i)); R(a + 1) = obj; R(a) = m; break; }
      case LuaOp::Add: case LuaOp::Sub: case LuaOp::Mul: case LuaOp::Div: case LuaOp::Pow: R(a) = arith(luaOp(i), RK(luaB(i)), RK(luaC(i))); break;
      case LuaOp::Unm: { double x; const Value& v = R(luaB(i)); if (!toNum(v, x)) { if (v.type() == Value::T::Table && v.tbl()->stub) { R(a) = v; break; } throw fail(std::string("attempt to perform arithmetic on a ") + v.typeName() + " value"); } R(a) = Value::number(-x); break; }
      case LuaOp::Not: R(a) = Value::boolean(!R(luaB(i)).truthy()); break;
      case LuaOp::Concat: {
        std::string out;
        for (uint32_t r = luaB(i); r <= luaC(i); r++) { const Value& v = R(r);
          if (v.type() == Value::T::String || v.type() == Value::T::Number) out += toString(v);
          else if (v.type() == Value::T::Table && v.tbl()->stub) out += "?";
          else throw fail(std::string("attempt to concatenate a ") + v.typeName() + " value"); }
        R(a) = Value::string(std::move(out)); break; }
      case LuaOp::Jmp: jumpBy(luaSBx(i)); break;
      case LuaOp::Eq: case LuaOp::Lt: case LuaOp::Le: {   // if ((RK(B) op RK(C)) ~= A) then pc++ else do the JMP that follows
        const Value& x = RK(luaB(i)); const Value& y = RK(luaC(i));
        const bool r = luaOp(i) == LuaOp::Eq ? x == y : less(x, y, luaOp(i) == LuaOp::Le);
        if (r != (a != 0)) pc++; else { if (pc >= p.code.size()) throw fail("missing jump"); const int32_t d = luaSBx(p.code[pc]); pc++; jumpBy(d); }
        break; }
      case LuaOp::Test: {   // if (R(B) <=> C) then R(A) := R(B) and take the JMP that follows, else pc++
        const Value& v = R(luaB(i));
        if (v.truthy() == (luaC(i) != 0)) { R(a) = v; if (pc >= p.code.size()) throw fail("missing jump"); const int32_t d = luaSBx(p.code[pc]); pc++; jumpBy(d); } else pc++;
        break; }
      case LuaOp::Call: case LuaOp::TailCall: doCall(a, luaB(i), luaOp(i) == LuaOp::TailCall ? 0 : luaC(i)); break;   // a tail call is followed by RETURN A 0
      case LuaOp::Return: {
        const size_t n = luaB(i) ? luaB(i) - 1 : (top > a ? top - a : 0);
        if (a + n > reg.size()) throw fail("stack overflow");
        return std::vector<Value>(reg.begin() + long(a), reg.begin() + long(a + n)); }
      case LuaOp::ForLoop: {
        double idx, lim, step;
        if (!toNum(R(a), idx) || !toNum(R(a + 1), lim) || !toNum(R(a + 2), step)) throw fail("'for' initial value must be a number");
        idx += step;
        if (step > 0 ? idx <= lim : idx >= lim) { R(a) = Value::number(idx); jumpBy(luaSBx(i)); }
        break; }
      case LuaOp::SetList: case LuaOp::SetListO: {
        Value& t = R(a); if (t.type() != Value::T::Table) throw fail("SETLIST on a non-table");
        const uint32_t bx = luaBx(i), fpf = 32; uint32_t n = luaOp(i) == LuaOp::SetList ? bx % fpf + 1 : uint32_t(top > a ? top - a - 1 : 0); const uint32_t base = bx - bx % fpf;
        for (; n > 0; n--) t.tbl()->set(Value::number(double(base + n)), R(a + n));
        break; }
      case LuaOp::Close: closeFrom(a); break;
      case LuaOp::Closure: {
        if (luaBx(i) >= p.protos.size()) throw fail("bad closure index");
        const LuaProto& np = p.protos[luaBx(i)];
        auto nf = std::make_shared<Function>(); nf->chunk = fn.chunk; nf->proto = &np; nf->name = fn.name; nf->consts = constsFor(np, fn.chunk);
        for (uint32_t u = 0; u < np.nups; u++) {
          if (pc >= p.code.size()) throw fail("missing upvalue descriptor");
          const uint32_t d = p.code[pc++];
          if (luaOp(d) == LuaOp::Move) {
            const uint32_t r = luaB(d); if (r >= reg.size()) throw fail("bad register");
            std::shared_ptr<UpCell> cell; for (auto& o : open) if (o.first == r) cell = o.second;
            if (!cell) { cell = std::make_shared<UpCell>(); cell->open = &reg[r]; open.emplace_back(r, cell); }
            nf->ups.push_back(cell);
          } else if (luaOp(d) == LuaOp::GetUpval) { if (luaB(d) >= fn.ups.size()) throw fail("bad upvalue"); nf->ups.push_back(fn.ups[luaB(d)]); }
          else throw fail("bad upvalue descriptor");
        }
        R(a) = Value::function(nf); break; }
      default: throw fail(std::string("unsupported opcode ") + luaOpName(luaOp(i)));
    }
  }
}
}
