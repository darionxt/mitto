// A document whose elements have computed styles, for the tests of them.

#ifndef MITTO_TEST_DOM_STYLED_DOCUMENT_H_
#define MITTO_TEST_DOM_STYLED_DOCUMENT_H_

#include <string>
#include <string_view>

#include "mitto/test/dom/dom_test_helpers.h"

namespace mitto {

class ComputedStyle;
class Document;
class Element;
class StyleEngine;

// The page that shows a StyledDocument.
struct StyledDocumentOptions {
  double scale = 1;
  bool prefers_dark = false;
  std::string contrast_theme = "none";
  // As in sec-ch-ua-platform-version: Windows 11's.
  std::string platform_version = "19.0.0";
};

// A document of HTML in a page of 800 by 600 pixels, in quirks mode unless
// `markup` begins with its doctype.
class StyledDocument {
 public:
  explicit StyledDocument(std::u16string_view markup,
                          const StyledDocumentOptions& options = {});
  StyledDocument(const StyledDocument&) = delete;
  StyledDocument& operator=(const StyledDocument&) = delete;
  ~StyledDocument();

  Document& operator*() const { return *document_; }
  Document* operator->() const { return &*document_; }

  StyleEngine& Engine() const;

  // The element with this id in the document, or in the shadow tree of the one
  // that `host` is the id of. It must be there.
  Element& ById(std::u16string_view id) const;
  Element& ById(std::u16string_view host, std::u16string_view id) const;

  // The element's style as it is now, with a box or without. It must have one.
  // The element keeps it until the next.
  const ComputedStyle& StyleOf(Element& element) const;
  const ComputedStyle& StyleOf(std::u16string_view id) const;
  const ComputedStyle& RootStyle() const;

 private:
  const TestDocument document_;
};

// What `style` has for the properties of `expected`, such as
// "width: 1px; height: 2px". One that is not parsed yet has what is expected.
std::string ValuesOf(const ComputedStyle& style, std::string_view expected);

}  // namespace mitto

#endif  // MITTO_TEST_DOM_STYLED_DOCUMENT_H_
