// =============================================================================
//  Grupa 6: ZŁOŻONOŚĆ CZASOWA.
//
//  Wymagania (z treści; złożoność „przy założeniu, że nie trzeba wykonać
//  kopii”, a kopiowanie obiektu kosztuje O(n log n)):
//   konstruktory O(1), operator= O(1) + niszczenie, push O(log n), pop()
//   O(log n), pop(k) O(log n), front() O(1), front(k) O(log n), size() O(1),
//   count O(log n), clear O(n), przejrzenie wszystkich kluczy O(n), każda
//   operacja iteratora O(log n).
//
//  Dwa rodzaje testów:
//   * deterministyczne – liczba porównań kluczy (komparator + operatory
//     klucza) na operację musi być O(log n); niezależne od szybkości maszyny;
//   * czasowe (SLOW_TEST_CASE) – wykrywają ukryte przejścia liniowe, które nie
//     porównują kluczy (np. przechodzenie listy, erase ze środka wektora).
//     Budżety są ok. 20–50 razy większe od czasu poprawnej implementacji, a
//     zła złożoność (O(n) zamiast O(log n)) daje czasy rzędu minut, więc testy
//     są stabilne. Budżety mnoży zmienna STACK_TESTS_TIME_SCALE.
// =============================================================================
#include "stack.h"

#include "common/helpers.h"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <stdexcept>
#include <utility>
#include <vector>

namespace {

using tst::Key;
using tst::KeyLess;
using tst::Value;
using tst::comparisons;

using KStack = cxx::stack<Key, Value, KeyLess>;
using IntStack = cxx::stack<int, int>;

// Zapobiega wyrzuceniu przez optymalizator obliczeń, których wynik jest
// nieużywany.
inline volatile long g_sink = 0;
inline void consume(long x) { g_sink = g_sink + x; }

long log2_ceil(std::size_t n) {
  long r = 0;
  while ((std::size_t{1} << r) < n)
    ++r;
  return r;
}

// Hojne ograniczenie O(log n) na liczbę porównań jednej operacji
// (drzewo czerwono-czarne ma wysokość <= 2 log n, operacja może przejść je
// kilka razy).
long log_bound(std::size_t n) { return 8 * (log2_ceil(n + 1) + 1) + 16; }

// Permutacja liczb 0..n-1 (n potęgą dwójki, mnożnik nieparzysty).
int permuted(int i, int n) {
  return static_cast<int>((static_cast<long long>(i) * 7919) % n);
}

// ---- Testy czasowe ----------------------------------------------------------
class Deadline {
public:
  explicit Deadline(double budget_seconds)
      : budget_(budget_seconds * tl::time_scale()),
        start_(std::chrono::steady_clock::now()) {}
  double elapsed() const {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() -
                                         start_)
        .count();
  }
  double budget() const { return budget_; }
  bool exceeded() const { return elapsed() > budget_; }

private:
  double budget_;
  std::chrono::steady_clock::time_point start_;
};

// Wykonuje body(i) dla i = 0..count-1. Co `check_every` iteracji sprawdza czas
// i przerywa z błędem po przekroczeniu budżetu.
template <typename Body>
bool timed(char const *file, int line, char const *what, long count,
           double budget_seconds, long check_every, Body body) {
  Deadline const deadline(budget_seconds);
  for (long i = 0; i < count; ++i) {
    body(i);
    if ((i + 1) % check_every == 0 && deadline.exceeded()) {
      tl::report(false, file, line,
                 "%s: po %ld z %ld operacji minęło %.2f s (budżet %.2f s) – "
                 "złożoność operacji jest zbyt duża",
                 what, i + 1, count, deadline.elapsed(), deadline.budget());
      return false;
    }
  }
  if (deadline.exceeded()) {
    tl::report(false, file, line, "%s: %ld operacji trwało %.2f s (budżet %.2f s)",
               what, count, deadline.elapsed(), deadline.budget());
    return false;
  }
  return true;
}

#define TIMED(what, count, budget, check_every, body)                          \
  timed(__FILE__, __LINE__, what, count, budget, check_every, body)

constexpr int kN = 100000;

} // namespace

// -----------------------------------------------------------------------------
//  Deterministyczne: liczba porównań kluczy
// -----------------------------------------------------------------------------
TEST_CASE("Liczba porównań w push/pop/pop(k)/front(k)/count jest O(log n)") {
  constexpr int n = 1 << 14;
  KStack s;
  for (int i = 0; i < n; ++i)
    s.push(Key(permuted(i, n)), Value(i));
  for (int i = 0; i < n; i += 3) // część kluczy z powtórzeniami
    s.push(Key(permuted(i, n)), Value(-i));
  long const bound = log_bound(s.size());

  long worst[7] = {};
  char const *names[7] = {"count(k)",  "front(k) const", "front(k)",
                          "push(k) istniejącego", "pop(k)",
                          "push nowego klucza", "pop()"};
  auto measure = [&](int slot, auto &&operation) {
    comparisons = 0;
    operation();
    worst[slot] = std::max(worst[slot], comparisons);
  };
  for (int j = 0; j < 200; ++j) {
    Key const key(permuted(j * 37 + 11, n));
    measure(0, [&] { consume(static_cast<long>(s.count(key))); });
    measure(1, [&] { consume(std::as_const(s).front(key).get()); });
    measure(2, [&] { consume(s.front(key).get()); });
    measure(3, [&] { s.push(key, Value(j)); });
    measure(4, [&] { s.pop(key); });
    measure(5, [&] { s.push(Key(n + j), Value(j)); });
    measure(6, [&] { s.pop(); });
  }
  for (int slot = 0; slot < 7; ++slot)
    CHECK_MSG(worst[slot] <= bound,
              "%s wykonało %ld porównań kluczy przy n = %zu (dopuszczalne "
              "O(log n), tu <= %ld)",
              names[slot], worst[slot], s.size(), bound);
}

TEST_CASE("front(), size(), count brakującego klucza, kopiowanie – mało porównań") {
  constexpr int n = 1 << 13;
  KStack s;
  for (int i = 0; i < n; ++i)
    s.push(Key(permuted(i, n)), Value(i));
  long const bound = log_bound(s.size());

  // Kopiowanie sprawdzamy przed front() nie-const: po udostępnieniu
  // referencji kopia musi być pełna (i wtedy porównania są uzasadnione).
  comparisons = 0;
  {
    KStack copy(s);
    KStack assigned;
    assigned = copy;
    consume(static_cast<long>(assigned.size()));
  }
  CHECK_MSG(comparisons == 0,
            "kopiowanie (współdzielące) wykonało %ld porównań kluczy",
            comparisons);

  comparisons = 0;
  consume(static_cast<long>(s.count(Key(-5))));
  consume(static_cast<long>(s.count(Key(n + 5))));
  CHECK_MSG(comparisons <= 2 * bound,
            "count brakującego klucza wykonało %ld porównań", comparisons);

  // pop(k) / front(k) brakującego klucza: wyjątek po O(log n) porównaniach.
  Key const missing(n + 7);
  comparisons = 0;
  CHECK_THROWS_AS(s.pop(missing), std::invalid_argument);
  CHECK_MSG(comparisons <= bound,
            "pop(k) brakującego klucza wykonało %ld porównań (dopuszczalne "
            "O(log n), tu <= %ld)",
            comparisons, bound);
  comparisons = 0;
  CHECK_THROWS_AS(std::as_const(s).front(missing), std::invalid_argument);
  CHECK_MSG(comparisons <= bound,
            "front(k) const brakującego klucza wykonało %ld porównań",
            comparisons);
  comparisons = 0;
  CHECK_THROWS_AS(s.front(missing), std::invalid_argument);
  CHECK_MSG(comparisons <= bound,
            "front(k) brakującego klucza wykonało %ld porównań", comparisons);

  comparisons = 0;
  consume(std::as_const(s).front().second.get());
  consume(s.front().second.get());
  consume(static_cast<long>(s.size()));
  CHECK_MSG(comparisons <= 4,
            "front()/size() (O(1)) wykonały %ld porównań kluczy", comparisons);
}

TEST_CASE("Iteracja: O(n) porównań łącznie, O(log n) na pojedynczą operację") {
  constexpr int n = 1 << 13;
  KStack s;
  for (int i = 0; i < n; ++i)
    s.push(Key(permuted(i, n)), Value(i));
  long const bound = log_bound(s.size());
  long worst_step = 0;
  long total = 0;
  for (auto it = s.cbegin(); it != s.cend();) {
    comparisons = 0;
    consume(it->get());
    ++it;
    worst_step = std::max(worst_step, comparisons);
    total += comparisons;
  }
  CHECK_MSG(worst_step <= bound,
            "pojedynczy krok iteratora wykonał %ld porównań", worst_step);
  CHECK_MSG(total <= 2L * n + 16,
            "przejście wszystkich %d kluczy wykonało %ld porównań (dopuszczalne "
            "O(n))",
            n, total);
}

TEST_CASE("Pełna kopia (rozdzielenie danych) wykonuje O(n log n) porównań") {
  constexpr int n = 1 << 13;
  KStack s;
  for (int i = 0; i < n; ++i)
    s.push(Key(permuted(i % 1024, 1024)), Value(i));
  KStack t(s);
  comparisons = 0;
  t.push(Key(1), Value(1)); // wymusza skopiowanie danych
  long const bound = 4L * n * (log2_ceil(n) + 2);
  CHECK_MSG(comparisons <= bound,
            "skopiowanie %d elementów wykonało %ld porównań (dopuszczalne "
            "O(n log n), tu <= %ld)",
            n, comparisons, bound);
}

TEST_CASE("Liczba kopii przy push na niewspółdzielonym stosie") {
  KStack s;
  for (int i = 0; i < 100; ++i)
    s.push(Key(i % 10), Value(i));
  tst::reset_op_counters();
  s.push(Key(3), Value(1)); // istniejący klucz
  long const existing_key_copies = tst::key_counters.copies;
  long const existing_value_copies = tst::value_counters.copies;
  tst::reset_op_counters();
  s.push(Key(77), Value(1)); // nowy klucz
  long const new_key_copies = tst::key_counters.copies;
  CHECK_MSG(existing_value_copies >= 1, "push nie skopiował wartości?");
  CHECK_MSG(existing_value_copies <= 4,
            "push skopiował wartość %ld razy – kopiowanie proporcjonalne do "
            "rozmiaru stosu?",
            existing_value_copies);
  if (existing_value_copies > 1)
    NOTE("push kopiuje wartość %ld razy (wystarczy raz)", existing_value_copies);
  if (existing_key_copies > 0)
    NOTE("push istniejącego klucza wykonał %ld kopii klucza (niepotrzebne – "
         "klucz już jest przechowywany)",
         existing_key_copies);
  if (new_key_copies > 1)
    NOTE("push nowego klucza wykonał %ld kopii klucza (wystarczy jedna)",
         new_key_copies);
}

// -----------------------------------------------------------------------------
//  Testy czasowe
// -----------------------------------------------------------------------------
SLOW_TEST_CASE("Czas: push i pop() przy jednym kluczu powtórzonym 100 000 razy") {
  IntStack s;
  TIMED("push tego samego klucza", kN, 3.0, 256, [&](long i) {
    s.push(7, static_cast<int>(i));
  });
  CHECK_EQ(s.count(7), static_cast<std::size_t>(kN));
  TIMED("pop() przy jednym kluczu", kN, 3.0, 256, [&](long) { s.pop(); });
  CHECK_EQ(s.size(), 0u);
}

SLOW_TEST_CASE("Czas: push i pop() przy 100 000 różnych kluczy") {
  IntStack s;
  constexpr int n = 1 << 17;
  TIMED("push różnych kluczy", n, 3.0, 256, [&](long i) {
    s.push(permuted(static_cast<int>(i), n), 0);
  });
  TIMED("pop() różnych kluczy", n, 3.0, 256, [&](long) { s.pop(); });
  CHECK_EQ(s.size(), 0u);
}

SLOW_TEST_CASE("Czas: front(k), count(k), pop(k) dla klucza głęboko pod wierzchołkiem") {
  // Wszystkie elementy z kluczem 1 leżą pod 50 000 elementów z kluczem 2:
  // wyszukiwanie liniowe od wierzchołka albo usuwanie ze środka wektora daje
  // czas kwadratowy.
  IntStack s;
  for (int i = 0; i < kN / 2; ++i)
    s.push(1, i);
  for (int i = 0; i < kN / 2; ++i)
    s.push(2, i);
  IntStack const &cs = s;
  TIMED("front(k) const", kN / 2, 3.0, 256, [&](long) { consume(cs.front(1)); });
  TIMED("front(k) nie-const", kN / 2, 3.0, 256, [&](long) { consume(s.front(1)); });
  TIMED("count(k)", kN / 2, 3.0, 256,
        [&](long) { consume(static_cast<long>(cs.count(1))); });
  TIMED("pop(k)", kN / 2, 3.0, 256, [&](long) { s.pop(1); });
  CHECK_EQ(s.size(), static_cast<std::size_t>(kN / 2));
  CHECK_EQ(s.count(1), 0u);
  CHECK_EQ(s.front().first, 2);
}

SLOW_TEST_CASE("Czas: pop(k), front(k), count(k) dla brakującego klucza") {
  IntStack s;
  for (int i = 0; i < kN; ++i)
    s.push(i % 1000, i);
  // Każda iteracja zgłasza dwa wyjątki (kilka–kilkanaście µs każdy), więc
  // iteracji jest niewiele; złożoność dla brakującego klucza dokładnie
  // sprawdzają testy liczby porównań powyżej.
  TIMED("pop/front/count brakującego klucza", 5000, 5.0, 64, [&](long i) {
    int const missing = 1000 + static_cast<int>(i % 7);
    try {
      s.pop(missing);
    } catch (std::invalid_argument const &) {
      consume(1);
    }
    try {
      consume(std::as_const(s).front(missing));
    } catch (std::invalid_argument const &) {
      consume(1);
    }
    consume(static_cast<long>(s.count(missing)));
  });
  CHECK_EQ(s.size(), static_cast<std::size_t>(kN));
}

SLOW_TEST_CASE("Czas: size() i front() w czasie O(1)") {
  IntStack s;
  for (int i = 0; i < kN; ++i)
    s.push(i % 100, i);
  TIMED("size()/front() przeplatane z push/pop", 10L * kN, 3.0, 4096, [&](long i) {
    if (i % 2 == 0)
      s.push(5, static_cast<int>(i));
    else
      s.pop();
    consume(static_cast<long>(s.size()));
    consume(std::as_const(s).front().second);
    consume(s.front().first);
  });
}

SLOW_TEST_CASE("Czas: kopiowanie i przypisanie w czasie O(1)") {
  IntStack s;
  for (int i = 0; i < kN; ++i)
    s.push(i % 1000, i);
  TIMED("konstruktor kopiujący", 1000000, 3.0, 16, [&](long) {
    IntStack copy(s);
    consume(static_cast<long>(copy.size()));
  });
  IntStack t;
  TIMED("przypisanie", 1000000, 3.0, 16, [&](long i) {
    if (i % 2 == 0)
      t = s;
    else
      t = IntStack();
    consume(static_cast<long>(t.size()));
  });
}

SLOW_TEST_CASE("Czas: rozdzielenie danych (kopia przy modyfikacji) w O(n log n)") {
  IntStack s;
  for (int i = 0; i < kN; ++i)
    s.push(i % 1000, i);
  TIMED("modyfikacja kopii (pełna kopia danych)", 20, 6.0, 1, [&](long i) {
    IntStack copy(s);
    copy.push(static_cast<int>(i), 0);
    consume(static_cast<long>(copy.size()));
  });
}

SLOW_TEST_CASE("Czas: iteracja O(n), ++ w O(log n) niezależnie od liczby powtórzeń klucza") {
  IntStack distinct;
  constexpr int n = 1 << 17;
  for (int i = 0; i < n; ++i)
    distinct.push(permuted(i, n), 0);
  // Jedno przejście, czas sprawdzany co 1024 kroki: ++ w czasie O(n) daje
  // łącznie O(n²) i przerywa test po przekroczeniu budżetu.
  {
    auto it = distinct.cbegin();
    auto const end = distinct.cend();
    long seen = 0;
    bool const in_time = TIMED("pełne przejście kluczy (kolejne ++)", n, 3.0, 1024,
                               [&](long) {
                                 seen += *it >= 0 ? 1 : 0;
                                 ++it;
                               });
    if (in_time)
      CHECK_MSG(it == end, "po %d krokach iterator nie doszedł do cend()", n);
    consume(seen);
  }

  IntStack repeated;
  for (int i = 0; i < kN; ++i)
    repeated.push(0, i);
  repeated.push(1, 0);
  TIMED("++ z klucza powtórzonego 100 000 razy", kN, 3.0, 256, [&](long) {
    auto it = repeated.cbegin();
    ++it;
    consume(*it);
  });
}

SLOW_TEST_CASE("Czas: pop(k) w losowej kolejności kluczy aż do opróżnienia") {
  IntStack s;
  tst::Rng rng(12345);
  for (int i = 0; i < kN; ++i)
    s.push(rng.below(5000), i);
  TIMED("pop(k) losowych istniejących kluczy", kN, 4.0, 256, [&](long i) {
    int key = static_cast<int>(i % 5000);
    while (s.count(key) == 0)
      key = (key + 1) % 5000;
    s.pop(key);
  });
  CHECK_EQ(s.size(), 0u);
}

SLOW_TEST_CASE("Czas: front() i push na niewspółdzielonym stosie z udostępnioną "
               "referencją nie kopiują danych") {
  IntStack s;
  for (int i = 0; i < kN; ++i)
    s.push(i % 1000, i);
  TIMED("front() nie-const", 1000000, 3.0, 16, [&](long i) {
    s.front().second = static_cast<int>(i);
  });
  TIMED("front(k) nie-const", kN, 3.0, 16, [&](long i) {
    s.front(static_cast<int>(i % 1000)) = 1;
  });
  TIMED("push po udostępnieniu referencji", kN, 3.0, 16, [&](long i) {
    s.front().second = 0; // stos udostępnia referencję
    s.push(static_cast<int>(i % 1000), 0);
  });
}

SLOW_TEST_CASE("Czas: clear() w czasie O(n)") {
  IntStack s;
  TIMED("budowanie i czyszczenie stosu", 10, 4.0, 1, [&](long) {
    for (int i = 0; i < kN; ++i)
      s.push(i % 5000, i);
    s.clear();
    consume(static_cast<long>(s.size()));
  });
}

SLOW_TEST_CASE("Czas [ścisły]: clear() współdzielonego stosu nie kopiuje danych") {
  IntStack s;
  for (int i = 0; i < kN; ++i)
    s.push(i % 1000, i);
  Deadline const deadline(3.0);
  for (int i = 0; i < 2000; ++i) {
    IntStack copy(s);
    copy.clear();
    consume(static_cast<long>(copy.size()));
    if (i % 16 == 15 && deadline.exceeded()) {
      FAIL_STRICT("clear() współdzielonego stosu: %d operacji trwało %.2f s – "
                  "clear() najpierw kopiuje dane, które zaraz usuwa",
                  i + 1, deadline.elapsed());
      return;
    }
  }
}

SLOW_TEST_CASE("Czas: przykład z treści – 1 000 000 kopii stosu 100 000 elementów") {
  IntStack stack1;
  for (int i = 0; i < kN; i++)
    stack1.push(i, i);
  long const allocs_before = tst::alloc_counters.total;
  {
    IntStack probe(stack1);
    consume(static_cast<long>(probe.size()));
  }
  REQUIRE_MSG(tst::alloc_counters.total - allocs_before < 4,
              "skopiowanie stosu wykonało %ld alokacji – stos nie współdzieli "
              "danych; pomijam część z milionem kopii (zabrakłoby pamięci)",
              tst::alloc_counters.total - allocs_before);
  std::vector<IntStack> vec;
  TIMED("vec.push_back(stack1) x 1 000 000", 1000000, 4.0, 4096,
        [&](long) { vec.push_back(stack1); });
  CHECK_EQ(vec.back().size(), static_cast<std::size_t>(kN));
}
