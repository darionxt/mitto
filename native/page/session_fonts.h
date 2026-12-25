// The caller's own copies of its Machine's font files, through the Session,
// which reads them, so that a Page process opens no file. ReadTables() asks
// over the channel and waits on the main thread for the answer, which the I/O
// thread hands over, as SessionStorageBackend::GetAll() does: Blink's layout,
// too, has a font's tables at hand when it shapes the first text in it.
//
// The Page asks for a face once, whatever its documents do, and the Session
// refuses a second question for one. All documents of the process, those of
// frames, pop-ups and the back/forward cache too, share the one FontCache that
// StyleEngine makes and never drops, and its FontCopies keeps each answer, also
// that there is no copy, for as long as the process lives. Workers measure no
// text.

#ifndef MITTO_PAGE_SESSION_FONTS_H_
#define MITTO_PAGE_SESSION_FONTS_H_

#include <optional>

#include "base/synchronization/condition_variable.h"
#include "base/synchronization/lock.h"
#include "base/thread_annotations.h"
#include "mitto/font_messages.h"
#include "mitto/fonts/font_tables.h"
#include "mitto/page/page_reporter.h"

namespace mitto {

class SessionFonts {
 public:
  SessionFonts();

  SessionFonts(const SessionFonts&) = delete;
  SessionFonts& operator=(const SessionFonts&) = delete;

  ~SessionFonts();

  // On the main thread, before anything else: how frames go to the Session.
  void SetSend(SendFrame send);

  // On the main thread: the tables of a face, or nullopt if the caller has no
  // copy of its file. The call that gave the script may time out meanwhile,
  // which ends the caller's wait and not this one, as for any script that takes
  // long.
  std::optional<fonts::FontTables> ReadTables(const fonts::FaceFile& face);

  // On the I/O thread: what the Session answers. Returns false if the main
  // thread does not wait for that face, which the Page refuses.
  bool Answer(PageFontTables answer);

 private:
  SendFrame send_;

  base::Lock lock_;
  base::ConditionVariable answered_{&lock_};
  // The face that ReadTables() waits for, if it does, and what has come of it.
  std::optional<fonts::FaceFile> waiting_for_ GUARDED_BY(lock_);
  std::optional<PageFontTables> answer_ GUARDED_BY(lock_);
};

}  // namespace mitto

#endif  // MITTO_PAGE_SESSION_FONTS_H_
