#include "mitto/dom/dom_parser.h"

#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/v8_dom_parser.h"
#include "mitto/dom/document.h"
#include "mitto/dom/fragment_parser.h"
#include "mitto/dom/html_document.h"
#include "mitto/dom/sanitizer.h"
#include "mitto/dom/trusted_html_parser_options.h"
#include "mitto/dom/window.h"
#include "mitto/dom/xml_document.h"

namespace mitto {

// static
DOMParser* DOMParser::Create() {
  return bindings::MakeGarbageCollected<DOMParser>(Window::Current());
}

DOMParser::DOMParser(Window& window) : window_(&window) {}

DOMParser::~DOMParser() = default;

const bindings::WrapperTypeInfo* DOMParser::GetWrapperTypeInfo() const {
  return &bindings::V8DOMParser::kWrapperTypeInfo;
}

void DOMParser::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(window_);
  bindings::ScriptWrappable::Trace(visitor);
}

Document* DOMParser::ParseFromString(
    const bindings::TrustedString& trusted_string,
    const std::u16string& type,
    bindings::ExceptionState& exception_state) {
  const std::u16string& string = trusted_string.value;
  // DocumentInit with the window's URL and the window as its execution
  // context, which gives the window's origin, and no frame: an HTML document,
  // or an XML document whose MIME type is the one given, which the parser
  // that the runtime-enabled features pick reads (document_parser.h).
  Document* document = nullptr;
  if (type == u"text/html") {
    document = HTMLDocument::Create();
  } else {
    document = XMLDocument::Create(type);
  }
  document->SetCreator(window_);
  const Document& creator = window_->GetDocument();
  document->SetUrl(creator.UrlForBinding());
  document->SetOrigin(creator.GetOrigin());
  document->SetAllowDeclarativeShadowRoots(false);
  document->SetContent(string);
  return document;
}

namespace {

// Blink's Document::parseHTMLInternal(), beside DOMParser's, which it
// follows: with no URL, so at about:blank, and the current window as its
// execution context, which gives that window's origin, and no frame.
Document* ParseHTMLInternal(
    const std::u16string& html,
    const std::optional<StreamingSanitizer>& sanitizer) {
  Window& window = Window::Current();
  Document* const document = HTMLDocument::Create();
  document->SetCreator(&window);
  document->SetOrigin(window.GetDocument().GetOrigin());
  document->SetAllowDeclarativeShadowRoots(true);
  document->SetContent(html, sanitizer ? &*sanitizer : nullptr);
  return document;
}

// Blink's parseHTMLUnsafe() and parseHTML(): the document of `html`, with the
// sanitizer that `options` give in `mode`, if any. Nothing once that threw.
Document* ParseHTMLWithOptions(const std::u16string& html,
                               SanitizerConfiguration::Mode mode,
                               const HtmlSettingOptions& options,
                               bindings::ExceptionState& exception_state) {
  const std::optional<StreamingSanitizer> sanitizer =
      CreateStreamingSanitizer(mode, options, exception_state);
  if (exception_state.HadException()) {
    return nullptr;
  }
  return ParseHTMLInternal(html, sanitizer);
}

}  // namespace

Document* Document::ParseHTMLUnsafe(const bindings::TrustedString& trusted_html,
                                    bindings::ExceptionState& exception_state) {
  const std::u16string& html = trusted_html.value;
  return ParseHTMLInternal(html, std::nullopt);
}

Document* Document::ParseHTMLUnsafe(
    const bindings::TrustedString& trusted_html,
    const bindings::ParseHTMLUnsafeOptions& options,
    bindings::ExceptionState& exception_state) {
  const std::u16string& html = trusted_html.value;
  return ParseHTMLWithOptions(html, SanitizerConfiguration::Mode::kUnsafe,
                              HtmlSettingOptions(options), exception_state);
}

Document* Document::ParseHTMLUnsafe(const bindings::TrustedString& trusted_html,
                                    TrustedHTMLParserOptions* options,
                                    bindings::ExceptionState& exception_state) {
  const std::u16string& html = trusted_html.value;
  return ParseHTMLWithOptions(html, SanitizerConfiguration::Mode::kUnsafe,
                              HtmlSettingOptions(*options), exception_state);
}

Document* Document::ParseHTML(const std::u16string& html,
                              const bindings::SetHTMLOptions& options,
                              bindings::ExceptionState& exception_state) {
  return ParseHTMLWithOptions(html, SanitizerConfiguration::Mode::kSafe,
                              HtmlSettingOptions(options), exception_state);
}

}  // namespace mitto
