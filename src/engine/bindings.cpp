#include "engine/bindings.hpp"

#include <cctype>
#include <exception>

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

std::string Lower(std::string_view text) {
  std::string out;
  out.reserve(text.size());
  for (unsigned char ch : text) {
    out.push_back(static_cast<char>(std::tolower(ch)));
  }
  return out;
}

constexpr std::string_view kDefault = R"BDCFG(# Beatdown engine bindings
# action = button:<name> | axis:<name> | key:<name> | mouse:<left|right|middle>
# Settings: deadzone, cursor_speed, cursor_accel, cursor_accel_cap, camera_speed

deadzone = 0.20
cursor_speed = 280
cursor_accel = 3
cursor_accel_cap = 4
camera_speed = 180

confirm = button:a
confirm = mouse:left
confirm = key:return

cancel = button:b
cancel = mouse:right
cancel = key:backspace

command1 = button:x
command1 = key:q

command2 = button:y
command2 = key:e

cycle_prev = button:leftshoulder
cycle_prev = key:leftbracket

cycle_next = button:rightshoulder
cycle_next = key:rightbracket

group_prev = axis:triggerleft
group_prev = key:1

group_next = axis:triggerright
group_next = key:2

add_select = button:paddle1
add_select = key:lshift

queue = button:paddle2
queue = key:lctrl

menu = button:start
menu = key:escape

osk = button:back
osk = key:f2

camera_left = button:dpleft
camera_left = key:left
camera_right = button:dpright
camera_right = key:right
camera_up = button:dpup
camera_up = key:up
camera_down = button:dpdown
camera_down = key:down

cursor_x = axis:leftx
cursor_y = axis:lefty
camera_x = axis:rightx
camera_y = axis:righty
)BDCFG";

} // namespace

std::string_view DefaultBindingsText() { return kDefault; }

std::string_view ActionName(Action action) {
  switch (action) {
    case Action::Confirm:
      return "confirm";
    case Action::Cancel:
      return "cancel";
    case Action::Command1:
      return "command1";
    case Action::Command2:
      return "command2";
    case Action::CyclePrev:
      return "cycle_prev";
    case Action::CycleNext:
      return "cycle_next";
    case Action::GroupPrev:
      return "group_prev";
    case Action::GroupNext:
      return "group_next";
    case Action::AddSelect:
      return "add_select";
    case Action::Queue:
      return "queue";
    case Action::Menu:
      return "menu";
    case Action::Osk:
      return "osk";
    case Action::CameraLeft:
      return "camera_left";
    case Action::CameraRight:
      return "camera_right";
    case Action::CameraUp:
      return "camera_up";
    case Action::CameraDown:
      return "camera_down";
    case Action::Count:
      break;
  }
  return "";
}

std::optional<Action> ActionFromName(std::string_view name) {
  const std::string key = Lower(name);
  for (int i = 0; i < static_cast<int>(Action::Count); ++i) {
    const auto action = static_cast<Action>(i);
    if (key == ActionName(action)) {
      return action;
    }
  }
  return std::nullopt;
}

int CountSources(const Bindings& bindings, Action action) {
  int count = 0;
  for (const Source& source : bindings.sources) {
    if (source.action == action) {
      ++count;
    }
  }
  return count;
}

bool HasSource(const Bindings& bindings, Action action, SourceKind kind, std::string_view code) {
  const std::string want = Lower(code);
  for (const Source& source : bindings.sources) {
    if (source.action == action && source.kind == kind && source.code == want) {
      return true;
    }
  }
  return false;
}

Bindings ParseBindings(std::string_view text, std::vector<std::string>* warnings) {
  Bindings bindings;
  int line_no = 0;
  while (!text.empty()) {
    const auto cut = text.find('\n');
    std::string_view line = text.substr(0, cut);
    if (cut == std::string_view::npos) {
      text = {};
    } else {
      text.remove_prefix(cut + 1);
    }
    ++line_no;
    if (!line.empty() && line.back() == '\r') {
      line.remove_suffix(1);
    }
    line = Trim(line);
    if (line.empty() || line.front() == '#') {
      continue;
    }
    const auto eq = line.find('=');
    if (eq == std::string_view::npos) {
      if (warnings) {
        warnings->push_back("line " + std::to_string(line_no) + ": expected key = value");
      }
      continue;
    }
    const std::string key = Lower(Trim(line.substr(0, eq)));
    const std::string value = Lower(Trim(line.substr(eq + 1)));
    auto warn = [&](const std::string& message) {
      if (warnings) {
        warnings->push_back("line " + std::to_string(line_no) + ": " + message);
      }
    };
    try {
      if (key == "deadzone") {
        bindings.deadzone = std::stof(value);
        continue;
      }
      if (key == "cursor_speed") {
        bindings.cursor_speed = std::stof(value);
        continue;
      }
      if (key == "cursor_accel") {
        bindings.cursor_accel = std::stof(value);
        continue;
      }
      if (key == "cursor_accel_cap") {
        bindings.cursor_accel_cap = std::stof(value);
        continue;
      }
      if (key == "camera_speed") {
        bindings.camera_speed = std::stof(value);
        continue;
      }
    } catch (const std::exception&) {
      warn("bad number for " + key);
      continue;
    }
    if (key == "cursor_x" || key == "cursor_y" || key == "camera_x" || key == "camera_y") {
      const auto colon = value.find(':');
      std::string axis = value;
      if (colon != std::string::npos) {
        if (value.substr(0, colon) != "axis") {
          warn("axis binding expected axis:<name>");
          continue;
        }
        axis = value.substr(colon + 1);
      }
      if (axis.empty()) {
        warn("empty axis name");
        continue;
      }
      if (key == "cursor_x") {
        bindings.cursor_x = axis;
      } else if (key == "cursor_y") {
        bindings.cursor_y = axis;
      } else if (key == "camera_x") {
        bindings.camera_x = axis;
      } else {
        bindings.camera_y = axis;
      }
      continue;
    }
    const auto action = ActionFromName(key);
    if (!action) {
      warn("unknown action " + key);
      continue;
    }
    const auto colon = value.find(':');
    if (colon == std::string::npos) {
      warn("expected kind:code");
      continue;
    }
    const std::string kind = value.substr(0, colon);
    const std::string code = value.substr(colon + 1);
    if (code.empty()) {
      warn("empty binding code");
      continue;
    }
    Source source;
    source.action = *action;
    source.code = code;
    if (kind == "button") {
      source.kind = SourceKind::ControllerButton;
    } else if (kind == "axis") {
      source.kind = SourceKind::ControllerAxis;
    } else if (kind == "key") {
      source.kind = SourceKind::Key;
    } else if (kind == "mouse") {
      source.kind = SourceKind::MouseButton;
    } else {
      warn("unknown source kind " + kind);
      continue;
    }
    bindings.sources.push_back(std::move(source));
  }
  return bindings;
}

} // namespace bd
