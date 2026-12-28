// A document that a window shows, for the tests of what its frames do.

#ifndef MITTO_TEST_DOM_SHOWN_DOCUMENT_H_
#define MITTO_TEST_DOM_SHOWN_DOCUMENT_H_

#include <string_view>

#include "mitto/dom/animation_frame_controller.h"
#include "mitto/dom/dom_timer.h"
#include "mitto/test/dom/styled_document.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-local-handle.h"

namespace mitto {

class Document;
class Element;

// Laid out by its reads and its frames alone, of which each is the test's.
class ShownDocument {
 public:
  explicit ShownDocument(std::u16string_view markup,
                         const StyledDocumentOptions& options = {});
  ShownDocument(const ShownDocument&) = delete;
  ShownDocument& operator=(const ShownDocument&) = delete;
  ~ShownDocument();

  Document& operator*() const { return *document_; }
  Element& ById(std::u16string_view id) const { return document_.ById(id); }
  v8::Local<v8::Context> Context() const { return context_; }

  // The steps of a frame from its style and layout on.
  void RunFrame();
  bool WaitsForFrame() const { return frames_.HasScheduledFrameTasks(); }
  bool HasUnshownChange() const { return frames_.HasUnshownChange(); }
  bool IsLaidOut() const;
  void SetStyle(std::u16string_view id, std::u16string_view style) const;
  // What a script that reads it gets.
  int TopOf(std::u16string_view id) const;

 private:
  const StyledDocument document_;
  const v8::HandleScope handle_scope_;
  const v8::Local<v8::Context> context_;
  DOMTimerCoordinator timers_;
  AnimationFrameController frames_;
};

}  // namespace mitto

#endif  // MITTO_TEST_DOM_SHOWN_DOCUMENT_H_
