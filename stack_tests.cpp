#include "stack.h"

#include <cassert>
#include <compare>
#include <cstdlib>
#include <iostream>
#include <new>
#include <random>
#include <vector>

// Optional: fail successive allocations to test all stages of push and COW.
// Enable with -DSTACK_TEST_ALLOCATIONS.
#ifdef STACK_TEST_ALLOCATIONS
namespace {
  long allocations_left = -1;
}

[[gnu::noinline]] void *operator new(std::size_t size) {
  if (allocations_left == 0) {
    throw std::bad_alloc();
  }
  if (allocations_left > 0) {
    --allocations_left;
  }
  if (void *p = std::malloc(size == 0 ? 1 : size)) {
    return p;
  }
  throw std::bad_alloc();
}

[[gnu::noinline]] void operator delete(void *p) noexcept {
  std::free(p);
}

[[gnu::noinline]] void operator delete(void *p, std::size_t) noexcept {
  std::free(p);
}
#endif

using Stack = cxx::stack<int, int>;
static_assert(std::forward_iterator<Stack::const_iterator>);
static_assert(noexcept(Stack()));
static_assert(noexcept(Stack(std::declval<Stack &&>())));
static_assert(noexcept(std::declval<Stack &>().clear()));
static_assert(noexcept(std::declval<Stack const &>().size()));

template <typename F>
void expect_invalid(F action) {
  bool caught = false;
  try {
    action();
  }
  catch (std::invalid_argument const &) {
    caught = true;
  }
  assert(caught);
}

void test_empty(Stack &s) {
  assert(s.size() == 0);
  assert(s.count(1) == 0);
  assert(s.cbegin() == s.cend());
  expect_invalid([&] { s.pop(); });
  expect_invalid([&] { s.pop(1); });
  expect_invalid([&] { s.front(); });
  expect_invalid([&] { s.front(1); });
  expect_invalid([&] { std::as_const(s).front(); });
  expect_invalid([&] { std::as_const(s).front(1); });
}

void test_basic() {
  Stack s;
  test_empty(s);
  s.push(1, 10);
  s.push(2, 20);
  s.push(1, 30);
  s.push(3, 40);
  assert(s.size() == 4 && s.count(1) == 2);
  assert(s.front().first == 3 && s.front().second == 40);
  assert(std::as_const(s).front(1) == 30);
  s.front(1) = 31;
  s.pop(2);
  assert(s.count(2) == 0 && s.size() == 3);
  assert(s.front().first == 3);
  s.pop();
  assert(s.front().first == 1 && s.front().second == 31);
  s.pop(1);
  assert(s.front().second == 10);
  s.pop();
  test_empty(s);
  s.push(7, 70);
  s.clear();
  s.clear();
  test_empty(s);
  s.push(4, 40);
  assert(s.front().second == 40);
}

void test_cow() {
  Stack a;
  a.push(1, 10);
  a.push(2, 20);
  auto it = a.cbegin();
  Stack b = a;
  assert(std::addressof(*it) == std::addressof(*b.cbegin()));
  assert(std::as_const(b).front(1) == 10);
  Stack c = b;
  assert(std::addressof(*b.cbegin()) == std::addressof(*c.cbegin()));
  b.push(1, 11);
  assert(a.count(1) == 1 && b.count(1) == 2);
  c.pop(1);
  assert(a.count(1) == 1 && c.count(1) == 0);
  Stack d = a;
  d.pop();
  assert(a.size() == 2 && d.size() == 1);
  Stack e = a;
  e.front().second = 25;
  assert(std::as_const(a).front().second == 20);
  assert(std::as_const(e).front().second == 25);
  Stack f = a;
  f.front(1) = 99;
  assert(std::as_const(a).front(1) == 10);
  assert(std::as_const(f).front(1) == 99);
  Stack g = a;
  g.clear();
  test_empty(g);
  assert(a.size() == 2 && *it == 1);

  // A mutable reference obtained before copying must not affect the copy.
  int &ref = a.front(1);
  Stack h = a;
  ref = 100;
  assert(std::as_const(a).front(1) == 100);
  assert(std::as_const(h).front(1) == 10);
  int &top_ref = a.front().second;
  Stack j;
  j = a;
  top_ref = 200;
  assert(std::as_const(j).front().second == 20);

  // A successful modification allows the data to be shared again.
  a.push(3, 30);
  Stack k = a;
  assert(std::addressof(*k.cbegin()) == std::addressof(*a.cbegin()));
  a.front(1);
  a.pop(3);
  Stack l = a;
  assert(std::addressof(*l.cbegin()) == std::addressof(*a.cbegin()));
  a.front();
  a.pop();
  Stack m = a;
  assert(std::addressof(*m.cbegin()) == std::addressof(*a.cbegin()));

  // References to existing elements may be used as arguments to push.
  Stack aliases;
  aliases.push(7, 70);
  auto entry = std::as_const(aliases).front();
  Stack other = aliases;
  aliases.push(entry.first, entry.second);
  assert(aliases.count(7) == 2 && other.count(7) == 1);
}

void test_move_and_assignment() {
  Stack a;
  a.push(1, 2);
  Stack b(std::move(a));
  test_empty(a);
  assert(b.size() == 1);
  a.push(3, 4);
  b = std::move(a);
  test_empty(a);
  assert(b.front().second == 4);
  Stack &alias = b;
  b = alias;
  assert(b.size() == 1);
  b = std::move(alias);
  assert(b.size() == 1);
  a = b;
  b.clear();
  assert(a.size() == 1);
}

void test_iterators() {
  cxx::stack<int, int, std::greater<int>> s;
  s.push(1, 10);
  s.push(3, 30);
  s.push(2, 20);
  s.push(3, 31);
  auto it = s.cbegin();
  auto old = it++;
  assert(*old == 3 && *it == 2);
  assert(*++it == 1);
  assert(++it == s.cend());
  it = old;
  s.push(4, 40);
  assert(*it == 3 && *s.cbegin() == 4);
  s.pop(3); // The key remains because it has another value.
  assert(*it == 3);
  s.pop(1); // Erasing another key must not invalidate it.
  assert(*it == 3);
  assert(*++it == 2);
  assert(++it == s.cend());
  Stack::const_iterator x, y;
  assert(x == y);
}

// V need not be default constructible, movable, assignable or comparable.
struct CopyFailure {};
struct Value {
  static inline int copies_left = -1;
  static inline int live = 0;
  static inline int copies = 0;
  int number;

  explicit Value(int n) : number(n) { ++live; }
  Value(Value const &other) : number(other.number) {
    if (copies_left == 0) {
      throw CopyFailure{};
    }
    if (copies_left > 0) {
      --copies_left;
    }
    ++copies;
    ++live;
  }
  Value(Value &&) = delete;
  Value &operator=(Value const &) = delete;
  Value &operator=(Value &&) = delete;
  ~Value() { --live; }
};

struct Key {
  static inline int copies_left = -1;
  static inline int copies = 0;
  int number = 0;

  Key() = default;
  explicit Key(int n) : number(n) {}
  Key(Key const &other) : number(other.number) {
    if (copies_left == 0) {
      throw CopyFailure{};
    }
    if (copies_left > 0) {
      --copies_left;
    }
    ++copies;
  }
  Key(Key &&) = default;
  Key &operator=(Key const &) = default;
  Key &operator=(Key &&) = default;
  auto operator<=>(Key const &) const = default;
  Key const *operator&() const = delete;
};

struct CompareFailure {};
struct Compare {
  static inline int comparisons_left = -1;
  bool operator()(Key const &a, Key const &b) const {
    if (comparisons_left == 0) {
      throw CompareFailure{};
    }
    if (comparisons_left > 0) {
      --comparisons_left;
    }
    return a.number < b.number;
  }
};
using SpecialStack = cxx::stack<Key, Value, Compare>;
static_assert(std::forward_iterator<SpecialStack::const_iterator>);

void test_special_types() {
  SpecialStack s;
  Key one(1);
  Value a(10), b(20);
  int copies = Key::copies;
  s.push(one, a);
  assert(Key::copies == copies + 1);
  copies = Key::copies;
  Key::copies_left = 0;
  s.push(one, b); // An existing key must not be copied.
  Key::copies_left = -1;
  assert(Key::copies == copies);
  assert(s.cbegin()->number == 1);
  assert(s.count(one) == 2);
  assert(std::as_const(s).front(one).number == 20);
  int value_copies = Value::copies;
  SpecialStack t = s;
  assert(Value::copies == value_copies);
  std::as_const(t).front(one);
  SpecialStack u = t;
  assert(Value::copies == value_copies);
  u.front(one).number = 33;
  assert(std::as_const(t).front(one).number == 20);
  assert(std::as_const(u).front(one).number == 33);
}

// Sweep all possible K/V copy failures and key comparison failures for
// each operation, both on a unique stack and on shared COW data.
void test_exceptions() {
  for (int shared = 0; shared <= 1; ++shared) {
    for (int operation = 0; operation < 8; ++operation) {
      for (int failure = 0; failure < 3; ++failure) {
        bool succeeded = false;
        for (int budget = 0; budget < 100; ++budget) {
          SpecialStack s;
          Key one(1), two(2), three(3);
          Value a(10), b(20), c(30);
          s.push(one, a);
          s.push(two, b);
          s.push(one, c);
          SpecialStack other;
          if (shared) {
            other = s;
          }
          auto it = s.cbegin();
          auto end = s.cend();
          auto address = std::addressof(*it);
          auto value_address = std::addressof(std::as_const(s).front(one));
          int live_before = Value::live;
          int *limit = failure == 0 ? &Key::copies_left :
                       failure == 1 ? &Value::copies_left :
                                      &Compare::comparisons_left;
          *limit = budget;
          bool caught = false;
          try {
            switch (operation) {
              case 0: s.push(three, a); break;
              case 1: s.push(one, a); break;
              case 2: s.pop(one); break;
              case 3: s.pop(); break;
              case 4: s.front(one); break;
              case 5: s.front(); break;
              case 6: std::as_const(s).front(one); break;
              case 7: s.count(one); break;
            }
          }
          catch (CopyFailure const &) {
            assert(failure != 2);
            caught = true;
          }
          catch (CompareFailure const &) {
            assert(failure == 2);
            caught = true;
          }
          *limit = -1;
          if (!caught) {
            succeeded = true;
            break;
          }
          assert(Value::live == live_before);
          assert(s.size() == 3 && s.count(one) == 2);
          assert(s.count(two) == 1 && s.count(three) == 0);
          assert(std::as_const(s).front().second.number == 30);
          assert(std::addressof(std::as_const(s).front(one)) == value_address);
          assert(it == s.cbegin() && end == s.cend());
          assert(std::addressof(*it) == address);
          if (shared) {
            assert(s.cbegin() == other.cbegin());
            assert(other.size() == 3);
          }
        }
        assert(succeeded);
      }
    }
  }

  // If a modification fails, an earlier mutable reference must remain valid
  // and a later copy must not share the referenced value.
  SpecialStack s;
  Key one(1), two(2);
  Value a(10);
  s.push(one, a);
  Value &ref = s.front(one);
  Value::copies_left = 0;
  bool caught = false;
  try {
    s.push(two, a);
  }
  catch (CopyFailure const &) {
    caught = true;
  }
  Value::copies_left = -1;
  assert(caught && s.size() == 1 && s.count(two) == 0);
  SpecialStack t = s;
  ref.number = 55;
  assert(std::as_const(t).front(one).number == 10);
  assert(std::as_const(s).front(one).number == 55);

  // Copy construction and assignment after exposing a mutable reference.
  Value::copies_left = 0;
  caught = false;
  try {
    SpecialStack copy(s);
  }
  catch (CopyFailure const &) {
    caught = true;
  }
  Value::copies_left = -1;
  assert(caught);
  Value::copies_left = 0;
  caught = false;
  try {
    t = s;
  }
  catch (CopyFailure const &) {
    caught = true;
  }
  Value::copies_left = -1;
  assert(caught && std::as_const(t).front(one).number == 10);
  assert(std::as_const(s).front(one).number == 55);
}

#ifdef STACK_TEST_ALLOCATIONS
void test_allocations() {
  for (int mode = 0; mode < 3; ++mode) {
    // mode 0: empty, mode 1: unique, mode 2: shared.
    for (int operation = 0; operation < 6; ++operation) {
      if (mode == 0 && operation >= 2) {
        continue;
      }
      bool succeeded = false;
      int failures = 0;
      for (int budget = 0; budget < 100; ++budget) {
        Stack s, other;
        if (mode != 0) {
          s.push(1, 10);
          s.push(2, 20);
          s.push(1, 30);
        }
        if (mode == 2) {
          other = s;
        }
        auto it = s.cbegin();
        auto end = s.cend();
        allocations_left = budget;
        bool caught = false;
        try {
          switch (operation) {
            case 0: s.push(3, 40); break;
            case 1: s.push(1, 40); break;
            case 2: s.pop(1); break;
            case 3: s.pop(); break;
            case 4: s.front(1); break;
            case 5: s.front(); break;
          }
        }
        catch (std::bad_alloc const &) {
          caught = true;
        }
        allocations_left = -1;
        if (!caught) {
          succeeded = true;
          break;
        }
        ++failures;
        assert(s.size() == (mode == 0 ? 0u : 3u));
        assert(s.count(3) == 0);
        assert(s.count(1) == (mode == 0 ? 0u : 2u));
        assert(it == s.cbegin() && end == s.cend());
        if (mode != 0) {
          assert(*it == 1);
          assert(std::as_const(s).front().second == 30);
        }
        if (mode == 2) {
          assert(s.cbegin() == other.cbegin());
        }
      }
      assert(succeeded);
      if (operation < 2) {
        // At least the value and push-order allocations must have failed.
        assert(failures >= 2);
      }
    }
  }
}
#endif

void check_model(Stack const &s, std::vector<std::pair<int, int>> const &model) {
  assert(s.size() == model.size());
  if (model.empty()) {
    assert(s.cbegin() == s.cend());
    return;
  }
  assert(s.front().first == model.back().first);
  assert(s.front().second == model.back().second);
  auto it = s.cbegin();
  for (int key = 0; key < 12; ++key) {
    std::size_t count = 0;
    int last = 0;
    for (auto const &entry : model) {
      if (entry.first == key) {
        ++count;
        last = entry.second;
      }
    }
    assert(s.count(key) == count);
    if (count) {
      assert(it != s.cend() && *it++ == key);
      assert(s.front(key) == last);
    }
  }
  assert(it == s.cend());
}

void test_random() {
  std::mt19937 rng(12345);
  Stack s;
  std::vector<std::pair<int, int>> model;
  for (int step = 0; step < 20000; ++step) {
    int key = rng() % 12;
    int value = rng() % 10000;
    int op = rng() % 10;
    if (op < 5 || model.empty()) {
      s.push(key, value);
      model.emplace_back(key, value);
    }
    else if (op == 5) {
      s.pop();
      model.pop_back();
    }
    else if (op == 6 || op == 7) {
      auto it = model.end();
      while (it != model.begin()) {
        --it;
        if (it->first == key) {
          break;
        }
      }
      if (it->first != key) {
        expect_invalid([&] { s.pop(key); });
      }
      else if (op == 6) {
        s.pop(key);
        model.erase(it);
      }
      else {
        s.front(key) = value;
        it->second = value;
      }
    }
    else if (op == 8) {
      Stack copy = s;
      copy.push(key, value);
      check_model(s, model);
      copy.pop();
      check_model(copy, model);
    }
    else {
      s.clear();
      model.clear();
    }
    check_model(s, model);
  }
}

int main() {
  test_basic();
  test_cow();
  test_move_and_assignment();
  test_iterators();
  test_special_types();
  test_exceptions();
  assert(Value::live == 0);
#ifdef STACK_TEST_ALLOCATIONS
  test_allocations();
#endif
  test_random();
  std::cout << "All stack tests passed.\n";
}
