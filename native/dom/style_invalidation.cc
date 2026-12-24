#include "mitto/dom/style_invalidation.h"

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

#include "base/containers/fixed_flat_set.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "mitto/css/css_selector.h"
#include "mitto/dom/character_data.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/html_names.h"
#include "mitto/dom/node.h"
#include "mitto/dom/qualified_name.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/style_engine.h"
#include "mitto/dom/style_version.h"
#include "mitto/style/rule_features.h"

namespace mitto::style_invalidation {

namespace {

// The engine of the node's document, or null where no style is up to date.
StyleEngine* EngineFor(const Node& node) {
  StyleEngine* const engine = node.GetDocument().GetStyleEngine();
  return engine && !engine->IsEverythingOutdated() ? engine : nullptr;
}

// The same for a change of the element itself, which changes no style while it
// is in no document, as Blink's StyleEngine::ShouldSkipInvalidationFor() has
// it.
StyleEngine* EngineForChangeOf(const Element& element) {
  // The engine first, as the other walks up to the root.
  StyleEngine* const engine = EngineFor(element);
  return engine && element.IsConnected() ? engine : nullptr;
}

// Whether the document's own sheets, the presentational hints and the states of
// elements leave the attribute alone, so that only a selector or attr() reads
// it. Of the rest, few change often.
bool IsForSelectorsAlone(const QualifiedName& name) {
  static constexpr auto kNames = base::MakeFixedFlatSet<std::u16string_view>(
      {u"alt", u"class", u"id", u"role", u"style", u"title"});
  return !name.namespace_uri && (kNames.contains(name.local_name) ||
                                 name.local_name.starts_with(u"aria-") ||
                                 name.local_name.starts_with(u"data-"));
}

// An element with a shadow tree, one of MathML, or a sheet in SVG. Others go by
// it and by its children.
bool IsMoreThanAnHtmlElement(const Element& element) {
  return element.GetShadowRoot() ||
         element.NamespaceURI() == html_names::kMathMlNamespace ||
         (!element.IsHTMLElement() && element.LocalName() == u"style");
}

// Whether the element has to do with the styles of others by more than rules
// as it comes, goes or changes: as the part of a form, of a select, of a
// picture or of the head, or as a child that the user agent's sheets count.
bool IsMoreThanAnElement(const Element& element) {
  static constexpr auto kNames = base::MakeFixedFlatSet<std::u16string_view>(
      {u"base",   u"body",    u"button",   u"datalist", u"details", u"fieldset",
       u"form",   u"frame",   u"frameset", u"head",     u"hr",      u"html",
       u"input",  u"legend",  u"link",     u"meta",     u"object",  u"optgroup",
       u"option", u"output",  u"picture",  u"select",   u"slot",    u"source",
       u"style",  u"summary", u"textarea"});
  return IsMoreThanAnHtmlElement(element) ||
         (element.IsHTMLElement() && (kNames.contains(element.LocalName()) ||
                                      static_cast<const HTMLElement&>(element)
                                          .IsFormAssociatedCustomElement()));
}

// Whether others go by the children of `parent` also where those are no more
// than elements and text: by the text of a sheet or a text area, the first
// child of a select, or what a slot or an object shows. All that others go by
// in a body, a form or a fieldset is more than an element itself.
bool HasMoreThanChildren(const Element& parent) {
  static constexpr auto kNames = base::MakeFixedFlatSet<std::u16string_view>(
      {u"details", u"object", u"select", u"slot", u"style", u"textarea"});
  return IsMoreThanAnHtmlElement(parent) ||
         (parent.IsHTMLElement() && kNames.contains(parent.LocalName()));
}

// Whether the text in the element is of an option, by whose value its select is
// valid or not.
bool IsInOption(const Element& element) {
  for (const Element* ancestor = &element; ancestor;
       ancestor = ancestor->ParentElement()) {
    if (ancestor->HasHTMLTagName(u"option")) {
      return true;
    }
  }
  return false;
}

bool HoldsMoreThanElements(const Element& root) {
  for (const Node* node = &root; node; node = node->NextInTree(&root)) {
    if (node->IsElementNode() &&
        IsMoreThanAnElement(static_cast<const Element&>(*node))) {
      return true;
    }
  }
  return false;
}

// How far a change of the attribute's value reaches through the selectors that
// ask for it and through attr().
StyleReach ReachOfAttribute(const StyleEngine& engine,
                            Element& element,
                            std::u16string_view local_name) {
  const StyleReach reach = engine.Features().OfAttribute(local_name);
  return element.GetStyleMarks().reads_attributes
             ? std::max(reach, StyleReach::kElement)
             : reach;
}

// The names of both lists that the other does not have.
std::vector<std::u16string_view> ChangedNames(const std::u16string* old_value,
                                              const std::u16string* new_value) {
  const auto names = [](const std::u16string* value) {
    std::vector<std::u16string_view> result;
    if (value) {
      result =
          base::SplitStringPiece(*value, u" \t\n\f\r", base::KEEP_WHITESPACE,
                                 base::SPLIT_WANT_NONEMPTY);
      std::ranges::sort(result);
    }
    return result;
  };
  std::vector<std::u16string_view> changed;
  std::ranges::set_symmetric_difference(names(old_value), names(new_value),
                                        std::back_inserter(changed));
  return changed;
}

// What `child` being between `previous` and `next`, or no longer, does to the
// styles of others in `parent`.
void DidChangeChildren(StyleEngine& engine,
                       Node& parent,
                       const Node& child,
                       const Node* previous,
                       const Node* next) {
  // The boxes go by the children and their text, also where no style does.
  engine.DidChangeTree();
  const auto is_before_element = [](const Node* node) {
    while (node && !node->IsElementNode()) {
      node = node->NextSibling();
    }
    return node != nullptr;
  };
  const auto is_after_element = [](const Node* node) {
    while (node && !node->IsElementNode()) {
      node = node->PreviousSibling();
    }
    return node != nullptr;
  };

  const RuleFeatures& features = engine.Features();
  Element* const parent_element =
      parent.IsElementNode() ? static_cast<Element*>(&parent) : nullptr;
  Element* const container =
      parent_element ? parent_element : parent.OwnerShadowHost();
  if (!container || features.AskForRelatives() ||
      engine.AsksForTextDirection() || engine.AsksForElementsById() ||
      (parent_element &&
       (HasMoreThanChildren(*parent_element) || IsInOption(*parent_element)))) {
    engine.DidChangeEverything();
    return;
  }
  if (parent_element) {
    engine.DidChange(*parent_element,
                     features.OfPseudoClass(CssPseudoType::kEmpty));
  }
  if (!child.IsElementNode()) {
    return;
  }
  if (HoldsMoreThanElements(static_cast<const Element&>(child))) {
    engine.DidChangeEverything();
  } else if ((engine.AsksForSiblingsBefore() && is_before_element(next)) ||
             (engine.AsksForSiblingsAfter() && is_after_element(previous))) {
    engine.DidChangeContentOf(*container);
  }
}

}  // namespace

void DidChangeDocument(Document& document) {
  if (StyleEngine* const engine = EngineFor(document)) {
    engine->DidChangeEverything();
  }
}

void DidChangeAttribute(Element& element,
                        const QualifiedName& name,
                        const std::u16string* old_value,
                        const std::u16string* new_value) {
  StyleEngine* const engine = EngineForChangeOf(element);
  if (!engine) {
    return;
  }
  if (!IsForSelectorsAlone(name) ||
      (name.local_name == u"id" && engine->AsksForElementsById())) {
    engine->DidChangeEverything();
    return;
  }
  const RuleFeatures& features = engine->Features();
  StyleReach reach = ReachOfAttribute(*engine, element, name.local_name);
  const bool in_quirks_mode = element.GetDocument().InQuirksMode();
  const auto name_for_lookup = [in_quirks_mode](std::u16string_view text) {
    return in_quirks_mode ? base::ToLowerASCII(text) : std::u16string(text);
  };
  if (name.local_name == u"class") {
    for (const std::u16string_view changed :
         ChangedNames(old_value, new_value)) {
      reach = std::max(reach, features.OfClass(name_for_lookup(changed)));
    }
  } else if (name.local_name == u"id") {
    for (const std::u16string* const id : {old_value, new_value}) {
      if (id) {
        reach = std::max(reach, features.OfId(name_for_lookup(*id)));
      }
    }
  }
  engine->DidChange(element, reach);
}

void DidChangeInlineStyle(Element& element) {
  RunStyleChangeCallbacks();
  if (StyleEngine* const engine = EngineForChangeOf(element)) {
    // The attribute may come later, and tells nobody then.
    engine->DidChange(element,
                      std::max(StyleReach::kElement,
                               ReachOfAttribute(*engine, element, u"style")));
  }
}

void DidChangePseudoClass(Element& element, CssPseudoType type) {
  RunStyleChangeCallbacks();
  StyleEngine* const engine = EngineForChangeOf(element);
  if (!engine) {
    return;
  }
  switch (type) {
    // What nothing but a selector asks for.
    case CssPseudoType::kDefined:
    case CssPseudoType::kState:
      engine->DidChange(element, engine->Features().OfPseudoClass(type));
      return;
    default:
      engine->DidChangeEverything();
      return;
  }
}

void DidInsertChild(Node& parent, Node& child) {
  StyleEngine* const engine = EngineFor(parent);
  if (!engine || !parent.IsConnected()) {
    return;
  }
  if (child.IsElementNode()) {
    // It may have had a style in another place.
    engine->DidChange(static_cast<Element&>(child), StyleReach::kDescendants);
  } else if (!child.IsTextNode()) {
    return;
  }
  DidChangeChildren(*engine, parent, child, child.PreviousSibling(),
                    child.NextSibling());
}

void DidRemoveChild(Node& parent,
                    Node& child,
                    const Node* previous,
                    const Node* next) {
  StyleEngine* const engine = EngineFor(parent);
  if (engine && parent.IsConnected() &&
      (child.IsElementNode() || child.IsTextNode())) {
    DidChangeChildren(*engine, parent, child, previous, next);
  }
}

void DidChangeText(CharacterData& text) {
  if (!text.IsTextNode()) {
    return;
  }
  RunStyleChangeCallbacks();
  Node* const parent = text.ParentNode();
  StyleEngine* const engine = EngineFor(text);
  if (parent && engine && text.IsConnected()) {
    DidChangeChildren(*engine, *parent, text, /*previous=*/nullptr,
                      /*next=*/nullptr);
  }
}

void DidFinishParsingChildren(Element& element) {
  RunStyleChangeCallbacks();
  StyleEngine* const engine = EngineFor(element);
  if (!engine || !element.IsConnected()) {
    return;
  }
  if (engine->Features().AskForRelatives()) {
    engine->DidChangeEverything();
  } else if (engine->AsksForSiblingsAfter()) {
    engine->DidChangeContentOf(element);
  }
}

}  // namespace mitto::style_invalidation
