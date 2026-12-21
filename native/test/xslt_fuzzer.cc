// Feeds any style sheet and source to the code that drives libxslt, as a page
// gives them to XSLTProcessor: the sheet parsed and compiled as XSLStyleSheet
// does it, then applied to the source as a transform applies it, with Blink's
// extension function, sort, security preferences and writer of the result.
// The sheet's object lives on V8's C++ heap as the Page program has it.
//
// The first byte says how. Its lowest bit takes the html method for a sheet
// that names none, as transformToFragment() into an HTML document does, and
// the next gives the transform a parameter. The rest is the sheet, a NUL, and
// the source, in UTF-8.

#include <stddef.h>
#include <stdint.h>

#include <libxml/tree.h>
#include <libxslt/documents.h>
#include <libxslt/xsltInternals.h>

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "base/check.h"
#include "base/compiler_specific.h"
#include "base/containers/span.h"
#include "base/numerics/safe_conversions.h"
#include "base/strings/string_view_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/libxml_tree_builder.h"
#include "mitto/dom/xml_document_parser_scope.h"
#include "mitto/dom/xsl_style_sheet.h"
#include "mitto/dom/xslt_processor.h"
#include "third_party/icu/source/common/unicode/udata.h"
#include "third_party/icu/source/common/unicode/utypes.h"
#include "url/gurl.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/libplatform/libplatform.h"
#include "v8/include/v8-array-buffer.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-cppgc.h"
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

// What libxslt loads for xsl:import, xsl:include and document(): nothing, as
// a Page loads nothing for them yet.
xmlDocPtr LoadNothing(const xmlChar*, xmlDictPtr, int, void*, xsltLoadType) {
  return nullptr;
}

// Sets V8 up once, as the Page program does, for every input: the sheet's
// object lives on its C++ heap, and the sort's collation reads ICU's data.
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
    return true;
  }();
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  InitializeV8();
  // SAFETY: libFuzzer says `data` holds `size` bytes.
  base::span<const uint8_t> bytes = UNSAFE_BUFFERS(base::span(data, size));
  if (bytes.empty()) {
    return 0;
  }
  const uint8_t how = bytes.take_first_elem();
  const std::string_view input = base::as_string_view(bytes);
  const size_t separator = input.find('\0');
  const std::u16string sheet_markup =
      base::UTF8ToUTF16(input.substr(0, separator));
  const std::u16string source_markup = base::UTF8ToUTF16(
      separator == std::string_view::npos ? std::string_view("<r/>")
                                          : input.substr(separator + 1));
  std::map<std::u16string, std::u16string> parameters;
  if (how & 2) {
    parameters[u"p"] = u"it's \"quoted\"";
  }

  mitto::EnsureLibxmlInitialized();
  // As a transform of XSLTProcessor's: what libxml2 says goes nowhere, and
  // libxslt loads nothing.
  const mitto::XmlDocumentParserScope scope(
      nullptr, mitto::XSLTProcessor::GenericErrorFunc, nullptr, nullptr);
  xsltSetLoaderFunc(LoadNothing);
  const GURL sheet_url("https://example.test/sheet.xsl");
  const cppgc::Persistent<mitto::XSLStyleSheet> sheet(
      mitto::bindings::MakeGarbageCollected<mitto::XSLStyleSheet>(
          nullptr, nullptr, sheet_url.spec(), sheet_url));
  if (sheet->ParseString(sheet_markup)) {
    if (xsltStylesheetPtr const compiled = sheet->CompileStyleSheet()) {
      sheet->ClearDocuments();
      if (xmlDocPtr const source = mitto::XmlDocPtrForString(
              nullptr, source_markup, "https://example.test/source.xml")) {
        std::u16string mime_type = (how & 1) ? u"text/html" : u"";
        std::u16string result;
        std::optional<std::u16string> encoding;
        if (mitto::ApplyXslt(compiled, source, parameters, mime_type, result,
                             encoding) &&
            mime_type == u"text/plain") {
          mitto::TextAsXhtmlDocument(std::move(result));
        }
        xmlFreeDoc(source);
      }
      xsltFreeStylesheet(compiled);
    }
  }
  xsltSetLoaderFunc(nullptr);

  // Nothing else collects the sheets of earlier inputs, since no script runs
  // to allocate on the heap.
  static int runs = 0;
  if (++runs % 256 == 0) {
    v8::Isolate::GetCurrent()->LowMemoryNotification();
  }
  return 0;
}
