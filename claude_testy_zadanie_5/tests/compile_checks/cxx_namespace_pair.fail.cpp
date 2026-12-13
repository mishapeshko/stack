// JAKOŚĆ (ten plik NIE powinien się kompilować): jeśli się kompiluje, to
// przestrzeń nazw cxx widzi std::pair, czyli w stack.h jest
// „using namespace std;” albo „using std::pair;” w przestrzeni nazw cxx.
#include "stack.h"

int main() {
  cxx::pair<int, int> p{1, 2};
  return p.first;
}
