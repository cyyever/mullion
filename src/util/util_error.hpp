#pragma once

#include <stdexcept>

namespace mullion {

struct MTLD3DError : std::runtime_error {
  using std::runtime_error::runtime_error;
};

} // namespace mullion
