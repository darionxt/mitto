#include "mitto/style/style_builder.h"

#include <string_view>

#include "base/check.h"
#include "base/memory/scoped_refptr.h"
#include "base/notreached.h"
#include "mitto/css/css_invalid_variable_value.h"
#include "mitto/css/css_unparsed_declaration_value.h"
#include "mitto/css/css_variable_data.h"
#include "mitto/css/css_wide_keyword_value.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/style_builder_table.h"

namespace mitto {

namespace {

enum class Choice { kInitial, kInherited, kValue };

// What the CSS-wide keyword `value`, or a value of the property's own, asks
// for.
Choice ChoiceOf(const CssPropertyRef& property,
                const CssValue& value,
                StyleResolverState& state) {
  const auto* const keyword = DynamicTo<CssWideKeywordValue>(&value);
  if (!keyword) {
    return Choice::kValue;
  }
  const bool is_inherited = property.IsInherited() || state.is_for_highlight();
  const bool has_parent = &state.parent_style() != &state.initial_style();
  switch (keyword->value_id()) {
    case CssValueId::kInitial:
      return Choice::kInitial;
    case CssValueId::kInherit:
      if (!has_parent) {
        return Choice::kInitial;
      }
      if (!is_inherited) {
        state.builder().SetHasExplicitInheritance();
        state.parent_style().SetChildHasExplicitInheritance();
      }
      return Choice::kInherited;
    case CssValueId::kUnset:
      return has_parent && is_inherited ? Choice::kInherited : Choice::kInitial;
    default:
      NOTREACHED() << "The cascade has replaced every other keyword.";
  }
}

void ApplyCustomProperty(std::u16string_view name,
                         const CssValue& value,
                         Choice choice,
                         StyleResolverState& state) {
  const CssVariableData* data = nullptr;
  switch (choice) {
    case Choice::kInitial:
      break;
    case Choice::kInherited:
      data = state.parent_style().GetVariableData(name);
      break;
    case Choice::kValue:
      if (!DynamicTo<CssInvalidVariableValue>(&value)) {
        data = &To<CssUnparsedDeclarationValue>(value).VariableData();
      }
      break;
  }
  if (choice != Choice::kInherited) {
    state.builder().SetHasVariableDeclaration();
  }
  state.builder().SetVariableData(name, base::WrapRefCounted(data),
                                  /*is_inherited_property=*/true);
}

}  // namespace

void ApplyProperty(const CssPropertyRef& property,
                   const CssValue& value,
                   StyleResolverState& state) {
  DCHECK(!(property.Flags() &
           (CssProperty::kShorthand | CssProperty::kSurrogate)));
  const Choice choice = ChoiceOf(property, value, state);
  if (property.IsCustomProperty()) {
    ApplyCustomProperty(property.custom_property_name(), value, choice, state);
    return;
  }
  switch (choice) {
    case Choice::kInitial:
      ApplyInitial(property.id(), state);
      return;
    case Choice::kInherited:
      ApplyInherit(property.id(), state);
      return;
    case Choice::kValue:
      ApplyValue(property.id(), state, value);
      return;
  }
}

}  // namespace mitto
