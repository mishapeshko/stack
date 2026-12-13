// JAKOŚĆ: wielokrotne dołączenie stack.h (wymagany header guard).
#include "stack.h"
#include "stack.h"

int main() {
  cxx::stack<int, int> s;
  s.push(1, 2);
  return s.size() == 1 ? 0 : 1;
}
