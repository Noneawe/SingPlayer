#pragma once
#include "media/lua50.hpp"
#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
namespace kc::lua {
// Small interpreter for the Lua 5.0 bytecode of the game's scripts (see docs/COMPATIBILITY.md). Not a full Lua:
//  - numbers are doubles (the original build uses 4-byte floats); integral values print without decimals, others with %.7g
//  - no garbage collector (shared_ptr; reference cycles such as closures stored in globals live until the process ends)
//  - no metatables, no varargs (none of the 472 functions on the disc uses them), no pcall, no standard library: engine
//    functions are native callbacks registered by the host
//  - errors are returned as text with chunk name and line
class Vm;
class Value;
struct Table; struct Function;
using NativeFn = std::function<std::vector<Value>(Vm&, std::vector<Value>&)>;
class Value {
public:
  enum class T : uint8_t { Nil, Bool, Number, String, Table, Function };
  Value() = default;
  static Value boolean(bool b) { Value v; v.t_ = T::Bool; v.n_ = b; return v; }
  static Value number(double d) { Value v; v.t_ = T::Number; v.n_ = d; return v; }
  static Value string(std::string s) { Value v; v.t_ = T::String; v.p_ = std::make_shared<std::string>(std::move(s)); return v; }
  static Value table(std::shared_ptr<Table> t) { Value v; v.t_ = T::Table; v.p_ = std::move(t); return v; }
  static Value function(std::shared_ptr<Function> f) { Value v; v.t_ = T::Function; v.p_ = std::move(f); return v; }
  T type() const { return t_; }
  bool isNil() const { return t_ == T::Nil; }
  bool truthy() const { return !(t_ == T::Nil || (t_ == T::Bool && n_ == 0)); }
  double num() const { return n_; }
  bool boolean() const { return n_ != 0; }
  const std::string& str() const { return *static_cast<const std::string*>(p_.get()); }
  Table* tbl() const { return static_cast<Table*>(p_.get()); }
  Function* fn() const { return static_cast<Function*>(p_.get()); }
  std::shared_ptr<Table> tblPtr() const { return std::static_pointer_cast<Table>(p_); }
  bool operator==(const Value& o) const;
  size_t hash() const;
  const char* typeName() const;
private:
  T t_ = T::Nil; double n_ = 0; std::shared_ptr<void> p_;
};
struct ValueHash { size_t operator()(const Value& v) const { return v.hash(); } };
struct Table {
  std::unordered_map<Value, Value, ValueHash> map;
  std::function<Value(Vm&, const Value& key)> missing;         // optional: value for an absent key (used by stubs)
  std::function<std::vector<Value>(Vm&, std::vector<Value>&)> callFn;   // optional: makes the table callable (stubs)
  bool stub = false;                                           // arithmetic/comparison/concat on a stub give stubs/false/"?" instead of errors
  Value get(const Value& k) const { auto it = map.find(k); return it == map.end() ? Value() : it->second; }
  void set(const Value& k, const Value& v) { if (v.isNil()) map.erase(k); else map[k] = v; }
  double length() const { double n = 0; while (map.count(Value::number(n + 1))) n++; return n; }   // border by probing 1,2,3..
};
struct UpCell { Value* open = nullptr; Value closed; Value& ref() { return open ? *open : closed; } };
struct Function {
  std::shared_ptr<const LuaChunk> chunk;                       // keeps the prototype alive
  const LuaProto* proto = nullptr; std::string name;
  std::vector<std::shared_ptr<UpCell>> ups; std::shared_ptr<const std::vector<Value>> consts;
  NativeFn native;                                              // set for host functions
};
class Vm {
public:
  Vm();
  Value global(const std::string& name) const { return globals_->get(Value::string(name)); }
  void setGlobal(const std::string& name, Value v) { globals_->set(Value::string(name), std::move(v)); }
  std::shared_ptr<Table> globals() const { return globals_; }
  static Value newTable() { return Value::table(std::make_shared<Table>()); }
  static Value native(std::string name, NativeFn f);
  // Stub object for exploring missing engine API: indexing gives child stubs, calling logs the dotted path and returns a stub.
  using StubLog = std::function<void(const std::string& path, const std::vector<Value>& args)>;
  static Value stub(const std::string& path, StubLog onCall);
  // Wrap the main function of a loaded chunk as a callable value. `chunkName` appears in error messages.
  Value load(std::shared_ptr<const LuaChunk> chunk, const std::string& chunkName);
  std::expected<std::vector<Value>, std::string> call(const Value& f, std::vector<Value> args = {});
  std::vector<Value> callRaw(const Value& f, std::vector<Value> args);   // throws LuaError; for natives calling back into Lua
  static std::string toString(const Value& v);
  struct LuaError { std::string msg; };
private:
  std::vector<Value> exec(Function& fn, std::vector<Value>& args);
  std::shared_ptr<const std::vector<Value>> constsFor(const LuaProto& p, const std::shared_ptr<const LuaChunk>& owner);
  std::shared_ptr<Table> globals_;
  // Converted constants per prototype. The entry pins its chunk so a freed chunk's address can never be reused as a stale key.
  std::unordered_map<const LuaProto*, std::pair<std::shared_ptr<const LuaChunk>, std::shared_ptr<const std::vector<Value>>>> constCache_;
  int depth_ = 0;
};
}
