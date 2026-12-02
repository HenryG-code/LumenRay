#pragma once

#include <string_view>

namespace lumenray {

// The project version, set once in CMakeLists.txt and passed in at compile time.
[[nodiscard]] std::string_view version() noexcept;

} // namespace lumenray
