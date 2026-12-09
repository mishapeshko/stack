#IFNDEF STACK_LIB_H
#DEFINE STACK_LIB_H
#include <bits/stdc++.h>
//TODO FIX THE INCLUDES LATER


namespace cxx {
	template <typename K, typename V, typename C>
	class stack {
	private:
		// Class stack uses the PIMPL idiom.
		// PIMPL allows for easy implementation of COW (copy on write).
		struct stack_impl;
		// TODO check if propagate const is the right use case
		// https://en.cppreference.com/cpp/language/pimpl
		std::experimental::propagate_const<
			std::shared_ptr<
				stack_impl>> p_impl;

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
		//O(1).
		size_t count(K const &) const;

		//michal
		//O(log n).
		size_t count(K const &) const;

		//tymon
		//O(1).
		void clear();
//TODO figure out what the iterators are supposed to be/do/etc.
		/*
Iterator const_iterator umożliwia przeglądanie zbioru kluczy w kolejności określonej przez obiekt funkcyjny typu C. Ten iterator służy jedynie do przeglądania kluczy i za jego pomocą nie wolno modyfikować stosu. Jeśli nie nastąpiło skopiowanie stosu, to iterator pozostaje ważny. Iterator musi spełniać koncept std::forward_iterator. Przeglądanie wszystkich kluczy w czasie O(n)
.

 

Metody cbegin i cend zwracają const_iterator wskazujący odpowiednio na pierwszy i za ostatni klucz trzymany na stosie, według kolejności określonej przez obiekt funkcyjny typu C.

Iteratory powinny udostępniać operatory przypisania =, porównania == i !=, prefiksowy i postfiksowy ++ oraz dostępu do wartości * i ->. Wszelkie operacje w czasie O(logn)
.*/
	}

	struct stack_impl {
		using global_id_t = size_t;
		std::map<K, std::map<global_id_t, V>> m_stack;
		std::map<global_id_t, std::map<global_id_t, V>::iterator> m_push_order;
	};
}
#ENDIF
