#include "mitto/test/dom/test_frame.h"

#include <stddef.h>
#include <stdint.h>

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/check.h"
#include "mitto/dom/document.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/window.h"

namespace mitto {

TestFrame::TestFrame(Document& document) : window_(document.DefaultView()) {
  CHECK(window_);
  window_->SetFrame(this);
}

TestFrame::~TestFrame() {
  window_->SetFrame(nullptr);
}

Window* TestFrame::DomWindow() const {
  return window_.Get();
}

Frame* TestFrame::Parent() const {
  return nullptr;
}

size_t TestFrame::ChildCount() const {
  return 0;
}

Frame* TestFrame::ChildAt(size_t index) const {
  return nullptr;
}

HTMLFrameOwnerElement* TestFrame::Owner() const {
  return nullptr;
}

const std::u16string& TestFrame::Name() const {
  return name_;
}

void TestFrame::SetName(std::u16string name) {
  name_ = std::move(name);
}

bool TestFrame::IsLoading() const {
  return false;
}

Frame* TestFrame::CreateChildFrame(HTMLFrameOwnerElement& owner,
                                   std::u16string name) {
  return nullptr;
}

void TestFrame::NavigateFromOwner(const GURL& url,
                                  FetchReferrerPolicy referrer_policy,
                                  bool replace_current_item) {}

void TestFrame::Detach() {}

NavigationRateLimiter& TestFrame::GetNavigationRateLimiter() {
  return navigation_rate_limiter_;
}

void TestFrame::DidChangeIframeAttributes() {}

void TestFrame::AddBlockedPopup() {}

Frame* TestFrame::CreateNewWindow(const NewWindowParams& params) {
  return nullptr;
}

std::vector<Frame*> TestFrame::RelatedPages() {
  return {};
}

bool TestFrame::OpenedByDom() const {
  return false;
}

bool TestFrame::AllowsPopups() const {
  return false;
}

uint64_t TestFrame::SessionStorageNamespace() const {
  return 0;
}

bool TestFrame::MayCloseWindow() {
  return false;
}

void TestFrame::CloseSoon() {}

void TestFrame::CommitXsltResult(
    std::u16string source,
    const std::u16string& mime_type,
    const std::optional<std::u16string>& encoding) {}

void TestFrame::CommitJavaScriptUrlResult(std::u16string result) {}

}  // namespace mitto
