// JAKOŚĆ (ten plik NIE powinien się kompilować): jeśli się kompiluje, to
// przestrzeń nazw cxx widzi std::move, czyli w stack.h jest
// „using namespace std;” albo „using std::move;” w przestrzeni nazw cxx.
#include "stack.h"

int main() {
  int x = 1;
  int y = cxx::move(x);
  return y;
}
