#ifndef STACK_LIB_H
#define STACK_LIB_H

#include <cstddef> // Used for std::size_t
#include <functional> // Used for std::less
#include <iterator> // Used for std::prev
#include <map>
#include <memory> // Used for std::shared_ptr, std::make_shared
#include <stdexcept> // Used for invalid argument
#include <utility> // Used for std::pair, std::move

namespace cxx {
  template <typename K, typename V, typename C = std::less<K>>
  class stack {
  private:
    // Class stack uses the PIMPL idiom.
    // PIMPL allows for easy implementation of COW (copy on write).
    struct stack_impl;
    std::shared_ptr<stack_impl> p_impl;
    using stack_map = std::map<K, std::map<std::size_t, V>, C>;

    // Member p_impl methods MUST be invoked through these accessors.
    // (It passes the constness)
    stack_impl      & impl()       { return *p_impl; }
    stack_impl const& impl() const { return *p_impl; }

    // These helpers clean up code and comment clutter
    // It's not const, for COW semantics only a write necessitates a copy.
    // And write methods are not const.
    void ensure_impl_non_null();
    // ASSUMPTION: the caller has saved a copy of p_impl.
    void detach_if_shared();

  public:
    //O(1).
    stack() noexcept;
    stack(stack const &);
    stack(stack &&) noexcept;

    //O(1) + O(~components).
    ~stack();

    //O(1).
    stack & operator=(stack) noexcept;

    //O(log n).
    void push(K const &, V const &);

    //O(log n).
    void pop();

    //O(log n)
    void pop(K const &);

    //O(1).
    std::pair<K const &, V &> front();
    std::pair<K const &, V const &> front() const;

    //O(log n).
    V & front(K const &);
    V const & front(K const &) const;

    //O(1).
    std::size_t size() const noexcept;

    //O(log n).
    std::size_t count(K const &) const noexcept;

    //O(1).
    void clear() noexcept;

    // This class has the implemtation of methods inside of itself.
    // This breaks style, but they are one liners.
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
      K const * operator->() const noexcept { return std::addressof(it->first); }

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

    // TODO make the using stack_map nicer, it's declared twice in parent/here
    //using stack_map = std::map<K, std::map<std::size_t, V>, C>;
    using global_id_t = std::size_t;
    using stack_map = std::map<K, std::map<global_id_t, V>, C>;

    // Invariant: if a key is in m_stack, it's associated map is not empty.
    stack_map m_stack;
    std::map<global_id_t, typename stack_map::iterator> m_push_order;

    bool references_exist = false;
    global_id_t global_id = 0;

    stack_impl() = default;

    // O(nlogn)
    stack_impl(stack_impl const& other)
        : m_stack(other.m_stack), global_id(other.global_id) {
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

    // ASSUMPTION: stack is not empty.
    std::pair<K const &, V       &> front() noexcept;
    std::pair<K const &, V const &> front() const noexcept;

    std::size_t count(K const &) const noexcept;

    void pop() noexcept;
  };

  // Methods of stack.

  // If member p_impl is not a valid pointer, make it a valid empty stack.
  template <typename K, typename V, typename C>
  void stack<K, V, C>::ensure_impl_non_null() {
    if (!p_impl) {
      p_impl = std::make_shared<stack_impl>();
    }
  }

  template <typename K, typename V, typename C>
  void stack<K, V, C>::detach_if_shared() {
    // A copy of the underlying stack is required only if the underlying stack is shared.
    // (compare with 2, because of the saved copy)

    if (p_impl.use_count() > 2) {
      p_impl = std::make_shared<stack_impl>(*p_impl);
    }
  }

  // O(1).
  template <typename K, typename V, typename C>
  stack<K, V, C>::stack() noexcept : p_impl(nullptr) {}

  // O(nlogn).
  template <typename K, typename V, typename C>
  stack<K, V, C>::stack(stack const & other) :
    p_impl(other.p_impl && other.p_impl->references_exist
      ? std::make_shared<stack_impl>(*other.p_impl)
      : other.p_impl) {}

  // O(1).
  template <typename K, typename V, typename C>
  stack<K, V, C>::stack(stack&& other) noexcept : p_impl
  (std::move(other.p_impl)) {}

  // Destructor implicitly calls std::shared_ptr<> destructor.
  template <typename K, typename V, typename C>
  stack<K, V, C>::~stack() {};

  // O(1).
  template <typename K, typename V, typename C>
  stack<K, V, C> & stack<K, V, C>::operator=(stack other) noexcept {
    p_impl.swap(other.p_impl);
    return *this;
  }

  // O(log n).
  template <typename K, typename V, typename C>
  void stack<K, V, C>::push(K const & k, V const & v) {
    ensure_impl_non_null();
    // Save the pointer to the previous stack in case the operation fails.
    std::shared_ptr<stack_impl> previous_p_impl = p_impl;

    try {
      detach_if_shared();
      p_impl->push(k, v);
    }
    catch (...) {
      p_impl = previous_p_impl;
      throw;
    }
  }

  // O(log n).
  template <typename K, typename V, typename C>
  void stack<K, V, C>::pop() {
    if (!p_impl || 0 == impl().size()) {
      throw std::invalid_argument("stack::pop: stack is empty.");
    }
    // Save the pointer to the previous stack in case the operation fails.
    std::shared_ptr<stack_impl> previous_p_impl = p_impl;

    try {
      detach_if_needed();
      impl().pop();
    }
    catch (...) {
      p_impl = previous_p_impl;
      throw;
    }
  }

  //O(log n).
  template <typename K, typename V, typename C>
  void stack<K, V, C>::pop(K const & k) {
    if (!p_impl || !impl().contains(k)) {
      throw std::invalid_argument("stack::pop: key not found.");
    }

    // Save the pointer to the previous stack in case the operation fails.
    std::shared_ptr<stack_impl> previous_p_impl = p_impl;

    try {
      detach_if_shared();
      p_impl->pop(k);
    }
    catch (...) {
      p_impl = previous_p_impl;
      throw;
    }
  }

  //O(log n).
  template <typename K, typename V, typename C>
  V & stack<K, V, C>::front(K const & k) {
    if (!p_impl || !impl().contains(k)) {
      throw std::invalid_argument("stack::front: key not found.");
    }
    // Save the pointer to the previous stack in case the operation fails.
    std::shared_ptr<stack_impl> previous_p_impl = p_impl;

    try {
      detach_if_shared();
      return p_impl->front(k);
    }
    catch (...) {
      p_impl = previous_p_impl;
      throw;
    }
  }

  template <typename K, typename V, typename C>
  V const & stack<K, V, C>::front(K const & k) const {
    return p_impl ? impl().front(k) : throw std::invalid_argument("stack::front: key not found.");
  }

  //O(log n).
  template <typename K, typename V, typename C>
  std::size_t stack<K, V, C>::count(K const & k) const noexcept {
    return p_impl ? impl().count(k) : 0;
  }


  // O(log n).
  template <typename K, typename V, typename C>
  std::pair<K const &, V const &> stack<K, V, C>::stack_impl::front() const noexcept {
    // Member's m_push_order top holds the iterator to the map with latest added key.
    auto it_last_map = m_push_order.rbegin()->second;

    // And this map's end hold's the last value in the stack.
    auto it_last_k = it_last_map->second.rbegin();

    return { it_last_map->first, it_last_k->second };
  }

  // O(log n).
  template <typename K, typename V, typename C>
  std::pair<K const &, V &> stack<K, V, C>::stack_impl::front() noexcept {
    references_exist = true;
    // Member's m_push_order top holds the iterator to the map with latest added key.
    auto it_last_map = m_push_order.rbegin()->second;

    // And this map's end hold's the last value in the stack.
    auto it_last_k = it_last_map->second.rbegin();

    return { it_last_map->first, it_last_k->second };
  }
  // O(1).
  template <typename K, typename V, typename C>
  std::pair<K const &, V &> stack<K, V, C>::front() {
    if (0 == size()) {
      throw std::invalid_argument("stack::front: stack is empty.");
    }
    // Save the pointer to the previous stack in case the operation fails.
    std::shared_ptr<stack_impl> previous_p_impl = p_impl;

    try {
      // This front method is not const, a reference may silently change values on the stack.
      detach_if_shared();
    }
    catch (...) {
      p_impl = previous_p_impl;
      throw;
    }

    return impl().front();
  }

  // O(1).
  template <typename K, typename V, typename C>
  std::pair<K const &, V const &> stack<K, V, C>::front() const {
    if (0 == size()) {
      throw std::invalid_argument("stack is empty");
    }
    // This front method is const, so the references may not change values on the stack.
    // Therefore, no detach/update reference flag is needed.
    return impl().front();
  }

  // O(1).
  template <typename K, typename V, typename C>
  std::size_t stack<K, V, C>::size() const noexcept {
    return p_impl ? p_impl->m_push_order.size() : 0;
  }

  // O(n).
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
    // If this throws, then the state is not changed (and the caller get's an exception).
    auto [it_key_map, created] = m_stack.try_emplace(k);
    auto &k_key_map = it_key_map->second;

    // Put v into m_stack and m_push_order.
    // Each catch reverts the operation before the try block.
    try {
      auto [it_kv, created_kv] = k_key_map.try_emplace(global_id, v);
      // k_key_map[global_id] = v;
      try {
        //m_push_order[global_id] = std::prev(k_key_map.end());
        m_push_order[global_id] = it_key_map;
        ++global_id;
      }
      catch (...) {
        k_key_map.erase(std::prev(k_key_map.end()));
        throw;
      }
    }
    catch (...) {
      if (created) {
        m_stack.erase(it_key_map);
      }
      throw;
    }

    // Change the invariants upon success. Modyfying the stack invalidates references.
    global_id = global_id + 1;
    references_exist = false;
  }

  template <typename K, typename V, typename C>
  void stack<K, V, C>::stack_impl::pop(K const & k) noexcept {
    auto &k_key_map = m_stack[k];
    auto &[id, value] = *k_key_map.rbegin();

    // Remove the front-most value with the given key.
    m_push_order.erase(id);

    // Remove the value and free memory held by the empty key.
    k_key_map.erase(std::prev(k_key_map.end()));
    if (k_key_map.empty()) {
      m_stack.erase(k);
    }
  }

  template <typename K, typename V, typename C>
  bool stack<K, V, C>::stack_impl::contains(K const & k) const noexcept {
    return m_stack.contains(k);
  }

  template <typename K, typename V, typename C>
  V & stack<K, V, C>::stack_impl::front(K const & k) noexcept {
    references_exist = true;
    return m_stack[k].rbegin()->second;
  }

  template <typename K, typename V, typename C>
  V const & stack<K, V, C>::stack_impl::front(K const & k) const noexcept {
    return m_stack.find(k)->second.rbegin()->second;
  }

  template <typename K, typename V, typename C>
  std::size_t stack<K, V, C>::stack_impl::count(K const & k) const noexcept {
    auto it = m_stack.find(k);
    return it == m_stack.end() ? 0 : it->second.size();
  }

  template <typename K, typename V, typename C>
  void stack<K, V, C>::stack_impl::pop() const noexcept {
    // Member's m_push_order top holds the iterator to the map with latest added key.
    auto &k_key_map = m_push_order.rbegin()->second;
    k_key_map.erase(std::prev(k_key_map.end()));
    
    // Free k_key_map if empty.
    if (k_key_map.empty()) {
      m_stack.erase(m_push_order.rbegin()->second);
    }

    m_push_order.erase(std::prev(m_push_order.end()));
  }
}

#endif
