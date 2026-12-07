#pragma once

#include <string>
#include <string_view>

namespace bd {

enum class OskResult { None, Append, Backspace, Close };

// Controller-navigable character grid. Milestone 1 skeleton: it edits a
// string and does not talk to any game UI yet.
class Osk {
 public:
  static constexpr int kCols = 10;
  static constexpr int kRows = 5;

  bool open = false;
  int col = 0;
  int row = 0;
  std::string text;

  void Toggle();
  void Close();
  void Move(int dx, int dy);
  OskResult Activate();
  OskResult Backspace();
  std::string_view CellAt(int row, int col) const;
  std::string_view FocusLabel() const;
};

} // namespace bd
