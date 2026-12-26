// A frame without a Page, for the tests of what asks a document for its frame.

#ifndef MITTO_TEST_DOM_TEST_FRAME_H_
#define MITTO_TEST_DOM_TEST_FRAME_H_

#include <stddef.h>
#include <stdint.h>

#include <optional>
#include <string>
#include <vector>

#include "mitto/dom/frame.h"
#include "mitto/dom/navigation_rate_limiter.h"
#include "v8/include/cppgc/persistent.h"

class GURL;

namespace mitto {

class Document;
class Window;

// The top-level frame of a document that a window shows, while it lasts. It
// has the focus, no other frames, and never shows another document.
class TestFrame final : public Frame {
 public:
  explicit TestFrame(Document& document);
  ~TestFrame() override;

  Window* DomWindow() const override;
  Frame* Parent() const override;
  size_t ChildCount() const override;
  Frame* ChildAt(size_t index) const override;
  HTMLFrameOwnerElement* Owner() const override;
  const std::u16string& Name() const override;
  void SetName(std::u16string name) override;
  bool IsLoading() const override;
  Frame* CreateChildFrame(HTMLFrameOwnerElement& owner,
                          std::u16string name) override;
  void NavigateFromOwner(const GURL& url,
                         FetchReferrerPolicy referrer_policy,
                         bool replace_current_item) override;
  void Detach() override;
  NavigationRateLimiter& GetNavigationRateLimiter() override;
  void DidChangeIframeAttributes() override;
  void AddBlockedPopup() override;
  Frame* CreateNewWindow(const NewWindowParams& params) override;
  std::vector<Frame*> RelatedPages() override;
  bool OpenedByDom() const override;
  bool AllowsPopups() const override;
  uint64_t SessionStorageNamespace() const override;
  bool MayCloseWindow() override;
  void CloseSoon() override;
  void CommitXsltResult(std::u16string source,
                        const std::u16string& mime_type,
                        const std::optional<std::u16string>& encoding) override;
  void CommitJavaScriptUrlResult(std::u16string result) override;

 private:
  const cppgc::Persistent<Window> window_;
  std::u16string name_;
  NavigationRateLimiter navigation_rate_limiter_;
};

}  // namespace mitto

#endif  // MITTO_TEST_DOM_TEST_FRAME_H_
