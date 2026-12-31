// Which styles a change of a document makes the StyleEngine renew: all that it
// can concern, which a full renewal shows, and not many more.

#include "mitto/dom/style_invalidation.h"

#include <stdint.h>

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/containers/span.h"
#include "base/functional/bind.h"
#include "base/functional/callback.h"
#include "base/memory/scoped_refptr.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_split.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_selector.h"
#include "mitto/css/css_value.h"
#include "mitto/dom/character_data.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_form_control_element.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/html_names.h"
#include "mitto/dom/html_text_area_element.h"
#include "mitto/dom/input_type.h"
#include "mitto/dom/node.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/style_engine.h"
#include "mitto/dom/style_version.h"
#include "mitto/dom/text.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/computed_value.h"
#include "mitto/test/dom/styled_document.h"
#include "mitto/test/unit_test.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

using Style = scoped_refptr<const ComputedStyle>;

// Whether each of the elements has the same style object as before the change.
template <typename Change>
std::string Kept(const StyledDocument& document,
                 std::u16string_view ids,
                 Change change) {
  std::vector<Style> before;
  for (const char16_t id : ids) {
    before.emplace_back(&document.StyleOf(std::u16string_view(&id, 1u)));
  }
  change();
  std::string kept;
  for (size_t i = 0; i < ids.size(); ++i) {
    if (&document.StyleOf(ids.substr(i, 1)) == before[i].get()) {
      kept += static_cast<char>(ids[i]);
    }
  }
  return kept;
}

void Set(const StyledDocument& document,
         std::u16string_view id,
         std::u16string_view name,
         std::u16string_view value) {
  document.ById(id).SetAttributeWithoutValidation(name, std::u16string(value));
}

void Remove(Node& node) {
  bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
  node.Remove(exception_state);
}

void Insert(Node& parent, Node& child, Node* next) {
  bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
  parent.InsertBefore(&child, next, exception_state);
}

// The same numbers in each run, by a linear congruential generator.
class Numbers {
 public:
  explicit Numbers(uint32_t seed) : state_(seed) {}

  size_t Below(size_t end) {
    state_ = state_ * 6364136223846793005u + 1442695040888963407u;
    return static_cast<size_t>(state_ >> 33) % end;
  }
  template <typename T, size_t size>
  const T& Of(const std::array<T, size>& values) {
    return base::span(values)[Below(size)];
  }

 private:
  uint64_t state_;
};

constexpr std::u16string_view kMarkup =
    u"<style id=extra></style>"
    u"<div id=root class=a><section class=b><p class=c>one<i></i><b></b></p>"
    u"<p class='a d'><i class=e><b class=c></b></i><u></u></p></section>"
    u"<div class='b e'><p><b class=a></b><i class=d></i></p>two<u></u></div>"
    u"<ul class=c><li><b></b></li><li class=d></li><li></li></ul>"
    u"<div id=host class=b><template shadowrootmode=open><style>"
    u":host(.a) .in { color: olive } :host-context(.c) .in { order: 4 }"
    u".a slot::slotted(.b) { order: 5 } ::slotted(*) { letter-spacing: 2px }"
    u".in + .in { order: 6 } :host { text-indent: 7px }"
    u"</style><p class=in></p><div class=a><slot></slot></div>"
    u"<p class=in part=x></p></template><p class=b></p><i></i></div>"
    u"<details class=d><summary class=b></summary><p class=a></p></details>"
    u"<select required><button></button><div></div><option><option class=b>c"
    u"</select><form id=f class=b><fieldset class=c><p class=a><input required>"
    u"</p><input type=radio name=r class=d><button class=e></button></fieldset>"
    u"<p class=a></p></form><input type=radio name=r form=f><input form=f>"
    u"</div>";

// Rules whose styles stay apart from one another.
constexpr std::u16string_view kRules =
    u".a { color: red } .a .b { color: green } .b > .c { font-size: 1.5em }"
    u".c + .d { margin-top: 1px } .d ~ .a { padding-left: 2px }"
    u".a:not(.b .c) { word-spacing: 2px } :is(.a + .b, #x) .d { order: 3 }"
    u"#y { --v: 5 } .c { width: calc(var(--v, 2) * 1px) } #x#y { --w: 1 }"
    u"[x-n] .a { z-index: 2 } .b { flex-grow: attr(x-n type(<number>), 7) }"
    u"[data-n] { z-index: 1 } [title=t] + * { opacity: 0.5 }"
    u".d { height: attr(data-n type(<length>), 7px) } .e { font-size: 2rem }"
    u".a::before { content: attr(title); color: blue }"
    u".b .a::before { color: lime } .c::selection { color: red }"
    u".a .c::selection { color: green } .d::details-content { color: teal }"
    u"@layer { .e { background-color: purple } }"
    u"@scope (.b) to (.c) { .d { background-color: teal } }"
    u"::part(x) { order: 9 } .e::part(x) { order: 10 }"
    u".d { display: contents } .e .d { line-height: 2 }"
    u".b .e { forced-color-adjust: none; border-color: light-dark(red, blue) }"
    u"select:invalid { left: 3px } :valid > .b { right: 3px }"
    u"form:invalid + .a { bottom: 3px } fieldset:invalid { top: 3px }"
    u"fieldset:valid .c { bottom: 4px } input:invalid { right: 4px }";

constexpr auto kSheets = std::to_array<std::u16string_view>({
    u"",
    // Those that a change of children concerns.
    u".e:first-child { left: 1px } .b:last-child { left: 2px }"
    u":nth-child(2n of .a) { right: 1px } i:only-child { right: 2px }"
    u":nth-last-child(2) { top: 1px } b:first-of-type { top: 2px }"
    u"p:empty { bottom: 1px } :empty + u { bottom: 2px }",
    u".c:has(.a) { left: 1px } .b:has(+ .d) p { left: 2px }",
    u"@container style(--v: 5) { .c { left: 1px } }"
    u"@container style(--v > 4) { i { top: 1px } }"
    u"b { left: "
    u"calc(sibling-index() * 1px); right: if(style(--v: 5): 1px; else: 2px) }",
    u":dir(rtl) { left: 1px } :lang(de) { right: 1px }",
    // Those that ask for more of a control than whether it is valid.
    u":default { left: 1px } :default + * { left: 2px }"
    u"input:indeterminate { left: 4px } :checked ~ .a { left: 5px }",
});

constexpr auto kClasses =
    std::to_array<std::u16string_view>({u"a", u"b", u"c", u"d", u"e"});
constexpr auto kTags = std::to_array<std::u16string_view>(
    {u"p", u"i", u"b", u"u", u"div", u"li", u"hr", u"option", u"details",
     u"summary", u"style", u"button", u"fieldset", u"legend", u"form", u"input",
     u"textarea", u"select"});
constexpr auto kInlineStyles = std::to_array<std::u16string_view>(
    {u"", u"color: navy", u"display: none", u"display: contents",
     u"display: grid", u"display: ruby", u"display: inline", u"--v: 5",
     u"--v: 4", u"font-size: 11px", u"order: 1", u"color-scheme: dark",
     u"color-scheme: light", u"direction: rtl", u"zoom: 2"});
constexpr auto kAttributes =
    std::to_array<std::pair<std::u16string_view, std::u16string_view>>({
        {u"title", u"t"},      {u"title", u"u"},         {u"data-n", u"3px"},
        {u"data-n", u"4px"},   {u"data-m", u"1"},        {u"id", u"x"},
        {u"id", u"y"},         {u"dir", u"rtl"},         {u"dir", u"auto"},
        {u"lang", u"de"},      {u"hidden", u""},         {u"open", u""},
        {u"align", u"center"}, {u"part", u"x"},          {u"disabled", u""},
        {u"required", u""},    {u"type", u"radio"},      {u"type", u"submit"},
        {u"name", u"r"},       {u"checked", u""},        {u"form", u"x"},
        {u"form", u"f"},       {u"viewBox", u"0 0 1 1"}, {u"x-n", u"1"},
    });
constexpr auto kTexts = std::to_array<std::u16string_view>(
    {u"", u"text", u"א", u"p { color: gray }"});
constexpr auto kValues =
    std::to_array<std::u16string_view>({u"", u"1", u"3", u"7"});
constexpr auto kPseudoElements = std::to_array<PseudoId>(
    {kPseudoIdBefore, kPseudoIdSelection, kPseudoIdDetailsContent});

// Forms and fieldsets in one another and beside each other, for controls that
// come and go.
constexpr std::u16string_view kFormMarkup =
    u"<div class=a><form id=f class=b><fieldset class=c><p class=a></p><input>"
    u"</fieldset><p class=b><button></button></p><input type=radio name=r>"
    u"</form><p class=c></p><form id=g class=a><p class=c><button></button></p>"
    u"</form><fieldset class=b><form class=c><p class=a></p></form><p class=d>"
    u"</p><fieldset><p class=b></p></fieldset><input type=radio name=r>"
    u"</fieldset><p class=a></p><select><button></button><div></div>"
    u"<option value=v></select></div>";

// Rules that go by controls, each sheet by another kind of them, as a rule with
// :default or :has() makes every control renew all.
constexpr auto kFormSheets = std::to_array<std::u16string_view>({
    u":invalid { left: 1px } :valid { right: 1px }",
    u":valid p { left: 1px } fieldset:valid ~ .a { right: 1px }",
    u"form:invalid + * { left: 1px } :invalid p { right: 1px }"
    u"fieldset:invalid ~ .a p { top: 1px }",
    u":nth-child(2 of :invalid) { left: 1px } p:last-of-type { right: 1px }"
    u":nth-last-child(2) { top: 1px }",
    u":default { left: 1px } :default ~ * { right: 1px }",
    u":indeterminate { left: 1px } :checked + * { right: 1px }"
    u":invalid { top: 1px }",
    u":has(:invalid) { left: 1px } p:has(~ :default) { right: 1px }",
    u":placeholder-shown { left: 1px } :placeholder-shown ~ * { right: 1px }"
    u":in-range { top: 1px } :out-of-range + * { bottom: 1px }"
    u":user-invalid { left: 2px } :user-valid + * { right: 2px }",
});
// A control, or what can hold one, with its attributes. Radio buttons of one
// group and the forms' buttons come often, as each changes others of its kind.
constexpr auto kNewControls =
    std::to_array<std::pair<std::u16string_view, std::u16string_view>>({
        {u"input", u""},
        {u"input", u"required="},
        {u"input", u"required= form=f"},
        {u"input", u"required= form=g"},
        {u"input", u"placeholder=x"},
        {u"input", u"type=number min=2 max=5 required="},
        {u"input", u"type=checkbox checked="},
        {u"input", u"type=radio name=r"},
        {u"input", u"type=radio name=r required="},
        {u"input", u"type=radio name=r checked="},
        {u"input", u"type=radio name=r required= form=f"},
        {u"input", u"type=radio name=r checked= form=g"},
        {u"input", u"type=submit"},
        {u"button", u""},
        {u"button", u"form=f"},
        {u"button", u"form=g disabled="},
        {u"select", u"required="},
        {u"select", u"required= form=f"},
        {u"textarea", u"required="},
        {u"textarea", u"placeholder=x"},
        {u"form", u""},
        {u"p", u""},
    });

// Rules that go by what the mouse is over.
constexpr auto kHoverSheets = std::to_array<std::u16string_view>({
    u".a:hover { left: 1px }",
    u".a:hover p { left: 1px } .b:hover { color: red }",
    u":hover + .c { left: 1px } .d:hover ~ * { right: 1px }",
    u".b:not(:hover) { left: 1px } :is(:hover, .c) .a { right: 1px }",
    u".c:has(:hover) { left: 1px } .a:has(+ :hover) p { right: 1px }",
    u":host(:hover) .a { left: 1px } ::slotted(:hover) { right: 1px }",
    u".a:hover::before { left: 1px } .b:hover::selection { color: red }",
    u":nth-child(2 of :hover) { left: 1px }",
});

// Changes a document at random and reads styles in between.
class RandomChanges {
 public:
  RandomChanges(const StyledDocument& document, uint32_t seed)
      : document_(document), numbers_(seed), rules_(Elements()[2]) {}

  // The elements of the document and of the page's shadow trees.
  std::vector<cppgc::Persistent<Element>> Elements() const {
    std::vector<cppgc::Persistent<Element>> elements;
    AddElements(**document_, elements);
    return elements;
  }

  void Change() {
    std::vector<cppgc::Persistent<Element>> elements = Elements();
    Element& element = AnyOf(elements);
    switch (numbers_.Below(10)) {
      case 0:
      case 1:
      case 2:
        ToggleClass(element);
        return;
      case 3: {
        const auto& [name, value] = numbers_.Of(kAttributes);
        Log(element, {name, u"=", value});
        element.SetAttributeWithoutValidation(name, std::u16string(value));
        return;
      }
      case 4: {
        const std::u16string name(numbers_.Of(kAttributes).first);
        Log(element, {u"no ", name});
        element.RemoveAttribute(name);
        return;
      }
      case 5: {
        const std::u16string_view style = numbers_.Of(kInlineStyles);
        Log(element, {u"style=", style});
        element.SetAttributeWithoutValidation(u"style", std::u16string(style));
        return;
      }
      case 6: {
        const std::u16string_view tag = numbers_.Of(kTags);
        Element& parent = AnyParentOf(elements);
        Log(parent, {u"new ", tag, u" in"});
        Element& child =
            *(*document_)
                 ->CreateElement(html_names::kXhtmlNamespace, std::nullopt,
                                 std::u16string(tag));
        ToggleClass(child);
        Insert(parent, child, ChildOf(parent));
        return;
      }
      case 7:
        // The tree stays as large as it is.
        if (elements.size() > 70) {
          Log(element, {u"remove"});
          Remove(element);
        }
        return;
      case 8: {
        Element& parent = AnyParentOf(elements);
        if (!element.IsHostIncludingInclusiveAncestorOf(parent)) {
          Node* const next = ChildOf(parent);
          Log(element, {u"move"});
          Log(parent, {u"to"});
          Insert(parent, element, next == &element ? nullptr : next);
        }
        return;
      }
      case 9:
        ChangeText(AnyParentOf(elements));
        return;
    }
  }

  // Only lets controls and what holds them come, go and move, and gives fields
  // other values, as a change of most attributes renews every style and would
  // hide what these leave out.
  void ChangeControls() {
    std::vector<cppgc::Persistent<Element>> elements = Elements();
    Element& element = AnyOf(elements);
    Element& parent = AnyParentOf(elements);
    switch (numbers_.Below(5)) {
      case 0: {
        Element& child = NewControl();
        if (numbers_.Below(2) == 0) {
          Insert(child, NewControl(), nullptr);
        }
        Log(parent, {u"new ", child.LocalName(), u" in"});
        Insert(parent, child, ChildOf(parent));
        return;
      }
      case 1:
        // The forms that attributes name stay, with what holds them.
        if (elements.size() > 30 &&
            !element.IsHostIncludingInclusiveAncestorOf(
                document_->ById(u"f")) &&
            !element.IsHostIncludingInclusiveAncestorOf(
                document_->ById(u"g"))) {
          Log(element, {u"remove"});
          Remove(element);
        }
        return;
      case 2:
        if (!element.IsHostIncludingInclusiveAncestorOf(parent)) {
          Node* const next = ChildOf(parent);
          Log(element, {u"move"});
          Log(parent, {u"to"});
          Insert(parent, element, next == &element ? nullptr : next);
        }
        return;
      case 3:
      case 4:
        ChangeValue(elements);
        return;
    }
  }

  // Only lets the mouse come and go, and classes, which change few styles.
  void ChangeHover() {
    std::vector<cppgc::Persistent<Element>> elements = Elements();
    Element& element = AnyOf(elements);
    if (numbers_.Below(4) == 0) {
      ToggleClass(element);
      return;
    }
    Log(element, {element.IsHovered() ? u"leave" : u"enter"});
    element.SetHovered(!element.IsHovered());
  }

  // Reads the style of one element, or of all.
  void Read() {
    if (numbers_.Below(4) == 0) {
      (*document_).Engine().UpdateStyles();
      return;
    }
    const std::vector<cppgc::Persistent<Element>> elements = Elements();
    Element& element = *elements[numbers_.Below(elements.size())];
    (*document_).Engine().EnsureComputedStyle(element);
  }

  const std::string& log() const { return log_; }

 private:
  static void AddElements(Node& root,
                          std::vector<cppgc::Persistent<Element>>& elements) {
    for (Node* node = &root; node; node = node->NextInTree(&root)) {
      if (!node->IsElementNode()) {
        continue;
      }
      auto& element = static_cast<Element&>(*node);
      elements.emplace_back(&element);
      if (ShadowRoot* const shadow_root = element.AuthorShadowRoot()) {
        AddElements(*shadow_root, elements);
      }
    }
  }

  // One of kNewControls, in no document yet.
  Element& NewControl() {
    const auto& [tag, attributes] = numbers_.Of(kNewControls);
    Element& element = *(*document_)
                            ->CreateElement(html_names::kXhtmlNamespace,
                                            std::nullopt, std::u16string(tag));
    Log(element, {attributes});
    for (const std::u16string_view attribute :
         base::SplitStringPiece(attributes, u" ", base::KEEP_WHITESPACE,
                                base::SPLIT_WANT_NONEMPTY)) {
      const size_t equals = attribute.find(u'=');
      element.SetAttributeWithoutValidation(
          std::u16string(attribute.substr(0, equals)),
          std::u16string(attribute.substr(equals + 1)));
    }
    return element;
  }

  // One of the elements that children and texts come and go in: all but the
  // sheet with the rules.
  Element& AnyParentOf(
      const std::vector<cppgc::Persistent<Element>>& elements) {
    while (true) {
      Element& element = *elements[numbers_.Below(elements.size())];
      if (&element != rules_.Get()) {
        return element;
      }
    }
  }

  // One of those that may also change, move and go: all but that sheet, html
  // and head.
  Element& AnyOf(const std::vector<cppgc::Persistent<Element>>& elements) {
    while (true) {
      Element& element = AnyParentOf(elements);
      if (!element.HasHTMLTagName(u"html") &&
          !element.HasHTMLTagName(u"head")) {
        return element;
      }
    }
  }

  // One of the children, or null for the end.
  Node* ChildOf(Node& parent) {
    size_t count = 0;
    for (Node* child = parent.FirstChild(); child;
         child = child->NextSibling()) {
      ++count;
    }
    Node* result = parent.FirstChild();
    for (size_t index = numbers_.Below(count + 1); index > 0; --index) {
      result = result->NextSibling();
    }
    return result;
  }

  void ToggleClass(Element& element) {
    const std::u16string_view name = numbers_.Of(kClasses);
    const std::u16string* const classes = element.FindAttribute(u"class");
    std::u16string changed;
    bool had_name = false;
    for (const std::u16string_view other : kClasses) {
      const bool has_other =
          classes && classes->find(other) != std::u16string::npos;
      had_name |= has_other && other == name;
      if (has_other != (other == name)) {
        base::StrAppend(&changed, {other, u" "});
      }
    }
    Log(element, {had_name ? u"not ." : u".", name});
    element.SetAttributeWithoutValidation(u"class", changed);
  }

  // Gives a field another value, or changes whether it is valid in another way.
  void ChangeValue(const std::vector<cppgc::Persistent<Element>>& elements) {
    std::vector<cppgc::Persistent<Element>> fields;
    for (const cppgc::Persistent<Element>& element : elements) {
      if (element->HasHTMLTagName(u"textarea") ||
          (element->HasHTMLTagName(u"input") &&
           static_cast<HTMLInputElement&>(*element)
               .GetInputType()
               .IsTextFieldInputType())) {
        fields.push_back(element);
      }
    }
    if (fields.empty()) {
      return;
    }
    auto& field = static_cast<HTMLFormControlElement&>(
        *fields[numbers_.Below(fields.size())]);
    switch (numbers_.Below(6)) {
      case 0:
        Log(field, {u"force user valid"});
        field.ForceUserValid();
        return;
      case 1: {
        const bool is_valid = numbers_.Below(2) == 0;
        Log(field, {is_valid ? u"no error" : u"error"});
        field.SetCustomValidity(is_valid ? u"" : u"x");
        return;
      }
      default: {
        const std::u16string value(numbers_.Of(kValues));
        Log(field, {u"value ", value});
        if (field.HasHTMLTagName(u"input")) {
          static_cast<HTMLInputElement&>(field).SetValue(value);
        } else {
          static_cast<HTMLTextAreaElement&>(field).SetValueForBinding(value);
        }
        return;
      }
    }
  }

  void ChangeText(Element& element) {
    const std::u16string_view text = numbers_.Of(kTexts);
    Log(element, {u"text ", text});
    for (Node* child = element.FirstChild(); child;
         child = child->NextSibling()) {
      if (child->IsTextNode()) {
        static_cast<CharacterData&>(*child).SetData(std::u16string(text));
        return;
      }
    }
    Insert(element, *Text::Create(**document_, std::u16string(text)),
           ChildOf(element));
  }

  void Log(const Element& element,
           std::initializer_list<std::u16string_view> what) {
    base::StrAppend(&log_, {"; ", base::UTF16ToUTF8(base::StrCat(what)), " <",
                            base::UTF16ToUTF8(element.LocalName()), " ",
                            base::NumberToString(NumberOf(element)), ">"});
  }

  size_t NumberOf(const Element& element) const {
    const std::vector<cppgc::Persistent<Element>> elements = Elements();
    for (size_t i = 0; i < elements.size(); ++i) {
      if (elements[i].Get() == &element) {
        return i;
      }
    }
    return 0;
  }

  const raw_ref<const StyledDocument> document_;
  Numbers numbers_;
  // The sheet with the rules, after html and head.
  const cppgc::Persistent<Element> rules_;
  std::string log_;
};

// The first property whose values differ, with both.
std::string DifferenceOf(const ComputedStyle& a, const ComputedStyle& b) {
  const auto text_of = [](CssPropertyId property, const ComputedStyle& style) {
    const scoped_refptr<const CssValue> value =
        ComputedValue(property, style, CssValuePhase::kComputedValue);
    return value ? base::UTF16ToUTF8(value->CssText()) : std::string();
  };
  for (const CssPropertyId property : ComputableCssProperties()) {
    const std::string in_a = text_of(property, a);
    const std::string in_b = text_of(property, b);
    if (in_a != in_b) {
      return base::StrCat(
          {base::UTF16ToUTF8(CssPropertyName(property).ToString()), ": ", in_a,
           " instead of ", in_b});
    }
  }
  return "something that no property has";
}

// The styles of the elements, and after each those of its pseudo-elements.
std::vector<Style> StylesOf(
    const StyledDocument& document,
    const std::vector<cppgc::Persistent<Element>>& elements) {
  std::vector<Style> styles;
  for (const cppgc::Persistent<Element>& element : elements) {
    styles.emplace_back(document.Engine().EnsureComputedStyle(*element));
    for (const PseudoId pseudo_id : kPseudoElements) {
      styles.emplace_back(
          document.Engine().EnsurePseudoElementStyle(*element, pseudo_id, u""));
    }
  }
  return styles;
}

// Compares the styles with those after a full renewal, and returns whether they
// are the same.
bool CheckStyles(const StyledDocument& document, const RandomChanges& changes) {
  const std::vector<cppgc::Persistent<Element>> elements = changes.Elements();
  const std::vector<Style> styles = StylesOf(document, elements);
  IncrementStyleVersion();
  const std::vector<Style> renewed = StylesOf(document, elements);
  for (size_t i = 0; i < styles.size(); ++i) {
    const ComputedStyle* const style = styles[i].get();
    const ComputedStyle* const expected = renewed[i].get();
    if (!style && !expected) {
      continue;
    }
    if (style && expected && *style == *expected &&
        style->IsEnsuredInDisplayNone() == expected->IsEnsuredInDisplayNone()) {
      continue;
    }
    const size_t number = i / (kPseudoElements.size() + 1);
    SCOPED_TRACE(base::StrCat(
        {"element ", base::NumberToString(number), " <",
         base::UTF16ToUTF8(elements[number]->LocalName()), ">, pseudo-element ",
         base::NumberToString(i % (kPseudoElements.size() + 1)), ", ",
         style && expected ? DifferenceOf(*style, *expected)
                           : "a style or none",
         changes.log()}));
    EXPECT_TRUE(false);
    return false;
  }
  return true;
}

}  // namespace

TEST(StyleInvalidationTest, OnlyWhatRulesAskFor) {
  const StyledDocument document(
      u"<!DOCTYPE html><style>.a { color: red } .b p { color: blue }"
      u".c + p { color: green } #z { color: gray } [data-x] { color: teal }"
      u"</style><div id=f><div id=d><p id=e></p></div><p id=g></p></div>"
      u"<p id=h></p>");
  const auto set = [&](std::u16string_view name, std::u16string_view value) {
    return Kept(document, u"defgh", [&] { Set(document, u"d", name, value); });
  };
  EXPECT_EQ(set(u"class", u"none"), "defgh");
  EXPECT_EQ(set(u"data-y", u"1"), "defgh");
  EXPECT_EQ(set(u"class", u"a"), "fgh");
  EXPECT_EQ(set(u"data-x", u"1"), "fgh");
  // The rule for what is in it changes nothing of the element itself.
  EXPECT_EQ(set(u"class", u"a b"), "fgh");
  EXPECT_EQ(set(u"class", u"a b c"), "fh");
  EXPECT_EQ(set(u"style", u"--x: 1"), "fgh");
  // A name that nothing but a page's own scripts knows.
  EXPECT_EQ(set(u"x-y", u"1"), "defgh");
  EXPECT_EQ(set(u"viewBox", u"0 0 1 1"), "defgh");
  // One that no element's look goes by, though Blink has a name for it.
  EXPECT_EQ(set(u"autocapitalize", u"none"), "defgh");
  EXPECT_EQ(set(u"lang", u"de"), "");
  EXPECT_EQ(set(u"onclick", u"1"), "");
}

// The mouse goes over a page all the time, so it renews no more than the rules
// with :hover ask for. The user agent's always ask for the element, whose style
// holds those of the parts in it.
TEST(StyleInvalidationTest, OnlyWhatHoverRulesAskFor) {
  constexpr std::u16string_view kElements =
      u"<div id=f><div id=d class=a><p id=e></p></div><p id=g></p></div>";
  const auto kept = [&](std::u16string_view rules) {
    const StyledDocument document(base::StrCat(
        {u"<!DOCTYPE html><style>", rules, u"</style>", kElements}));
    return Kept(document, u"defg",
                [&] { document.ById(u"d").SetHovered(true); });
  };
  EXPECT_EQ(kept(u".a { color: red }"), "efg");
  EXPECT_EQ(kept(u".a:hover p { color: red }"), "fg");
  EXPECT_EQ(kept(u".a:hover + p { color: red }"), "f");
}

// An element in no document has no style that the others go by, so no change of
// it renews theirs, as the user agent's stand-ins for parts need.
TEST(StyleInvalidationTest, ElementsInNoDocument) {
  const StyledDocument document(
      u"<!DOCTYPE html><style>.a { color: red } [lang] { color: blue }</style>"
      u"<div id=d><p id=e></p></div><p id=f></p>");
  Element& input = *document->CreateElement(html_names::kXhtmlNamespace,
                                            std::nullopt, u"input");
  EXPECT_EQ(Kept(document, u"def",
                 [&] {
                   input.SetAttributeWithoutValidation(u"type", u"checkbox");
                   input.SetAttributeWithoutValidation(u"lang", u"de");
                   input.SetAttributeWithoutValidation(u"style", u"color: red");
                 }),
            "def");
  Element& removed = document.ById(u"e");
  Remove(removed);
  EXPECT_EQ(Kept(document, u"df",
                 [&] {
                   removed.SetAttributeWithoutValidation(u"lang", u"de");
                   removed.SetAttributeWithoutValidation(u"class", u"a");
                 }),
            "df");
}

TEST(StyleInvalidationTest, ChildrenWithoutStructuralRules) {
  const StyledDocument document(
      u"<!DOCTYPE html><style>.a { color: red }</style>"
      u"<div id=d><p id=e></p><p id=f></p></div><p id=g></p>");
  EXPECT_EQ(Kept(document, u"dfg", [&] { Remove(document.ById(u"e")); }),
            "dfg");
  Element& child =
      *document->CreateElement(html_names::kXhtmlNamespace, std::nullopt, u"p");
  EXPECT_EQ(
      Kept(document, u"dfg",
           [&] { Insert(document.ById(u"d"), child, &document.ById(u"f")); }),
      "dfg");
  EXPECT_EQ(Kept(document, u"dfg",
                 [&] { document.ById(u"f").SetTextContent(u"text"); }),
            "dfg");
}

// An element or a text that is no more than that changes no other style, also
// in a parent that is more than an element itself.
TEST(StyleInvalidationTest, ChildrenOfPageAndForms) {
  const StyledDocument document(
      u"<!DOCTYPE html><html id=h><head id=i><style>.a { color: red }</style>"
      u"</head><body id=a><form id=b><fieldset id=c><legend id=d></legend>"
      u"</fieldset><button id=e></button></form><details><summary id=f>"
      u"</summary></details><p id=g></p>");
  for (const char16_t id : std::u16string_view(u"abcdefhi")) {
    Element& parent = document.ById(std::u16string_view(&id, 1u));
    SCOPED_TRACE(base::UTF16ToUTF8(parent.LocalName()));
    Element& child = *document->CreateElement(html_names::kXhtmlNamespace,
                                              std::nullopt, u"p");
    EXPECT_EQ(Kept(document, u"abcdefgh",
                   [&] { Insert(parent, child, parent.FirstChild()); }),
              "abcdefgh");
    Text& text = *document->CreateTextNode(u"text");
    EXPECT_EQ(
        Kept(document, u"abcdefgh", [&] { Insert(parent, text, nullptr); }),
        "abcdefgh");
    EXPECT_EQ(Kept(document, u"abcdefgh", [&] { Remove(child); }), "abcdefgh");
  }
}

// A new control changes the styles of others only by whether its form and the
// fieldsets around it are valid, and only where a rule asks for that.
TEST(StyleInvalidationTest, Controls) {
  constexpr std::u16string_view kBody =
      u"</style><div id=a><p id=b></p></div><form id=c><p id=d></p></form>"
      u"<fieldset id=e><p id=f></p></fieldset><form id=g><p id=h></p></form>";
  // What stays as a control of the name comes into the element and as it goes.
  const auto kept = [&](std::u16string_view rule, std::u16string_view name,
                        std::u16string_view parent) {
    const StyledDocument document(
        base::StrCat({u"<!DOCTYPE html><style>", rule, kBody}));
    Element& control = *document->CreateElement(
        html_names::kXhtmlNamespace, std::nullopt, std::u16string(name));
    const std::string coming = Kept(document, u"abcdefgh", [&] {
      Insert(document.ById(parent), control, nullptr);
    });
    const std::string going =
        Kept(document, u"abcdefgh", [&] { Remove(control); });
    return coming == going ? coming : base::StrCat({coming, ", then ", going});
  };
  for (const std::u16string_view name :
       {u"button", u"form", u"input", u"select", u"textarea"}) {
    SCOPED_TRACE(base::UTF16ToUTF8(name));
    for (const std::u16string_view parent : {u"b", u"d", u"f"}) {
      EXPECT_EQ(kept(u".a { color: red }", name, parent), "abcdefgh");
    }
  }
  constexpr std::u16string_view kInvalid = u":invalid { color: red }";
  EXPECT_EQ(kept(kInvalid, u"input", u"b"), "abcdefgh");
  EXPECT_EQ(kept(kInvalid, u"input", u"d"), "abdefgh");
  EXPECT_EQ(kept(kInvalid, u"input", u"f"), "abcdfgh");
  EXPECT_EQ(kept(kInvalid, u"form", u"f"), "abcdefgh");
  EXPECT_EQ(kept(u"form:valid p { color: red }", u"select", u"d"), "abefgh");
  // The default button of a form is the first of those that submit it.
  EXPECT_EQ(kept(u":default { color: red }", u"button", u"d"), "");
  EXPECT_EQ(kept(u":has(:invalid) { color: red }", u"input", u"b"), "");
}

// A value changes the styles of others only by whether the form and the
// fieldsets around are valid with it, and only where a rule asks for that.
TEST(StyleInvalidationTest, Values) {
  // What stays as the control, which is in `a` and `b` and beside `c`, gets the
  // value.
  const auto kept = [](std::u16string_view rule, std::u16string_view control) {
    const StyledDocument document(base::StrCat(
        {u"<!DOCTYPE html><style>", rule,
         u"</style><form id=a><fieldset id=b><p id=c></p>", control,
         u"</fieldset></form><form id=e><p id=f></p></form><p id=g></p>"}));
    Element& element = document.ById(u"d");
    return Kept(document, u"abcdefg", [&] {
      if (element.HasHTMLTagName(u"input")) {
        static_cast<HTMLInputElement&>(element).SetValue(u"2");
      } else {
        static_cast<HTMLTextAreaElement&>(element).SetValueForBinding(u"2");
      }
    });
  };
  constexpr std::u16string_view kInput = u"<input id=d required placeholder=x>";
  constexpr std::u16string_view kTextArea =
      u"<textarea id=d required placeholder=x></textarea>";
  constexpr std::u16string_view kNumber =
      u"<input id=d type=number min=1 max=3 required>";
  for (const std::u16string_view control : {kInput, kTextArea, kNumber}) {
    SCOPED_TRACE(base::UTF16ToUTF8(control));
    EXPECT_EQ(kept(u".a { left: 1px }", control), "abcdefg");
    EXPECT_EQ(kept(u":invalid { left: 1px }", control), "efg");
    EXPECT_EQ(kept(u":has(:invalid) { left: 1px }", control), "");
  }
  for (const std::u16string_view control : {kInput, kTextArea}) {
    SCOPED_TRACE(base::UTF16ToUTF8(control));
    EXPECT_EQ(kept(u":placeholder-shown { left: 1px }", control), "abcefg");
    EXPECT_EQ(kept(u":placeholder-shown + p { left: 1px }", control), "abefg");
  }
  EXPECT_EQ(kept(u":in-range { left: 1px }", kNumber), "abcefg");
}

// Also a field without a placeholder that shows or goes with the value.
TEST(StyleInvalidationTest, ValuesOfRequiredFields) {
  const StyledDocument document(
      u"<!DOCTYPE html><style>:invalid { left: 1px }</style>"
      u"<form id=a><textarea id=b required></textarea></form>"
      u"<form id=c><input id=d required></form>");
  const auto left = [&](std::u16string_view id) {
    return ValuesOf(document.StyleOf(id), "left: 0px");
  };
  for (const std::u16string_view id : {u"a", u"b", u"c", u"d"}) {
    EXPECT_EQ(left(id), "left: 1px");
  }
  static_cast<HTMLTextAreaElement&>(document.ById(u"b"))
      .SetValueForBinding(u"1");
  static_cast<HTMLInputElement&>(document.ById(u"d")).SetValue(u"1");
  for (const std::u16string_view id : {u"a", u"b", u"c", u"d"}) {
    EXPECT_EQ(left(id), "left: auto");
  }
}

// A control that another form owns counts there.
TEST(StyleInvalidationTest, ControlsOfAnotherForm) {
  const StyledDocument document(
      u"<!DOCTYPE html><style>:invalid { left: 1px }</style><form id=a></form>"
      u"<form id=b></form><p id=c></p>");
  Element& input = *document->CreateElement(html_names::kXhtmlNamespace,
                                            std::nullopt, u"input");
  input.SetAttributeWithoutValidation(u"form", u"a");
  input.SetAttributeWithoutValidation(u"required", u"");
  const auto left = [&](std::u16string_view id) {
    return ValuesOf(document.StyleOf(id), "left: 0px");
  };
  EXPECT_EQ(left(u"a"), "left: auto");
  EXPECT_EQ(Kept(document, u"abc",
                 [&] { Insert(document.ById(u"c"), input, nullptr); }),
            "bc");
  EXPECT_EQ(left(u"a"), "left: 1px");
  // The ID goes to the other form, which an attribute's change tells.
  Element& a = document.ById(u"a");
  Element& b = document.ById(u"b");
  a.RemoveAttribute(u"id");
  b.SetAttributeWithoutValidation(u"id", u"a");
  EXPECT_EQ(ValuesOf(document.StyleOf(a), "left: 0px"), "left: auto");
  EXPECT_EQ(ValuesOf(document.StyleOf(b), "left: 0px"), "left: 1px");
  // Also where it is in a form that comes and goes beside it.
  Remove(b);
  Insert(document.ById(u"c"), b, nullptr);
  EXPECT_EQ(ValuesOf(document.StyleOf(b), "left: 0px"), "left: 1px");
  Remove(input);
  EXPECT_EQ(ValuesOf(document.StyleOf(b), "left: 0px"), "left: auto");
}

// What a select lists is its own business, and what else is in one is not.
TEST(StyleInvalidationTest, SelectsWithOptions) {
  const StyledDocument document(
      u"<!DOCTYPE html><style>.a { color: red }</style><p id=a></p>"
      u"<select id=b><div id=c></div></select><p id=d></p>");
  Element& select = *document->CreateElement(html_names::kXhtmlNamespace,
                                             std::nullopt, u"select");
  const auto child = [&](Node& parent, std::u16string_view name) -> Element& {
    Element& element = *document->CreateElement(
        html_names::kXhtmlNamespace, std::nullopt, std::u16string(name));
    Insert(parent, element, nullptr);
    return element;
  };
  child(child(select, u"optgroup"), u"option");
  child(select, u"hr");
  EXPECT_EQ(Kept(document, u"ad",
                 [&] { Insert(document.ById(u"a"), select, nullptr); }),
            "ad");
  EXPECT_EQ(Kept(document, u"ad", [&] { child(select, u"option"); }), "");
  EXPECT_EQ(
      Kept(document, u"ad", [&] { child(document.ById(u"c"), u"button"); }),
      "");
  EXPECT_EQ(Kept(document, u"ad", [&] { child(document.ById(u"d"), u"hr"); }),
            "");
}

// The first button of a form that submits it is its default one, so another
// loses or gets that as a button comes or goes.
TEST(StyleInvalidationTest, DefaultButtons) {
  const StyledDocument document(
      u"<!DOCTYPE html><style>:default { left: 1px }</style>"
      u"<form id=f><p id=a></p><p><button id=b></button></p></form>");
  Element& button = *document->CreateElement(html_names::kXhtmlNamespace,
                                             std::nullopt, u"button");
  const auto left = [&] {
    return ValuesOf(document.StyleOf(u"b"), "left: 0px");
  };
  EXPECT_EQ(left(), "left: 1px");
  Insert(document.ById(u"a"), button, nullptr);
  EXPECT_EQ(left(), "left: auto");
  Remove(button);
  EXPECT_EQ(left(), "left: 1px");
}

// Whether a radio button is indeterminate or valid goes by all of its group.
TEST(StyleInvalidationTest, RadioButtons) {
  const StyledDocument document(
      u"<!DOCTYPE html><style>:invalid { left: 1px }</style>"
      u"<fieldset id=a><input type=radio name=r id=b></fieldset><p id=c></p>");
  Element& radio = *document->CreateElement(html_names::kXhtmlNamespace,
                                            std::nullopt, u"input");
  radio.SetAttributeWithoutValidation(u"type", u"radio");
  radio.SetAttributeWithoutValidation(u"name", u"r");
  radio.SetAttributeWithoutValidation(u"required", u"");
  const auto expect_left = [&](std::string_view left) {
    for (const std::u16string_view id : {u"a", u"b"}) {
      EXPECT_EQ(ValuesOf(document.StyleOf(id), "left: 0px"), left);
    }
  };
  expect_left("left: auto");
  Insert(document.ById(u"c"), radio, nullptr);
  expect_left("left: 1px");
  Remove(radio);
  expect_left("left: auto");
}

// Chrome's sheet has a rule for the button that is the first child of a select,
// and a text area shows its placeholder while it has no text.
TEST(StyleInvalidationTest, ChildrenThatOthersGoBy) {
  const StyledDocument document(
      u"<!DOCTYPE html><style>textarea:placeholder-shown { color: red }</style>"
      u"<select id=s><button id=b></button><option></select>"
      u"<textarea id=t placeholder=a></textarea>");
  const auto changes = [&](std::u16string_view id, const auto& change) {
    const Style before = &document.StyleOf(id);
    change();
    return !(*before == document.StyleOf(id));
  };
  Element& child = *document->CreateElement(html_names::kXhtmlNamespace,
                                            std::nullopt, u"div");
  Element& button = document.ById(u"b");
  EXPECT_TRUE(
      changes(u"b", [&] { Insert(document.ById(u"s"), child, &button); }));
  EXPECT_TRUE(changes(u"b", [&] { Remove(child); }));
  Text& text = *document->CreateTextNode(u"text");
  EXPECT_TRUE(
      changes(u"t", [&] { Insert(document.ById(u"t"), text, nullptr); }));
}

// The boxes go by text and by children where no style does, so each change of
// them in the document moves the version that a box tree looks at, and keeps
// the styles.
TEST(StyleInvalidationTest, TextAndChildrenMoveTheVersion) {
  const StyledDocument document(
      u"<!DOCTYPE html><style>.a { color: red }</style>"
      u"<div id=d><p id=e>one</p><p id=f></p></div><p id=g></p>");
  StyleEngine& engine = document.Engine();
  // The styles that a change keeps, after "+" where it moves the version.
  const auto after = [&](const auto& change) {
    const uint64_t before = engine.UpdateVersion();
    const std::string kept = Kept(document, u"dfg", change);
    return std::string(engine.UpdateVersion() != before ? "+" : "") + kept;
  };
  Element& e = document.ById(u"e");
  auto& one = static_cast<CharacterData&>(*e.FirstChild());
  EXPECT_EQ(after([&] { one.AppendData(u" two"); }), "+dfg");
  Text& text = *document->CreateTextNode(u"three");
  EXPECT_EQ(after([&] { Insert(document.ById(u"f"), text, nullptr); }), "+dfg");
  EXPECT_EQ(after([&] { Remove(text); }), "+dfg");
  Element& child =
      *document->CreateElement(html_names::kXhtmlNamespace, std::nullopt, u"p");
  EXPECT_EQ(
      after([&] { Insert(document.ById(u"d"), child, &document.ById(u"f")); }),
      "+dfg");
  EXPECT_EQ(after([&] { Remove(child); }), "+dfg");
  // What is drawn goes by the attribute.
  EXPECT_EQ(after([&] { Set(document, u"d", u"viewBox", u"0 0 1 1"); }),
            "+dfg");
  EXPECT_EQ(after([&] { Set(document, u"d", u"x-y", u"1"); }), "dfg");
  // Text in no document has no box.
  Remove(e);
  EXPECT_EQ(after([&] { one.AppendData(u" four"); }), "dfg");
}

// What waits for the next change that can change a style or a box, as
// Document::RequestLayoutAtNextChange() does, hears of those that no other
// number counts, also while every style is out of date.
TEST(StyleInvalidationTest, ChangesRunWhatWaitsForThem) {
  const StyledDocument document(
      u"<!DOCTYPE html><style>.a { color: red }</style>"
      u"<div id=d><p id=e>one</p></div>");
  Element& e = document.ById(u"e");
  document.StyleOf(e);
  // Whether the change runs what waits for the next one.
  const auto runs = [](const auto& change) {
    bool ran = false;
    RunAtNextStyleChange(base::BindOnce([](bool* ran) { *ran = true; }, &ran));
    change();
    const bool result = ran;
    // So that nothing is left for the next.
    RunStyleChangeCallbacks();
    return result;
  };
  EXPECT_TRUE(runs([&] { e.SetInlineStyleProperties(u"display: block"); }));
  EXPECT_TRUE(runs([&] { e.PseudoStateChanged(CssPseudoType::kHover); }));
  EXPECT_TRUE(runs([&] {
    static_cast<CharacterData&>(*e.FirstChild()).AppendData(u" two");
  }));
}

TEST(StyleInvalidationTest, ChildrenWithStructuralRules) {
  const StyledDocument document(
      u"<!DOCTYPE html><style>:last-child { color: red }</style>"
      u"<div id=d><p id=e></p><p id=f></p></div><div id=g><p id=h></p></div>");
  EXPECT_EQ(Kept(document, u"degh", [&] { Remove(document.ById(u"f")); }),
            "dgh");
}

// What a query asks of the direction of an element by its text leaves the
// styles as they were, where a style that asks it goes by the text from then
// on.
TEST(StyleInvalidationTest, DirectionByText) {
  const StyledDocument document(
      u"<!DOCTYPE html><style>.a { color: red }</style>"
      u"<div id=d><p id=e></p><p id=f></p></div><p id=g></p>");
  Element& bdi = *document->CreateElement(html_names::kXhtmlNamespace,
                                          std::nullopt, u"bdi");
  bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
  EXPECT_TRUE(bdi.Matches(u":dir(ltr)", exception_state));
  EXPECT_EQ(Kept(document, u"dfg", [&] { Remove(document.ById(u"e")); }),
            "dfg");

  const StyledDocument by_text(
      u"<!DOCTYPE html><style>:dir(rtl) { color: red }</style>"
      u"<div id=d dir=auto><p id=e></p><p id=f></p></div><p id=g></p>");
  EXPECT_EQ(Kept(by_text, u"dfg", [&] { Remove(by_text.ById(u"e")); }), "");
}

TEST(StyleInvalidationTest, TextInOption) {
  const StyledDocument document(
      u"<!DOCTYPE html><style>select:invalid { color: red }</style>"
      u"<select id=s required><option><span id=t>a</span></select>");
  const Style before = &document.StyleOf(u"s");
  document.ById(u"t").SetTextContent(u"");
  EXPECT_FALSE(*before == document.StyleOf(u"s"));
}

// Chrome's sheet asks whether a range has a datalist, the first element with
// the ID that its `list` attribute names, for the size of a part of it. Only
// the input is told of another one.
TEST(StyleInvalidationTest, DatalistsOfInputs) {
  const StyledDocument document(
      u"<!DOCTYPE html><style>.a { color: red }</style><p id=p></p>"
      u"<input id=i type=range list=x><datalist id=x></datalist><p id=r></p>");
  EXPECT_EQ(Kept(document, u"ir", [&] { Set(document, u"p", u"id", u"q"); }),
            "ir");
  EXPECT_EQ(Kept(document, u"ir", [&] { Set(document, u"q", u"id", u"x"); }),
            "r");
  EXPECT_EQ(Kept(document, u"ir", [&] { Remove(document.ById(u"x")); }), "r");
}

// As in Blink, which hears of a query's attributes only with the next change of
// the container's custom properties.
TEST(StyleInvalidationTest, AttributesInQueries) {
  const StyledDocument document(
      u"<!DOCTYPE html><style>p { color: lime } @container style(--a: "
      u"attr(data-a)) { p { color: red } }</style>"
      u"<div id=d style='--a: \"1\"'><p id=p></p></div>");
  EXPECT_EQ(Kept(document, u"p", [&] { Set(document, u"d", u"data-a", u"1"); }),
            "p");
  EXPECT_EQ(Kept(document, u"p",
                 [&] { Set(document, u"d", u"style", u"--a: \"1\" "); }),
            "p");
  EXPECT_EQ(ValuesOf(document.StyleOf(u"p"), "color: rgb(0, 255, 0)"),
            "color: rgb(0, 255, 0)");
  EXPECT_EQ(Kept(document, u"p",
                 [&] { Set(document, u"d", u"style", u"--a: \"1\"; --b: 1"); }),
            "");
  EXPECT_EQ(ValuesOf(document.StyleOf(u"p"), "color: rgb(255, 0, 0)"),
            "color: rgb(255, 0, 0)");
}

// The rules of a page may still ask for what no other style goes by.
TEST(StyleInvalidationTest, AutocapitalizeInRules) {
  const StyledDocument document(
      u"<!DOCTYPE html><style>[autocapitalize=words] { color: red } input { "
      u"order: attr(autocapitalize type(<number>), 7) }</style>"
      u"<form id=f><input id=i></form><p id=p></p>");
  const auto set = [&](std::u16string_view id, std::u16string_view value) {
    return Kept(document, u"fp",
                [&] { Set(document, id, u"autocapitalize", value); });
  };
  EXPECT_EQ(ValuesOf(document.StyleOf(u"i"), "order: 7"), "order: 7");
  EXPECT_EQ(set(u"i", u"2"), "fp");
  EXPECT_EQ(ValuesOf(document.StyleOf(u"i"), "order: 2"), "order: 2");
  EXPECT_EQ(set(u"f", u"words"), "p");
  EXPECT_EQ(ValuesOf(document.StyleOf(u"f"), "color: rgb(255, 0, 0)"),
            "color: rgb(255, 0, 0)");
}

TEST(StyleInvalidationTest, RulesThatAreGone) {
  const StyledDocument document(
      u"<!DOCTYPE html><style id=s>:has(.a) { color: red }</style>"
      u"<div id=d><p id=e></p></div><p id=f></p>");
  const auto set = [&](std::u16string_view value) {
    return Kept(document, u"def",
                [&] { Set(document, u"e", u"class", value); });
  };
  EXPECT_EQ(set(u"a"), "");
  document.ById(u"s").SetTextContent(u".b { color: red }");
  EXPECT_EQ(set(u"c"), "def");
  EXPECT_EQ(set(u"b a"), "df");
}

TEST(StyleInvalidationTest, SeparatorsInSelect) {
  const StyledDocument document(
      u"<!DOCTYPE html><style>select:invalid { color: red }</style>"
      u"<select id=s required><div id=d></div><option></select>");
  const Style before = &document.StyleOf(u"s");
  Element& separator = *document->CreateElement(html_names::kXhtmlNamespace,
                                                std::nullopt, u"hr");
  Insert(document.ById(u"d"), separator, nullptr);
  const Style with_separator = &document.StyleOf(u"s");
  EXPECT_FALSE(*before == *with_separator);
  Remove(separator);
  EXPECT_TRUE(*before == document.StyleOf(u"s"));
}

// What a child reads of its parent's style where no property of that differs.
TEST(StyleInvalidationTest, ParentsWithEqualProperties) {
  const StyledDocument document(
      u"<!DOCTYPE html><div id=d><span id=s><p id=p></p></span></div>");
  EXPECT_EQ(ValuesOf(document.StyleOf(u"p"), "display: block"),
            "display: block");
  Set(document, u"d", u"style", u"display: ruby");
  EXPECT_EQ(ValuesOf(document.StyleOf(u"p"), "display: inline-block"),
            "display: inline-block");

  const StyledDocument forced(
      u"<!DOCTYPE html><div id=d style='color-scheme: light'><p id=p "
      u"style='forced-color-adjust: none; color: light-dark(red, blue)'></p>"
      u"</div>",
      {.contrast_theme = "dusk"});
  EXPECT_EQ(ValuesOf(forced.StyleOf(u"p"), "color: rgb(255, 0, 0)"),
            "color: rgb(255, 0, 0)");
  Set(forced, u"d", u"style", u"color-scheme: dark");
  EXPECT_EQ(ValuesOf(forced.StyleOf(u"p"), "color: rgb(0, 0, 255)"),
            "color: rgb(0, 0, 255)");
}

// Also those that are of an earlier version than the container's own.
TEST(StyleInvalidationTest, StylesInContainer) {
  const StyledDocument document(
      u"<div id=a><div id=b><p id=c></p></div></div><p id=d></p>");
  EXPECT_EQ(Kept(document, u"abcd",
                 [&] { document.Engine().ClearStylesIn(document.ById(u"a")); }),
            "ad");
  EXPECT_EQ(Kept(document, u"abcd",
                 [&] {
                   Set(document, u"d", u"style", u"width: 1px");
                   document.StyleOf(u"a");
                   document.Engine().ClearStylesIn(document.ById(u"a"));
                 }),
            "a");
}

TEST(StyleInvalidationTest, SameStylesAsOfFullRenewal) {
  for (size_t sheet = 0; sheet < kSheets.size(); ++sheet) {
    for (uint32_t seed = 0; seed < 12; ++seed) {
      const StyledDocument document(
          base::StrCat({seed % 4 == 0 ? u"" : u"<!DOCTYPE html>", u"<style>",
                        kRules, base::span(kSheets)[sheet], u"</style>",
                        kMarkup}),
          {.prefers_dark = seed % 2 == 1,
           .contrast_theme = seed % 3 == 2 ? "dusk" : "none"});
      RandomChanges changes(document, seed * 100 + sheet);
      SCOPED_TRACE(base::StrCat({"sheet ", base::NumberToString(sheet),
                                 ", seed ", base::NumberToString(seed)}));
      for (int round = 0; round < 25; ++round) {
        const size_t steps = round % 5 + 1;
        for (size_t step = 0; step < steps; ++step) {
          changes.Change();
          changes.Read();
        }
        if (!CheckStyles(document, changes)) {
          break;
        }
      }
    }
  }
}

TEST(StyleInvalidationTest, SameStylesAsOfFullRenewalWithHover) {
  for (size_t sheet = 0; sheet < kHoverSheets.size(); ++sheet) {
    for (uint32_t seed = 0; seed < 12; ++seed) {
      const StyledDocument document(base::StrCat(
          {seed % 4 == 0 ? u"" : u"<!DOCTYPE html>", u"<style>",
           base::span(kHoverSheets)[sheet], u"</style>", kMarkup}));
      RandomChanges changes(document, seed * 100 + sheet);
      SCOPED_TRACE(base::StrCat({"sheet ", base::NumberToString(sheet),
                                 ", seed ", base::NumberToString(seed)}));
      for (int round = 0; round < 40; ++round) {
        changes.ChangeHover();
        changes.Read();
        if (round % 2 == 0 && !CheckStyles(document, changes)) {
          break;
        }
      }
    }
  }
}

TEST(StyleInvalidationTest, SameStylesAsOfFullRenewalWithControls) {
  for (size_t sheet = 0; sheet < kFormSheets.size(); ++sheet) {
    for (uint32_t seed = 0; seed < 20; ++seed) {
      const StyledDocument document(base::StrCat(
          {u"<!DOCTYPE html><style>", base::span(kFormSheets)[sheet],
           u"</style>", kFormMarkup}));
      RandomChanges changes(document, seed * 100 + sheet);
      SCOPED_TRACE(base::StrCat({"sheet ", base::NumberToString(sheet),
                                 ", seed ", base::NumberToString(seed)}));
      for (int round = 0; round < 40; ++round) {
        changes.ChangeControls();
        changes.Read();
        if (round % 2 == 0 && !CheckStyles(document, changes)) {
          break;
        }
      }
    }
  }
}

}  // namespace mitto
