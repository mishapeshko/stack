#!/usr/bin/env bash
# =============================================================================
#  run_tests.sh – uruchamia wszystkie testy rozwiązania zadania „stack”.
#
#  Użycie:
#     ./run_tests.sh [opcje] [ścieżka/do/stack.h | katalog_z_stack.h]
#
#  Domyślnie szuka stack.h w katalogu nadrzędnym (obok task.md).
#
#  Opcje:
#     -q, --quick        tylko główna kompilacja i testy (bez sanitizerów,
#                        trybu debug biblioteki standardowej i valgrinda)
#     --no-sanitizers    pomija AddressSanitizer + UndefinedBehaviorSanitizer
#     --no-debug-stl     pomija kompilację z _GLIBCXX_DEBUG / hardening libc++
#     --no-valgrind      pomija valgrinda
#     --only 03,05       uruchamia tylko wybrane grupy testów (numery plików)
#     --filter TEKST     uruchamia tylko testy, których nazwa zawiera TEKST
#     --cxx KOMPILATOR   kompilator (domyślnie g++ – prawdziwy GCC, także
#                        g++-14/15/16; inaczej clang++). Można też: CXX=...
#     -j N               liczba równoległych kompilacji
#     -v, --verbose      pokazuje pełne wyjście programów testowych
#     -h, --help         ta pomoc
#
#  Zmienne środowiskowe przekazywane do programów testowych:
#     STACK_TESTS_TIME_SCALE=2     mnoży budżety czasowe testów złożoności
#     STACK_TESTS_TIMEOUT_SCALE=2  mnoży limit czasu pojedynczego testu (120 s)
#     STACK_TESTS_SKIP_SLOW=1      pomija testy czasowe
#
#  Kod wyjścia: 0 – wszystko zaliczone, 1 – błąd w teście WYMAGANYM,
#               2 – błędy tylko w testach ŚCISŁYCH.
#  Logi i pliki wykonywalne: katalog build/ obok skryptu (BUILD_DIR=...).
#  Skrypt działa w bashu 3.2 (macOS) i nowszych (Linux).
# =============================================================================

SCRIPT_DIR=$(cd "$(dirname "$0")" && pwd)
ROOT_DIR=$(cd "$SCRIPT_DIR/.." && pwd)

QUICK=0
RUN_SAN=1
RUN_DEBUG=1
RUN_VALGRIND=1
ONLY=""
FILTER=""
JOBS=""
VERBOSE=0
STACK_H="${STACK_H:-}"
USER_CXX="${CXX:-}"

usage() { awk 'NR > 1 && /^#/ { sub(/^# ?/, ""); if ($0 !~ /^=+$/) print; next } NR > 1 { exit }' "$0"; }

while [ $# -gt 0 ]; do
  case "$1" in
  -h | --help) usage; exit 0 ;;
  -q | --quick) QUICK=1 ;;
  --no-sanitizers) RUN_SAN=0 ;;
  --no-debug-stl) RUN_DEBUG=0 ;;
  --no-valgrind) RUN_VALGRIND=0 ;;
  --only) shift; ONLY="$1" ;;
  --filter) shift; FILTER="$1" ;;
  --cxx) shift; USER_CXX="$1" ;;
  -j) shift; JOBS="$1" ;;
  -v | --verbose) VERBOSE=1 ;;
  -*) echo "Nieznana opcja: $1" >&2; usage >&2; exit 64 ;;
  *) STACK_H="$1" ;;
  esac
  shift
done
if [ "$QUICK" = 1 ]; then RUN_SAN=0; RUN_DEBUG=0; RUN_VALGRIND=0; fi

# ---- Wygląd ------------------------------------------------------------------
if [ -t 1 ]; then
  C_RED=$(printf '\033[31m'); C_GREEN=$(printf '\033[32m')
  C_YELLOW=$(printf '\033[33m'); C_BOLD=$(printf '\033[1m'); C_OFF=$(printf '\033[0m')
else
  C_RED=""; C_GREEN=""; C_YELLOW=""; C_BOLD=""; C_OFF=""
fi
section() { printf '\n%s==== %s ====%s\n' "$C_BOLD" "$1" "$C_OFF"; }
info() { printf '   %s\n' "$1"; }

# ---- Wyniki (kategorie: REQ – wymagane, STRICT – ścisłe, QUAL – jakość) ------
REQ_LINES=(); STRICT_LINES=(); QUAL_LINES=()
REQ_FAIL=0; STRICT_FAIL=0; QUAL_WARN=0

# record KATEGORIA STATUS OPIS ; STATUS: OK | FAIL | SKIP | NOTE
record() {
  local tag
  case "$2" in
  OK) tag="${C_GREEN}[ OK ]${C_OFF}" ;;
  FAIL) tag="${C_RED}[FAIL]${C_OFF}" ;;
  SKIP) tag="${C_YELLOW}[SKIP]${C_OFF}" ;;
  NOTE) tag="${C_YELLOW}[UWAGA]${C_OFF}" ;;
  esac
  case "$1" in
  REQ) REQ_LINES+=("$tag $3"); [ "$2" = FAIL ] && REQ_FAIL=$((REQ_FAIL + 1)) ;;
  STRICT) STRICT_LINES+=("$tag $3"); [ "$2" = FAIL ] && STRICT_FAIL=$((STRICT_FAIL + 1)) ;;
  QUAL) QUAL_LINES+=("$tag $3"); [ "$2" != OK ] && QUAL_WARN=$((QUAL_WARN + 1)) ;;
  esac
  return 0
}

# ---- Narzędzia ---------------------------------------------------------------
if command -v timeout >/dev/null 2>&1; then TIMEOUT_CMD=timeout
elif command -v gtimeout >/dev/null 2>&1; then TIMEOUT_CMD=gtimeout
else TIMEOUT_CMD=""; fi

# with_timeout SEKUNDY polecenie... (po przekroczeniu: kod 124 lub 142)
with_timeout() {
  local secs=$1
  shift
  if [ -n "$TIMEOUT_CMD" ]; then
    "$TIMEOUT_CMD" -k 10 "$secs" "$@"
  else
    perl -e 'alarm shift @ARGV; exec @ARGV or die "exec: $!\n"' "$secs" "$@"
  fi
}

if [ -z "$JOBS" ]; then
  JOBS=$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 2)
  [ "$JOBS" -gt 6 ] 2>/dev/null && JOBS=6
fi

JOB_PIDS=()
start_job() { # uruchamia polecenie w tle, najwyżej JOBS naraz
  "$@" &
  JOB_PIDS+=($!)
  if [ "${#JOB_PIDS[@]}" -ge "$JOBS" ]; then wait_jobs; fi
}
wait_jobs() {
  local p
  if [ "${#JOB_PIDS[@]}" -gt 0 ]; then
    for p in "${JOB_PIDS[@]}"; do wait "$p"; done
  fi
  JOB_PIDS=()
}

group_name() {
  case "$1" in
  01) echo "interfejs (sygnatury, noexcept, const, iterator)" ;;
  02) echo "podstawowe operacje" ;;
  03) echo "iteratory" ;;
  04) echo "kopiowanie przy modyfikowaniu (COW)" ;;
  05) echo "odporność na wyjątki" ;;
  06) echo "złożoność" ;;
  07) echo "pamięć" ;;
  08) echo "losowe ciągi operacji z modelem" ;;
  *) echo "" ;;
  esac
}

selected() { # selected NUMER – czy grupa jest wybrana opcją --only
  local item
  [ -z "$ONLY" ] && return 0
  for item in $(echo "$ONLY" | tr ',' ' '); do
    case "$item" in *[!0-9]* | "") continue ;; esac
    [ "$((10#$item))" = "$((10#$1))" ] && return 0
  done
  return 1
}

# ---- Znalezienie stack.h -----------------------------------------------------
section "Rozwiązanie"
if [ -z "$STACK_H" ]; then
  for cand in "$ROOT_DIR/stack.h" "$SCRIPT_DIR/stack.h" "$(pwd)/stack.h"; do
    if [ -f "$cand" ]; then STACK_H="$cand"; break; fi
  done
fi
[ -n "$STACK_H" ] && [ -d "$STACK_H" ] && STACK_H="$STACK_H/stack.h"
if [ -z "$STACK_H" ] || [ ! -f "$STACK_H" ]; then
  echo "${C_RED}Nie znaleziono pliku stack.h.${C_OFF}"
  echo "Umieść go w $ROOT_DIR albo podaj ścieżkę: $0 ścieżka/do/stack.h"
  exit 1
fi
STACK_H=$(cd "$(dirname "$STACK_H")" && pwd)/$(basename "$STACK_H")
info "plik: $STACK_H"
if [ "$(basename "$STACK_H")" = "stack.h" ]; then
  record REQ OK "plik rozwiązania nazywa się stack.h"
else
  record REQ FAIL "plik rozwiązania musi nazywać się stack.h (−1 pkt za złą nazwę)"
fi

BUILD_DIR="${BUILD_DIR:-$SCRIPT_DIR/build}"
mkdir -p "$BUILD_DIR"
INC_DIR="$BUILD_DIR/include"
LOG_DIR="$BUILD_DIR/logs"
rm -rf "$INC_DIR" "$LOG_DIR" "$BUILD_DIR/main" "$BUILD_DIR/asan" \
  "$BUILD_DIR/debug" "$BUILD_DIR/checks" "$BUILD_DIR/example"
mkdir -p "$INC_DIR" "$LOG_DIR" "$BUILD_DIR/main" "$BUILD_DIR/checks"
cp "$STACK_H" "$INC_DIR/stack.h"

# ---- Kompilator --------------------------------------------------------------
is_gcc() {
  local v
  v=$("$1" --version 2>/dev/null) || return 1
  echo "$v" | grep -qi clang && return 1
  echo "$v" | head -n 1 | grep -qiE 'g\+\+|gcc'
}
CXX=""
if [ -n "$USER_CXX" ]; then
  CXX="$USER_CXX"
else
  for c in g++ g++-14 g++-15 g++-16 g++-13; do
    if command -v "$c" >/dev/null 2>&1 && is_gcc "$c"; then CXX="$c"; break; fi
  done
  if [ -z "$CXX" ]; then
    for c in clang++ c++; do
      if command -v "$c" >/dev/null 2>&1; then CXX="$c"; break; fi
    done
  fi
fi
if [ -z "$CXX" ] || ! command -v "$CXX" >/dev/null 2>&1; then
  echo "${C_RED}Nie znaleziono kompilatora C++ (ustaw CXX=...).${C_OFF}"
  exit 1
fi
CXX_VERSION=$("$CXX" --version 2>/dev/null | head -n 1)
info "kompilator: $CXX ($CXX_VERSION)"
if is_gcc "$CXX"; then
  case "$CXX_VERSION" in
  *" 14."*) ;;
  *) info "${C_YELLOW}uwaga:${C_OFF} na maszynie students jest g++ 14.2 – wyniki (zwłaszcza ostrzeżenia) mogą się nieco różnić" ;;
  esac
else
  info "${C_YELLOW}uwaga:${C_OFF} to nie jest GCC; na maszynie students rozwiązanie kompiluje g++ 14.2"
fi
OFFICIAL_FLAGS="-Wall -Wextra -O2 -std=c++23"
CPP_LIB=libstdc++
if echo '#include <cstddef>' | "$CXX" -std=c++23 -x c++ -E -dM - 2>/dev/null | grep -q _LIBCPP_VERSION; then
  CPP_LIB=libc++
fi

# ---- Analiza statyczna (heurystyki jakości) ---------------------------------
section "Analiza tekstu stack.h (heurystyki)"
LINT_OUT="$LOG_DIR/lint.txt"
perl - "$INC_DIR/stack.h" >"$LINT_OUT" 2>&1 <<'PERL'
use strict;
use warnings;
my $file = shift;
open(my $fh, '<', $file) or die "nie można otworzyć $file\n";
my $raw = do { local $/; <$fh> };
close $fh;
my @raw_lines = split /\n/, $raw, -1;

# Usunięcie literałów napisowych i komentarzy (z zachowaniem numeracji linii).
my $code = $raw;
$code =~ s{"(?:\\.|[^"\\\n])*"}{""}g;
$code =~ s{'(?:\\.|[^'\\\n])'}{' '}g;
$code =~ s{/\*.*?\*/}{ my $c = $&; $c =~ s/[^\n]/ /g; $c }gse;
$code =~ s{//[^\n]*}{}g;
my @lines = split /\n/, $code, -1;

sub say_note { print "NOTE\t$_[0]\n"; }
sub say_ok { print "OK\t$_[0]\n"; }

# 1. Header guard.
my @pp = grep { /\S/ } @lines;
if (@pp >= 3 && $pp[0] =~ /^\s*#\s*ifndef\s+(\w+)/) {
  my $g = $1;
  if ($pp[1] =~ /^\s*#\s*define\s+\Q$g\E\b/ && $pp[-1] =~ /^\s*#\s*endif/) {
    say_ok("header guard ($g)");
  } else {
    say_note("header guard niekompletny (#ifndef bez pasującego #define na początku lub #endif na końcu)");
  }
} elsif ($code =~ /#\s*pragma\s+once/) {
  say_note("#pragma once zamiast klasycznego header guard (#ifndef/#define/#endif) – sprawdź wymagania prowadzącego");
} else {
  say_note("brak header guard");
}

# 2. using namespace.
my $found = 0;
for my $i (0 .. $#lines) {
  if ($lines[$i] =~ /\busing\s+namespace\b/) {
    say_note(sprintf("linia %d: „using namespace” w pliku nagłówkowym zaśmieca przestrzeń nazw", $i + 1));
    $found = 1;
  }
}
say_ok("brak „using namespace”") unless $found;

# 3. Jawne new / delete.
$found = 0;
for my $i (0 .. $#lines) {
  my $l = $lines[$i];
  (my $t = $l) =~ s/\boperator\s+(new|delete)\b//g;
  $t =~ s/=\s*delete\b//g;
  if ($t =~ /(^|[^\w])new\b/) {
    say_note(sprintf("linia %d: jawne użycie operatora new (zalecane std::make_shared): %s", $i + 1, trim($raw_lines[$i])));
    $found = 1;
  }
  if ($t =~ /(^|[^\w])delete\b/) {
    say_note(sprintf("linia %d: jawne użycie delete: %s", $i + 1, trim($raw_lines[$i])));
    $found = 1;
  }
}
say_ok("brak jawnego new/delete") unless $found;

# 4. Wypisywanie, rzutowania, lokalne include.
for my $i (0 .. $#lines) {
  my $l = $lines[$i];
  say_note(sprintf("linia %d: wypisywanie na wyjście w nagłówku (pozostałość po debugowaniu?)", $i + 1))
    if $l =~ /\bstd::(cout|cerr|clog|printf|puts)\b|\b(printf|puts)\s*\(/;
  say_note(sprintf("linia %d: const_cast – sprawdź, czy nie łamie poprawności const", $i + 1))
    if $l =~ /\bconst_cast\b/;
  say_note(sprintf("linia %d: reinterpret_cast", $i + 1)) if $l =~ /\breinterpret_cast\b/;
  if ($raw_lines[$i] =~ /^\s*#\s*include\s*"([^"]+)"/) {
    say_note(sprintf("linia %d: dołączanie lokalnego pliku \"%s\" – rozwiązanie ma być w jednym pliku stack.h", $i + 1, $1));
  }
}

# 5. #include – zbędne i brakujące (heurystyka po nazwach z std::).
my %uses = (
  'memory' => qr/std::(shared_ptr|make_shared|unique_ptr|make_unique|weak_ptr|allocator\b|addressof|enable_shared_from_this|allocate_shared|owner_less|construct_at|destroy_at|uninitialized_\w+)/,
  'map' => qr/std::(multi)?map\b/,
  'list' => qr/std::list\b/,
  'forward_list' => qr/std::forward_list\b/,
  'vector' => qr/std::vector\b/,
  'deque' => qr/std::deque\b/,
  'set' => qr/std::(multi)?set\b/,
  'unordered_map' => qr/std::unordered_(multi)?map\b/,
  'unordered_set' => qr/std::unordered_(multi)?set\b/,
  'stack' => qr/std::stack\b/,
  'queue' => qr/std::(priority_)?queue\b/,
  'stdexcept' => qr/std::(invalid_argument|logic_error|out_of_range|runtime_error|length_error|domain_error|range_error|overflow_error|underflow_error)\b/,
  'utility' => qr/std::(pair|make_pair|move|forward|swap|exchange|as_const|declval|in_place\w*|integer_sequence|index_sequence\w*|piecewise_construct|cmp_\w+|to_underlying|unreachable)\b/,
  'functional' => qr/std::(less|greater|less_equal|greater_equal|equal_to|not_equal_to|function|reference_wrapper|ref|cref|hash|invoke\w*|bind\w*|not_fn|identity|compare_three_way)\b/,
  'iterator' => qr/std::(iterator_traits|\w+_iterator_tag|prev|next|advance|distance|reverse_iterator|default_sentinel\w*|iter_\w+|(forward|input|bidirectional|random_access|contiguous)_iterator\b|incrementable|weakly_incrementable|sentinel_for|indirectly_\w+|make_reverse_iterator|move_iterator)/,
  'cstddef' => qr/\b(std::)?(size_t|ptrdiff_t|nullptr_t|max_align_t)\b|std::byte\b/,
  'cstdint' => qr/\b(std::)?u?int(8|16|32|64|ptr|max)_t\b|\b(std::)?u?int_(fast|least)\d+_t\b/,
  'algorithm' => qr/std::(ranges::)?(find\w*|sort|stable_sort|min|max|minmax|copy\w*|fill\w*|transform|for_each|count\w*|remove\w*|reverse\w*|lower_bound|upper_bound|equal_range|binary_search|unique\w*|any_of|all_of|none_of|min_element|max_element|move_backward|rotate|partition\w*|equal|mismatch|lexicographical_compare|search\w*|replace\w*|generate\w*|swap_ranges|iter_swap|clamp)\b/,
  'cassert' => qr/\bassert\s*\(/,
  'concepts' => qr/std::(same_as|derived_from|convertible_to|integral|floating_point|regular|semiregular|copyable|movable|totally_ordered\w*|equality_comparable\w*|invocable|regular_invocable|predicate|relation|strict_weak_order|default_initializable|copy_constructible|move_constructible|destructible|constructible_from|common_with|assignable_from|swappable\w*|boolean_testable)\b/,
  'type_traits' => qr/std::(is_\w+|enable_if\w*|conditional\w*|decay\w*|remove_\w+|add_\w+|common_type\w*|invoke_result\w*|underlying_type\w*|integral_constant|true_type|false_type|void_t|conjunction\w*|disjunction\w*|negation\w*|type_identity\w*|bool_constant)\b/,
  'optional' => qr/std::(optional|nullopt|make_optional)\b/,
  'tuple' => qr/std::(tuple|tie|make_tuple|forward_as_tuple|get|apply|tuple_size|tuple_element)\b/,
  'string' => qr/std::(string|to_string|wstring|basic_string)\b/,
  'compare' => qr/std::(strong_ordering|weak_ordering|partial_ordering|compare_three_way\w*|three_way_comparable\w*|is_(eq|neq|lt|lteq|gt|gteq))\b/,
  'exception' => qr/std::(exception\b|exception_ptr|current_exception|rethrow_exception|make_exception_ptr|terminate|uncaught_exceptions|nested_exception|throw_with_nested|rethrow_if_nested)/,
  'new' => qr/std::(bad_alloc|nothrow|launder|align_val_t|bad_array_new_length|hardware_\w+)\b/,
  'cstdlib' => qr/std::(malloc|free|abort|exit|calloc|realloc|quick_exit)\b/,
  'limits' => qr/std::numeric_limits\b/,
  'ranges' => qr/std::(ranges|views)::/,
  'iostream' => qr/std::(cout|cerr|cin|clog|endl)\b/,
  'ostream' => qr/std::(ostream|endl|flush)\b/,
  'istream' => qr/std::istream\b/,
  'sstream' => qr/std::(stringstream|ostringstream|istringstream)\b/,
  'cstdio' => qr/std::(printf|fprintf|puts|snprintf|FILE)\b/,
  'initializer_list' => qr/std::initializer_list\b/,
  'array' => qr/std::array\b/,
  'span' => qr/std::span\b/,
  'variant' => qr/std::(variant|visit|monostate|holds_alternative|get_if)\b/,
  'any' => qr/std::(any|any_cast)\b/,
  'numeric' => qr/std::(accumulate|iota|reduce|gcd|lcm|midpoint|partial_sum|inner_product|transform_\w+|exclusive_scan|inclusive_scan)\b/,
  'cstring' => qr/std::(memcpy|memset|strlen|strcmp|memmove|memcmp)\b/,
);
# Brak #include, choć nazwa jest używana – tylko dla nazw dostępnych
# wyłącznie (wg standardu) przez dany nagłówek.
my %needs = map { $_ => 1 } qw(memory map list vector deque set unordered_map
  stdexcept functional iterator optional tuple string algorithm cassert
  concepts type_traits limits);

my %included;
my $bad_includes = 0;
for my $i (0 .. $#raw_lines) {
  next unless $raw_lines[$i] =~ /^\s*#\s*include\s*<([^>]+)>/;
  my $h = $1;
  $included{$h} = 1;
  if ($h eq 'bits/stdc++.h') {
    say_note(sprintf("linia %d: #include <bits/stdc++.h> – niedopuszczalne (niestandardowe, nadmiarowe)", $i + 1));
    $bad_includes++;
    next;
  }
  if ($h eq 'iostream') {
    say_note(sprintf("linia %d: #include <iostream> w nagłówku kontenera – prawdopodobnie zbędny", $i + 1));
    $bad_includes++;
    next;
  }
  if (exists $uses{$h}) {
    unless ($code =~ $uses{$h}) {
      say_note(sprintf("linia %d: #include <%s> wygląda na zbędny (nie znaleziono użycia nazw z tego nagłówka z przedrostkiem std::)", $i + 1, $h));
      $bad_includes++;
    }
  }
}
for my $h (sort keys %needs) {
  next if $included{$h};
  if ($code =~ $uses{$h}) {
    say_note(sprintf("używa nazw z <%s> (np. %s), ale go nie dołącza – polega na dołączeniach przechodnich", $h, $&));
    $bad_includes++;
  }
}
say_ok("dołączane nagłówki wyglądają na potrzebne") unless $bad_includes;

# 6. Deklaracje poza klasą stack (globalne / w przestrzeni nazw cxx).
{
  my $depth = 0;           # głębokość nawiasów klamrowych
  my @ns;                  # stos: 1 = blok przestrzeni nazw, 0 = inny blok
  my $chunk = '';
  my $chunk_line = 0;
  my $issues = 0;
  for my $i (0 .. $#lines) {
    my $l = $lines[$i];
    next if $l =~ /^\s*#/;   # dyrektywy preprocesora
    for my $ch (split //, $l) {
      my $at_ns_level = !grep { $_ == 0 } @ns;   # tylko przestrzenie nazw nad nami
      if ($at_ns_level) {
        $chunk_line = $i + 1 if $chunk !~ /\S/ && $ch =~ /\S/;
        $chunk .= $ch;
      }
      if ($ch eq '{') {
        my $is_ns = $at_ns_level && $chunk =~ /\bnamespace\b[^;{}]*\{$/;
        push @ns, $is_ns ? 1 : 0;
        $chunk = '' if $is_ns;
      } elsif ($ch eq '}') {
        my $was = pop @ns;
        $was = 1 unless defined $was;
        if ($was == 1) {            # koniec przestrzeni nazw
          $chunk = '';
        } elsif (!grep { $_ == 0 } @ns) {   # koniec bloku na poziomie przestrzeni nazw
          check_chunk($chunk, $chunk_line, \$issues);
          $chunk = '';
        }
      } elsif ($ch eq ';' && $at_ns_level) {
        check_chunk($chunk, $chunk_line, \$issues);
        $chunk = '';
      }
    }
    $chunk .= "\n" if !grep { $_ == 0 } @ns;
  }
  say_ok("poza klasą stack nie ma pomocniczych deklaracji") unless $issues;
}

sub check_chunk {
  my ($c, $line, $issues) = @_;
  (my $t = $c) =~ s/\s+/ /g;
  $t = trim($t);
  return if $t eq '' || $t eq ';' || $t eq '}';
  return if $t =~ /^}?\s*;?$/;
  return if $t =~ /^using\s+namespace\b/;                 # zgłoszone osobno
  return if $t =~ /\b(class|struct)\s+stack\b/;          # definicja / deklaracja stack
  return if $t =~ /\bstack\s*<[^;{]*>\s*::/;              # składowa definiowana poza klasą
  my $short = length($t) > 90 ? substr($t, 0, 87) . '...' : $t;
  say_note(sprintf("linia %d: deklaracja poza klasą stack: „%s” – funkcje i struktury pomocnicze powinny być prywatne w klasie", $line, $short));
  $$issues++;
}

# 7. Formatowanie: długie linie, tabulatory.
my $long = grep { length($_) > 100 } @raw_lines;
my $tabs = grep { /\t/ } @raw_lines;
say_note("$long linii dłuższych niż 100 znaków") if $long;
say_note("$tabs linii z tabulatorami") if $tabs;

sub trim { my $s = shift; $s =~ s/^\s+|\s+$//g; return $s; }
PERL
if [ -s "$LINT_OUT" ]; then
  while IFS="$(printf '\t')" read -r kind text; do
    case "$kind" in
    OK) info "${C_GREEN}ok${C_OFF}    $text"; record QUAL OK "$text" ;;
    NOTE) info "${C_YELLOW}uwaga${C_OFF} $text"; record QUAL NOTE "$text" ;;
    *) info "$kind $text" ;;
    esac
  done <"$LINT_OUT"
else
  info "(analiza niedostępna – brak perla?)"
fi

# ---- Kompilacja ---------------------------------------------------------------
# compile NAZWA ŹRÓDŁO WYJŚCIE flagi... ; wynik: $LOG_DIR/NAZWA.log i .rc
compile() {
  local name=$1 src=$2 out=$3
  shift 3
  "$CXX_FOR_BUILD" "$@" -I"$INC_DIR" "$src" -o "$out" >"$LOG_DIR/$name.log" 2>&1
  echo $? >"$LOG_DIR/$name.rc"
}

TESTS=()
for f in "$SCRIPT_DIR"/test_*.cpp; do
  [ -f "$f" ] || continue
  n=$(basename "$f" .cpp | sed 's/^test_\([0-9]*\).*/\1/')
  selected "$n" && TESTS+=("$(basename "$f" .cpp)")
done
if [ "${#TESTS[@]}" -eq 0 ]; then
  echo "Nie wybrano żadnych testów (--only $ONLY)."
  exit 1
fi

CHECKS="minimal_types explicit_instantiation value_without_move header_guard global_namespace cxx_namespace_pair.fail cxx_namespace_move.fail"

section "Kompilacja ($CXX $OFFICIAL_FLAGS, równolegle: $JOBS)"
CXX_FOR_BUILD="$CXX"
for t in "${TESTS[@]}"; do
  start_job compile "main_$t" "$SCRIPT_DIR/$t.cpp" "$BUILD_DIR/main/$t" $OFFICIAL_FLAGS
done
for c in $CHECKS; do
  start_job compile "check_$c" "$SCRIPT_DIR/compile_checks/$c.cpp" "$BUILD_DIR/checks/$c" $OFFICIAL_FLAGS
done
wait_jobs

# Ostrzeżenia z pliku stack.h (za ostrzeżenia odejmowany jest punkt).
WARN_FILE="$LOG_DIR/warnings_stack_h.txt"
: >"$WARN_FILE"
COMPILE_FAILED=0
for t in "${TESTS[@]}"; do
  rc=$(cat "$LOG_DIR/main_$t.rc")
  grep -E 'stack\.h:[0-9]+:[0-9]+: warning:' "$LOG_DIR/main_$t.log" >>"$WARN_FILE"
  if [ "$rc" != 0 ]; then
    COMPILE_FAILED=$((COMPILE_FAILED + 1))
    info "${C_RED}błąd kompilacji${C_OFF} $t.cpp (pełny log: $LOG_DIR/main_$t.log):"
    grep -E 'error' "$LOG_DIR/main_$t.log" | head -n 15 | sed 's/^/      /'
  else
    info "${C_GREEN}ok${C_OFF} $t"
  fi
  if grep -E ': warning:' "$LOG_DIR/main_$t.log" | grep -vqE 'stack\.h:'; then
    info "${C_YELLOW}uwaga${C_OFF} ostrzeżenia w plikach testów ($t) – to problem testów, nie rozwiązania:"
    grep -E ': warning:' "$LOG_DIR/main_$t.log" | grep -vE 'stack\.h:' | head -n 5 | sed 's/^/      /'
  fi
done
if [ "$COMPILE_FAILED" = 0 ]; then
  record REQ OK "kompilacja wszystkich programów testowych ($CXX)"
else
  record REQ FAIL "kompilacja: $COMPILE_FAILED programów testowych się nie kompiluje (logi: $LOG_DIR/main_*.log)"
fi

# Testy kompilacyjne.
check_result() { # check_result NAZWA KATEGORIA OCZEKIWANIE(ok|fail) OPIS_OK OPIS_BŁĘDU
  local rc
  rc=$(cat "$LOG_DIR/check_$1.rc")
  grep -E 'stack\.h:[0-9]+:[0-9]+: warning:' "$LOG_DIR/check_$1.log" >>"$WARN_FILE"
  if { [ "$3" = ok ] && [ "$rc" = 0 ]; } || { [ "$3" = fail ] && [ "$rc" != 0 ]; }; then
    record "$2" OK "$4"
  else
    if [ "$2" = QUAL ]; then record QUAL NOTE "$5"; else record "$2" FAIL "$5"; fi
    if [ "$3" = ok ]; then
      info "${C_RED}błąd${C_OFF} compile_checks/$1.cpp:"
      grep -E 'error' "$LOG_DIR/check_$1.log" | head -n 10 | sed 's/^/      /'
    fi
  fi
}
check_result minimal_types REQ ok \
  "działa z typami minimalnymi (V: tylko konstruktor kopiujący i destruktor)" \
  "nie kompiluje się z typami minimalnymi z treści – wymaga od K, V lub C więcej, niż gwarantuje treść (compile_checks/minimal_types.cpp)"
check_result explicit_instantiation STRICT ok \
  "jawna konkretyzacja wszystkich składowych z typami minimalnymi" \
  "jawna konkretyzacja (template class cxx::stack<...>) z typami minimalnymi się nie kompiluje – któraś składowa wymaga więcej od K/V/C (compile_checks/explicit_instantiation.cpp)"
check_result value_without_move STRICT ok \
  "V z usuniętym konstruktorem przenoszącym" \
  "V z jawnie usuniętym konstruktorem przenoszącym – stos przenosi wartości, a wolno je tylko kopiować (compile_checks/value_without_move.cpp)"
check_result header_guard QUAL ok "wielokrotne #include \"stack.h\" (header guard)" \
  "wielokrotne dołączenie stack.h nie kompiluje się – brak header guard"
check_result global_namespace QUAL ok "brak zaśmiecania globalnej przestrzeni nazw" \
  "stack.h wprowadza nazwy do globalnej przestrzeni nazw (using namespace std / using std::... poza klasą?) – compile_checks/global_namespace.cpp"
check_result cxx_namespace_pair.fail QUAL fail "przestrzeń nazw cxx nie widzi std::pair" \
  "w przestrzeni nazw cxx widać std::pair (using namespace std / using std::pair w namespace cxx)"
check_result cxx_namespace_move.fail QUAL fail "przestrzeń nazw cxx nie widzi std::move" \
  "w przestrzeni nazw cxx widać std::move (using namespace std / using std::move w namespace cxx)"

# Samowystarczalność nagłówka przy libc++ bez dołączeń przechodnich.
if command -v clang++ >/dev/null 2>&1 &&
  echo 'int main(){}' | clang++ -std=c++23 -stdlib=libc++ -x c++ - -o "$BUILD_DIR/checks/libcxx_probe" >/dev/null 2>&1; then
  if clang++ -std=c++23 -stdlib=libc++ -D_LIBCPP_REMOVE_TRANSITIVE_INCLUDES -Wall -Wextra \
    -I"$INC_DIR" "$SCRIPT_DIR/compile_checks/minimal_types.cpp" \
    -o "$BUILD_DIR/checks/minimal_types_libcxx" >"$LOG_DIR/check_libcxx.log" 2>&1; then
    record QUAL OK "stack.h dołącza wszystkie potrzebne nagłówki (sprawdzone z libc++ bez dołączeń przechodnich)"
  else
    record QUAL NOTE "z libc++ (bez dołączeń przechodnich) stack.h się nie kompiluje – brakuje #include? (log: $LOG_DIR/check_libcxx.log)"
  fi
fi

# ---- Uruchamianie testów -----------------------------------------------------
# run_suite KONFIGURACJA KATALOG_BIN KATEGORIA_AWARII polecenie_prefiks...
# Wyniki: zmienne RESULT_<test>_<konfiguracja>
show_output() {
  if [ "$VERBOSE" = 1 ]; then
    sed 's/^/      /' "$1"
  else
    grep -vE '^\[ OK \]|^=== ' "$1" | sed 's/^/      /'
  fi
}

# run_test KATALOG_BIN ZNACZNIK TEST LIMIT_S [prefiks...] ; ustawia LAST_RC, LAST_LOG
run_test() {
  local config=$1 tag=$2 t=$3 limit=$4
  shift 4
  local bin="$BUILD_DIR/$config/$t" log="$LOG_DIR/run_${tag}_$t.log"
  if [ -n "$FILTER" ]; then
    with_timeout "$limit" "$@" "$bin" "$FILTER" >"$log" 2>&1
  else
    with_timeout "$limit" "$@" "$bin" >"$log" 2>&1
  fi
  LAST_RC=$?
  LAST_LOG=$log
}

summary_counts() { # z linii „--- prog: testów N, OK M, ...” robi „M/N”
  sed -n 's/^--- .*: testów \([0-9]*\), OK \([0-9]*\).*/\2\/\1/p' "$1" | tail -n 1
}

describe_rc() {
  case "$1" in
  0) echo "ok" ;;
  1) echo "błędy w testach" ;;
  2) echo "błędy tylko w testach ścisłych" ;;
  123) echo "valgrind wykrył błędy pamięci" ;;
  124 | 137 | 142) echo "przekroczony limit czasu" ;;
  134) echo "awaria: SIGABRT" ;;
  136) echo "awaria: SIGFPE" ;;
  138) echo "awaria: SIGBUS" ;;
  139) echo "awaria: SIGSEGV" ;;
  *) echo "kod wyjścia $1" ;;
  esac
}

COW_OK=unknown
section "Testy (konfiguracja główna: $OFFICIAL_FLAGS)"
for t in "${TESTS[@]}"; do
  n=$(echo "$t" | sed 's/^test_\([0-9]*\).*/\1/')
  label="$n $(group_name "$n")"
  if [ "$(cat "$LOG_DIR/main_$t.rc")" != 0 ]; then
    record REQ FAIL "$label – nie kompiluje się"
    [ "$n" = 04 ] && COW_OK=no
    continue
  fi
  run_test main main "$t" 1800
  rc=$LAST_RC
  echo "$rc" >"$LOG_DIR/rc_main_$t"
  counts=$(summary_counts "$LAST_LOG")
  printf '   %s: %s %s\n' "$label" "$(describe_rc $rc)" "${counts:+($counts)}"
  if [ "$rc" != 0 ] || [ "$VERBOSE" = 1 ]; then show_output "$LAST_LOG"; fi
  case "$rc" in
  0) record REQ OK "$label ${counts}" ;;
  2) record REQ OK "$label ${counts} (testy wymagane)"
     record STRICT FAIL "$label – błędy w testach ścisłych (log: $LAST_LOG)" ;;
  *) record REQ FAIL "$label – $(describe_rc $rc) ${counts} (log: $LAST_LOG)" ;;
  esac
  if [ "$n" = 04 ]; then
    if [ "$rc" = 0 ] || [ "$rc" = 2 ]; then COW_OK=yes; else COW_OK=no; fi
  fi
done
[ "$STRICT_FAIL" = 0 ] && record STRICT OK "testy ścisłe w programach testowych"

# ---- Przykład z treści (oficjalne polecenie kompilacji) ---------------------
section "stack_example.cpp (g++ -Wall -Wextra -O2 -std=c++23 *.cpp)"
EXAMPLE_SRC=""
for cand in "$(dirname "$STACK_H")/stack_example.cpp" "$ROOT_DIR/stack_example.cpp"; do
  if [ -f "$cand" ]; then EXAMPLE_SRC="$cand"; break; fi
done
EXAMPLE_BIN=""
if [ -z "$EXAMPLE_SRC" ]; then
  record REQ SKIP "stack_example.cpp – nie znaleziono pliku"
else
  mkdir -p "$BUILD_DIR/example"
  cp "$STACK_H" "$BUILD_DIR/example/stack.h"
  cp "$EXAMPLE_SRC" "$BUILD_DIR/example/stack_example.cpp"
  if (cd "$BUILD_DIR/example" && "$CXX" $OFFICIAL_FLAGS *.cpp) >"$LOG_DIR/example_compile.log" 2>&1; then
    EXAMPLE_BIN="$BUILD_DIR/example/a.out"
    # Do punktacji liczą się tylko ostrzeżenia ze stack.h. Ostrzeżenia w samym
    # stack_example.cpp zależą od wersji kompilatora (np. -Wdangling-reference
    # w GCC 13/14 przy „int &ref2 = stack1.front(7);”) – tylko informujemy.
    grep -E 'stack\.h:[0-9]+:[0-9]+: warning:' "$LOG_DIR/example_compile.log" >>"$WARN_FILE"
    if grep -E ': warning:' "$LOG_DIR/example_compile.log" | grep -vqE 'stack\.h:[0-9]+:[0-9]+: warning:'; then
      record QUAL NOTE "ostrzeżenia kompilatora poza stack.h przy kompilacji stack_example.cpp (log: $LOG_DIR/example_compile.log) – zwykle zależą od wersji kompilatora i dotyczą każdego rozwiązania; sprawdź, czy nie wynikają z sygnatur w stack.h"
    fi
    if [ "$COW_OK" = no ]; then
      record REQ SKIP "stack_example.cpp – nie uruchomiono: testy COW nie przeszły (milion kopii stosu bez współdzielenia wyczerpałby pamięć)"
      EXAMPLE_BIN=""
    elif [ "$COW_OK" = unknown ]; then
      record REQ SKIP "stack_example.cpp – nie uruchomiono: grupa 04 (COW) nie była testowana (--only)"
      EXAMPLE_BIN=""
    else
      (cd "$BUILD_DIR/example" && { ulimit -v 8000000 2>/dev/null; with_timeout 300 ./a.out; }) \
        >"$LOG_DIR/example_run.log" 2>&1
      rc=$?
      if [ "$rc" = 0 ]; then
        record REQ OK "stack_example.cpp kompiluje się oficjalnym poleceniem i działa poprawnie"
        info "${C_GREEN}ok${C_OFF}"
      else
        record REQ FAIL "stack_example.cpp – $(describe_rc $rc) (log: $LOG_DIR/example_run.log)"
        info "${C_RED}$(describe_rc $rc)${C_OFF}"
        head -n 20 "$LOG_DIR/example_run.log" | sed 's/^/      /'
      fi
    fi
  else
    record REQ FAIL "stack_example.cpp nie kompiluje się oficjalnym poleceniem (log: $LOG_DIR/example_compile.log)"
    grep -E 'error' "$LOG_DIR/example_compile.log" | head -n 15 | sed 's/^/      /'
  fi
fi

# Ostrzeżenia kompilatora w stack.h – podsumowanie.
if [ -s "$WARN_FILE" ]; then
  nwarn=$(sed 's/^.*stack\.h:/stack.h:/' "$WARN_FILE" | sort -u | wc -l | tr -d ' ')
  record REQ FAIL "ostrzeżenia kompilatora w stack.h (różnych: $nwarn; −1 pkt za ostrzeżenia; lista: $WARN_FILE)"
  section "Ostrzeżenia kompilatora w stack.h"
  sed 's/^.*stack\.h:/stack.h:/' "$WARN_FILE" | sort -u | head -n 20 | sed 's/^/   /'
else
  record REQ OK "brak ostrzeżeń kompilatora ($CXX -Wall -Wextra) w stack.h"
fi

# ---- Dodatkowe konfiguracje ---------------------------------------------------
# build_and_run_config KONFIGURACJA OPIS KOMPILATOR "flagi" [prefiks uruchomienia...]
build_config() {
  local config=$1 compiler=$2 flags=$3 t
  mkdir -p "$BUILD_DIR/$config"
  CXX_FOR_BUILD="$compiler"
  for t in "${TESTS[@]}"; do
    [ "$(cat "$LOG_DIR/main_$t.rc")" = 0 ] || continue
    start_job compile "${config}_$t" "$SCRIPT_DIR/$t.cpp" "$BUILD_DIR/$config/$t" $flags
  done
  wait_jobs
}

run_config() { # run_config KATALOG_BIN ZNACZNIK OPIS LIMIT_S [prefiks...]
  local config=$1 tag=$2 desc=$3 limit=$4 t rc main_rc failed=0 crashed="" n label
  shift 4
  for t in "${TESTS[@]}"; do
    [ "$(cat "$LOG_DIR/main_$t.rc")" = 0 ] || continue
    n=$(echo "$t" | sed 's/^test_\([0-9]*\).*/\1/')
    label="$n $(group_name "$n")"
    if [ "$config" != main ] && [ "$(cat "$LOG_DIR/${config}_$t.rc" 2>/dev/null)" != 0 ]; then
      info "${C_YELLOW}nie udało się skompilować $t w tej konfiguracji${C_OFF} (log: $LOG_DIR/${config}_$t.log)"
      head -n 5 "$LOG_DIR/${config}_$t.log" | sed 's/^/      /'
      continue
    fi
    STACK_TESTS_SKIP_SLOW=1 STACK_TESTS_TIMEOUT_SCALE=${STACK_TESTS_TIMEOUT_SCALE:-20} \
      run_test "$config" "$tag" "$t" "$limit" "$@"
    rc=$LAST_RC
    main_rc=$(cat "$LOG_DIR/rc_main_$t" 2>/dev/null)
    printf '   %s: %s\n' "$label" "$(describe_rc $rc)"
    case "$rc" in
    0 | 2) ;;
    1)
      # Błędy logiczne konfiguracji głównej zostały już zgłoszone; tu liczy się
      # to, co wykrył sanitizer / tryb debug, albo wynik inny niż w głównej.
      if grep -qE 'AddressSanitizer|LeakSanitizer|runtime error|\[AWARIA\]' "$LAST_LOG" ||
        [ "$main_rc" = 0 ] || [ "$main_rc" = 2 ]; then
        failed=$((failed + 1)); crashed="$crashed $n"; show_output "$LAST_LOG" | head -n 40
      fi ;;
    *) failed=$((failed + 1)); crashed="$crashed $n"; show_output "$LAST_LOG" | head -n 40 ;;
    esac
  done
  if [ "$failed" = 0 ]; then
    record REQ OK "$desc"
  else
    record REQ FAIL "$desc – problemy w grupach:$crashed (logi: $LOG_DIR/run_${tag}_*.log)"
  fi
}

# Debug biblioteki standardowej: wykrywa m.in. użycie unieważnionych iteratorów
# kontenerów wewnątrz implementacji.
if [ "$RUN_DEBUG" = 1 ]; then
  if [ "$CPP_LIB" = libc++ ]; then
    DEBUG_FLAGS="-std=c++23 -O1 -g -D_LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_DEBUG"
    DEBUG_DESC="tryb debug libc++ (hardening)"
  else
    DEBUG_FLAGS="-std=c++23 -O1 -g -D_GLIBCXX_DEBUG -D_GLIBCXX_DEBUG_PEDANTIC"
    DEBUG_DESC="tryb debug libstdc++ (_GLIBCXX_DEBUG)"
  fi
  section "$DEBUG_DESC"
  build_config debug "$CXX" "$DEBUG_FLAGS"
  run_config debug debug "$DEBUG_DESC: brak błędów wykrytych przez bibliotekę standardową" 3600
else
  record REQ SKIP "tryb debug biblioteki standardowej (pominięty)"
fi

# AddressSanitizer + UndefinedBehaviorSanitizer.
if [ "$RUN_SAN" = 1 ]; then
  SAN_FLAGS="-std=c++23 -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all"
  SAN_CXX=""
  for c in "$CXX" clang++; do
    command -v "$c" >/dev/null 2>&1 || continue
    if echo 'int main(){}' | "$c" $SAN_FLAGS -x c++ - -o "$BUILD_DIR/checks/san_probe" >/dev/null 2>&1 &&
      "$BUILD_DIR/checks/san_probe" >/dev/null 2>&1; then
      SAN_CXX="$c"; break
    fi
  done
  if [ -z "$SAN_CXX" ]; then
    record REQ SKIP "AddressSanitizer + UBSan – kompilator nie obsługuje sanitizerów"
  else
    section "AddressSanitizer + UndefinedBehaviorSanitizer ($SAN_CXX)"
    if [ "$(uname)" = Linux ]; then LEAKS=1; else LEAKS=0; fi
    build_config asan "$SAN_CXX" "$SAN_FLAGS"
    ASAN_OPTIONS="detect_leaks=$LEAKS:detect_stack_use_after_return=1:strict_init_order=1${ASAN_OPTIONS:+:$ASAN_OPTIONS}" \
      UBSAN_OPTIONS="print_stacktrace=1:halt_on_error=1${UBSAN_OPTIONS:+:$UBSAN_OPTIONS}" \
      run_config asan asan "AddressSanitizer + UBSan: brak błędów pamięci i niezdefiniowanych zachowań" 3600
  fi
else
  record REQ SKIP "AddressSanitizer + UBSan (pominięte)"
fi

# Valgrind – dokładnie z opcjami z treści zadania.
if [ "$RUN_VALGRIND" = 1 ]; then
  if command -v valgrind >/dev/null 2>&1; then
    section "valgrind (opcje z treści zadania)"
    VG="valgrind --error-exitcode=123 --leak-check=full --show-leak-kinds=all --errors-for-leak-kinds=all --run-cxx-freeres=yes -q"
    STACK_TESTS_TIMEOUT_SCALE=${STACK_TESTS_TIMEOUT_SCALE:-40} \
      run_config main valgrind "valgrind: brak wycieków i błędów pamięci w programach testowych" 7200 $VG
    if [ -n "$EXAMPLE_BIN" ]; then
      (cd "$BUILD_DIR/example" && with_timeout 3600 $VG ./a.out) >"$LOG_DIR/example_valgrind.log" 2>&1
      rc=$?
      if [ "$rc" = 0 ]; then
        record REQ OK "valgrind: stack_example.cpp bez wycieków i błędów pamięci"
        info "stack_example: ok"
      else
        record REQ FAIL "valgrind: stack_example.cpp – $(describe_rc $rc) (log: $LOG_DIR/example_valgrind.log)"
        info "stack_example: $(describe_rc $rc)"
        head -n 30 "$LOG_DIR/example_valgrind.log" | sed 's/^/      /'
      fi
    fi
  else
    record REQ SKIP "valgrind – niedostępny w tym systemie (na Linuksie: apt install valgrind)"
  fi
else
  record REQ SKIP "valgrind (pominięty)"
fi

# ---- Podsumowanie -------------------------------------------------------------
section "PODSUMOWANIE"
echo "${C_BOLD} WYMAGANE${C_OFF} (zgodność z treścią; błąd = utrata punktów)"
for l in "${REQ_LINES[@]}"; do echo "   $l"; done
echo "${C_BOLD} ŚCISŁE${C_OFF} (ścisła interpretacja treści, efektywność COW – patrz README)"
for l in "${STRICT_LINES[@]}"; do echo "   $l"; done
echo "${C_BOLD} JAKOŚĆ${C_OFF} (heurystyki – do samodzielnej oceny, nie wpływają na kod wyjścia)"
if [ "${#QUAL_LINES[@]}" -gt 0 ]; then
  for l in "${QUAL_LINES[@]}"; do echo "   $l"; done
fi
echo
if [ "$REQ_FAIL" -gt 0 ]; then
  echo "${C_RED}${C_BOLD}Wynik: błędy w testach wymaganych ($REQ_FAIL).${C_OFF} Logi: $LOG_DIR"
  exit 1
elif [ "$STRICT_FAIL" -gt 0 ]; then
  echo "${C_YELLOW}${C_BOLD}Wynik: testy wymagane zaliczone; błędy w testach ścisłych ($STRICT_FAIL).${C_OFF} Logi: $LOG_DIR"
  exit 2
else
  echo "${C_GREEN}${C_BOLD}Wynik: wszystkie testy zaliczone.${C_OFF}"
  exit 0
fi
