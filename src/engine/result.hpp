#pragma once

#include <string>
#include <utility>

namespace bd {

template <typename T>
struct Result {
  T value{};
  std::string error;

  bool ok() const { return error.empty(); }
  explicit operator bool() const { return ok(); }

  static Result Success(T v) {
    Result out;
    out.value = std::move(v);
    return out;
  }

  static Result Fail(std::string message) {
    Result out;
    out.error = std::move(message);
    return out;
  }
};

} // namespace bd
