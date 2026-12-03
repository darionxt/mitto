// The script element, which its ScriptLoader prepares as the HTML Standard
// has it, once the parser reaches its end tag, or once the DOM connects it,
// gives it children or a src.
//
// Upstream: third_party/blink/renderer/core/html/html_script_element.h
// Upstream: third_party/blink/renderer/core/html/html_script_element.cc

#ifndef MITTO_DOM_HTML_SCRIPT_ELEMENT_H_
#define MITTO_DOM_HTML_SCRIPT_ELEMENT_H_

#include <stdint.h>

#include <optional>
#include <string>
#include <string_view>

#include "base/memory/raw_ptr.h"
#include "mitto/bindings/trusted_string.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/script_element_base.h"
#include "v8/include/cppgc/member.h"

namespace mitto {

class ScriptLoader;

class HTMLScriptElement final : public HTMLElement, public ScriptElementBase {
 public:
  static HTMLScriptElement* Create(Document& document);

  explicit HTMLScriptElement(Document& document);
  ~HTMLScriptElement() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  std::u16string Src() const;
  void SetSrc(const bindings::TrustedString& src,
              bindings::ExceptionState& exception_state);
  bool Async() const;
  void SetAsync(bool async);
  std::u16string Text() const { return ChildTextContent(); }
  void SetText(const bindings::TrustedString& text,
               bindings::ExceptionState& exception_state);
  std::optional<std::u16string> ScriptTextContentForBinding() const;
  void SetScriptTextContentForBinding(
      const std::optional<bindings::TrustedString>& value,
      bindings::ExceptionState& exception_state);
  // HTMLScriptElement.supports(): the script types Chrome runs.
  static bool Supports(const std::u16string& type);

  // What the parser tells a script element before it inserts it, as Blink's
  // CreateElementFlags and ScriptLoader keep it.
  //
  // The script is parser-inserted, with `parser_document` as its parser
  // document and no force async.
  void SetCreatedByParser(Document& parser_document);
  // Blink's FinishParsingChildren(): the parser's end tag gives the
  // [[ScriptText]] slot the text, unless something other than the parser has
  // changed the children since.
  void FinishParsingChildren();
  // The script never runs: one that the fragment parser makes, or a copy of
  // one that has run.
  void SetAlreadyStarted();
  // Where the script's text starts in its document, a zero-based line and
  // column, as Blink's TextPosition: the offsets of an inline script's
  // errors.
  void SetStartPosition(int line, int column);

  // ScriptElementBase's.
  Element& AsElement() override;
  const Element& AsElement() const override;
  ScriptLoader& Loader() const override;
  std::optional<std::u16string> SourceAttributeValue() const override;
  std::optional<std::u16string> TypeAttributeValue() const override;
  std::optional<std::u16string> LanguageAttributeValue() const override;
  std::optional<std::u16string> EventAttributeValue() const override;
  std::optional<std::u16string> ForAttributeValue() const override;
  std::optional<std::u16string> CharsetAttributeValue() const override;
  std::optional<std::u16string> IntegrityAttributeValue() const override;
  std::optional<std::u16string> CrossOriginAttributeValue() const override;
  std::optional<std::u16string> ReferrerPolicyAttributeValue() const override;
  std::optional<std::u16string> FetchPriorityAttributeValue() const override;
  bool AsyncAttributeValue() const override;
  bool DeferAttributeValue() const override;
  bool NomoduleAttributeValue() const override;
  // HTMLScriptElement::IsPotentiallyRenderBlocking(): blocking="render", or a
  // classic script that the parser inserted without async or defer.
  bool IsPotentiallyRenderBlocking() const override;
  bool ChildTextIsScriptText(const std::u16string& child_text) const override;
  void ReleaseScriptText() override;
  // Gives [[ScriptText]] `text`, a copy of it where a policy requires
  // Trusted Types and the script has not started.
  void SetScriptText(const std::u16string& text);
  std::string_view InterfaceName() const override;
  int StartLine() const override;
  int StartColumn() const override;
  void DispatchLoadEvent() override;
  void DispatchErrorEvent() override;

  // Node's.
  InsertionNotificationRequest InsertedInto(Node& insertion_point) override;
  // A script that leaves its tree no longer blocks its document's rendering.
  void RemovedFrom(Node& insertion_point) override;
  void DidNotifySubtreeInsertionsToDocument() override;
  void ChildrenChanged(ChildrenChangeType type,
                       Node& child,
                       bool by_parser) override;
  // Element's.
  void AttributeChanged(const QualifiedName& name,
                        const std::u16string* old_value,
                        const std::u16string* new_value) override;

 protected:
  Node* CloneWithoutChildren(Document& document) const override;

 private:
  // Replaces the children with a text of `text`, as Blink's setTextContent()
  // does once Trusted Types passed it.
  void SetTextContent(const std::u16string& text);

  cppgc::Member<ScriptLoader> loader_;
  // [[ScriptText]], kept while a policy requires Trusted Types as it is set;
  // otherwise whether the children still hold it, and whether it is empty.
  std::optional<std::u16string> script_text_;
  bool child_text_is_script_text_ = true;
  bool script_text_is_empty_ = true;
  // Counts the writes of the slot, so that a setter knows whether a nested one
  // wrote it last.
  uint64_t script_text_generation_ = 0;
  bool children_changed_by_api_ = false;
  // The text that a setter of a TrustedScript gives the children while it
  // replaces them, as long as no setter that a callback runs meanwhile writes
  // the slot, which the generation it wrote tells.
  raw_ptr<const std::u16string> approved_script_text_ = nullptr;
  uint64_t approved_generation_ = 0;
  int start_line_ = 0;
  int start_column_ = 0;
};

}  // namespace mitto

#endif  // MITTO_DOM_HTML_SCRIPT_ELEMENT_H_
