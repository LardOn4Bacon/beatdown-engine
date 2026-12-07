#pragma once

#include "engine/input.hpp"
#include "engine/result.hpp"

#include <cstdint>
#include <string_view>
#include <vector>

namespace bd {

// Timed controller events. A cursor line is the left stick's place on the
// logical screen. Nothing in the file is a keyboard key.
class Script {
 public:
  static Result<Script> Parse(std::string_view text);

  void AdvanceTo(int64_t time_ms);
  const ScriptPad& pad() const { return pad_; }
  int64_t end_ms() const { return end_ms_; }
  int event_count() const { return static_cast<int>(events_.size()); }

 private:
  struct Event {
    int64_t time_ms = 0;
    enum class Kind { Button, Axis, Cursor } kind = Kind::Button;
    int code = 0;
    bool down = false;
    float axis = 0.f;
    int x = 0;
    int y = 0;
  };

  std::vector<Event> events_;
  int next_ = 0;
  int64_t end_ms_ = 0;
  ScriptPad pad_{};
};

} // namespace bd
