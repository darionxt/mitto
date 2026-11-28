#include "mitto/dom/xpath_value.h"

#include <cmath>
#include <limits>
#include <string>
#include <utility>

#include "base/notreached.h"
#include "base/third_party/double_conversion/double-conversion/double-conversion.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/xpath_expression_node.h"
#include "mitto/dom/xpath_util.h"

namespace mitto::xpath {

namespace {

// WTF's IsAsciiSpace(), which StringToDouble() skips first.
bool IsAsciiSpace(char16_t c) {
  return c == ' ' || (c >= 0x9 && c <= 0xD);
}

// WTF's String::SimplifyWhiteSpace(): each run of whitespace becomes one
// space, and none is left at either end.
std::u16string SimplifyWhiteSpace(const std::u16string& text) {
  std::u16string result;
  result.reserve(text.size());
  bool pending_space = false;
  for (const char16_t c : text) {
    if (IsSpaceOrNewline(c)) {
      pending_space = !result.empty();
      continue;
    }
    if (pending_space) {
      result.push_back(' ');
      pending_space = false;
    }
    result.push_back(c);
  }
  return result;
}

// WTF's String::Number(double): at most six significant digits, as printf's
// "%.6g" gives them, with the trailing zeros of a number without an exponent
// dropped.
std::u16string NumberToString(double value) {
  char buffer[128];
  double_conversion::StringBuilder builder(buffer, sizeof(buffer));
  double_conversion::DoubleToStringConverter::EcmaScriptConverter().ToPrecision(
      value, 6, &builder);
  std::string text(builder.Finalize());
  if (text.find('e') == std::string::npos &&
      text.find('.') != std::string::npos) {
    while (text.back() == '0') {
      text.pop_back();
    }
    if (text.back() == '.') {
      text.pop_back();
    }
  }
  return std::u16string(text.begin(), text.end());
}

}  // namespace

std::optional<double> StringToDouble(std::u16string_view text) {
  size_t leading_spaces = 0;
  while (leading_spaces < text.size() && IsAsciiSpace(text[leading_spaces])) {
    ++leading_spaces;
  }
  // WTF's ParseDouble() reads a character outside ASCII as a NUL.
  std::string ascii;
  ascii.reserve(text.size() - leading_spaces);
  for (const char16_t c : text.substr(leading_spaces)) {
    ascii.push_back(c < 0x80 ? static_cast<char>(c) : '\0');
  }
  static const double_conversion::StringToDoubleConverter converter(
      double_conversion::StringToDoubleConverter::ALLOW_LEADING_SPACES |
          double_conversion::StringToDoubleConverter::ALLOW_TRAILING_JUNK,
      0.0, 0, nullptr, nullptr);
  int parsed_length = 0;
  const double number = converter.StringToDouble(
      ascii.data(), static_cast<int>(ascii.size()), &parsed_length);
  if (!parsed_length || static_cast<size_t>(parsed_length) != ascii.size()) {
    return std::nullopt;
  }
  return number;
}

ValueData::ValueData() : node_set_(NodeSet::Create()) {}

ValueData::ValueData(const NodeSet& node_set)
    : node_set_(NodeSet::Create(node_set)) {}

ValueData::ValueData(NodeSet* node_set) : node_set_(node_set) {}

ValueData::ValueData(std::u16string string)
    : string_(std::move(string)), node_set_(NodeSet::Create()) {}

ValueData::~ValueData() = default;

void ValueData::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(node_set_);
}

Value::Value(double value) : type_(kNumberValue), number_(value) {}

Value::Value(bool value) : type_(kBooleanValue), bool_(value) {}

Value::Value(std::u16string value)
    : type_(kStringValue),
      data_(bindings::MakeGarbageCollected<ValueData>(std::move(value))) {}

Value::Value(const NodeSet& value)
    : type_(kNodeSetValue),
      data_(bindings::MakeGarbageCollected<ValueData>(value)) {}

Value::Value(Node* value)
    : type_(kNodeSetValue), data_(bindings::MakeGarbageCollected<ValueData>()) {
  data_->GetNodeSet().Append(value);
}

Value::Value(NodeSet* value, AdoptTag)
    : type_(kNodeSetValue),
      data_(bindings::MakeGarbageCollected<ValueData>(value)) {}

Value::Value(const Value& other) = default;

Value& Value::operator=(const Value& other) = default;

Value::~Value() = default;

void Value::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(data_);
}

const NodeSet& Value::ToNodeSet(EvaluationContext* context) const {
  if (!IsNodeSet() && context) {
    *context->had_type_conversion_error = true;
  }
  if (!data_) {
    // A number or a boolean, whose node-set is empty.
    data_ = bindings::MakeGarbageCollected<ValueData>();
  }
  return data_->GetNodeSet();
}

NodeSet& Value::ModifiableNodeSet(EvaluationContext& context) {
  if (!IsNodeSet()) {
    *context.had_type_conversion_error = true;
    // A node-set of its own, where Blink's changes the empty one that a
    // string shares with the literal it came from, which a compiled
    // expression would then keep the nodes of.
    data_ = bindings::MakeGarbageCollected<ValueData>();
  }
  if (!data_) {
    data_ = bindings::MakeGarbageCollected<ValueData>();
  }
  type_ = kNodeSetValue;
  return data_->GetNodeSet();
}

bool Value::ToBoolean() const {
  switch (type_) {
    case kNodeSetValue:
      return !data_->GetNodeSet().IsEmpty();
    case kBooleanValue:
      return bool_;
    case kNumberValue:
      return number_ && !std::isnan(number_);
    case kStringValue:
      return !data_->string().empty();
  }
  NOTREACHED();
}

double Value::ToNumber() const {
  switch (type_) {
    case kNodeSetValue:
      return Value(ToString()).ToNumber();
    case kNumberValue:
      return number_;
    case kStringValue: {
      const std::u16string text = SimplifyWhiteSpace(data_->string());
      // StringToDouble() reads an exponent, which XPath has none of.
      for (const char16_t c : text) {
        if (!(c >= '0' && c <= '9') && c != '.' && c != '-') {
          return std::numeric_limits<double>::quiet_NaN();
        }
      }
      return StringToDouble(text).value_or(
          std::numeric_limits<double>::quiet_NaN());
    }
    case kBooleanValue:
      return bool_;
  }
  NOTREACHED();
}

std::u16string Value::ToString() const {
  switch (type_) {
    case kNodeSetValue:
      if (data_->GetNodeSet().IsEmpty()) {
        return std::u16string();
      }
      return StringValue(data_->GetNodeSet().FirstNode());
    case kStringValue:
      return data_->string();
    case kNumberValue:
      if (std::isnan(number_)) {
        return u"NaN";
      }
      if (number_ == 0) {
        return u"0";
      }
      if (std::isinf(number_)) {
        return std::signbit(number_) ? u"-Infinity" : u"Infinity";
      }
      return NumberToString(number_);
    case kBooleanValue:
      return bool_ ? u"true" : u"false";
  }
  NOTREACHED();
}

}  // namespace mitto::xpath
