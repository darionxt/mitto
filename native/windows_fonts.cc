#include "mitto/windows_fonts.h"

#include <algorithm>
#include <optional>
#include <utility>

#include "base/check.h"
#include "base/containers/span.h"
#include "base/functional/bind.h"
#include "base/location.h"
#include "base/memory/ptr_util.h"
#include "base/task/task_traits.h"
#include "base/task/thread_pool.h"
#include "mitto/font_messages.h"
#include "mitto/page_messages.h"

namespace mitto {

namespace {

// The file of a face that a Machine has, or null.
const fonts::WindowsFontFile* FindFile(const fonts::FaceFile& face) {
  const base::span<const fonts::WindowsFontFile> files =
      fonts::GetWindowsFontFiles();
  const auto file = std::ranges::lower_bound(files, face.sha256, {},
                                             &fonts::WindowsFontFile::sha256);
  return file != files.end() && file->sha256 == face.sha256 &&
                 file->size == face.size && face.index < file->faces
             ? &*file
             : nullptr;
}

}  // namespace

WindowsFonts::Answers::Answers() = default;
WindowsFonts::Answers::~Answers() = default;

// static
std::unique_ptr<WindowsFonts> WindowsFonts::Open(const base::FilePath& folder) {
  auto listed = base::MakeRefCounted<Folder>(std::in_place, folder);
  if (std::ranges::none_of(fonts::GetWindowsFontFiles(),
                           [&](const fonts::WindowsFontFile& file) {
                             return listed->data.HasSize(file.size);
                           })) {
    return nullptr;
  }
  return base::WrapUnique(new WindowsFonts(std::move(listed)));
}

// static
bool WindowsFonts::IsWindowsFace(const fonts::FaceFile& face) {
  return FindFile(face) != nullptr;
}

WindowsFonts::WindowsFonts(scoped_refptr<Folder> folder)
    : folder_(std::move(folder)) {}

WindowsFonts::~WindowsFonts() = default;

void WindowsFonts::GetTables(const fonts::FaceFile& face,
                             AnswerCallback callback) {
  // The size bounds what is read.
  const fonts::WindowsFontFile* const file = FindFile(face);
  CHECK(file);
  const auto [found, is_new] = answers_.try_emplace(file->sha256);
  Answers& answers = found->second;
  if (!answers.frames.empty()) {
    std::move(callback).Run(answers.frames[face.index]);
    return;
  }
  answers.waiting.emplace_back(face.index, std::move(callback));
  if (is_new) {
    // A Page's main thread waits for it.
    base::ThreadPool::PostTaskAndReplyWithResult(
        FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_BLOCKING},
        base::BindOnce(&WindowsFonts::Read, folder_, *file),
        base::BindOnce(&WindowsFonts::OnRead, weak_factory_.GetWeakPtr(),
                       *file));
  }
}

// static
std::vector<std::string> WindowsFonts::Read(
    scoped_refptr<Folder> folder,
    const fonts::WindowsFontFile& file) {
  const std::optional<std::vector<uint8_t>> bytes =
      folder->data.Read(file.sha256, file.size);
  std::vector<std::string> frames;
  for (uint32_t index = 0; index < file.faces; ++index) {
    PageFontTables answer;
    answer.face = {.sha256 = file.sha256, .size = file.size, .index = index};
    if (bytes) {
      answer.tables = fonts::ReadFontTables(*bytes, index);
    }
    frames.push_back(EncodeFontTables(answer));
  }
  return frames;
}

void WindowsFonts::OnRead(const fonts::WindowsFontFile& file,
                          std::vector<std::string> frames) {
  Answers& answers = answers_.at(file.sha256);
  answers.frames = std::move(frames);
  for (auto& [index, callback] : std::exchange(answers.waiting, {})) {
    std::move(callback).Run(answers.frames[index]);
  }
}

}  // namespace mitto
