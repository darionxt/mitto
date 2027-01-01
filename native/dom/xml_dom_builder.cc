// Copyright (C) 2000 Peter Kelly (pmk@post.com)
// Copyright (C) 2005, 2006, 2008, 2014 Apple Inc. All rights reserved.
// Copyright (C) 2006 Alexey Proskuryakov (ap@webkit.org)
// Copyright (C) 2007 Samuel Weinig (sam@webkit.org)
// Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2008 Holger Hans Peter Freyther
// Copyright (C) 2008 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2025 The Chromium Authors
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.

#include "mitto/dom/xml_dom_builder.h"

#include <optional>
#include <utility>

#include "base/check.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/dom/cdata_section.h"
#include "mitto/dom/comment.h"
#include "mitto/dom/custom_element_definition.h"
#include "mitto/dom/custom_element_reactions.h"
#include "mitto/dom/custom_element_registry.h"
#include "mitto/dom/document.h"
#include "mitto/dom/document_fragment.h"
#include "mitto/dom/document_type.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_elements.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/html_link_element.h"
#include "mitto/dom/html_names.h"
#include "mitto/dom/html_script_element.h"
#include "mitto/dom/html_template_element.h"
#include "mitto/dom/html_tree_builder.h"
#include "mitto/dom/processing_instruction.h"
#include "mitto/dom/qualified_name.h"
#include "mitto/dom/style_element.h"
#include "mitto/dom/svg_elements.h"
#include "mitto/dom/text.h"
#include "mitto/dom/xml_tree_viewer.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-microtask-queue.h"

namespace mitto {

bool IsCapAlertNamespace(std::u16string_view uri) {
  static constexpr std::u16string_view kCapNamespace =
      u"urn:oasis:names:tc:emergency:cap";
  return uri == kCapNamespace ||
         (uri.starts_with(kCapNamespace) &&
          uri.substr(kCapNamespace.size()).starts_with(u':'));
}

namespace {

// HTMLConstructionSite's limit is 512; Blink's XML parsers' is this.
constexpr size_t kMaxXmlTreeDepth = 5000;

bool IsHtmlScript(const Element& element) {
  return element.HasHTMLTagName(u"script");
}

bool IsSvgScript(const Element& element) {
  return element.NamespaceURI() == html_names::kSvgNamespace &&
         element.LocalName() == u"script";
}

// Gives up a fragment's parse with an error that the call that parses it
// throws, as Blink's PassThroughException rethrows it, or one that a
// document's parse ignores.
void RethrowInFragment(v8::TryCatch& try_catch, bool fragment) {
  if (fragment && try_catch.HasCaught()) {
    try_catch.ReThrow();
  }
}

}  // namespace

XmlDomBuilder::XmlDomBuilder(Reader reader,
                             HtmlTreeBuilderReferences& references,
                             Node* fragment,
                             Element* context_element,
                             bool scripts_already_started)
    : references_(references),
      fragment_(fragment),
      reader_(reader),
      scripts_already_started_(scripts_already_started),
      current_node_(fragment ? fragment
                             : static_cast<Node*>(&references.document())) {
  if (fragment) {
    references_->Keep(fragment);
  }
  // The HTML Standard's XML fragment parsing algorithm, step 2: the prefixes
  // and the default namespace in scope on the context, the element's own
  // name's above its xmlns attributes, outermost first.
  CPPGC_PLUGIN_IGNORE("|context_element| holds its ancestors.")
  std::vector<Element*> elements;
  for (Element* element = context_element; element;
       element = element->ParentElement()) {
    elements.push_back(element);
  }
  for (auto it = elements.rbegin(); it != elements.rend(); ++it) {
    Element* const element = *it;
    for (const Element::Attribute& attribute : element->attributes()) {
      if (attribute.name.local_name == u"xmlns") {
        default_namespace_uri_ = attribute.value;
      } else if (attribute.name.prefix == u"xmlns") {
        prefix_to_namespace_[attribute.name.local_name] = attribute.value;
      }
    }
    if (!element->NamespaceURI()) {
      continue;
    }
    if (!element->Prefix()) {
      default_namespace_uri_ = element->NamespaceURI();
    } else {
      prefix_to_namespace_[*element->Prefix()] = *element->NamespaceURI();
    }
  }
}

XmlDomBuilder::~XmlDomBuilder() = default;

Document& XmlDomBuilder::document() const {
  return references_->document();
}

void XmlDomBuilder::HandleError(XmlErrors::Type type,
                                std::string_view message,
                                MarkupPosition where) {
  errors_.HandleError(type, message, where);
  if (type != XmlErrors::Type::kWarning) {
    saw_error_ = true;
  }
  if (type == XmlErrors::Type::kFatal) {
    StopParsing();
  }
}

void XmlDomBuilder::StopParsing() {
  if (stopped_) {
    return;
  }
  // The block goes in at once, before the text that waits, which never
  // does.
  if (saw_error_ && !fragment_) {
    errors_.InsertErrorMessageBlock(document());
  }
  stopped_ = true;
}

void XmlDomBuilder::StartDocument(const std::optional<std::u16string>& version,
                                  const std::optional<std::u16string>& encoding,
                                  Standalone standalone) {
  if (standalone == Standalone::kNoXmlDeclaration) {
    document().SetHasXMLDeclaration(false);
    return;
  }
  bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
  // A version other than 1.0 is read as 1.0, as an XML 1.0 processor does.
  if (version == u"1.0") {
    document().SetXmlVersion(version, exception_state);
  }
  if (standalone != Standalone::kUnspecified) {
    document().SetXmlStandalone(standalone == Standalone::kYes,
                                exception_state);
  }
  if (encoding) {
    document().SetXmlEncoding(encoding);
  }
  document().SetHasXMLDeclaration(true);
}

void XmlDomBuilder::ProcessingInstruction(const std::u16string& target,
                                          const std::u16string& data) {
  if (stopped_ || !UpdateLeafTextNode()) {
    return;
  }
  // A target or data that the reader takes and Blink's checks refuse is left
  // out, with no error.
  mitto::ProcessingInstruction* pi = nullptr;
  {
    v8::Isolate* const isolate = v8::Isolate::GetCurrent();
    const v8::TryCatch try_catch(isolate);
    bindings::ExceptionState exception_state(isolate);
    pi = current_node_->GetDocument().CreateProcessingInstruction(
        target, data, exception_state);
  }
  if (!pi) {
    return;
  }
  current_node_->ParserAppendChild(pi, /*from_parser=*/true);
  // A style sheet's processing instruction in the document of a frame, as
  // ProcessingInstruction::CheckStyleSheet() found it as it went in: one of
  // CSS keeps the XML tree viewer away, and one of XSLT before the root
  // element stops the parse, but in a transform's result, whose source the
  // parser keeps for the transform. Neither keeps the viewer away after the
  // root element, as Blink's saw_xsl_transform_ says.
  if (fragment_) {
    return;
  }
  if (pi->IsCSS()) {
    saw_css_ = true;
  }
  if (pi->IsCSS() || reader_ == Reader::kLibxml2) {
    CheckIfBlockingStyleSheetAdded();
  }
  saw_xsl_transform_ = !saw_first_element_ && pi->IsXSL();
  if (saw_xsl_transform_ && !document().IsXsltResult()) {
    StopParsing();
  }
}

void XmlDomBuilder::StartElement(
    const std::u16string& local_name,
    const std::optional<std::u16string>& prefix,
    const std::optional<std::u16string>& namespace_uri,
    const std::vector<NamespaceDeclaration>& namespaces,
    const std::vector<ReadAttribute>& attributes,
    MarkupPosition position) {
  if (stopped_ || !UpdateLeafTextNode()) {
    return;
  }
  const bool is_first_element = !saw_first_element_;
  saw_first_element_ = true;
  // A document whose first element is a CAP alert, for XSLT's banner. Every
  // Persona has XSLT, so no processing instruction needs another look, as
  // Blink's EnableXSLTForCAPAlerts gives one where XSLT is off.
  if (!fragment_ && is_first_element && local_name == u"alert" &&
      namespace_uri && IsCapAlertNamespace(*namespace_uri)) {
    document().SetIsCapAlert();
  }
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();

  // The namespace declarations first, then the attributes, as Blink sets
  // them: Element::ParseAttributeName() for each.
  std::vector<Element::Attribute> prefixed_attributes;
  bool encountered_namespace_reset = false;
  for (const NamespaceDeclaration& declaration : namespaces) {
    const std::u16string name =
        declaration.prefix ? u"xmlns:" + *declaration.prefix : u"xmlns";
    const v8::TryCatch try_catch(isolate);
    bindings::ExceptionState exception_state(isolate);
    std::optional<QualifiedName> parsed = QualifiedName::Parse(
        html_names::kXmlnsNamespace, name,
        QualifiedName::ParsingMode::kAttribute, exception_state);
    if (!parsed || !parsed->HasValidNamespace()) {
      StopParsing();
      return;
    }
    if (parsed->local_name == u"xmlns") {
      encountered_namespace_reset = declaration.uri.empty();
    }
    prefixed_attributes.push_back({std::move(*parsed), declaration.uri});
  }

  // In a fragment, an element of no namespace takes what its context has in
  // scope, unless a declaration undid the default namespace.
  std::optional<std::u16string> adjusted_uri = namespace_uri;
  if (fragment_ && !adjusted_uri) {
    if (prefix) {
      if (const auto it = prefix_to_namespace_.find(*prefix);
          it != prefix_to_namespace_.end()) {
        adjusted_uri = it->second;
      }
    } else if (!encountered_namespace_reset && !ancestor_resetting_namespace_) {
      adjusted_uri = default_namespace_uri_;
    }
  }
  if (adjusted_uri && adjusted_uri->empty()) {
    adjusted_uri.reset();
  }

  for (const ReadAttribute& attribute : attributes) {
    v8::TryCatch try_catch(isolate);
    bindings::ExceptionState exception_state(isolate);
    std::optional<QualifiedName> parsed = QualifiedName::Parse(
        attribute.namespace_uri, attribute.qualified_name,
        QualifiedName::ParsingMode::kAttribute, exception_state);
    if (parsed && !parsed->HasValidNamespace()) {
      exception_state.ThrowDOMException(
          "NamespaceError",
          base::StrCat(
              {"'", base::UTF16ToUTF8(attribute.namespace_uri.value_or(u"")),
               "' is an invalid namespace for attributes."}));
      parsed.reset();
    }
    if (!parsed) {
      StopParsing();
      RethrowInFragment(try_catch, fragment_);
      return;
    }
    prefixed_attributes.push_back({std::move(*parsed), attribute.value});
  }

  // The token's is attribute, and whether it has a customelementregistry
  // attribute, both of no namespace.
  std::optional<std::u16string> is;
  bool no_registry = false;
  for (const Element::Attribute& attribute : prefixed_attributes) {
    if (attribute.name.namespace_uri || attribute.name.prefix) {
      continue;
    }
    if (attribute.name.local_name == u"is") {
      is = attribute.value;
    } else if (attribute.name.local_name == u"customelementregistry") {
      no_registry = true;
    }
  }
  // The element's registry is its parent element's, or the document's, and
  // none for one with a customelementregistry attribute, as Blink's
  // StartElementNs() reads it from the parent each time: a script may have
  // moved the parent into a shadow tree of another registry.
  CustomElementRegistry* registry = nullptr;
  if (!no_registry) {
    registry = current_node_->IsElementNode()
                   ? static_cast<Element*>(current_node_.get())
                         ->CustomElementRegistry()
                   : current_node_->GetDocument().CustomElementRegistry();
  }
  const bool prefix_without_namespace =
      prefix && !prefix->empty() && !adjusted_uri;

  // A document's parser constructs a defined element as it makes it, with
  // the steps of HTMLConstructionSite::CreateElement(): document.open() and
  // write() throw, the microtasks run, and the reactions queued go in an
  // element queue of their own, which runs once the element is in place.
  CustomElementDefinition* definition = nullptr;
  std::optional<ThrowOnDynamicMarkupInsertionCountIncrementer>
      throw_on_insertion;
  std::optional<CEReactionsScope> reactions;
  if (!fragment_ && registry && !prefix_without_namespace &&
      adjusted_uri == html_names::kXhtmlNamespace) {
    definition = registry->DefinitionFor(is ? *is : local_name, local_name);
    if (definition) {
      throw_on_insertion.emplace(document());
      v8::MicrotasksScope::PerformCheckpoint(isolate);
      reactions.emplace(isolate);
    }
  }
  const cppgc::Persistent<CustomElementDefinition> held_definition(definition);
  // The parent's document after the checkpoint, whose observers may have
  // moved the parent.
  Document& node_document = current_node_->GetDocument();
  const std::optional<std::u16string> element_prefix =
      prefix && !prefix->empty() ? prefix : std::optional<std::u16string>();

  // CreateElementFlags::ByParser() or ByFragmentParser(): a script element is
  // the parser's, of the parser's document, already started where its
  // scripts never run, and its text begins where the reader is, and a style
  // element's too, before a constructor may insert it.
  const auto make_parser_script = [&](Element& created) {
    if (IsHtmlScript(created)) {
      auto& script = static_cast<HTMLScriptElement&>(created);
      script.SetCreatedByParser(document());
      if (scripts_already_started_) {
        script.SetAlreadyStarted();
      }
      script.SetStartPosition(position.line, position.column);
    } else if (IsSvgScript(created)) {
      auto& script = static_cast<SVGScriptElement&>(created);
      script.SetCreatedByParser(document());
      if (scripts_already_started_) {
        script.SetAlreadyStarted();
      }
      script.SetStartPosition(position.line, position.column);
    } else if (StyleElement* const style = StyleElement::From(created)) {
      // A style element makes its sheet of all of its text, which starts
      // where the reader is.
      style->SetCreatedByParser();
    } else if (created.HasHTMLTagName(u"link")) {
      static_cast<HTMLLinkElement&>(created).SetCreatedByParser();
    }
  };

  Element* element = nullptr;
  bool made_parser_script = false;
  if (definition && !definition->IsAutonomous()) {
    // A customized built-in element, which its constructor upgrades, has the
    // parser's flags before then, as Blink's CreateRawElement() gives them,
    // the rest as CustomElementDefinition::CreateElement() makes one. The
    // document makes it, as it counts the elements of known namespaces.
    Element* const built_in =
        node_document.CreateElement(adjusted_uri, element_prefix, local_name);
    built_in->SetCustomElementState(CustomElementState::kUndefined);
    built_in->SetIsValue(definition->GetName());
    make_parser_script(*built_in);
    made_parser_script = true;
    definition->Upgrade(*built_in);
    element = built_in;
  } else if (definition) {
    element =
        definition->CreateElement(node_document,
                                  QualifiedName{.prefix = element_prefix,
                                                .local_name = local_name,
                                                .namespace_uri = adjusted_uri},
                                  /*asynchronous=*/false);
  } else if (prefix_without_namespace) {
    // A prefix with no namespace is part of the local name.
    element = node_document.CreateElement(std::nullopt, std::nullopt,
                                          *prefix + u":" + local_name,
                                          std::nullopt, registry);
  } else {
    element = node_document.CreateElement(adjusted_uri, element_prefix,
                                          local_name, is, registry);
  }
  const cppgc::Persistent<Element> held(element);
  // A constructor may have stopped the parse, as a removal of its document's
  // frame detaches the parser.
  if (stopped_) {
    return;
  }
  // The is value of an element of another namespace, which Blink's
  // CreateUncustomizedOrUndefinedElement() gives any element.
  if (is && !element->IsValue() &&
      element->TagQName().namespace_uri != html_names::kXhtmlNamespace) {
    element->SetIsValue(*is);
  }
  // An input's type waits for all of its attributes, as
  // CreateElementFlags::ByParser() and Element::ParserSetAttributes() have
  // it, unless a constructor has run, which may have set its value or some of
  // its attributes.
  HTMLInputElement* const parser_input =
      !definition && element->HasHTMLTagName(u"input") &&
              !element->HasAttributes()
          ? static_cast<HTMLInputElement*>(element)
          : nullptr;
  if (parser_input) {
    parser_input->SetCreatedByParser();
  }
  // An object loads nothing until the parser has put in its children, as
  // Blink's BeginParsingChildren() and CreateElementFlags::ByParser() have
  // it.
  if (element->HasHTMLTagName(u"object")) {
    static_cast<HTMLObjectElement*>(element)->SetCreatedByParser();
  }
  // The attributes go on after a constructor, which may have set some, one
  // by one, so that observed ones queue attributeChangedCallback.
  const bool has_own_attributes = element->HasAttributes();
  for (const Element::Attribute& attribute : prefixed_attributes) {
    element->SetAttributeWithoutValidation(attribute.name, attribute.value);
  }
  if (!has_own_attributes) {
    element->SetHasShareableData();
  }
  if (parser_input) {
    parser_input->ParserDidSetAttributes();
  }
  if (fragment_ && encountered_namespace_reset &&
      !ancestor_resetting_namespace_) {
    ancestor_resetting_namespace_ = element;
    references_->Keep(element);
  }
  if (!made_parser_script) {
    make_parser_script(*element);
  }
  // Blink's begins its children before it goes in, where the HTML parser
  // begins them after.
  element->BeginParsingChildren();
  // A constructor may have put the element somewhere, which it leaves as
  // ParserAppendChild() takes it.
  current_node_->ParserAppendChild(element, /*from_parser=*/true);
  if (stopped_) {
    return;
  }
  if (element->HasHTMLTagName(u"template")) {
    PushCurrentNode(static_cast<HTMLTemplateElement*>(element)->Content(),
                    position);
  } else {
    PushCurrentNode(element, position);
  }
}

Element* XmlDomBuilder::EndElement() {
  if (stopped_ || !UpdateLeafTextNode()) {
    return nullptr;
  }
  Node* const node = current_node_;
  if (!node || !node->IsElementNode()) {
    // A template's contents, which ends the template that undid the default
    // namespace.
    if (ancestor_resetting_namespace_ &&
        static_cast<Element*>(ancestor_resetting_namespace_.get())
            ->HasHTMLTagName(u"template") &&
        static_cast<HTMLTemplateElement*>(ancestor_resetting_namespace_.get())
                ->Content() == node) {
      ancestor_resetting_namespace_ = nullptr;
    }
    PopCurrentNode();
    return nullptr;
  }
  if (ancestor_resetting_namespace_ == node) {
    ancestor_resetting_namespace_ = nullptr;
  }
  auto* const element = static_cast<Element*>(node);
  PopCurrentNode();
  // XMLDocumentParser::EndElementNs(): FinishParsingChildren(), Element's
  // and the element's own, which an object and a style element wait for
  // too, in the order that its override has them. A template's is never
  // called, as its contents are the current node.
  if (StyleElement* const style = StyleElement::From(*element)) {
    style->FinishParsingText();
    element->FinishParsingChildren();
  } else {
    element->FinishParsingChildren();
    if (IsHtmlScript(*element)) {
      static_cast<HTMLScriptElement*>(element)->FinishParsingChildren();
    } else if (IsSvgScript(*element)) {
      static_cast<SVGScriptElement*>(element)->FinishParsingChildren();
    } else if (element->HasHTMLTagName(u"object")) {
      static_cast<HTMLObjectElement*>(element)->FinishParsingChildren();
    } else if (element->HasHTMLTagName(u"link")) {
      static_cast<HTMLLinkElement*>(element)->FinishParsingChildren();
    }
  }
  CheckIfBlockingStyleSheetAdded();
  // A script runs only where scripts run, and only while it is connected;
  // the parser processes it before it reads on.
  if (scripts_already_started_ || !element->IsConnected()) {
    return nullptr;
  }
  return IsHtmlScript(*element) || IsSvgScript(*element) ? element : nullptr;
}

void XmlDomBuilder::CheckIfBlockingStyleSheetAdded() {
  if (fragment_) {
    return;
  }
  if (DocumentParser* const parser = document().Parser()) {
    parser->CheckIfBlockingStylesheetAdded();
  }
}

bool XmlDomBuilder::IsWaitingForStyleSheets() const {
  const DocumentParser* const parser =
      fragment_ ? nullptr : document().Parser();
  return parser && parser->IsWaitingForStyleSheets();
}

void XmlDomBuilder::Characters(std::u16string_view text) {
  if (stopped_) {
    return;
  }
  CreateLeafTextNodeIfNeeded();
  buffered_text_ += text;
}

void XmlDomBuilder::CData(const std::u16string& data) {
  if (stopped_ || !UpdateLeafTextNode()) {
    return;
  }
  current_node_->ParserAppendChild(
      CDATASection::Create(current_node_->GetDocument(), data),
      /*from_parser=*/true);
}

void XmlDomBuilder::Comment(const std::u16string& data) {
  if (stopped_ || !UpdateLeafTextNode()) {
    return;
  }
  current_node_->ParserAppendChild(
      mitto::Comment::Create(current_node_->GetDocument(), data),
      /*from_parser=*/true);
}

void XmlDomBuilder::DocType(const std::u16string& name,
                            const std::u16string& public_id,
                            const std::u16string& system_id) {
  if (stopped_ || !UpdateLeafTextNode()) {
    return;
  }
  document().ParserAppendChild(
      DocumentType::Create(document(), name, public_id, system_id));
}

void XmlDomBuilder::EndDocument() {
  UpdateLeafTextNode();
}

void XmlDomBuilder::End() {
  // DoEnd(): a document that showed no error, no style sheet and no XSLT,
  // with no element that a known namespace styles, gets the XML tree viewer.
  if (!fragment_ && !saw_error_ && !saw_css_ && !saw_xsl_transform_ &&
      HasNoStyleInformation(document())) {
    TransformDocumentToXmlTreeView(document());
  }
  if (saw_error_ && !stopped_ && !fragment_) {
    errors_.InsertErrorMessageBlock(document());
  } else {
    UpdateLeafTextNode();
  }
  current_node_ = nullptr;
  current_node_stack_.clear();
  leaf_text_node_ = nullptr;
  ancestor_resetting_namespace_ = nullptr;
}

std::optional<std::u16string> XmlDomBuilder::FragmentNamespaceOfPrefix(
    const std::u16string& prefix) const {
  const auto it = prefix_to_namespace_.find(prefix);
  if (it == prefix_to_namespace_.end()) {
    return std::nullopt;
  }
  return it->second;
}

void XmlDomBuilder::FailOnUndeclaredAttributePrefix(
    const std::u16string& prefix,
    const std::u16string& local_name) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  v8::TryCatch try_catch(isolate);
  {
    bindings::ExceptionState exception_state(isolate);
    exception_state.ThrowDOMException(
        "NamespaceError",
        base::StrCat({"Namespace prefix ", base::UTF16ToUTF8(prefix),
                      " for attribute ", base::UTF16ToUTF8(local_name),
                      " is not declared."}));
  }
  StopParsing();
  RethrowInFragment(try_catch, fragment_);
}

void XmlDomBuilder::PushCurrentNode(Node* node, MarkupPosition where) {
  DCHECK(node);
  DCHECK(current_node_);
  current_node_stack_.push_back(current_node_);
  current_node_ = node;
  references_->Keep(node);
  KeepReferences();
  if (current_node_stack_.size() > kMaxXmlTreeDepth) {
    HandleError(XmlErrors::Type::kFatal, "Excessive node nesting.", where);
  }
}

void XmlDomBuilder::PopCurrentNode() {
  if (!current_node_ || current_node_stack_.empty()) {
    return;
  }
  current_node_ = current_node_stack_.back();
  current_node_stack_.pop_back();
}

void XmlDomBuilder::CreateLeafTextNodeIfNeeded() {
  if (leaf_text_node_) {
    return;
  }
  DCHECK(buffered_text_.empty());
  leaf_text_node_ = Text::Create(current_node_->GetDocument(), u"");
  references_->Keep(leaf_text_node_);
  current_node_->ParserAppendChild(leaf_text_node_, /*from_parser=*/true);
}

bool XmlDomBuilder::UpdateLeafTextNode() {
  if (stopped_) {
    return false;
  }
  if (!leaf_text_node_) {
    return true;
  }
  leaf_text_node_->ParserAppendData(
      std::exchange(buffered_text_, std::u16string()));
  leaf_text_node_ = nullptr;
  return !stopped_;
}

void XmlDomBuilder::KeepReferences() {
  // The open nodes, and nothing that has left the stack, once the references
  // have grown well past them.
  const size_t live = current_node_stack_.size() + 4;
  if (references_->size() <= 2 * live + 256) {
    return;
  }
  CPPGC_PLUGIN_IGNORE("|references_| holds them.")
  std::vector<Node*> nodes;
  nodes.reserve(live);
  for (const raw_ptr<Node>& node : current_node_stack_) {
    nodes.push_back(node);
  }
  for (Node* const node :
       {current_node_.get(), static_cast<Node*>(leaf_text_node_.get()),
        ancestor_resetting_namespace_.get(), fragment_.get()}) {
    if (node) {
      nodes.push_back(node);
    }
  }
  references_->KeepOnly(nodes);
}

}  // namespace mitto
