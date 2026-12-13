// =============================================================================
//  instrumented.h – typy-szpiedzy do testowania cxx::stack.
//
//  * Key        – typ klucza o semantyce wartości (zgodnie z treścią: konstruktor
//                 domyślny, kopiujący, przenoszący, operatory przypisania,
//                 destruktor i wszystkie porównania). Zlicza operacje, wykrywa
//                 użycie zniszczonego obiektu oraz porównywanie / kopiowanie
//                 obiektu, z którego przeniesiono wartość (moved-from).
//  * Value      – typ wartości mający WYŁĄCZNIE to, co gwarantuje treść:
//                 publiczny konstruktor kopiujący i publiczny destruktor (brak
//                 konstruktora domyślnego, przenoszącego i przypisań).
//                 Konstruktor Value(int) jest jawny i służy tylko testom.
//  * KeyLess, KeyGreater – komparatory (parametr C) zliczające wywołania.
//  * Wstrzykiwanie wyjątków w n-tym „punkcie awarii”: konstrukcja / kopiowanie
//    / przenoszenie / przypisanie / porównanie klucza, kopiowanie wartości,
//    wywołanie komparatora, alokacja pamięci (wtedy std::bad_alloc).
//    Wyjątek InjectedFault celowo NIE dziedziczy po std::exception – stos ma
//    przepuszczać wszelkie wyjątki, nie tylko standardowe.
//  * Zastąpione globalne operator new / delete – liczniki alokacji.
//
//  Po każdym teście automatycznie sprawdzane jest, czy wszystkie obiekty Key
//  i Value zostały zniszczone (wykrywa wycieki, także cykle shared_ptr).
//
//  Każdy program testowy jest jedną jednostką translacji, więc definicje
//  operatorów new / delete w tym nagłówku nie łamią zasady jednej definicji.
// =============================================================================
#ifndef STACK_TESTS_INSTRUMENTED_H
#define STACK_TESTS_INSTRUMENTED_H

#include "testlib.h"

#include <compare>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <new>

namespace tst {

// ----------------------------------------------------------------------------
//  Wstrzykiwanie wyjątków.
// ----------------------------------------------------------------------------
enum Fault : unsigned {
  F_KEY_DEFAULT = 1u << 0, // konstruktor domyślny K
  F_KEY_COPY = 1u << 1,    // konstruktor kopiujący K
  F_KEY_MOVE = 1u << 2,    // konstruktor przenoszący K
  F_KEY_ASSIGN = 1u << 3,  // przypisania K
  F_KEY_COMPARE = 1u << 4, // operatory porównania K (==, <=>, <, ...)
  F_COMPARATOR = 1u << 5,  // wywołanie komparatora C
  F_VALUE_COPY = 1u << 6,  // konstruktor kopiujący V
  F_ALLOC = 1u << 7,       // globalny operator new -> std::bad_alloc
  F_ALL = 0xFFu,
};

inline char const *fault_name(unsigned kind) {
  switch (kind) {
  case F_KEY_DEFAULT:
    return "konstruktor domyślny klucza";
  case F_KEY_COPY:
    return "konstruktor kopiujący klucza";
  case F_KEY_MOVE:
    return "konstruktor przenoszący klucza";
  case F_KEY_ASSIGN:
    return "przypisanie klucza";
  case F_KEY_COMPARE:
    return "operator porównania klucza";
  case F_COMPARATOR:
    return "wywołanie komparatora";
  case F_VALUE_COPY:
    return "konstruktor kopiujący wartości";
  case F_ALLOC:
    return "alokacja pamięci (std::bad_alloc)";
  default:
    return "?";
  }
}

// Wyjątek wstrzykiwany przez typy testowe. Celowo nie dziedziczy po
// std::exception. Numer seryjny pozwala sprawdzić, że wydostał się dokładnie
// ten wyjątek, który został zgłoszony.
struct InjectedFault {
  unsigned kind;
  long serial;
};

struct Injector {
  unsigned armed = 0;     // maska rodzajów punktów awarii, które są aktywne
  long countdown = 0;     // awaria nastąpi, gdy licznik spadnie do zera
  long hits = 0;          // ile punktów awarii minięto od uzbrojenia
  unsigned last_kind = 0; // rodzaj ostatniej wstrzykniętej awarii
  long serial = 0;        // numer ostatniej wstrzykniętej awarii
};
inline Injector injector;

// Uzbraja wstrzykiwanie: awaria nastąpi w `nth` (od 1) punkcie z maski `mask`.
inline void arm(unsigned mask, long nth) noexcept {
  injector.armed = mask;
  injector.countdown = nth;
  injector.hits = 0;
  injector.last_kind = 0;
}

inline void disarm() noexcept { injector.armed = 0; }

// Zwraca true, jeśli w tym punkcie należy zgłosić awarię (co najwyżej jedna
// awaria na jedno uzbrojenie).
inline bool should_fail(unsigned kind) noexcept {
  if ((injector.armed & kind) == 0)
    return false;
  ++injector.hits;
  if (--injector.countdown > 0)
    return false;
  injector.armed = 0;
  injector.last_kind = kind;
  ++injector.serial;
  return true;
}

inline void maybe_throw(unsigned kind) {
  if (should_fail(kind))
    throw InjectedFault{kind, injector.serial};
}

// ----------------------------------------------------------------------------
//  Liczniki.
// ----------------------------------------------------------------------------
struct Counters {
  long live = 0;         // obiekty istniejące w tej chwili
  long created = 0;      // wszystkie konstrukcje
  long copies = 0;       // konstruktor kopiujący
  long moves = 0;        // konstruktor przenoszący
  long default_ctor = 0; // konstruktor domyślny
  long assignments = 0;  // przypisania (kopiujące i przenoszące)
  long destroyed = 0;    // destrukcje
};

inline Counters key_counters;
inline Counters value_counters;
inline long comparisons = 0;     // wszystkie porównania kluczy
inline long comparator_calls = 0; // w tym wywołania komparatorów KeyLess/Greater

struct AllocCounters {
  long live = 0;  // bloki zaalokowane i niezwolnione
  long total = 0; // wszystkie alokacje
};
inline AllocCounters alloc_counters;

// Zeruje liczniki operacji (bez liczników obiektów żyjących).
inline void reset_op_counters() noexcept {
  for (Counters *c : {&key_counters, &value_counters}) {
    long const live = c->live;
    *c = Counters{};
    c->live = live;
  }
  comparisons = 0;
  comparator_calls = 0;
}

inline constexpr unsigned kAlive = 0x600DF00Du;
inline constexpr unsigned kDead = 0xDEADBEEFu;

inline void bad_object(char const *type, char const *what) noexcept {
  tl::report(false, nullptr, 0, "niepoprawne użycie obiektu %s: %s", type, what);
}

// ----------------------------------------------------------------------------
//  Key – typ klucza.
// ----------------------------------------------------------------------------
class Key {
public:
  Key() {
    maybe_throw(F_KEY_DEFAULT);
    born(0);
    ++key_counters.default_ctor;
  }

  // Tylko dla testów (nie jest punktem awarii).
  explicit Key(int value) noexcept { born(value); }

  Key(Key const &other) {
    other.verify("kopiowanie ze zniszczonego obiektu");
    other.verify_not_moved("kopiowanie");
    maybe_throw(F_KEY_COPY);
    born(other.value_);
    ++key_counters.copies;
  }

  Key(Key &&other) {
    other.verify("przenoszenie ze zniszczonego obiektu");
    maybe_throw(F_KEY_MOVE);
    born(other.value_);
    other.moved_from_ = true;
    ++key_counters.moves;
  }

  Key &operator=(Key const &other) {
    verify("przypisanie do zniszczonego obiektu");
    other.verify("przypisanie ze zniszczonego obiektu");
    other.verify_not_moved("przypisanie");
    maybe_throw(F_KEY_ASSIGN);
    value_ = other.value_;
    moved_from_ = false;
    ++key_counters.assignments;
    return *this;
  }

  Key &operator=(Key &&other) {
    verify("przypisanie do zniszczonego obiektu");
    other.verify("przypisanie ze zniszczonego obiektu");
    maybe_throw(F_KEY_ASSIGN);
    int const value = other.value_;
    other.moved_from_ = true;
    value_ = value;
    moved_from_ = false;
    ++key_counters.assignments;
    return *this;
  }

  ~Key() {
    if (canary_ != kAlive) {
      bad_object("Key", "niszczenie obiektu, który nie istnieje (podwójne "
                        "zniszczenie albo zniszczenie niezainicjowanej pamięci)");
      return;
    }
    canary_ = kDead;
    --key_counters.live;
    ++key_counters.destroyed;
  }

  int get() const {
    verify("odczyt zniszczonego obiektu");
    return value_;
  }

  // Wartość do porównań: sprawdza też, czy obiekt nie jest „moved-from”.
  int comparable_value() const {
    verify("porównanie zniszczonego obiektu");
    verify_not_moved("porównanie");
    return value_;
  }

  friend bool operator==(Key const &a, Key const &b) {
    int const x = a.comparable_value();
    int const y = b.comparable_value();
    ++comparisons;
    maybe_throw(F_KEY_COMPARE);
    return x == y;
  }

  friend std::strong_ordering operator<=>(Key const &a, Key const &b) {
    int const x = a.comparable_value();
    int const y = b.comparable_value();
    ++comparisons;
    maybe_throw(F_KEY_COMPARE);
    return x <=> y;
  }

  friend void tl_describe(char *buf, std::size_t n, Key const &key) {
    std::snprintf(buf, n, "Key(%d)", key.value_);
  }

private:
  void born(int value) noexcept {
    value_ = value;
    canary_ = kAlive;
    moved_from_ = false;
    ++key_counters.live;
    ++key_counters.created;
  }

  void verify(char const *what) const noexcept {
    if (canary_ != kAlive)
      bad_object("Key", what);
  }

  void verify_not_moved(char const *what) const noexcept {
    if (moved_from_) {
      char message[160];
      std::snprintf(message, sizeof message,
                    "%s obiektu, z którego przeniesiono wartość (moved-from)",
                    what);
      bad_object("Key", message);
    }
  }

  int value_;
  unsigned canary_;
  bool moved_from_;
};

// ----------------------------------------------------------------------------
//  Value – typ wartości: tylko publiczny konstruktor kopiujący i destruktor.
// ----------------------------------------------------------------------------
class Value {
public:
  explicit Value(int value) noexcept { born(value); } // tylko dla testów

  Value(Value const &other) {
    other.verify("kopiowanie ze zniszczonego obiektu");
    maybe_throw(F_VALUE_COPY);
    born(other.value_);
    ++value_counters.copies;
  }

  Value &operator=(Value const &) = delete;

  ~Value() {
    if (canary_ != kAlive) {
      bad_object("Value", "niszczenie obiektu, który nie istnieje (podwójne "
                          "zniszczenie albo zniszczenie niezainicjowanej pamięci)");
      return;
    }
    canary_ = kDead;
    --value_counters.live;
    ++value_counters.destroyed;
  }

  int get() const {
    verify("odczyt zniszczonego obiektu");
    return value_;
  }

  void set(int value) {
    verify("zapis do zniszczonego obiektu");
    value_ = value;
  }

  friend void tl_describe(char *buf, std::size_t n, Value const &value) {
    std::snprintf(buf, n, "Value(%d)", value.value_);
  }

private:
  void born(int value) noexcept {
    value_ = value;
    canary_ = kAlive;
    ++value_counters.live;
    ++value_counters.created;
  }

  void verify(char const *what) const noexcept {
    if (canary_ != kAlive)
      bad_object("Value", what);
  }

  int value_;
  unsigned canary_;
};

// ----------------------------------------------------------------------------
//  Komparatory (parametr C).
// ----------------------------------------------------------------------------
struct KeyLess {
  bool operator()(Key const &a, Key const &b) const {
    int const x = a.comparable_value();
    int const y = b.comparable_value();
    ++comparisons;
    ++comparator_calls;
    maybe_throw(F_COMPARATOR);
    return x < y;
  }
};

struct KeyGreater {
  bool operator()(Key const &a, Key const &b) const {
    int const x = a.comparable_value();
    int const y = b.comparable_value();
    ++comparisons;
    ++comparator_calls;
    maybe_throw(F_COMPARATOR);
    return x > y;
  }
};

// ----------------------------------------------------------------------------
//  Kontrola wycieków po każdym teście.
// ----------------------------------------------------------------------------
inline void check_objects_after_test() {
  disarm();
  if (key_counters.live != 0)
    tl::report(false, nullptr, 0,
               "wyciek: po zakończeniu testu nadal istnieje %ld obiektów Key "
               "(np. brak zwolnienia danych, cykl shared_ptr)",
               key_counters.live);
  if (value_counters.live != 0)
    tl::report(false, nullptr, 0,
               "wyciek: po zakończeniu testu nadal istnieje %ld obiektów Value "
               "(np. brak zwolnienia danych, cykl shared_ptr)",
               value_counters.live);
  key_counters = Counters{};
  value_counters = Counters{};
  comparisons = 0;
  comparator_calls = 0;
}

inline bool const objects_hook_installed =
    tl::add_after_each(&check_objects_after_test);

} // namespace tst

// ----------------------------------------------------------------------------
//  Zastąpione globalne operatory new / delete (liczniki + wstrzykiwanie).
//  Wersje nothrow nie wstrzykują awarii (zwracałyby nullptr, a nie wyjątek).
//  noinline + wyciszenie -Wmismatched-new-delete: po wkompilowaniu (inlining)
//  GCC widzi free() wywołane na wyniku operator new i zgłasza fałszywy alarm.
// ----------------------------------------------------------------------------
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmismatched-new-delete"
#endif

[[gnu::noinline]] void *operator new(std::size_t size) {
  if (tst::should_fail(tst::F_ALLOC))
    throw std::bad_alloc();
  void *block = std::malloc(size != 0 ? size : 1);
  if (block == nullptr)
    throw std::bad_alloc();
  ++tst::alloc_counters.live;
  ++tst::alloc_counters.total;
  return block;
}

[[gnu::noinline]] void *operator new[](std::size_t size) {
  return ::operator new(size);
}

[[gnu::noinline]] void *operator new(std::size_t size,
                                     std::nothrow_t const &) noexcept {
  void *block = std::malloc(size != 0 ? size : 1);
  if (block != nullptr) {
    ++tst::alloc_counters.live;
    ++tst::alloc_counters.total;
  }
  return block;
}

[[gnu::noinline]] void *operator new[](std::size_t size,
                                       std::nothrow_t const &tag) noexcept {
  return ::operator new(size, tag);
}

[[gnu::noinline]] void operator delete(void *block) noexcept {
  if (block == nullptr)
    return;
  --tst::alloc_counters.live;
  std::free(block);
}

[[gnu::noinline]] void operator delete[](void *block) noexcept {
  ::operator delete(block);
}
[[gnu::noinline]] void operator delete(void *block, std::size_t) noexcept {
  ::operator delete(block);
}
[[gnu::noinline]] void operator delete[](void *block, std::size_t) noexcept {
  ::operator delete(block);
}
[[gnu::noinline]] void operator delete(void *block,
                                       std::nothrow_t const &) noexcept {
  ::operator delete(block);
}
[[gnu::noinline]] void operator delete[](void *block,
                                         std::nothrow_t const &) noexcept {
  ::operator delete(block);
}

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic pop
#endif

#endif // STACK_TESTS_INSTRUMENTED_H
