#ifndef STACK_LIB_H
#define STACK_LIB_H
#include <bits/stdc++.h>
//TODO FIX THE INCLUDES LATER

namespace cxx {
  template <typename K, typename V, typename C = std::less<K>>
  class stack {
  private:
    // Class stack uses the PIMPL idiom.
    // PIMPL allows for easy implementation of COW (copy on write).
    struct stack_impl;
    std::shared_ptr<stack_impl> p_impl;
    // TODO: remove digression.
    // https://en.cppreference.com/cpp/language/pimpl
    // using the experimental features is bad (not portable, etc etc).

    // Member p_impl MUST be accessed using these accessors.
    stack_impl      & impl()       { return *p_impl; }
    stack_impl const& impl() const { return *p_impl; }

  public:
    //michal
    //O(1).
    stack();
    stack(stack const &);
    stack(stack &&);

    //tymon
    //O(1) + O(~components).
    ~stack();

    //michal
    //O(1).
    stack & operator=(stack);

    //tymon
    //O(log n).
    void push(K const &, V const &);

    //michal
    //O(log n).
    void pop();

    //tymon
    //O(log n).
    void pop(K const &);

    //michal
    //O(1).
    // TODO jest juz pytanie (bez odpowiedzi) na forum moodle.mimuw.edu.pl/mod/forum/discuss.php?d=13060#p27445
    // stack s1 = stack();
    // s1.push(cos);
    // stack s2 = s1;
    // V v = s1.front().
    // czy v zmienia s2???
    // (raczej nie powinno, do momentu odpowiedzi zakladam ze nie)
    std::pair<K const &, V &> front();
    std::pair<K const &, V const &> front() const;

    //tymon
    //O(log n).
    V & front(K const &);
    V const & front(K const &) const;

    //michal
    //O(1).
    size_t size() const;

    //tymon
    //O(log n).
    size_t count(K const &) const;

    //michal
    //O(1).
    void clear();
//TODO figure out what the iterators are supposed to be/do/etc. if it's a struct/class etc etc
        /*
Iterator const_iterator umożliwia przeglądanie zbioru kluczy w kolejności określonej przez obiekt funkcyjny typu C. Ten iterator służy jedynie do przeglądania kluczy i za jego pomocą nie wolno modyfikować stosu. Jeśli nie nastąpiło skopiowanie stosu, to iterator pozostaje ważny. Iterator musi spełniać koncept std::forward_iterator. Przeglądanie wszystkich kluczy w czasie O(n)
.

 

Metody cbegin i cend zwracają const_iterator wskazujący odpowiednio na pierwszy i za ostatni klucz trzymany na stosie, według kolejności określonej przez obiekt funkcyjny typu C.

Iteratory powinny udostępniać operatory przypisania =, porównania == i !=, prefiksowy i postfiksowy ++ oraz dostępu do wartości * i ->. Wszelkie operacje w czasie O(logn)
.*/
    };

  template <typename K, typename V, typename C>
  struct stack<K, V, C>::stack_impl {
    // The big idea:
    // this stack_impl is the PIMPL implementation. the cow_counter is shared_ptr.use_count().
    // as per
    // https://www.stroustrup.com/3rd_safe.pdf pages 21-22
    // a map does not invalidate iterators.
    // therefore, the m_push_order always has the iterator, and it's valid.
    // and m_stack has the global_id -> can destroy the m_push_order element.
    // and m_push_order has the iterator to the key and needs to access only the last m_stack[K]
    // so iterator and elements can access each other in O(log n)/O(1).
    using global_id_t = size_t;
    using stack_map = std::map<K, std::map<global_id_t, V>, C>;
    stack_map m_stack;
    std::map<global_id_t, typename stack_map::iterator> m_push_order;
    size_t global_id = 0;

    stack_impl() = default;

    stack_impl(stack_impl const& other)
        : m_stack(other.m_stack), global_id(other.global_id) {
      for (auto it = m_stack.begin(); it != m_stack.end(); ++it) {
        for (auto const& entry : it->second) {
          m_push_order.emplace(entry.first, it);
        }
      }
    }
  };

  template <typename K, typename V, typename C>
  void stack<K, V, C>::pop() {
    if (!p_impl || p_impl->m_push_order.empty()) {
      throw std::invalid_argument("stack::pop: stack is empty");
    }
    if (p_impl.use_count() > 1) {
      p_impl = std::make_shared<stack_impl>(*p_impl);
    }
    auto top = std::prev(impl().m_push_order.end());
    auto key_it = top->second;
    key_it->second.erase(std::prev(key_it->second.end()));
    if (key_it->second.empty()) {
      impl().m_stack.erase(key_it);
    }
    impl().m_push_order.erase(top);
  }
}
#endif
