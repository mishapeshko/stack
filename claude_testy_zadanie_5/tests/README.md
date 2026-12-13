# Testy do zadania „stack” (`cxx::stack` z kopiowaniem przy modyfikowaniu)

Samodzielny zestaw testów do rozwiązania w pliku `stack.h`. Nie wymaga
żadnych bibliotek poza biblioteką standardową C++23. Do analizy tekstu
źródłowego skrypt używa perla, a valgrinda uruchamia, jeśli jest dostępny.

## Szybki start

```bash
cd tests
./run_tests.sh                  # szuka ../stack.h (obok task.md)
```

```bash
./run_tests.sh --quick          # tylko główna konfiguracja (ok. 15–30 s)
```

```bash
./run_tests.sh ścieżka/do/stack.h
```

Pełny przebieg trwa około minuty. Obejmuje konfigurację główną, tryb debug
biblioteki standardowej, AddressSanitizer + UBSan i valgrinda (jeśli jest).
Kod wyjścia skryptu: `0` – wszystko zaliczone, `1` – błąd w teście
wymaganym, `2` – błędy tylko w testach ścisłych. Logi i pliki wykonywalne
trafiają do `tests/build/`.

Opcje: `--only 03,05` (wybrane grupy), `--filter TEKST` (testy, których
nazwa zawiera TEKST), `--cxx g++-14`, `--no-sanitizers`, `--no-debug-stl`,
`--no-valgrind`, `-v` (pełne wyjście), `-j N`, `--help`.

Pojedynczy program testowy można też skompilować i uruchomić ręcznie (z
katalogu `tests`, gdy `stack.h` leży piętro wyżej):

```bash
g++ -std=c++23 -Wall -Wextra -O2 -I.. test_05_exceptions.cpp -o t05 && ./t05
```

```bash
./t05 "pop(k)"                  # tylko testy z „pop(k)” w nazwie
```

Zmienne środowiskowe programów testowych:

| zmienna | znaczenie |
|---|---|
| `STACK_TESTS_SKIP_SLOW=1` | pomija testy czasowe (`SLOW_TEST_CASE`) |
| `STACK_TESTS_TIME_SCALE=3` | mnoży budżety czasowe testów złożoności (wolna maszyna) |
| `STACK_TESTS_TIMEOUT_SCALE=5` | mnoży limit czasu jednego testu (domyślnie 120 s) |

## Co jest sprawdzane

| plik | testy | zakres |
|---|---|---|
| `test_01_interface.cpp` | 8 | dokładne sygnatury wszystkich metod (także `stack& operator=(stack)`), `const`, typy zwracane przez `front`, `noexcept` (wymagane: konstruktor przenoszący, destruktor, `size()`; zakazane tam, gdzie wyjątek musi przejść: kopiowanie, `push`, `pop`, `front`, `count`), `const_iterator` spełnia `std::forward_iterator`, `iter_value_t == K`, operator `->`, iterator nie pozwala pisać (ścisłe: `*it` zwraca `K const&`, a `->` zwraca `K const*`); konkretyzacje z różnymi typami |
| `test_02_basic.cpp` | 34 | semantyka wszystkich operacji: LIFO, `front`/`front(k)` (modyfikacja przez referencję), `pop(k)` usuwa wystąpienie najbliższe wierzchołkowi, `count`, `clear`, `std::invalid_argument` bez zmiany stanu, komparatory (`std::greater`, własny, lambda), różne typy K/V (`std::string`, `std::vector`, `Value` bez konstruktora domyślnego i przypisania, stos jako wartość), kopiowanie, przypisanie, samoprzypisanie, przenoszenie (źródło puste), `swap`, przykład z treści, `push` z argumentami będącymi referencjami do elementów stosu |
| `test_03_iterators.cpp` | 17 | kolejność kluczy wg C, każdy klucz raz, pusty zakres, operatory, wielokrotne przejście, algorytmy standardowe; **ważność iteratorów** po `push`/`pop`/`pop(k)`/`front` na niewspółdzielonym stosie i po modyfikacji kopii |
| `test_04_cow.cpp` | 30 | kopiowanie przy modyfikowaniu: kopie i przypisania współdzielą dane (zero kopii K i V), operacje `const` nie kopiują, modyfikacja kopiuje dokładnie raz, scenariusz z `front()` z przykładu (po udostępnieniu referencji kopia musi być pełna), niezależność łańcuchów kopii; ścisłe: niepotrzebne kopiowanie |
| `test_05_exceptions.cpp` | 17 | **silna gwarancja** – każda operacja wykonywana z wyjątkiem wstrzykniętym kolejno w każdym możliwym miejscu (kopie/porównania klucza, komparator, kopia wartości, alokacja); po wyjątku: ten sam wyjątek na zewnątrz, stan bez zmian, te same obiekty (iteratory ważne), brak wycieków; przezroczystość na wyjątki dowolnego typu |
| `test_06_complexity.cpp` | 18 | liczba porównań kluczy O(log n) na operację, O(n) dla iteracji, O(n log n) dla pełnej kopii; testy czasowe wykrywające ukryte przejścia liniowe (`front`, `size`, `pop`, `pop(k)` głęboko pod wierzchołkiem, `++` iteratora, kopiowanie O(1), przykład z milionem kopii) |
| `test_07_memory.cpp` | 14 | jedna kopia każdego klucza i wartości, niszczenie klucza po zdjęciu jego ostatniego wystąpienia, zwalnianie danych współdzielonych, brak wycieków (liczniki obiektów i bloków `operator new`), brak przyrostu pamięci w długich cyklach |
| `test_08_random.cpp` | 6 | losowe ciągi operacji na 4 stosach porównywane z modelem (także z zapisem przez wcześniej uzyskane referencje i z losowym wstrzykiwaniem wyjątków); przy błędzie wypisuje ziarno, krok i ostatnie operacje |
| `compile_checks/` | 7 | kompilacja z typami minimalnymi z treści, jawna konkretyzacja, `V` z usuniętym konstruktorem przenoszącym, header guard, zaśmiecanie przestrzeni nazw |

Dodatkowo skrypt kompiluje `stack_example.cpp` dokładnie oficjalnym
poleceniem (`g++ -Wall -Wextra -O2 -std=c++23 *.cpp`) i go uruchamia, zbiera
ostrzeżenia kompilatora pochodzące ze `stack.h` (za ostrzeżenia odejmowany
jest punkt) i uruchamia valgrinda z opcjami z treści.

Po każdym teście automatycznie sprawdzane jest, czy wszystkie obiekty kluczy
i wartości zostały zniszczone, więc każdy test wykrywa też wycieki (np. cykle
`shared_ptr`).

### Typy testowe

* `Key` – klucz z pełną semantyką wartości. Zlicza operacje, wykrywa użycie
  zniszczonego obiektu i porównywanie obiektu, z którego przeniesiono wartość.
* `Value` – tylko publiczny konstruktor kopiujący i destruktor (tak jak w
  treści). Nie ma konstruktora domyślnego, przenoszącego ani przypisania.
* `KeyLess` / `KeyGreater` – komparatory zliczające wywołania.
* Wstrzykiwany wyjątek `InjectedFault` celowo **nie** dziedziczy po
  `std::exception`. Stos ma przepuszczać wszelkie wyjątki, więc np.
  `catch (std::exception&)` w implementacji zostanie wykryte. Awarie alokacji
  zgłaszają `std::bad_alloc` (zastąpiony globalny `operator new`).

## Kategorie wyników

* **WYMAGANE** – bezpośrednio wynikają z treści zadania lub odpowiedzi na
  forum. Błąd oznacza niezgodność ze specyfikacją.
* **ŚCISŁE** (`STRICT_TEST_CASE`, `CHECK_STRICT`, w wyjściu `[ścisły]` i
  `[FAIL]*`) – wymagania wynikające ze ścisłej interpretacji treści albo z
  kryterium „nieefektywna implementacja kopiowania przy modyfikowaniu”. Warto
  je spełnić, ale niespełnienie nie musi oznaczać utraty punktów za testy:
  * po udanej operacji modyfikującej stos znów współdzieli dane przy
    kopiowaniu (treść: „operacja modyfikująca stos unieważnia referencje
    udostępnione przez metody front”, więc dalsze pełne kopie są zbędne);
  * `front()` const i `front(k)` const nie blokują współdzielenia;
  * nieudane operacje (brak klucza, wyjątek) nie zmieniają flagi
    „udostępniono referencję” ani nie kopiują danych;
  * `clear()` na współdzielonym stosie niczego nie kopiuje;
  * po odłączeniu się drugiego właściciela modyfikacja nie kopiuje ponownie;
  * po nieudanym `front` nie-const stos korzysta z tych samych obiektów;
  * `pop(k)`/`front(k)`/`count(k)` z argumentem będącym referencją do klucza
    przechowywanego w stosie;
  * iteratory pozostają ważne, gdy stos przestał być współdzielony;
  * przeniesiony (pusty) stos nie przetrzymuje danych; stos po zdjęciu
    wszystkich elementów nie trzyma pamięci proporcjonalnej do ich liczby;
  * jawna konkretyzacja wszystkich składowych z typami minimalnymi, `V` z
    usuniętym konstruktorem przenoszącym;
  * `*it` zwraca `K const &`, a `->` zwraca `K const *` – koncept
    `std::forward_iterator` z C++20 dopuszcza zwracanie klucza przez wartość,
    ale wtedy każde `*it` go kopiuje.
* **JAKOŚĆ** – heurystyki odpowiadające kryteriom oceny jakości: header guard,
  `using namespace`, jawne `new`, zbędne i brakujące `#include`, deklaracje
  pomocnicze poza klasą, zaśmiecanie przestrzeni nazw, długie linie. Mogą
  dawać fałszywe alarmy – traktuj je jako listę rzeczy do sprawdzenia. Nie
  wpływają na kod wyjścia.
* **UWAGA** (w wyjściu programów) – informacje bez wpływu na wynik, np. że
  `push` kopiuje wartość dwa razy albo że `clear()` mogłoby być `noexcept`.

## Jak czytać wyniki

```
[ OK ] nazwa testu  (1.2 ms)
[FAIL] nazwa testu  (0.3 ms)
       test_02_basic.cpp:123: count(3) = 2, oczekiwano 1
[FAIL]* nazwa testu             ← błędy wyłącznie w sprawdzeniach ścisłych
[AWARIA] nazwa testu            ← abort, segfault albo przekroczony czas;
                                   poniżej komunikaty zebrane do tej chwili
```

Przy błędzie testu losowego (grupa 08) wypisywane są wariant, ziarno, numer
kroku i ostatnie operacje. Sekwencja jest deterministyczna, więc błąd
powtarza się przy każdym uruchomieniu.

## Przyjęte interpretacje treści

1. **Referencje z `front` nie-const.** Po ich udostępnieniu kopia stosu musi
   być pełna, bo modyfikacja przez referencję nie może być widoczna w kopii.
   Operacja modyfikująca unieważnia referencje (treść), więc testy nigdy nie
   używają referencji po udanej modyfikacji. Czy unieważnia je także
   operacja nieudana (zakończona wyjątkiem), treść nie rozstrzyga. Silna
   gwarancja sugeruje, że nie, bo nieudana operacja nie ma żadnego efektu.
   Testy wymagane nie korzystają z referencji po nieudanej operacji
   modyfikującej, sprawdzają to tylko testy ścisłe.
2. **Iteratory.** Są ważne, dopóki nie nastąpiło skopiowanie danych stosu.
   Nieudana operacja modyfikująca nie może ich unieważnić (treść). Testy
   sprawdzają to porównaniem adresów kluczy przed użyciem starego iteratora,
   więc nie wywołują niezdefiniowanego zachowania.
3. **Silna gwarancja** jest sprawdzana także na poziomie tożsamości obiektów.
   Po nieudanej operacji stos ma korzystać z tych samych obiektów co przed
   nią. Dla `push`/`pop`/`pop(k)` to wymaganie (inaczej iteratory zostałyby
   unieważnione). Dla `front` nie-const to wymaganie ścisłe.
4. **Przeniesiony stos jest pusty** (treść: „Przenoszenie pozostawia pusty
   stos w spójnym stanie”) – także po przypisaniu przenoszącym.
5. **Jedna kopia klucza.** Po usunięciu ostatniego elementu z danym kluczem
   klucz znika ze stosu (iteracji i pamięci). Tymczasowe kopie klucza w
   trakcie `push` (np. `std::map::emplace`) nie są błędem, tylko uwagą.
6. **`count` dla brakującego klucza** zwraca 0 (nie zgłasza wyjątku).
7. **Złożoność** jest mierzona liczbą porównań kluczy z hojnym zapasem
   `8·(⌈log₂(n+1)⌉+1)+16` na operację oraz czasem z budżetami ok. 20–50 razy
   większymi niż czas poprawnej implementacji. Na bardzo wolnej maszynie użyj
   `STACK_TESTS_TIME_SCALE`.

## Walidacja samych testów

* Testy przeszły (bez ostrzeżeń kompilatora) na mojej implementacji
  wzorcowej. Sprawdziłem je z GCC 16.2 (libstdc++) i Apple clang 21 (libc++)
  na macOS, w trybie `_GLIBCXX_DEBUG` oraz z AddressSanitizer +
  UndefinedBehaviorSanitizer. Implementacji wzorcowej celowo nie ma w tym
  katalogu – napisanie `stack.h` to Twoje zadanie.
* Testy nie zakładają szczegółów implementacji wzorcowej. Sprawdziłem też
  wariant z iteratorem zwracającym klucz przez wartość: przechodzi wszystkie
  testy wymagane, a zgłaszane jest tylko sprawdzenie ścisłe.
* **Testy mutacyjne**: przygotowałem 55 zepsutych wersji implementacji
  wzorcowej, w każdej jeden błąd. Każdą wersję skompilowałem z każdym
  programem testowym i uruchomiłem. Wyniki są w sekcji poniżej.
* Nie sprawdziłem na GCC 14.2 (jest na students) ani pod valgrindem
  (niedostępny na macOS). Skrypt uruchamia valgrinda, jeśli go znajdzie, więc
  warto raz puścić testy na Linuksie albo na students.

### Wyniki testów mutacyjnych

* **49** z 55 błędów wykrywają testy wymagane.
* **4** błędy wykrywają tylko testy ścisłe. Są to nadgorliwe pełne kopie
  oraz flaga „udostępniono referencję” po nieudanej operacji (nr 3, 36, 45,
  46). Nie łamią one bezpośrednio treści, więc tak zostały zaklasyfikowane.
* **2** zmiany są równoważne, czyli nie zmieniają zachowania widocznego z
  zewnątrz (nr 18, 30), więc nie da się ich wykryć. Przykładowo
  przeniesienie i tak unieważnia referencje udostępnione przez `front`.
* Każdy z pozostałych 53 błędów został wykryty. Implementacja wzorcowa (bez
  błędów) przeszła wszystkie testy, także ścisłe.

Błędy złożoności (nr 21, 22, 40–42) wykrywają testy czasowe i liczniki
porównań z dużym zapasem. Przykładowo przy `++` iteratora w O(n) w budżecie
czasu mieści się ok. 14% pełnego przejścia, a przy `front()` w O(n) mniej
niż 1% operacji testu.

| nr | błąd wprowadzony do implementacji | wykryty przez grupy | wynik |
|---|---|---|---|
| 1 | kopiowanie zawsze głębokie (brak współdzielenia) | 04, 05, 06, 07 | wykryty (wymagane) |
| 2 | `front()` nie-const nie oznacza stosu jako niewspółdzielonego | 02, 04, 05, 08 | wykryty (wymagane) |
| 3 | flaga „udostępniono referencję” nigdy nie jest kasowana | 04 | wykryty (ścisłe) |
| 4 | `front()` const kopiuje współdzielone dane | 03, 04, 05 | wykryty (wymagane) |
| 5 | `front(k)` nie-const nie odłącza współdzielonych danych | 04, 05, 08 | wykryty (wymagane) |
| 6 | `pop(k)` usuwa najgłębsze wystąpienie klucza | 02, 04, 05, 07, 08 | wykryty (wymagane) |
| 7 | `pop(k)` brakującego klucza nie zgłasza wyjątku | 02, 04, 05, 06, 08 | wykryty (wymagane) |
| 8 | `pop()` pustego stosu zgłasza `std::out_of_range` | 02, 04, 05, 08 | wykryty (wymagane) |
| 9 | `count` zwraca 1 zamiast liczby wystąpień | 02, 03, 04, 05, 06, 07, 08 | wykryty (wymagane) |
| 10 | `it++` zwraca nową wartość zamiast starej | 03 | wykryty (wymagane) |
| 11 | klucz zostaje po zdjęciu ostatniego wystąpienia | 02, 03, 05, 07, 08 | wykryty (wymagane) |
| 12 | brak przywrócenia danych po wyjątku (współdzielony stos) | 05, 08 | wykryty (wymagane) |
| 13 | `push`: po wyjątku zostaje nowo wstawiony klucz | 05, 08 | wykryty (wymagane) |
| 14 | `push`: po wyjątku zostaje dodany element | 05, 08 | wykryty (wymagane) |
| 15 | operacja modyfikująca połyka wyjątki | 05, 08 | wykryty (wymagane) |
| 16 | `front()` nie-const zawsze kopiuje dane | 02, 03, 04, 06, 08 | wykryty (wymagane) |
| 17 | konstruktor przenoszący zostawia dane w źródle | 02, 03, 04, 05, 07, 08 | wykryty (wymagane) |
| 18 | konstruktor przenoszący nie przenosi flagi „udostępniono referencję” | – | równoważny – nie do wykrycia |
| 19 | przypisanie zawsze ustawia flagę „udostępniono referencję” | 05 | wykryty (wymagane) |
| 20 | `clear()` współdzielonego stosu najpierw kopiuje dane | 05 (awaria), 08 (awaria); ścisłe: 04, 06 | wykryty (wymagane) |
| 21 | `count` liniowe | 06 | wykryty (wymagane) |
| 22 | `pop(k)` liniowe | 06 | wykryty (wymagane) |
| 23 | `front(k)` const zgłasza `std::out_of_range` | 02, 06 | wykryty (wymagane) |
| 24 | `size()` zwraca liczbę różnych kluczy | 02, 03, 04, 05, 06, 07, 08 | wykryty (wymagane) |
| 25 | pełna kopia odwraca kolejność elementów | 02, 03, 04, 05, 07, 08 | wykryty (wymagane) |
| 26 | `pop()` zmienia współdzielone dane | 02, 03, 04, 05, 07, 08 | wykryty (wymagane) |
| 27 | `front(k)` po odłączeniu zwraca referencję do starych danych | 04, 05, 08 | wykryty (wymagane) |
| 28 | `push` kopiuje niewspółdzielone dane po `front()` | 03, 06 | wykryty (wymagane) |
| 29 | kopia przejmuje flagę „udostępniono referencję” | 04 | wykryty (wymagane) |
| 30 | `clear()` nie kasuje flagi „udostępniono referencję” | – | równoważny – nie do wykrycia |
| 31 | konstruktor przenoszący bez `noexcept` | 01 | wykryty (wymagane) |
| 32 | `front()` zwraca `std::pair<K, V&>` (kopia klucza) | 01, 02, 04, 08; ścisłe: 05 | wykryty (wymagane) |
| 33 | `cbegin()` nie jest `const` | kompilacja, 01 | wykryty (wymagane) |
| 34 | iterator bez konstruktora domyślnego | kompilacja, 01 | wykryty (wymagane) |
| 35 | `front(k)` nie-const nie ustawia flagi | 04, 08 | wykryty (wymagane) |
| 36 | nieudane `pop(k)` na współdzielonym stosie kopiuje dane | 04 | wykryty (ścisłe) |
| 37 | `operator=` jako para `const&`/`&&` | 01 | wykryty (wymagane) |
| 38 | `count` brakującego klucza zgłasza wyjątek | 02, 03, 04, 05, 06, 07, 08 | wykryty (wymagane) |
| 39 | cykl `shared_ptr` (wyciek) | 02, 03, 04, 05, 06, 07, 08 | wykryty (wymagane) |
| 40 | `++` iteratora w O(n) | 06 | wykryty (wymagane) |
| 41 | `front()` w O(n) | 06 | wykryty (wymagane) |
| 42 | `size()` w O(n) | 06 | wykryty (wymagane) |
| 43 | `==` iteratorów zawsze `true` | 02, 03, 04, 05, 07, 08 | wykryty (wymagane) |
| 44 | `cbegin()` pomija pierwszy klucz | 02, 03 (awaria), 04, 05, 06, 07, 08 | wykryty (wymagane) |
| 45 | flaga kasowana także po nieudanej operacji | 05 | wykryty (ścisłe) |
| 46 | nieudane `front(k)` nie przywraca danych | 05 | wykryty (ścisłe) |
| 47 | `pop(k)` usuwa wszystkie wystąpienia | 02, 03, 04, 05, 06 (czas), 07, 08 | wykryty (wymagane) |
| 48 | `front()` nie-const zwraca element z dna | 02, 04, 05, 08 | wykryty (wymagane) |
| 49 | iteracja w kolejności odwrotnej do C | 02, 03, 04, 05, 07, 08 | wykryty (wymagane) |
| 50 | `front()` nie-const nie odłącza współdzielonych danych | 04, 05, 08 | wykryty (wymagane) |
| 51 | `push` zmienia współdzielone dane | 02, 03, 04, 05, 07, 08 | wykryty (wymagane) |
| 52 | `pop()` zdejmuje element z dna | 02, 03, 04, 05, 07, 08 | wykryty (wymagane) |
| 53 | `front()` const pustego stosu zgłasza `std::out_of_range` | 02 | wykryty (wymagane) |
| 54 | destruktor `noexcept(false)` | 01 | wykryty (wymagane) |
| 55 | `size()` bez `noexcept` | 01 | wykryty (wymagane) |
