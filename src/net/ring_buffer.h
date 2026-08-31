/**
 * @file      ring_buffer.h
 * @brief     Lock-free Single-Producer Single-Consumer (SPSC) ring buffer
 * @author    Tobias Backer Dirks <omgitsaheadcrab[at]gmail.com>
 * @date      2026-08-31
 * @copyright Copyright © 2026 Tobias Backer Dirks
 */

#ifndef ENTT_DINO_SRC_NET_RING_BUFFER_H_
#define ENTT_DINO_SRC_NET_RING_BUFFER_H_

#include <array>
#include <atomic>
#include <cstddef>
#include <optional>
#include <utility>

namespace omg::net {

template <typename T, size_t Capacity = 128>
class LockFreeRingBuffer {
  static_assert((Capacity & (Capacity - 1)) == 0, "Capacity must be a power of 2");

 public:
  LockFreeRingBuffer() : head_{0}, tail_{0} {}

  bool Push(const T& item) {
    const size_t current_tail = tail_.load(std::memory_order_relaxed);
    const size_t current_head = head_.load(std::memory_order_acquire);

    if ((current_tail - current_head) >= Capacity) {
      // Buffer full
      return false;
    }

    buffer_[current_tail & kMask] = item;
    tail_.store(current_tail + 1, std::memory_order_release);
    return true;
  }

  bool Push(T&& item) {
    const size_t current_tail = tail_.load(std::memory_order_relaxed);
    const size_t current_head = head_.load(std::memory_order_acquire);

    if ((current_tail - current_head) >= Capacity) {
      // Buffer full
      return false;
    }

    buffer_[current_tail & kMask] = std::move(item);
    tail_.store(current_tail + 1, std::memory_order_release);
    return true;
  }

  bool Pop(T& out_item) {
    const size_t current_head = head_.load(std::memory_order_relaxed);
    const size_t current_tail = tail_.load(std::memory_order_acquire);

    if (current_head == current_tail) {
      // Buffer empty
      return false;
    }

    out_item = std::move(buffer_[current_head & kMask]);
    head_.store(current_head + 1, std::memory_order_release);
    return true;
  }

  std::optional<T> Pop() {
    T item;
    if (Pop(item)) {
      return item;
    }
    return std::nullopt;
  }

  bool Empty() const {
    return head_.load(std::memory_order_acquire) == tail_.load(std::memory_order_acquire);
  }

  size_t Size() const {
    const size_t head = head_.load(std::memory_order_acquire);
    const size_t tail = tail_.load(std::memory_order_acquire);
    return (tail >= head) ? (tail - head) : 0;
  }

  static constexpr size_t capacity() { return Capacity; }

 private:
  static constexpr size_t kMask = Capacity - 1;
  std::array<T, Capacity> buffer_{};
  alignas(64) std::atomic<size_t> head_{0};
  alignas(64) std::atomic<size_t> tail_{0};
};

}  // namespace omg::net

#endif  // ENTT_DINO_SRC_NET_RING_BUFFER_H_
