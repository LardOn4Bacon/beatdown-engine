#pragma once

#include <string>
#include <string_view>

namespace bd {

enum class OskResult { None, Append, Backspace, Close };

// Controller-navigable character grid. It edits a string for menu text fields.
class Osk {
 public:
  static constexpr int kCols = 10;
  static constexpr int kRows = 5;
  static constexpr std::string_view kLegend = "A:TYPE  B:DEL  X:SPACE  Y/START:DONE";

  bool open = false;
  int col = 0;
  int row = 0;
  std::string text;

  void Toggle();
  void Open();
  void Close();
  void Move(int dx, int dy);
  OskResult Activate();
  OskResult Backspace();
  OskResult Space();
  OskResult Clear();
  OskResult Confirm();
  std::string_view CellAt(int row, int col) const;
  std::string_view FocusLabel() const;
};

} // namespace bd
