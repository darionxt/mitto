#include "mitto/test/css/style_sheet_text.h"

#include <string_view>

#include "base/notreached.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/css/css_at_rule_id.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/css/css_selector.h"
#include "mitto/css/css_serialization.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/media_query.h"
#include "mitto/test/css/css_test_helpers.h"

namespace mitto {

namespace {

void AppendWithSpace(std::u16string_view part, std::u16string& text) {
  if (!part.empty()) {
    base::StrAppend(&text, {text.empty() ? u"" : u" ", part});
  }
}

std::u16string AtRuleText(CssAtRuleId id) {
  return base::StrCat({u"@", base::ASCIIToUTF16(CssAtRuleIdToString(id))});
}

std::u16string RuleListText(const StyleRuleList& rules) {
  std::u16string text;
  for (const scoped_refptr<const StyleRuleBase>& rule : rules) {
    AppendWithSpace(StyleRuleText(*rule), text);
  }
  return text;
}

// `prelude` and a block with `declarations` and `rules`.
std::u16string BlockText(std::u16string_view prelude,
                         std::u16string_view declarations,
                         std::u16string_view rules) {
  std::u16string contents(declarations);
  AppendWithSpace(rules, contents);
  return base::StrCat({prelude, prelude.empty() ? u"" : u" ", u"{",
                       contents.empty() ? u"" : u" ", contents, u" }"});
}

std::u16string LayerNameText(const CssLayerName& name) {
  std::u16string text;
  for (const std::u16string& part : name) {
    if (!text.empty()) {
      text += u'.';
    }
    SerializeIdentifier(part, text);
  }
  return text;
}

std::u16string ImportText(const StyleRuleImport& rule) {
  std::u16string text = u"@import url(";
  SerializeString(rule.Href(), text);
  rule.Modifiers().AppendCssText(text);
  text += u')';
  if (!rule.LayerName().empty()) {
    text += u" layer";
    const std::u16string name = LayerNameText(rule.LayerName());
    if (!name.empty()) {
      base::StrAppend(&text, {u"(", name, u")"});
    }
  }
  if (rule.SupportsText()) {
    base::StrAppend(&text, {u" supports(", *rule.SupportsText(), u")"});
  }
  AppendWithSpace(rule.MediaQueries().MediaText(), text);
  return text + u";";
}

std::u16string KeyframeText(const StyleRuleKeyframe& rule) {
  std::u16string keys;
  for (const CssKeyframeOffset& key : rule.Keys()) {
    base::StrAppend(&keys, {keys.empty() ? u"" : u", "});
    if (key.range != CssValueId::kInvalid) {
      base::StrAppend(&keys,
                      {base::ASCIIToUTF16(CssValueName(key.range)), u" "});
    }
    keys +=
        CssNumericLiteralValue::Create(key.fraction * 100, CssUnit::kPercentage)
            ->CssText();
  }
  return BlockText(keys, DeclarationsText(rule.Properties()), {});
}

std::u16string PropertyText(const StyleRuleProperty& rule) {
  std::u16string descriptors;
  for (const CssPropertyId id :
       {CssPropertyId::kSyntax, CssPropertyId::kInherits,
        CssPropertyId::kInitialValue}) {
    const CssValue* const value =
        rule.Descriptors().GetPropertyCssValue(CssPropertyName(id));
    const std::u16string text = value ? value->CssText() : std::u16string();
    // An empty initial value counts, but CSSPropertyRule leaves it out.
    if (!text.empty()) {
      AppendWithSpace(
          base::StrCat({CssPropertyName(id).ToString(), u": ", text, u";"}),
          descriptors);
    }
  }
  std::u16string prelude = u"@property ";
  SerializeIdentifier(rule.Name(), prelude);
  return BlockText(prelude, descriptors, {});
}

std::u16string PageText(const StyleRulePage& rule) {
  std::u16string prelude = u"@page";
  std::u16string selector;
  if (rule.Selector().page_type) {
    SerializeIdentifier(*rule.Selector().page_type, selector);
  }
  switch (rule.Selector().pseudo_type) {
    case CssPseudoType::kFirstPage:
      selector += u":first";
      break;
    case CssPseudoType::kLeftPage:
      selector += u":left";
      break;
    case CssPseudoType::kRightPage:
      selector += u":right";
      break;
    default:
      break;
  }
  AppendWithSpace(selector, prelude);
  return BlockText(prelude, DeclarationsText(rule.Properties()),
                   RuleListText(rule.ChildRules()));
}

}  // namespace

std::u16string StyleRuleText(const StyleRuleBase& rule) {
  using Type = StyleRuleBase::Type;
  switch (rule.type()) {
    case Type::kStyle: {
      const auto& style = To<StyleRule>(rule);
      return BlockText(style.Selectors()->SelectorsText(),
                       DeclarationsText(style.Properties()),
                       RuleListText(style.ChildRules()));
    }
    case Type::kNestedDeclarations:
      return BlockText({},
                       DeclarationsText(To<StyleRuleNestedDeclarations>(rule)
                                            .InnerStyleRule()
                                            .Properties()),
                       {});
    case Type::kImport:
      return ImportText(To<StyleRuleImport>(rule));
    case Type::kNamespace: {
      const auto& name_space = To<StyleRuleNamespace>(rule);
      std::u16string text = u"@namespace ";
      if (name_space.Prefix()) {
        SerializeIdentifier(*name_space.Prefix(), text);
        text += u' ';
      }
      text += u"url(";
      SerializeString(name_space.Uri(), text);
      return text + u");";
    }
    case Type::kLayerStatement: {
      std::u16string names;
      for (const CssLayerName& name :
           To<StyleRuleLayerStatement>(rule).Names()) {
        base::StrAppend(&names,
                        {names.empty() ? u"" : u", ", LayerNameText(name)});
      }
      return base::StrCat({u"@layer ", names, u";"});
    }
    case Type::kFontFace:
      return BlockText(
          u"@font-face",
          DeclarationsText(To<StyleRuleFontFace>(rule).Descriptors()), {});
    case Type::kKeyframes: {
      const auto& keyframes = To<StyleRuleKeyframes>(rule);
      std::u16string children;
      for (const scoped_refptr<const StyleRuleKeyframe>& keyframe :
           keyframes.Keyframes()) {
        AppendWithSpace(KeyframeText(*keyframe), children);
      }
      return BlockText(base::StrCat({u"@keyframes ", keyframes.Name()}), {},
                       children);
    }
    case Type::kKeyframe:
      return KeyframeText(To<StyleRuleKeyframe>(rule));
    case Type::kPageMargin: {
      const auto& margin = To<StyleRulePageMargin>(rule);
      return BlockText(AtRuleText(margin.Id()),
                       DeclarationsText(margin.Properties()), {});
    }
    case Type::kProperty:
      return PropertyText(To<StyleRuleProperty>(rule));
    case Type::kUnparsed:
      return AtRuleText(To<StyleRuleUnparsed>(rule).Id());
    case Type::kMedia: {
      const auto& media = To<StyleRuleMedia>(rule);
      std::u16string prelude = u"@media";
      AppendWithSpace(media.MediaQueries().MediaText(), prelude);
      return BlockText(prelude, {}, RuleListText(media.ChildRules()));
    }
    case Type::kSupports: {
      const auto& supports = To<StyleRuleSupports>(rule);
      return BlockText(base::StrCat({u"@supports ", supports.ConditionText()}),
                       {}, RuleListText(supports.ChildRules()));
    }
    case Type::kStartingStyle:
      return BlockText(
          u"@starting-style", {},
          RuleListText(To<StyleRuleStartingStyle>(rule).ChildRules()));
    case Type::kLayerBlock: {
      const auto& layer = To<StyleRuleLayerBlock>(rule);
      std::u16string prelude = u"@layer";
      AppendWithSpace(LayerNameText(layer.Name()), prelude);
      return BlockText(prelude, {}, RuleListText(layer.ChildRules()));
    }
    case Type::kPage:
      return PageText(To<StyleRulePage>(rule));
  }
  NOTREACHED();
}

std::u16string StyleSheetText(const StyleSheetRules& rules) {
  std::u16string text;
  for (const auto& rule : rules.pre_import_layer_statements) {
    AppendWithSpace(StyleRuleText(*rule), text);
  }
  for (const auto& rule : rules.import_rules) {
    AppendWithSpace(StyleRuleText(*rule), text);
  }
  for (const auto& rule : rules.namespace_rules) {
    AppendWithSpace(StyleRuleText(*rule), text);
  }
  AppendWithSpace(RuleListText(rules.child_rules), text);
  return text;
}

}  // namespace mitto
