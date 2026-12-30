// Copyright 2016 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/cssom/style_property_map.h"

#include <algorithm>
#include <optional>
#include <string_view>
#include <utility>

#include "base/check.h"
#include "base/memory/ref_counted.h"
#include "base/notreached.h"
#include "base/numerics/safe_conversions.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/v8_style_property_map.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_math_expression.h"
#include "mitto/css/css_parser.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_property_parser.h"
#include "mitto/css/css_property_value.h"
#include "mitto/css/css_scoped_keyword_value.h"
#include "mitto/css/css_typed_om.h"
#include "mitto/css/css_unparsed_declaration_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"
#include "mitto/css/css_value_pair.h"
#include "mitto/css/css_variable_data.h"
#include "mitto/css/css_wide_keyword_value.h"
#include "mitto/css/style_rule.h"
#include "mitto/dom/css_style_rule.h"
#include "mitto/dom/cssom/css_keyword_value.h"
#include "mitto/dom/cssom/css_numeric_value.h"
#include "mitto/dom/cssom/css_numeric_value_type.h"
#include "mitto/dom/cssom/css_style_value.h"
#include "mitto/dom/cssom/css_unparsed_value.h"
#include "mitto/dom/cssom/css_unsupported_style_value.h"
#include "mitto/dom/cssom/style_value_factory.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/execution_context.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

const bindings::RuntimeFeatureSet& Features() {
  return bindings::PerIsolateData::From(v8::Isolate::GetCurrent())->features();
}

void ThrowInvalidName(std::string_view message,
                      const std::u16string& property,
                      bindings::ExceptionState& exception_state) {
  exception_state.ThrowTypeError(
      base::StrCat({message, base::UTF16ToUTF8(property)}));
}

void ThrowInvalidType(bindings::ExceptionState& exception_state) {
  exception_state.ThrowTypeError("Invalid type for property");
}

// Whether `value` has a url(), which every kind of image that loads has in its
// text, or may have one once a var() has a value.
bool MayNameImage(const CssValue& value) {
  if (const auto* const unparsed =
          DynamicTo<CssUnparsedDeclarationValue>(&value)) {
    return unparsed->VariableData().features().Has(
        CssVariableData::Feature::kUrls);
  }
  // Most of what scripts set again and again.
  if (IsA<CssPrimitiveValue>(value) || IsA<CssIdentifierValue>(value)) {
    return false;
  }
  return value.CssText().contains(u"url(");
}

CssValueList::Separator SeparatorOf(CssPropertyId property) {
  switch (CssProperty::Get(property).separator) {
    case ' ':
      return CssValueList::Separator::kSpace;
    case ',':
      return CssValueList::Separator::kComma;
    case '/':
      return CssValueList::Separator::kSlash;
    default:
      NOTREACHED();
  }
}

// Blink's CSSOMKeywords::ValidKeywordForProperty().
bool TakesKeyword(const CssPropertyName& name, CssValueId keyword) {
  if (CssWideKeywordValue::IsCssWideKeywordId(keyword)) {
    // https://crbug.com/1310761
    return !name.IsCustomProperty();
  }
  if (name.IsCustomProperty()) {
    return false;
  }
  if (TakesCustomIdentInTypedOm(name.id())) {
    // Which ones the property leaves out, its parser says.
    return keyword != CssValueId::kDefault;
  }
  return std::ranges::contains(TypedOmKeywordsOf(name.id()), keyword);
}

// Whether `type` is that of the numbers that `taken` names.
bool NumericTypeMatches(const CSSNumericValueType& type, CssTypedOmType taken) {
  using BaseType = CSSNumericValueType::BaseType;
  switch (taken) {
    case CssTypedOmType::kAngle:
      return type.MatchesBaseType(BaseType::kAngle);
    case CssTypedOmType::kFlex:
      return type.MatchesBaseType(BaseType::kFlex);
    case CssTypedOmType::kLength:
      return type.MatchesBaseType(BaseType::kLength);
    case CssTypedOmType::kNumber:
      return type.MatchesNumber();
    case CssTypedOmType::kPercentage:
      return type.MatchesPercentage();
    case CssTypedOmType::kTime:
      return type.MatchesBaseType(BaseType::kTime);
    case CssTypedOmType::kImage:
    case CssTypedOmType::kKeyword:
    case CssTypedOmType::kPosition:
    case CssTypedOmType::kTransform:
      return false;
  }
}

// Whether a property of one of `types` takes `value`.
bool TakesValueOfType(CssTypedOmTypes types, const CSSStyleValue& value) {
  if (value.IsNumericValue()) {
    const CSSNumericValueType& type =
        static_cast<const CSSNumericValue&>(value).NumericType();
    for (const CssTypedOmType taken : types) {
      if (NumericTypeMatches(type, taken)) {
        return true;
      }
    }
    return false;
  }
  switch (value.GetKind()) {
    case CSSStyleValue::Kind::kImage:
      return types.Has(CssTypedOmType::kImage);
    case CSSStyleValue::Kind::kPosition:
      return types.Has(CssTypedOmType::kPosition);
    case CSSStyleValue::Kind::kTransform:
      return types.Has(CssTypedOmType::kTransform);
    default:
      return false;
  }
}

// https://drafts.css-houdini.org/css-typed-om-1/#match-a-grammar
// Blink's CSSOMTypes::PropertyCanTake().
bool PropertyTakes(const CssPropertyName& name, const CSSStyleValue& value) {
  if (const CSSKeywordValue* const keyword = CSSKeywordValue::From(value)) {
    return TakesKeyword(name, keyword->KeywordId());
  }
  if (const auto* const unsupported = CSSUnsupportedStyleValue::From(value)) {
    return unsupported->IsValidFor(name);
  }
  if (const CSSUnparsedValue* const unparsed = CSSUnparsedValue::From(value)) {
    return unparsed->IsValidDeclarationValue();
  }
  return !name.IsCustomProperty() &&
         TakesValueOfType(TypedOmTypesOf(name.id()), value);
}

scoped_refptr<const CssValue> ListOf(scoped_refptr<const CssValue> value) {
  return base::MakeRefCounted<CssValueList>(
      CssValueList::Separator::kSpace, CssValueList::Values{std::move(value)});
}

// Blink's SimplifyMathValue(): `value`, with its calculation simplified if it
// is a math function, as csswg-drafts#9451 resolved for the Typed OM. Blink
// does it only for properties whose web-platform-tests take it.
scoped_refptr<const CssValue> SimplifyMathValue(
    scoped_refptr<const CssValue> value) {
  const auto* const function = DynamicTo<CssMathFunctionValue>(value.get());
  if (!function) {
    return value;
  }
  CssMathFunction simplified = function->function().Simplified();
  if (&simplified.root() == &function->function().root()) {
    return value;
  }
  return base::MakeRefCounted<CssMathFunctionValue>(
      std::move(simplified), function->percentage_base());
}

// `value` in the form in which the property's parser keeps it.
scoped_refptr<const CssValue> InParsersForm(
    CssPropertyId property,
    scoped_refptr<const CssValue> value) {
  const auto* const identifier = DynamicTo<CssIdentifierValue>(value);
  const bool is_number = IsA<CssPrimitiveValue>(*value);
  // Whether it is an identifier that the parser does not keep by itself.
  const auto is_listed_identifier = [identifier](CssValueId alone) {
    return identifier && identifier->value_id() != alone;
  };
  bool is_in_list = false;
  switch (property) {
    case CssPropertyId::kAnchorScope:
    case CssPropertyId::kTriggerScope:
      return identifier && identifier->value_id() == CssValueId::kAll
                 ? base::MakeRefCounted<CssScopedKeywordValue>(CssValueId::kAll)
                 : value;
    case CssPropertyId::kBorderBottomLeftRadius:
    case CssPropertyId::kBorderBottomRightRadius:
    case CssPropertyId::kBorderTopLeftRadius:
    case CssPropertyId::kBorderTopRightRadius:
    case CssPropertyId::kBorderEndEndRadius:
    case CssPropertyId::kBorderEndStartRadius:
    case CssPropertyId::kBorderStartEndRadius:
    case CssPropertyId::kBorderStartStartRadius:
      return is_number ? base::MakeRefCounted<CssValuePair>(
                             value, value,
                             CssValuePair::IdenticalValuesPolicy::
                                 kDropIdenticalValues)
                       : value;
    case CssPropertyId::kContain:
    case CssPropertyId::kContainerType:
      is_in_list = identifier || is_number;
      break;
    case CssPropertyId::kOffsetRotate:
      // The only one whose calculations Blink simplifies.
      value = SimplifyMathValue(std::move(value));
      is_in_list = identifier || is_number;
      break;
    case CssPropertyId::kFontVariantEastAsian:
    case CssPropertyId::kFontVariantLigatures:
    case CssPropertyId::kFontVariantNumeric:
      is_in_list = is_listed_identifier(CssValueId::kNone) &&
                   is_listed_identifier(CssValueId::kNormal);
      break;
    case CssPropertyId::kGridLanesDirection:
    case CssPropertyId::kPaintOrder:
      is_in_list = is_listed_identifier(CssValueId::kNormal);
      break;
    case CssPropertyId::kClipPath:
    case CssPropertyId::kHangingPunctuation:
    case CssPropertyId::kTextDecorationLine:
    case CssPropertyId::kTextTransform:
      is_in_list = is_listed_identifier(CssValueId::kNone);
      break;
    case CssPropertyId::kTextIndent:
      is_in_list = is_number;
      break;
    case CssPropertyId::kGridAutoFlow:
    case CssPropertyId::kTouchAction:
    case CssPropertyId::kTransitionProperty:
      is_in_list = !!identifier;
      break;
    default:
      break;
  }
  return is_in_list ? ListOf(std::move(value)) : value;
}

// The value to declare for `style_value`, or null if the property does not
// take it.
// https://drafts.css-houdini.org/css-typed-om-1/#create-an-internal-representation
scoped_refptr<const CssValue> ToDeclaredValue(const CssPropertyName& name,
                                              const CSSStyleValue& style_value,
                                              const CssParserContext& context) {
  if (!PropertyTakes(name, style_value)) {
    return nullptr;
  }
  if (name.IsCustomProperty()) {
    // Null for the text of a registered property's computed value.
    return style_value.ToCssValue();
  }
  const CSSKeywordValue* const keyword = CSSKeywordValue::From(style_value);
  if (CSSUnsupportedStyleValue::From(style_value) ||
      (keyword && TakesCustomIdentInTypedOm(name.id()) &&
       !CssWideKeywordValue::IsCssWideKeywordId(keyword->KeywordId()))) {
    return ParseCssSingleValue(name.id(), style_value.ToString(), context);
  }
  scoped_refptr<const CssValue> value =
      style_value.ToCssValueForProperty(name.id());
  return value ? InParsersForm(name.id(), std::move(value)) : nullptr;
}

// The values that `values` are for the property, or false if a text among them
// does not parse.
bool ToStyleValues(const CssPropertyName& name,
                   const std::vector<StylePropertyMap::Value>& values,
                   const CssParserContext& context,
                   CSSStyleValueVector& result) {
  for (const StylePropertyMap::Value& value : values) {
    if (CSSStyleValue* const* const style_value =
            std::get_if<CSSStyleValue*>(&value)) {
      result.push_back(*style_value);
    } else if (!AppendStyleValuesFromString(
                   name, std::get<std::u16string>(value), context, result)) {
      return false;
    }
  }
  return true;
}

// The value to declare for a property that takes one, or null.
scoped_refptr<const CssValue> CoerceValue(
    const CssPropertyName& name,
    const std::vector<StylePropertyMap::Value>& values,
    const CssParserContext& context) {
  CSSStyleValueVector style_values;
  return values.size() == 1 &&
                 ToStyleValues(name, values, context, style_values) &&
                 style_values.size() == 1
             ? ToDeclaredValue(name, *style_values[0], context)
             : nullptr;
}

// The list to declare for a property that takes one, a CSS-wide keyword or a
// value with references that is all there is, or null.
scoped_refptr<const CssValue> CoerceList(
    const CssPropertyName& name,
    const std::vector<StylePropertyMap::Value>& values,
    const CssParserContext& context) {
  CSSStyleValueVector style_values;
  if (!ToStyleValues(name, values, context, style_values) ||
      style_values.empty()) {
    return nullptr;
  }
  CssValueList::Values items;
  for (size_t i = 0; i < style_values.size(); ++i) {
    scoped_refptr<const CssValue> value =
        ToDeclaredValue(name, *style_values[i], context);
    if (!value) {
      return nullptr;
    }
    if (value->IsCssWideKeyword() || IsA<CssUnparsedDeclarationValue>(*value)) {
      return style_values.size() == 1 ? value : nullptr;
    }
    if (value->type() == CssValue::Type::kValueList) {
      const CssValueList::Values& inner = To<CssValueList>(*value).values();
      items.insert(items.end(), inner.begin(), inner.end());
    } else {
      items.push_back(std::move(value));
    }
  }
  return base::MakeRefCounted<CssValueList>(SeparatorOf(name.id()),
                                            std::move(items));
}

}  // namespace

StylePropertyMap::StylePropertyMap() = default;

StylePropertyMap::~StylePropertyMap() = default;

const bindings::WrapperTypeInfo* StylePropertyMap::GetWrapperTypeInfo() const {
  return &bindings::V8StylePropertyMap::kWrapperTypeInfo;
}

uint32_t StylePropertyMap::Size() const {
  const CssPropertyValueSet* const declarations = Declarations();
  return declarations ? base::checked_cast<uint32_t>(declarations->size()) : 0;
}

void StylePropertyMap::Set(const std::u16string& property,
                           const std::vector<Value>& values,
                           bindings::ExceptionState& exception_state) {
  const std::optional<CssPropertyName> name =
      CssPropertyName::From(property, Features());
  // A descriptor is no property, although Blink keeps it as one.
  if (!name || (!name->IsCustomProperty() &&
                !CssProperty::Get(name->id()).IsProperty())) {
    ThrowInvalidName("Invalid propertyName: ", property, exception_state);
    return;
  }
  // That of the receiver, as Blink's bindings give an operation of an
  // instance.
  const scoped_refptr<const CssParserContext> context =
      ParserContextOf(ExecutionContext::OfReceiver());
  const CssProperty* const longhand =
      name->IsCustomProperty() ? nullptr : &CssProperty::Get(name->id());
  if (longhand && longhand->IsShorthand()) {
    SetShorthand(name->id(), values, *context, exception_state);
    return;
  }
  scoped_refptr<const CssValue> value =
      longhand && longhand->IsRepeated() ? CoerceList(*name, values, *context)
                                         : CoerceValue(*name, values, *context);
  if (!value) {
    ThrowInvalidType(exception_state);
    return;
  }
  SetLonghand(*name, std::move(value));
}

void StylePropertyMap::SetShorthand(CssPropertyId shorthand,
                                    const std::vector<Value>& values,
                                    const CssParserContext& context,
                                    bindings::ExceptionState& exception_state) {
  std::u16string text;
  if (values.size() == 1) {
    if (CSSStyleValue* const* const value =
            std::get_if<CSSStyleValue*>(&values[0])) {
      if (PropertyTakes(CssPropertyName(shorthand), **value)) {
        text = (*value)->ToString();
      }
    } else {
      text = std::get<std::u16string>(values[0]);
    }
  }
  bool is_set = false;
  if (!text.empty()) {
    Change([&](MutableCssPropertyValueSet& declarations) {
      const SetResult result = ParseCssValue(
          declarations, shorthand, text, /*important=*/false, *ParserContext());
      is_set = result != SetResult::kParseError;
      // The same value counts as a change too.
      return is_set ? SetResult::kChangedPropertySet : result;
    });
  }
  if (!is_set) {
    ThrowInvalidType(exception_state);
  }
}

void StylePropertyMap::SetLonghand(const CssPropertyName& name,
                                   scoped_refptr<const CssValue> value) {
  // Whatever parsed the value did not know where it goes.
  if (MayNameImage(*value)) {
    ParserContext()->DidNameImage();
  }
  if (name.id() == CssPropertyId::kAnimationName ||
      name.id() == CssPropertyId::kTransitionDelay ||
      name.id() == CssPropertyId::kTransitionDuration) {
    ParserContext()->DidUseAnimation();
  }
  if (name.id() == CssPropertyId::kScrollSnapType ||
      name.id() == CssPropertyId::kScrollInitialTarget) {
    ParserContext()->DidNameScrollSnapping();
  }
  if (MayLockDisplay(name.id(), *value)) {
    ParserContext()->DidNameDisplayLock();
  }
  Change([&](MutableCssPropertyValueSet& declarations) {
    declarations.SetLonghandProperty(CssPropertyValue(name, value));
    return SetResult::kChangedPropertySet;
  });
}

void StylePropertyMap::Append(const std::u16string& property,
                              const std::vector<Value>& values,
                              bindings::ExceptionState& exception_state) {
  if (values.empty()) {
    return;
  }
  const std::optional<CssPropertyName> name =
      CssPropertyName::From(property, Features());
  if (!name) {
    ThrowInvalidName("Invalid propertyName: ", property, exception_state);
    return;
  }
  if (name->IsCustomProperty()) {
    exception_state.ThrowTypeError(
        "Appending to custom properties is not supported");
    return;
  }
  if (!CssProperty::Get(name->id()).IsRepeated()) {
    exception_state.ThrowTypeError("Property does not support multiple values");
    return;
  }
  CssValueList::Separator separator = SeparatorOf(name->id());
  CssValueList::Values items;
  if (const scoped_refptr<const CssValue> current = ValueOf(*name)) {
    if (IsA<CssUnparsedDeclarationValue>(*current) ||
        current->type() == CssValue::Type::kPendingSubstitution) {
      exception_state.ThrowTypeError(
          "Cannot append to a list containing a variable reference");
      return;
    }
    // Such as a CSS-wide keyword:
    // https://github.com/w3c/css-houdini-drafts/issues/823
    const auto* const list = DynamicTo<CssValueList>(current);
    if (!list) {
      exception_state.ThrowTypeError(
          "Cannot append to something that is not a list");
      return;
    }
    separator = list->separator();
    items = list->values();
  }
  const scoped_refptr<const CssValue> appended = CoerceList(
      *name, values, *ParserContextOf(ExecutionContext::OfReceiver()));
  const auto* const list = DynamicTo<CssValueList>(appended);
  if (!list) {
    ThrowInvalidType(exception_state);
    return;
  }
  items.insert(items.end(), list->begin(), list->end());
  SetLonghand(*name,
              base::MakeRefCounted<CssValueList>(separator, std::move(items)));
}

void StylePropertyMap::Remove(const std::u16string& property,
                              bindings::ExceptionState& exception_state) {
  const bindings::RuntimeFeatureSet& features = Features();
  const std::optional<CssPropertyName> name =
      CssPropertyName::From(property, features);
  if (!name) {
    ThrowInvalidName("Invalid property name: ", property, exception_state);
    return;
  }
  Change([&](MutableCssPropertyValueSet& declarations) {
    return declarations.RemoveProperty(*name, features)
               ? SetResult::kChangedPropertySet
               : SetResult::kUnchanged;
  });
}

scoped_refptr<const CssValue> StylePropertyMap::ValueOf(
    const CssPropertyName& name) const {
  const CssPropertyValueSet* const declarations = Declarations();
  return declarations ? declarations->GetPropertyCssValue(name) : nullptr;
}

std::u16string StylePropertyMap::ShorthandText(CssPropertyId shorthand) const {
  const CssPropertyValueSet* const declarations = Declarations();
  return declarations ? declarations->GetPropertyValue(
                            CssPropertyName(shorthand), Features())
                      : std::u16string();
}

std::vector<StylePropertyMapReadOnly::Entry> StylePropertyMap::Entries() const {
  std::vector<Entry> entries;
  if (const CssPropertyValueSet* const declarations = Declarations()) {
    for (const CssPropertyValue& declaration : declarations->Properties()) {
      entries.emplace_back(declaration.name(), declaration.ValueRef());
    }
  }
  return entries;
}

DeclaredStylePropertyMap::DeclaredStylePropertyMap(CSSStyleRule& owner_rule)
    : owner_rule_(&owner_rule) {}

DeclaredStylePropertyMap::~DeclaredStylePropertyMap() = default;

void DeclaredStylePropertyMap::Trace(cppgc::Visitor* visitor) const {
  StylePropertyMap::Trace(visitor);
  visitor->Trace(owner_rule_);
}

void DeclaredStylePropertyMap::Clear() {
  Change([](MutableCssPropertyValueSet& declarations) {
    declarations.Clear();
    return SetResult::kChangedPropertySet;
  });
}

const CssPropertyValueSet* DeclaredStylePropertyMap::Declarations() const {
  return owner_rule_ ? &To<StyleRule>(owner_rule_->Rule()).Properties()
                     : nullptr;
}

void DeclaredStylePropertyMap::Change(
    base::FunctionRef<SetResult(MutableCssPropertyValueSet&)> change) {
  if (owner_rule_) {
    owner_rule_->ChangeDeclarations(change);
  }
}

scoped_refptr<const CssParserContext> DeclaredStylePropertyMap::ParserContext()
    const {
  return owner_rule_->ParserContext();
}

InlineStylePropertyMap::InlineStylePropertyMap(Element& owner_element)
    : owner_element_(&owner_element) {}

InlineStylePropertyMap::~InlineStylePropertyMap() = default;

void InlineStylePropertyMap::Trace(cppgc::Visitor* visitor) const {
  StylePropertyMap::Trace(visitor);
  visitor->Trace(owner_element_);
}

void InlineStylePropertyMap::Clear() {
  owner_element_->ChangeInlineStyle([this] {
    if (!owner_element_->InlineStyle()) {
      return SetResult::kUnchanged;
    }
    owner_element_->InlineStyleToChange().Clear();
    return SetResult::kChangedPropertySet;
  });
}

std::vector<StylePropertyMapReadOnly::Entry> InlineStylePropertyMap::Entries()
    const {
  owner_element_->InlineStyleForScript();
  return StylePropertyMap::Entries();
}

const CssPropertyValueSet* InlineStylePropertyMap::Declarations() const {
  return owner_element_->InlineStyle();
}

void InlineStylePropertyMap::Change(
    base::FunctionRef<SetResult(MutableCssPropertyValueSet&)> change) {
  owner_element_->ChangeInlineStyle(
      [&] { return change(owner_element_->InlineStyleToChange()); });
}

scoped_refptr<const CssParserContext> InlineStylePropertyMap::ParserContext()
    const {
  return owner_element_->GetDocument().ElementSheetParserContext();
}

}  // namespace mitto
