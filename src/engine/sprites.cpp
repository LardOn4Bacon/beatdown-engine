#include "engine/sprites.hpp"

#include "engine/binary.hpp"

#include <cstring>
#include <string>

namespace bd {
namespace {

bool StartsWith(const uint8_t* data, size_t size, const char* text) {
  const size_t n = std::strlen(text);
  if (data == nullptr || size < n) {
    return false;
  }
  return std::memcmp(data, text, n) == 0;
}

} // namespace

Result<Frame> DecodeBankRecord(const FrameRecord& record) {
  if (record.empty) {
    Frame frame;
    frame.empty = true;
    return Result<Frame>::Success(std::move(frame));
  }
  return DecodeRleFrame(record.body.data(), record.body.size());
}

Result<CspFile> ParseCsp(const uint8_t* data, size_t size) {
  if (data == nullptr || size < 2) {
    return Result<CspFile>::Fail("csp is shorter than the group count");
  }
  uint16_t group = 0;
  if (!ReadU16(data, size, 0, group)) {
    return Result<CspFile>::Fail("csp group count could not be read");
  }
  if (group == 0) {
    return Result<CspFile>::Fail("csp records-per-group is 0");
  }
  auto records = SplitFrameRecords(data + 2, size - 2);
  if (!records) {
    return Result<CspFile>::Fail(records.error);
  }

  CspFile file;
  file.records_per_group = group;
  int file_w = 0;
  int file_h = 0;
  bool sized = false;
  for (size_t i = 0; i < records.value.size(); ++i) {
    const FrameRecord& record = records.value[i];
    if (record.empty) {
      Frame empty;
      empty.empty = true;
      file.frames.push_back(std::move(empty));
      continue;
    }
    Result<Frame> decoded = sized ? DecodeRleFrame(record.body.data(), record.body.size(), file_h, file_w)
                                   : DecodeRleFrame(record.body.data(), record.body.size());
    if (!decoded) {
      return Result<CspFile>::Fail("csp frame " + std::to_string(i) + ": " + decoded.error);
    }
    if (!sized) {
      file_w = decoded.value.width;
      file_h = decoded.value.height;
      sized = true;
    }
    file.frames.push_back(std::move(decoded.value));
  }
  return Result<CspFile>::Success(std::move(file));
}

Result<std::vector<FrameRecord>> ParseBank(const uint8_t* data, size_t size) {
  auto records = SplitFrameRecords(data, size);
  if (!records) {
    return records;
  }
  if (static_cast<int>(records.value.size()) != kBankRecordCount) {
    return Result<std::vector<FrameRecord>>::Fail("bank has " + std::to_string(records.value.size()) +
                                                   " records, expected 768");
  }
  return records;
}

Result<BankContainer> ParseBankContainer(const uint8_t* data, size_t size) {
  auto container = ParseContainer(data, size);
  if (!container) {
    return Result<BankContainer>::Fail(container.error);
  }
  BankContainer banks;
  banks.banks.reserve(container.value.count);
  for (uint32_t i = 0; i < container.value.count; ++i) {
    auto bytes = ContainerEntryBytes(container.value, data, size, i);
    if (!bytes) {
      return Result<BankContainer>::Fail(bytes.error);
    }
    auto bank = ParseBank(bytes.value.data, bytes.value.size);
    if (!bank) {
      return Result<BankContainer>::Fail("bank " + std::to_string(i) + ": " + bank.error);
    }
    banks.banks.push_back(std::move(bank.value));
  }
  return Result<BankContainer>::Success(std::move(banks));
}

Result<ArchiveFile> ParseArchive(const uint8_t* data, size_t size) {
  auto container = ParseContainer(data, size);
  if (!container) {
    return Result<ArchiveFile>::Fail(container.error);
  }
  ArchiveFile archive;
  archive.entries.resize(container.value.count);
  for (uint32_t i = 0; i < container.value.count; ++i) {
    auto bytes = ContainerEntryBytes(container.value, data, size, i);
    if (!bytes) {
      return Result<ArchiveFile>::Fail(bytes.error);
    }
    ArchiveEntry& entry = archive.entries[i];
    if (bytes.value.size == 0) {
      entry.kind = ArchiveEntry::Kind::Empty;
      continue;
    }
    if (StartsWith(bytes.value.data, bytes.value.size, "BM")) {
      entry.kind = ArchiveEntry::Kind::Bmp;
      auto image = ParseBmpImage(bytes.value.data, bytes.value.size);
      if (!image) {
        entry.error = image.error;
      } else {
        entry.image = std::move(image.value);
      }
      continue;
    }
    if (StartsWith(bytes.value.data, bytes.value.size, "RIFF")) {
      entry.kind = ArchiveEntry::Kind::Wav;
      continue;
    }
    entry.kind = ArchiveEntry::Kind::Other;
    entry.error = "entry is neither a BMP nor a WAV";
  }
  return Result<ArchiveFile>::Success(std::move(archive));
}

} // namespace bd
