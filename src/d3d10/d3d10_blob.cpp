#include "d3d10_blob.hpp"
#include "com/com_object.hpp"
#include "com/com_pointer.hpp"
#include <algorithm>
#include <cassert>
#include <cstddef>
#include <span>

namespace mullion {

class MallocBlob : public ComObject<ID3D10Blob> {
public:
  explicit MallocBlob(std::span<std::byte> storage) noexcept : storage_(storage) {
    assert(storage_.data() != nullptr);
  }
  ~MallocBlob() override {
    free(storage_.data());
    storage_ = {};
  }

  HRESULT STDMETHODCALLTYPE
  QueryInterface(REFIID riid, void **ppvObject) final {
    if (ppvObject == nullptr)
      return E_POINTER;

    InitReturnPtr(ppvObject);

    if (riid == __uuidof(IUnknown) || riid == __uuidof(ID3D10Blob)) {
      *ppvObject = ref(this);
      return S_OK;
    }

    return E_NOINTERFACE;
  };

  void *STDMETHODCALLTYPE
  GetBufferPointer() final {
    return storage_.data();
  }

  SIZE_T STDMETHODCALLTYPE
  GetBufferSize() final {
    return storage_.size();
  };

private:
  std::span<std::byte> storage_;
};

HRESULT
CreateBlobFromMalloc(SIZE_T Size, ID3D10Blob **ppBlob) {
  auto *data = static_cast<std::byte *>(malloc(std::max<SIZE_T>(Size, 1)));
  if (!data)
    return E_OUTOFMEMORY;
  auto blob = Com(new MallocBlob({data, Size}));
  return blob->QueryInterface(IID_PPV_ARGS(ppBlob));
}

} // namespace mullion