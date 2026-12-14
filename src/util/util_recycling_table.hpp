#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <iterator>
#include <memory>
#include <new>
#include <type_traits>
#include <utility>

namespace mullion {

// For repeated insert/erase cycles. Handles stay with their original table and allocator.
// Limit bounds idle nodes only. The active table grows normally.
template <class Table, std::size_t Limit = 256> class RecyclingTable {
  using Key = typename Table::key_type;
  using Node = typename Table::node_type;

  Table table_;
  // Small registries normally have only one live entry. Avoid a separate allocation there.
  static constexpr bool Inline = Limit <= 4;
  std::conditional_t<Inline, std::array<Node, Limit>, std::unique_ptr<Node[]>> slots_;
  std::size_t count_ = 0, capacity_ = Inline ? Limit : 0;

  // Grow only when recycling. A failed allocation just leaves more nodes to be freed normally.
  void prepare(std::size_t incoming) noexcept {
    if constexpr (!Inline) {
      if (capacity_ >= Limit || count_ + incoming <= capacity_)
        return;
      auto size = std::min(Limit, std::max({std::size_t{8}, capacity_ * 2, count_ + incoming}));
      std::unique_ptr<Node[]> slots(new (std::nothrow) Node[size]);
      if (!slots)
        return;
      for (std::size_t i = 0; i < count_; ++i)
        slots[i] = std::move(slots_[i]);
      slots_ = std::move(slots);
      capacity_ = size;
    }
  }

  // An idle node must not own a resource, callback, or dynamically allocated key.
  template <class T>
  static void release(T &value) noexcept {
    if constexpr (!std::is_trivially_destructible_v<T>) {
      static_assert(std::is_nothrow_default_constructible_v<T> && std::is_nothrow_swappable_v<T>);
      using std::swap;
      T empty{};
      swap(value, empty);
    }
  }

  void recycle(Node node) noexcept {
    if constexpr (requires { node.mapped(); }) {
      release(node.mapped());
      release(node.key());
    } else {
      release(node.value());
    }
    if (count_ < capacity_)
      slots_[count_++] = std::move(node);
  }

public:
  RecyclingTable() = default;
  RecyclingTable(const RecyclingTable &) = delete;
  RecyclingTable &operator=(const RecyclingTable &) = delete;

  auto begin() { return table_.begin(); }
  auto end() { return table_.end(); }
  auto find(const Key &key) { return table_.find(key); }
  auto begin() const { return table_.begin(); }
  auto end() const { return table_.end(); }
  auto find(const Key &key) const { return table_.find(key); }
  auto &at(const Key &key) { return table_.at(key); }
  bool contains(const Key &key) const { return table_.contains(key); }
  auto size() const { return table_.size(); }
  bool empty() const { return table_.empty(); }

  // A duplicate in a unique-key table returns the unused handle to us.
  template <class... Args>
  auto emplace(const Key &key, Args &&...args) {
    if (!count_) {
      if constexpr (requires { table_.try_emplace(key, std::forward<Args>(args)...); })
        return table_.try_emplace(key, std::forward<Args>(args)...);
      else if constexpr (requires { table_.insert(key); } && sizeof...(Args) == 0)
        return table_.insert(key);
      else
        return table_.emplace(key, std::forward<Args>(args)...);
    }

    // A unique map must not consume a caller's moved value when the key already exists.
    if constexpr (sizeof...(Args) && requires { typename Table::insert_return_type; }) {
      if (auto existing = table_.find(key); existing != table_.end())
        return std::pair{existing, false};
    }
    auto node = std::move(slots_[--count_]);
    if constexpr (requires { node.mapped(); }) {
      node.key() = key;
      node.mapped() = typename Table::mapped_type{std::forward<Args>(args)...};
    } else {
      node.value() = key;
    }
    auto result = table_.insert(std::move(node));
    if constexpr (requires { result.inserted; }) {
      if (!result.inserted)
        recycle(std::move(result.node));
      return std::pair{result.position, result.inserted};
    } else {
      return result;
    }
  }

  auto insert(const Key &key) {
    return count_ ? emplace(key) : table_.insert(key);
  }

  auto &operator[](const Key &key) {
    return count_ ? emplace(key).first->second : table_[key];
  }

  auto erase(typename Table::iterator it) {
    prepare(1);
    if (count_ == capacity_)
      return table_.erase(it);
    auto next = std::next(it);
    recycle(table_.extract(it));
    return next;
  }

  void erase(const Key &key) {
    if (auto it = table_.find(key); it != table_.end())
      erase(it);
  }

  template <class Predicate>
  void erase_if(Predicate matches) {
    for (auto it = begin(); it != end();)
      if (matches(*it))
        it = erase(it);
      else
        ++it;
  }

  void clear() {
    prepare(table_.size());
    while (!table_.empty() && count_ < capacity_)
      recycle(table_.extract(table_.begin()));
    if (!table_.empty())
      table_.clear();
  }

  void swap(RecyclingTable &other) {
    table_.swap(other.table_);
    slots_.swap(other.slots_);
    std::swap(count_, other.count_);
    std::swap(capacity_, other.capacity_);
  }

  auto equal_range(const Key &key) { return table_.equal_range(key); }
  auto lower_bound(const Key &key) { return table_.lower_bound(key); }
  auto upper_bound(const Key &key) const { return table_.upper_bound(key); }
};

} // namespace mullion
