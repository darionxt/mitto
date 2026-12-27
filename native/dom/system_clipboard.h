// The clipboard that every window of a Page shares: its text, which a caller
// sets, or a copy or a cut in the Page. It is never the clipboard of the
// machine that mitto runs on. Blink's SystemClipboard asks the browser process
// for the one of Chrome's user, which holds more than text.

#ifndef MITTO_DOM_SYSTEM_CLIPBOARD_H_
#define MITTO_DOM_SYSTEM_CLIPBOARD_H_

#include <stdint.h>

#include <string>

#include "base/no_destructor.h"

namespace mitto {

class SystemClipboard {
 public:
  // That of the process, which is one Page's.
  static SystemClipboard& Get();

  SystemClipboard(const SystemClipboard&) = delete;
  SystemClipboard& operator=(const SystemClipboard&) = delete;

  // "" for an empty clipboard, which has no type.
  const std::u16string& ReadPlainText() const { return plain_text_; }
  // Whether Chrome would have written more than the text, such as HTML, which
  // is a Known Gap.
  bool LacksTypes() const { return lacks_types_; }
  // Writes `text` as it is.
  void WriteText(const std::u16string& text, bool lacks_types = false);
  // Writes text of the page, whose lines end as those of Windows do.
  void WritePlainText(const std::u16string& text, bool lacks_types = false);
  // Another one after every write.
  uint64_t SequenceNumber() const { return sequence_number_; }

 private:
  friend class base::NoDestructor<SystemClipboard>;

  SystemClipboard();
  ~SystemClipboard();

  std::u16string plain_text_;
  bool lacks_types_ = false;
  uint64_t sequence_number_ = 0;
};

}  // namespace mitto

#endif  // MITTO_DOM_SYSTEM_CLIPBOARD_H_
