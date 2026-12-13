// ŚCISŁE: V z jawnie usuniętym konstruktorem przenoszącym. Ma publiczny
// konstruktor kopiujący i publiczny destruktor, więc spełnia założenia treści
// – stos nie powinien wywoływać std::move na wartościach.
#include "stack.h"

#include "exercise.h"

#include <compare>
#include <cstdio>

namespace nomove {

class Value {
public:
  Value(Value const &) = default;
  Value(Value &&) = delete;
  ~Value() = default;
  Value &operator=(Value const &) = delete;
  Value &operator=(Value &&) = delete;
  static Value make(int v) { return Value(v); }
  int get() const { return v_; }
  void set(int v) { v_ = v; }

private:
  explicit Value(int v) : v_(v) {}
  int v_;
};

struct Key {
  int v = 0;
  int get() const { return v; }
  friend auto operator<=>(Key const &, Key const &) = default;
};

} // namespace nomove

int main() {
  auto key = [](int x) { return nomove::Key{x}; };
  auto value = [](int x) { return nomove::Value::make(x); };
  std::printf("%d\n", exercise<cxx::stack<nomove::Key, nomove::Value>>(key, value));
  return 0;
}
