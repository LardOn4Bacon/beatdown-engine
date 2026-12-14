#pragma once

#include "engine/bindings.hpp"
#include "engine/cursor.hpp"
#include "engine/scale.hpp"

#include <SDL.h>

#include <vector>

namespace bd {

// Latched controller state from a script. Indexed by the SDL controller enums.
struct ScriptPad {
  bool on = false;
  bool cursor_set = false;
  float cursor_x = 0.f;
  float cursor_y = 0.f;
  float axis[SDL_CONTROLLER_AXIS_MAX]{};
  bool button[SDL_CONTROLLER_BUTTON_MAX]{};
};

struct FrameInput {
  float cursor_x = 0.f;
  float cursor_y = 0.f;
  float left_x = 0.f;
  float left_y = 0.f;
  float camera_dx = 0.f;
  float camera_dy = 0.f;
  bool down[static_cast<int>(Action::Count)]{};
  bool pressed[static_cast<int>(Action::Count)]{};
  bool released[static_cast<int>(Action::Count)]{};

  bool Down(Action action) const { return down[static_cast<int>(action)]; }
  bool Pressed(Action action) const { return pressed[static_cast<int>(action)]; }
  bool Released(Action action) const { return released[static_cast<int>(action)]; }
};

class Input {
 public:
  Input(const Bindings& bindings, int base_w, int base_h);
  ~Input();

  Input(const Input&) = delete;
  Input& operator=(const Input&) = delete;

  void SetCursorEnabled(bool enabled);
  void SetView(const ViewTransform& view);
  void SetScriptPad(const ScriptPad& pad);
  void HandleEvent(const SDL_Event& event);
  FrameInput EndFrame(float dt);

 private:
  struct Resolved {
    Action action = Action::Confirm;
    SourceKind kind = SourceKind::ControllerButton;
    int code = 0;
  };

  void OpenIndex(int index);
  void RemoveInstance(SDL_JoystickID id);
  void ApplyPointer(int x, int y);
  SDL_GameController* Active() const;
  float AxisUnit(int axis) const;
  bool SourceDown(const Resolved& source) const;

  Bindings bindings_;
  Cursor cursor_;
  std::vector<Resolved> resolved_;
  std::vector<SDL_GameController*> pads_;
  int cursor_axis_x_ = SDL_CONTROLLER_AXIS_LEFTX;
  int cursor_axis_y_ = SDL_CONTROLLER_AXIS_LEFTY;
  int camera_axis_x_ = SDL_CONTROLLER_AXIS_RIGHTX;
  int camera_axis_y_ = SDL_CONTROLLER_AXIS_RIGHTY;
  bool was_down_[static_cast<int>(Action::Count)]{};
  bool cursor_enabled_ = true;
  ScriptPad script_{};
  ViewTransform view_{};
  int base_w_ = 640;
  int base_h_ = 480;
};

} // namespace bd
