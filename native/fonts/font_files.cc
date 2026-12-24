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
// listed. What is seen to be anything else is not opened: a FIFO keeps its
// reader waiting for a writer, and a device may act on being opened.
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
  // No call that all systems have opens the very file that Stat() saw. What
  // takes its place between the two is opened and closed again unread, and with
  // O_NONBLOCK a FIFO opens at once.
  base::ScopedPlatformFile opened(HANDLE_EINTR(open(
      path.value().c_str(), O_RDONLY | O_NONBLOCK | O_NOCTTY | O_CLOEXEC)));
  if (!opened.is_valid() || base::File::Fstat(opened.get(), &info) != 0 ||
      !S_ISREG(info.st_mode)) {
    return base::File(base::File::FILE_ERROR_NOT_A_FILE);
  }
  return base::File(std::move(opened));
#endif
}

// How large the regular file is that the enumerator found at `path`, itself or
// by a link, or nullopt if it is anything else.
std::optional<int64_t> GetSizeOfRegularFile(
    const base::FilePath& path,
    const base::FileEnumerator::FileInfo& info) {
#if BUILDFLAG(IS_WIN)
  if (info.IsDirectory()) {
    return std::nullopt;
  }
  const WIN32_FIND_DATA& found = info.find_data();
  if ((found.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) &&
      found.dwReserved0 == IO_REPARSE_TAG_SYMLINK) {
    // Windows lists a link with a size of its own, which is 0. The file tells
    // its own even while another process keeps the data to itself.
    const base::File file(
        ::CreateFile(path.value().c_str(), FILE_READ_ATTRIBUTES,
                     FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                     /*lpSecurityAttributes=*/nullptr, OPEN_EXISTING,
                     /*dwFlagsAndAttributes=*/0, /*hTemplateFile=*/nullptr));
    if (!file.IsValid() ||
        ::GetFileType(file.GetPlatformFile()) != FILE_TYPE_DISK) {
      return std::nullopt;
    }
    const int64_t size = file.GetLength();
    return size < 0 ? std::nullopt : std::optional(size);
  }
#else
  if (!S_ISREG(info.stat().st_mode)) {
    return std::nullopt;
  }
#endif
  return info.GetSize();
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
    if (const std::optional<int64_t> size =
            GetSizeOfRegularFile(path, files.GetInfo())) {
      by_size_.emplace(*size, std::move(path));
    }
  }
}

FontFolder::~FontFolder() = default;

std::optional<std::vector<uint8_t>> FontFolder::Read(
    const std::array<uint8_t, 32>& sha256,
    uint32_t size) const {
  const auto [first, last] = by_size_.equal_range(size);
  for (auto candidate = first; candidate != last; ++candidate) {
    base::File opened = OpenRegularFile(candidate->second);
    // The file may have changed since the folder was listed.
    if (!opened.IsValid() || opened.GetLength() != int64_t{size}) {
      continue;
    }
    std::vector<uint8_t> bytes(size);
    if (opened.ReadAndCheck(0, bytes) &&
        crypto::hash::Sha256(bytes) == sha256) {
      return bytes;
    }
  }
  return std::nullopt;
}

}  // namespace mitto::fonts
