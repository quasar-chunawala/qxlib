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
		auto guard = ExceptionGuard([&]() {
			for (auto it{out}; it > old_out; --it) {
				out--;
				std::destroy_at(out);
			}
		});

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

	// uninitialized_relocate relocates the objects in [first,last). Relocation means that
	// the objects in [first,last) are placed into out, as if by move-construct and destroy
	// Precondition: out doesn't contain any objects and [first,last) contains objects.
	// Postcondition: out contains the objects from [first,last) and [first,last) doesn't contain
	// objects.
	template <std::input_iterator InputIter, std::forward_iterator OutputIter>
	void uninitialized_relocate(InputIter first, InputIter last, OutputIter out) {
		auto old_out = out;
		auto guard = ExceptionGuard([&]() { std::destroy(old_out, out); });
		for (auto it{first}; it != last; ++it) {
			std::construct_at(std::addressof(*out), std::move_if_noexcept(*it));
			++out;
		}
		guard.complete();
	}

	template <std::forward_iterator ForwardIterator>
	void uninitialized_default_construct(ForwardIterator first, ForwardIterator last) {
		auto it{first};
		auto guard = ExceptionGuard([&]() { std::destroy(first, it); });
		for (; it != last; ++it) {
			std::construct_at(std::addressof(*it), std::iter_value_t<ForwardIterator>());
		}
		guard.complete();
	}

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
	template <typename T>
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
			return front_cap_;
		}

		[[nodiscard]] constexpr const_pointer front_cap() const {
			return front_cap_;
		}

		[[nodiscard]] constexpr pointer back_cap() {
			return back_cap_;
		}

		[[nodiscard]] constexpr const_pointer back_cap() const {
			return back_cap_;
		}

		[[nodiscard]] constexpr size_type front_spare() const {
			return std::distance(front_cap_, begin_);
		}

		[[nodiscard]] constexpr size_type back_spare() const {
			return std::distance(end_, back_cap_);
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
			if (front_cap_ == nullptr) {
				return 0;
			}
			return std::distance(front_cap_, back_cap_);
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
			front_cap_ = nullptr;
			begin_ = nullptr;
			end_ = nullptr;
			back_cap_ = nullptr;
		}

		constexpr friend void swap(SplitBuffer &lhs, SplitBuffer &rhs) noexcept {
			lhs.swap(rhs);
		}

		constexpr void swap(SplitBuffer &other) noexcept {
			using std::swap;
			std::swap(front_cap_, other.front_cap_);
			std::swap(begin_, other.begin_);
			std::swap(end_, other.end_);
			std::swap(back_cap_, other.back_cap_);
		}

		// Default constructor
		constexpr SplitBuffer()
		    : front_cap_{nullptr},
		      begin_{nullptr},
		      end_{nullptr},
		      back_cap_{nullptr} {
		}

		constexpr SplitBuffer(size_type capacity, size_type start)
		    : SplitBuffer() {
			if (capacity > 0) {
				pointer raw_mem = static_cast<pointer>(::operator new(sizeof(T) * capacity));
				front_cap_ = raw_mem;
				begin_ = front_cap_ + start;
				end_ = begin_;
				back_cap_ = front_cap_ + capacity;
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
			end_--;
			std::destroy_at(end_);
		}

		constexpr void destruct_at_begin() {
			std::destroy_at(begin_);
			++begin_;
		}

		constexpr void copy_to_end(const SplitBuffer &other) {
			auto const new_end = qx::uninitialized_copy(other.begin(), other.end(), end());
			end_ = new_end;
		}

		constexpr void move_to_end(SplitBuffer &&other) {
			auto const new_end = uninitialized_move_if_no_except(other.begin(), other.end(), end());
			end_ = new_end;
		}

		constexpr void move_to_begin(SplitBuffer &&other) {
			auto const new_begin = begin_ - other.size();
			uninitialized_move_if_no_except(other.begin(), other.end(), new_begin);
			begin_ = new_begin;
		}

		constexpr void clear() {
			for (auto it{end()}; it != begin(); --it) {
				destruct_at_end();
			}
		}

		constexpr void deallocate_storage() {
			operator delete(front_cap_);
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
		pointer front_cap_;
		pointer begin_;
		pointer end_;
		pointer back_cap_;
	};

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

	public:
		constexpr vector() = default;
		explicit constexpr vector(size_type n)
		requires std::is_default_constructible_v<value_type>
		    : vector(n, value_type()) {
		}

		pointer begin() {
			return split_buffer_.begin();
		}

		const_pointer begin() const {
			return split_buffer_.begin();
		}

		pointer end() {
			return split_buffer_.end();
		}

		const_pointer end() const {
			return split_buffer_.end();
		}

		constexpr vector(size_type n, const_reference value)
		    : split_buffer_(n, 0) {
			for (auto i{0uz}; i < n; ++i) {
				split_buffer_.construct_at_end(value);
			}
		}

		template <std::forward_iterator ForwardIterator>
		constexpr vector(ForwardIterator first, ForwardIterator last)
		    : vector{} {
			initialize_with_size(first, std::distance(first, last));
		}

		template <std::input_iterator InputIterator>
		constexpr vector(InputIterator first, InputIterator last)
		    : vector{} {
			initialize_with_sentinel(first, last);
		}

		constexpr vector(const vector &other) {
			SplitBuffer<T> new_buf(other.capacity(), other.split_buffer_.front_spare());
			new_buf.copy_to_end(other.split_buffer_);
			split_buffer_.swap(new_buf);
		}

		friend void swap(vector &lhs, vector &rhs) noexcept {
			lhs.swap(rhs);
		}

		void swap(vector &other) noexcept {
			split_buffer_.swap(other.split_buffer_);
		}

		constexpr vector &operator=(const vector &other) {
			vector(other).swap(*this);
			return *this;
		}

		constexpr vector(vector &&other) noexcept {
			split_buffer_.swap(other.split_buffer_);
		}

		constexpr vector &operator=(vector &&other) noexcept {
			vector(std::move(other)).swap(*this);
			return *this;
		}

		~vector() = default;

		constexpr void clear() {
			split_buffer_.clear();
		}

		[[nodiscard]] constexpr size_type size() const {
			return split_buffer_.size();
		}

		[[nodiscard]] constexpr size_type capacity() const {
			return split_buffer_.capacity();
		}

		[[nodiscard]] constexpr bool empty() const {
			return split_buffer_.empty();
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
				    "The request element is not within the range of the container, out-of-bounds access.");
			}

			return *(begin() + index);
		}

		constexpr const_reference at(size_type index) const {
			if (index >= size()) {
				throw std::out_of_range(
				    "The request element is not within the range of the container, out-of-bounds access.");
			}

			return *(begin() + index);
		}

		constexpr void pop_back() {
			split_buffer_.destruct_at_end();
		}

		constexpr void reserve(size_type new_capacity) {
			if (new_capacity > capacity()) {
				SplitBuffer<T> new_buf(new_capacity, 0);
				size_type num_elements = size();
				auto old_begin = split_buffer_.begin();
				uninitialized_relocate(split_buffer_.begin(), split_buffer_.end(), new_buf.end());
				new_buf.set_sentinel(num_elements);
				split_buffer_.swap(new_buf);
			}
		}

		constexpr void resize(size_type new_size) {
			static_assert(std::is_default_constructible_v<value_type>);
			if (new_size == size()) {
				return;
			}

			auto old_size = size();

			if (new_size < size()) {
				const size_type num_elements_to_destroy = old_size - new_size;
				for (auto i{0uz}; i < num_elements_to_destroy; ++i) {
					split_buffer_.destruct_at_end();
				}
			} else {

				if (new_size > size() + split_buffer_.back_spare()) {
					SplitBuffer<T> new_buf(std::max(2 * capacity(), new_size), 0);
					qx::uninitialized_relocate(split_buffer_.begin(), split_buffer_.end(), new_buf.end());
					new_buf.set_sentinel(old_size);
					qx::uninitialized_default_construct(new_buf.begin() + old_size, new_buf.begin() + new_size);
					new_buf.set_sentinel(new_size);
					split_buffer_.swap(new_buf);
				} else {
					qx::uninitialized_default_construct(begin() + old_size, begin() + new_size);
					split_buffer_.set_sentinel(new_size);
				}
			}
		}

	private:
		SplitBuffer<T> split_buffer_;

		template <typename InputIterator>
		constexpr void initialize_with_size(InputIterator first, size_type n) {
			SplitBuffer<T> new_buf(n, 0);
			auto iter{first};
			for (size_t i{0uz}; i < n; ++iter, ++i) {
				new_buf.construct_at_end(*iter);
			}
			split_buffer_.swap(new_buf);
		}

		template <typename InputIterator, typename Sentinel>
		constexpr void initialize_with_sentinel(InputIterator first, Sentinel last) {
			for (; first != last; ++first) {
				emplace_back(*first);
			}
		}

		// Precondition: The vector must not have a memory allocation.
		constexpr void reset() {
			split_buffer_.reset();
		}

		template <typename... Args>
		constexpr void grow_and_relocate(Args &&...args) {
			size_type old_capacity = capacity();
			size_type new_capacity = std::max<size_type>(2 * old_capacity, 8);
			SplitBuffer<T> new_buf(new_capacity, size());
			new_buf.construct_at_end(std::forward<Args>(args)...);
			auto new_begin = new_buf.begin() - std::distance(begin(), end());
			uninitialized_relocate(begin(), end(), new_begin);
			new_buf.set_data(new_begin);
			split_buffer_.swap(new_buf);
		}

		template <typename... Args>
		constexpr void emplace_back_assume_capacity(Args &&...args) {
			if (split_buffer_.back_spare() == 0) {
				if constexpr (std::is_nothrow_move_constructible_v<value_type>) {
					value_type val_copy = value_type(std::forward<Args>(args)...);
					size_type d = split_buffer_.front_spare();
					d = (d + 1) / 2;
					for (auto it{begin()}; it != end(); ++it) {
						std::construct_at(std::addressof(*it) - d, std::move(*it));
						std::destroy_at(std::addressof(*it));
					}
					split_buffer_.set_valid_range(begin() - d, begin() - d + size());
					split_buffer_.construct_at_end(std::move(val_copy));
				} else {
					grow_and_relocate(std::forward<Args>(args)...);
				}
			} else {
				split_buffer_.construct_at_end(std::forward<Args>(args)...);
			}
		}

		template <typename... Args>
		constexpr void emplace_back_slow_path(Args &&...args) {
			grow_and_relocate(std::forward<Args>(args)...);
		}
	};
} // namespace qx

#endif