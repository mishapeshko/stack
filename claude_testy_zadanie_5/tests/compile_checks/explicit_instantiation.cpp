// ŚCISŁE: jawna konkretyzacja konkretyzuje WSZYSTKIE składowe klasy, także
// te nieużywane w testach. Błąd kompilacji oznacza, że któraś składowa
// (np. pomocnicza) wymaga od K, V lub C więcej, niż gwarantuje treść.
#include "stack.h"

#include "minimal.h"

template class cxx::stack<minimal::Key, minimal::Value, minimal::Compare>;
template class cxx::stack<minimal::Key, minimal::Value>;
template class cxx::stack<int, minimal::Value>;

int main() { return 0; }
