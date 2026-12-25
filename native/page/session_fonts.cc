#include "mitto/page/session_fonts.h"

#include <utility>

#include "mitto/page_messages.h"

namespace mitto {

SessionFonts::SessionFonts() = default;
SessionFonts::~SessionFonts() = default;

void SessionFonts::SetSend(SendFrame send) {
  send_ = std::move(send);
}

std::optional<fonts::FontTables> SessionFonts::ReadTables(
    const fonts::FaceFile& face) {
  {
    base::AutoLock lock(lock_);
    waiting_for_ = face;
  }
  send_.Run(EncodeGetFontTables(face));
  base::AutoLock lock(lock_);
  // The process ends when the channel closes, as when the Session or the Page
  // does, so this cannot wait forever.
  while (!answer_) {
    answered_.Wait();
  }
  std::optional<fonts::FontTables> tables = std::move(answer_->tables);
  answer_.reset();
  waiting_for_.reset();
  return tables;
}

bool SessionFonts::Answer(PageFontTables answer) {
  base::AutoLock lock(lock_);
  if (waiting_for_ != answer.face || answer_) {
    return false;
  }
  answer_ = std::move(answer);
  answered_.Signal();
  return true;
}

}  // namespace mitto
