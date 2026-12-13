// =============================================================================
//  Grupa 4: KOPIOWANIE PRZY MODYFIKOWANIU (copy on write).
//
//  Wymagania (cytaty z treści i forum):
//   * „gdy tworzymy kopię obiektu [...] współdzieli ona wszystkie wewnętrzne
//     zasoby [...] z obiektem źródłowym. Taki stan trwa do momentu, w którym
//     jedna z kopii musi zostać zmodyfikowana. Wtedy modyfikowany obiekt
//     tworzy własną kopię zasobów, na których wykonuje modyfikację.”
//   * Przykład: „int &ref1 = stack1.front().second;
//                stack<int, int> stack2(stack1); // Wykonuje się pełna kopia.
//                stack3 = stack2;                // Nie wykonuje się kopia.”
//   * Forum: „Tylko metody front w wersji nie-const wykonują kopię
//     współdzielonych zasobów. Metody front w wersji const nie kopiują
//     współdzielonych zasobów.”
//   * „Obiekt klasy stack powinien przechowywać tylko po jednej kopii
//     wstawionych kluczy i wartości.”
//   * Ocena jakości: „nieefektywną implementację kopiowania przy modyfikowaniu,
//     np. niepotrzebne lub zbyt częste kopiowanie”.
//
//  Kopiowanie wykrywamy licznikami konstruktorów kopiujących Key/Value oraz
//  licznikami żyjących obiektów, a współdzielenie – po adresach obiektów
//  zwracanych przez metody const.
// =============================================================================
#include "stack.h"

#include "common/helpers.h"

#include <cstddef>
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

constexpr int kElements = 40; // n
constexpr int kKeys = 7;      // liczba różnych kluczy

KStack make_stack(Model *model = nullptr, int elements = kElements,
                  int keys = kKeys) {
  KStack s;
  for (int i = 0; i < elements; ++i) {
    s.push(Key(i % keys), Value(i));
    if (model != nullptr)
      model->push(i % keys, i);
  }
  return s;
}

// Czy dwa stosy korzystają z tych samych danych (wszystkie adresy równe).
bool fully_shared(KStack const &a, KStack const &b) {
  return a.size() > 0 && tst::identity_of(a) == tst::identity_of(b);
}

// Czy dwa stosy mają całkowicie rozłączne obiekty kluczy i wartości.
bool fully_separate(KStack const &a, KStack const &b) {
  tst::Identity const ia = tst::identity_of(a);
  tst::Identity const ib = tst::identity_of(b);
  for (void const *pa : ia.keys)
    for (void const *pb : ib.keys)
      if (pa == pb)
        return false;
  return ia.top_value != ib.top_value || ia.top_value == nullptr;
}

#define CHECK_NO_COPIES(what)                                                  \
  CHECK_MSG(key_counters.copies == 0 && value_counters.copies == 0,            \
            "%s: skopiowano %ld kluczy i %ld wartości, a nie powinno być "     \
            "żadnej kopii",                                                    \
            what, key_counters.copies, value_counters.copies)

#define CHECK_NO_COPIES_STRICT(what)                                           \
  CHECK_STRICT(key_counters.copies == 0 && value_counters.copies == 0,         \
               "%s: skopiowano %ld kluczy i %ld wartości – niepotrzebne "      \
               "kopiowanie",                                                   \
               what, key_counters.copies, value_counters.copies)

} // namespace

// -----------------------------------------------------------------------------
//  Kopiowanie bez kopiowania elementów
// -----------------------------------------------------------------------------
TEST_CASE("Konstruktor kopiujący współdzieli dane: zero kopii kluczy i wartości") {
  KStack s = make_stack();
  tst::reset_op_counters();
  long const allocs_before = alloc_counters.total;
  KStack t(s);
  long const allocs = alloc_counters.total - allocs_before;
  CHECK_NO_COPIES("konstruktor kopiujący");
  CHECK_EQ(value_counters.live, kElements);
  CHECK_EQ(key_counters.live, kKeys);
  CHECK_MSG(fully_shared(s, t), "kopia nie współdzieli danych z oryginałem");
  if (allocs != 0)
    NOTE("konstruktor kopiujący wykonał %ld alokacji – przy współdzieleniu "
         "wystarczy skopiować wskaźnik",
         allocs);
}

TEST_CASE("Przypisanie współdzieli dane: zero kopii, stara zawartość zwolniona") {
  KStack s = make_stack();
  KStack t = make_stack(nullptr, 10, 3);
  CHECK_EQ(value_counters.live, kElements + 10);
  tst::reset_op_counters();
  t = s;
  CHECK_NO_COPIES("przypisanie");
  CHECK_EQ(value_counters.live, kElements);
  CHECK_EQ(key_counters.live, kKeys);
  CHECK_MSG(fully_shared(s, t), "przypisany stos nie współdzieli danych");
}

TEST_CASE("Przeniesienie i swap nie kopiują elementów") {
  KStack s = make_stack();
  KStack t = make_stack(nullptr, 5, 2);
  tst::reset_op_counters();
  KStack u(std::move(s));
  CHECK_NO_COPIES("konstruktor przenoszący");
  t = std::move(u);
  CHECK_NO_COPIES("przypisanie przenoszące");
  using std::swap;
  swap(s, t);
  CHECK_NO_COPIES("swap");
  CHECK_EQ(s.size(), static_cast<std::size_t>(kElements));
  CHECK_EQ(value_counters.live, kElements);
}

TEST_CASE("100 000 kopii w wektorze współdzieli jedne dane") {
  KStack s = make_stack();
  tst::reset_op_counters();
  {
    std::vector<KStack> copies;
    for (int i = 0; i < 100000; ++i) {
      copies.push_back(s);
      if (value_counters.copies != 0)
        break; // brak współdzielenia – 100 000 pełnych kopii zajęłoby dużo pamięci
    }
    CHECK_NO_COPIES("kopiowanie do wektora");
    CHECK_EQ(value_counters.live, kElements);
    CHECK_MSG(fully_shared(copies.front(), copies.back()),
              "kopie w wektorze nie współdzielą danych");
  }
  CHECK_EQ(value_counters.live, kElements);
  CHECK_EQ(s.size(), static_cast<std::size_t>(kElements));
}

TEST_CASE("Operacje const na współdzielonym stosie nie kopiują danych") {
  KStack s = make_stack();
  KStack t(s);
  tst::reset_op_counters();
  KStack const &ct = t;
  long sum = static_cast<long>(ct.size());
  for (int k = 0; k < kKeys + 2; ++k) {
    Key const key(k);
    sum += static_cast<long>(ct.count(key));
    if (ct.count(key) > 0)
      sum += ct.front(key).get();
  }
  sum += ct.front().second.get() + ct.front().first.get();
  for (auto it = ct.cbegin(); it != ct.cend(); ++it)
    sum += it->get();
  CHECK(sum > 0);
  CHECK_NO_COPIES("operacje const");
  CHECK_MSG(fully_shared(s, t), "operacje const przerwały współdzielenie");
}

// -----------------------------------------------------------------------------
//  Modyfikacja kopii
// -----------------------------------------------------------------------------
TEST_CASE("push na współdzielonym stosie kopiuje dane dokładnie raz") {
  Model m;
  KStack s = make_stack(&m);
  KStack t(s);
  tst::reset_op_counters();
  t.push(Key(100), Value(100));
  CHECK_EQ(value_counters.live, 2 * kElements + 1);
  CHECK_EQ(key_counters.live, 2 * kKeys + 1);
  CHECK_MSG(value_counters.copies >= kElements + 1,
            "po push na współdzielonym stosie skopiowano tylko %ld wartości",
            value_counters.copies);
  CHECK_MATCHES(s, m, 0, kKeys); // oryginał bez zmian
  CHECK_MSG(fully_separate(s, t),
            "po rozdzieleniu stosy nadal mają wspólne obiekty kluczy/wartości");

  tst::reset_op_counters();
  t.push(Key(101), Value(101));
  CHECK_MSG(value_counters.copies < kElements,
            "kolejny push ponownie skopiował dane (%ld kopii wartości)",
            value_counters.copies);
  CHECK_EQ(value_counters.live, 2 * kElements + 2);
  CHECK_EQ(t.size(), static_cast<std::size_t>(kElements + 2));
}

TEST_CASE("pop() na współdzielonym stosie kopiuje dane, oryginał bez zmian") {
  Model m;
  KStack s = make_stack(&m);
  KStack t(s);
  tst::reset_op_counters();
  t.pop();
  CHECK_EQ(value_counters.live, 2 * kElements - 1);
  CHECK_MATCHES(s, m, 0, kKeys);
  Model mt = m;
  mt.pop();
  CHECK_MATCHES(t, mt, 0, kKeys);
  CHECK_MSG(fully_separate(s, t), "po pop() stosy nadal współdzielą obiekty");
}

TEST_CASE("pop(k) na współdzielonym stosie kopiuje dane, oryginał bez zmian") {
  Model m;
  KStack s = make_stack(&m);
  KStack t(s);
  t.pop(Key(3));
  CHECK_EQ(value_counters.live, 2 * kElements - 1);
  CHECK_MATCHES(s, m, 0, kKeys);
  Model mt = m;
  mt.pop(3);
  CHECK_MATCHES(t, mt, 0, kKeys);
}

TEST_CASE("front() nie-const na współdzielonym stosie kopiuje dane") {
  Model m;
  KStack s = make_stack(&m);
  KStack t(s);
  tst::reset_op_counters();
  auto top = t.front();
  CHECK_EQ(value_counters.live, 2 * kElements);
  CHECK_MSG(&top.second != &std::as_const(s).front().second,
            "front() nie-const zwrócił referencję do współdzielonej wartości");
  top.second.set(-1);
  CHECK_MATCHES(s, m, 0, kKeys); // modyfikacja nie przecieka do oryginału
  CHECK_EQ(std::as_const(t).front().second.get(), -1);
}

TEST_CASE("front(k) nie-const na współdzielonym stosie kopiuje dane") {
  Model m;
  KStack s = make_stack(&m);
  KStack t(s);
  Value &v = t.front(Key(2));
  CHECK_EQ(value_counters.live, 2 * kElements);
  Key const two(2);
  CHECK_MSG(&v != &std::as_const(s).front(two),
            "front(k) nie-const zwrócił referencję do współdzielonej wartości");
  v.set(-2);
  CHECK_MATCHES(s, m, 0, kKeys);
  CHECK_EQ(std::as_const(t).front(two).get(), -2);
}

TEST_CASE("front()/front(k) nie-const na niewspółdzielonym stosie nie kopiują") {
  KStack s = make_stack();
  tst::reset_op_counters();
  s.front().second.set(5);
  s.front(Key(1)).set(6);
  s.front().second.set(7);
  CHECK_NO_COPIES("front() nie-const na niewspółdzielonym stosie");
  CHECK_EQ(value_counters.live, kElements);
}

TEST_CASE("Modyfikacje kopii są niezależne (łańcuch pięciu kopii)") {
  Model m0;
  KStack s0 = make_stack(&m0, 12, 4);
  KStack s1(s0);
  KStack s2;
  s2 = s1;
  KStack s3(s2);
  KStack s4(s3);
  Model m1 = m0, m2 = m0, m3 = m0, m4 = m0;

  s1.push(Key(9), Value(90));
  m1.push(9, 90);
  s2.pop();
  m2.pop();
  s3.pop(Key(1));
  m3.pop(1);
  s4.front(Key(2)).set(222);
  m4.set_value_at(m4.index_of(2), 222);
  s0.front().second.set(-5);
  m0.set_value_at(m0.size() - 1, -5);

  CHECK_MATCHES(s0, m0, 0, 10);
  CHECK_MATCHES(s1, m1, 0, 10);
  CHECK_MATCHES(s2, m2, 0, 10);
  CHECK_MATCHES(s3, m3, 0, 10);
  CHECK_MATCHES(s4, m4, 0, 10);
}

TEST_CASE("Gdy jedna kopia się odłącza, pozostałe nadal współdzielą dane") {
  KStack s = make_stack();
  KStack t(s);
  KStack u(t);
  tst::reset_op_counters();
  t.push(Key(50), Value(50));
  CHECK_MSG(fully_shared(s, u), "s i u przestały współdzielić dane");
  CHECK_EQ(value_counters.live, 2 * kElements + 1);
}

TEST_CASE("Zniszczenie oryginału po rozdzieleniu nie psuje kopii") {
  Model m;
  KStack t;
  {
    KStack s = make_stack(&m, 15, 5);
    t = s;
    t.push(Key(7), Value(70));
    m.push(7, 70);
  }
  CHECK_MATCHES(t, m, 0, 8);
  CHECK_EQ(value_counters.live, 16);
  while (t.size() > 0)
    t.pop();
  CHECK_EQ(value_counters.live, 0);
}

TEST_CASE("Zniszczenie kopii współdzielącej nie zwalnia danych oryginału") {
  Model m;
  KStack s = make_stack(&m, 10, 3);
  {
    KStack t(s);
    KStack u;
    u = t;
  }
  CHECK_MATCHES(s, m, 0, 3);
  CHECK_EQ(value_counters.live, 10);
}

TEST_CASE("Kopie pustego stosu i stosu po przeniesieniu są niezależne") {
  KStack empty;
  KStack copy(empty);
  copy.push(Key(1), Value(1));
  CHECK_EQ(empty.size(), 0u);
  KStack source = make_stack(nullptr, 3, 2);
  KStack target(std::move(source));
  KStack copy_of_moved(source);
  copy_of_moved.push(Key(5), Value(5));
  CHECK_EQ(source.size(), 0u);
  CHECK_EQ(target.size(), 3u);
}

TEST_CASE("Samoprzypisanie współdzielonego stosu nie kopiuje danych") {
  KStack s = make_stack();
  KStack t(s);
  KStack &alias = s;
  tst::reset_op_counters();
  s = alias;
  CHECK_NO_COPIES("samoprzypisanie");
  CHECK_MSG(fully_shared(s, t), "samoprzypisanie przerwało współdzielenie");
}

// -----------------------------------------------------------------------------
//  Udostępnione referencje (front nie-const) a współdzielenie
// -----------------------------------------------------------------------------
TEST_CASE("Przykład z treści: po front() kopia jest pełna, a przypisanie z niej "
          "już nie kopiuje") {
  Model m;
  KStack s = make_stack(&m);
  Value &ref = s.front().second; // stos niewspółdzielony – bez kopii
  tst::reset_op_counters();
  KStack t(s); // „Wykonuje się pełna kopia.”
  CHECK_MSG(value_counters.copies >= kElements,
            "kopia stosu, który udostępnił referencję, nie jest pełna "
            "(skopiowano %ld wartości z %d)",
            value_counters.copies, kElements);
  CHECK_EQ(value_counters.live, 2 * kElements);
  CHECK_MSG(fully_separate(s, t), "pełna kopia współdzieli obiekty z oryginałem");

  tst::reset_op_counters();
  KStack u;
  u = t; // „Nie wykonuje się kopia.”
  CHECK_NO_COPIES("przypisanie z pełnej kopii");
  CHECK_MSG(fully_shared(t, u), "u i t powinny współdzielić dane");

  ref.set(999); // referencja nadal ważna i dotyczy tylko s
  CHECK_EQ(std::as_const(s).front().second.get(), 999);
  CHECK_MATCHES(t, m, 0, kKeys);
  CHECK_MATCHES(u, m, 0, kKeys);
}

TEST_CASE("Po front(k) nie-const kopia stosu jest pełna") {
  Model m;
  KStack s = make_stack(&m);
  Value &ref = s.front(Key(4));
  KStack t(s);
  CHECK_EQ(value_counters.live, 2 * kElements);
  ref.set(-44);
  CHECK_MATCHES(t, m, 0, kKeys);
  Key const four(4);
  CHECK_EQ(std::as_const(s).front(four).get(), -44);
}

TEST_CASE("Przypisanie ze stosu, który udostępnił referencję, wykonuje pełną kopię") {
  Model m;
  KStack s = make_stack(&m);
  auto top = s.front();
  KStack u = make_stack(nullptr, 3, 1);
  u = s;
  CHECK_EQ(value_counters.live, 2 * kElements);
  top.second.set(12345);
  CHECK_MATCHES(u, m, 0, kKeys);
}

TEST_CASE("Kilka udostępnionych referencji modyfikuje tylko oryginał, nie kopie") {
  Model m;
  KStack s = make_stack(&m);
  Value &a = s.front().second;
  Value &b = s.front(Key(0));
  Value &c = s.front(Key(5));
  KStack t(s);
  KStack u;
  u = s;
  a.set(-1);
  b.set(-2);
  c.set(-3);
  CHECK_MATCHES(t, m, 0, kKeys);
  CHECK_MATCHES(u, m, 0, kKeys);
  Model ms = m;
  ms.set_value_at(ms.size() - 1, -1);
  ms.set_value_at(ms.index_of(0), -2);
  ms.set_value_at(ms.index_of(5), -3);
  CHECK_MATCHES(s, ms, 0, kKeys);
}

TEST_CASE("front() nie-const na jednej z kopii nie wpływa na współdzielenie pozostałych") {
  Model m;
  KStack s = make_stack(&m);
  KStack t(s);
  Value &r = t.front().second; // t kopiuje dane i udostępnia referencję
  tst::reset_op_counters();
  KStack u(s); // s nie udostępnił referencji – współdzielenie
  CHECK_NO_COPIES("kopia stosu, który nie udostępnił referencji");
  r.set(-7);
  CHECK_MATCHES(s, m, 0, kKeys);
  CHECK_MATCHES(u, m, 0, kKeys);
}

TEST_CASE("Samoprzypisanie stosu, który udostępnił referencję, zachowuje zawartość") {
  Model m;
  KStack s = make_stack(&m, 6, 3);
  s.front().second.set(66);
  m.set_value_at(m.size() - 1, 66);
  KStack &alias = s;
  s = alias;
  CHECK_MATCHES(s, m, 0, 3);
}

STRICT_TEST_CASE("Po operacji modyfikującej stos znów współdzieli dane przy kopiowaniu") {
  // Operacja modyfikująca unieważnia referencje z front(), więc kolejne
  // kopiowanie nie musi już tworzyć pełnej kopii.
  KStack s = make_stack();
  s.front().second.set(1);
  s.push(Key(1), Value(1));
  tst::reset_op_counters();
  KStack t(s);
  CHECK_NO_COPIES_STRICT("kopia po push (referencje unieważnione)");

  KStack s2 = make_stack();
  s2.front(Key(3)).set(1);
  s2.pop();
  tst::reset_op_counters();
  KStack t2(s2);
  CHECK_NO_COPIES_STRICT("kopia po pop()");

  KStack s3 = make_stack();
  s3.front().second.set(1);
  s3.pop(Key(2));
  tst::reset_op_counters();
  KStack t3;
  t3 = s3;
  CHECK_NO_COPIES_STRICT("przypisanie po pop(k)");

  KStack s4 = make_stack();
  s4.front().second.set(1);
  s4.clear();
  s4.push(Key(1), Value(1));
  tst::reset_op_counters();
  KStack t4(s4);
  CHECK_NO_COPIES_STRICT("kopia po clear() i push");
}

STRICT_TEST_CASE("front() const i front(k) const nie blokują współdzielenia") {
  KStack s = make_stack();
  Key const key(2);
  (void)std::as_const(s).front();
  (void)std::as_const(s).front(key);
  tst::reset_op_counters();
  KStack t(s);
  CHECK_NO_COPIES_STRICT("kopia po front() const");
}

STRICT_TEST_CASE("Nieudane front(k) nie-const (brak klucza) nie blokuje współdzielenia") {
  KStack s = make_stack();
  CHECK_THROWS_AS(s.front(Key(1000)), std::invalid_argument);
  tst::reset_op_counters();
  KStack t(s);
  CHECK_NO_COPIES_STRICT("kopia po nieudanym front(k)");
}

STRICT_TEST_CASE("clear() na współdzielonym stosie niczego nie kopiuje") {
  Model m;
  KStack s = make_stack(&m);
  KStack t(s);
  tst::reset_op_counters();
  t.clear();
  CHECK_NO_COPIES_STRICT("clear() współdzielonego stosu");
  CHECK_EQ(t.size(), 0u);
  CHECK_MATCHES(s, m, 0, kKeys);
}

STRICT_TEST_CASE("Gdy drugi właściciel się odłączył lub zniknął, modyfikacja nie "
                 "kopiuje danych ponownie") {
  KStack s = make_stack();
  KStack t(s);
  t.push(Key(9), Value(9)); // t ma już własne dane – s jest jedynym właścicielem
  tst::reset_op_counters();
  s.push(Key(8), Value(8));
  // Sam push kopiuje jedną wartość (dopuszczamy kilka kopii tymczasowych);
  // ponowne skopiowanie całych danych to kElements kopii.
  CHECK_STRICT(value_counters.copies < kElements / 2,
               "push na stosie, który przestał być współdzielony, skopiował "
               "%ld wartości – ponownie skopiował wszystkie dane",
               value_counters.copies);

  {
    KStack u(s);
  } // u zniszczony – s znów jedynym właścicielem
  tst::reset_op_counters();
  s.pop();
  s.front().second.set(3);
  CHECK_NO_COPIES_STRICT("pop()/front() po zniszczeniu jedynej kopii");
}

TEST_CASE("pop(k) z nieobecnym kluczem na współdzielonym stosie nie odłącza danych") {
  // Nieudana operacja modyfikująca nie może unieważniać iteratorów, więc stos
  // musi dalej korzystać z tych samych (współdzielonych) danych.
  KStack s = make_stack();
  KStack t(s);
  tst::reset_op_counters();
  CHECK_THROWS_AS(t.pop(Key(1000)), std::invalid_argument);
  CHECK_MSG(fully_shared(s, t),
            "po nieudanym pop(k) stos przestał korzystać ze współdzielonych "
            "danych – iteratory zostały unieważnione");
  CHECK_NO_COPIES_STRICT("nieudane pop(k)");
}

TEST_CASE("pop() i front() na pustej kopii pustego stosu zgłaszają invalid_argument") {
  KStack s;
  KStack t(s);
  CHECK_THROWS_AS(t.pop(), std::invalid_argument);
  CHECK_THROWS_AS(t.front(), std::invalid_argument);
  CHECK_EQ(s.size(), 0u);
  CHECK_EQ(t.size(), 0u);
}
