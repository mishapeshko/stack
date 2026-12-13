// =============================================================================
//  helpers.h – narzędzia wspólne dla testów cxx::stack:
//
//  * proj()        – rzutowanie kluczy / wartości na typy porównywalne,
//  * dump()        – pełna zawartość stosu (od wierzchołka) zebrana na KOPII,
//  * keys_of()     – klucze w kolejności iteratora,
//  * identity_of() – adresy przechowywanych obiektów (do sprawdzania, czy stos
//                    nadal korzysta z tych samych danych, czyli czy nie zaszło
//                    kopiowanie / czy iteratory pozostały ważne),
//  * Model         – prosty model referencyjny stosu (wektor par),
//  * CHECK_MATCHES – porównanie stanu stosu z modelem,
//  * Rng           – deterministyczny generator liczb losowych.
// =============================================================================
#ifndef STACK_TESTS_HELPERS_H
#define STACK_TESTS_HELPERS_H

#include "instrumented.h"
#include "testlib.h"

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <random>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace tst {

// ----------------------------------------------------------------------------
//  Rzutowanie na typy porównywalne.
// ----------------------------------------------------------------------------
inline int proj(Key const &key) { return key.get(); }
inline int proj(Value const &value) { return value.get(); }
template <typename T> T proj(T const &x) { return x; }

// Tworzenie kluczy / wartości z liczby (dla Key, Value i typów arytmetycznych).
template <typename T> T make(int x) {
  if constexpr (std::is_arithmetic_v<T>)
    return static_cast<T>(x);
  else
    return T(x);
}

template <typename S> struct StackTraits;

template <typename K, typename V, typename C>
struct StackTraits<cxx::stack<K, V, C>> {
  using key_type = K;
  using value_type = V;
  using compare = C;
  using pkey = decltype(proj(std::declval<K const &>()));
  using pvalue = decltype(proj(std::declval<V const &>()));
};

// ----------------------------------------------------------------------------
//  Formatowanie sekwencji do komunikatów.
// ----------------------------------------------------------------------------
template <typename T> void describe_item(char *buf, std::size_t n, T const &v) {
  tl::describe(buf, n, v);
}

template <typename A, typename B>
void describe_item(char *buf, std::size_t n, std::pair<A, B> const &p) {
  char a[96];
  char b[96];
  tl::describe(a, sizeof a, p.first);
  tl::describe(b, sizeof b, p.second);
  std::snprintf(buf, n, "(%s,%s)", a, b);
}

template <typename Seq>
void describe_seq(char *buf, std::size_t n, Seq const &seq) {
  std::size_t used = 0;
  auto put = [&](char const *text) {
    int const w = std::snprintf(buf + used, n - used, "%s", text);
    if (w > 0)
      used = std::min(n - 1, used + static_cast<std::size_t>(w));
  };
  put("[");
  std::size_t index = 0;
  for (auto const &item : seq) {
    if (used + 16 >= n) {
      put("...");
      break;
    }
    char item_text[200];
    describe_item(item_text, sizeof item_text, item);
    if (index++ > 0)
      put(", ");
    put(item_text);
  }
  put("]");
}

// ----------------------------------------------------------------------------
//  Odczyt stanu stosu.
// ----------------------------------------------------------------------------

// Zawartość stosu od wierzchołka do dna. Zbierana na KOPII stosu, więc
// oryginał nie jest modyfikowany (jego współdzielenie też nie).
template <typename S> auto dump(S const &s) {
  using T = StackTraits<S>;
  std::vector<std::pair<typename T::pkey, typename T::pvalue>> out;
  S copy(s);
  std::size_t const n = copy.size();
  out.reserve(n);
  for (std::size_t i = 0; i < n; ++i) {
    S const &view = copy;
    auto top = view.front();
    out.emplace_back(proj(top.first), proj(top.second));
    copy.pop();
  }
  return out;
}

// Klucze w kolejności wyznaczonej przez iterator.
template <typename S> auto keys_of(S const &s) {
  std::vector<typename StackTraits<S>::pkey> out;
  std::size_t const limit = s.size();
  for (auto it = s.cbegin(), end = s.cend(); it != end; ++it) {
    if (out.size() >= limit) {
      tl::report(false, nullptr, 0,
                 "iterator zwrócił więcej kluczy niż jest elementów na stosie "
                 "(%zu) – iteracja nie kończy się albo klucze się powtarzają",
                 limit);
      break;
    }
    out.push_back(proj(*it));
  }
  return out;
}

// Adres klucza zwracany przez operator -> (nullptr, gdy -> nie zwraca
// zwykłego wskaźnika, np. zwraca obiekt pośredniczący).
template <typename It> void const *arrow_address(It const &it) {
  if constexpr (requires {
                  { it.operator->() } -> std::convertible_to<void const *>;
                })
    return it.operator->();
  else
    return nullptr;
}

// Adres klucza wskazywanego przez iterator. Koncept std::forward_iterator
// z C++20 dopuszcza, by *it zwracało wartość, a nie referencję – wtedy adres
// bierzemy z operatora ->, a gdy i to się nie da, zwracamy nullptr (testy
// oparte na adresach są wtedy słabsze, ale nie zgłaszają fałszywych błędów).
template <typename It> void const *key_address(It const &it) {
  if constexpr (std::is_lvalue_reference_v<decltype(*it)>)
    return std::addressof(*it);
  else
    return arrow_address(it);
}

// Adresy przechowywanych obiektów – „tożsamość” danych stosu.
struct Identity {
  std::vector<void const *> keys; // adresy kluczy w kolejności iteracji
  void const *top_key = nullptr;
  void const *top_value = nullptr;
  bool operator==(Identity const &) const = default;
};

template <typename S> Identity identity_of(S const &s) {
  Identity id;
  std::size_t const limit = s.size();
  for (auto it = s.cbegin(), end = s.cend(); it != end && id.keys.size() < limit;
       ++it) {
    id.keys.push_back(key_address(it));
  }
  if (s.size() > 0) {
    auto top = s.front();
    id.top_key = &top.first;
    id.top_value = &top.second;
  }
  return id;
}

// Czy dwa stosy (tego samego typu) współdzielą dane – widać to po adresach
// obiektów zwracanych przez metody const.
template <typename S> bool same_data(S const &a, S const &b) {
  if (a.size() == 0 || b.size() == 0)
    return false;
  return &a.front().second == &b.front().second;
}

// ----------------------------------------------------------------------------
//  Model referencyjny: stos par (klucz, wartość) jako wektor.
// ----------------------------------------------------------------------------
class Model {
public:
  explicit Model(bool descending_keys = false) : descending_(descending_keys) {}

  void push(int key, int value) { elems_.emplace_back(key, value); }

  bool pop() {
    if (elems_.empty())
      return false;
    elems_.pop_back();
    return true;
  }

  bool pop(int key) {
    std::size_t const i = index_of(key);
    if (i == npos)
      return false;
    elems_.erase(elems_.begin() + static_cast<std::ptrdiff_t>(i));
    return true;
  }

  void clear() { elems_.clear(); }
  std::size_t size() const { return elems_.size(); }
  bool empty() const { return elems_.empty(); }
  std::pair<int, int> const &top() const { return elems_.back(); }

  std::size_t count(int key) const {
    return static_cast<std::size_t>(
        std::count_if(elems_.begin(), elems_.end(),
                      [key](auto const &e) { return e.first == key; }));
  }

  static constexpr std::size_t npos = static_cast<std::size_t>(-1);

  // Indeks (od dna) elementu o kluczu `key` najbliższego wierzchołkowi.
  std::size_t index_of(int key) const {
    for (std::size_t i = elems_.size(); i-- > 0;)
      if (elems_[i].first == key)
        return i;
    return npos;
  }

  int value_at(std::size_t index) const { return elems_[index].second; }
  void set_value_at(std::size_t index, int value) {
    elems_[index].second = value;
  }

  std::vector<std::pair<int, int>> top_down() const {
    return {elems_.rbegin(), elems_.rend()};
  }

  std::vector<int> keys() const {
    std::vector<int> result;
    for (auto const &e : elems_)
      result.push_back(e.first);
    std::sort(result.begin(), result.end());
    result.erase(std::unique(result.begin(), result.end()), result.end());
    if (descending_)
      std::reverse(result.begin(), result.end());
    return result;
  }

  bool descending() const { return descending_; }

private:
  std::vector<std::pair<int, int>> elems_; // od dna do wierzchołka
  bool descending_;
};

// Porównuje pełny obserwowalny stan stosu `s` z modelem `m`. Klucze z
// przedziału [key_lo, key_hi] są dodatkowo sprawdzane przez count i front(k).
template <typename S>
bool matches(char const *file, int line, S const &s, Model const &m,
             int key_lo = 0, int key_hi = -1) {
  using K = typename StackTraits<S>::key_type;
  int const failures_before = tl::g_state.failures;
  char a[1024];
  char b[1024];

  if (!tl::equal_values(s.size(), m.size()))
    tl::report(false, file, line, "size() = %zu, oczekiwano %zu", s.size(),
               m.size());

  auto const actual = dump(s);
  std::vector<std::pair<int, int>> actual_int;
  for (auto const &e : actual)
    actual_int.emplace_back(static_cast<int>(e.first),
                            static_cast<int>(e.second));
  auto const expected = m.top_down();
  if (actual_int != expected) {
    describe_seq(a, sizeof a, actual_int);
    describe_seq(b, sizeof b, expected);
    tl::report(false, file, line,
               "zawartość stosu (od wierzchołka) jest %s, oczekiwano %s", a, b);
  }

  auto const keys = keys_of(s);
  std::vector<int> keys_int(keys.begin(), keys.end());
  auto const expected_keys = m.keys();
  if (keys_int != expected_keys) {
    describe_seq(a, sizeof a, keys_int);
    describe_seq(b, sizeof b, expected_keys);
    tl::report(false, file, line, "klucze z iteratora: %s, oczekiwano %s", a, b);
  }

  if (!m.empty()) {
    auto const top = s.front();
    int const top_key = static_cast<int>(proj(top.first));
    int const top_value = static_cast<int>(proj(top.second));
    if (top_key != m.top().first || top_value != m.top().second)
      tl::report(false, file, line,
                 "front() const zwraca (%d,%d), oczekiwano (%d,%d)", top_key,
                 top_value, m.top().first, m.top().second);
  }

  for (int k = key_lo; k <= key_hi; ++k) {
    K const key = make<K>(k);
    std::size_t const expected_count = m.count(k);
    if (!tl::equal_values(s.count(key), expected_count))
      tl::report(false, file, line, "count(%d) = %zu, oczekiwano %zu", k,
                 s.count(key), expected_count);
    if (expected_count > 0) {
      int const v = static_cast<int>(proj(s.front(key)));
      int const ev = m.value_at(m.index_of(k));
      if (v != ev)
        tl::report(false, file, line, "front(%d) const = %d, oczekiwano %d", k,
                   v, ev);
    }
  }
  return tl::g_state.failures == failures_before;
}

#define CHECK_MATCHES(s, m, ...)                                               \
  ::tst::matches(__FILE__, __LINE__, (s), (m) __VA_OPT__(, ) __VA_ARGS__)

// Wypełnia stos i model tymi samymi elementami (od dna do wierzchołka).
template <typename S>
void fill(S &s, Model &m, std::vector<std::pair<int, int>> const &elements) {
  using T = StackTraits<S>;
  for (auto const &[k, v] : elements) {
    s.push(make<typename T::key_type>(k), make<typename T::value_type>(v));
    m.push(k, v);
  }
}

// ----------------------------------------------------------------------------
//  Deterministyczny generator (std::mt19937 daje identyczne ciągi na każdej
//  implementacji biblioteki standardowej).
// ----------------------------------------------------------------------------
class Rng {
public:
  explicit Rng(std::uint32_t seed) : engine_(seed) {}
  int below(int n) {
    return static_cast<int>(engine_() % static_cast<std::uint32_t>(n));
  }
  bool chance(int percent) { return below(100) < percent; }

private:
  std::mt19937 engine_;
};

} // namespace tst

#endif // STACK_TESTS_HELPERS_H
