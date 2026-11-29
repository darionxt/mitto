// Feeds any XPath expression to the parser that a page's document.evaluate()
// runs, and evaluates what parses over two documents, on V8's C++ heap as the
// Page program has it.
//
// The first byte says how. Its lowest bit picks an XML document, which the
// libxml2 reader builds from markup with namespaces, attributes, text, CDATA,
// comments and processing instructions, or an HTML document of HTML, SVG and
// MathML elements and one of no namespace. The next two bits pick the context
// node: the document, its root element, the first attribute of the first
// element that has one, or the first text node. The high five
// bits pick the result type, which is read as its type allows. The rest is the
// expression, in UTF-8. No resolver is given, so a prefix fails to resolve.

#include <stddef.h>
#include <stdint.h>

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>

#include "base/check.h"
#include "base/compiler_specific.h"
#include "base/containers/span.h"
#include "base/no_destructor.h"
#include "base/numerics/safe_conversions.h"
#include "base/strings/string_view_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/dom/attr.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_names.h"
#include "mitto/dom/html_tree_builder.h"
#include "mitto/dom/libxml_tree_builder.h"
#include "mitto/dom/node.h"
#include "mitto/dom/text.h"
#include "mitto/dom/xml_document.h"
#include "mitto/dom/xpath_expression.h"
#include "mitto/dom/xpath_result.h"
#include "third_party/icu/source/common/unicode/udata.h"
#include "third_party/icu/source/common/unicode/utypes.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/libplatform/libplatform.h"
#include "v8/include/v8-array-buffer.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-cppgc.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-initialization.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-snapshot.h"

// The Page program's data, which the fuzzer links as the program does.
extern "C" {
extern const char mitto_icu_data[];
extern const char mitto_v8_snapshot[];
extern const uint64_t mitto_v8_snapshot_size;
}

namespace {

using mitto::Document;
using mitto::Element;
using mitto::Node;

constexpr char16_t kXmlMarkup[] =
    u"<?xml version=\"1.0\"?><?top data?><r xmlns:a=\"urn:a\" id=\"r\" "
    u"xml:lang=\"en-US\"><a:i a:n=\"1\" n=\"2\">one<!--c--><?p x?>"
    u"<![CDATA[cd]]></a:i><i id=\"i\">  2.5 </i><d xmlns=\"urn:d\"><e/></d>"
    u"<i>x<i>y</i>z</i></r>";

// Builds the XML document with the libxml2 reader, as a page's DOMParser
// does.
Document* MakeXmlDocument() {
  Document* const document = mitto::XMLDocument::Create(u"application/xml");
  const cppgc::Persistent<mitto::HtmlTreeBuilderReferences> references(
      mitto::bindings::MakeGarbageCollected<mitto::HtmlTreeBuilderReferences>(
          *document));
  mitto::LibxmlTreeBuilder reader(*references,
                                  /*scripts_already_started=*/true);
  reader.Append(u"");
  reader.Append(kXmlMarkup);
  CHECK(!reader.Pump());
  reader.Finish();
  CHECK(!reader.Pump());
  reader.End();
  return document;
}

Element* AppendElement(Document& document,
                       Node& parent,
                       const std::optional<std::u16string>& namespace_uri,
                       const std::u16string& name) {
  Element* const element =
      document.CreateElement(namespace_uri, std::nullopt, name);
  parent.ParserAppendChild(element);
  return element;
}

// An HTML document whose elements are of each namespace that HTML's names
// treat apart.
Document* MakeHtmlDocument() {
  Document* const document = Document::CreateHTML();
  const std::u16string xhtml(mitto::html_names::kXhtmlNamespace);
  Element* const html = AppendElement(*document, *document, xhtml, u"html");
  Element* const body = AppendElement(*document, *html, xhtml, u"body");
  Element* const div = AppendElement(*document, *body, xhtml, u"div");
  div->SetAttributeWithoutValidation(u"id", u"d");
  div->SetAttributeWithoutValidation(u"title", u"T");
  div->ParserAppendChild(document->CreateTextNode(u"text"));
  Element* const svg =
      AppendElement(*document, *body,
                    std::u16string(mitto::html_names::kSvgNamespace), u"svg");
  AppendElement(*document, *svg,
                std::u16string(mitto::html_names::kSvgNamespace),
                u"foreignObject");
  AppendElement(*document, *body,
                std::u16string(mitto::html_names::kMathMlNamespace), u"math");
  AppendElement(*document, *body, std::nullopt, u"Plain")
      ->SetAttributeWithoutValidation(u"Bar", u"1");
  return document;
}

// The node of the document that `kind` picks as the context.
Node* ContextNode(Document& document, int kind) {
  Element* const element = document.DocumentElement();
  switch (kind) {
    case 0:
      return &document;
    case 1:
      return element;
    case 2:
      // The first attribute of the first element that has one.
      for (Node* node = element; node; node = node->NextInTree(nullptr)) {
        if (node->IsElementNode() &&
            static_cast<Element*>(node)->HasAttributes()) {
          auto* const with_attributes = static_cast<Element*>(node);
          return with_attributes->EnsureAttr(
              with_attributes->attributes().front().name);
        }
      }
      return element;
    default: {
      for (Node* node = element; node; node = node->NextInTree(nullptr)) {
        if (node->IsTextNode()) {
          return node;
        }
      }
      return element;
    }
  }
}

// Reads `result` as its type allows, so that each of its getters runs.
void Read(mitto::XPathResult& result, v8::Isolate* isolate) {
  mitto::bindings::ExceptionState exception_state(isolate);
  const v8::TryCatch try_catch(isolate);
  switch (result.ResultType()) {
    case mitto::XPathResult::kNumberType:
      std::ignore = result.NumberValue(exception_state);
      return;
    case mitto::XPathResult::kStringType:
      std::ignore = result.StringValue(exception_state);
      return;
    case mitto::XPathResult::kBooleanType:
      std::ignore = result.BooleanValue(exception_state);
      return;
    case mitto::XPathResult::kUnorderedNodeIteratorType:
    case mitto::XPathResult::kOrderedNodeIteratorType:
      while (result.IterateNext(exception_state)) {
      }
      return;
    case mitto::XPathResult::kUnorderedNodeSnapshotType:
    case mitto::XPathResult::kOrderedNodeSnapshotType: {
      const uint32_t length = result.SnapshotLength(exception_state);
      for (uint32_t i = 0; i < length; ++i) {
        CHECK(result.SnapshotItem(i, exception_state));
      }
      return;
    }
    default:
      std::ignore = result.SingleNodeValue(exception_state);
      return;
  }
}

// Sets V8 up once, as the test program does, for every input, with a context
// for the DOMExceptions that a failed parse or evaluation throws.
void InitializeV8() {
  [[maybe_unused]] static const bool initialized = [] {
    UErrorCode status = U_ZERO_ERROR;
    udata_setCommonData(mitto_icu_data, &status);
    CHECK(U_SUCCESS(status));
    static v8::StartupData snapshot = {
        mitto_v8_snapshot, base::checked_cast<int>(mitto_v8_snapshot_size)};
    v8::V8::SetSnapshotDataBlob(&snapshot);
    // V8 keeps the platform for as long as the process runs.
    v8::Platform* const platform = v8::platform::NewDefaultPlatform().release();
    v8::V8::InitializePlatform(platform);
    CHECK(v8::V8::Initialize());
    v8::Isolate::CreateParams params;
    params.array_buffer_allocator_shared =
        std::shared_ptr<v8::ArrayBuffer::Allocator>(
            v8::ArrayBuffer::Allocator::NewDefaultAllocator());
    params.cpp_heap =
        v8::CppHeap::Create(platform, v8::CppHeapCreateParams({})).release();
    v8::Isolate* const isolate = v8::Isolate::New(params);
    isolate->Enter();
    static v8::HandleScope handle_scope(isolate);
    v8::Context::New(isolate)->Enter();
    static const std::unique_ptr<mitto::bindings::PerIsolateData> data =
        mitto::bindings::PerIsolateData::Create(
            isolate, mitto::bindings::RuntimeFeatureSet::Stable());
    data->SetDOMExceptionHooks(
        {.create = [](v8::Isolate* isolate, std::string_view name,
                      std::string_view message) -> v8::Local<v8::Value> {
          return v8::Exception::Error(
              mitto::bindings::ToV8StringFromUtf8(isolate, message));
        }});
    return true;
  }();
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  InitializeV8();
  static base::NoDestructor<cppgc::Persistent<Document>> xml_document(
      MakeXmlDocument());
  static base::NoDestructor<cppgc::Persistent<Document>> html_document(
      MakeHtmlDocument());
  // SAFETY: libFuzzer says `data` holds `size` bytes.
  base::span<const uint8_t> bytes = UNSAFE_BUFFERS(base::span(data, size));
  if (bytes.empty()) {
    return 0;
  }
  const uint8_t how = bytes.take_first_elem();
  const std::u16string expression =
      base::UTF8ToUTF16(base::as_string_view(bytes));
  Document& document = (how & 1) ? **html_document : **xml_document;
  Node* const context = ContextNode(document, (how >> 1) & 3);
  const uint16_t type = how >> 3;

  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  // Nothing else collects what earlier inputs left, parsed or not, since no
  // script runs to allocate on the heap.
  static int runs = 0;
  if (++runs % 256 == 0) {
    isolate->LowMemoryNotification();
  }
  // The handles that an input's errors make go with it.
  const v8::HandleScope handle_scope(isolate);
  const v8::TryCatch try_catch(isolate);
  mitto::bindings::ExceptionState exception_state(isolate);
  const cppgc::Persistent<mitto::XPathExpression> parsed(
      mitto::XPathExpression::CreateExpression(
          expression, v8::Local<v8::Object>(), exception_state));
  if (!parsed) {
    CHECK(exception_state.HadException());
    return 0;
  }
  const cppgc::Persistent<mitto::XPathResult> result(parsed->Evaluate(
      context, type, v8::Local<v8::Object>(), exception_state));
  if (result) {
    Read(*result, isolate);
  }
  return 0;
}
