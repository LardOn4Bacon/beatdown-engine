#include "engine/rle.hpp"

#include "engine/binary.hpp"

#include <string>

namespace bd {
namespace {

// The reference decoder stops below 400. The spec gives no maximum height.
constexpr int kMaxRecoveredHeight = 399;

// Observed frames are 32 or 84 wide. A corrupt skip run must not allocate without bound.
constexpr int kMaxFrameWidth = 4096;

Result<Frame> DecodeAt(const uint8_t* body, size_t size, int height, bool check_width, int expect_width) {
  if (body == nullptr && size != 0) {
    return Result<Frame>::Fail("frame record is missing");
  }
  if (height <= 1) {
    return Result<Frame>::Fail("frame height must be greater than 1");
  }
  const size_t table_bytes = static_cast<size_t>(height) * 2;
  if (table_bytes > size) {
    return Result<Frame>::Fail("frame row-offset table extends outside the record");
  }

  Frame frame;
  frame.height = height;
  int width = -1;
  std::vector<int16_t> pixels;
  pixels.reserve(static_cast<size_t>(height) * 8);

  for (int row = 0; row < height; ++row) {
    uint16_t relative = 0;
    if (!ReadU16(body, size, static_cast<size_t>(row) * 2, relative)) {
      return Result<Frame>::Fail("frame row offset could not be read");
    }
    size_t at = table_bytes + relative;
    int row_width = 0;
    std::vector<int16_t> row_pixels;
    while (true) {
      if (at >= size) {
        return Result<Frame>::Fail("frame row ran past the record");
      }
      const uint8_t code = body[at++];
      if (code == 0x00) {
        break;
      }
      if (code >= 0x81) {
        const int skip = code & 0x7f;
        if (row_width > kMaxFrameWidth - skip) {
          return Result<Frame>::Fail("frame row is wider than 4096");
        }
        row_pixels.insert(row_pixels.end(), static_cast<size_t>(skip), static_cast<int16_t>(-1));
        row_width += skip;
        continue;
      }
      if (code == 0x80) {
        // 0x81-0xff are skips. 0x80 is not a defined row code.
        return Result<Frame>::Fail("frame row opcode 0x80 is not defined");
      }
      const int literal = code;
      if (at > size || static_cast<size_t>(literal) > size - at) {
        return Result<Frame>::Fail("frame literal run extends outside the record");
      }
      if (row_width > kMaxFrameWidth - literal) {
        return Result<Frame>::Fail("frame row is wider than 4096");
      }
      for (int i = 0; i < literal; ++i) {
        row_pixels.push_back(static_cast<int16_t>(body[at + static_cast<size_t>(i)]));
      }
      at += static_cast<size_t>(literal);
      row_width += literal;
    }
    if (width < 0) {
      width = row_width;
    } else if (row_width != width) {
      return Result<Frame>::Fail("frame rows have different widths");
    }
    pixels.insert(pixels.end(), row_pixels.begin(), row_pixels.end());
  }

  if (width < 0) {
    return Result<Frame>::Fail("frame has no rows");
  }
  if (check_width && width != expect_width) {
    return Result<Frame>::Fail("frame width is " + std::to_string(width) + ", expected " + std::to_string(expect_width));
  }
  frame.width = width;
  frame.pixels = std::move(pixels);
  return Result<Frame>::Success(std::move(frame));
}

} // namespace

Result<std::vector<FrameRecord>> SplitFrameRecords(const uint8_t* data, size_t size) {
  if (data == nullptr && size != 0) {
    return Result<std::vector<FrameRecord>>::Fail("frame records are missing");
  }
  if (size == 0) {
    return Result<std::vector<FrameRecord>>::Success({});
  }
  std::vector<FrameRecord> records;
  size_t at = 0;
  while (at + 2 <= size) {
    uint16_t nbytes = 0;
    if (!ReadU16(data, size, at, nbytes)) {
      return Result<std::vector<FrameRecord>>::Fail("frame record size could not be read");
    }
    if (static_cast<size_t>(nbytes) > size - (at + 2)) {
      return Result<std::vector<FrameRecord>>::Fail("frame record extends past the end");
    }
    FrameRecord record;
    if (nbytes == 0) {
      record.empty = true;
    } else {
      const uint8_t* body = data + at + 2;
      record.body.assign(body, body + nbytes);
    }
    records.push_back(std::move(record));
    at += 2 + static_cast<size_t>(nbytes);
  }
  if (at != size) {
    return Result<std::vector<FrameRecord>>::Fail("trailing bytes after the frame records");
  }
  return Result<std::vector<FrameRecord>>::Success(std::move(records));
}

Result<Frame> DecodeRleFrame(const uint8_t* body, size_t size, int height) {
  return DecodeAt(body, size, height, false, 0);
}

Result<Frame> DecodeRleFrame(const uint8_t* body, size_t size, int height, int width) {
  return DecodeAt(body, size, height, true, width);
}

Result<Frame> DecodeRleFrame(const uint8_t* body, size_t size) {
  if (body == nullptr && size != 0) {
    return Result<Frame>::Fail("frame record is missing");
  }
  const int limit = static_cast<int>(size / 2);
  const int last = limit < kMaxRecoveredHeight ? limit : kMaxRecoveredHeight;
  for (int height = 2; height <= last; ++height) {
    auto decoded = DecodeAt(body, size, height, false, 0);
    if (decoded) {
      return decoded;
    }
  }
  return Result<Frame>::Fail("no consistent frame height");
}

} // namespace bd
