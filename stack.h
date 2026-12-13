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
    using stack_map = std::map<K, std::map<size_t, V>, C>;

    // Member p_impl MUST be accessed using these accessors.
    stack_impl      & impl()       { return *p_impl; }
    stack_impl const& impl() const { return *p_impl; }

    // This is a helper function that helps reduce code and (mostly) comment clutter.
    // ASSUMPTION: the caller has saved a copy of p_impl.
    void detach_if_shared() const;

  public:
    //michal
    //O(1).
    stack() noexcept;
    stack(stack const &);
    stack(stack &&) noexcept;

    //tymon
    //O(1) + O(~components).
    ~stack();

    //michal
    //O(1).
    stack & operator=(stack) noexcept;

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
    size_t size() const noexcept;

    //tymon
    //O(log n).
    size_t count(K const &) const;

    //michal
    //O(1).
    void clear() noexcept;

    class const_iterator {
      using map_it = stack_map::const_iterator;
      map_it it{};

      friend class stack<K, V, C>;
      explicit const_iterator(map_it i) noexcept : it(i) {}

    public:
      // Member types below are read by the standard library.
      using iterator_category = std::forward_iterator_tag;
      using value_type = K;
      using difference_type = map_it::difference_type;

      const_iterator() = default;

      // O(1)
      K const & operator*() const noexcept { return it->first; }
      K const * operator->() const noexcept { return &it->first; }

      const_iterator & operator++() noexcept { ++it; return *this; }
      const_iterator operator++(int) noexcept { auto old = *this; ++it; return old; }

      bool operator==(const_iterator const &) const = default;
    };

    const_iterator cbegin() const noexcept;
    const_iterator cend() const noexcept;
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

    // Invariant: if a key is in m_stack, it's associated map is not empty.
    stack_map m_stack;
    std::map<global_id_t, typename stack_map::iterator> m_push_order;

    bool references_exist = false;
    global_id_t global_id = 0;
    size_t count = 0;

    stack_impl() = default;

    // O(nlogn)
    stack_impl(stack_impl const& other)
        : m_stack(other.m_stack), global_id(other.global_id), count(other.count) {
      for (auto it = m_stack.begin(); it != m_stack.end(); ++it) {
        for (auto const& entry : it->second) {
          m_push_order.emplace(entry.first, it); // O(log n)
        }
      }
    }

    // Upon failure to modify the state, the stack_impl reverts the operations.
    void push(K const &, V const &);

    bool contains(K const &) const noexcept;

    // ASSUMPTION: supplied key exists in the map. Use method contains for checks.
    void pop(K const &) noexcept;
    V       & front(K const &) noexcept;
    V const & front(K const &) const noexcept;

    size_t count(K const &) const noexcept;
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

  // O(log n)
  template <typename K, typename V, typename C>
  void stack<K, V, C>::pop() {
    if (!p_impl || p_impl->m_push_order.empty()) {
      throw std::invalid_argument("stack::pop: stack is empty");
    }
    if (p_impl.use_count() > 1) {
      p_impl = std::make_shared<stack_impl>(*p_impl);
    }
    impl().references_exist = false; // there can't be any other owner
    auto top = std::prev(impl().m_push_order.end());
    auto key_it = top->second;
    key_it->second.erase(std::prev(key_it->second.end())); // deletion
    // of the last element in the key map (it is sorted via global id)
    if (key_it->second.empty()) {
      impl().m_stack.erase(key_it);
    }
    impl().m_push_order.erase(top);
  }


  template <typename K, typename V, typename C>
  void stack<K, V, C>::push(K const & k, V const & v) {
    // Save the pointer to the previous stack in case the operation fails.
    std::shared_ptr<stack_impl> previous_p_impl = p_impl;

    try {
      detach_if_shared();
      p_impl->push(k, v);
    }
    catch (...) {
      p_impl = previous_p_impl;
    }
  }

  //O(log n).
  template <typename K, typename V, typename C>
  void stack<K, V, C>::pop(K const & k) {
    if (!p_impl->contains(k)) {
      throw std::invalid_argument("Key was not found in the stack!");
    }

    // Save the pointer to the previous stack in case the operation fails.
    std::shared_ptr<stack_impl> previous_p_impl = p_impl;

    try {
      detach_if_shared();
      p_impl->pop(k);
    }
    catch (...) {
      p_impl = previous_p_impl;
    }
  }

  //O(log n).
  template <typename K, typename V, typename C>
  V & stack<K, V, C>::front(K const & k) {
    // Save the pointer to the previous stack in case the operation fails.
    std::shared_ptr<stack_impl> previous_p_impl = p_impl;

    try {
      detach_if_shared();
      return p_impl->front(k);
    }
    catch (...) {
      p_impl = previous_p_impl;
    }
  }

  template <typename K, typename V, typename C>
  V const & stack<K, V, C>::front(K const & k) const {
    return p_impl->front(k);
  }

  //O(log n).
  template <typename K, typename V, typename C>
  size_t stack<K, V, C>::count(K const & k) const {
    return p_impl->count(k);
  }

  // O(1)
  template <typename K, typename V, typename C>
  stack<K, V, C>::stack() noexcept : p_impl(nullptr) {}

  // O(nlogn)
  template <typename K, typename V, typename C>
  stack<K, V, C>::stack(const stack& other) : p_impl
  (other.p_impl && other.p_impl->references_exist ?
  std::make_shared<stack_impl>(*other.p_impl) : other.p_impl) {}

  // O(1)
  template <typename K, typename V, typename C>
  stack<K, V, C>::stack(stack&& other) noexcept : p_impl
  (std::move(other.p_impl)) {}

  // O(1)
  template <typename K, typename V, typename C>
  stack<K, V, C> & stack<K, V, C>::operator=(stack other) noexcept {
    p_impl.swap(other.p_impl);
    return *this;
  }

  // O(1)
  template <typename K, typename V, typename C>
  std::pair<K const &, V &> stack<K, V, C>::front() {
    if (!p_impl || p_impl->m_push_order.empty()) {
      throw std::invalid_argument("stack is empty");
    }
    if (p_impl.use_count() > 1) {
      p_impl = std::make_shared<stack_impl>(*p_impl);
    }
    impl().references_exist = true; // references_exist equals true because V is not const
    auto key_it = std::prev(impl().m_push_order.end());
    auto iter = key_it->second; // iterator to the map of the last added element
    return make_pair(iter->first, std::prev(iter->second.end())); // element with the same key
    // are sorted with respect to the global id, so the last element of the map is the last element
    // of the stack
  }

  // O(1)
  template <typename K, typename V, typename C>
  std::pair<K const &, V const &> stack<K, V, C>::front() const {
    if (!p_impl || p_impl->m_push_order.empty()) {
      throw std::invalid_argument("stack is empty");
    }
    auto key_it = std::prev(impl().m_push_order.end());
    auto iter = key_it->second;
    return make_pair(iter->first, std::prev(iter->second.end()));
  }

  // O(1)
  template <typename K, typename V, typename C>
  size_t stack<K, V, C>::size() const noexcept {
    return p_impl ? p_impl->m_push_order.size() : 0;
  }

  // O(n)
  template <typename K, typename V, typename C>
  void stack<K, V, C>::clear() noexcept {
    p_impl.reset();
  }

  template <typename K, typename V, typename C>
  stack<K, V, C>::const_iterator stack<K, V, C>::cbegin() const noexcept {
    return p_impl ? const_iterator(p_impl->m_stack.cbegin()) : const_iterator();
  }

  template <typename K, typename V, typename C>
  stack<K, V, C>::const_iterator stack<K, V, C>::cend() const noexcept {
    return p_impl ? const_iterator(p_impl->m_stack.cend()) : const_iterator();
  }

  // Methods of stack_impl.

  template <typename K, typename V, typename C>
  void stack<K, V, C>::stack_impl::push(K const & k, V const & v) {
    // If this throws, then the state is not changed (and the caller catches the exception).
    auto [it, created] = m_stack.try_emplace(k, {});
    auto &k_key_map = it->second;

    try {
      k_key_map[global_id] = v;
    }
    catch (...) {
      if (created) {
        m_stack.erase(it);
      }
      throw;
    }

    // Change the invariants upon success. Modyfying the stack invalidates references.
    global_id = global_id + 1;
    references_exist = false;
  }

  template <typename K, typename V, typename C>
  void stack<K, V, C>::stack_impl::pop(K const & k) noexcept {
    auto &k_key_map = m_stack[K];
    auto &[id, value] = *k_key_map.rbegin();

    // Remove the front-most value with the given key.
    m_push_order.erase(id);

    // Remove the value and free memory held by the empty key.
    k_key_map.erase(k_key_map.rbegin());
    if (k_key_map.empty()) {
      m_stack.erase(k);
    }
  }

  template <typename K, typename V, typename C>
  bool stack<K, V, C>::stack_impl::contains(K const & k) const noexcept {
    return m_stack.contains(K);
  }

  template <typename K, typename V, typename C>
  V & stack<K, V, C>::stack_impl::front(K const & k) noexcept {
    references_exist = true;
    return m_stack[k].rbegin()->second;
  }

  template <typename K, typename V, typename C>
  V const & stack<K, V, C>::stack_impl::front(K const & k) const noexcept {
    return m_stack[k].rbegin()->second;
  }

  template <typename K, typename V, typename C>
  stack<K, V, C>::stack_impl::count(K const & k) const noexcept {
    auto it = m_stack.find(k);
    return it == m_stack.end() ? 0 : it->second.size();
  }

}


//TODO figure out what the iterators are supposed to be/do/etc. if it's a struct/class etc etc
        /*
Iterator const_iterator umożliwia przeglądanie zbioru kluczy w kolejności określonej przez obiekt funkcyjny typu C. Ten iterator służy jedynie do przeglądania kluczy i za jego pomocą nie wolno modyfikować stosu. Jeśli nie nastąpiło skopiowanie stosu, to iterator pozostaje ważny. Iterator musi spełniać koncept std::forward_iterator. Przeglądanie wszystkich kluczy w czasie O(n)
.

 

Metody cbegin i cend zwracają const_iterator wskazujący odpowiednio na pierwszy i za ostatni klucz trzymany na stosie, według kolejności określonej przez obiekt funkcyjny typu C.

Iteratory powinny udostępniać operatory przypisania =, porównania == i !=, prefiksowy i postfiksowy ++ oraz dostępu do wartości * i ->. Wszelkie operacje w czasie O(logn)
.*/
#endif
