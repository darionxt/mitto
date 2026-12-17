// Upstream: third_party/blink/renderer/core/html/shadow/shadow_element_utils.cc
// Upstream: third_party/blink/renderer/core/html/html_details_element.cc
// Upstream: third_party/blink/renderer/core/html/forms/file_input_type.cc
// Upstream: third_party/blink/renderer/core/html/forms/html_option_element.cc
// Upstream: third_party/blink/renderer/core/html/forms/html_text_area_element.cc
// Upstream: third_party/blink/renderer/core/html/forms/select_type.cc
// Upstream: third_party/blink/renderer/core/html/forms/text_field_input_type.cc

#include "mitto/dom/user_agent_part.h"

#include <optional>
#include <string_view>
#include <utility>
#include <vector>

#include "base/containers/fixed_flat_set.h"
#include "base/memory/scoped_refptr.h"
#include "base/notreached.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_property_value.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/css/css_value_id.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/html_names.h"
#include "mitto/dom/html_select_element.h"
#include "mitto/dom/input_type.h"
#include "mitto/dom/node.h"
#include "mitto/dom/pseudo_class_state.h"
#include "mitto/style/computed_style_constants.h"

namespace mitto {

namespace {

CssPropertyValue Declaration(CssPropertyId property,
                             CssValueId value,
                             bool important = false) {
  return CssPropertyValue(CssPropertyName(property),
                          base::MakeRefCounted<CssIdentifierValue>(value),
                          important);
}

}  // namespace

bool HasUserAgentPart(const Element& host, PseudoId id) {
  switch (id) {
    case kPseudoIdDetailsContent:
      return host.HasHTMLTagName(u"details");
    case kPseudoIdFileSelectorButton:
      return host.HasHTMLTagName(u"input") &&
             static_cast<const HTMLInputElement&>(host).Type() == u"file";
    case kPseudoIdPickerSelect:
      return host.HasHTMLTagName(u"select") &&
             static_cast<const HTMLSelectElement&>(host).UsesMenuList();
    case kPseudoIdPlaceholder:
      return host.FindAttribute(u"placeholder") &&
             (host.HasHTMLTagName(u"textarea") ||
              (host.HasHTMLTagName(u"input") &&
               static_cast<const HTMLInputElement&>(host)
                   .GetInputType()
                   .SupportsPlaceholder()));
    default:
      return false;
  }
}

std::u16string_view ShadowPseudoIdOf(PseudoId id) {
  switch (id) {
    case kPseudoIdDetailsContent:
      return u"details-content";
    case kPseudoIdFileSelectorButton:
      return u"-webkit-file-upload-button";
    case kPseudoIdPickerSelect:
      return u"picker(select)";
    case kPseudoIdPlaceholder:
      return u"-webkit-input-placeholder";
    default:
      NOTREACHED();
  }
}

scoped_refptr<const CssPropertyValueSet> InlineStyleOf(
    const UserAgentPart& part) {
  std::vector<CssPropertyValue> declarations;
  if (part.id == kPseudoIdDetailsContent) {
    if (!part.host.FindAttribute(u"open")) {
      declarations.push_back(
          Declaration(CssPropertyId::kContentVisibility, CssValueId::kHidden));
    }
    declarations.push_back(
        Declaration(CssPropertyId::kDisplay, CssValueId::kBlock));
  } else if (part.id == kPseudoIdPlaceholder) {
    declarations.push_back(Declaration(
        CssPropertyId::kDisplay,
        pseudo_class_state::IsPlaceholderShown(part.host) ? CssValueId::kBlock
                                                          : CssValueId::kNone,
        /*important=*/true));
  }
  if (declarations.empty()) {
    return nullptr;
  }
  return base::MakeRefCounted<CssPropertyValueSet>(
      std::move(declarations), CssParserMode::kHtmlStandardMode);
}

Element* CreateUserAgentPart(Document& document, PseudoId id) {
  const auto create = [&document](const char16_t* name) {
    return document.CreateElement(html_names::kXhtmlNamespace, std::nullopt,
                                  name);
  };
  switch (id) {
    case kPseudoIdDetailsContent:
      return create(u"slot");
    case kPseudoIdFileSelectorButton: {
      Element* const button = create(u"input");
      button->SetAttributeWithoutValidation(u"type", u"button");
      return button;
    }
    case kPseudoIdPickerSelect: {
      Element* const picker = create(u"div");
      picker->SetAttributeWithoutValidation(u"popover", u"auto");
      return picker;
    }
    case kPseudoIdPlaceholder:
      return create(u"div");
    default:
      NOTREACHED();
  }
}

bool IsHiddenByUserAgent(const Element& host, const Node& child) {
  if (!host.IsHTMLElement()) {
    return host.NamespaceURI() == html_names::kSvgNamespace &&
           host.LocalName() == u"use";
  }
  static constexpr auto kHostsWithoutSlot =
      base::MakeFixedFlatSet<std::u16string_view>(
          {u"audio", u"geolocation", u"meter", u"progress", u"textarea",
           u"usermedia", u"video"});
  const std::u16string_view name = host.LocalName();
  if (kHostsWithoutSlot.contains(name)) {
    return true;
  }
  if (name == u"input") {
    // InputTypeView::NeedsShadowSubtree().
    static constexpr auto kTypesWithoutTree =
        base::MakeFixedFlatSet<std::u16string_view>(
            {u"checkbox", u"hidden", u"radio"});
    return !kTypesWithoutTree.contains(
        static_cast<const HTMLInputElement&>(host).Type());
  }
  if (name == u"select" &&
      !static_cast<const HTMLSelectElement&>(host).UsesMenuList()) {
    // CanAssignToCustomizableSelectSlot().
    if (!child.IsElementNode()) {
      return true;
    }
    const auto& element = static_cast<const Element&>(child);
    return !(element.HasHTMLTagName(u"option") ||
             element.HasHTMLTagName(u"optgroup") ||
             element.HasHTMLTagName(u"hr") || element.HasHTMLTagName(u"span") ||
             element.HasHTMLTagName(u"div"));
  }
  return false;
}

PseudoId UserAgentPartAround(const Element& host, const Element& child) {
  // Whether no element of that name comes before `child`, or none at all.
  const auto is_first = [&child](std::u16string_view name) {
    for (const Element* before = child.PreviousElementSibling(); before;
         before = before->PreviousElementSibling()) {
      if (name.empty() || before->HasHTMLTagName(name)) {
        return false;
      }
    }
    return true;
  };
  if (HasUserAgentPart(host, kPseudoIdDetailsContent)) {
    // The first summary is the one that shows.
    return child.HasHTMLTagName(u"summary") && is_first(u"summary")
               ? kPseudoIdNone
               : kPseudoIdDetailsContent;
  }
  if (HasUserAgentPart(host, kPseudoIdPickerSelect)) {
    return child.HasHTMLTagName(u"button") && is_first({})
               ? kPseudoIdNone
               : kPseudoIdPickerSelect;
  }
  return kPseudoIdNone;
}

}  // namespace mitto
