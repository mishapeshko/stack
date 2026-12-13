// =============================================================================
//  Grupa 7: PAMIĘĆ.
//
//  Wymagania (z treści):
//   * „Obiekt klasy stack powinien przechowywać tylko po jednej kopii
//     wstawionych kluczy i wartości. Nie należy przechowywać kopii równych
//     kluczy.”
//   * Zarządzanie pamięcią sprawdzane valgrindem z opcjami
//     --leak-check=full --show-leak-kinds=all --errors-for-leak-kinds=all,
//     czyli błędem jest także pamięć „still reachable” w chwili zakończenia.
//
//  Liczniki obiektów Key/Value pokazują, ile kopii kluczy i wartości istnieje,
//  a zastąpiony globalny operator new – ile bloków pamięci jest zajętych.
// =============================================================================
#include "stack.h"

#include "common/helpers.h"

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace {

using tst::Key;
using tst::KeyLess;
using tst::Model;
using tst::Value;
using tst::alloc_counters;
using tst::key_counters;
using tst::value_counters;

using KStack = cxx::stack<Key, Value, KeyLess>;

// Liczba bloków pamięci zajętych od chwili utworzenia sondy.
class AllocProbe {
public:
  AllocProbe() : live0_(alloc_counters.live) {}
  long delta() const { return alloc_counters.live - live0_; }

private:
  long live0_;
};

std::size_t distinct_keys(Model const &m) { return m.keys().size(); }

// Sprawdza, że istnieje dokładnie tyle kluczy i wartości, ile wynika z
// zawartości stosów (stosy o rozłącznych danych).
#define CHECK_LIVE(expected_keys, expected_values, what)                       \
  do {                                                                         \
    CHECK_MSG(key_counters.live == static_cast<long>(expected_keys),           \
              "%s: istnieje %ld obiektów klucza, oczekiwano %ld", what,        \
              key_counters.live, static_cast<long>(expected_keys));            \
    CHECK_MSG(value_counters.live == static_cast<long>(expected_values),       \
              "%s: istnieje %ld obiektów wartości, oczekiwano %ld", what,      \
              value_counters.live, static_cast<long>(expected_values));        \
  } while (false)

std::string long_text(int i) {
  // Dłuższe niż bufor SSO – każdy napis zajmuje osobny blok pamięci.
  return "napis-o-dlugosci-wiekszej-niz-bufor-sso-" + std::to_string(i);
}

} // namespace

// -----------------------------------------------------------------------------
//  Jedna kopia kluczy i wartości
// -----------------------------------------------------------------------------
TEST_CASE("Każdy klucz przechowywany w jednej kopii, każda wartość też") {
  KStack s;
  Model m;
  for (int i = 0; i < 1000; ++i) {
    s.push(Key(i % 10), Value(i));
    m.push(i % 10, i);
  }
  CHECK_LIVE(10, 1000, "1000 elementów, 10 różnych kluczy");
  s.pop();
  m.pop();
  s.pop(Key(3));
  m.pop(3);
  CHECK_LIVE(10, 998, "po pop() i pop(k)");
  for (int i = 0; i < 100; ++i)
    s.push(Key(i % 10), Value(i));
  CHECK_LIVE(10, 1098, "po kolejnych push istniejących kluczy");
  // Tymczasowe kopie klucza (np. przy std::map::emplace) nie są błędem – ważne,
  // by nie były przechowywane; sprawdza to CHECK_LIVE powyżej.
}

TEST_CASE("Usunięcie ostatniego wystąpienia klucza niszczy przechowywany klucz") {
  KStack s;
  s.push(Key(1), Value(10));
  s.push(Key(2), Value(20));
  s.push(Key(1), Value(11));
  CHECK_LIVE(2, 3, "trzy elementy, dwa klucze");
  s.pop(); // zdejmuje (1,11) – klucz 1 nadal jest na stosie
  CHECK_LIVE(2, 2, "po zdjęciu jednego z dwóch wystąpień klucza 1");
  s.pop(Key(1)); // ostatnie wystąpienie klucza 1
  CHECK_LIVE(1, 1, "po usunięciu ostatniego wystąpienia klucza 1");
  s.pop();
  CHECK_LIVE(0, 0, "po zdjęciu wszystkich elementów");
  s.push(Key(5), Value(5));
  s.push(Key(6), Value(6));
  s.clear();
  CHECK_LIVE(0, 0, "po clear()");
}

TEST_CASE("Losowe operacje: liczba kluczy i wartości zgodna z zawartością stosu") {
  KStack s;
  Model m;
  tst::Rng rng(2024);
  for (int step = 0; step < 4000; ++step) {
    int const op = rng.below(10);
    int const key = rng.below(16);
    if (op < 5) {
      s.push(Key(key), Value(step));
      m.push(key, step);
    } else if (op < 7) {
      if (!m.empty()) {
        s.pop();
        m.pop();
      }
    } else if (op < 9) {
      if (m.count(key) > 0) {
        s.pop(Key(key));
        m.pop(key);
      }
    } else if (rng.chance(10)) {
      s.clear();
      m.clear();
    }
    if (key_counters.live != static_cast<long>(distinct_keys(m)) ||
        value_counters.live != static_cast<long>(m.size())) {
      FAIL("po %d operacjach istnieje %ld kluczy i %ld wartości, a na stosie "
           "jest %zu różnych kluczy i %zu elementów",
           step + 1, key_counters.live, value_counters.live, distinct_keys(m),
           m.size());
      return;
    }
  }
  CHECK_MATCHES(s, m, 0, 15);
}

TEST_CASE("Kopie współdzielące nie mnożą kluczy ani wartości") {
  KStack s;
  for (int i = 0; i < 500; ++i)
    s.push(Key(i % 25), Value(i));
  {
    std::vector<KStack> copies(200, s);
    CHECK_LIVE(25, 500, "200 kopii współdzielących dane");
    copies[7].push(Key(99), Value(99)); // jedna kopia się odłącza
    CHECK_LIVE(25 + 26, 500 + 501, "po odłączeniu jednej kopii");
    copies[7] = copies[8]; // znów współdzieli
    CHECK_LIVE(25, 500, "po ponownym przypisaniu kopii współdzielącej");
  }
  CHECK_LIVE(25, 500, "po zniszczeniu wszystkich kopii");
}

// -----------------------------------------------------------------------------
//  Zwalnianie danych
// -----------------------------------------------------------------------------
TEST_CASE("clear() zwalnia klucze i wartości; na współdzielonym stosie nie "
          "rusza danych drugiej kopii") {
  KStack s;
  for (int i = 0; i < 100; ++i)
    s.push(Key(i % 7), Value(i));
  KStack t(s);
  t.clear();
  CHECK_EQ(t.size(), 0u);
  CHECK_EQ(s.size(), 100u);
  CHECK_LIVE(7, 100, "po clear() kopii współdzielącej dane");
  s.clear();
  CHECK_LIVE(0, 0, "po clear() obu stosów");
}

TEST_CASE("Dane współdzielone są zwalniane, gdy przestaje ich używać ostatni stos") {
  {
    KStack s;
    for (int i = 0; i < 50; ++i)
      s.push(Key(i % 5), Value(i));
    KStack t(s);
    t.pop(); // t odłącza się: własna kopia bez jednego elementu
    CHECK_LIVE(10, 99, "po odłączeniu kopii");
    s = KStack(); // stare dane s nie są już nikomu potrzebne
    CHECK_LIVE(5, 49, "po zastąpieniu oryginału pustym stosem");
    CHECK_EQ(t.size(), 49u);
  }
  CHECK_LIVE(0, 0, "po zniszczeniu stosów");
}

TEST_CASE("Przypisanie od razu zwalnia poprzednią zawartość celu") {
  KStack s;
  KStack t;
  for (int i = 0; i < 30; ++i)
    s.push(Key(i), Value(i));
  for (int i = 0; i < 20; ++i)
    t.push(Key(100 + i), Value(100 + i));
  CHECK_LIVE(50, 50, "dwa niezależne stosy");
  t = s;
  CHECK_LIVE(30, 30, "po t = s (poprzednia zawartość t powinna zniknąć)");
  t = KStack();
  CHECK_LIVE(30, 30, "po t = KStack()");
  t.push(Key(500), Value(500));
  t = std::move(s);
  CHECK_LIVE(30, 30, "po t = std::move(s)");
  CHECK_EQ(s.size(), 0u);
}

STRICT_TEST_CASE("Stos, z którego przeniesiono dane, nie przetrzymuje ich") {
  // Treść: „Przenoszenie pozostawia pusty stos”. Pusty stos nie powinien
  // utrzymywać przy życiu danych, które przejął inny obiekt.
  KStack s;
  for (int i = 0; i < 10; ++i)
    s.push(Key(i), Value(i));
  {
    KStack t(std::move(s));
    CHECK_EQ(t.size(), 10u);
  }
  CHECK_MSG(value_counters.live == 0,
            "po przeniesieniu i zniszczeniu celu istnieje jeszcze %ld wartości "
            "– przeniesiony (pusty) stos nadal je przetrzymuje",
            value_counters.live);
  s.push(Key(1), Value(1));
  {
    KStack u;
    u = std::move(s);
  }
  CHECK_MSG(value_counters.live == 0,
            "po przypisaniu przenoszącym i zniszczeniu celu istnieje jeszcze "
            "%ld wartości",
            value_counters.live);
}

// -----------------------------------------------------------------------------
//  Brak wycieków pamięci (bloki operator new)
// -----------------------------------------------------------------------------
namespace {

// Scenariusz używający wszystkich operacji; po jego zakończeniu cała pamięć
// powinna wrócić do systemu.
void every_operation_scenario() {
  KStack a;
  for (int i = 0; i < 200; ++i)
    a.push(Key(i % 13), Value(i));
  KStack b(a);
  KStack c;
  c = b;
  b.push(Key(50), Value(50));
  c.pop();
  c.pop(Key(3));
  a.front().second.set(1);
  KStack d(a); // pełna kopia (a udostępnił referencję)
  a.front(Key(4)).set(2);
  KStack e;
  e = a;
  KStack f(std::move(e));
  using std::swap;
  swap(f, d);
  KStack &alias = f;
  f = alias;
  f = std::move(alias);
  d.clear();
  d.push(Key(1), Value(1));
  for (auto it = a.cbegin(); it != a.cend(); ++it)
    (void)it->get();
  try {
    c.pop(Key(1000));
  } catch (...) {
  }
  try {
    KStack().pop();
  } catch (...) {
  }
  std::vector<KStack> many(50, b);
  many.emplace_back(a);
  many.front().push(Key(7), Value(7));
}

} // namespace

TEST_CASE("Po zniszczeniu wszystkich stosów cała pamięć jest zwolniona") {
  every_operation_scenario(); // rozgrzewka (ewentualne leniwe inicjalizacje)
  AllocProbe const probe;
  every_operation_scenario();
  CHECK_MSG(probe.delta() == 0,
            "po scenariuszu używającym wszystkich operacji pozostało %ld "
            "niezwolnionych bloków pamięci",
            probe.delta());
}

TEST_CASE("Brak wycieków przy typach alokujących pamięć (std::string, std::vector)") {
  using SStack = cxx::stack<std::string, std::vector<std::string>>;
  auto scenario = [] {
    SStack s;
    for (int i = 0; i < 100; ++i)
      s.push(long_text(i % 9), std::vector<std::string>(3, long_text(i)));
    SStack t(s);
    t.front().second.push_back(long_text(-1));
    SStack u(t);
    u.pop(long_text(4));
    s.pop();
    t.front(long_text(2)).clear();
    SStack v;
    v = u;
    v.clear();
    v.push(long_text(1), {});
  };
  scenario();
  AllocProbe const probe;
  scenario();
  CHECK_MSG(probe.delta() == 0, "pozostało %ld niezwolnionych bloków pamięci",
            probe.delta());
}

TEST_CASE("Brak wycieków przy stosie stosów (V = cxx::stack)") {
  using Inner = cxx::stack<int, Value>;
  using Outer = cxx::stack<int, Inner>;
  auto scenario = [] {
    Inner inner;
    for (int i = 0; i < 10; ++i)
      inner.push(i % 3, Value(i));
    Outer outer;
    for (int i = 0; i < 10; ++i)
      outer.push(i % 4, inner);
    Outer copy(outer);
    outer.front().second.push(100, Value(100)); // modyfikacja wewnętrznego stosu
    copy.front(1).pop();
    Outer third;
    third = copy;
    third.pop(2);
  };
  scenario();
  AllocProbe const probe;
  scenario();
  CHECK_MSG(probe.delta() == 0, "pozostało %ld niezwolnionych bloków pamięci",
            probe.delta());
  CHECK_EQ(value_counters.live, 0);
}

TEST_CASE("Pamięć nie rośnie przy długich cyklach operacji na stosie stałej wielkości") {
  KStack s;
  for (int i = 0; i < 100; ++i)
    s.push(Key(i), Value(i));
  long base = 0;
  constexpr int kCycles = 20000;
  // Cykl 1: push nowego (za każdym razem innego) klucza i pop().
  for (int i = 0; i < kCycles; ++i) {
    if (i == 1000)
      base = alloc_counters.live;
    s.push(Key(1000 + i), Value(i));
    s.pop();
  }
  CHECK_MSG(alloc_counters.live <= base + 4,
            "cykle push/pop z nowymi kluczami: zajętych bloków przybyło %ld "
            "(stos przechowuje usunięte klucze lub elementy?)",
            alloc_counters.live - base);
  CHECK_LIVE(100, 100, "po cyklach push/pop");

  // Cykl 2: push istniejącego klucza i pop(k).
  for (int i = 0; i < kCycles; ++i) {
    if (i == 1000)
      base = alloc_counters.live;
    s.push(Key(i % 100), Value(i));
    s.pop(Key(i % 100));
  }
  CHECK_MSG(alloc_counters.live <= base + 4,
            "cykle push/pop(k): zajętych bloków przybyło %ld",
            alloc_counters.live - base);

  // Cykl 3: kopia, modyfikacja kopii, zniszczenie kopii.
  for (int i = 0; i < 2000; ++i) {
    if (i == 100)
      base = alloc_counters.live;
    KStack copy(s);
    copy.push(Key(i), Value(i));
  }
  CHECK_MSG(alloc_counters.live <= base + 4,
            "cykle kopia + modyfikacja: zajętych bloków przybyło %ld",
            alloc_counters.live - base);

  // Cykl 4: front() nie-const (pełne kopie), pop(k) usuwające klucz.
  for (int i = 0; i < 2000; ++i) {
    if (i == 100)
      base = alloc_counters.live;
    s.front().second.set(i);
    KStack copy(s);
    copy.pop(Key(i % 100));
  }
  CHECK_MSG(alloc_counters.live <= base + 4,
            "cykle front() + pełna kopia: zajętych bloków przybyło %ld",
            alloc_counters.live - base);
  CHECK_LIVE(100, 100, "po wszystkich cyklach");
}

STRICT_TEST_CASE("Po zdjęciu wszystkich elementów stos nie trzyma pamięci "
                 "proporcjonalnej do ich liczby") {
  AllocProbe const probe;
  KStack s;
  for (int i = 0; i < 10000; ++i)
    s.push(Key(i % 1000), Value(i));
  long const full = probe.delta();
  while (s.size() > 0)
    s.pop();
  CHECK_MSG(probe.delta() <= 16,
            "po zdjęciu wszystkich 10000 elementów stos nadal zajmuje %ld "
            "bloków pamięci (przy pełnym stosie: %ld)",
            probe.delta(), full);
  for (int i = 0; i < 10000; ++i)
    s.push(Key(i % 1000), Value(i));
  for (int i = 0; i < 10000; ++i)
    s.pop(Key(i % 1000));
  CHECK_MSG(probe.delta() <= 16,
            "po usunięciu wszystkich elementów przez pop(k) stos zajmuje %ld "
            "bloków pamięci",
            probe.delta());
}

TEST_CASE("Wartości bez konstruktora przenoszącego: push kopiuje wartość, "
          "kopie nie są zatrzymywane") {
  KStack s;
  Value const v(7);
  s.push(Key(1), v);
  s.push(Key(1), v);
  CHECK_EQ(value_counters.live, 3); // v + dwie kopie na stosie
  s.pop();
  CHECK_EQ(value_counters.live, 2);
  CHECK_EQ(s.front().second.get(), 7);
  CHECK_MSG(&s.front().second != &v,
            "stos przechowuje referencję do obiektu przekazanego do push "
            "zamiast kopii");
}
