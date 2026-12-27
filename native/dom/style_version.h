// A number that changes each time that something other than an element, which
// style_invalidation.h hears of, may change any style: a document's style
// sheets, its language, its target or its mode.
//
// A Page runs one thread, so one number serves every document.

#ifndef MITTO_DOM_STYLE_VERSION_H_
#define MITTO_DOM_STYLE_VERSION_H_

#include <stdint.h>

#include <optional>

#include "base/functional/callback_forward.h"
#include "base/time/time.h"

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
// How many such changes there were.
uint64_t StyleChangeCount();

// A task (AnimationClock::CurrentTask()) that made a change, and when it made
// its first one.
struct StyleChangeTask {
  static StyleChangeTask Current();

  uint32_t number;
  base::TimeTicks time;
};
// The one of the last change that StyleChangeCount() counts.
std::optional<StyleChangeTask> LastStyleChangeTask();

// The first task that changed StyleVersion() after it was `version`, or an
// earlier one if that was many tasks ago. Nullopt if it still is that.
std::optional<StyleChangeTask> FirstStyleVersionChangeSince(uint64_t version);

}  // namespace mitto

#endif  // MITTO_DOM_STYLE_VERSION_H_
