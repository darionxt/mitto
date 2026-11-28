// XSLTProcessor, as Blink runs it on libxslt: importStylesheet() keeps a node,
// whose markup each transform parses and compiles again; transformToDocument()
// makes a document of no window, whose scripts never run, and
// transformToFragment() a fragment of the output document, whose HTML scripts
// run once they are connected. Parameters are strings keyed by their local
// name alone. Every failure gives null, and the errors of the style sheet's
// parse go to the console of its owner document's frame.
//
// libxslt is set up as Blink sets it: writes forbidden, EXSLT's node-set(),
// xsl:sort by ICU's collation, twice libxslt's limit of variables, and a
// result written as UTF-8 without an XML declaration, whatever xsl:output
// says.
//
// A transform loads nothing yet: xsl:import, xsl:include and document() of a
// URL fail, as they do from a document of no frame (a Known Gap,
// docs/runtime.md). Nor does the Page report the deprecation to a
// ReportingObserver or to DevTools, which it lacks.
//
// Upstream: third_party/blink/renderer/core/xml/xslt_processor.h
// Upstream: third_party/blink/renderer/core/xml/xslt_processor.cc
// Upstream: third_party/blink/renderer/core/xml/xslt_processor_libxslt.cc
// Upstream: third_party/blink/renderer/core/editing/serializers/serialization.cc

#ifndef MITTO_DOM_XSLT_PROCESSOR_H_
#define MITTO_DOM_XSLT_PROCESSOR_H_

#include <libxml/tree.h>
#include <libxml/xmlerror.h>
#include <libxslt/xsltInternals.h>

#include <map>
#include <optional>
#include <string>

#include "base/compiler_specific.h"
#include "mitto/bindings/script_wrappable.h"
#include "v8/include/cppgc/member.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class Document;
class DocumentFragment;
class Node;
class Window;
class XSLStyleSheet;

// The heart of a transform, on trees of libxml2's own, which the fuzz target
// xslt_fuzzer drives too: `sheet`, compiled, applied to `source` with
// `parameters`, as Blink's TransformToString() applies it once it has both,
// and the result written as text. `mime_type` comes in as the method for a
// sheet that names none, "text/html" for HTML, and goes out as the result's,
// with the encoding that xsl:output names, if any. Returns false on any
// failure. The caller sets libxslt's loader and frees both trees.
bool ApplyXslt(xsltStylesheetPtr sheet,
               xmlDocPtr source,
               const std::map<std::u16string, std::u16string>& parameters,
               std::u16string& mime_type,
               std::u16string& result,
               std::optional<std::u16string>& encoding);

// A text result as a well-formed XHTML document with the text in a <pre>, as
// Blink makes a document of one.
std::u16string TextAsXhtmlDocument(std::u16string text);

class XSLTProcessor final : public bindings::ScriptWrappable {
 public:
  // A processor of the current window's document, which Blink's
  // CallWith=Document gives, with Chrome's warning of the deprecation in the
  // window's console, once for its page.
  static XSLTProcessor* Create(bindings::ExceptionState& exception_state);

  explicit XSLTProcessor(Document& document);
  ~XSLTProcessor() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  void ImportStylesheet(Node* style) { stylesheet_root_node_ = style; }
  DocumentFragment* TransformToFragment(Node* source, Document* output);
  Document* TransformToDocument(Node* source);
  void SetParameter(const std::optional<std::u16string>& namespace_uri,
                    const std::u16string& local_name,
                    const std::u16string& value);
  std::optional<std::u16string> GetParameter(
      const std::optional<std::u16string>& namespace_uri,
      const std::u16string& local_name) const;
  void RemoveParameter(const std::optional<std::u16string>& namespace_uri,
                       const std::u16string& local_name);
  void ClearParameters() { parameters_.clear(); }
  void Reset();

  // libxml2's error functions for a style sheet's parse: the generic one,
  // which drops what it gets, and the structured one, which puts each error in
  // the console of `user_data`, a Window or null, as ConsoleOf() gives it.
  PRINTF_FORMAT(2, 3)
  static void GenericErrorFunc(void* user_data, const char* message, ...);
  static void ParseErrorFunc(void* user_data, const xmlError* error);
  // The window whose console takes the errors of a parse for `document`: its
  // window while it is its frame's, as Blink's FrameConsole is, else null.
  static Window* ConsoleOf(Document* document);

 private:
  // Transforms `source`, as Blink's TransformToString(): the result's text, its
  // MIME type, "text/html", "text/plain" or "application/xml", and the
  // encoding that xsl:output names, if any. `mime_type` comes in as the method
  // to take when the sheet names none: "text/html" for HTML. Returns false on
  // any failure.
  bool TransformToString(Node& source,
                         std::u16string& mime_type,
                         std::u16string& result,
                         std::optional<std::u16string>& encoding);
  // A document of no window made from a transform's result, as Blink's
  // CreateDocumentFromSource() makes one with no frame.
  Document* CreateDocumentFromSource(
      std::u16string source,
      const std::optional<std::u16string>& encoding,
      const std::u16string& mime_type,
      Node& source_node);

  cppgc::Member<XSLStyleSheet> stylesheet_;
  cppgc::Member<Node> stylesheet_root_node_;
  const cppgc::Member<Document> document_;
  std::map<std::u16string, std::u16string> parameters_;
};

}  // namespace mitto

#endif  // MITTO_DOM_XSLT_PROCESSOR_H_
