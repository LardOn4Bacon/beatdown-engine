#include "engine/input.hpp"

#include "engine/log.hpp"

#include <algorithm>
#include <cmath>
#include <string>

namespace bd {
namespace {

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

std::optional<int> KeyCode(std::string_view name) {
  if (name == "lshift" || name == "leftshift") return SDL_SCANCODE_LSHIFT;
  if (name == "rshift" || name == "rightshift") return SDL_SCANCODE_RSHIFT;
  if (name == "lctrl" || name == "lcontrol" || name == "leftctrl") return SDL_SCANCODE_LCTRL;
  if (name == "rctrl" || name == "rcontrol" || name == "rightctrl") return SDL_SCANCODE_RCTRL;
  if (name == "escape" || name == "esc") return SDL_SCANCODE_ESCAPE;
  if (name == "return" || name == "enter") return SDL_SCANCODE_RETURN;
  if (name == "space") return SDL_SCANCODE_SPACE;
  if (name == "backspace") return SDL_SCANCODE_BACKSPACE;
  if (name == "left") return SDL_SCANCODE_LEFT;
  if (name == "right") return SDL_SCANCODE_RIGHT;
  if (name == "up") return SDL_SCANCODE_UP;
  if (name == "down") return SDL_SCANCODE_DOWN;
  if (name == "leftbracket" || name == "[") return SDL_SCANCODE_LEFTBRACKET;
  if (name == "rightbracket" || name == "]") return SDL_SCANCODE_RIGHTBRACKET;
  if (name == "f1") return SDL_SCANCODE_F1;
  if (name == "f2") return SDL_SCANCODE_F2;
  if (name.size() == 1 && name[0] >= 'a' && name[0] <= 'z') {
    return SDL_SCANCODE_A + (name[0] - 'a');
  }
  if (name.size() == 1 && name[0] >= '0' && name[0] <= '9') {
    return SDL_SCANCODE_0 + (name[0] - '0');
  }
  const SDL_Scancode scancode = SDL_GetScancodeFromName(std::string(name).c_str());
  if (scancode != SDL_SCANCODE_UNKNOWN) {
    return scancode;
  }
  return std::nullopt;
}

std::optional<int> MouseCode(std::string_view name) {
  if (name == "left") return SDL_BUTTON_LEFT;
  if (name == "right") return SDL_BUTTON_RIGHT;
  if (name == "middle") return SDL_BUTTON_MIDDLE;
  return std::nullopt;
}

} // namespace

Input::Input(const Bindings& bindings, int base_w, int base_h)
    : bindings_(bindings), base_w_(base_w), base_h_(base_h) {
  cursor_.speed = bindings.cursor_speed;
  cursor_.accel = bindings.cursor_accel;
  cursor_.cap = bindings.cursor_accel_cap;
  cursor_.min_x = 0.f;
  cursor_.min_y = 0.f;
  cursor_.max_x = static_cast<float>(std::max(0, base_w - 1));
  cursor_.max_y = static_cast<float>(std::max(0, base_h - 1));
  cursor_.x = cursor_.max_x * 0.5f;
  cursor_.y = cursor_.max_y * 0.5f;

  if (const auto axis = AxisCode(bindings.cursor_x)) cursor_axis_x_ = *axis;
  if (const auto axis = AxisCode(bindings.cursor_y)) cursor_axis_y_ = *axis;
  if (const auto axis = AxisCode(bindings.camera_x)) camera_axis_x_ = *axis;
  if (const auto axis = AxisCode(bindings.camera_y)) camera_axis_y_ = *axis;

  for (const Source& source : bindings.sources) {
    Resolved resolved;
    resolved.action = source.action;
    resolved.kind = source.kind;
    std::optional<int> code;
    switch (source.kind) {
      case SourceKind::ControllerButton:
        code = ButtonCode(source.code);
        break;
      case SourceKind::ControllerAxis:
        code = AxisCode(source.code);
        break;
      case SourceKind::Key:
        code = KeyCode(source.code);
        break;
      case SourceKind::MouseButton:
        code = MouseCode(source.code);
        break;
    }
    if (!code) {
      Log(std::string("ignored binding ") + std::string(ActionName(source.action)) + " " + source.code);
      continue;
    }
    resolved.code = *code;
    resolved_.push_back(resolved);
  }

  const int count = SDL_NumJoysticks();
  for (int i = 0; i < count; ++i) {
    if (SDL_IsGameController(i)) {
      OpenIndex(i);
    }
  }
}

Input::~Input() {
  for (SDL_GameController* pad : pads_) {
    SDL_GameControllerClose(pad);
  }
  pads_.clear();
}

void Input::SetCursorEnabled(bool enabled) { cursor_enabled_ = enabled; }

void Input::SetView(const ViewTransform& view) { view_ = view; }

void Input::ApplyPointer(int x, int y) {
  // The stick cursor already lives in logical pixels. Mouse events arrive in
  // window coordinates, so they go through the same transform the stick's
  // logical position uses in reverse (LogicalToWindow).
  if (view_.dest.scale <= 0 || view_.dest.w <= 0 || view_.dest.h <= 0) {
    return;
  }
  const LogicalPoint logical = WindowToLogical(static_cast<float>(x), static_cast<float>(y), view_);
  cursor_.x = std::clamp(logical.x, cursor_.min_x, cursor_.max_x);
  cursor_.y = std::clamp(logical.y, cursor_.min_y, cursor_.max_y);
}

void Input::SetScriptPad(const ScriptPad& pad) { script_ = pad; }

void Input::OpenIndex(int index) {
  SDL_GameController* pad = SDL_GameControllerOpen(index);
  if (!pad) {
    return;
  }
  const SDL_JoystickID id = SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pad));
  for (SDL_GameController* existing : pads_) {
    if (SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(existing)) == id) {
      return;
    }
  }
  pads_.push_back(pad);
  const char* name = SDL_GameControllerName(pad);
  Log(std::string("controller added: ") + (name ? name : "unknown"));
}

void Input::RemoveInstance(SDL_JoystickID id) {
  for (auto it = pads_.begin(); it != pads_.end(); ++it) {
    if (SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(*it)) == id) {
      SDL_GameControllerClose(*it);
      pads_.erase(it);
      Log("controller removed");
      return;
    }
  }
}

SDL_GameController* Input::Active() const { return pads_.empty() ? nullptr : pads_.front(); }

float Input::AxisUnit(int axis) const {
  if (script_.on) {
    if (axis < 0 || axis >= SDL_CONTROLLER_AXIS_MAX) {
      return 0.f;
    }
    return script_.axis[axis];
  }
  SDL_GameController* pad = Active();
  if (!pad) {
    return 0.f;
  }
  const int value = SDL_GameControllerGetAxis(pad, static_cast<SDL_GameControllerAxis>(axis));
  if (value < 0) {
    return static_cast<float>(value) / 32768.f;
  }
  return static_cast<float>(value) / 32767.f;
}

bool Input::SourceDown(const Resolved& source) const {
  switch (source.kind) {
    case SourceKind::ControllerButton: {
      if (script_.on) {
        if (source.code < 0 || source.code >= SDL_CONTROLLER_BUTTON_MAX) {
          return false;
        }
        return script_.button[source.code];
      }
      SDL_GameController* pad = Active();
      if (!pad) {
        return false;
      }
      return SDL_GameControllerGetButton(pad, static_cast<SDL_GameControllerButton>(source.code)) == 1;
    }
    case SourceKind::ControllerAxis: {
      const float value = AxisUnit(source.code);
      const auto axis = static_cast<SDL_GameControllerAxis>(source.code);
      if (axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT || axis == SDL_CONTROLLER_AXIS_TRIGGERRIGHT) {
        return value > 0.5f;
      }
      return std::fabs(value) > 0.5f;
    }
    case SourceKind::Key: {
      const Uint8* keys = SDL_GetKeyboardState(nullptr);
      if (!keys) {
        return false;
      }
      return keys[source.code] != 0;
    }
    case SourceKind::MouseButton: {
      const Uint32 buttons = SDL_GetMouseState(nullptr, nullptr);
      return (buttons & SDL_BUTTON(source.code)) != 0;
    }
  }
  return false;
}

void Input::HandleEvent(const SDL_Event& event) {
  if (event.type == SDL_CONTROLLERDEVICEADDED) {
    OpenIndex(event.cdevice.which);
    return;
  }
  if (event.type == SDL_CONTROLLERDEVICEREMOVED) {
    RemoveInstance(event.cdevice.which);
    return;
  }
  if (event.type == SDL_MOUSEMOTION) {
    ApplyPointer(event.motion.x, event.motion.y);
    return;
  }
  if (event.type == SDL_MOUSEBUTTONDOWN || event.type == SDL_MOUSEBUTTONUP) {
    ApplyPointer(event.button.x, event.button.y);
  }
}

FrameInput Input::EndFrame(float dt) {
  if (dt < 0.f) {
    dt = 0.f;
  }
  bool down[static_cast<int>(Action::Count)]{};
  for (const Resolved& source : resolved_) {
    if (SourceDown(source)) {
      down[static_cast<int>(source.action)] = true;
    }
  }

  const float left_x = ApplyDeadzone(AxisUnit(cursor_axis_x_), bindings_.deadzone);
  const float left_y = ApplyDeadzone(AxisUnit(cursor_axis_y_), bindings_.deadzone);
  const float right_x = ApplyDeadzone(AxisUnit(camera_axis_x_), bindings_.deadzone);
  const float right_y = ApplyDeadzone(AxisUnit(camera_axis_y_), bindings_.deadzone);

  if (script_.on && script_.cursor_set && cursor_enabled_) {
    cursor_.x = std::clamp(script_.cursor_x, cursor_.min_x, cursor_.max_x);
    cursor_.y = std::clamp(script_.cursor_y, cursor_.min_y, cursor_.max_y);
    cursor_.hold = 0.f;
  } else if (cursor_enabled_) {
    cursor_.Integrate(left_x, left_y, dt);
  } else {
    cursor_.hold = 0.f;
  }

  FrameInput frame;
  frame.cursor_x = cursor_.x;
  frame.cursor_y = cursor_.y;
  frame.left_x = left_x;
  frame.left_y = left_y;
  frame.camera_dx = right_x * bindings_.camera_speed * dt;
  frame.camera_dy = right_y * bindings_.camera_speed * dt;
  if (down[static_cast<int>(Action::CameraLeft)]) {
    frame.camera_dx -= bindings_.camera_speed * dt;
  }
  if (down[static_cast<int>(Action::CameraRight)]) {
    frame.camera_dx += bindings_.camera_speed * dt;
  }
  if (down[static_cast<int>(Action::CameraUp)]) {
    frame.camera_dy -= bindings_.camera_speed * dt;
  }
  if (down[static_cast<int>(Action::CameraDown)]) {
    frame.camera_dy += bindings_.camera_speed * dt;
  }
  for (int i = 0; i < static_cast<int>(Action::Count); ++i) {
    frame.down[i] = down[i];
    frame.pressed[i] = down[i] && !was_down_[i];
    frame.released[i] = !down[i] && was_down_[i];
    was_down_[i] = down[i];
  }
  return frame;
}

} // namespace bd
