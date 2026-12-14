#include "../../src/mullion/mullion_command_list.hpp"

#include <cstddef>
#include <cstdio>
#include <memory_resource>

#define CHECK(x) do { if (!(x)) return std::printf("failed at %d: %s\n", __LINE__, #x), 1; } while (false)

namespace {
using Commands = mullion::CommandList<int>;
struct Pass {
  Commands prelude;
  int size = 0;
};

// Move-only like an upload. Each recording must release it exactly once, including a discarded list.
struct Upload {
  int *released;
  explicit Upload(int &count) : released(&count) {}
  Upload(Upload &&other) noexcept : released(std::exchange(other.released, nullptr)) {}
  ~Upload() {
    if (released)
      ++*released;
  }
  void operator()(int &value) const { value = value * 10 + 1; }
};
} // namespace

int main() {
  // Reject any growth beyond this one block. Record the start first and fill its data later.
  alignas(16) std::byte memory[1024];
  struct Arena : std::pmr::monotonic_buffer_resource {
    using monotonic_buffer_resource::monotonic_buffer_resource;
    void *allocate_cpu_heap(size_t bytes, size_t alignment) { return allocate(bytes, alignment); }
  };
  Arena arena(memory, sizeof(memory), std::pmr::null_memory_resource());
  int released = 0;
  auto emit = [&](Commands &list, auto fn) {
    list.record(arena, std::move(fn));
  };
  for (int i = 0; i < 1000; ++i) {
    Commands list;
    auto data = static_cast<Pass *>(arena.allocate(sizeof(Pass), alignof(Pass)));
    mullion::moveonly_list<Pass> pass(data, 1);
    CHECK(data->size == 0 && data->prelude.empty());
    emit(list, [pass = std::move(pass)](int &value) {
      auto &record = *pass.data();
      if (!record.prelude.empty())
        record.prelude.execute(value);
      value = value * 10 + record.size;
    });
    data->size = 3;
    emit(data->prelude, Upload(released));
    emit(data->prelude, [](int &value) { value = value * 10 + 2; });
    CHECK(!data->prelude.empty());
    if (i % 2) {
      for (int replay = 0; replay < 2; ++replay) {
        int value = 0;
        list.execute(value);
        CHECK(value == 123);
      }
    }
    CHECK(released == i);
    list.reset();
    CHECK(list.empty() && released == i + 1);
    arena.release();
  }
}
