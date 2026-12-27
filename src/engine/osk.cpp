#include "engine/osk.hpp"

namespace bd {
namespace {

constexpr const char* kCells[Osk::kRows][Osk::kCols] = {
    {"A", "B", "C", "D", "E", "F", "G", "H", "I", "J"},
    {"K", "L", "M", "N", "O", "P", "Q", "R", "S", "T"},
    {"U", "V", "W", "X", "Y", "Z", "0", "1", "2", "3"},
    {"4", "5", "6", "7", "8", "9", ".", "-", "_", "SPC"},
    {"BKSP", "CLEAR", "", "", "", "", "", "", "", "DONE"},
};

constexpr size_t kMaxChars = 64;

} // namespace

void Osk::Toggle() {
  if (open) {
    Close();
  } else {
    Open();
  }
}

void Osk::Open() {
  open = true;
  col = 0;
  row = 0;
}

void Osk::Close() { open = false; }

std::string_view Osk::CellAt(int cell_row, int cell_col) const {
  if (cell_row < 0 || cell_col < 0 || cell_row >= kRows || cell_col >= kCols) {
    return {};
  }
  return kCells[cell_row][cell_col];
}

std::string_view Osk::FocusLabel() const { return CellAt(row, col); }

void Osk::Move(int dx, int dy) {
  if (!open || (dx == 0 && dy == 0)) {
    return;
  }
  int next_col = col;
  int next_row = row;
  for (int step = 0; step < kCols * kRows; ++step) {
    next_col += dx;
    next_row += dy;
    if (next_col < 0) {
      next_col = kCols - 1;
    } else if (next_col >= kCols) {
      next_col = 0;
    }
    if (next_row < 0) {
      next_row = kRows - 1;
    } else if (next_row >= kRows) {
      next_row = 0;
    }
    if (!CellAt(next_row, next_col).empty()) {
      col = next_col;
      row = next_row;
      return;
    }
  }
}

OskResult Osk::Backspace() {
  if (!text.empty()) {
    text.pop_back();
    return OskResult::Backspace;
  }
  open = false;
  return OskResult::Close;
}

OskResult Osk::Space() {
  if (!open) {
    return OskResult::None;
  }
  if (text.size() < kMaxChars) {
    text.push_back(' ');
  }
  return OskResult::Append;
}

OskResult Osk::Clear() {
  if (!open) {
    return OskResult::None;
  }
  text.clear();
  return OskResult::Backspace;
}

OskResult Osk::Confirm() {
  if (!open) {
    return OskResult::None;
  }
  open = false;
  return OskResult::Close;
}

OskResult Osk::Activate() {
  if (!open) {
    return OskResult::None;
  }
  const std::string_view label = FocusLabel();
  if (label == "BKSP") {
    return Backspace();
  }
  if (label == "CLEAR") {
    return Clear();
  }
  if (label == "DONE") {
    return Confirm();
  }
  if (label == "SPC") {
    return Space();
  }
  if (label.size() == 1) {
    if (text.size() < kMaxChars) {
      text.push_back(label.front());
    }
    return OskResult::Append;
  }
  return OskResult::None;
}

} // namespace bd
