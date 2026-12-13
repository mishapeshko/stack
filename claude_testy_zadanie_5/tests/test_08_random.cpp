// =============================================================================
//  Grupa 8: LOSOWE CIĄGI OPERACJI PORÓWNYWANE Z MODELEM.
//
//  Cztery stosy („sloty”) i ich modele (zwykłe wektory par). W każdym kroku
//  losujemy operację: push, pop, pop(k), front / front(k) nie-const (z zapisem
//  przez zwróconą referencję – także później, po innych operacjach), kopiowanie
//  i przypisanie między slotami, przenoszenie, swap, clear, zapytania const.
//  Po każdym kroku pełny stan dotkniętych stosów jest porównywany z modelem.
//
//  Najważniejsze, co sprawdzają te testy:
//   * kopiowanie przy modyfikowaniu – zmiana jednego stosu (także przez
//     referencję zwróconą wcześniej przez front) nigdy nie może być widoczna
//     w innym stosie;
//   * referencja zwrócona przez front nie-const pozostaje ważna, dopóki stos
//     nie zostanie zmodyfikowany (kopiowanie go w tym czasie musi dawać pełne
//     kopie);
//   * w wariantach z wstrzykiwaniem wyjątków: każda nieudana operacja nie ma
//     żadnego efektu (silna gwarancja) i nie zmienia danych stosu;
//   * liczba istniejących kluczy i wartości nigdy nie przekracza tego, co
//     wynika z zawartości stosów (brak wycieków i zbędnych kopii).
//
//  Przy błędzie wypisywane są: wariant, ziarno generatora, numer kroku i
//  ostatnie operacje – sekwencję da się odtworzyć.
// =============================================================================
#include "stack.h"

#include "common/helpers.h"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <new>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <vector>

namespace {

using tst::Model;

constexpr int kSlots = 4;
constexpr int kHistory = 12;

int steps_per_run() { return tl::skip_slow() ? 2000 : 20000; }
int runs_per_variant() { return tl::skip_slow() ? 1 : 3; }

template <typename V> void assign_value(V &target, int value) {
  if constexpr (std::is_same_v<V, tst::Value>)
    target.set(value);
  else
    target = static_cast<V>(value);
}

template <typename S> class Scenario {
  using Traits = tst::StackTraits<S>;
  using K = typename Traits::key_type;
  using V = typename Traits::value_type;
  static constexpr bool kInstrumented =
      std::is_same_v<K, tst::Key> && std::is_same_v<V, tst::Value>;

  // Referencja do wartości udostępniona przez front() / front(k) nie-const.
  struct Ref {
    V *ptr;
    std::size_t index; // pozycja elementu w modelu (od dna)
    bool by_key;       // uzyskana przez front(k) (true) czy front() (false)
    int key;
  };

public:
  struct Stats {
    long injected = 0;       // operacje przerwane wstrzykniętym wyjątkiem
    long old_ref_writes = 0; // zapisy przez wcześniej uzyskane referencje
  };

  Scenario(char const *variant, std::uint32_t seed, bool descending,
           int key_range, bool inject)
      : variant_(variant), seed_(seed), rng_(seed), key_range_(key_range),
        inject_(inject && kInstrumented) {
    for (Model &m : models_)
      m = Model(descending);
  }

  Stats const &stats() const { return stats_; }

  bool run(int steps) {
    for (step_ = 0; step_ < steps; ++step_)
      if (!one_step())
        return false;
    for (int i = 0; i < kSlots; ++i)
      if (!verify(i))
        return false;
    return true;
  }

private:
  // ---- Raportowanie --------------------------------------------------------
  void log(char const *fmt, int a = 0, int b = 0, int c = 0) {
    char *entry = history_[history_count_ % kHistory];
    std::snprintf(entry, sizeof history_[0], fmt, a, b, c);
    ++history_count_;
  }

  bool fail(char const *what) {
    tl::report(false, __FILE__, __LINE__,
               "%s [wariant %s, ziarno %u, krok %d]", what, variant_, seed_,
               step_);
    print_history();
    return false;
  }

  void print_history() {
    int const first = history_count_ > kHistory ? history_count_ - kHistory : 0;
    tl::note("ostatnie operacje (od najstarszej):");
    for (int n = first; n < history_count_; ++n)
      tl::note("  %s", history_[n % kHistory]);
  }

  // ---- Wykonanie z ewentualnym wstrzyknięciem wyjątku ----------------------
  enum class Result { Ok, Injected, Broken };

  template <typename Op> Result attempt(Op &&op) {
    bool armed = false;
    if (inject_ && rng_.chance(15)) {
      tst::arm(tst::F_ALL, 1 + rng_.below(12));
      armed = true;
    }
    long const serial = tst::injector.serial;
    Result result = Result::Ok;
    try {
      op();
    } catch (tst::InjectedFault const &) {
      result = Result::Injected;
    } catch (std::bad_alloc const &) {
      result = Result::Injected;
    } catch (std::invalid_argument const &) {
      tst::disarm();
      fail("nieoczekiwany wyjątek std::invalid_argument");
      return Result::Broken;
    } catch (...) {
      tst::disarm();
      fail("nieoczekiwany wyjątek");
      return Result::Broken;
    }
    tst::disarm();
    if (result == Result::Injected && (!armed || tst::injector.serial == serial)) {
      fail("wyjątek pojawił się, choć nie był wstrzyknięty");
      return Result::Broken;
    }
    if (result == Result::Ok && tst::injector.serial != serial) {
      fail("wstrzyknięty wyjątek nie wydostał się z operacji (połknięty)");
      return Result::Broken;
    }
    if (result == Result::Injected) {
      log("    ^ operacja przerwana wstrzykniętym wyjątkiem");
      ++stats_.injected;
    }
    return result;
  }

  // Po nieudanej operacji dane stosu muszą pozostać tymi samymi obiektami
  // (inaczej iteratory zostałyby unieważnione).
  //
  // Referencji uzyskanych przed nieudaną operacją modyfikującą dalej nie
  // używamy (refs_[i].clear()): czy taka operacja je unieważnia, treść nie
  // rozstrzyga – ten przypadek sprawdza ścisły test w grupie 05.
  bool same_identity(int i, tst::Identity const &before, char const *what) {
    if (tst::identity_of(stacks_[i]) == before)
      return true;
    char message[200];
    std::snprintf(message, sizeof message,
                  "%s zakończone wyjątkiem zmieniło dane stosu (inne obiekty "
                  "niż przed operacją – iteratory unieważnione)",
                  what);
    return fail(message);
  }

  // ---- Weryfikacja --------------------------------------------------------
  bool verify(int i) {
    if (!CHECK_MATCHES(stacks_[i], models_[i], -1, key_range_)) {
      char message[96];
      std::snprintf(message, sizeof message,
                    "stan stosu w slocie %d różni się od modelu", i);
      return fail(message);
    }
    return true;
  }

  bool check_object_counts() {
    if constexpr (kInstrumented) {
      long keys = 0;
      long values = 0;
      for (Model const &m : models_) {
        keys += static_cast<long>(m.keys().size());
        values += static_cast<long>(m.size());
      }
      if (tst::key_counters.live > keys || tst::value_counters.live > values) {
        char message[256];
        std::snprintf(message, sizeof message,
                      "istnieje %ld kluczy i %ld wartości, a stosy zawierają "
                      "łącznie tylko %ld różnych kluczy i %ld elementów "
                      "(wyciek albo zbędne kopie)",
                      tst::key_counters.live, tst::value_counters.live, keys,
                      values);
        return fail(message);
      }
    }
    return true;
  }

  // ---- Operacje -----------------------------------------------------------
  bool do_push(int i, int k, int v) {
    log("push[%d](%d, %d)", i, k, v);
    K const key = tst::make<K>(k);
    V const value = tst::make<V>(v);
    tst::Identity const before = tst::identity_of(stacks_[i]);
    Result const r = attempt([&] { stacks_[i].push(key, value); });
    if (r == Result::Broken)
      return false;
    if (r == Result::Injected) {
      refs_[i].clear(); // patrz komentarz przy same_identity()
      return same_identity(i, before, "push");
    }
    models_[i].push(k, v);
    refs_[i].clear();
    return true;
  }

  bool do_pop(int i) {
    log("pop[%d]()", i);
    bool invalid = false;
    tst::Identity const before = tst::identity_of(stacks_[i]);
    Result const r = attempt([&] {
      try {
        stacks_[i].pop();
      } catch (std::invalid_argument const &) {
        invalid = true;
      }
    });
    if (r == Result::Broken)
      return false;
    if (r == Result::Injected) {
      refs_[i].clear();
      return same_identity(i, before, "pop()");
    }
    if (invalid != models_[i].empty())
      return fail(invalid ? "pop() zgłosiło invalid_argument na niepustym stosie"
                          : "pop() na pustym stosie nie zgłosiło invalid_argument");
    if (!invalid) {
      models_[i].pop();
      refs_[i].clear();
    }
    return true;
  }

  bool do_pop_key(int i, int k) {
    log("pop[%d](%d)", i, k);
    bool invalid = false;
    K const key = tst::make<K>(k);
    tst::Identity const before = tst::identity_of(stacks_[i]);
    Result const r = attempt([&] {
      try {
        stacks_[i].pop(key);
      } catch (std::invalid_argument const &) {
        invalid = true;
      }
    });
    if (r == Result::Broken)
      return false;
    if (r == Result::Injected) {
      refs_[i].clear();
      return same_identity(i, before, "pop(k)");
    }
    bool const present = models_[i].count(k) > 0;
    if (invalid == present)
      return fail(invalid ? "pop(k) istniejącego klucza zgłosiło invalid_argument"
                          : "pop(k) brakującego klucza nie zgłosiło "
                            "invalid_argument");
    if (!invalid) {
      models_[i].pop(k);
      refs_[i].clear();
    } else if (!(tst::identity_of(stacks_[i]) == before)) {
      return fail("nieudane pop(k) (brak klucza) zmieniło dane stosu");
    }
    return true;
  }

  bool do_front(int i, int v, bool write) {
    log("front[%d]()", i);
    if (write)
      log("    i zapis %d przez referencję", v);
    bool invalid = false;
    V *value_ptr = nullptr;
    K const *key_ptr = nullptr;
    Result const r = attempt([&] {
      try {
        auto top = stacks_[i].front();
        key_ptr = &top.first;
        value_ptr = &top.second;
      } catch (std::invalid_argument const &) {
        invalid = true;
      }
    });
    if (r == Result::Broken)
      return false;
    if (r == Result::Injected)
      return true; // stan sprawdzi verify()
    Model &m = models_[i];
    if (invalid != m.empty())
      return fail(invalid ? "front() zgłosiło invalid_argument na niepustym stosie"
                          : "front() na pustym stosie nie zgłosiło "
                            "invalid_argument");
    if (invalid)
      return true;
    if (static_cast<int>(tst::proj(*key_ptr)) != m.top().first ||
        static_cast<int>(tst::proj(*value_ptr)) != m.top().second)
      return fail("front() zwróciło inny element niż wierzchołek");
    refs_[i].push_back(Ref{value_ptr, m.size() - 1, false, m.top().first});
    if (write) {
      assign_value(*value_ptr, v);
      m.set_value_at(m.size() - 1, v);
    }
    return true;
  }

  bool do_front_key(int i, int k, int v, bool write) {
    log("front[%d](%d)", i, k);
    if (write)
      log("    i zapis %d przez referencję", v);
    bool invalid = false;
    V *value_ptr = nullptr;
    K const key = tst::make<K>(k);
    tst::Identity const before = tst::identity_of(stacks_[i]);
    Result const r = attempt([&] {
      try {
        value_ptr = &stacks_[i].front(key);
      } catch (std::invalid_argument const &) {
        invalid = true;
      }
    });
    if (r == Result::Broken)
      return false;
    if (r == Result::Injected)
      return true;
    Model &m = models_[i];
    bool const present = m.count(k) > 0;
    if (invalid == present)
      return fail(invalid ? "front(k) istniejącego klucza zgłosiło "
                            "invalid_argument"
                          : "front(k) brakującego klucza nie zgłosiło "
                            "invalid_argument");
    if (invalid) {
      if (!(tst::identity_of(stacks_[i]) == before) && !reported_front_copy_) {
        reported_front_copy_ = true; // zgłaszamy raz, test trwa dalej
        tl::report(true, __FILE__, __LINE__,
                   "nieudane front(k) (brak klucza) skopiowało dane stosu – "
                   "zbędna kopia, iteratory unieważnione [wariant %s, ziarno "
                   "%u, krok %d]",
                   variant_, seed_, step_);
      }
      return true;
    }
    std::size_t const index = m.index_of(k);
    if (static_cast<int>(tst::proj(*value_ptr)) != m.value_at(index))
      return fail("front(k) zwróciło wartość innego elementu");
    refs_[i].push_back(Ref{value_ptr, index, true, k});
    if (write) {
      assign_value(*value_ptr, v);
      m.set_value_at(index, v);
    }
    return true;
  }

  // Zapis przez referencję uzyskaną wcześniej (od tamtej pory stos nie był
  // modyfikowany, ale mógł być kopiowany, odczytywany itd.).
  bool do_write_ref(int i, int v) {
    if (refs_[i].empty())
      return true;
    Ref const &ref = refs_[i][static_cast<std::size_t>(
        rng_.below(static_cast<int>(refs_[i].size())))];
    log("zapis %d przez starą referencję do elementu %d slotu %d", v,
        static_cast<int>(ref.index), i);
    S const &view = stacks_[i];
    V const *now = nullptr;
    try {
      now = ref.by_key ? &view.front(tst::make<K>(ref.key)) : &view.front().second;
    } catch (...) {
      return fail("front() const zgłosiło wyjątek dla elementu, który powinien "
                  "być na stosie");
    }
    if (now != ref.ptr)
      return fail("referencja zwrócona przez front nie-const przestała "
                  "wskazywać element stosu, choć stos nie był modyfikowany");
    assign_value(*ref.ptr, v);
    models_[i].set_value_at(ref.index, v);
    ++stats_.old_ref_writes;
    return true;
  }

  bool do_copy_assign(int i, int j) {
    log("slot[%d] = slot[%d]", j, i);
    tst::Identity const before = tst::identity_of(stacks_[j]);
    Result const r = attempt([&] { stacks_[j] = stacks_[i]; });
    if (r == Result::Broken)
      return false;
    if (r == Result::Injected) {
      refs_[j].clear();
      return same_identity(j, before, "przypisanie");
    }
    models_[j] = models_[i];
    refs_[j].clear();
    return true;
  }

  bool do_copy_construct(int i, int j) {
    log("slot[%d] = S(slot[%d])", j, i);
    Result const r = attempt([&] {
      S copy(stacks_[i]);
      stacks_[j] = std::move(copy);
    });
    if (r == Result::Broken)
      return false;
    if (r == Result::Injected) {
      refs_[j].clear();
      return true;
    }
    models_[j] = models_[i];
    refs_[j].clear();
    return true;
  }

  bool do_move(int i, int j, bool via_constructor) {
    if (i == j)
      return true;
    log(via_constructor ? "slot[%d] = S(std::move(slot[%d]))"
                        : "slot[%d] = std::move(slot[%d])",
        j, i);
    if (via_constructor) {
      S moved(std::move(stacks_[i]));
      stacks_[j] = std::move(moved);
    } else {
      stacks_[j] = std::move(stacks_[i]);
    }
    models_[j] = models_[i];
    models_[i].clear(); // „Przenoszenie pozostawia pusty stos”
    refs_[i].clear();
    refs_[j].clear();
    return true;
  }

  bool do_swap(int i, int j) {
    log("swap(slot[%d], slot[%d])", i, j);
    using std::swap;
    swap(stacks_[i], stacks_[j]);
    if (i != j)
      std::swap(models_[i], models_[j]);
    refs_[i].clear();
    refs_[j].clear();
    return true;
  }

  bool do_clear(int i) {
    log("clear[%d]()", i);
    Result const r = attempt([&] { stacks_[i].clear(); });
    if (r == Result::Broken)
      return false;
    if (r == Result::Injected) {
      refs_[i].clear();
      return true;
    }
    models_[i].clear();
    refs_[i].clear();
    return true;
  }

  bool do_count(int i, int k) {
    log("count[%d](%d)", i, k);
    std::size_t result = 0;
    K const key = tst::make<K>(k);
    Result const r =
        attempt([&] { result = std::as_const(stacks_[i]).count(key); });
    if (r == Result::Broken)
      return false;
    if (r == Result::Ok && result != models_[i].count(k))
      return fail("count(k) zwróciło złą wartość");
    return true;
  }

  // front / front(k) nie-const, potem kopia stosu do innego slotu, potem zapis
  // przez uzyskaną referencję: zapis musi być widoczny tylko w slocie i.
  bool do_ref_then_copy(int i, int j, int k, int v, bool by_key) {
    if (!(by_key ? do_front_key(i, k, v, false) : do_front(i, v, false)))
      return false;
    if (refs_[i].empty())
      return true; // pusty stos, brak klucza albo wstrzyknięty wyjątek
    if (i != j && !(rng_.chance(50) ? do_copy_assign(i, j)
                                    : do_copy_construct(i, j)))
      return false;
    return do_write_ref(i, v + 1);
  }

  bool one_step() {
    int const i = rng_.below(kSlots);
    int const j = rng_.below(kSlots);
    int const k = rng_.below(key_range_);
    int const v = step_ * 10 + rng_.below(10);
    bool const coin = rng_.chance(50);
    std::size_t const size = models_[i].size();
    int const push_weight = size < 16 ? 40 : size < 48 ? 25 : 8;

    enum Op {
      Push, Pop, PopKey, Front, FrontKey, WriteRef, CopyAssign, CopyConstruct,
      Move, Swap, Clear, RefThenCopy, Count, kOps
    };
    int const weights[kOps] = {push_weight, 12, 12, 8, 8, 8, 4, 3, 2, 2, 1, 8, 6};
    int total = 0;
    for (int w : weights)
      total += w;
    int pick = rng_.below(total);
    int op = 0;
    while (pick >= weights[op])
      pick -= weights[op++];

    bool ok = true;
    bool touches_j = false;
    switch (op) {
    case Push: ok = do_push(i, k, v); break;
    case Pop: ok = do_pop(i); break;
    case PopKey: ok = do_pop_key(i, k); break;
    case Front: ok = do_front(i, v, coin); break;
    case FrontKey: ok = do_front_key(i, k, v, coin); break;
    case WriteRef: ok = do_write_ref(i, v); break;
    case CopyAssign: ok = do_copy_assign(i, j); touches_j = true; break;
    case CopyConstruct: ok = do_copy_construct(i, j); touches_j = true; break;
    case Move: ok = do_move(i, j, coin); touches_j = true; break;
    case Swap: ok = do_swap(i, j); touches_j = true; break;
    case Clear: ok = do_clear(i); break;
    case RefThenCopy: ok = do_ref_then_copy(i, j, k, v, coin); touches_j = true; break;
    default: ok = do_count(i, k); break;
    }
    if (!ok)
      return false;
    if (!verify(i) || (touches_j && !verify(j)))
      return false;
    if (step_ % 64 == 0)
      for (int x = 0; x < kSlots; ++x)
        if (!verify(x))
          return false;
    return check_object_counts();
  }

  char const *variant_;
  std::uint32_t seed_;
  tst::Rng rng_;
  int key_range_;
  bool inject_;
  int step_ = 0;
  S stacks_[kSlots];
  Model models_[kSlots];
  std::vector<Ref> refs_[kSlots];
  char history_[kHistory][96] = {};
  int history_count_ = 0;
  Stats stats_;
  bool reported_front_copy_ = false;
};

template <typename S>
void run_variant(char const *name, bool descending, bool inject) {
  long injected = 0;
  long old_ref_writes = 0;
  for (int run = 0; run < runs_per_variant(); ++run) {
    std::uint32_t const seed =
        1000u + 7919u * static_cast<std::uint32_t>(run) + (inject ? 17u : 0u);
    int const key_range = run % 2 == 0 ? 6 : 21;
    Scenario<S> scenario(name, seed, descending, key_range, inject);
    if (!scenario.run(steps_per_run()))
      return;
    injected += scenario.stats().injected;
    old_ref_writes += scenario.stats().old_ref_writes;
  }
  // Samokontrola: test nie może przejść „na pusto” (poprawna implementacja
  // daje ok. 6–7% kroków każdego rodzaju).
  long const minimum = runs_per_variant() * steps_per_run() / 50;
  CHECK_MSG(old_ref_writes >= minimum,
            "samokontrola: tylko %ld zapisów przez wcześniej uzyskane "
            "referencje (oczekiwano co najmniej %ld)",
            old_ref_writes, minimum);
  if (inject)
    CHECK_MSG(injected >= minimum,
              "samokontrola: tylko %ld operacji przerwanych wstrzykniętym "
              "wyjątkiem (oczekiwano co najmniej %ld)",
              injected, minimum);
}

} // namespace

TEST_CASE("Losowe operacje: stack<int, int>") {
  run_variant<cxx::stack<int, int>>("stack<int, int>", false, false);
}

TEST_CASE("Losowe operacje: stack<long, long long, std::greater<long>>") {
  run_variant<cxx::stack<long, long long, std::greater<long>>>(
      "stack<long, long long, greater>", true, false);
}

TEST_CASE("Losowe operacje: stack<Key, Value, KeyLess>") {
  run_variant<cxx::stack<tst::Key, tst::Value, tst::KeyLess>>(
      "stack<Key, Value, KeyLess>", false, false);
}

TEST_CASE("Losowe operacje z wstrzykiwaniem wyjątków: stack<Key, Value, KeyLess>") {
  run_variant<cxx::stack<tst::Key, tst::Value, tst::KeyLess>>(
      "stack<Key, Value, KeyLess> + wyjątki", false, true);
}

TEST_CASE("Losowe operacje z wstrzykiwaniem wyjątków: stack<Key, Value, KeyGreater>") {
  run_variant<cxx::stack<tst::Key, tst::Value, tst::KeyGreater>>(
      "stack<Key, Value, KeyGreater> + wyjątki", true, true);
}

TEST_CASE("Losowe operacje z wstrzykiwaniem wyjątków: stack<Key, Value> "
          "(std::less<Key>, operator<=>)") {
  run_variant<cxx::stack<tst::Key, tst::Value>>(
      "stack<Key, Value> + wyjątki", false, true);
}
