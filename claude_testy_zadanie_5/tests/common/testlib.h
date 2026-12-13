// =============================================================================
//  testlib.h – minimalny, samowystarczalny framework testowy (bez zależności).
//
//  Rejestracja testów:
//    TEST_CASE("nazwa") { ... }         – zwykły test: wymaganie wynikające
//                                          wprost z treści zadania / przykładu;
//    STRICT_TEST_CASE("nazwa") { ... }  – test „ścisłej interpretacji” treści
//                                          (np. efektywność COW, niuanse silnej
//                                          gwarancji); opis w README.md;
//    SLOW_TEST_CASE("nazwa") { ... }    – test czasowy / obciążeniowy; pomijany,
//                                          gdy ustawiono STACK_TESTS_SKIP_SLOW=1.
//
//  Asercje:
//    CHECK(w), CHECK_MSG(w, fmt, ...), CHECK_EQ(a, b), CHECK_STRICT(w, fmt, ...)
//    REQUIRE(w), REQUIRE_MSG(w, fmt, ...), REQUIRE_EQ(a, b)  – przerywają test,
//    CHECK_THROWS_AS(wyrażenie, TypWyjątku), CHECK_NOTHROW(wyrażenie),
//    FAIL(fmt, ...), FAIL_STRICT(fmt, ...), NOTE(fmt, ...) – uwaga, nie błąd.
//
//  Framework celowo nie używa operatora new (komunikaty buforuje w statycznej
//  tablicy i wypisuje przez stdio), żeby nie zaburzać liczników alokacji, na
//  których opierają się niektóre testy.
//
//  Uruchomienie:  ./test_xxx [fragment_nazwy_testu]
//  Kod wyjścia:   0 – wszystko OK, 1 – są błędy, 2 – błędy tylko w testach
//                 ścisłych.
//  Zmienne środowiskowe:
//    STACK_TESTS_SKIP_SLOW=1        – pomija testy SLOW_TEST_CASE,
//    STACK_TESTS_TIME_SCALE=x       – mnoży budżety czasowe testów wydajności,
//    STACK_TESTS_TIMEOUT_SCALE=x    – mnoży limit czasu pojedynczego testu.
// =============================================================================
#ifndef STACK_TESTS_TESTLIB_H
#define STACK_TESTS_TESTLIB_H

#include <chrono>
#include <csignal>
#include <cstdarg>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <type_traits>
#include <utility>

#include <unistd.h>

#if defined(__SANITIZE_ADDRESS__)
#define TL_UNDER_ASAN 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define TL_UNDER_ASAN 1
#endif
#endif

#ifdef TL_UNDER_ASAN
extern "C" void __sanitizer_set_death_callback(void (*callback)(void));
#endif

#define TL_PRINTF(fmt_index, first_arg) \
  __attribute__((format(printf, fmt_index, first_arg)))

namespace tl {

// ----------------------------------------------------------------------------
//  Rejestr testów (lista jednokierunkowa obiektów statycznych – bez alokacji).
// ----------------------------------------------------------------------------
struct TestCase {
  char const *name;
  void (*body)();
  bool strict;
  bool slow;
  TestCase *next;
};

inline TestCase *g_first = nullptr;
inline TestCase *g_last = nullptr;

struct Registrar {
  explicit Registrar(TestCase *test) noexcept {
    (g_last != nullptr ? g_last->next : g_first) = test;
    g_last = test;
  }
};

// Wyjątek przerywający bieżący test (rzucany przez REQUIRE).
struct AbortTest {};

// ----------------------------------------------------------------------------
//  Stan bieżącego testu i bufor komunikatów.
// ----------------------------------------------------------------------------
struct RunState {
  TestCase const *test = nullptr;
  std::size_t name_length = 0;
  int failures = 0;
  int strict_failures = 0;
};
inline RunState g_state;

inline constexpr std::size_t kLogCapacity = std::size_t{1} << 16;
inline constexpr int kMaxReportedFailures = 15;
inline char g_log[kLogCapacity];
inline std::size_t g_log_length = 0;

TL_PRINTF(1, 0) inline void vappend(char const *fmt, va_list args) {
  if (g_log_length + 1 >= kLogCapacity)
    return;
  int const n = std::vsnprintf(g_log + g_log_length,
                               kLogCapacity - g_log_length, fmt, args);
  if (n < 0)
    return;
  std::size_t const written = static_cast<std::size_t>(n);
  g_log_length = written >= kLogCapacity - g_log_length ? kLogCapacity - 1
                                                        : g_log_length + written;
}

TL_PRINTF(1, 2) inline void append(char const *fmt, ...) {
  va_list args;
  va_start(args, fmt);
  vappend(fmt, args);
  va_end(args);
}

inline char const *base_name(char const *path) {
  char const *slash = std::strrchr(path, '/');
  return slash != nullptr ? slash + 1 : path;
}

TL_PRINTF(4, 0)
inline void vreport(bool strict, char const *file, int line, char const *fmt,
                    va_list args) {
  if (g_state.test == nullptr) { // Błąd poza testem (np. w destruktorze statyka).
    std::printf("[BŁĄD poza testem] ");
    std::vprintf(fmt, args);
    std::printf("\n");
    return;
  }
  strict = strict || g_state.test->strict;
  ++g_state.failures;
  if (strict)
    ++g_state.strict_failures;
  if (g_state.failures > kMaxReportedFailures)
    return;
  append("       %s", strict ? "[ścisły] " : "");
  if (file != nullptr)
    append("%s:%d: ", base_name(file), line);
  vappend(fmt, args);
  append("\n");
}

TL_PRINTF(4, 5)
inline void report(bool strict, char const *file, int line, char const *fmt,
                   ...) {
  va_list args;
  va_start(args, fmt);
  vreport(strict, file, line, fmt, args);
  va_end(args);
}

TL_PRINTF(1, 2) inline void note(char const *fmt, ...) {
  if (g_state.test == nullptr)
    return;
  append("       UWAGA: ");
  va_list args;
  va_start(args, fmt);
  vappend(fmt, args);
  va_end(args);
  append("\n");
}

// ----------------------------------------------------------------------------
//  Zmienne środowiskowe.
// ----------------------------------------------------------------------------
inline bool env_flag(char const *name) {
  char const *value = std::getenv(name);
  return value != nullptr && *value != '\0' && std::strcmp(value, "0") != 0;
}

inline double env_double(char const *name, double fallback) {
  char const *value = std::getenv(name);
  if (value == nullptr || *value == '\0')
    return fallback;
  double const parsed = std::strtod(value, nullptr);
  return parsed > 0 ? parsed : fallback;
}

inline bool skip_slow() { return env_flag("STACK_TESTS_SKIP_SLOW"); }
inline double time_scale() { return env_double("STACK_TESTS_TIME_SCALE", 1.0); }

// ----------------------------------------------------------------------------
//  Haki wywoływane po każdym teście (np. kontrola wycieków obiektów).
// ----------------------------------------------------------------------------
using Hook = void (*)();
inline Hook g_after_each[4] = {};

inline bool add_after_each(Hook hook) noexcept {
  for (Hook &slot : g_after_each)
    if (slot == nullptr || slot == hook) {
      slot = hook;
      return true;
    }
  return false;
}

// ----------------------------------------------------------------------------
//  Opis wartości w komunikatach CHECK_EQ.
// ----------------------------------------------------------------------------
template <typename T>
inline constexpr bool is_char_like_v =
    std::is_same_v<T, char> || std::is_same_v<T, wchar_t> ||
    std::is_same_v<T, char8_t> || std::is_same_v<T, char16_t> ||
    std::is_same_v<T, char32_t>;

template <typename T> void describe(char *buf, std::size_t n, T const &v) {
  using D = std::decay_t<T>;
  if constexpr (std::is_same_v<D, bool>)
    std::snprintf(buf, n, "%s", v ? "true" : "false");
  else if constexpr (std::is_same_v<D, char>)
    std::snprintf(buf, n, "'%c'", v);
  else if constexpr (std::is_integral_v<D> && std::is_signed_v<D>)
    std::snprintf(buf, n, "%lld", static_cast<long long>(v));
  else if constexpr (std::is_integral_v<D>)
    std::snprintf(buf, n, "%llu", static_cast<unsigned long long>(v));
  else if constexpr (std::is_floating_point_v<D>)
    std::snprintf(buf, n, "%.17g", static_cast<double>(v));
  else if constexpr (std::is_same_v<D, char const *> ||
                     std::is_same_v<D, char *>)
    std::snprintf(buf, n, "\"%s\"", v);
  else if constexpr (std::is_pointer_v<D>)
    std::snprintf(buf, n, "%p", static_cast<void const *>(v));
  else if constexpr (requires { v.c_str(); })
    std::snprintf(buf, n, "\"%s\"", v.c_str());
  else if constexpr (requires { tl_describe(buf, n, v); })
    tl_describe(buf, n, v);
  else
    std::snprintf(buf, n, "<wartość>");
}

template <typename A, typename B> bool equal_values(A const &a, B const &b) {
  if constexpr (std::is_integral_v<A> && std::is_integral_v<B> &&
                !std::is_same_v<A, bool> && !std::is_same_v<B, bool> &&
                !is_char_like_v<A> && !is_char_like_v<B>)
    return std::cmp_equal(a, b);
  else
    return static_cast<bool>(a == b);
}

template <typename A, typename B>
void check_eq(char const *file, int line, char const *expr_a,
              char const *expr_b, A const &a, B const &b, bool fatal) {
  if (equal_values(a, b))
    return;
  char da[256];
  char db[256];
  describe(da, sizeof da, a);
  describe(db, sizeof db, b);
  report(false, file, line, "%s == %s  nie zachodzi: lewa strona = %s, prawa = %s",
         expr_a, expr_b, da, db);
  if (fatal)
    throw AbortTest{};
}

// ----------------------------------------------------------------------------
//  Obsługa awarii: przekroczenie czasu, abort, segfault.
// ----------------------------------------------------------------------------
inline void write_raw(char const *text, std::size_t length) noexcept {
  while (length > 0) {
    ssize_t const n = ::write(STDOUT_FILENO, text, length);
    if (n <= 0)
      return;
    text += n;
    length -= static_cast<std::size_t>(n);
  }
}

inline void write_raw(char const *text) noexcept {
  std::size_t length = 0;
  while (text[length] != '\0')
    ++length;
  write_raw(text, length);
}

inline void dump_current_test(char const *reason) noexcept {
  write_raw("\n[AWARIA] ");
  if (g_state.test != nullptr)
    write_raw(g_state.test->name, g_state.name_length);
  write_raw("\n         ");
  write_raw(reason);
  write_raw("\n");
  write_raw(g_log, g_log_length);
}

extern "C" inline void tl_on_alarm(int) {
  dump_current_test("przekroczono limit czasu testu (pętla nieskończona albo "
                    "zbyt duża złożoność?)");
  ::_exit(124);
}

extern "C" inline void tl_on_fatal_signal(int sig) {
  char const *reason = "sygnał krytyczny";
  switch (sig) {
  case SIGABRT:
    reason = "SIGABRT (abort: assert, std::terminate – np. wyjątek z funkcji "
             "noexcept – albo błąd wykryty przez bibliotekę standardową)";
    break;
  case SIGSEGV:
    reason = "SIGSEGV (naruszenie ochrony pamięci)";
    break;
  case SIGBUS:
    reason = "SIGBUS (błąd szyny – niepoprawny dostęp do pamięci)";
    break;
  case SIGFPE:
    reason = "SIGFPE (błąd arytmetyczny)";
    break;
  case SIGILL:
    reason = "SIGILL (niedozwolona instrukcja)";
    break;
  default:
    break;
  }
  dump_current_test(reason);
  std::signal(sig, SIG_DFL);
  std::raise(sig);
}

#ifdef TL_UNDER_ASAN
extern "C" inline void tl_on_sanitizer_death() {
  dump_current_test("sanitizer wykrył błąd (szczegóły powyżej)");
}
#endif

inline void install_crash_handlers() {
  std::signal(SIGALRM, tl_on_alarm);
  std::signal(SIGABRT, tl_on_fatal_signal);
#ifdef TL_UNDER_ASAN
  __sanitizer_set_death_callback(tl_on_sanitizer_death);
#else
  std::signal(SIGSEGV, tl_on_fatal_signal);
  std::signal(SIGBUS, tl_on_fatal_signal);
  std::signal(SIGFPE, tl_on_fatal_signal);
  std::signal(SIGILL, tl_on_fatal_signal);
#endif
}

// ----------------------------------------------------------------------------
//  Główna pętla.
// ----------------------------------------------------------------------------
inline constexpr double kDefaultTimeoutSeconds = 120.0;

inline int run_all(int argc, char **argv) {
  std::setvbuf(stdout, nullptr, _IONBF, 0);
  install_crash_handlers();

  char const *filter = argc > 1 ? argv[1] : nullptr;
  unsigned const timeout = static_cast<unsigned>(
      kDefaultTimeoutSeconds * env_double("STACK_TESTS_TIMEOUT_SCALE", 1.0));

  int total = 0, passed = 0, failed = 0, failed_strict_only = 0, skipped = 0;
  char const *program = argc > 0 ? base_name(argv[0]) : "test";
  std::printf("=== %s ===\n", program);

  for (TestCase *test = g_first; test != nullptr; test = test->next) {
    if (filter != nullptr && std::strstr(test->name, filter) == nullptr)
      continue;
    ++total;
    if (test->slow && skip_slow()) {
      ++skipped;
      std::printf("[SKIP] %s  (STACK_TESTS_SKIP_SLOW)\n", test->name);
      continue;
    }

    g_state = RunState{test, std::strlen(test->name), 0, 0};
    g_log_length = 0;
    g_log[0] = '\0';

    ::alarm(timeout);
    auto const start = std::chrono::steady_clock::now();
    try {
      test->body();
    } catch (AbortTest const &) {
      // Przerwane przez REQUIRE – błąd już zgłoszony.
    } catch (std::exception const &e) {
      report(false, nullptr, 0, "test zakończył się nieoczekiwanym wyjątkiem: %s",
             e.what());
    } catch (...) {
      report(false, nullptr, 0,
             "test zakończył się nieoczekiwanym wyjątkiem nieznanego typu");
    }
    for (Hook hook : g_after_each)
      if (hook != nullptr)
        hook();
    double const ms = std::chrono::duration<double, std::milli>(
                          std::chrono::steady_clock::now() - start)
                          .count();
    ::alarm(0);

    if (g_state.failures > kMaxReportedFailures)
      append("       ... oraz %d kolejnych błędów (pominięto)\n",
             g_state.failures - kMaxReportedFailures);

    char const *status = "[ OK ]";
    if (g_state.failures == 0) {
      ++passed;
    } else if (g_state.failures == g_state.strict_failures) {
      ++failed;
      ++failed_strict_only;
      status = "[FAIL]*";
    } else {
      ++failed;
      status = "[FAIL]";
    }
    std::printf("%s %s  (%.1f ms)\n", status, test->name, ms);
    std::fwrite(g_log, 1, g_log_length, stdout);
    g_state.test = nullptr;
  }

  std::printf("--- %s: testów %d, OK %d, błędnych %d", program, total, passed,
              failed);
  if (failed_strict_only > 0)
    std::printf(" (w tym %d tylko ścisłych, oznaczonych [FAIL]*)",
                failed_strict_only);
  if (skipped > 0)
    std::printf(", pominiętych %d", skipped);
  std::printf(" ---\n");

  if (failed > failed_strict_only)
    return 1;
  return failed > 0 ? 2 : 0;
}

} // namespace tl

// ----------------------------------------------------------------------------
//  Makra.
// ----------------------------------------------------------------------------
#define TL_CAT_(a, b) a##b
#define TL_CAT(a, b) TL_CAT_(a, b)

#define TL_REGISTER_TEST(name, strict, slow)                                   \
  static void TL_CAT(tl_test_body_, __LINE__)();                               \
  static ::tl::TestCase TL_CAT(tl_test_case_, __LINE__){                       \
      name, &TL_CAT(tl_test_body_, __LINE__), strict, slow, nullptr};          \
  static ::tl::Registrar const TL_CAT(tl_test_registrar_, __LINE__){           \
      &TL_CAT(tl_test_case_, __LINE__)};                                       \
  static void TL_CAT(tl_test_body_, __LINE__)()

#define TEST_CASE(name) TL_REGISTER_TEST(name, false, false)
#define STRICT_TEST_CASE(name) TL_REGISTER_TEST(name, true, false)
#define SLOW_TEST_CASE(name) TL_REGISTER_TEST(name, false, true)

#define FAIL(...) ::tl::report(false, __FILE__, __LINE__, __VA_ARGS__)
#define FAIL_STRICT(...) ::tl::report(true, __FILE__, __LINE__, __VA_ARGS__)
#define NOTE(...) ::tl::note(__VA_ARGS__)

#define CHECK(cond)                                                            \
  ((cond) ? (void)0                                                            \
          : ::tl::report(false, __FILE__, __LINE__, "CHECK(%s)", #cond))
#define CHECK_MSG(cond, ...)                                                   \
  ((cond) ? (void)0 : ::tl::report(false, __FILE__, __LINE__, __VA_ARGS__))
#define CHECK_STRICT(cond, ...)                                                \
  ((cond) ? (void)0 : ::tl::report(true, __FILE__, __LINE__, __VA_ARGS__))
#define CHECK_EQ(a, b)                                                         \
  ::tl::check_eq(__FILE__, __LINE__, #a, #b, (a), (b), false)

#define REQUIRE(cond)                                                          \
  do {                                                                         \
    if (!(cond)) {                                                             \
      ::tl::report(false, __FILE__, __LINE__, "REQUIRE(%s)", #cond);           \
      throw ::tl::AbortTest{};                                                 \
    }                                                                          \
  } while (false)
#define REQUIRE_MSG(cond, ...)                                                 \
  do {                                                                         \
    if (!(cond)) {                                                             \
      ::tl::report(false, __FILE__, __LINE__, __VA_ARGS__);                    \
      throw ::tl::AbortTest{};                                                 \
    }                                                                          \
  } while (false)
#define REQUIRE_EQ(a, b)                                                       \
  ::tl::check_eq(__FILE__, __LINE__, #a, #b, (a), (b), true)

#define CHECK_THROWS_AS(expr, Exception)                                       \
  do {                                                                         \
    bool tl_caught_ = false;                                                   \
    try {                                                                      \
      (void)(expr);                                                            \
    } catch (Exception const &) {                                              \
      tl_caught_ = true;                                                       \
    } catch (...) {                                                            \
      tl_caught_ = true;                                                       \
      ::tl::report(false, __FILE__, __LINE__,                                  \
                   "%s zgłosiło wyjątek innego typu niż %s", #expr,            \
                   #Exception);                                                \
    }                                                                          \
    if (!tl_caught_)                                                           \
      ::tl::report(false, __FILE__, __LINE__, "%s nie zgłosiło wyjątku %s",    \
                   #expr, #Exception);                                         \
  } while (false)

#define CHECK_NOTHROW(expr)                                                    \
  do {                                                                         \
    try {                                                                      \
      (void)(expr);                                                            \
    } catch (...) {                                                            \
      ::tl::report(false, __FILE__, __LINE__,                                  \
                   "%s zgłosiło nieoczekiwany wyjątek", #expr);                \
    }                                                                          \
  } while (false)

#ifndef TL_NO_MAIN
int main(int argc, char **argv) { return ::tl::run_all(argc, argv); }
#endif

#endif // STACK_TESTS_TESTLIB_H
