#include "mitto/test/dom/dom_test_helpers.h"

#include <stdint.h>

#include <memory>
#include <string>

#include "base/check.h"
#include "base/numerics/safe_conversions.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_option_element.h"
#include "mitto/dom/html_select_element.h"
#include "mitto/dom/html_tree_builder.h"
#include "mitto/dom/node.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/window.h"
#include "third_party/icu/source/common/unicode/udata.h"
#include "third_party/icu/source/common/unicode/uloc.h"
#include "third_party/icu/source/common/unicode/utypes.h"
#include "v8/include/libplatform/libplatform.h"
#include "v8/include/v8-array-buffer.h"
#include "v8/include/v8-cppgc.h"
#include "v8/include/v8-initialization.h"
#include "v8/include/v8-snapshot.h"

// The Page program's data, which the test links as the program does.
extern "C" {
extern const char mitto_icu_data[];
extern const char mitto_v8_snapshot[];
extern const uint64_t mitto_v8_snapshot_size;
}

namespace mitto {

namespace {

// Starts ICU and V8 for the whole process, the first time.
v8::Platform& Platform() {
  static v8::Platform* const platform = [] {
    UErrorCode status = U_ZERO_ERROR;
    udata_setCommonData(mitto_icu_data, &status);
    CHECK(U_SUCCESS(status));
    // As the Page program sets its Persona's: that of a Host without one,
    // en_US_POSIX, tells an upper case letter from a lower case one.
    uloc_setDefault("en_US", &status);
    CHECK(U_SUCCESS(status));
    static v8::StartupData snapshot = {
        mitto_v8_snapshot, base::checked_cast<int>(mitto_v8_snapshot_size)};
    v8::V8::SetSnapshotDataBlob(&snapshot);
    v8::Platform* const result = v8::platform::NewDefaultPlatform().release();
    v8::V8::InitializePlatform(result);
    CHECK(v8::V8::Initialize());
    return result;
  }();
  return *platform;
}

void UpdateUserAgentTreesIn(Node& parent) {
  for (Node* child = parent.FirstChild(); child; child = child->NextSibling()) {
    if (!child->IsElementNode()) {
      continue;
    }
    auto& element = static_cast<Element&>(*child);
    bool has_tree = element.HasHTMLTagName(u"select") ||
                    element.HasHTMLTagName(u"optgroup") ||
                    element.HasHTMLTagName(u"details");
    if (element.HasHTMLTagName(u"option")) {
      const HTMLSelectElement* const select =
          static_cast<HTMLOptionElement&>(element).OwnerSelectElement();
      // HTMLOptionElement::ScheduleShadowTreeUpdate().
      has_tree =
          !select || !select->UsesMenuList() || element.FirstElementChild();
    }
    if (has_tree) {
      element.UpdateUserAgentShadowTree();
    }
    UpdateUserAgentTreesIn(element);
  }
}

}  // namespace

TestIsolate::TestIsolate() {
  v8::Platform& platform = Platform();
  v8::Isolate::CreateParams params;
  params.array_buffer_allocator_shared =
      std::shared_ptr<v8::ArrayBuffer::Allocator>(
          v8::ArrayBuffer::Allocator::NewDefaultAllocator());
  params.cpp_heap =
      v8::CppHeap::Create(&platform, v8::CppHeapCreateParams({})).release();
  isolate_ = v8::Isolate::New(params);
  isolate_->Enter();
  data_ = bindings::PerIsolateData::Create(
      isolate_, bindings::RuntimeFeatureSet::Stable());
}

TestIsolate::~TestIsolate() {
  data_.reset();
  isolate_->Exit();
  isolate_.ExtractAsDangling()->Dispose();
}

TestDocument::TestDocument(std::u16string_view markup)
    : document_(Document::CreateHTML()) {
  // Its style elements ask the window that made it for its policies.
  Window* const window = Window::Create();
  window->SetDocument(Document::CreateHTML());
  document_->SetCreator(window);
  ParseHtmlDocument(*document_, markup);
}

TestDocument::~TestDocument() = default;

Element& TestDocument::ById(std::u16string_view id) const {
  Element* const element = document_->GetElementById(std::u16string(id));
  CHECK(element);
  return *element;
}

Element& TestDocument::ById(std::u16string_view host,
                            std::u16string_view id) const {
  const ShadowRoot* const shadow_root = ById(host).GetShadowRoot();
  CHECK(shadow_root);
  Element* const element = shadow_root->GetElementById(std::u16string(id));
  CHECK(element);
  return *element;
}

void UpdateUserAgentTrees(Document& document) {
  UpdateUserAgentTreesIn(document);
}

}  // namespace mitto
