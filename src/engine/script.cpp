#include "engine/script.hpp"

#include <SDL.h>

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstdlib>
#include <optional>
#include <string>
#include <utility>

namespace bd {
namespace {

std::string_view Trim(std::string_view text) {
  while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front()))) {
    text.remove_prefix(1);
  }
  while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back()))) {
    text.remove_suffix(1);
  }
  return text;
}

std::optional<int> ParseInt(std::string_view text) {
  if (text.empty()) {
    return std::nullopt;
  }
  int value = 0;
  const char* begin = text.data();
  const char* end = text.data() + text.size();
  const auto parsed = std::from_chars(begin, end, value);
  if (parsed.ec != std::errc() || parsed.ptr != end) {
    return std::nullopt;
  }
  return value;
}

std::optional<float> ParseFloat(std::string_view text) {
  if (text.empty()) {
    return std::nullopt;
  }
  std::string copy(text);
  char* end = nullptr;
  const float value = std::strtof(copy.c_str(), &end);
  if (end == copy.c_str() || *end != '\0') {
    return std::nullopt;
  }
  return value;
}

std::optional<int> ButtonCode(std::string_view name) {
  if (name == "a") return SDL_CONTROLLER_BUTTON_A;
  if (name == "b") return SDL_CONTROLLER_BUTTON_B;
  if (name == "x") return SDL_CONTROLLER_BUTTON_X;
  if (name == "y") return SDL_CONTROLLER_BUTTON_Y;
  if (name == "back" || name == "select") return SDL_CONTROLLER_BUTTON_BACK;
  if (name == "guide") return SDL_CONTROLLER_BUTTON_GUIDE;
  if (name == "start") return SDL_CONTROLLER_BUTTON_START;
  if (name == "leftstick") return SDL_CONTROLLER_BUTTON_LEFTSTICK;
  if (name == "rightstick") return SDL_CONTROLLER_BUTTON_RIGHTSTICK;
  if (name == "leftshoulder") return SDL_CONTROLLER_BUTTON_LEFTSHOULDER;
  if (name == "rightshoulder") return SDL_CONTROLLER_BUTTON_RIGHTSHOULDER;
  if (name == "dpup") return SDL_CONTROLLER_BUTTON_DPAD_UP;
  if (name == "dpdown") return SDL_CONTROLLER_BUTTON_DPAD_DOWN;
  if (name == "dpleft") return SDL_CONTROLLER_BUTTON_DPAD_LEFT;
  if (name == "dpright") return SDL_CONTROLLER_BUTTON_DPAD_RIGHT;
  if (name == "paddle1") return SDL_CONTROLLER_BUTTON_PADDLE1;
  if (name == "paddle2") return SDL_CONTROLLER_BUTTON_PADDLE2;
  if (name == "paddle3") return SDL_CONTROLLER_BUTTON_PADDLE3;
  if (name == "paddle4") return SDL_CONTROLLER_BUTTON_PADDLE4;
  if (name == "misc1") return SDL_CONTROLLER_BUTTON_MISC1;
  if (name == "touchpad") return SDL_CONTROLLER_BUTTON_TOUCHPAD;
  return std::nullopt;
}

std::optional<int> AxisCode(std::string_view name) {
  if (name == "leftx") return SDL_CONTROLLER_AXIS_LEFTX;
  if (name == "lefty") return SDL_CONTROLLER_AXIS_LEFTY;
  if (name == "rightx") return SDL_CONTROLLER_AXIS_RIGHTX;
  if (name == "righty") return SDL_CONTROLLER_AXIS_RIGHTY;
  if (name == "triggerleft") return SDL_CONTROLLER_AXIS_TRIGGERLEFT;
  if (name == "triggerright") return SDL_CONTROLLER_AXIS_TRIGGERRIGHT;
  return std::nullopt;
}

std::optional<std::vector<int>> ParseIds(const std::vector<std::string_view>& words, size_t first) {
  std::vector<int> ids;
  for (size_t w = first; w < words.size(); ++w) {
    std::string_view piece = words[w];
    while (!piece.empty()) {
      while (!piece.empty() && (piece.front() == ',' || std::isspace(static_cast<unsigned char>(piece.front())))) {
        piece.remove_prefix(1);
      }
      if (piece.empty()) {
        break;
      }
      size_t end = 0;
      while (end < piece.size() && std::isdigit(static_cast<unsigned char>(piece[end]))) {
        ++end;
      }
      if (end == 0) {
        return std::nullopt;
      }
      const std::optional<int> value = ParseInt(piece.substr(0, end));
      if (!value || *value < 0) {
        return std::nullopt;
      }
      ids.push_back(*value);
      piece.remove_prefix(end);
      if (!piece.empty() && piece.front() != ',') {
        return std::nullopt;
      }
    }
  }
  if (ids.empty()) {
    return std::nullopt;
  }
  return ids;
}

std::optional<std::pair<int, int>> ParseCell(std::string_view text) {
  const size_t comma = text.find(',');
  if (comma == std::string_view::npos) {
    return std::nullopt;
  }
  const std::optional<int> x = ParseInt(Trim(text.substr(0, comma)));
  const std::optional<int> y = ParseInt(Trim(text.substr(comma + 1)));
  if (!x || !y) {
    return std::nullopt;
  }
  return std::pair<int, int>{*x, *y};
}

std::vector<std::string_view> Words(std::string_view line) {
  std::vector<std::string_view> words;
  size_t i = 0;
  while (i < line.size()) {
    while (i < line.size() && std::isspace(static_cast<unsigned char>(line[i]))) {
      ++i;
    }
    if (i >= line.size()) {
      break;
    }
    const size_t start = i;
    while (i < line.size() && !std::isspace(static_cast<unsigned char>(line[i]))) {
      ++i;
    }
    words.push_back(line.substr(start, i - start));
  }
  return words;
}

} // namespace

Result<Script> Script::Parse(std::string_view text) {
  Script script;
  script.pad_.on = true;
  int line_no = 0;
  size_t at = 0;
  while (at <= text.size()) {
    size_t end = text.find('\n', at);
    if (end == std::string_view::npos) {
      end = text.size();
    }
    std::string_view line = Trim(text.substr(at, end - at));
    if (!line.empty() && line.back() == '\r') {
      line.remove_suffix(1);
      line = Trim(line);
    }
    ++line_no;
    at = end + 1;
    if (line.empty() || line.front() == '#') {
      if (end == text.size()) {
        break;
      }
      continue;
    }
    const std::vector<std::string_view> words = Words(line);
    if (words.size() < 2) {
      return Result<Script>::Fail("script line " + std::to_string(line_no) + " is too short");
    }
    const std::optional<int> time = ParseInt(words[0]);
    if (!time || *time < 0) {
      return Result<Script>::Fail("script line " + std::to_string(line_no) + " needs a time in ms");
    }
    Event event;
    event.time_ms = *time;
    if (words[1] == "button") {
      if (words.size() != 4) {
        return Result<Script>::Fail("script line " + std::to_string(line_no) + " wants: time button name down|up");
      }
      const std::optional<int> code = ButtonCode(words[2]);
      if (!code) {
        return Result<Script>::Fail("script line " + std::to_string(line_no) + " has an unknown button");
      }
      if (words[3] != "down" && words[3] != "up") {
        return Result<Script>::Fail("script line " + std::to_string(line_no) + " wants down or up");
      }
      event.kind = Event::Kind::Button;
      event.code = *code;
      event.down = words[3] == "down";
    } else if (words[1] == "axis") {
      if (words.size() != 4) {
        return Result<Script>::Fail("script line " + std::to_string(line_no) + " wants: time axis name value");
      }
      const std::optional<int> code = AxisCode(words[2]);
      const std::optional<float> value = ParseFloat(words[3]);
      if (!code || !value) {
        return Result<Script>::Fail("script line " + std::to_string(line_no) + " has a bad axis");
      }
      event.kind = Event::Kind::Axis;
      event.code = *code;
      event.axis = *value;
    } else if (words[1] == "cursor") {
      if (words.size() != 4) {
        return Result<Script>::Fail("script line " + std::to_string(line_no) + " wants: time cursor x y");
      }
      const std::optional<int> x = ParseInt(words[2]);
      const std::optional<int> y = ParseInt(words[3]);
      if (!x || !y) {
        return Result<Script>::Fail("script line " + std::to_string(line_no) + " has a bad cursor");
      }
      event.kind = Event::Kind::Cursor;
      event.x = *x;
      event.y = *y;
    } else if (words[1] == "select") {
      const std::optional<std::vector<int>> ids = ParseIds(words, 2);
      if (!ids) {
        return Result<Script>::Fail("script line " + std::to_string(line_no) + " wants: time select id,id,...");
      }
      event.kind = Event::Kind::Select;
      event.ids = *ids;
    } else if (words[1] == "attack") {
      if (words.size() != 3) {
        return Result<Script>::Fail("script line " + std::to_string(line_no) + " wants: time attack id");
      }
      const std::optional<int> id = ParseInt(words[2]);
      if (!id || *id < 0) {
        return Result<Script>::Fail("script line " + std::to_string(line_no) + " has a bad attack id");
      }
      event.kind = Event::Kind::Attack;
      event.code = *id;
    } else if (words[1] == "kill") {
      if (words.size() != 3) {
        return Result<Script>::Fail("script line " + std::to_string(line_no) + " wants: time kill id");
      }
      const std::optional<int> id = ParseInt(words[2]);
      if (!id || *id < 0) {
        return Result<Script>::Fail("script line " + std::to_string(line_no) + " has a bad kill id");
      }
      event.kind = Event::Kind::Kill;
      event.code = *id;
      script.has_kill_ = true;
    } else if (words[1] == "move") {
      if (words.size() != 3) {
        return Result<Script>::Fail("script line " + std::to_string(line_no) + " wants: time move X,Y");
      }
      const std::optional<std::pair<int, int>> cell = ParseCell(words[2]);
      if (!cell) {
        return Result<Script>::Fail("script line " + std::to_string(line_no) + " wants a cell X,Y");
      }
      event.kind = Event::Kind::Move;
      event.x = cell->first;
      event.y = cell->second;
    } else {
      return Result<Script>::Fail("script line " + std::to_string(line_no) +
                                 " wants button, axis, cursor, select, attack, move, or kill");
    }
    script.events_.push_back(event);
    if (end == text.size()) {
      break;
    }
  }
  std::stable_sort(script.events_.begin(), script.events_.end(),
                   [](const Event& a, const Event& b) { return a.time_ms < b.time_ms; });
  if (!script.events_.empty()) {
    script.end_ms_ = script.events_.back().time_ms;
  }
  return Result<Script>::Success(std::move(script));
}

void Script::AdvanceTo(int64_t time_ms) {
  pad_.on = true;
  while (next_ < static_cast<int>(events_.size()) && events_[static_cast<size_t>(next_)].time_ms <= time_ms) {
    const Event& event = events_[static_cast<size_t>(next_)];
    if (event.kind == Event::Kind::Button) {
      if (event.code >= 0 && event.code < SDL_CONTROLLER_BUTTON_MAX) {
        pad_.button[event.code] = event.down;
      }
    } else if (event.kind == Event::Kind::Axis) {
      if (event.code >= 0 && event.code < SDL_CONTROLLER_AXIS_MAX) {
        pad_.axis[event.code] = event.axis;
      }
    } else if (event.kind == Event::Kind::Cursor) {
      pad_.cursor_set = true;
      pad_.cursor_x = static_cast<float>(event.x);
      pad_.cursor_y = static_cast<float>(event.y);
    } else if (event.kind == Event::Kind::Select) {
      ScriptOrder order;
      order.kind = ScriptOrder::Kind::Select;
      order.ids = event.ids;
      ready_.push_back(std::move(order));
    } else if (event.kind == Event::Kind::Attack) {
      ScriptOrder order;
      order.kind = ScriptOrder::Kind::Attack;
      order.ids.push_back(event.code);
      ready_.push_back(std::move(order));
    } else if (event.kind == Event::Kind::Move) {
      ScriptOrder order;
      order.kind = ScriptOrder::Kind::Move;
      order.x = event.x;
      order.y = event.y;
      ready_.push_back(std::move(order));
    } else if (event.kind == Event::Kind::Kill) {
      ScriptOrder order;
      order.kind = ScriptOrder::Kind::Kill;
      order.ids.push_back(event.code);
      ready_.push_back(std::move(order));
    }
    ++next_;
  }
}

std::vector<ScriptOrder> Script::TakeOrders() {
  std::vector<ScriptOrder> out;
  out.swap(ready_);
  return out;
}

} // namespace bd
