#include "../../src/util/util_recycling_table.hpp"

#include <cstdio>
#include <functional>
#include <map>
#include <memory>
#include <print>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>

#define CHECK(x) do { if (!(x)) return std::printf("failed at %d: %s\n", __LINE__, #x), 1; } while (false)

namespace {
size_t allocations, live;

template <class T> struct CountingAllocator {
  using value_type = T;
  CountingAllocator() = default;
  template <class U> CountingAllocator(const CountingAllocator<U> &) {}
  T *allocate(size_t count) {
    ++allocations;
    ++live;
    return std::allocator<T>{}.allocate(count);
  }
  void deallocate(T *p, size_t count) {
    --live;
    std::allocator<T>{}.deallocate(p, count);
  }
  bool operator==(const CountingAllocator &) const = default;
};

using Set = std::unordered_set<int, std::hash<int>, std::equal_to<>, CountingAllocator<int>>;
using Map = std::unordered_map<int, int, std::hash<int>, std::equal_to<>, CountingAllocator<std::pair<const int, int>>>;

template <class S, class M>
size_t passes() {
  S used;
  M indices;
  size_t start = 0;
  for (int pass = 0; pass <= 1000; ++pass) {
    if (pass == 1)
      start = allocations;
    for (int i = 0; i < 64; ++i) {
      int key = pass * 64 + i;
      used.insert(key);
      indices[key] = i;
      used.insert(key);
      indices[key] += 1;
    }
    used.clear();
    indices.clear();
  }
  return allocations - start;
}
} // namespace

int main() {
  using mullion::RecyclingTable;
  auto before = passes<Set, Map>();
  auto after = passes<RecyclingTable<Set>, RecyclingTable<Map>>();
  std::println("1000 passes, 64 keys, set + map allocator calls {} -> {}", before, after);
  CHECK(before >= 128000 && after == 0 && live == 0);

  {
    RecyclingTable<Map, 2> table;
    table[1] = 9;
    table[2] = 8;
    table[3] = 7;
    table.clear();
    CHECK(table.empty() && !table.contains(1));
    auto start = allocations;
    CHECK(table[4] == 0);
    table[4] = 42;
    CHECK(table[4] == 42 && table[5] == 0);
    CHECK(allocations == start);
    CHECK(table[6] == 0 && allocations == start + 1);
    table.clear();
    table.clear();
  }
  CHECK(live == 0);
  {
    RecyclingTable<std::set<int>, 1> values;
    for (int key : {2, 1, 3})
      CHECK(values.insert(key).second);
    auto it = values.erase(values.begin());
    CHECK(*it == 2 && !values.insert(2).second);
    CHECK(*values.erase(it) == 3);
    CHECK(values.insert(4).second);
    CHECK(*values.begin() == 3);
  }
  {
    RecyclingTable<std::multimap<int, int>> ranges;
    ranges.emplace(3, 10);
    ranges.emplace(3, 20);
    ranges.emplace(7, 30);
    CHECK(ranges.erase(ranges.lower_bound(3))->second == 20);
    ranges.emplace(3, 40);
    CHECK(ranges.lower_bound(3)->second == 20);
    CHECK(std::prev(ranges.upper_bound(3))->second == 40);
  }
  {
    RecyclingTable<std::unordered_multimap<int, int>> tasks;
    for (int round = 0; round < 4; ++round) {
      tasks.emplace(1, round);
      tasks.emplace(1, round + 1);
      tasks.emplace(2, 42);
      int sum = 0;
      for (auto [it, end] = tasks.equal_range(1); it != end;) {
        sum += it->second;
        it = tasks.erase(it);
      }
      CHECK(sum == 2 * round + 1 && !tasks.contains(1) && tasks.find(2)->second == 42);
      tasks.clear();
    }
  }
  {
    RecyclingTable<std::map<std::string, std::unique_ptr<int>>> owners;
    const std::string name(128, 'x');
    owners.emplace(name, std::make_unique<int>(11));
    owners.emplace("other", std::make_unique<int>(12));
    owners.clear();
    owners.emplace(name, std::make_unique<int>(99));
    auto duplicate = std::make_unique<int>(42);
    auto *retained = duplicate.get();
    CHECK(!owners.emplace(name, std::move(duplicate)).second);
    CHECK(duplicate.get() == retained && *retained == 42 && *owners.at(name) == 99);
    CHECK(!owners["other"]);
  }
  {
    using Callbacks = RecyclingTable<std::map<int, std::function<void()>>, 2>;
    Callbacks callbacks;
    auto owner = std::make_shared<int>(0);
    std::weak_ptr<int> observe = owner;
    callbacks.emplace(1, [owner] { ++*owner; });
    owner.reset();
    callbacks.erase(777);
    CHECK(!observe.expired());
    callbacks.erase(1);
    CHECK(observe.expired());
    callbacks.emplace(2, [] {});
    callbacks.erase_if([](const auto &entry) { return entry.first == 2; });
    CHECK(callbacks.empty());
  }
  {
    RecyclingTable<std::unordered_set<std::shared_ptr<int>>, 4> fences, pending;
    auto one = std::make_shared<int>(1);
    auto two = std::make_shared<int>(2);
    fences.insert(one);
    fences.insert(two);
    fences.erase(one);
    CHECK(one.use_count() == 1);
    pending.swap(fences);
    CHECK(fences.empty() && pending.contains(two));
    CHECK(pending.insert(one).second);
    pending.clear();
    CHECK(one.use_count() == 1 && two.use_count() == 1);
  }
  {
    RecyclingTable<Map, 17> table;
    for (int i = 0; i < 32; ++i)
      table[i] = i;
    for (int i = 0; i < 32; ++i)
      table.erase(i);
    CHECK(table.empty());
    auto start = allocations;
    for (int i = 0; i < 32; ++i)
      CHECK(table[i] == 0);
    CHECK(allocations == start + 15);
  }
  CHECK(live == 0);
}
