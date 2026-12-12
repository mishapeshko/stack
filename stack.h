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

    // Member p_impl MUST be accessed using these accessors.
    stack_impl      & impl()       { return *p_impl; }
    stack_impl const& impl() const { return *p_impl; }

    // This is a helper function that helps reduce code and (mostly) comment clutter.
    // ASSUMPTION: the caller has saved a copy of p_impl.
    void detach_if_shared() const;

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
    //O(log n) amortized. (may copy)
    void push(K const &, V const &);

    //michal
    //O(log n).
    void pop();

    //tymon
    //O(log n) amortized. (may copy)
    void pop(K const &);

    //michal
    //O(1).
    std::pair<K const &, V &> front();
    std::pair<K const &, V const &> front() const;

    //tymon
    //O(log n) amortized. (may copy)
    V & front(K const &);
    //O(log n).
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


  }; // Class stack.

  template <typename K, typename V, typename C>
  struct stack<K, V, C>::stack_impl {
    // The big idea:
    // Elements are put into two maps, one that holds push-order
    // and one holding maps of values with homogenous keys.
    //
    // Each element, when pushed, is given a per-stack unique monotonically increasing id,
    // which (combined with iterators inside of order map)
    // allows for easy and fast cross reference.
    //
    // Note: member references_exist is required to prevent modification of unrelated stacks.

    using global_id_t = size_t;
    using stack_map = std::map<K, std::map<global_id_t, V>, C>;

    stack_map m_stack;
    std::map<global_id_t, typename stack_map::iterator> m_push_order;

    bool references_exist = false;
    global_id_t global_id = 0;
    size_t count = 0;

    stack_impl() = default;

    stack_impl(stack_impl const& other)
        : m_stack(other.m_stack), global_id(other.global_id), count(other.count) {
      for (auto it = m_stack.begin(); it != m_stack.end(); ++it) {
        for (auto const& entry : it->second) {
          m_push_order.emplace(entry.first, it);
        }
      }
    }

    void push(K const &, V const &);

    bool contains(K const &);
    void pop(K const &);

    V       & front(K const &);
    V const & front(K const &) const;

    size_t count(K const &) const;
  };

  // Methods of stack.

  template <typename K, typename V, typename C>
  void stack<K, V, C>::detach_if_shared() const {
    // A copy of the underlying stack is required only if the underlying stack is shared.
    // (compare with 2, because of the saved copy)

    if (p_impl.use_count() > 2) {
      p_impl = std::make_shared(*p_impl);
    }
  }

  // Destructor implicitly calls std::shared_ptr<> destructor.
  template <typename K, typename V, typename C>
  stack<K, V, C>::~stack() {};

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


  template <typename K, typename V, typename C>
  void stack<K, V, C>::push(K const &, V const &) {
    // Save the pointer to the previous stack in case the operation fails.
    std::shared_ptr<stack_impl> previous_p_impl = p_impl;

    try {
      detach_if_shared();
      p_impl->push(K, V);
    }
    catch (...) {
      p_impl = previous_p_impl;
    }
  }

  //O(log n).
  template <typename K, typename V, typename C>
  void stack<K, V, C>::pop(K const &) {
    if (!p_impl->contains(K)) {
      throw std::invalid_argument("Key was not found in the stack!");
    }

    // Save the pointer to the previous stack in case the operation fails.
    std::shared_ptr<stack_impl> previous_p_impl = p_impl;

    try {
      detach_if_shared();
      p_impl->pop(K);
    }
    catch (...) {
      p_impl = previous_p_impl;
    }
  }

  //O(log n). 
  template <typename K, typename V, typename C>
  V & stack<K, V, C>::front(K const &) {
    // Save the pointer to the previous stack in case the operation fails.
    std::shared_ptr<stack_impl> previous_p_impl = p_impl;

    try {
      detach_if_shared();
      return p_impl->front(K);
    }
    catch (...) {
      p_impl = previous_p_impl;
    }
  }

  template <typename K, typename V, typename C>
  V const & stack<K, V, C>::front(K const &) const {
    return p_impl->front(K);
  }

  //O(log n).
  template <typename K, typename V, typename C>
  size_t stack<K, V, C>::count(K const &) const {
    return p_impl->count(K);
  }

  // Methods of stack_impl.
}
//TODO figure out what the iterators are supposed to be/do/etc. if it's a struct/class etc etc
        /*
Iterator const_iterator umożliwia przeglądanie zbioru kluczy w kolejności określonej przez obiekt funkcyjny typu C. Ten iterator służy jedynie do przeglądania kluczy i za jego pomocą nie wolno modyfikować stosu. Jeśli nie nastąpiło skopiowanie stosu, to iterator pozostaje ważny. Iterator musi spełniać koncept std::forward_iterator. Przeglądanie wszystkich kluczy w czasie O(n)
.

 

Metody cbegin i cend zwracają const_iterator wskazujący odpowiednio na pierwszy i za ostatni klucz trzymany na stosie, według kolejności określonej przez obiekt funkcyjny typu C.

Iteratory powinny udostępniać operatory przypisania =, porównania == i !=, prefiksowy i postfiksowy ++ oraz dostępu do wartości * i ->. Wszelkie operacje w czasie O(logn)
.*/
#endif
