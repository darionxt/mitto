#include "mitto/fonts/font_files.h"

#include <algorithm>
#include <utility>
#include <vector>

#include "base/containers/span_reader.h"
#include "base/files/file.h"
#include "base/files/file_enumerator.h"
#include "base/files/file_util.h"
#include "build/build_config.h"
#include "crypto/hash.h"

#if BUILDFLAG(IS_WIN)
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/stat.h>

#include "base/posix/eintr_wrapper.h"
#endif

namespace mitto::fonts {

namespace {

constexpr uint32_t kCollection = FontTag("ttcf");
constexpr uint32_t kTrueType = 0x00010000;
constexpr uint32_t kOpenType = FontTag("OTTO");

// The part of `bytes` from `offset` on, or nullopt if it ends before.
std::optional<base::span<const uint8_t>> From(base::span<const uint8_t> bytes,
                                              uint32_t offset) {
  if (offset > bytes.size()) {
    return std::nullopt;
  }
  return bytes.subspan(offset);
}

// Where the face at `index` of a file starts.
std::optional<uint32_t> FindFace(base::span<const uint8_t> file,
                                 uint32_t index) {
  base::SpanReader reader(file);
  uint32_t kind = 0;
  if (!reader.ReadU32BigEndian(kind)) {
    return std::nullopt;
  }
  if (kind != kCollection) {
    return index == 0 ? std::optional<uint32_t>(0) : std::nullopt;
  }
  uint32_t version = 0, count = 0, offset = 0;
  if (!reader.ReadU32BigEndian(version) || !reader.ReadU32BigEndian(count) ||
      index >= count || index > reader.remaining() / sizeof(uint32_t) ||
      !reader.Skip(index * sizeof(uint32_t)) ||
      !reader.ReadU32BigEndian(offset)) {
    return std::nullopt;
  }
  return offset;
}

// Opens a regular file, which may be another by now than the one that was
// listed. Nothing else is opened: a FIFO keeps its reader waiting for a writer,
// and a device may act on being opened.
base::File OpenRegularFile(const base::FilePath& path) {
#if BUILDFLAG(IS_WIN)
  base::File file(path, base::File::FLAG_OPEN | base::File::FLAG_READ);
  if (file.IsValid() &&
      ::GetFileType(file.GetPlatformFile()) != FILE_TYPE_DISK) {
    return base::File(base::File::FILE_ERROR_NOT_A_FILE);
  }
  return file;
#else
  base::stat_wrapper_t info;
  if (base::File::Stat(path, &info) != 0 || !S_ISREG(info.st_mode)) {
    return base::File(base::File::FILE_ERROR_NOT_A_FILE);
  }
  // For what takes its place between the two calls, O_NONBLOCK, with which a
  // FIFO opens at once.
  base::ScopedPlatformFile opened(HANDLE_EINTR(open(
      path.value().c_str(), O_RDONLY | O_NONBLOCK | O_NOCTTY | O_CLOEXEC)));
  if (!opened.is_valid() || base::File::Fstat(opened.get(), &info) != 0 ||
      !S_ISREG(info.st_mode)) {
    return base::File(base::File::FILE_ERROR_NOT_A_FILE);
  }
  return base::File(std::move(opened));
#endif
}

// Whether what the enumerator found is a regular file, or a link to one.
bool IsRegular(const base::FileEnumerator::FileInfo& info) {
#if BUILDFLAG(IS_WIN)
  return !info.IsDirectory();
#else
  return S_ISREG(info.stat().st_mode);
#endif
}

}  // namespace

std::optional<FontTables> ReadFontTables(base::span<const uint8_t> file,
                                         uint32_t index) {
  const std::optional<uint32_t> start = FindFace(file, index);
  if (!start) {
    return std::nullopt;
  }
  const std::optional<base::span<const uint8_t>> face = From(file, *start);
  if (!face) {
    return std::nullopt;
  }
  base::SpanReader reader(*face);
  uint32_t kind = 0;
  uint16_t count = 0;
  // Three numbers for a binary search follow the number of tables.
  if (!reader.ReadU32BigEndian(kind) ||
      (kind != kTrueType && kind != kOpenType) ||
      !reader.ReadU16BigEndian(count) || !reader.Skip(3 * sizeof(uint16_t))) {
    return std::nullopt;
  }
  FontTables tables;
  for (uint16_t i = 0; i < count; ++i) {
    uint32_t tag = 0, checksum = 0, offset = 0, length = 0;
    if (!reader.ReadU32BigEndian(tag) || !reader.ReadU32BigEndian(checksum) ||
        !reader.ReadU32BigEndian(offset) || !reader.ReadU32BigEndian(length)) {
      return std::nullopt;
    }
    if (!std::ranges::contains(kTextTables, tag)) {
      continue;
    }
    const std::optional<base::span<const uint8_t>> rest = From(file, offset);
    if (!rest || length > rest->size()) {
      return std::nullopt;
    }
    const base::span<const uint8_t> table = rest->first(length);
    tables.try_emplace(tag, table.begin(), table.end());
  }
  return tables;
}

FontFolder::FontFolder(const base::FilePath& folder) {
  // base::File refuses a path with "..".
  const base::FilePath absolute = base::MakeAbsoluteFilePath(folder);
  // It is not there, or not to be reached.
  if (absolute.empty()) {
    return;
  }
  base::FileEnumerator files(absolute, /*recursive=*/false,
                             base::FileEnumerator::FILES);
  for (base::FilePath path = files.Next(); !path.empty(); path = files.Next()) {
    const base::FileEnumerator::FileInfo info = files.GetInfo();
    if (IsRegular(info)) {
      by_size_.emplace(info.GetSize(), std::move(path));
    }
  }
}

FontFolder::~FontFolder() = default;

std::optional<FontTables> FontFolder::ReadTables(const FaceFile& file) const {
  const auto [first, last] = by_size_.equal_range(file.size);
  for (auto candidate = first; candidate != last; ++candidate) {
    base::File opened = OpenRegularFile(candidate->second);
    // The file may have changed since the folder was listed.
    if (!opened.IsValid() || opened.GetLength() != int64_t{file.size}) {
      continue;
    }
    std::vector<uint8_t> bytes(file.size);
    if (opened.ReadAndCheck(0, bytes) &&
        crypto::hash::Sha256(bytes) == file.sha256) {
      return ReadFontTables(bytes, file.index);
    }
  }
  return std::nullopt;
}

}  // namespace mitto::fonts
