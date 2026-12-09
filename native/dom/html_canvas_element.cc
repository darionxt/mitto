#include "mitto/dom/html_canvas_element.h"

#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/bindings/runtime_features.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_html_canvas_element.h"
#include "mitto/dom/html_parser_idioms.h"
#include "mitto/dom/html_plugin_element.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

constexpr uint32_t kDefaultWidth = 300;
constexpr uint32_t kDefaultHeight = 150;

}  // namespace

// static
uint32_t HTMLCanvasElement::Dimension(const Element& element,
                                      std::u16string_view name,
                                      uint32_t default_value) {
  // Blink's Reset(): an attribute that is not a non-negative integer of at
  // most 2147483647 gives the default.
  const std::u16string* value = element.FindAttribute(name);
  const std::optional<uint32_t> parsed =
      value ? ParseHTMLNonNegativeInteger(*value) : std::nullopt;
  return parsed && *parsed <= 0x7fffffffu ? *parsed : default_value;
}

// static
HTMLCanvasElement* HTMLCanvasElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLCanvasElement>(document);
}

HTMLCanvasElement::HTMLCanvasElement(Document& document)
    : HTMLElement(document, u"canvas") {}

const bindings::WrapperTypeInfo* HTMLCanvasElement::GetWrapperTypeInfo() const {
  return &bindings::V8HTMLCanvasElement::kWrapperTypeInfo;
}

uint32_t HTMLCanvasElement::Width() const {
  return Dimension(*this, u"width", kDefaultWidth);
}

void HTMLCanvasElement::SetWidth(uint32_t value,
                                 bindings::ExceptionState& exception_state) {
  // Blink's SetUnsignedIntegralAttribute() with the canvas's default.
  SetAttributeWithoutValidation(
      u"width",
      base::NumberToString16(value > 0x7fffffffu ? kDefaultWidth : value));
}

uint32_t HTMLCanvasElement::Height() const {
  return Dimension(*this, u"height", kDefaultHeight);
}

void HTMLCanvasElement::SetHeight(uint32_t value,
                                  bindings::ExceptionState& exception_state) {
  SetAttributeWithoutValidation(
      u"height",
      base::NumberToString16(value > 0x7fffffffu ? kDefaultHeight : value));
}

void HTMLCanvasElement::AttributeChanged(const QualifiedName& name,
                                         const std::u16string* old_value,
                                         const std::u16string* new_value) {
  HTMLElement::AttributeChanged(name, old_value, new_value);
  if (name.namespace_uri || name.local_name != u"content") {
    return;
  }
  v8::Isolate* const isolate = v8::Isolate::TryGetCurrent();
  const bindings::RuntimeFeatureSet* const features =
      isolate ? bindings::PerIsolateData::FeaturesOf(isolate) : nullptr;
  if (!features ||
      !features->IsEnabled(bindings::RuntimeFeature::kCanvasDrawElement)) {
    return;
  }
  const auto drawable = [](const std::u16string* value) {
    return value && base::EqualsCaseInsensitiveASCII(*value, u"drawable");
  };
  if (drawable(old_value) != drawable(new_value)) {
    HTMLPlugInElement::ReattachPluginElementsIn(*this);
  }
}

}  // namespace mitto
