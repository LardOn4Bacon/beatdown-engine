#pragma once

#include "engine/input.hpp"
#include "engine/result.hpp"

#include <cstdint>
#include <string_view>
#include <vector>

namespace bd {

// An order that names units or a cell. It does not move the camera or the cursor.
struct ScriptOrder {
  enum class Kind { Select, Attack, Move, Kill };
  Kind kind = Kind::Select;
  std::vector<int> ids;
  int x = 0;
  int y = 0;
};

// Timed controller events. A cursor line is the left stick's place on the
// logical screen. Nothing in the file is a keyboard key.
// Order lines (select, attack, move) are applied to slot ids and cells directly.
class Script {
 public:
  static Result<Script> Parse(std::string_view text);

  void AdvanceTo(int64_t time_ms);
  // Orders whose time was reached by the latest AdvanceTo, in file order.
  std::vector<ScriptOrder> TakeOrders();
  // True when the file contains a kill line. That verb is test-only.
  bool has_kill() const { return has_kill_; }
  const ScriptPad& pad() const { return pad_; }
  int64_t end_ms() const { return end_ms_; }
  int event_count() const { return static_cast<int>(events_.size()); }

 private:
  struct Event {
    int64_t time_ms = 0;
    enum class Kind { Button, Axis, Cursor, Select, Attack, Move, Kill } kind = Kind::Button;
    int code = 0;
    bool down = false;
    float axis = 0.f;
    int x = 0;
    int y = 0;
    std::vector<int> ids;
  };

  std::vector<Event> events_;
  int next_ = 0;
  int64_t end_ms_ = 0;
  ScriptPad pad_{};
  std::vector<ScriptOrder> ready_;
  bool has_kill_ = false;
};

} // namespace bd
