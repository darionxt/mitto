#include "mitto/test/layout/box_tree_for_test.h"

#include <stdint.h>
#include <string.h>

#include <memory>
#include <optional>

#include "base/check.h"
#include "base/check_op.h"
#include "base/memory/raw_ptr.h"
#include "base/no_destructor.h"
#include "base/numerics/safe_conversions.h"
#include "base/strings/strcat.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/html_names.h"
#include "mitto/dom/text.h"
#include "mitto/layout/layout_object_factory.h"
#include "mitto/layout/layout_text.h"
#include "third_party/icu/source/common/unicode/udata.h"
#include "third_party/icu/source/common/unicode/utypes.h"
#include "v8/include/libplatform/libplatform.h"
#include "v8/include/v8-array-buffer.h"
#include "v8/include/v8-cppgc.h"
#include "v8/include/v8-initialization.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-snapshot.h"

// The Page program's data, which the test links as the program does.
extern "C" {
extern const char mitto_icu_data[];
extern const char mitto_v8_snapshot[];
extern const uint64_t mitto_v8_snapshot_size;
}

namespace mitto {

namespace {

// V8 and an isolate with a heap for the DOM, entered for good.
class TestIsolate {
 public:
  TestIsolate() : platform_(v8::platform::NewDefaultPlatform()) {
    UErrorCode status = U_ZERO_ERROR;
    udata_setCommonData(mitto_icu_data, &status);
    CHECK(U_SUCCESS(status));
    snapshot_ = {mitto_v8_snapshot,
                 base::checked_cast<int>(mitto_v8_snapshot_size)};
    v8::V8::SetSnapshotDataBlob(&snapshot_);
    v8::V8::InitializePlatform(platform_.get());
    CHECK(v8::V8::Initialize());
    v8::Isolate::CreateParams params;
    params.array_buffer_allocator_shared =
        std::shared_ptr<v8::ArrayBuffer::Allocator>(
            v8::ArrayBuffer::Allocator::NewDefaultAllocator());
    params.cpp_heap =
        v8::CppHeap::Create(platform_.get(), v8::CppHeapCreateParams({}))
            .release();
    isolate_ = v8::Isolate::New(params);
    isolate_->Enter();
  }

 private:
  const std::unique_ptr<v8::Platform> platform_;
  v8::StartupData snapshot_;
  raw_ptr<v8::Isolate> isolate_;
};

void EnsureIsolate() {
  static base::NoDestructor<TestIsolate> isolate;
}

}  // namespace

BoxTreeForTest::BoxTreeForTest() {
  EnsureIsolate();
  document_ = Document::CreateHTML();
  view_ = bindings::MakeGarbageCollected<LayoutView>(*document_);
  view_->SetStyle(Style(EDisplay::kBlock, [](ComputedStyleBuilder& builder) {
    builder.SetPosition(EPosition::kAbsolute);
  }));
}

BoxTreeForTest::~BoxTreeForTest() = default;

// static
scoped_refptr<const ComputedStyle> BoxTreeForTest::Style(EDisplay display) {
  return Style(display, [](ComputedStyleBuilder&) {});
}

// static
scoped_refptr<const ComputedStyle> BoxTreeForTest::Style(EDisplay display,
                                                         StyleFunction set) {
  ComputedStyleBuilder builder(ComputedStyle::Initial());
  builder.SetDisplay(display);
  set(builder);
  return builder.BuildStyle();
}

Element& BoxTreeForTest::CreateElement(const std::u16string& name) {
  return *document_->CreateElement(html_names::kXhtmlNamespace, std::nullopt,
                                   name);
}

LayoutObject* BoxTreeForTest::Box(EDisplay display) {
  return Box(display, [](ComputedStyleBuilder&) {});
}

LayoutObject* BoxTreeForTest::Box(EDisplay display, StyleFunction set) {
  const scoped_refptr<const ComputedStyle> style = Style(display, set);
  LayoutObject* const box = CreateLayoutObject(CreateElement(u"div"), *style);
  CHECK(box);
  box->SetStyle(style);
  return box;
}

LayoutObject* BoxTreeForTest::Add(LayoutObject* parent, EDisplay display) {
  return Add(parent, display, [](ComputedStyleBuilder&) {});
}

LayoutObject* BoxTreeForTest::Add(LayoutObject* parent,
                                  EDisplay display,
                                  StyleFunction set) {
  LayoutObject* const box = Box(display, set);
  parent->AddChild(box);
  return box;
}

LayoutObject* BoxTreeForTest::Text(const std::u16string& data) {
  auto* const text = bindings::MakeGarbageCollected<LayoutText>(
      mitto::Text::Create(*document_, data), data);
  text->SetStyle(Style(EDisplay::kInline));
  return text;
}

LayoutObject* BoxTreeForTest::AddText(LayoutObject* parent,
                                      const std::u16string& data) {
  LayoutObject* const text = Text(data);
  parent->AddChild(text);
  return text;
}

std::string Dump(const LayoutObject& object) {
  std::string text = base::StrCat(
      {object.IsAnonymous() ? "*" : "",
       std::string_view(object.GetName()).substr(strlen("Layout"))});
  const char* separator = "(";
  for (const LayoutObject* child = object.SlowFirstChild(); child;
       child = child->NextSibling()) {
    CHECK_EQ(child->Parent(), &object);
    base::StrAppend(&text, {separator, Dump(*child)});
    separator = " ";
  }
  if (object.SlowFirstChild()) {
    text += ')';
  }
  return text;
}

void ClearMarks(LayoutObject& object) {
  for (LayoutObject* box = &object; box; box = box->NextInPreOrder(&object)) {
    box->ClearNeedsLayout();
    box->ClearIntrinsicLogicalWidthsDirty();
    box->ClearNeedsCollectInlines();
  }
}

}  // namespace mitto
