// =============================================================================
//  Typy minimalne: dokładnie to, co treść gwarantuje o parametrach szablonu.
//
//  * K – „semantyka wartości, czyli dostępne są dla niego bezparametrowy
//        konstruktor domyślny, konstruktor kopiujący, konstruktor przenoszący,
//        operatory przypisania i destruktor. Ponadto na obiektach typu K wolno
//        wykonywać wszelkie porównania.” (Brak std::hash, brak operator<<.)
//  * V – „wolno jedynie założyć, że ma publiczny konstruktor kopiujący
//        i publiczny destruktor.” (Brak konstruktora domyślnego, brak
//        przypisania, brak porównań; przenoszenie odbywa się kopiowaniem.)
//  * C – obiekt funkcyjny z operatorem wywołania const.
//
//  Ten plik jest dołączany PO stack.h, żeby nie dostarczać mu nagłówków.
// =============================================================================
#ifndef STACK_TESTS_MINIMAL_H
#define STACK_TESTS_MINIMAL_H

#include <compare>

namespace minimal {

class Key {
public:
  Key() = default;
  explicit Key(int v) : v_(v) {}
  Key(Key const &) = default;
  Key(Key &&) = default;
  Key &operator=(Key const &) = default;
  Key &operator=(Key &&) = default;
  ~Key() = default;
  friend bool operator==(Key const &, Key const &) = default;
  friend auto operator<=>(Key const &, Key const &) = default;
  int get() const { return v_; }

private:
  int v_ = 0;
};

class Value {
public:
  Value(Value const &) = default;
  ~Value() = default;
  Value &operator=(Value const &) = delete;
  static Value make(int v) { return Value(v); } // tylko do tworzenia w testach
  int get() const { return v_; }
  void set(int v) { v_ = v; }

private:
  explicit Value(int v) : v_(v) {}
  int v_;
};

struct Compare {
  bool operator()(Key const &a, Key const &b) const { return a.get() > b.get(); }
};

} // namespace minimal

#endif // STACK_TESTS_MINIMAL_H
