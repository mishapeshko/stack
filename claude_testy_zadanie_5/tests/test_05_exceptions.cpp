// =============================================================================
//  Grupa 5: ODPORNOŚĆ NA WYJĄTKI.
//
//  Wymagania (cytaty z treści):
//   * „Wszystkie operacje muszą zapewniać co najmniej silną gwarancję
//     odporności na wyjątki”.
//   * „Klasa stack powinna być przezroczysta na wyjątki, czyli powinna
//     przepuszczać wszelkie wyjątki zgłaszane przez wywoływane przez nią
//     funkcje i przez operacje na jej składowych, a obserwowalny stan obiektu
//     nie powinien się zmienić. W szczególności operacje modyfikujące
//     zakończone niepowodzeniem nie mogą unieważniać iteratorów.”
//
//  Metoda: dla każdej operacji i każdego stanu początkowego wykonujemy ją
//  wielokrotnie, za n-tym razem wstrzykując wyjątek w n-tym „punkcie awarii”
//  (konstruktor kopiujący/przenoszący/domyślny i przypisanie klucza, porównanie
//  kluczy, wywołanie komparatora, kopiowanie wartości, alokacja pamięci), aż
//  operacja się powiedzie. Po każdym nieudanym wykonaniu sprawdzamy, że:
//   1. wydostał się dokładnie wstrzyknięty wyjątek (InjectedFault – celowo nie
//      dziedziczy po std::exception – albo std::bad_alloc);
//   2. obserwowalny stan stosu (i stosu, z którym współdzieli dane) się nie
//      zmienił: zawartość od wierzchołka do dna, klucze z iteratora, count;
//   3. stos korzysta z tych samych obiektów co przed operacją (adresy) – inaczej
//      iteratory zostałyby unieważnione; stare iteratory nadal przechodzą do
//      cend();
//   4. nic nie wyciekło: liczba żyjących obiektów Key/Value i bloków pamięci
//      wraca do stanu sprzed operacji po zniszczeniu stosów.
// =============================================================================
#include "stack.h"

#include "common/helpers.h"

#include <climits>
#include <cstddef>
#include <cstdio>
#include <exception>
#include <new>
#include <stdexcept>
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
using It = KStack::const_iterator;

constexpr int kMinKey = -1;
constexpr int kMaxKey = 12;
constexpr long kMaxFaults = 20000;

// Stan, na którym wykonywana jest operacja.
struct Fixture {
  KStack a;              // stos, na którym wykonujemy operację
  KStack b;              // stos, który może współdzielić dane z `a`
  KStack result;         // stos wytworzony przez operację (np. kopia)
  Model ma;              // oczekiwana zawartość `a`
  Model mb;              // oczekiwana zawartość `b`
  Value *ref = nullptr;  // referencja udostępniona wcześniej przez a.front()
  bool threw_invalid_argument = false;
  long observed = 0;     // wynik operacji zwracającej wartość
};

// Obserwowalny stan stosu.
struct Observed {
  std::vector<std::pair<int, int>> elements; // od wierzchołka
  std::vector<int> keys;
  std::vector<std::size_t> counts; // count(k) dla k z [kMinKey, kMaxKey]
  tst::Identity identity;
};

Observed observe(KStack const &s) {
  Observed o;
  o.elements = tst::dump(s);
  o.keys = tst::keys_of(s);
  for (int k = kMinKey; k <= kMaxKey; ++k)
    o.counts.push_back(s.count(Key(k)));
  o.identity = tst::identity_of(s);
  return o;
}

// Iterator zapamiętany przed operacją.
struct SavedIterator {
  It it;
  std::size_t index; // pozycja klucza w kolejności iteracji
};

std::vector<SavedIterator> save_iterators(KStack const &s) {
  std::vector<SavedIterator> saved;
  std::size_t index = 0;
  for (It it = s.cbegin(); it != s.cend() && index < s.size(); ++it)
    saved.push_back({it, index++});
  return saved;
}

enum class Kind {
  Modifying,   // push, pop, pop(k), clear, przypisanie – zmiana adresów to błąd
  NonModifying // front nie-const itp. – zmiana adresów to błąd „ścisły”
};

enum class Outcome { Success, Injected, Unexpected };

char const *last_fault() { return tst::fault_name(tst::injector.last_kind); }

// Wykonuje operację z awarią w n-tym punkcie. Sprawdza, że wydostał się
// dokładnie wstrzyknięty wyjątek.
template <typename Op>
Outcome run_with_fault(char const *file, int line, char const *name, Op &op,
                       Fixture &f, long n) {
  long const serial_before = tst::injector.serial;
  Outcome outcome = Outcome::Success;
  tst::arm(tst::F_ALL, n);
  try {
    op(f);
  } catch (tst::InjectedFault const &e) {
    outcome = Outcome::Injected;
    if (tst::injector.serial == serial_before ||
        e.serial != tst::injector.serial || e.kind != tst::injector.last_kind) {
      tl::report(false, file, line,
                 "%s: wydostał się inny wyjątek niż wstrzyknięty", name);
      outcome = Outcome::Unexpected;
    }
  } catch (std::bad_alloc const &) {
    outcome = Outcome::Injected;
    if (tst::injector.serial == serial_before ||
        tst::injector.last_kind != tst::F_ALLOC) {
      tl::report(false, file, line,
                 "%s: nieoczekiwany std::bad_alloc (wstrzyknięto: %s)", name,
                 tst::injector.serial == serial_before ? "nic" : last_fault());
      outcome = Outcome::Unexpected;
    }
  } catch (std::exception const &e) {
    tl::report(false, file, line,
               "%s: zamiast wstrzykniętego wyjątku (%s) wydostał się %s: %s – "
               "stos musi przepuszczać wyjątki bez zmian",
               name, tst::injector.serial == serial_before ? "brak" : last_fault(),
               "std::exception", e.what());
    outcome = Outcome::Unexpected;
  } catch (...) {
    tl::report(false, file, line,
               "%s: wydostał się nieoczekiwany wyjątek nieznanego typu", name);
    outcome = Outcome::Unexpected;
  }
  tst::disarm();
  if (outcome == Outcome::Success && tst::injector.serial != serial_before) {
    tl::report(false, file, line,
               "%s: wyjątek wstrzyknięty w punkcie „%s” nie wydostał się z "
               "operacji – stos go połknął (a ma przepuszczać wszelkie wyjątki)",
               name, last_fault());
    outcome = Outcome::Unexpected;
  }
  return outcome;
}

void compare_observed(char const *file, int line, char const *name,
                      char const *which, Observed const &before,
                      Observed const &after, Kind kind,
                      std::vector<SavedIterator> const *saved,
                      KStack const *stack, long n) {
  char where[256];
  std::snprintf(where, sizeof where, "%s: po wyjątku w %ld. punkcie awarii (%s)",
                name, n, last_fault());
  char x[1024];
  char y[1024];
  if (after.elements != before.elements) {
    tst::describe_seq(x, sizeof x, before.elements);
    tst::describe_seq(y, sizeof y, after.elements);
    tl::report(false, file, line,
               "%s zmieniła się zawartość %s: było %s, jest %s", where, which, x,
               y);
  }
  if (after.keys != before.keys) {
    tst::describe_seq(x, sizeof x, before.keys);
    tst::describe_seq(y, sizeof y, after.keys);
    tl::report(false, file, line, "%s zmieniły się klucze %s: było %s, jest %s",
               where, which, x, y);
  }
  if (after.counts != before.counts)
    tl::report(false, file, line, "%s zmieniły się wyniki count() dla %s",
               where, which);
  if (!(after.identity == before.identity)) {
    tl::report(kind != Kind::Modifying, file, line,
               "%s %s korzysta z innych obiektów niż przed operacją (dane "
               "zostały skopiowane i nie przywrócono oryginału) – iteratory "
               "zostały unieważnione",
               where, which);
    return; // stare iteratory mogą być nieważne – nie używamy ich
  }
  if (saved == nullptr || stack == nullptr)
    return;
  for (SavedIterator const &s : *saved) {
    std::size_t i = s.index;
    bool ok = true;
    for (It it = s.it; it != stack->cend(); ++it, ++i)
      if (i >= after.keys.size() || it->get() != after.keys[i]) {
        ok = false;
        break;
      }
    if (!ok || i != after.keys.size()) {
      tl::report(false, file, line,
                 "%s iterator uzyskany przed operacją przestał być ważny", where);
      return;
    }
  }
}

// Sterownik testu silnej gwarancji. `setup` przygotowuje stan, `op` wykonuje
// operację, `on_success` sprawdza wynik operacji zakończonej powodzeniem.
// Zwraca liczbę wykonań zakończonych wstrzykniętym wyjątkiem.
template <typename Setup, typename Op, typename OnSuccess>
long strong_guarantee(char const *file, int line, char const *name, Setup setup,
                      Op op, OnSuccess on_success, Kind kind) {
  {
    // Rozgrzewka bez awarii – np. leniwe inicjalizacje statyczne w stosie.
    Fixture warmup;
    setup(warmup);
    try {
      op(warmup);
    } catch (...) {
    }
  }
  int const failures_at_start = tl::g_state.failures;
  for (long n = 1; n <= kMaxFaults; ++n) {
    long const keys0 = key_counters.live;
    long const values0 = value_counters.live;
    long const allocs0 = alloc_counters.live;
    Outcome outcome = Outcome::Unexpected;
    {
      Fixture f;
      setup(f);
      Observed const before_a = observe(f.a);
      Observed const before_b = observe(f.b);
      std::vector<SavedIterator> const saved = save_iterators(f.a);
      outcome = run_with_fault(file, line, name, op, f, n);
      if (outcome == Outcome::Success) {
        on_success(f);
      } else if (outcome == Outcome::Injected) {
        compare_observed(file, line, name, "stosu", before_a, observe(f.a), kind,
                         &saved, &f.a, n);
        compare_observed(file, line, name, "drugiego stosu (współdzielącego)",
                         before_b, observe(f.b), Kind::Modifying, nullptr,
                         nullptr, n);
      }
    }
    if (key_counters.live != keys0 || value_counters.live != values0) {
      tl::report(false, file, line,
                 "%s: wyciek obiektów po wyjątku w %ld. punkcie awarii (%s): "
                 "kluczy %+ld, wartości %+ld",
                 name, n, last_fault(), key_counters.live - keys0,
                 value_counters.live - values0);
      return n;
    }
    if (alloc_counters.live != allocs0) {
      tl::report(false, file, line,
                 "%s: wyciek pamięci po wyjątku w %ld. punkcie awarii (%s): "
                 "%+ld niezwolnionych bloków",
                 name, n, last_fault(), alloc_counters.live - allocs0);
      return n;
    }
    if (outcome != Outcome::Injected)
      return n - 1;
    if (tl::g_state.failures - failures_at_start >= 5)
      return n; // dość – nie zalewamy wyjścia komunikatami
  }
  tl::report(false, file, line,
             "%s: operacja nie powiodła się mimo %ld prób (pętla?)", name,
             kMaxFaults);
  return kMaxFaults;
}

#define STRONG_GUARANTEE(name, setup, op, on_success, kind)                    \
  strong_guarantee(__FILE__, __LINE__, name, setup, op, on_success, kind)

// Liczy punkty awarii (kopie, porównania, alokacje), przez które przechodzi
// operacja – bez zgłaszania wyjątków.
template <typename Op> long count_fault_points(Op op) {
  tst::arm(tst::F_ALL, LONG_MAX);
  op();
  long const hits = tst::injector.hits;
  tst::disarm();
  return hits;
}

// ----------------------------------------------------------------------------
//  Stany początkowe.
// ----------------------------------------------------------------------------
std::vector<std::pair<int, int>> const kContent = {
    {1, 10}, {2, 20}, {1, 11}, {3, 30}, {2, 21}, {1, 12}, {4, 40}};

void setup_unique(Fixture &f) { tst::fill(f.a, f.ma, kContent); }

void setup_shared(Fixture &f) {
  tst::fill(f.a, f.ma, kContent);
  f.b = f.a;
  f.mb = f.ma;
}

void setup_with_reference(Fixture &f) {
  setup_unique(f);
  f.ref = &f.a.front().second; // a udostępnia referencję – kopie będą pełne
}

void setup_empty(Fixture &) {}

void setup_moved_from(Fixture &f) {
  Model ignored;
  tst::fill(f.a, ignored, kContent);
  KStack other(std::move(f.a));
}

void setup_large_shared(Fixture &f) {
  std::vector<std::pair<int, int>> content;
  for (int i = 0; i < 24; ++i)
    content.emplace_back(i % 9, i);
  tst::fill(f.a, f.ma, content);
  f.b = f.a;
  f.mb = f.ma;
}

#define CHECK_FIXTURE(f)                                                       \
  do {                                                                         \
    CHECK_MATCHES((f).a, (f).ma, kMinKey, kMaxKey);                            \
    CHECK_MATCHES((f).b, (f).mb, kMinKey, kMaxKey);                            \
  } while (false)

} // namespace

// -----------------------------------------------------------------------------
//  push
// -----------------------------------------------------------------------------
TEST_CASE("push nowego klucza: silna gwarancja przy każdym możliwym wyjątku") {
  auto op = [](Fixture &f) { f.a.push(Key(5), Value(50)); };
  auto ok = [](Fixture &f) {
    f.ma.push(5, 50);
    CHECK_FIXTURE(f);
  };
  long const injected = STRONG_GUARANTEE("push(5) na niewspółdzielonym stosie",
                                         setup_unique, op, ok, Kind::Modifying);
  // Samokontrola testu: push musi skopiować co najmniej klucz i wartość, więc
  // wstrzyknięcie wyjątku musiało się udać co najmniej dwa razy.
  CHECK_MSG(injected >= 2,
            "samokontrola: push przeszedł tylko przez %ld punktów awarii – czy "
            "w ogóle kopiuje klucz i wartość?",
            injected);
  STRONG_GUARANTEE("push(5) na współdzielonym stosie", setup_shared, op, ok,
                   Kind::Modifying);
  STRONG_GUARANTEE("push(5) na pustym stosie", setup_empty, op, ok,
                   Kind::Modifying);
  STRONG_GUARANTEE("push(5) na stosie po przeniesieniu", setup_moved_from, op, ok,
                   Kind::Modifying);
  STRONG_GUARANTEE("push(5) na stosie z udostępnioną referencją",
                   setup_with_reference, op, ok, Kind::Modifying);
  STRONG_GUARANTEE("push(5) na większym współdzielonym stosie",
                   setup_large_shared, op, ok, Kind::Modifying);
}

TEST_CASE("push istniejącego klucza: silna gwarancja przy każdym możliwym wyjątku") {
  auto op = [](Fixture &f) { f.a.push(Key(2), Value(22)); };
  auto ok = [](Fixture &f) {
    f.ma.push(2, 22);
    CHECK_FIXTURE(f);
  };
  STRONG_GUARANTEE("push(2) na niewspółdzielonym stosie", setup_unique, op, ok,
                   Kind::Modifying);
  STRONG_GUARANTEE("push(2) na współdzielonym stosie", setup_shared, op, ok,
                   Kind::Modifying);
  STRONG_GUARANTEE("push(2) na stosie z udostępnioną referencją",
                   setup_with_reference, op, ok, Kind::Modifying);
}

// -----------------------------------------------------------------------------
//  pop, pop(k)
// -----------------------------------------------------------------------------
TEST_CASE("pop(): silna gwarancja przy każdym możliwym wyjątku") {
  auto op = [](Fixture &f) { f.a.pop(); };
  auto ok = [](Fixture &f) {
    f.ma.pop();
    CHECK_FIXTURE(f);
  };
  STRONG_GUARANTEE("pop() na niewspółdzielonym stosie", setup_unique, op, ok,
                   Kind::Modifying);
  STRONG_GUARANTEE("pop() na współdzielonym stosie", setup_shared, op, ok,
                   Kind::Modifying);
  STRONG_GUARANTEE("pop() na większym współdzielonym stosie", setup_large_shared,
                   op, ok, Kind::Modifying);
}

TEST_CASE("pop(k): silna gwarancja przy każdym możliwym wyjątku") {
  for (int key : {1, 3, 4}) { // wiele wystąpień / jedno wystąpienie / wierzchołek
    auto op = [key](Fixture &f) { f.a.pop(Key(key)); };
    auto ok = [key](Fixture &f) {
      f.ma.pop(key);
      CHECK_FIXTURE(f);
    };
    STRONG_GUARANTEE("pop(k) na niewspółdzielonym stosie", setup_unique, op, ok,
                     Kind::Modifying);
    STRONG_GUARANTEE("pop(k) na współdzielonym stosie", setup_shared, op, ok,
                     Kind::Modifying);
    STRONG_GUARANTEE("pop(k) na stosie z udostępnioną referencją",
                     setup_with_reference, op, ok, Kind::Modifying);
  }
}

TEST_CASE("pop(k) brakującego klucza: invalid_argument albo wstrzyknięty wyjątek, "
          "stan i dane bez zmian") {
  auto op = [](Fixture &f) {
    try {
      f.a.pop(Key(9));
    } catch (std::invalid_argument const &) {
      f.threw_invalid_argument = true;
    }
  };
  auto ok = [](Fixture &f) {
    CHECK_MSG(f.threw_invalid_argument,
              "pop(k) brakującego klucza nie zgłosiło invalid_argument");
    CHECK_FIXTURE(f);
  };
  STRONG_GUARANTEE("pop(9) na niewspółdzielonym stosie", setup_unique, op, ok,
                   Kind::Modifying);
  STRONG_GUARANTEE("pop(9) na współdzielonym stosie", setup_shared, op, ok,
                   Kind::Modifying);
  STRONG_GUARANTEE("pop(9) na pustym stosie", setup_empty, op, ok,
                   Kind::Modifying);
}

TEST_CASE("Nieudane pop(k) / pop() nie zmieniają danych współdzielonego stosu "
          "(iteratory pozostają ważne)") {
  Fixture f;
  setup_shared(f);
  tst::Identity const before = tst::identity_of(f.a);
  It const first = f.a.cbegin();
  CHECK_THROWS_AS(f.a.pop(Key(100)), std::invalid_argument);
  CHECK_MSG(tst::identity_of(f.a) == before,
            "nieudane pop(k) zmieniło dane stosu – iteratory unieważnione");
  if (tst::identity_of(f.a) == before)
    CHECK(first == f.a.cbegin());
  KStack empty_a;
  KStack empty_b(empty_a);
  CHECK_THROWS_AS(empty_a.pop(), std::invalid_argument);
  CHECK_THROWS_AS(empty_a.pop(Key(1)), std::invalid_argument);
  CHECK_EQ(empty_b.size(), 0u);
}

// -----------------------------------------------------------------------------
//  front nie-const (może kopiować dane)
// -----------------------------------------------------------------------------
TEST_CASE("front() nie-const: silna gwarancja przy każdym możliwym wyjątku") {
  auto op = [](Fixture &f) {
    auto top = f.a.front();
    f.observed = top.first.get() * 1000 + top.second.get();
    f.ref = &top.second;
  };
  auto ok = [](Fixture &f) {
    CHECK_EQ(f.observed, f.ma.top().first * 1000 + f.ma.top().second);
    CHECK_FIXTURE(f);
    f.ref->set(-1); // modyfikacja nie może dotrzeć do drugiego stosu
    f.ma.set_value_at(f.ma.size() - 1, -1);
    CHECK_FIXTURE(f);
  };
  STRONG_GUARANTEE("front() na niewspółdzielonym stosie", setup_unique, op, ok,
                   Kind::NonModifying);
  STRONG_GUARANTEE("front() na współdzielonym stosie", setup_shared, op, ok,
                   Kind::NonModifying);
  STRONG_GUARANTEE("front() na większym współdzielonym stosie",
                   setup_large_shared, op, ok, Kind::NonModifying);
}

TEST_CASE("front(k) nie-const: silna gwarancja przy każdym możliwym wyjątku") {
  auto op = [](Fixture &f) {
    Value &v = f.a.front(Key(2));
    f.observed = v.get();
    f.ref = &v;
  };
  auto ok = [](Fixture &f) {
    CHECK_EQ(f.observed, f.ma.value_at(f.ma.index_of(2)));
    CHECK_FIXTURE(f);
    f.ref->set(-2);
    f.ma.set_value_at(f.ma.index_of(2), -2);
    CHECK_FIXTURE(f);
  };
  STRONG_GUARANTEE("front(2) na niewspółdzielonym stosie", setup_unique, op, ok,
                   Kind::NonModifying);
  STRONG_GUARANTEE("front(2) na współdzielonym stosie", setup_shared, op, ok,
                   Kind::NonModifying);
  STRONG_GUARANTEE("front(2) na większym współdzielonym stosie",
                   setup_large_shared, op, ok, Kind::NonModifying);
}

TEST_CASE("front(k) brakującego klucza: invalid_argument, stan bez zmian") {
  auto op = [](Fixture &f) {
    try {
      (void)f.a.front(Key(9));
    } catch (std::invalid_argument const &) {
      f.threw_invalid_argument = true;
    }
  };
  auto ok = [](Fixture &f) {
    CHECK_MSG(f.threw_invalid_argument,
              "front(k) brakującego klucza nie zgłosiło invalid_argument");
    CHECK_FIXTURE(f);
  };
  STRONG_GUARANTEE("front(9) na niewspółdzielonym stosie", setup_unique, op, ok,
                   Kind::NonModifying);
  STRONG_GUARANTEE("front(9) na współdzielonym stosie", setup_shared, op, ok,
                   Kind::NonModifying);
}

STRICT_TEST_CASE("front(k) brakującego klucza na współdzielonym stosie nie odłącza danych") {
  Fixture f;
  setup_shared(f);
  tst::Identity const before = tst::identity_of(f.a);
  CHECK_THROWS_AS(f.a.front(Key(100)), std::invalid_argument);
  CHECK_MSG(tst::identity_of(f.a) == before,
            "nieudane front(k) skopiowało dane – iteratory unieważnione, "
            "kopia była zbędna");
}

// -----------------------------------------------------------------------------
//  Kopiowanie stosu, który udostępnił referencję (pełna kopia)
// -----------------------------------------------------------------------------
TEST_CASE("Konstruktor kopiujący (pełna kopia): wyjątek nie zmienia źródła, "
          "nic nie wycieka") {
  auto op = [](Fixture &f) {
    KStack copy(f.a);
    f.result = std::move(copy);
  };
  auto ok = [](Fixture &f) {
    CHECK_MATCHES(f.result, f.ma, kMinKey, kMaxKey);
    CHECK_FIXTURE(f);
    f.ref->set(-100); // referencja nadal dotyczy tylko oryginału
    CHECK_MATCHES(f.result, f.ma, kMinKey, kMaxKey);
  };
  STRONG_GUARANTEE("kopia stosu z udostępnioną referencją", setup_with_reference,
                   op, ok, Kind::Modifying);
}

TEST_CASE("Przypisanie ze stosu z udostępnioną referencją: wyjątek nie zmienia "
          "ani celu, ani źródła") {
  auto setup = [](Fixture &f) {
    setup_with_reference(f);
    tst::fill(f.b, f.mb, {{7, 70}, {8, 80}});
  };
  auto op = [](Fixture &f) { f.b = f.a; };
  auto ok = [](Fixture &f) {
    f.mb = f.ma;
    CHECK_FIXTURE(f);
    f.ref->set(-100);
    CHECK_MATCHES(f.b, f.mb, kMinKey, kMaxKey);
  };
  STRONG_GUARANTEE("b = a (a udostępnił referencję)", setup, op, ok,
                   Kind::Modifying);
}

// -----------------------------------------------------------------------------
//  Operacje const i clear
// -----------------------------------------------------------------------------
TEST_CASE("count(k) i front(k) const przepuszczają wyjątki komparatora, stan bez zmian") {
  auto count_op = [](Fixture &f) {
    f.observed = static_cast<long>(std::as_const(f.a).count(Key(2)));
  };
  auto count_ok = [](Fixture &f) {
    CHECK_EQ(f.observed, static_cast<long>(f.ma.count(2)));
    CHECK_FIXTURE(f);
  };
  STRONG_GUARANTEE("count(2)", setup_shared, count_op, count_ok, Kind::Modifying);

  auto front_op = [](Fixture &f) {
    Key const key(3);
    f.observed = std::as_const(f.a).front(key).get();
  };
  auto front_ok = [](Fixture &f) {
    CHECK_EQ(f.observed, f.ma.value_at(f.ma.index_of(3)));
    CHECK_FIXTURE(f);
  };
  STRONG_GUARANTEE("front(3) const", setup_shared, front_op, front_ok,
                   Kind::Modifying);
}

TEST_CASE("clear(): silna gwarancja (jeśli w ogóle może zgłosić wyjątek)") {
  auto op = [](Fixture &f) { f.a.clear(); };
  auto ok = [](Fixture &f) {
    f.ma.clear();
    CHECK_FIXTURE(f);
  };
  STRONG_GUARANTEE("clear() na niewspółdzielonym stosie", setup_unique, op, ok,
                   Kind::Modifying);
  STRONG_GUARANTEE("clear() na współdzielonym stosie", setup_shared, op, ok,
                   Kind::Modifying);
}

// -----------------------------------------------------------------------------
//  Operacje, które nie powinny niczego kopiować, porównywać ani alokować
// -----------------------------------------------------------------------------
TEST_CASE("Przenoszenie, swap, kopiowanie współdzielące i size() nie wykonują "
          "operacji mogących zgłosić wyjątek") {
  Fixture f;
  setup_unique(f);
  KStack other;
  tst::fill(other, f.mb, {{6, 60}});

  long hits = count_fault_points([&] {
    KStack moved(std::move(f.a));
    f.a = std::move(moved);
  });
  CHECK_MSG(hits == 0,
            "przenoszenie (konstruktor + przypisanie) wykonało %ld operacji "
            "mogących zgłosić wyjątek (kopie, porównania, alokacje)",
            hits);
  hits = count_fault_points([&] {
    using std::swap;
    swap(f.a, other);
    swap(f.a, other);
  });
  CHECK_MSG(hits == 0, "swap wykonał %ld operacji mogących zgłosić wyjątek", hits);
  KStack assigned; // konstruktor domyślny może alokować – poza pomiarem
  hits = count_fault_points([&] {
    KStack copy(f.a);
    assigned = copy;
  });
  CHECK_MSG(hits == 0,
            "kopiowanie współdzielące (konstruktor kopiujący + przypisanie) "
            "wykonało %ld operacji mogących zgłosić wyjątek",
            hits);
  std::size_t size = 0;
  hits = count_fault_points([&] { size = std::as_const(f.a).size(); });
  CHECK_MSG(hits == 0, "size() wykonało %ld operacji mogących zgłosić wyjątek",
            hits);
  CHECK_EQ(size, kContent.size());

  // `assigned` współdzieli dane z f.a – front() nie-const musiałby je
  // skopiować (to poprawne), a tu mierzymy front() na niewspółdzielonym stosie.
  assigned = KStack();
  long front_hits = count_fault_points([&] {
    (void)std::as_const(f.a).front();
    (void)f.a.front();
  });
  if (front_hits != 0)
    NOTE("front() (O(1)) wykonało %ld operacji mogących zgłosić wyjątek "
         "(kopie/porównania/alokacje) – zbędne",
         front_hits);
  long iteration_hits = count_fault_points([&] {
    for (It it = f.a.cbegin(); it != f.a.cend(); ++it)
      (void)it->get();
  });
  if (iteration_hits != 0)
    NOTE("iteracja po kluczach wykonała %ld operacji mogących zgłosić wyjątek",
         iteration_hits);
}

// -----------------------------------------------------------------------------
//  Przezroczystość na wyjątki: typ i tożsamość wyjątku
// -----------------------------------------------------------------------------
TEST_CASE("Wyjątek dowolnego typu (nie std::exception) przechodzi przez stos bez zmian") {
  KStack s;
  s.push(Key(1), Value(1));
  for (unsigned kind : {tst::F_VALUE_COPY, tst::F_KEY_COPY, tst::F_COMPARATOR}) {
    tst::arm(kind, 1);
    bool caught = false;
    try {
      s.push(Key(2), Value(2));
    } catch (tst::InjectedFault const &e) {
      caught = e.kind == kind && e.serial == tst::injector.serial;
    } catch (...) {
    }
    tst::disarm();
    CHECK_MSG(caught, "wyjątek z punktu „%s” nie wydostał się w niezmienionej "
                      "postaci",
              tst::fault_name(kind));
    CHECK_EQ(s.size(), 1u);
  }
  tst::arm(tst::F_ALLOC, 1);
  bool caught_bad_alloc = false;
  try {
    s.push(Key(3), Value(3));
  } catch (std::bad_alloc const &) {
    caught_bad_alloc = true;
  } catch (...) {
  }
  tst::disarm();
  CHECK_MSG(caught_bad_alloc, "std::bad_alloc nie wydostał się z push");
  CHECK_EQ(s.size(), 1u);
}

// -----------------------------------------------------------------------------
//  Ścisłe: nieudana operacja nie unieważnia udostępnionych referencji
// -----------------------------------------------------------------------------
STRICT_TEST_CASE("Po nieudanym push stos z udostępnioną referencją nadal robi "
                 "pełne kopie") {
  // Silna gwarancja: nieudana operacja nie ma żadnego efektu, więc referencja
  // udostępniona przez front() pozostaje ważna, a kopia stosu musi być pełna
  // (inaczej modyfikacja przez referencję byłaby widoczna w kopii).
  for (long n = 1; n <= 200; ++n) {
    Fixture f;
    setup_with_reference(f);
    tst::arm(tst::F_ALL, n);
    bool failed = false;
    try {
      f.a.push(Key(5), Value(50));
    } catch (...) {
      failed = true;
    }
    tst::disarm();
    if (!failed)
      break;
    KStack copy(f.a);
    f.ref->set(-12345);
    int const seen = std::as_const(copy).front().second.get();
    if (seen == -12345) {
      FAIL_STRICT("po nieudanym push (wyjątek w %ld. punkcie: %s) kopia "
                  "współdzieli dane ze stosem, który udostępnił referencję – "
                  "modyfikacja przez referencję jest widoczna w kopii",
                  n, last_fault());
      break;
    }
  }
}
