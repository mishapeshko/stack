// Używa każdej publicznej składowej stosu (niejawna konkretyzacja).
// Dołączany PO stack.h i minimal.h (lub po własnej definicji typów Key/Value).
#ifndef STACK_TESTS_EXERCISE_H
#define STACK_TESTS_EXERCISE_H

#include <cstddef>
#include <utility>

template <typename S, typename MakeKey, typename MakeValue>
int exercise(MakeKey key, MakeValue value) {
  S s;
  s.push(key(1), value(10));
  s.push(key(2), value(20));
  s.push(key(1), value(11));
  S const &cs = s;
  int sum = 0;
  sum += cs.front().first.get() + cs.front().second.get();
  auto top = s.front();
  top.second.set(12);
  sum += top.first.get() + top.second.get();
  s.front(key(2)).set(21);
  sum += cs.front(key(2)).get();
  sum += static_cast<int>(cs.size() + cs.count(key(1)) + cs.count(key(3)));
  for (typename S::const_iterator it = cs.cbegin(); it != cs.cend(); ++it)
    sum += it->get() + (*it).get();
  typename S::const_iterator it = s.cbegin();
  typename S::const_iterator old = it++;
  sum += old == it ? 1 : 0;
  S copy(s);
  S moved(std::move(copy));
  S assigned;
  assigned = moved;
  assigned = std::move(moved);
  assigned = S();
  s.pop(key(2));
  s.pop();
  using std::swap;
  swap(s, assigned);
  s.clear();
  return sum;
}

#endif // STACK_TESTS_EXERCISE_H
