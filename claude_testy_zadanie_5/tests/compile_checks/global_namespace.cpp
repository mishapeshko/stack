// JAKOŚĆ: stack.h nie może wprowadzać nazw do globalnej przestrzeni nazw
// (np. przez „using namespace std;” albo „using std::...;” poza klasą).
// Deklarujemy globalne typy o nazwach z biblioteki standardowej i używamy ich
// bez kwalifikacji – przy zaśmieconej przestrzeni nazw kompilacja się nie uda
// (niejednoznaczność albo konflikt deklaracji).
#include "stack.h"

struct pair {};
struct map {};
struct multimap {};
struct list {};
struct vector {};
struct deque {};
struct set {};
struct multiset {};
struct unordered_map {};
struct shared_ptr {};
struct unique_ptr {};
struct weak_ptr {};
struct make_shared {};
struct less {};
struct greater {};
struct function {};
struct invalid_argument {};
struct logic_error {};
struct forward_iterator_tag {};
struct iterator_traits {};
struct move {};
struct swap {};
struct exchange {};
struct forward {};
struct prev {};
struct next {};
struct distance {};
struct string {};
struct optional {};
struct tuple {};
struct allocator {};
struct reference_wrapper {};

int main() {
  pair a1;
  map a2;
  multimap a3;
  list a4;
  vector a5;
  deque a6;
  set a7;
  multiset a8;
  unordered_map a9;
  shared_ptr a10;
  unique_ptr a11;
  weak_ptr a12;
  make_shared a13;
  less a14;
  greater a15;
  function a16;
  invalid_argument a17;
  logic_error a18;
  forward_iterator_tag a19;
  iterator_traits a20;
  move a21;
  swap a22;
  exchange a23;
  forward a24;
  prev a25;
  next a26;
  distance a27;
  string a28;
  optional a29;
  tuple a30;
  allocator a31;
  reference_wrapper a32;
  (void)a1, (void)a2, (void)a3, (void)a4, (void)a5, (void)a6, (void)a7;
  (void)a8, (void)a9, (void)a10, (void)a11, (void)a12, (void)a13, (void)a14;
  (void)a15, (void)a16, (void)a17, (void)a18, (void)a19, (void)a20, (void)a21;
  (void)a22, (void)a23, (void)a24, (void)a25, (void)a26, (void)a27, (void)a28;
  (void)a29, (void)a30, (void)a31, (void)a32;
  cxx::stack<int, int> s;
  s.push(1, 2);
  return s.size() == 1 ? 0 : 1;
}
