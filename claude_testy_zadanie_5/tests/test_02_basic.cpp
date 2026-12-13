// =============================================================================
//  Grupa 2: PODSTAWOWA FUNKCJONALNOŚĆ – semantyka wszystkich operacji.
//
//  Najważniejsze wymagania (cytaty z treści):
//   * „Bezparametrowa metoda pop usuwa element z wierzchołka stosu. Jeśli stos
//     jest pusty, to podnosi wyjątek std::invalid_argument.”
//   * „Jednoparametrowa metoda pop usuwa ze stosu najbliższy wierzchołkowi
//     element o podanym kluczu. Jeśli elementu o podanym kluczu nie ma na
//     stosie, to podnosi wyjątek std::invalid_argument.”
//   * „Bezparametrowe metody front zwracają parę referencji do klucza
//     i wartości znajdujących się na wierzchołku stosu. W wersji nie-const
//     zwrócona para powinna umożliwiać modyfikowanie wartości, ale nie klucza.”
//   * „Jednoparametrowe metody front zwracają referencję do wartości elementu,
//     który ma dany klucz i jest najbliżej wierzchołka stosu.”
//   * „Metoda count zwraca liczbę elementów na stosie o podanym kluczu.”
//   * „Przenoszenie pozostawia pusty stos w spójnym stanie.”
//   * „O typie V wolno jedynie założyć, że ma publiczny konstruktor kopiujący
//     i publiczny destruktor.”
// =============================================================================
#include "stack.h"

#include "common/helpers.h"

#include <compare>
#include <cstddef>
#include <functional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {

using tst::Key;
using tst::KeyGreater;
using tst::KeyLess;
using tst::Model;
using tst::Value;

using IntStack = cxx::stack<int, int>;
using KStack = cxx::stack<Key, Value, KeyLess>;

// Sprawdza, że stos jest pusty i każda operacja zachowuje się poprawnie.
template <typename S> void check_empty_and_usable(S &s, char const *what) {
  using K = typename tst::StackTraits<S>::key_type;
  using V = typename tst::StackTraits<S>::value_type;
  K const key = tst::make<K>(1);

  CHECK_MSG(s.size() == 0, "%s: size() powinno być 0", what);
  CHECK_MSG(s.count(key) == 0, "%s: count(1) powinno być 0", what);
  CHECK_MSG(s.cbegin() == s.cend(), "%s: cbegin() != cend() dla pustego stosu",
            what);
  CHECK_THROWS_AS(s.pop(), std::invalid_argument);
  CHECK_THROWS_AS(s.pop(key), std::invalid_argument);
  CHECK_THROWS_AS(s.front(), std::invalid_argument);
  CHECK_THROWS_AS(std::as_const(s).front(), std::invalid_argument);
  CHECK_THROWS_AS(s.front(key), std::invalid_argument);
  CHECK_THROWS_AS(std::as_const(s).front(key), std::invalid_argument);
  CHECK_MSG(s.size() == 0, "%s: nieudane operacje zmieniły rozmiar", what);

  // Stos musi nadawać się do dalszego użycia.
  s.push(key, tst::make<V>(42));
  CHECK_MSG(s.size() == 1, "%s: po push size() powinno być 1", what);
  CHECK_MSG(s.count(key) == 1, "%s: po push count(1) powinno być 1", what);
  CHECK_MSG(tst::proj(std::as_const(s).front().second) == 42,
            "%s: front() po push", what);
  s.pop();
  CHECK_MSG(s.size() == 0, "%s: po push i pop stos powinien być pusty", what);
}

// Klucz będący strukturą z operatorem <=> (bez std::hash, bez operatora <<).
struct Point {
  int x;
  int y;
  friend auto operator<=>(Point const &, Point const &) = default;
};

// Porządek liniowy inny niż naturalny: najpierw ostatnia cyfra, potem liczba.
struct ByLastDigit {
  bool operator()(int a, int b) const {
    return std::pair(a % 10, a) < std::pair(b % 10, b);
  }
};

} // namespace

// -----------------------------------------------------------------------------
//  Pusty stos
// -----------------------------------------------------------------------------
TEST_CASE("Nowy stos jest pusty, operacje na nim zgłaszają std::invalid_argument") {
  IntStack s;
  check_empty_and_usable(s, "stack<int,int>");
  KStack k;
  check_empty_and_usable(k, "stack<Key,Value,KeyLess>");
}

TEST_CASE("Pusty stos const: size, count, front, front(k), cbegin/cend") {
  IntStack const s;
  CHECK_EQ(s.size(), 0u);
  CHECK_EQ(s.count(5), 0u);
  CHECK(s.cbegin() == s.cend());
  CHECK_THROWS_AS(s.front(), std::invalid_argument);
  CHECK_THROWS_AS(s.front(5), std::invalid_argument);
}

// -----------------------------------------------------------------------------
//  push / front / pop
// -----------------------------------------------------------------------------
TEST_CASE("push / front / pop działają w porządku LIFO") {
  IntStack s;
  for (int i = 0; i < 10; ++i) {
    s.push(i % 3, 100 + i);
    CHECK_EQ(s.size(), static_cast<std::size_t>(i + 1));
    CHECK_EQ(s.front().first, i % 3);
    CHECK_EQ(s.front().second, 100 + i);
  }
  for (int i = 9; i >= 0; --i) {
    CHECK_EQ(std::as_const(s).front().first, i % 3);
    CHECK_EQ(std::as_const(s).front().second, 100 + i);
    s.pop();
    CHECK_EQ(s.size(), static_cast<std::size_t>(i));
  }
  CHECK_THROWS_AS(s.pop(), std::invalid_argument);
}

TEST_CASE("front() pozwala modyfikować wartość wierzchołka (i tylko ją)") {
  IntStack s;
  s.push(1, 10);
  s.push(2, 20);
  s.push(1, 30);
  auto p = s.front();
  CHECK_EQ(p.first, 1);
  CHECK_EQ(p.second, 30);
  p.second = 31;
  CHECK_EQ(s.front().second, 31);
  CHECK_EQ(std::as_const(s).front().second, 31);
  CHECK_EQ(s.front(1), 31);
  s.pop();
  CHECK_EQ(s.front().second, 20);
  CHECK_EQ(s.front(1), 10);
}

TEST_CASE("front() i front() const zwracają referencje do tych samych obiektów") {
  KStack s;
  s.push(Key(1), Value(10));
  s.push(Key(2), Value(20));
  auto p = s.front();
  auto q = std::as_const(s).front();
  CHECK(&p.first == &q.first);
  CHECK(&p.second == &q.second);
  CHECK(&s.front(Key(2)) == &p.second);
  Key const two(2);
  CHECK(&std::as_const(s).front(two) == &p.second);
}

TEST_CASE("Element na wierzchołku ma klucz ostatnio wstawionego elementu") {
  IntStack s;
  s.push(5, 50);
  s.push(3, 30);
  s.push(5, 51);
  CHECK_EQ(s.front().first, 5);
  CHECK_EQ(s.front().second, 51);
  s.pop();
  CHECK_EQ(s.front().first, 3);
  s.pop();
  CHECK_EQ(s.front().first, 5);
  CHECK_EQ(s.front().second, 50);
}

// -----------------------------------------------------------------------------
//  pop(k), front(k), count(k)
// -----------------------------------------------------------------------------
TEST_CASE("pop(k) usuwa element o kluczu k najbliższy wierzchołkowi") {
  KStack s;
  Model m;
  tst::fill(s, m, {{1, 10}, {2, 20}, {1, 11}, {3, 30}, {1, 12}, {2, 21}});

  s.pop(Key(1));
  m.pop(1);
  CHECK_MATCHES(s, m, 0, 4);

  s.pop(Key(2)); // usuwa wierzchołek
  m.pop(2);
  CHECK_MATCHES(s, m, 0, 4);

  s.pop(Key(1));
  m.pop(1);
  CHECK_MATCHES(s, m, 0, 4);

  s.pop(Key(2)); // ostatnie wystąpienie klucza 2
  m.pop(2);
  CHECK_MATCHES(s, m, 0, 4);
  CHECK_EQ(s.count(Key(2)), 0u);
  CHECK_THROWS_AS(s.pop(Key(2)), std::invalid_argument);
  CHECK_MATCHES(s, m, 0, 4);
}

TEST_CASE("pop(k) dla nieobecnego klucza zgłasza invalid_argument i nie zmienia stosu") {
  KStack s;
  Model m;
  tst::fill(s, m, {{1, 10}, {3, 30}, {5, 50}});
  for (int k : {0, 2, 4, 6, -1}) {
    CHECK_THROWS_AS(s.pop(Key(k)), std::invalid_argument);
    CHECK_MATCHES(s, m, -1, 6);
  }
}

TEST_CASE("front(k) zwraca wartość elementu o kluczu k najbliższego wierzchołkowi") {
  IntStack s;
  s.push(1, 10);
  s.push(2, 20);
  s.push(1, 11);
  s.push(3, 30);
  CHECK_EQ(s.front(1), 11);
  CHECK_EQ(s.front(2), 20);
  CHECK_EQ(s.front(3), 30);
  CHECK_EQ(std::as_const(s).front(1), 11);
  CHECK_EQ(std::as_const(s).front(2), 20);
  CHECK_THROWS_AS(s.front(4), std::invalid_argument);
  CHECK_THROWS_AS(std::as_const(s).front(4), std::invalid_argument);
  s.pop(1);
  CHECK_EQ(s.front(1), 10);
}

TEST_CASE("front(k): modyfikacja przez referencję zmienia dokładnie jeden element") {
  KStack s;
  Model m;
  tst::fill(s, m, {{1, 10}, {2, 20}, {1, 11}, {2, 21}, {3, 30}});
  s.front(Key(1)).set(111);
  m.set_value_at(m.index_of(1), 111);
  CHECK_MATCHES(s, m, 0, 4);
  s.front(Key(2)).set(222);
  m.set_value_at(m.index_of(2), 222);
  CHECK_MATCHES(s, m, 0, 4);
  s.pop(Key(1));
  m.pop(1);
  CHECK_MATCHES(s, m, 0, 4); // teraz front(1) to element z wartością 10
  CHECK_EQ(s.front(Key(1)).get(), 10);
}

TEST_CASE("count(k) liczy wystąpienia i jest aktualizowane po każdej operacji") {
  IntStack s;
  CHECK_EQ(s.count(7), 0u);
  for (int i = 1; i <= 5; ++i) {
    s.push(7, i);
    s.push(8, i);
    CHECK_EQ(s.count(7), static_cast<std::size_t>(i));
    CHECK_EQ(s.count(8), static_cast<std::size_t>(i));
  }
  s.pop(); // zdejmuje (8,5)
  CHECK_EQ(s.count(8), 4u);
  CHECK_EQ(s.count(7), 5u);
  s.pop(7);
  CHECK_EQ(s.count(7), 4u);
  CHECK_EQ(s.count(9), 0u);
  CHECK_EQ(s.size(), 8u);
}

TEST_CASE("Ten sam klucz wielokrotnie, przeplatany z innymi kluczami") {
  KStack s;
  Model m;
  for (int i = 0; i < 50; ++i) {
    int const k = (i * 7) % 5;
    s.push(Key(k), Value(i));
    m.push(k, i);
  }
  CHECK_MATCHES(s, m, -1, 6);
  for (int k : {3, 3, 0, 4, 1, 1, 1, 2, 3}) {
    s.pop(Key(k));
    m.pop(k);
  }
  CHECK_MATCHES(s, m, -1, 6);
  while (m.size() > 3) {
    s.pop();
    m.pop();
  }
  CHECK_MATCHES(s, m, -1, 6);
}

// -----------------------------------------------------------------------------
//  size, clear
// -----------------------------------------------------------------------------
TEST_CASE("clear() usuwa wszystkie elementy, a stos nadaje się do dalszego użycia") {
  KStack s;
  for (int i = 0; i < 20; ++i)
    s.push(Key(i % 4), Value(i));
  s.clear();
  check_empty_and_usable(s, "po clear()");
  s.clear();
  s.clear(); // wielokrotne clear() na pustym stosie
  CHECK_EQ(s.size(), 0u);
  Model m;
  tst::fill(s, m, {{3, 1}, {2, 2}, {3, 3}});
  CHECK_MATCHES(s, m, 0, 4);
}

TEST_CASE("Zdjęcie wszystkich elementów zostawia pusty, w pełni używalny stos") {
  KStack s;
  for (int i = 0; i < 10; ++i)
    s.push(Key(i % 3), Value(i));
  while (s.size() > 0)
    s.pop();
  check_empty_and_usable(s, "po zdjęciu wszystkich elementów");

  for (int i = 0; i < 6; ++i)
    s.push(Key(i % 2), Value(i));
  for (int i = 0; i < 3; ++i) {
    s.pop(Key(0));
    s.pop(Key(1));
  }
  check_empty_and_usable(s, "po pop(k) wszystkich elementów");
}

// -----------------------------------------------------------------------------
//  Komparatory
// -----------------------------------------------------------------------------
TEST_CASE("Komparator std::greater: kolejność iteracji i dopasowanie kluczy") {
  cxx::stack<Key, Value, KeyGreater> s;
  Model m(/*descending_keys=*/true);
  tst::fill(s, m, {{2, 1}, {4, 2}, {1, 3}, {3, 4}, {2, 5}, {4, 6}});
  CHECK_MATCHES(s, m, 0, 5);
  s.pop(Key(4));
  m.pop(4);
  s.pop(Key(1));
  m.pop(1);
  CHECK_MATCHES(s, m, 0, 5);
}

TEST_CASE("Własny komparator definiujący porządek inny niż operator<") {
  cxx::stack<int, int, ByLastDigit> s;
  for (int k : {21, 13, 5, 30, 11, 21, 3})
    s.push(k, k * 10);
  std::vector<int> keys;
  for (auto it = s.cbegin(); it != s.cend(); ++it)
    keys.push_back(*it);
  CHECK((keys == std::vector<int>{30, 11, 21, 3, 13, 5}));
  CHECK_EQ(s.count(21), 2u);
  CHECK_EQ(s.front(21), 210);
  s.pop(21);
  CHECK_EQ(s.count(21), 1u);
  CHECK_EQ(s.front().first, 3);
}

TEST_CASE("Komparator będący typem lambdy") {
  using Desc = decltype([](int a, int b) { return a > b; });
  cxx::stack<int, char, Desc> s;
  s.push(1, 'a');
  s.push(3, 'b');
  s.push(2, 'c');
  s.push(3, 'd');
  std::vector<int> keys;
  for (auto it = s.cbegin(); it != s.cend(); ++it)
    keys.push_back(*it);
  CHECK((keys == std::vector<int>{3, 2, 1}));
  CHECK_EQ(s.front(3), 'd');
}

// -----------------------------------------------------------------------------
//  Różne typy kluczy i wartości
// -----------------------------------------------------------------------------
TEST_CASE("std::string jako klucz i wartość; push z literałów (konwersje)") {
  cxx::stack<std::string, std::string> s;
  s.push("beta", "b1");
  s.push("alfa", "a1");
  s.push("beta", "b2");
  s.push(std::string("gamma"), std::string("g1"));
  CHECK_EQ(s.size(), 4u);
  CHECK_EQ(s.count("beta"), 2u);
  CHECK_EQ(s.front().first, std::string("gamma"));
  CHECK_EQ(s.front("beta"), std::string("b2"));
  std::vector<std::string> keys;
  for (auto it = s.cbegin(); it != s.cend(); ++it)
    keys.push_back(*it);
  CHECK((keys == std::vector<std::string>{"alfa", "beta", "gamma"}));
  auto it = s.cbegin();
  CHECK_EQ(it->size(), 4u); // operator-> na kluczu
  s.front("alfa") += "!";
  CHECK_EQ(s.front("alfa"), std::string("a1!"));
  s.pop("beta");
  CHECK_EQ(s.front("beta"), std::string("b1"));
}

TEST_CASE("Wartość bez konstruktora domyślnego i bez przypisania (Value)") {
  KStack s;
  s.push(Key(1), Value(5));
  s.push(Key(2), Value(6));
  s.front().second.set(60);
  s.front(Key(1)).set(50);
  CHECK_EQ(std::as_const(s).front().second.get(), 60);
  Key const one(1);
  CHECK_EQ(std::as_const(s).front(one).get(), 50);
  s.pop(Key(2));
  CHECK_EQ(s.front().second.get(), 50);
}

TEST_CASE("Duże wartości: std::vector<int> jako wartość") {
  cxx::stack<int, std::vector<int>> s;
  s.push(1, std::vector<int>(1000, 7));
  s.push(2, std::vector<int>(500, 8));
  s.front(1).push_back(9);
  CHECK_EQ(s.front(1).size(), 1001u);
  CHECK_EQ(s.front(1).back(), 9);
  CHECK_EQ(s.front().second.size(), 500u);
  s.pop();
  CHECK_EQ(s.front().second.size(), 1001u);
}

TEST_CASE("Klucz będący strukturą z operatorem <=> (bez std::hash)") {
  cxx::stack<Point, int> s;
  s.push(Point{1, 2}, 1);
  s.push(Point{0, 5}, 2);
  s.push(Point{1, 2}, 3);
  CHECK_EQ(s.count(Point{1, 2}), 2u);
  CHECK_EQ(s.front(Point{1, 2}), 3);
  auto it = s.cbegin();
  CHECK_EQ(it->x, 0);
  CHECK_EQ(it->y, 5);
  ++it;
  CHECK_EQ((*it).x, 1);
  CHECK_EQ(it->y, 2);
  ++it;
  CHECK(it == s.cend());
}

TEST_CASE("Stos jako wartość innego stosu (V = cxx::stack)") {
  using Inner = cxx::stack<int, int>;
  cxx::stack<int, Inner> outer;
  Inner a;
  a.push(1, 1);
  outer.push(10, a);
  a.push(2, 2); // nie może wpłynąć na kopię w outer
  outer.push(20, a);
  CHECK_EQ(outer.front(10).size(), 1u);
  CHECK_EQ(outer.front(20).size(), 2u);
  outer.front(10).push(3, 3);
  CHECK_EQ(outer.front(10).size(), 2u);
  CHECK_EQ(a.size(), 2u);
  CHECK_EQ(a.count(3), 0u);
}

TEST_CASE("Klucze typu size_t z komparatorem std::greater i wartości double") {
  cxx::stack<std::size_t, double, std::greater<std::size_t>> s;
  s.push(2, 0.125);
  s.push(4, 0.25);
  s.push(1, 0.5);
  s.push(3, 0.75);
  s.push(2, 0.375);
  std::size_t expected = 4;
  for (auto it = s.cbegin(), end = s.cend(); it != end; ++it, --expected)
    CHECK_EQ(*it, expected);
  CHECK_EQ(expected, 0u);
  CHECK_EQ(s.front(2), 0.375);
}

// -----------------------------------------------------------------------------
//  Kopiowanie, przypisanie, przenoszenie, swap
// -----------------------------------------------------------------------------
TEST_CASE("Konstruktor kopiujący: ta sama zawartość, kopie niezależne") {
  KStack s;
  Model m;
  tst::fill(s, m, {{1, 1}, {2, 2}, {1, 3}});
  KStack t(s);
  CHECK_MATCHES(t, m, 0, 3);
  t.push(Key(3), Value(4));
  t.front(Key(1)).set(30);
  CHECK_MATCHES(s, m, 0, 3); // oryginał bez zmian
  s.pop();
  m.pop();
  CHECK_MATCHES(s, m, 0, 3);
  CHECK_EQ(t.size(), 4u);
  CHECK_EQ(t.front(Key(1)).get(), 30);
}

TEST_CASE("Przypisanie: ta sama zawartość, niezależność, zwraca *this, a = b = c") {
  KStack a;
  KStack b;
  KStack c;
  Model m;
  tst::fill(c, m, {{5, 50}, {6, 60}});
  a.push(Key(9), Value(90));
  KStack &ref = (a = c);
  CHECK(&ref == &a);
  CHECK_MATCHES(a, m, 4, 9);
  a = b = c;
  CHECK_MATCHES(a, m, 4, 9);
  CHECK_MATCHES(b, m, 4, 9);
  b.pop();
  a.push(Key(7), Value(70));
  CHECK_MATCHES(c, m, 4, 9);
  CHECK_EQ(b.size(), 1u);
  CHECK_EQ(a.size(), 3u);
}

TEST_CASE("Przypisanie stosu pustego do niepustego i odwrotnie") {
  KStack a;
  KStack empty;
  a.push(Key(1), Value(1));
  a = empty;
  check_empty_and_usable(a, "po przypisaniu pustego stosu");
  KStack b;
  b.push(Key(2), Value(2));
  empty = b;
  CHECK_EQ(empty.size(), 1u);
  CHECK_EQ(empty.front().first.get(), 2);
}

TEST_CASE("Samoprzypisanie (kopiujące i przenoszące) nie psuje stosu") {
  KStack s;
  Model m;
  tst::fill(s, m, {{1, 1}, {2, 2}, {1, 3}});
  KStack &alias = s;
  s = alias;
  CHECK_MATCHES(s, m, 0, 3);
  s = std::move(alias);
  CHECK_MATCHES(s, m, 0, 3);
  // Samoprzypisanie stosu, który udostępnił referencję przez front().
  s.front().second.set(33);
  m.set_value_at(m.size() - 1, 33);
  s = alias;
  CHECK_MATCHES(s, m, 0, 3);
}

TEST_CASE("Konstruktor przenoszący: cel przejmuje zawartość, źródło puste i używalne") {
  KStack s;
  Model m;
  tst::fill(s, m, {{1, 1}, {2, 2}, {3, 3}});
  KStack t(std::move(s));
  CHECK_MATCHES(t, m, 0, 4);
  check_empty_and_usable(s, "stos po przeniesieniu (konstruktor)");
  // Przeniesiony stos można kopiować, przypisywać, czyścić, przenosić.
  KStack u(s);
  CHECK_EQ(u.size(), 0u);
  s.clear();
  s = t;
  CHECK_MATCHES(s, m, 0, 4);
  KStack v(std::move(u));
  CHECK_EQ(v.size(), 0u);
}

TEST_CASE("Przypisanie przenoszące: cel przejmuje zawartość, źródło puste i używalne") {
  KStack s;
  KStack t;
  Model m;
  tst::fill(s, m, {{4, 4}, {5, 5}});
  t.push(Key(9), Value(9));
  t = std::move(s);
  CHECK_MATCHES(t, m, 3, 9);
  check_empty_and_usable(s, "stos po przypisaniu przenoszącym");
}

TEST_CASE("Przeniesienie ze stosu współdzielącego dane nie wpływa na drugą kopię") {
  KStack s;
  Model m;
  tst::fill(s, m, {{1, 10}, {2, 20}});
  KStack t(s);
  KStack u(std::move(s));
  CHECK_MATCHES(t, m, 0, 3);
  CHECK_MATCHES(u, m, 0, 3);
  u.push(Key(3), Value(30));
  CHECK_MATCHES(t, m, 0, 3);
  CHECK_EQ(s.size(), 0u);
}

TEST_CASE("swap (using std::swap; swap(a, b)) wymienia zawartości") {
  KStack a;
  KStack b;
  Model ma;
  Model mb;
  tst::fill(a, ma, {{1, 1}, {2, 2}});
  tst::fill(b, mb, {{7, 7}});
  using std::swap;
  swap(a, b);
  CHECK_MATCHES(a, mb, 0, 8);
  CHECK_MATCHES(b, ma, 0, 8);
  KStack empty;
  swap(a, empty);
  CHECK_EQ(a.size(), 0u);
  CHECK_MATCHES(empty, mb, 0, 8);
}

// -----------------------------------------------------------------------------
//  Przykład z treści, odtworzony z dokładnymi komunikatami
// -----------------------------------------------------------------------------
TEST_CASE("Przykład z treści zadania (stack_example.cpp) – bez części wydajnościowej") {
  cxx::stack<std::size_t, double, std::greater<std::size_t>> stack0;
  stack0.push(2, 0.125);
  stack0.push(4, 0.25);
  stack0.push(1, 0.5);
  stack0.push(3, 0.75);
  stack0.push(2, 0.375);
  std::size_t n = 4;
  for (auto it = stack0.cbegin(), end = stack0.cend(); it != end; ++it, --n)
    CHECK_EQ(*it, n);

  cxx::stack<int, int> stack1;
  stack1.push(3, 10);
  stack1.push(1, 11);
  stack1.push(2, 12);
  int &ref1 = stack1.front().second;
  cxx::stack<int, int> stack2(stack1); // pełna kopia
  cxx::stack<int, int> stack3;
  stack3 = stack2; // bez kopii
  CHECK_EQ(stack1.front().first, 2);
  CHECK_EQ(stack1.front().second, 12);
  ref1 = 20;
  CHECK_EQ(stack1.front().first, 2);
  CHECK_EQ(stack1.front().second, 20);
  CHECK_EQ(std::as_const(stack2).front().first, 2);
  CHECK_EQ(std::as_const(stack2).front().second, 12);
  CHECK_EQ(std::as_const(stack3).front().first, 2);
  CHECK_EQ(std::as_const(stack3).front().second, 12);

  stack2.pop();
  CHECK_EQ(stack2.size(), 2u);
  CHECK_EQ(stack2.count(1), 1u);
  CHECK_EQ(stack2.count(2), 0u);
  CHECK_EQ(stack2.count(3), 1u);
  CHECK_EQ(stack3.size(), 3u);
  CHECK_EQ(stack3.count(1), 1u);
  CHECK_EQ(stack3.count(2), 1u);
  CHECK_EQ(stack3.count(3), 1u);

  stack3.pop(1);
  CHECK_EQ(stack3.size(), 2u);
  CHECK_EQ(stack3.count(1), 0u);
  CHECK_EQ(stack3.count(2), 1u);
  CHECK_EQ(stack3.count(3), 1u);

  stack1.clear();
  CHECK_EQ(stack1.size(), 0u);
  CHECK_EQ(stack1.count(3), 0u);
  CHECK_THROWS_AS(stack1.pop(), std::invalid_argument);

  stack1.push(7, 1);
  stack1.push(7, 2);
  stack1.push(8, 3);
  stack1.push(8, 4);
  int k = 7;
  for (auto it = stack1.cbegin(); it != stack1.cend(); ++it, ++k)
    CHECK_EQ(*it, k);
  CHECK_EQ(k, 9);

  int const seven = 7;
  int &ref2 = stack1.front(seven);
  CHECK_EQ(stack1.front(7), 2);
  ref2 = 33;
  CHECK_EQ(stack1.front(7), 33);
  stack1.pop(7);
  CHECK_EQ(stack1.front(7), 1);

  cxx::stack<int, int> const stack4 = stack2;
  std::pair<int const &, int const &> p = stack4.front();
  int const three = 3;
  int const &r = stack4.front(three);
  CHECK(p.first == 1 && p.second == 11 && r == 10);

  using std::swap;
  swap(stack1, stack3);
  CHECK_EQ(stack1.size(), 2u);
  CHECK_EQ(stack3.size(), 3u);
  CHECK_EQ(stack3.front(7), 1);
}

// -----------------------------------------------------------------------------
//  Aliasowanie argumentów z zawartością stosu
// -----------------------------------------------------------------------------
TEST_CASE("push z argumentami będącymi referencjami do elementów tego samego stosu") {
  KStack s;
  s.push(Key(1), Value(10));
  s.push(Key(2), Value(20));
  {
    auto top = std::as_const(s).front();
    s.push(top.first, top.second); // stos niewspółdzielony
  }
  CHECK_EQ(s.size(), 3u);
  CHECK_EQ(s.count(Key(2)), 2u);
  KStack t(s);
  {
    auto top = std::as_const(s).front();
    s.push(top.first, top.second); // stos współdzielony – kopiowanie danych
  }
  CHECK_EQ(s.count(Key(2)), 3u);
  CHECK_EQ(t.count(Key(2)), 2u);
  s.push(*s.cbegin(), Value(5)); // klucz z iteratora
  CHECK_EQ(s.count(Key(1)), 2u);
  CHECK_EQ(s.front().second.get(), 5);
}

STRICT_TEST_CASE("pop(k)/front(k)/count(k) z k będącym referencją do klucza w stosie") {
  // Usunięcie ostatniego wystąpienia klucza niszczy przechowywany klucz, do
  // którego odnosi się argument – implementacja nie może go potem używać.
  KStack s;
  s.push(Key(1), Value(10));
  s.push(Key(2), Value(20));
  s.push(Key(2), Value(21));
  CHECK_EQ(s.count(*s.cbegin()), 1u);
  CHECK_EQ(s.front(std::as_const(s).front().first).get(), 21);
  s.pop(std::as_const(s).front().first); // klucz 2 – zostaje jedno wystąpienie
  CHECK_EQ(s.count(Key(2)), 1u);
  s.pop(std::as_const(s).front().first); // ostatnie wystąpienie klucza 2
  CHECK_EQ(s.count(Key(2)), 0u);
  CHECK_EQ(s.size(), 1u);
  s.pop(*s.cbegin()); // ostatnie wystąpienie klucza 1
  CHECK_EQ(s.size(), 0u);
}
