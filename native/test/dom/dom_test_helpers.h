// What the tests that need a document share: a C++ heap for its nodes, and
// short ways to make one and to find an element in it.

#ifndef MITTO_TEST_DOM_DOM_TEST_HELPERS_H_
#define MITTO_TEST_DOM_DOM_TEST_HELPERS_H_

#include <memory>
#include <string_view>

#include "base/memory/raw_ptr.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace bindings {
class PerIsolateData;
}

class Document;
class Element;

// Enters a V8 isolate of its own, whose C++ heap holds what the test makes, in
// a Page of the features that Chrome has.
class TestIsolate {
 public:
  TestIsolate();
  TestIsolate(const TestIsolate&) = delete;
  TestIsolate& operator=(const TestIsolate&) = delete;
  ~TestIsolate();

 private:
  raw_ptr<v8::Isolate> isolate_;
  std::unique_ptr<bindings::PerIsolateData> data_;
};

// A document of HTML, which is in quirks mode unless `markup` begins with its
// doctype. No window shows it, as of one that a DOMParser makes, but its
// templates with a shadowrootmode attach their shadow roots.
class TestDocument {
 public:
  explicit TestDocument(std::u16string_view markup);
  TestDocument(const TestDocument&) = delete;
  TestDocument& operator=(const TestDocument&) = delete;
  ~TestDocument();

  Document& operator*() const { return *document_; }
  Document* operator->() const { return document_.Get(); }

  // The element with this id in the document, or in the shadow tree of the one
  // that `host` is the id of. It must be there.
  Element& ById(std::u16string_view id) const;
  Element& ById(std::u16string_view host, std::u16string_view id) const;

 private:
  // The isolate goes last, after everything on its heap.
  TestIsolate isolate_;
  const cppgc::Persistent<Document> document_;
};

// Makes or updates the user agent's shadow trees of each <details> and select
// in the document, and of a select's options and optgroups. Only a document
// with a window does so before it updates its boxes.
void UpdateUserAgentTrees(Document& document);

}  // namespace mitto

#endif  // MITTO_TEST_DOM_DOM_TEST_HELPERS_H_
