#include "mitto/windows_fonts.h"

#include <algorithm>
#include <utility>

#include "base/check.h"
#include "base/containers/span.h"
#include "base/functional/bind.h"
#include "base/location.h"
#include "base/memory/ptr_util.h"
#include "base/task/task_traits.h"
#include "base/task/thread_pool.h"
#include "mitto/font_messages.h"
#include "mitto/fonts/windows_font_files.h"
#include "mitto/page_messages.h"

namespace mitto {

WindowsFonts::Answer::Answer() = default;
WindowsFonts::Answer::~Answer() = default;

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
  const base::span<const fonts::WindowsFontFile> files =
      fonts::GetWindowsFontFiles();
  const auto file = std::ranges::lower_bound(files, face.sha256, {},
                                             &fonts::WindowsFontFile::sha256);
  return file != files.end() && file->sha256 == face.sha256 &&
         file->size == face.size && face.index < file->faces;
}

WindowsFonts::WindowsFonts(scoped_refptr<Folder> folder)
    : folder_(std::move(folder)) {}

WindowsFonts::~WindowsFonts() = default;

void WindowsFonts::GetTables(const fonts::FaceFile& face,
                             AnswerCallback callback) {
  // The size bounds what is read.
  CHECK(IsWindowsFace(face));
  const auto [found, is_new] = answers_.try_emplace(face);
  Answer& answer = found->second;
  if (answer.frame) {
    std::move(callback).Run(*answer.frame);
    return;
  }
  answer.waiting.push_back(std::move(callback));
  if (is_new) {
    // A Page's main thread waits for it.
    base::ThreadPool::PostTaskAndReplyWithResult(
        FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_BLOCKING},
        base::BindOnce(&WindowsFonts::Read, folder_, face),
        base::BindOnce(&WindowsFonts::OnRead, weak_factory_.GetWeakPtr(),
                       face));
  }
}

// static
std::string WindowsFonts::Read(scoped_refptr<Folder> folder,
                               const fonts::FaceFile& face) {
  PageFontTables answer;
  answer.face = face;
  answer.tables = folder->data.ReadTables(face);
  return EncodeFontTables(answer);
}

void WindowsFonts::OnRead(const fonts::FaceFile& face, std::string frame) {
  Answer& answer = answers_.at(face);
  answer.frame = std::move(frame);
  for (AnswerCallback& callback : std::exchange(answer.waiting, {})) {
    std::move(callback).Run(*answer.frame);
  }
}

}  // namespace mitto
