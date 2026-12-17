// A number that changes each time that something may change the style of an
// element that DomTreeVersion() does not count: what a pseudo-class tells of a
// form control, a dialog or a popover, a text's data, a document's style
// sheets, or its mode.
//
// A Page runs one thread, so one number serves every document.

#ifndef MITTO_DOM_STYLE_VERSION_H_
#define MITTO_DOM_STYLE_VERSION_H_

#include <stdint.h>

#include "base/functional/callback_forward.h"

namespace mitto {

uint64_t StyleVersion();
void IncrementStyleVersion();

// Runs `callback` once, at the next change that this number,
// DomTreeVersion() or a document's FlatTreeVersion() counts. The change may be
// half done then, so the callback only asks for something later.
void RunAtNextStyleChange(base::OnceClosure callback);
// What IncrementDomTreeVersion() and Document::IncFlatTreeVersion() run for
// it.
void RunStyleChangeCallbacks();

}  // namespace mitto

#endif  // MITTO_DOM_STYLE_VERSION_H_
