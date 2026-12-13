// WYMAGANE: stos musi działać z typami mającymi tylko to, co gwarantuje
// treść (patrz minimal.h). Plik dołącza stack.h jako PIERWSZY nagłówek, więc
// sprawdza też, czy stack.h sam dołącza wszystko, czego potrzebuje.
#include "stack.h"

#include "minimal.h"
#include "exercise.h"

#include <cstdio>

int main() {
  auto key = [](int x) { return minimal::Key(x); };
  auto value = [](int x) { return minimal::Value::make(x); };
  int sum = 0;
  sum += exercise<cxx::stack<minimal::Key, minimal::Value, minimal::Compare>>(
      key, value);
  sum += exercise<cxx::stack<minimal::Key, minimal::Value>>(key, value);
  std::printf("%d\n", sum);
  return 0;
}
