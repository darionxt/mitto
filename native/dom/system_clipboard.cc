#include "mitto/dom/system_clipboard.h"

#include <stddef.h>

#include <string>

namespace mitto {

// static
SystemClipboard& SystemClipboard::Get() {
  static base::NoDestructor<SystemClipboard> clipboard;
  return *clipboard;
}

SystemClipboard::SystemClipboard() = default;

SystemClipboard::~SystemClipboard() = default;

void SystemClipboard::WriteText(const std::u16string& text, bool lacks_types) {
  plain_text_ = text;
  lacks_types_ = lacks_types;
  ++sequence_number_;
}

void SystemClipboard::WritePlainText(const std::u16string& text,
                                     bool lacks_types) {
  // NormalizeLineEndingsToCrLf().
  std::u16string normalized;
  normalized.reserve(text.size());
  for (size_t i = 0; i < text.size(); ++i) {
    if (text[i] == u'\n') {
      normalized += u"\r\n";
    } else if (text[i] != u'\r') {
      normalized.push_back(text[i]);
    } else if (i + 1 == text.size() || text[i + 1] != u'\n') {
      normalized += u"\r\n";
    }
  }
  WriteText(normalized, lacks_types);
}

}  // namespace mitto
