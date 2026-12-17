#include "mitto/test/css/style_sheet_text.h"

#include <stdint.h>

#include <initializer_list>
#include <string>
#include <string_view>
#include <utility>

#include "base/notreached.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/css/container_query.h"
#include "mitto/css/css_at_rule_id.h"
#include "mitto/css/css_font_family_value.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/css/css_selector.h"
#include "mitto/css/css_serialization.h"
#include "mitto/css/css_syntax_definition.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_variable_data.h"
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

std::u16string NamedPrelude(std::u16string_view keyword,
                            std::u16string_view name) {
  std::u16string prelude = base::StrCat({keyword, u" "});
  SerializeIdentifier(name, prelude);
  return prelude;
}

// `prelude` and a block with those of `descriptors` that `ids` name, in their
// order.
std::u16string DescriptorsText(std::u16string_view prelude,
                               const CssPropertyValueSet& descriptors,
                               std::initializer_list<CssPropertyId> ids) {
  std::u16string text;
  for (const CssPropertyId id : ids) {
    const CssValue* const value =
        descriptors.GetPropertyCssValue(CssPropertyName(id));
    const std::u16string value_text =
        value ? value->CssText() : std::u16string();
    // @property counts an empty initial value, but the text leaves it out.
    if (!value_text.empty()) {
      AppendWithSpace(base::StrCat({CssPropertyName(id).ToString(), u": ",
                                    value_text, u";"}),
                      text);
    }
  }
  return BlockText(prelude, text, {});
}

std::u16string FontFeatureValuesText(const StyleRuleFontFeatureValues& rule) {
  std::u16string families;
  for (const std::u16string& family : rule.Families()) {
    base::StrAppend(
        &families,
        {families.empty() ? u"" : u", ",
         base::MakeRefCounted<CssFontFamilyValue>(family)->CssText()});
  }
  constexpr std::pair<CssFontFeatureType, const char16_t*> kTypes[] = {
      {CssFontFeatureType::kAnnotation, u"@annotation"},
      {CssFontFeatureType::kOrnaments, u"@ornaments"},
      {CssFontFeatureType::kStylistic, u"@stylistic"},
      {CssFontFeatureType::kSwash, u"@swash"},
      {CssFontFeatureType::kCharacterVariant, u"@character-variant"},
      {CssFontFeatureType::kStyleset, u"@styleset"},
  };
  std::u16string blocks;
  for (const auto& [type, name] : kTypes) {
    std::u16string aliases;
    for (const CssFontFeatureAlias& alias : rule.Aliases(type)) {
      std::u16string text;
      SerializeIdentifier(alias.name, text);
      text += u':';
      for (const uint32_t index : alias.indexes) {
        base::StrAppend(&text, {u" ", base::NumberToString16(index)});
      }
      AppendWithSpace(text + u";", aliases);
    }
    if (!aliases.empty()) {
      AppendWithSpace(BlockText(name, aliases, {}), blocks);
    }
  }
  return BlockText(base::StrCat({u"@font-feature-values ", families}), {},
                   blocks);
}

std::u16string ScopeText(const StyleRuleScope& rule) {
  std::u16string prelude = u"@scope";
  if (rule.Start()) {
    base::StrAppend(&prelude, {u" (", rule.Start()->SelectorsText(), u")"});
  }
  if (rule.Limit()) {
    base::StrAppend(&prelude, {u" to (", rule.Limit()->SelectorsText(), u")"});
  }
  return BlockText(prelude, {}, RuleListText(rule.ChildRules()));
}

// https://drafts.csswg.org/css-mixins-1/#typedef-css-type
std::u16string TypeText(const CssSyntaxDefinition& type) {
  return type.Components().size() == 1
             ? type.ToString()
             : base::StrCat({u"type(", type.ToString(), u")"});
}

std::u16string FunctionText(const StyleRuleFunction& rule) {
  std::u16string prelude = NamedPrelude(u"@function", rule.Name());
  prelude += u'(';
  bool is_first = true;
  for (const CssFunctionParameter& parameter : rule.Parameters()) {
    if (!is_first) {
      prelude += u", ";
    }
    is_first = false;
    SerializeIdentifier(parameter.name, prelude);
    if (!parameter.type.IsUniversal()) {
      base::StrAppend(&prelude, {u" ", TypeText(parameter.type)});
    }
    if (parameter.default_value) {
      base::StrAppend(&prelude, {u": ", parameter.default_value->Serialize()});
    }
  }
  prelude += u')';
  if (!rule.ReturnType().IsUniversal()) {
    base::StrAppend(&prelude, {u" returns ", TypeText(rule.ReturnType())});
  }
  return BlockText(prelude, {}, RuleListText(rule.ChildRules()));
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
    case Type::kProperty: {
      const auto& property = To<StyleRuleProperty>(rule);
      return DescriptorsText(NamedPrelude(u"@property", property.Name()),
                             property.Descriptors(),
                             {CssPropertyId::kSyntax, CssPropertyId::kInherits,
                              CssPropertyId::kInitialValue});
    }
    case Type::kCounterStyle: {
      const auto& counter_style = To<StyleRuleCounterStyle>(rule);
      return DescriptorsText(
          NamedPrelude(u"@counter-style", counter_style.Name()),
          counter_style.Descriptors(),
          {CssPropertyId::kSystem, CssPropertyId::kSymbols,
           CssPropertyId::kAdditiveSymbols, CssPropertyId::kNegative,
           CssPropertyId::kPrefix, CssPropertyId::kSuffix, CssPropertyId::kPad,
           CssPropertyId::kRange, CssPropertyId::kFallback,
           CssPropertyId::kSpeakAs});
    }
    case Type::kFontFeatureValues:
      return FontFeatureValuesText(To<StyleRuleFontFeatureValues>(rule));
    case Type::kFontFeature:
      NOTREACHED();
    case Type::kFontPaletteValues: {
      const auto& palette = To<StyleRuleFontPaletteValues>(rule);
      return DescriptorsText(
          NamedPrelude(u"@font-palette-values", palette.Name()),
          palette.Descriptors(),
          {CssPropertyId::kFontFamily, CssPropertyId::kBasePalette,
           CssPropertyId::kOverrideColors});
    }
    case Type::kViewTransition:
      return DescriptorsText(
          u"@view-transition", To<StyleRuleViewTransition>(rule).Descriptors(),
          {CssPropertyId::kNavigation, CssPropertyId::kTypes});
    case Type::kPositionTry: {
      const auto& position_try = To<StyleRulePositionTry>(rule);
      return BlockText(NamedPrelude(u"@position-try", position_try.Name()),
                       DeclarationsText(position_try.Properties()), {});
    }
    case Type::kFunctionDeclarations:
      return BlockText(
          {},
          DeclarationsText(
              To<StyleRuleFunctionDeclarations>(rule).Descriptors()),
          {});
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
    case Type::kContainer: {
      const auto& container = To<StyleRuleContainer>(rule);
      return BlockText(base::StrCat({u"@container ",
                                     container.ContainerQueries().CssText()}),
                       {}, RuleListText(container.ChildRules()));
    }
    case Type::kScope:
      return ScopeText(To<StyleRuleScope>(rule));
    case Type::kFunction:
      return FunctionText(To<StyleRuleFunction>(rule));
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
