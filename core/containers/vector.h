#ifndef VECTOR_H
#define VECTOR_H

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <cstring>
#include <iterator>
#include <memory>
#include <print>
#include <ranges>
#include <stdexcept>
#include <type_traits>
#include <utility>

#include <core/utilities/contract_assert.h>
#include <core/utilities/exception_guard.h>

// Godbolt: https://compiler-explorer.com/z/vjKh4WP1E

namespace qx {

	// Copy constructs the elements in the destination range out from elements in the
	// source range [first,last). uninitialized_copy only supports non-overlapping ranges.
	template <typename InputIter, typename OutputIter>
	OutputIter uninitialized_copy(InputIter first, InputIter last, OutputIter out) {
		auto old_out = out;
		auto guard = ExceptionGuard([&]() { std::destroy(old_out, out); });

		for (auto it{first}; it != last; ++it) {
			std::construct_at(std::addressof(*out), *it);
			++out;
		}
		guard.complete();
		return out;
	}

	template <typename InputIter, typename OutputIter>
	OutputIter uninitialized_move_if_no_except(InputIter first, InputIter last, OutputIter out) {
		if constexpr (!std::is_nothrow_move_constructible_v<std::iter_value_t<InputIter>> &&
		              std::is_copy_constructible_v<std::iter_value_t<InputIter>>) {
			return qx::uninitialized_copy(first, last, out);
		} else {
			return qx::uninitialized_copy(std::make_move_iterator(first), std::make_move_iterator(last), out);
		}
	}

	template <std::forward_iterator ForwardIterator>
	void uninitialized_default_construct(ForwardIterator first, ForwardIterator last) {
		auto it{first};
		auto guard = ExceptionGuard([&]() { std::destroy(first, it); });
		for (; it != last; ++it) {
			std::construct_at(std::addressof(*it));
		}
		guard.complete();
	}

	template <typename T>
	struct vector {
		using value_type = T;
		using reference = T &;
		using const_reference = const T &;
		using size_type = std::size_t;
		using difference_type = std::ptrdiff_t;
		using pointer = T *;
		using const_pointer = const T *;
		using iterator = pointer;
		using const_iterator = const_pointer;

		// A SplitBuffer is a contiguous array data structure. It may hold spare capacity at both ends of the
		// sequence. This allows a SplitBuffer to grow both the front and the back without relocating its contents
		// until it runs out of room.
		//
		// The sequence is stored as a contiguous chunk of memory delimited by the following pointers (`o` denotes
		// the uninitialized memory and `x` denotes a valid object.)
		//
		//     |oooooooooooooooooooxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxoooooooooooooooooooooooo|
		//      ^                  ^                                    ^                       ^
		//    front_cap_        begin_                                 end_                 back_cap_
		//
		// The range [front_cap, begin) contains the uninitialized memory. It is referred to as the front spare
		// capacity.
		// The range [begin, end) contains the valid objects. It is referred to as the valid range.
		// The range [end, back_cap) contains uninitialized memory. It is referred to as the back spare capacity.
		struct SplitBuffer {
			using value_type = T;
			using reference = T &;
			using const_reference = const T &;
			using size_type = std::size_t;
			using difference_type = std::ptrdiff_t;
			using pointer = T *;
			using const_pointer = const T *;
			using iterator = pointer;
			using const_iterator = const_pointer;

			[[nodiscard]] constexpr pointer front_cap() {
				return begin_cap_;
			}

			[[nodiscard]] constexpr const_pointer front_cap() const {
				return begin_cap_;
			}

			[[nodiscard]] constexpr pointer back_cap() {
				return end_cap_;
			}

			[[nodiscard]] constexpr const_pointer back_cap() const {
				return end_cap_;
			}

			[[nodiscard]] constexpr size_type front_spare() const {
				return std::distance(begin_cap_, begin_);
			}

			[[nodiscard]] constexpr size_type back_spare() const {
				return std::distance(end_, end_cap_);
			}

			[[nodiscard]] constexpr pointer begin() {
				return begin_;
			}

			[[nodiscard]] constexpr const_pointer begin() const {
				return begin_;
			}

			[[nodiscard]] constexpr pointer end() {
				return end_;
			}

			[[nodiscard]] constexpr const_pointer end() const {
				return end_;
			}

			[[nodiscard]] constexpr size_type size() const {
				return std::distance(begin_, end_);
			}

			[[nodiscard]] constexpr bool empty() const {
				return size() == 0;
			}

			[[nodiscard]] constexpr size_type capacity() const {
				if (begin_cap_ == nullptr) {
					return 0;
				}
				return std::distance(begin_cap_, end_cap_);
			}

			constexpr void set_data(pointer new_begin) {
				begin_ = new_begin;
			}

			constexpr void set_valid_range(pointer begin, pointer end) {
				begin_ = begin;
				end_ = end;
			}

			constexpr void set_valid_range(pointer begin, size_type size) {
				begin_ = begin;
				end_ = begin_ + size;
			}

			constexpr void set_sentinel(pointer end) {
				end_ = end;
			}

			constexpr void set_sentinel(size_type size) {
				end_ = begin_ + size;
			}

			constexpr void reset() {
				begin_cap_ = nullptr;
				begin_ = nullptr;
				end_ = nullptr;
				end_cap_ = nullptr;
			}

			constexpr friend void swap(SplitBuffer &lhs, SplitBuffer &rhs) noexcept {
				lhs.swap(rhs);
			}

			constexpr void swap(SplitBuffer &other) noexcept {
				using std::swap;
				std::swap(begin_cap_, other.begin_cap_);
				std::swap(begin_, other.begin_);
				std::swap(end_, other.end_);
				std::swap(end_cap_, other.end_cap_);
			}

			constexpr void swap_layout(vector &vec) {
				std::swap(begin_, vec.begin_);
				std::swap(end_, vec.end_);
				std::swap(end_cap_, vec.end_cap_);
				begin_cap_ = begin_;
			}

			// Default constructor
			constexpr SplitBuffer()
			    : begin_cap_{nullptr},
			      begin_{nullptr},
			      end_{nullptr},
			      end_cap_{nullptr} {
			}

			constexpr SplitBuffer(size_type capacity, size_type start)
			    : SplitBuffer() {
				if (capacity > 0) {
					auto raw_mem = static_cast<pointer>(::operator new(sizeof(T) * capacity));
					begin_cap_ = raw_mem;
					begin_ = begin_cap_ + start;
					end_ = begin_;
					end_cap_ = begin_cap_ + capacity;
				}
			}

			constexpr SplitBuffer(const SplitBuffer &) = delete;
			constexpr SplitBuffer(SplitBuffer &&) = delete;
			constexpr SplitBuffer &operator=(SplitBuffer &&) = delete;

			// Construct a T element in place at end() from a pack of arguments
			template <typename... Args>
			requires std::is_constructible_v<T, Args...>
			constexpr void construct_at_end(Args &&...args) {
				std::construct_at(end(), std::forward<Args>(args)...);
				++end_;
			}

			constexpr void destruct_at_end() {
				std::destroy_at(--end_);
			}

			constexpr void destruct_at_begin() {
				std::destroy_at(begin_);
				++begin_;
			}

			constexpr void copy_to_end(const vector &other) {
				auto const new_end = qx::uninitialized_copy(other.begin(), other.end(), end());
				end_ = new_end;
			}

			constexpr void move_to_end(vector &&other) noexcept(std::is_nothrow_move_constructible_v<T>) {
				auto const new_end = uninitialized_move_if_no_except(other.begin(), other.end(), end());
				end_ = new_end;
			}

			constexpr void move_to_begin(vector &&other) noexcept(std::is_nothrow_move_constructible_v<T>) {
				auto const new_begin = begin_ - other.size();
				uninitialized_move_if_no_except(other.begin(), other.end(), new_begin);
				begin_ = new_begin;
			}

			constexpr void clear() {
				for (auto it{end()}; it != begin(); --it) {
					destruct_at_end();
				}
				end_ = begin_;
			}

			constexpr void deallocate_storage() {
				::operator delete(begin_cap_);
				reset();
			}

			constexpr void destroy_split_buffer() {
				if (!empty()) {
					clear();
				}

				if (capacity() > 0) {
					deallocate_storage();
				}
			}

			constexpr ~SplitBuffer() {
				destroy_split_buffer();
			}

		private:
			pointer begin_cap_;
			pointer begin_;
			pointer end_;
			pointer end_cap_;
		};

	public:
		constexpr vector()
		    : begin_{nullptr},
		      end_{nullptr},
		      end_cap_{nullptr} {
		}

		explicit constexpr vector(size_type n)
		    : vector() {
			SplitBuffer new_buf(n, 0);
			qx::uninitialized_default_construct(new_buf.begin(), new_buf.begin() + n);
			new_buf.set_sentinel(n);
			new_buf.swap_layout(*this);
		}

		pointer begin() {
			return begin_;
		}

		const_pointer begin() const {
			return begin_;
		}

		pointer end() {
			return end_;
		}

		const_pointer end() const {
			return end_;
		}

		constexpr vector(size_type n, const_reference value)
		    : vector() {
			SplitBuffer new_buf(n, 0);
			for (auto i{0uz}; i < n; ++i) {
				new_buf.construct_at_end(value);
			}
			new_buf.set_sentinel(n);
			new_buf.swap_layout(*this);
		}

		template <std::forward_iterator ForwardIterator>
		constexpr vector(ForwardIterator first, ForwardIterator last)
		    : vector() {
			auto num_elements = std::distance(first, last);
			SplitBuffer new_buf(num_elements, 0);
			qx::uninitialized_copy(first, last, new_buf.end());
			new_buf.set_sentinel(num_elements);
			new_buf.swap_layout(*this);
		}

		template <std::input_iterator InputIterator>
		constexpr vector(InputIterator first, InputIterator last)
		    : vector() {
			auto element_count{0uz};
			constexpr size_type initial_capacity{8};
			constexpr size_type growth_factor{2};
			SplitBuffer buf(initial_capacity, 0);
			while (first != last) {
				if (buf.size() == buf.capacity()) {
					size_type old_capacity = buf.capacity();
					size_type new_capacity = std::max(growth_factor * old_capacity, initial_capacity);
					SplitBuffer new_buf(new_capacity, 0);
					uninitialized_move_if_no_except(buf.begin(), buf.end(), new_buf.end());
					new_buf.set_sentinel(element_count);
					new_buf.construct_at_end(*first);
					new_buf.swap(buf);
				} else {
					buf.construct_at_end(*first);
				}
				++first;
				++element_count;
			}
			buf.swap_layout(*this);
		}

		constexpr vector(const vector &other)
		    : vector() {
			SplitBuffer new_buf(other.capacity(), 0);
			new_buf.copy_to_end(other);
			new_buf.swap_layout(*this);
		}

		friend void swap(vector &lhs, vector &rhs) noexcept {
			lhs.swap(rhs);
		}

		void swap(vector &other) noexcept {
			std::swap(begin_, other.begin_);
			std::swap(end_, other.end_);
			std::swap(end_cap_, other.end_cap_);
		}

		constexpr vector &operator=(const vector &other) {
			vector(other).swap(*this);
			return *this;
		}

		constexpr vector(vector &&other) noexcept
		    : begin_{std::exchange(other.begin_, nullptr)},
		      end_{std::exchange(other.end_, nullptr)},
		      end_cap_{std::exchange(other.end_cap_, nullptr)} {
		}

		constexpr vector &operator=(vector &&other) noexcept {
			vector(std::move(other)).swap(*this);
			return *this;
		}

		constexpr void deallocate_storage() {
			if (begin_) {
				::operator delete(begin_, capacity() * sizeof(value_type));
			}
		}

		~vector() {
			destroy_and_deallocate_storage();
		}

		constexpr void clear() {
			std::destroy(begin(), end());
			end_ = begin_;
		}

		constexpr void destroy_and_deallocate_storage() {
			if (size() > 0) {
				clear();
			}
			deallocate_storage();
			reset();
		}

		[[nodiscard]] constexpr size_type size() const {
			return std::distance(begin_, end_);
		}

		[[nodiscard]] constexpr size_type capacity() const {
			return std::distance(begin_, end_cap_);
		}

		[[nodiscard]] constexpr bool empty() const {
			return size() == 0;
		}

		// Appends a new element to the end of the container. The element is constructed in-place.
		// If an exception is thrown for any reason, this function has no effect(strong exception safety
		// guarantee).
		template <typename... Args>
		requires std::is_constructible_v<T, Args...>
		constexpr reference emplace_back(Args &&...args) {
			if (size() != capacity()) {
				emplace_back_assume_capacity(std::forward<Args>(args)...);
			} else {
				emplace_back_slow_path(std::forward<Args>(args)...);
			}
			return *(end() - 1);
		}

		constexpr void push_back(const_reference value) {
			emplace_back(value);
		}

		constexpr void push_back(value_type &&value) {
			emplace_back(std::move(value));
		}

		constexpr reference front() {
			return *begin();
		}

		constexpr const_reference front() const {
			return *begin();
		}

		constexpr reference back() {
			return *(end() - 1);
		}

		constexpr const_reference back() const {
			return *(end() - 1);
		}

		constexpr reference operator[](size_type index) {
			return *(begin() + index);
		}

		constexpr const_reference operator[](size_type index) const {
			return *(begin() + index);
		}

		constexpr reference at(size_type index) {
			if (index >= size()) {
				throw std::out_of_range(
				    "The requested element is not within the range of the container, out-of-bounds access.");
			}

			return *(begin() + index);
		}

		constexpr const_reference at(size_type index) const {
			if (index >= size()) {
				throw std::out_of_range(
				    "The requested element is not within the range of the container, out-of-bounds access.");
			}

			return *(begin() + index);
		}

		constexpr void pop_back() {
			std::destroy_at(--end_);
		}

		constexpr void reserve(size_type new_capacity) {
			if (new_capacity > capacity()) {
				SplitBuffer new_buf(new_capacity, 0);
				auto new_end = qx::uninitialized_move_if_no_except(begin_, end_, new_buf.begin());
				new_buf.set_sentinel(new_end);
				new_buf.swap_layout(*this);
			}
		}

		constexpr void resize(size_type new_size) {
			static_assert(std::is_default_constructible_v<value_type>);
			if (new_size == size()) {
				return;
			}

			auto old_size = size();

			if (new_size < size()) {
				auto new_end = begin_ + new_size;
				std::destroy(new_end, end_);
				end_ = new_end;
			} else {
				if (new_size > capacity()) {
					reserve(new_size);
				}
				qx::uninitialized_default_construct(begin_ + old_size, begin_ + new_size);
				end_ = begin_ + new_size;
			}
		}

	private:
		pointer begin_;
		pointer end_;
		pointer end_cap_;

		// Precondition: The vector must not have a memory allocation.
		constexpr void reset() {
			begin_ = nullptr;
			end_ = nullptr;
			end_cap_ = nullptr;
		}

		template <typename... Args>
		constexpr void emplace_back_assume_capacity(Args &&...args) {
			std::construct_at(end_, std::forward<Args>(args)...);
			++end_;
		}

		template <typename... Args>
		constexpr void emplace_back_slow_path(Args &&...args) {
			size_type old_size = size();
			size_type old_capacity = capacity();
			size_type new_capacity = std::max<size_type>(2 * old_capacity, 8);
			SplitBuffer new_buf(new_capacity, old_size);
			new_buf.construct_at_end(std::forward<Args>(args)...);
			auto new_begin = new_buf.begin() - old_size;
			qx::uninitialized_move_if_no_except(begin_, end_, new_begin);
			new_buf.set_data(new_begin);
			new_buf.swap_layout(*this);
		}
	};
} // namespace qx

#endif