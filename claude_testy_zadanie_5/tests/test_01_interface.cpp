// =============================================================================
//  Grupa 1: INTERFEJS – sygnatury, typy zwracane, const, noexcept, iterator.
//
//  Wszystkie sprawdzenia są wykonywane w czasie kompilacji (wyrażenia requires,
//  cechy typów), ale RAPORTOWANE w czasie wykonania – dzięki temu brak jednej
//  metody nie blokuje kompilacji całego pliku i widać listę wszystkich
//  problemów naraz.
//
//  Źródła wymagań (cytaty z treści):
//   * sygnatury: „stack(); stack(stack const &); stack(stack &&); ~stack();
//     stack & operator=(stack); void push(K const &, V const &); ...”;
//   * „Domyślną wartością C jest std::less<K>”;
//   * „Tam gdzie jest to możliwe i uzasadnione, należy opatrzyć metody
//     kwalifikatorami const i noexcept”, „konstruktor przenoszący
//     i destruktor nie powinny zgłaszać wyjątków”;
//   * „W wersji nie-const zwrócona para powinna umożliwiać modyfikowanie
//     wartości, ale nie klucza”;
//   * „Iterator musi spełniać koncept std::forward_iterator”, „za jego pomocą
//     nie wolno modyfikować stosu”, „Iteratory powinny udostępniać operatory
//     przypisania =, porównania == i !=, prefiksowy i postfiksowy ++ oraz
//     dostępu do wartości * i ->”.
// =============================================================================
#include "stack.h"

#include "common/helpers.h"

#include <concepts>
#include <cstddef>
#include <functional>
#include <iterator>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace {

using tst::Key;
using tst::KeyGreater;
using tst::KeyLess;
using tst::Value;

// -----------------------------------------------------------------------------
//  Detektory – wyrażenia requires nigdy nie przerywają kompilacji.
// -----------------------------------------------------------------------------

// Dokładne sygnatury (wskaźnik na metodę o typie podanym w treści).
template <typename S, typename K, typename V>
constexpr bool sig_push =
    requires { static_cast<void (S::*)(K const &, V const &)>(&S::push); };
template <typename S>
constexpr bool sig_pop = requires { static_cast<void (S::*)()>(&S::pop); };
template <typename S, typename K>
constexpr bool sig_pop_key =
    requires { static_cast<void (S::*)(K const &)>(&S::pop); };
template <typename S, typename K, typename V>
constexpr bool sig_front = requires {
  static_cast<std::pair<K const &, V &> (S::*)()>(&S::front);
};
template <typename S, typename K, typename V>
constexpr bool sig_front_const = requires {
  static_cast<std::pair<K const &, V const &> (S::*)() const>(&S::front);
};
template <typename S, typename K, typename V>
constexpr bool sig_front_key =
    requires { static_cast<V &(S::*)(K const &)>(&S::front); };
template <typename S, typename K, typename V>
constexpr bool sig_front_key_const =
    requires { static_cast<V const &(S::*)(K const &) const>(&S::front); };
template <typename S>
constexpr bool sig_size =
    requires { static_cast<std::size_t (S::*)() const>(&S::size); };
template <typename S, typename K>
constexpr bool sig_count =
    requires { static_cast<std::size_t (S::*)(K const &) const>(&S::count); };
template <typename S>
constexpr bool sig_clear = requires { static_cast<void (S::*)()>(&S::clear); };
template <typename S>
constexpr bool sig_assign = requires { static_cast<S &(S::*)(S)>(&S::operator=); };
template <typename S>
constexpr bool sig_cbegin = requires {
  typename S::const_iterator;
  static_cast<typename S::const_iterator (S::*)() const>(&S::cbegin);
};
template <typename S>
constexpr bool sig_cend = requires {
  typename S::const_iterator;
  static_cast<typename S::const_iterator (S::*)() const>(&S::cend);
};

// Wywołania na obiekcie const / nie-const.
template <typename S, typename K>
constexpr bool const_queries = requires(S const &s, K const &k) {
  { s.size() } -> std::same_as<std::size_t>;
  { s.count(k) } -> std::same_as<std::size_t>;
  s.front();
  s.front(k);
  s.cbegin();
  s.cend();
};
template <typename S, typename K, typename V>
constexpr bool const_allows_push =
    requires(S const &s, K const &k, V const &v) { s.push(k, v); };
template <typename S>
constexpr bool const_allows_pop = requires(S const &s) { s.pop(); };
template <typename S, typename K>
constexpr bool const_allows_pop_key = requires(S const &s, K const &k) {
  s.pop(k);
};
template <typename S>
constexpr bool const_allows_clear = requires(S const &s) { s.clear(); };

template <typename S, typename K, typename V>
constexpr bool front_types = requires(S &s, S const &cs, K const &k) {
  { s.front() } -> std::same_as<std::pair<K const &, V &>>;
  { cs.front() } -> std::same_as<std::pair<K const &, V const &>>;
  { s.front(k) } -> std::same_as<V &>;
  { cs.front(k) } -> std::same_as<V const &>;
};

template <typename S, typename K, typename V>
constexpr bool returns_void = requires(S &s, K const &k, V const &v) {
  { s.push(k, v) } -> std::same_as<void>;
  { s.pop() } -> std::same_as<void>;
  { s.pop(k) } -> std::same_as<void>;
  { s.clear() } -> std::same_as<void>;
};

template <typename S>
constexpr bool assign_returns_ref = requires(S &a, S const &b) {
  { a = b } -> std::same_as<S &>;
};

// noexcept.
template <typename S>
constexpr bool size_noexcept = requires(S const &s) {
  { s.size() } noexcept;
};
template <typename S>
constexpr bool clear_noexcept = requires(S &s) {
  { s.clear() } noexcept;
};
template <typename S>
constexpr bool cbegin_cend_noexcept = requires(S const &s) {
  { s.cbegin() } noexcept;
  { s.cend() } noexcept;
};
template <typename S, typename K, typename V>
constexpr bool push_noexcept = requires(S &s, K const &k, V const &v) {
  { s.push(k, v) } noexcept;
};
template <typename S>
constexpr bool pop_noexcept = requires(S &s) {
  { s.pop() } noexcept;
};
template <typename S, typename K>
constexpr bool pop_key_noexcept = requires(S &s, K const &k) {
  { s.pop(k) } noexcept;
};
template <typename S>
constexpr bool front_noexcept = requires(S &s) {
  { s.front() } noexcept;
};
template <typename S>
constexpr bool front_const_noexcept = requires(S const &s) {
  { s.front() } noexcept;
};
template <typename S, typename K>
constexpr bool front_key_noexcept = requires(S &s, K const &k) {
  { s.front(k) } noexcept;
};
template <typename S, typename K>
constexpr bool front_key_const_noexcept = requires(S const &s, K const &k) {
  { s.front(k) } noexcept;
};
template <typename S, typename K>
constexpr bool count_noexcept = requires(S const &s, K const &k) {
  { s.count(k) } noexcept;
};

// Iterator.
template <typename It>
constexpr bool iterator_ops_noexcept = requires(It &it, It const &a, It const &b) {
  { *a } noexcept;
  { ++it } noexcept;
  { a == b } noexcept;
};

template <typename It>
constexpr bool has_arrow = requires(It const &it) { it.operator->(); };

template <typename It, typename K>
constexpr bool arrow_returns_pointer = requires(It const &it) {
  { it.operator->() } -> std::convertible_to<K const *>;
};

template <typename It>
constexpr bool has_legacy_forward_category = requires {
  typename std::iterator_traits<It>::iterator_category;
  requires std::derived_from<typename std::iterator_traits<It>::iterator_category,
                             std::forward_iterator_tag>;
};

// -----------------------------------------------------------------------------
//  Właściwe sprawdzenia dla jednej konkretyzacji szablonu.
// -----------------------------------------------------------------------------
template <typename K, typename V, typename C> void check_signatures() {
  using S = cxx::stack<K, V, C>;
  CHECK_MSG((sig_push<S, K, V>), "brak metody: void push(K const &, V const &)");
  CHECK_MSG(sig_pop<S>, "brak metody: void pop()");
  CHECK_MSG((sig_pop_key<S, K>), "brak metody: void pop(K const &)");
  CHECK_MSG((sig_front<S, K, V>),
            "brak metody: std::pair<K const &, V &> front()");
  CHECK_MSG((sig_front_const<S, K, V>),
            "brak metody: std::pair<K const &, V const &> front() const");
  CHECK_MSG((sig_front_key<S, K, V>), "brak metody: V & front(K const &)");
  CHECK_MSG((sig_front_key_const<S, K, V>),
            "brak metody: V const & front(K const &) const");
  CHECK_MSG(sig_size<S>, "brak metody: size_t size() const");
  CHECK_MSG((sig_count<S, K>), "brak metody: size_t count(K const &) const");
  CHECK_MSG(sig_clear<S>, "brak metody: void clear()");
  CHECK_MSG(sig_cbegin<S>, "brak metody: const_iterator cbegin() const");
  CHECK_MSG(sig_cend<S>, "brak metody: const_iterator cend() const");
  CHECK_MSG(sig_assign<S>,
            "operator przypisania ma mieć postać stack & operator=(stack) – "
            "argument przez wartość");
}

template <typename K, typename V, typename C> void check_special_members() {
  using S = cxx::stack<K, V, C>;
  CHECK_MSG(std::is_default_constructible_v<S>, "brak konstruktora stack()");
  CHECK_MSG(std::is_copy_constructible_v<S>, "brak konstruktora kopiującego");
  CHECK_MSG(std::is_move_constructible_v<S>, "brak konstruktora przenoszącego");
  CHECK_MSG(std::is_copy_assignable_v<S>, "brak przypisania kopiującego");
  CHECK_MSG(std::is_move_assignable_v<S>, "brak przypisania przenoszącego");
  CHECK_MSG(std::is_destructible_v<S>, "brak publicznego destruktora");
  CHECK_MSG(std::is_swappable_v<S>, "std::swap nie działa dla stosu");
  CHECK_MSG(assign_returns_ref<S>, "operator= powinien zwracać stack &");
}

template <typename K, typename V, typename C> void check_const_correctness() {
  using S = cxx::stack<K, V, C>;
  CHECK_MSG((const_queries<S, K>),
            "size(), count(k) (zwracające size_t), front(), front(k), cbegin(), "
            "cend() muszą być dostępne dla stosu const");
  CHECK_MSG((!const_allows_push<S, K, V>),
            "push nie może być wywoływalne na stosie const");
  CHECK_MSG(!const_allows_pop<S>, "pop() nie może być wywoływalne na stosie const");
  CHECK_MSG((!const_allows_pop_key<S, K>),
            "pop(k) nie może być wywoływalne na stosie const");
  CHECK_MSG(!const_allows_clear<S>,
            "clear() nie może być wywoływalne na stosie const");
  CHECK_MSG((front_types<S, K, V>),
            "typy zwracane: front() -> std::pair<K const &, V &>, front() const "
            "-> std::pair<K const &, V const &>, front(k) -> V &, front(k) "
            "const -> V const &");
  CHECK_MSG((returns_void<S, K, V>), "push, pop, pop(k), clear mają zwracać void");
  if constexpr (front_types<S, K, V>) {
    using KeyRef = decltype(std::declval<S &>().front().first);
    CHECK_MSG((!std::is_assignable_v<KeyRef, K const &>),
              "front() nie może pozwalać na modyfikowanie klucza");
  }
}

template <typename K, typename V, typename C> void check_noexcept() {
  using S = cxx::stack<K, V, C>;
  // Wymagane.
  CHECK_MSG(std::is_nothrow_move_constructible_v<S>,
            "konstruktor przenoszący powinien być noexcept (treść: „konstruktor "
            "przenoszący i destruktor nie powinny zgłaszać wyjątków”)");
  CHECK_MSG(std::is_nothrow_destructible_v<S>, "destruktor powinien być noexcept");
  CHECK_MSG(std::is_nothrow_move_assignable_v<S>,
            "stack & operator=(stack) powinien być noexcept – kopia argumentu "
            "powstaje przed wywołaniem, samo podstawienie nie musi zgłaszać "
            "wyjątków (np. zamiana wskaźników)");
  CHECK_MSG(std::is_nothrow_swappable_v<S>, "swap stosów powinien być noexcept");
  CHECK_MSG(size_noexcept<S>, "size() powinno być noexcept");

  // Te operacje MOGĄ zgłaszać wyjątki – oznaczenie noexcept byłoby błędem
  // (wyjątek zakończyłby program przez std::terminate).
  CHECK_MSG(!std::is_nothrow_copy_constructible_v<S>,
            "konstruktor kopiujący nie może być noexcept (pełna kopia przy "
            "niewspółdzielonym stosie może zgłosić wyjątek)");
  CHECK_MSG((!push_noexcept<S, K, V>), "push nie może być noexcept");
  CHECK_MSG(!pop_noexcept<S>,
            "pop() nie może być noexcept (std::invalid_argument)");
  CHECK_MSG((!pop_key_noexcept<S, K>), "pop(k) nie może być noexcept");
  CHECK_MSG(!front_noexcept<S>,
            "front() nie może być noexcept (std::invalid_argument)");
  CHECK_MSG(!front_const_noexcept<S>,
            "front() const nie może być noexcept (std::invalid_argument)");
  CHECK_MSG((!front_key_noexcept<S, K>), "front(k) nie może być noexcept");
  CHECK_MSG((!front_key_const_noexcept<S, K>),
            "front(k) const nie może być noexcept");
}

template <typename K, typename V, typename C> void check_iterator() {
  using S = cxx::stack<K, V, C>;
  if constexpr (!requires { typename S::const_iterator; }) {
    FAIL("brak typu stack::const_iterator");
  } else {
    using It = typename S::const_iterator;
    CHECK_MSG(std::forward_iterator<It>,
              "const_iterator nie spełnia konceptu std::forward_iterator");
    CHECK_MSG(std::default_initializable<It>,
              "const_iterator musi mieć konstruktor domyślny (wymaga tego "
              "std::forward_iterator)");
    CHECK_MSG(std::copyable<It>, "const_iterator musi być kopiowalny i przypisywalny");
    CHECK_MSG(std::equality_comparable<It>,
              "const_iterator musi mieć operatory == i !=");
    CHECK_MSG((std::sentinel_for<It, It>),
              "const_iterator musi być własnym strażnikiem (cbegin/cend)");
    if constexpr (std::indirectly_readable<It>) {
      CHECK_MSG((std::same_as<std::iter_value_t<It>, K>),
                "value_type iteratora powinien być typem klucza K");
      // Koncept std::forward_iterator z C++20 dopuszcza zwracanie przez
      // wartość, ale wtedy każde *it kopiuje klucz – stąd sprawdzenie ścisłe.
      CHECK_STRICT((std::same_as<std::iter_reference_t<It>, K const &>),
                   "*it powinno zwracać K const & – referencję do klucza "
                   "przechowywanego w stosie (a nie jego kopię)");
      CHECK_MSG((!std::indirectly_writable<It, K const &>),
                "przez iterator nie wolno modyfikować kluczy");
    } else {
      FAIL("*it nie jest poprawnym odczytem (std::indirectly_readable)");
    }
    if constexpr (std::weakly_incrementable<It>) {
      CHECK_MSG((std::same_as<decltype(++std::declval<It &>()), It &>),
                "++it powinno zwracać const_iterator &");
    }
    if constexpr (std::incrementable<It>) {
      CHECK_MSG((std::same_as<decltype(std::declval<It &>()++), It>),
                "it++ powinno zwracać const_iterator (kopię sprzed zwiększenia)");
    }
    CHECK_MSG(has_arrow<It>, "brak operatora -> (wymaga go treść zadania)");
    if constexpr (has_arrow<It>)
      CHECK_STRICT((arrow_returns_pointer<It, K>),
                   "operator -> powinien zwracać K const * (wskaźnik na klucz "
                   "przechowywany w stosie)");
    if (!has_legacy_forward_category<It>)
      NOTE("std::iterator_traits<const_iterator>::iterator_category nie jest "
           "forward_iterator_tag – starsze algorytmy (np. konstruktor "
           "std::vector z pary iteratorów) potraktują iterator jako słabszy. "
           "Warto zdefiniować iterator_category = std::forward_iterator_tag.");
  }
}

template <typename K, typename V, typename C> void check_advisory() {
  using S = cxx::stack<K, V, C>;
  if (!std::is_nothrow_default_constructible_v<S>)
    NOTE("stack() nie jest noexcept. Pusty stos da się reprezentować bez "
         "alokacji (np. nullptr), wtedy konstruktor może być noexcept.");
  if (!clear_noexcept<S>)
    NOTE("clear() nie jest noexcept – przy reprezentacji pustego stosu bez "
         "alokacji (np. reset wskaźnika) może być noexcept.");
  if (!cbegin_cend_noexcept<S>)
    NOTE("cbegin()/cend() nie są noexcept – zwykle mogą być.");
  if constexpr (requires { typename S::const_iterator; }) {
    if (!iterator_ops_noexcept<typename S::const_iterator>)
      NOTE("operacje iteratora (*, ++, ==) nie są noexcept – zwykle mogą być.");
  }
}

template <typename K, typename V, typename C = std::less<K>> void check_all() {
  check_signatures<K, V, C>();
  check_special_members<K, V, C>();
  check_const_correctness<K, V, C>();
  check_noexcept<K, V, C>();
  check_iterator<K, V, C>();
}

} // namespace

TEST_CASE("Szablon cxx::stack<K, V, C> ma domyślny parametr C = std::less<K>") {
  CHECK((std::is_same_v<cxx::stack<int, int>,
                        cxx::stack<int, int, std::less<int>>>));
  CHECK((std::is_same_v<cxx::stack<std::string, double>,
                        cxx::stack<std::string, double, std::less<std::string>>>));
}

TEST_CASE("Interfejs: stack<int, int>") { check_all<int, int>(); }

TEST_CASE("Interfejs: stack<Key, Value, KeyLess> (V tylko z konstruktorem "
          "kopiującym)") {
  check_all<Key, Value, KeyLess>();
}

TEST_CASE("Interfejs: stack<Key, Value> z domyślnym komparatorem") {
  check_all<Key, Value>();
}

TEST_CASE("Interfejs: stack<std::string, std::vector<int>>") {
  check_all<std::string, std::vector<int>>();
}

TEST_CASE("Interfejs: stack<size_t, double, std::greater<size_t>>") {
  check_all<std::size_t, double, std::greater<std::size_t>>();
}

TEST_CASE("count nie może być noexcept, gdy komparator może zgłosić wyjątek") {
  using S = cxx::stack<Key, Value, KeyLess>;
  CHECK_MSG((!count_noexcept<S, Key>),
            "count(k) wywołuje komparator, który może zgłosić wyjątek – nie "
            "może być bezwarunkowo noexcept");
}

TEST_CASE("Sugestie dotyczące noexcept (tylko uwagi, nie błędy)") {
  check_advisory<int, int, std::less<int>>();
  check_advisory<Key, Value, KeyLess>();
}
