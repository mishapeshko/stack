// =============================================================================
//  Grupa 3: ITERATORY.
//
//  Wymagania (cytaty z treści):
//   * „Iterator const_iterator umożliwia przeglądanie zbioru kluczy w kolejności
//     określonej przez obiekt funkcyjny typu C. [...] za jego pomocą nie wolno
//     modyfikować stosu. Jeśli nie nastąpiło skopiowanie stosu, to iterator
//     pozostaje ważny. Iterator musi spełniać koncept std::forward_iterator.”
//   * „Metody cbegin i cend zwracają const_iterator wskazujący odpowiednio na
//     pierwszy i za ostatni klucz trzymany na stosie”.
//   * „Iteratory powinny udostępniać operatory przypisania =, porównania == i !=,
//     prefiksowy i postfiksowy ++ oraz dostępu do wartości * i ->.”
//   * Forum: „Jeśli nie nastąpiło skopiowanie stosu, to iterator pozostaje
//     ważny. Oczywiście dotyczy to tylko iteratorów na klucze przechowywane
//     w stosie.”
//
//  Ważność iteratora sprawdzamy bezpiecznie: najpierw porównujemy adres klucza
//  widziany przez stary iterator z adresem tego klucza w świeżej iteracji
//  (ten sam adres = te same dane), dopiero potem używamy starego iteratora.
// =============================================================================
#include "stack.h"

#include "common/helpers.h"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <iterator>
#include <ranges>
#include <string>
#include <utility>
#include <vector>

namespace {

using tst::Key;
using tst::KeyGreater;
using tst::KeyLess;
using tst::Model;
using tst::Value;

using KStack = cxx::stack<Key, Value, KeyLess>;
using It = KStack::const_iterator;

// Iterator zapamiętany przed modyfikacją stosu.
struct SavedIterator {
  It it;
  int key;
  void const *address;
};

SavedIterator save(It it) { return {it, it->get(), tst::key_address(it)}; }

SavedIterator save_key(KStack const &s, int key) {
  for (auto it = s.cbegin(); it != s.cend(); ++it)
    if (it->get() == key)
      return save(it);
  FAIL("klucz %d nie występuje na stosie", key);
  throw tl::AbortTest{};
}

// Sprawdza, że zapamiętany iterator jest nadal ważny dla stosu `s`: wskazuje
// ten sam obiekt klucza, a przejście od niego do s.cend() daje dokładnie
// klucze, które w świeżej iteracji następują po nim.
void check_still_valid(char const *file, int line, KStack const &s,
                       SavedIterator const &saved) {
  std::vector<int> const keys = tst::keys_of(s);
  tst::Identity const id = tst::identity_of(s);
  auto const pos = std::find(keys.begin(), keys.end(), saved.key);
  if (pos == keys.end()) {
    tl::report(false, file, line, "klucz %d zniknął ze stosu", saved.key);
    return;
  }
  std::size_t const index = static_cast<std::size_t>(pos - keys.begin());
  if (id.keys[index] != saved.address) {
    tl::report(false, file, line,
               "klucz %d jest teraz przechowywany pod innym adresem – dane "
               "stosu zostały skopiowane/przeniesione, więc iterator na ten "
               "klucz przestał być ważny, choć nie było powodu do kopiowania",
               saved.key);
    return;
  }
  if (saved.it->get() != saved.key || tst::key_address(saved.it) != saved.address) {
    tl::report(false, file, line,
               "zapamiętany iterator nie wskazuje już klucza %d", saved.key);
    return;
  }
  std::size_t i = index;
  for (It it = saved.it; it != s.cend(); ++it, ++i) {
    if (i >= keys.size() || it->get() != keys[i]) {
      tl::report(false, file, line,
                 "przejście od zapamiętanego iteratora (klucz %d) do cend() "
                 "daje inne klucze niż świeża iteracja",
                 saved.key);
      return;
    }
  }
  if (i != keys.size())
    tl::report(false, file, line,
               "przejście od zapamiętanego iteratora (klucz %d) skończyło się "
               "przed końcem kluczy",
               saved.key);
}

#define CHECK_STILL_VALID(s, saved) check_still_valid(__FILE__, __LINE__, s, saved)

KStack make_stack(std::vector<std::pair<int, int>> const &elements) {
  KStack s;
  for (auto const &[k, v] : elements)
    s.push(Key(k), Value(v));
  return s;
}

} // namespace

// -----------------------------------------------------------------------------
//  Kolejność i zawartość
// -----------------------------------------------------------------------------
TEST_CASE("Iterator przegląda każdy klucz dokładnie raz, w kolejności komparatora") {
  KStack s;
  Model m;
  for (int i = 0; i < 60; ++i) {
    int const k = (i * 37) % 13;
    s.push(Key(k), Value(i));
    m.push(k, i);
    if (i % 7 == 0)
      CHECK_MATCHES(s, m);
  }
  CHECK_MATCHES(s, m, 0, 12);
}

TEST_CASE("Iterator z komparatorem KeyGreater przegląda klucze malejąco") {
  cxx::stack<Key, Value, KeyGreater> s;
  Model m(true);
  tst::fill(s, m, {{5, 1}, {1, 2}, {9, 3}, {5, 4}, {3, 5}, {9, 6}, {7, 7}});
  CHECK_MATCHES(s, m, 0, 10);
  std::vector<int> keys = tst::keys_of(s);
  CHECK((keys == std::vector<int>{9, 7, 5, 3, 1}));
}

TEST_CASE("Iterator przegląda klucze, a nie elementy (powtórzenia kluczy)") {
  cxx::stack<int, int> s;
  for (int k = 1; k <= 5; ++k)
    for (int r = 0; r < k; ++r)
      s.push(k, r);
  std::vector<int> keys;
  for (auto it = s.cbegin(); it != s.cend(); ++it)
    keys.push_back(*it);
  CHECK((keys == std::vector<int>{1, 2, 3, 4, 5}));
}

TEST_CASE("cbegin() == cend() dla każdego pustego stosu") {
  KStack fresh;
  CHECK(fresh.cbegin() == fresh.cend());
  CHECK(!(fresh.cbegin() != fresh.cend()));

  KStack cleared = make_stack({{1, 1}, {2, 2}});
  cleared.clear();
  CHECK(cleared.cbegin() == cleared.cend());

  KStack popped = make_stack({{1, 1}, {2, 2}});
  popped.pop();
  popped.pop();
  CHECK(popped.cbegin() == popped.cend());

  KStack source = make_stack({{3, 3}});
  KStack target(std::move(source));
  CHECK(source.cbegin() == source.cend());
  CHECK(target.cbegin() != target.cend());

  KStack const constant;
  CHECK(constant.cbegin() == constant.cend());
}

TEST_CASE("Usunięcie ostatniego wystąpienia klucza usuwa go z iteracji") {
  KStack s = make_stack({{1, 1}, {2, 2}, {3, 3}, {2, 4}});
  s.pop(Key(3));
  CHECK((tst::keys_of(s) == std::vector<int>{1, 2}));
  s.pop();
  CHECK((tst::keys_of(s) == std::vector<int>{1, 2}));
  s.pop();
  CHECK((tst::keys_of(s) == std::vector<int>{1}));
}

// -----------------------------------------------------------------------------
//  Operatory iteratora
// -----------------------------------------------------------------------------
TEST_CASE("Operatory iteratora: =, ==, !=, ++it, it++, *, ->") {
  cxx::stack<std::string, int> s;
  s.push("bb", 1);
  s.push("a", 2);
  s.push("ccc", 3);
  s.push("a", 4);

  auto it = s.cbegin();
  CHECK_EQ(*it, std::string("a"));
  CHECK_EQ(it->size(), 1u);

  auto &same = ++it;
  CHECK(&same == &it);
  CHECK_EQ(*it, std::string("bb"));
  CHECK_EQ(it->size(), 2u);

  auto old = it++;
  CHECK_EQ(*old, std::string("bb"));
  CHECK_EQ(*it, std::string("ccc"));

  auto copy = old;
  CHECK(copy == old);
  CHECK(!(copy != old));
  CHECK(copy != it);
  copy = it;
  CHECK(copy == it);
  CHECK_EQ(*copy, std::string("ccc"));

  ++it;
  CHECK(it == s.cend());
  CHECK(!(it != s.cend()));
  CHECK(copy != s.cend());
}

TEST_CASE("Iteratory zainicjowane wartością są sobie równe (wymóg forward_iterator)") {
  It a{};
  It b{};
  CHECK(a == b);
  CHECK(!(a != b));
  It c = a;
  CHECK(c == a);
}

TEST_CASE("Kopie iteratora przeglądają niezależnie (wielokrotne przejście)") {
  KStack s = make_stack({{3, 0}, {1, 0}, {2, 0}, {4, 0}});
  auto a = s.cbegin();
  auto b = a;
  ++a;
  ++a;
  CHECK_EQ(b->get(), 1);
  CHECK_EQ(a->get(), 3);
  ++b;
  ++b;
  CHECK(a == b);
  CHECK(tst::key_address(a) == tst::key_address(b));
  auto c = a++;
  CHECK_EQ(c->get(), 3);
  CHECK_EQ(a->get(), 4);
  CHECK(c == b);
}

TEST_CASE("*it to referencja do jedynej przechowywanej kopii klucza (ten sam "
          "obiekt co front().first)") {
  KStack s;
  for (int k : {5, 2, 8, 2, 5, 1}) {
    s.push(Key(k), Value(k));
    void const *top_key = &std::as_const(s).front().first;
    bool found = false;
    for (auto it = s.cbegin(); it != s.cend(); ++it)
      if (it->get() == k) {
        found = true;
        // nullptr: iterator nie udostępnia adresu klucza (patrz key_address)
        if (void const *address = tst::key_address(it))
          CHECK_MSG(address == top_key,
                    "klucz %d: iterator i front().first wskazują różne obiekty "
                    "– klucz przechowywany w więcej niż jednej kopii?",
                    k);
        if (void const *arrow = tst::arrow_address(it))
          CHECK_MSG(arrow == tst::key_address(it),
                    "operator -> i * wskazują różne obiekty");
      }
    CHECK(found);
  }
}

TEST_CASE("Iteracja po stosie const") {
  KStack const s = make_stack({{2, 0}, {1, 0}, {2, 0}});
  std::vector<int> keys;
  for (KStack::const_iterator it = s.cbegin(); it != s.cend(); ++it)
    keys.push_back(it->get());
  CHECK((keys == std::vector<int>{1, 2}));
}

TEST_CASE("Algorytmy biblioteki standardowej działają z const_iterator") {
  cxx::stack<int, int> s;
  for (int k : {5, 3, 9, 3, 1, 7})
    s.push(k, 0);
  auto const range = std::ranges::subrange(s.cbegin(), s.cend());
  CHECK_EQ(std::ranges::distance(range), 5);
  CHECK(std::ranges::is_sorted(range));
  CHECK(std::ranges::find(range, 9) != range.end());
  CHECK(std::ranges::find(range, 4) == range.end());
  CHECK(std::ranges::equal(range, std::vector<int>{1, 3, 5, 7, 9}));
  CHECK_EQ(*std::ranges::max_element(range), 9);
  CHECK_EQ(std::ranges::count_if(range, [](int k) { return k > 4; }), 3);

  using I = cxx::stack<int, int>::const_iterator;
  if constexpr (requires { typename std::iterator_traits<I>::iterator_category; }) {
    CHECK_EQ(std::distance(s.cbegin(), s.cend()), 5);
    CHECK(std::find(s.cbegin(), s.cend(), 7) != s.cend());
    std::vector<int> keys(s.cbegin(), s.cend());
    CHECK((keys == std::vector<int>{1, 3, 5, 7, 9}));
  } else {
    NOTE("std::iterator_traits<const_iterator> nie definiuje iterator_category "
         "– starsze algorytmy (std::distance, std::find, konstruktor "
         "std::vector) nie działają z tym iteratorem");
  }
}

// -----------------------------------------------------------------------------
//  Ważność iteratorów
// -----------------------------------------------------------------------------
TEST_CASE("Iteratory pozostają ważne po push (stos niewspółdzielony)") {
  KStack s = make_stack({{10, 0}, {20, 0}, {30, 0}});
  SavedIterator const first = save(s.cbegin());
  SavedIterator const middle = save_key(s, 20);
  SavedIterator const last = save_key(s, 30);
  for (int k : {25, 5, 20, 35, 10, 15, 30, 40})
    s.push(Key(k), Value(k));
  CHECK_STILL_VALID(s, first);
  CHECK_STILL_VALID(s, middle);
  CHECK_STILL_VALID(s, last);
}

TEST_CASE("Iteratory pozostają ważne po pop() i pop(k), dopóki ich klucz jest na stosie") {
  KStack s = make_stack(
      {{1, 0}, {2, 0}, {3, 0}, {1, 0}, {2, 0}, {3, 0}, {4, 0}, {2, 0}});
  SavedIterator const one = save_key(s, 1);
  SavedIterator const two = save_key(s, 2);
  SavedIterator const three = save_key(s, 3);
  s.pop();        // (2) – klucz 2 zostaje
  s.pop();        // (4) – ostatnie wystąpienie klucza 4
  s.pop(Key(1));  // klucz 1 zostaje
  s.pop(Key(3));  // klucz 3 zostaje
  CHECK_STILL_VALID(s, one);
  CHECK_STILL_VALID(s, two);
  CHECK_STILL_VALID(s, three);
  s.pop(Key(1)); // ostatnie wystąpienie klucza 1 – iterator `one` może stracić ważność
  CHECK_STILL_VALID(s, two);
  CHECK_STILL_VALID(s, three);
}

TEST_CASE("Iteratory pozostają ważne po front() i front(k) nie-const na "
          "niewspółdzielonym stosie") {
  KStack s = make_stack({{1, 1}, {2, 2}, {3, 3}});
  SavedIterator const one = save_key(s, 1);
  SavedIterator const three = save_key(s, 3);
  s.front().second.set(30);
  s.front(Key(1)).set(10);
  CHECK_STILL_VALID(s, one);
  CHECK_STILL_VALID(s, three);
  s.push(Key(4), Value(4)); // po udostępnieniu referencji – nadal bez kopiowania
  CHECK_STILL_VALID(s, one);
  CHECK_STILL_VALID(s, three);
}

TEST_CASE("Iteratory oryginału pozostają ważne, gdy modyfikowana jest jego kopia") {
  KStack s = make_stack({{1, 1}, {2, 2}, {3, 3}});
  SavedIterator const one = save_key(s, 1);
  SavedIterator const two = save_key(s, 2);
  {
    KStack t(s);
    KStack u;
    u = s;
    CHECK_STILL_VALID(s, one); // samo skopiowanie niczego nie unieważnia
    t.push(Key(4), Value(4));  // t robi własną kopię danych
    u.pop(Key(2));             // u robi własną kopię danych
    CHECK_STILL_VALID(s, one);
    CHECK_STILL_VALID(s, two);
    CHECK_EQ(t.size(), 4u);
    CHECK_EQ(u.size(), 2u);
  }
  CHECK_STILL_VALID(s, one);
  CHECK_STILL_VALID(s, two);
}

TEST_CASE("Iteratory stosu pozostają ważne, gdy z niego (po front()) powstaje "
          "pełna kopia") {
  KStack s = make_stack({{1, 1}, {2, 2}});
  s.front().second.set(20); // stos udostępnił referencję
  SavedIterator const one = save_key(s, 1);
  SavedIterator const two = save_key(s, 2);
  KStack t(s); // pełna kopia trafia do t – dane s pozostają na miejscu
  KStack u;
  u = s;
  CHECK_STILL_VALID(s, one);
  CHECK_STILL_VALID(s, two);
  CHECK_EQ(t.front().second.get(), 20);
  CHECK_EQ(u.front().second.get(), 20);
}

STRICT_TEST_CASE("Iteratory pozostają ważne, gdy stos przestał być współdzielony "
                 "(druga kopia zmodyfikowana lub zniszczona) i jest modyfikowany") {
  // Po tym, jak drugi właściciel danych zrobił własną kopię (albo zniknął),
  // stos jest jedynym właścicielem – kolejna modyfikacja nie musi (i nie
  // powinna) kopiować danych, więc iteratory pozostają ważne.
  KStack s = make_stack({{1, 1}, {2, 2}, {3, 3}});
  KStack t(s);
  t.push(Key(9), Value(9)); // t kopiuje dane; s jest już jedynym właścicielem
  SavedIterator const one = save_key(s, 1);
  s.push(Key(4), Value(4));
  CHECK_STILL_VALID(s, one);
  {
    KStack u(s);
  } // u zniszczony – s znów jedynym właścicielem
  SavedIterator const two = save_key(s, 2);
  s.pop(Key(3));
  CHECK_STILL_VALID(s, two);
}
