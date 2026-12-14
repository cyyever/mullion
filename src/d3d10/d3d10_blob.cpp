#include "d3d10_blob.hpp"
#include "com/com_object.hpp"
#include "com/com_pointer.hpp"
#include <algorithm>
#include <cassert>

namespace mullion {

class MallocBlob : public ComObject<ID3D10Blob> {
public:
  MallocBlob(void *data, SIZE_T Size) noexcept : data_(data), size_(Size) {
    assert(data_ != nullptr);
  }
  ~MallocBlob() override {
    free(data_);
    data_ = nullptr;
    size_ = 0;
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
    return data_;
  }

  SIZE_T STDMETHODCALLTYPE
  GetBufferSize() final {
    return size_;
  };

private:
  void *data_;
  SIZE_T size_;
};

HRESULT
CreateBlobFromMalloc(SIZE_T Size, ID3D10Blob **ppBlob) {
  void *data = malloc(std::max<SIZE_T>(Size, 1));
  if (!data)
    return E_OUTOFMEMORY;
  auto blob = Com(new MallocBlob(data, Size));
  return blob->QueryInterface(IID_PPV_ARGS(ppBlob));
}

} // namespace mullion