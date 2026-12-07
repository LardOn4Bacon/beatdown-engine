#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace bd {

enum class Action {
  Confirm,
  Cancel,
  Command1,
  Command2,
  CyclePrev,
  CycleNext,
  GroupPrev,
  GroupNext,
  AddSelect,
  Queue,
  Menu,
  Osk,
  CameraLeft,
  CameraRight,
  CameraUp,
  CameraDown,
  Count
};

enum class SourceKind { ControllerButton, ControllerAxis, Key, MouseButton };

struct Source {
  Action action = Action::Confirm;
  SourceKind kind = SourceKind::ControllerButton;
  std::string code;
};

struct Bindings {
  float deadzone = 0.20f;
  float cursor_speed = 280.f;
  float cursor_accel = 3.f;
  float cursor_accel_cap = 4.f;
  float camera_speed = 180.f;
  std::string cursor_x = "leftx";
  std::string cursor_y = "lefty";
  std::string camera_x = "rightx";
  std::string camera_y = "righty";
  std::vector<Source> sources;
};

std::string_view DefaultBindingsText();
std::optional<Action> ActionFromName(std::string_view name);
std::string_view ActionName(Action action);

// Parse the bindings text. Unknown lines are recorded in `warnings` and skipped.
Bindings ParseBindings(std::string_view text, std::vector<std::string>* warnings);

int CountSources(const Bindings& bindings, Action action);
bool HasSource(const Bindings& bindings, Action action, SourceKind kind, std::string_view code);

} // namespace bd
