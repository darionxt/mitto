// Copyright (C) 2010 Google, Inc. All Rights Reserved.
// Copyright (C) 2011, 2014 Apple Inc. All rights reserved.
// Copyright (C) 2011 Apple Inc. All rights reserved.
// Copyright (C) 2013 Google, Inc. All Rights Reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY GOOGLE INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL GOOGLE INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/html_tree_builder.h"

#include <stddef.h>

#include <algorithm>
#include <initializer_list>
#include <map>
#include <optional>
#include <unordered_set>
#include <utility>
#include <vector>

#include "base/auto_reset.h"
#include "base/check.h"
#include "base/check_op.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/raw_ref.h"
#include "base/notreached.h"
#include "base/strings/string_util.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/bindings/runtime_features.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/comment.h"
#include "mitto/dom/custom_element_definition.h"
#include "mitto/dom/custom_element_reactions.h"
#include "mitto/dom/custom_element_registry.h"
#include "mitto/dom/document.h"
#include "mitto/dom/document_fragment.h"
#include "mitto/dom/document_parser.h"
#include "mitto/dom/document_type.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_elements.h"
#include "mitto/dom/html_form_element.h"
#include "mitto/dom/html_image_element.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/html_link_element.h"
#include "mitto/dom/html_names.h"
#include "mitto/dom/html_option_element.h"
#include "mitto/dom/html_script_element.h"
#include "mitto/dom/html_template_element.h"
#include "mitto/dom/listed_element.h"
#include "mitto/dom/processing_instruction.h"
#include "mitto/dom/qualified_name.h"
#include "mitto/dom/sanitizer.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/style_element.h"
#include "mitto/dom/svg_elements.h"
#include "mitto/dom/text.h"
#include "mitto/dom/window.h"
#include "mitto/html/html_token.h"
#include "mitto/html/html_tokenizer.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-microtask-queue.h"

namespace mitto {

namespace {

using Names = std::initializer_list<std::u16string_view>;

bool IsOneOf(std::u16string_view name, Names names) {
  return std::find(names.begin(), names.end(), name) != names.end();
}

bool IsHtmlSpace(char16_t c) {
  return c == '\t' || c == '\n' || c == '\f' || c == '\r' || c == ' ';
}

bool IsAllHtmlSpace(std::u16string_view text) {
  return std::all_of(text.begin(), text.end(), IsHtmlSpace);
}

// Blink's IsAllWhitespaceOrReplacementCharacters(), which decides whether
// characters clear the frameset-ok flag.
bool IsAllHtmlSpaceOrReplacement(std::u16string_view text) {
  return std::all_of(text.begin(), text.end(),
                     [](char16_t c) { return IsHtmlSpace(c) || c == 0xFFFD; });
}

bool IsHTMLElementNamed(const Element& element, Names names) {
  return element.IsHTMLElement() && IsOneOf(element.LocalName(), names);
}

bool IsSvgElementNamed(const Element& element, Names names) {
  return element.NamespaceURI() == html_names::kSvgNamespace &&
         IsOneOf(element.LocalName(), names);
}

bool IsMathMlElementNamed(const Element& element, Names names) {
  return element.NamespaceURI() == html_names::kMathMlNamespace &&
         IsOneOf(element.LocalName(), names);
}

const std::u16string* FindTokenAttribute(const HtmlToken& token,
                                         std::u16string_view name) {
  for (const HtmlAttribute& attribute : token.attributes) {
    if (attribute.name == name) {
      return &attribute.value;
    }
  }
  return nullptr;
}

constexpr Names kHeadingNames = {u"h1", u"h2", u"h3", u"h4", u"h5", u"h6"};

constexpr Names kFormattingNames = {
    u"a",    u"b", u"big",   u"code",   u"em",     u"font", u"i",
    u"nobr", u"s", u"small", u"strike", u"strong", u"tt",   u"u"};

// The HTML Standard's special elements of the HTML namespace, as Blink's
// HTMLStackItem::IsSpecialNode() has them: without keygen, search, source and
// track, which the standard has added since.
constexpr Names kSpecialNames = {
    u"address",  u"applet",   u"area",     u"article",    u"aside",
    u"base",     u"basefont", u"bgsound",  u"blockquote", u"body",
    u"br",       u"button",   u"caption",  u"center",     u"col",
    u"colgroup", u"dd",       u"details",  u"dir",        u"div",
    u"dl",       u"dt",       u"embed",    u"fieldset",   u"figcaption",
    u"figure",   u"footer",   u"form",     u"frame",      u"frameset",
    u"h1",       u"h2",       u"h3",       u"h4",         u"h5",
    u"h6",       u"head",     u"header",   u"hgroup",     u"hr",
    u"html",     u"iframe",   u"img",      u"input",      u"li",
    u"link",     u"listing",  u"main",     u"marquee",    u"menu",
    u"meta",     u"nav",      u"noembed",  u"noframes",   u"noscript",
    u"object",   u"ol",       u"p",        u"param",      u"plaintext",
    u"pre",      u"script",   u"section",  u"select",     u"style",
    u"summary",  u"table",    u"tbody",    u"tfoot",      u"thead",
    u"td",       u"template", u"textarea", u"th",         u"title",
    u"tr",       u"ul",       u"wbr",      u"xmp"};

// The end tags that "generate implied end tags" closes.
constexpr Names kImpliedEndTagNames = {u"dd",     u"dt", u"li", u"optgroup",
                                       u"option", u"p",  u"rb", u"rp",
                                       u"rt",     u"rtc"};

constexpr Names kTableBodyNames = {u"tbody", u"tfoot", u"thead"};

// The elements whose children the standard foster parents.
constexpr Names kFosterParentingNames = {u"table", u"tbody", u"tfoot", u"thead",
                                         u"tr"};

// The start tags that end foreign content, as Blink's
// IsForeignContentBreakoutStartTag() has them.
constexpr Names kForeignContentBreakoutNames = {
    u"b",       u"big",  u"blockquote", u"body",  u"br",   u"center",
    u"code",    u"dd",   u"div",        u"dl",    u"dt",   u"em",
    u"embed",   u"h1",   u"h2",         u"h3",    u"h4",   u"h5",
    u"h6",      u"head", u"hr",         u"i",     u"img",  u"li",
    u"listing", u"menu", u"meta",       u"nobr",  u"ol",   u"p",
    u"pre",     u"ruby", u"s",          u"small", u"span", u"strong",
    u"strike",  u"sub",  u"sup",        u"table", u"tt",   u"u",
    u"ul",      u"var"};

// Blink's map from the lower-case names of SVG elements to their own: the
// mixed-case names of svg_tag_names.json5, and four that Chromium does not
// implement.
constexpr std::pair<std::u16string_view, std::u16string_view> kSvgTagNames[] = {
    {u"altglyph", u"altGlyph"},
    {u"altglyphdef", u"altGlyphDef"},
    {u"altglyphitem", u"altGlyphItem"},
    {u"animatecolor", u"animateColor"},
    {u"animatemotion", u"animateMotion"},
    {u"animatetransform", u"animateTransform"},
    {u"clippath", u"clipPath"},
    {u"feblend", u"feBlend"},
    {u"fecolormatrix", u"feColorMatrix"},
    {u"fecomponenttransfer", u"feComponentTransfer"},
    {u"fecomposite", u"feComposite"},
    {u"feconvolvematrix", u"feConvolveMatrix"},
    {u"fediffuselighting", u"feDiffuseLighting"},
    {u"fedisplacementmap", u"feDisplacementMap"},
    {u"fedistantlight", u"feDistantLight"},
    {u"fedropshadow", u"feDropShadow"},
    {u"feflood", u"feFlood"},
    {u"fefunca", u"feFuncA"},
    {u"fefuncb", u"feFuncB"},
    {u"fefuncg", u"feFuncG"},
    {u"fefuncr", u"feFuncR"},
    {u"fegaussianblur", u"feGaussianBlur"},
    {u"feimage", u"feImage"},
    {u"femerge", u"feMerge"},
    {u"femergenode", u"feMergeNode"},
    {u"femorphology", u"feMorphology"},
    {u"feoffset", u"feOffset"},
    {u"fepointlight", u"fePointLight"},
    {u"fespecularlighting", u"feSpecularLighting"},
    {u"fespotlight", u"feSpotLight"},
    {u"fetile", u"feTile"},
    {u"feturbulence", u"feTurbulence"},
    {u"foreignobject", u"foreignObject"},
    {u"glyphref", u"glyphRef"},
    {u"lineargradient", u"linearGradient"},
    {u"radialgradient", u"radialGradient"},
    {u"textpath", u"textPath"},
};

// The same for SVG's attributes: the mixed-case names of
// svg_attribute_names.json5, and viewTarget.
constexpr std::pair<std::u16string_view, std::u16string_view>
    kSvgAttributeNames[] = {
        {u"attributename", u"attributeName"},
        {u"attributetype", u"attributeType"},
        {u"basefrequency", u"baseFrequency"},
        {u"baseprofile", u"baseProfile"},
        {u"calcmode", u"calcMode"},
        {u"clippathunits", u"clipPathUnits"},
        {u"diffuseconstant", u"diffuseConstant"},
        {u"edgemode", u"edgeMode"},
        {u"filterunits", u"filterUnits"},
        {u"glyphref", u"glyphRef"},
        {u"gradienttransform", u"gradientTransform"},
        {u"gradientunits", u"gradientUnits"},
        {u"kernelmatrix", u"kernelMatrix"},
        {u"kernelunitlength", u"kernelUnitLength"},
        {u"keypoints", u"keyPoints"},
        {u"keysplines", u"keySplines"},
        {u"keytimes", u"keyTimes"},
        {u"lengthadjust", u"lengthAdjust"},
        {u"limitingconeangle", u"limitingConeAngle"},
        {u"markerheight", u"markerHeight"},
        {u"markerunits", u"markerUnits"},
        {u"markerwidth", u"markerWidth"},
        {u"maskcontentunits", u"maskContentUnits"},
        {u"maskunits", u"maskUnits"},
        {u"numoctaves", u"numOctaves"},
        {u"pathlength", u"pathLength"},
        {u"patterncontentunits", u"patternContentUnits"},
        {u"patterntransform", u"patternTransform"},
        {u"patternunits", u"patternUnits"},
        {u"pointsatx", u"pointsAtX"},
        {u"pointsaty", u"pointsAtY"},
        {u"pointsatz", u"pointsAtZ"},
        {u"preservealpha", u"preserveAlpha"},
        {u"preserveaspectratio", u"preserveAspectRatio"},
        {u"primitiveunits", u"primitiveUnits"},
        {u"refx", u"refX"},
        {u"refy", u"refY"},
        {u"repeatcount", u"repeatCount"},
        {u"repeatdur", u"repeatDur"},
        {u"requiredextensions", u"requiredExtensions"},
        {u"requiredfeatures", u"requiredFeatures"},
        {u"specularconstant", u"specularConstant"},
        {u"specularexponent", u"specularExponent"},
        {u"spreadmethod", u"spreadMethod"},
        {u"startoffset", u"startOffset"},
        {u"stddeviation", u"stdDeviation"},
        {u"stitchtiles", u"stitchTiles"},
        {u"surfacescale", u"surfaceScale"},
        {u"systemlanguage", u"systemLanguage"},
        {u"tablevalues", u"tableValues"},
        {u"targetx", u"targetX"},
        {u"targety", u"targetY"},
        {u"textlength", u"textLength"},
        {u"viewbox", u"viewBox"},
        {u"viewtarget", u"viewTarget"},
        {u"xchannelselector", u"xChannelSelector"},
        {u"ychannelselector", u"yChannelSelector"},
        {u"zoomandpan", u"zoomAndPan"},
};

// The attributes that "adjust foreign attributes" puts in a namespace, as
// Blink's AdjustForeignAttributes() maps them: those of XLink, xml:lang,
// xml:space, xmlns and xmlns:xlink.
struct ForeignAttribute {
  std::u16string_view name;
  const char16_t* prefix;
  std::u16string_view local_name;
  const char16_t* namespace_uri;
};

constexpr ForeignAttribute kForeignAttributes[] = {
    {u"xlink:actuate", u"xlink", u"actuate", html_names::kXlinkNamespace},
    {u"xlink:arcrole", u"xlink", u"arcrole", html_names::kXlinkNamespace},
    {u"xlink:href", u"xlink", u"href", html_names::kXlinkNamespace},
    {u"xlink:role", u"xlink", u"role", html_names::kXlinkNamespace},
    {u"xlink:show", u"xlink", u"show", html_names::kXlinkNamespace},
    {u"xlink:title", u"xlink", u"title", html_names::kXlinkNamespace},
    {u"xlink:type", u"xlink", u"type", html_names::kXlinkNamespace},
    {u"xml:lang", u"xml", u"lang", html_names::kXmlNamespace},
    {u"xml:space", u"xml", u"space", html_names::kXmlNamespace},
    {u"xmlns", nullptr, u"xmlns", html_names::kXmlnsNamespace},
    {u"xmlns:xlink", u"xmlns", u"xlink", html_names::kXmlnsNamespace},
};

// The name that an attribute of a foreign element gets.
std::optional<QualifiedName> ForeignAttributeName(std::u16string_view name) {
  for (const ForeignAttribute& attribute : kForeignAttributes) {
    if (attribute.name == name) {
      return QualifiedName{
          .prefix = attribute.prefix
                        ? std::optional<std::u16string>(attribute.prefix)
                        : std::nullopt,
          .local_name = std::u16string(attribute.local_name),
          .namespace_uri = std::u16string(attribute.namespace_uri)};
    }
  }
  return std::nullopt;
}

template <size_t N>
void AdjustName(
    std::u16string& name,
    const std::pair<std::u16string_view, std::u16string_view> (&map)[N]) {
  for (const auto& [lower, adjusted] : map) {
    if (name == lower) {
      name = adjusted;
      return;
    }
  }
}

void AdjustSvgAttributes(HtmlToken& token) {
  for (HtmlAttribute& attribute : token.attributes) {
    AdjustName(attribute.name, kSvgAttributeNames);
  }
}

void AdjustMathMlAttributes(HtmlToken& token) {
  for (HtmlAttribute& attribute : token.attributes) {
    if (attribute.name == u"definitionurl") {
      attribute.name = u"definitionURL";
    }
  }
}

// The standard's quirks mode public identifiers, which a doctype's public
// identifier starting with any of puts the document in quirks mode.
constexpr Names kQuirksPublicIdPrefixes = {
    u"+//silmaril//dtd html pro v0r11 19970101//",
    u"-//advasoft ltd//dtd html 3.0 aswedit + extensions//",
    u"-//as//dtd html 3.0 aswedit + extensions//",
    u"-//ietf//dtd html 2.0 level 1//",
    u"-//ietf//dtd html 2.0 level 2//",
    u"-//ietf//dtd html 2.0 strict level 1//",
    u"-//ietf//dtd html 2.0 strict level 2//",
    u"-//ietf//dtd html 2.0 strict//",
    u"-//ietf//dtd html 2.0//",
    u"-//ietf//dtd html 2.1e//",
    u"-//ietf//dtd html 3.0//",
    u"-//ietf//dtd html 3.2 final//",
    u"-//ietf//dtd html 3.2//",
    u"-//ietf//dtd html 3//",
    u"-//ietf//dtd html level 0//",
    u"-//ietf//dtd html level 1//",
    u"-//ietf//dtd html level 2//",
    u"-//ietf//dtd html level 3//",
    u"-//ietf//dtd html strict level 0//",
    u"-//ietf//dtd html strict level 1//",
    u"-//ietf//dtd html strict level 2//",
    u"-//ietf//dtd html strict level 3//",
    u"-//ietf//dtd html strict//",
    u"-//ietf//dtd html//",
    u"-//metrius//dtd metrius presentational//",
    u"-//microsoft//dtd internet explorer 2.0 html strict//",
    u"-//microsoft//dtd internet explorer 2.0 html//",
    u"-//microsoft//dtd internet explorer 2.0 tables//",
    u"-//microsoft//dtd internet explorer 3.0 html strict//",
    u"-//microsoft//dtd internet explorer 3.0 html//",
    u"-//microsoft//dtd internet explorer 3.0 tables//",
    u"-//netscape comm. corp.//dtd html//",
    u"-//netscape comm. corp.//dtd strict html//",
    u"-//o'reilly and associates//dtd html 2.0//",
    u"-//o'reilly and associates//dtd html extended 1.0//",
    u"-//o'reilly and associates//dtd html extended relaxed 1.0//",
    u"-//softquad software//dtd hotmetal pro "
    u"6.0::19990601::extensions to html 4.0//",
    u"-//softquad//dtd hotmetal pro 4.0::19971010::extensions to html 4.0//",
    u"-//spyglass//dtd html 2.0 extended//",
    u"-//sq//dtd html 2.0 hotmetal + extensions//",
    u"-//sun microsystems corp.//dtd hotjava html//",
    u"-//sun microsystems corp.//dtd hotjava strict html//",
    u"-//w3c//dtd html 3 1995-03-24//",
    u"-//w3c//dtd html 3.2 draft//",
    u"-//w3c//dtd html 3.2 final//",
    u"-//w3c//dtd html 3.2//",
    u"-//w3c//dtd html 3.2s draft//",
    u"-//w3c//dtd html 4.0 frameset//",
    u"-//w3c//dtd html 4.0 transitional//",
    u"-//w3c//dtd html experimental 19960712//",
    u"-//w3c//dtd html experimental 970421//",
    u"-//w3c//dtd w3 html//",
    u"-//w3o//dtd w3 html 3.0//",
    u"-//webtechs//dtd mozilla html 2.0//",
    u"-//webtechs//dtd mozilla html//"};

bool StartsWithIgnoringCase(std::u16string_view text,
                            std::u16string_view prefix) {
  return text.size() >= prefix.size() &&
         base::EqualsCaseInsensitiveASCII(text.substr(0, prefix.size()),
                                          prefix);
}

// Blink's HTMLConstructionSite::SetCompatibilityModeFromDoctype(), which
// takes a missing identifier for an empty one.
Document::CompatibilityMode CompatibilityModeFromDoctype(
    const HtmlToken& token) {
  using Mode = Document::CompatibilityMode;
  if (token.force_quirks) {
    return Mode::kQuirks;
  }
  const std::u16string public_id = token.public_identifier.value_or(u"");
  const std::u16string system_id = token.system_identifier.value_or(u"");
  const bool frameset_or_transitional =
      StartsWithIgnoringCase(public_id, u"-//w3c//dtd html 4.01 frameset//") ||
      StartsWithIgnoringCase(public_id,
                             u"-//w3c//dtd html 4.01 transitional//");
  if (token.name != u"html" ||
      std::any_of(kQuirksPublicIdPrefixes.begin(),
                  kQuirksPublicIdPrefixes.end(),
                  [&public_id](std::u16string_view prefix) {
                    return StartsWithIgnoringCase(public_id, prefix);
                  }) ||
      base::EqualsCaseInsensitiveASCII(
          public_id, u"-//w3o//dtd w3 html strict 3.0//en//") ||
      base::EqualsCaseInsensitiveASCII(public_id,
                                       u"-/w3c/dtd html 4.0 transitional/en") ||
      base::EqualsCaseInsensitiveASCII(public_id, u"html") ||
      base::EqualsCaseInsensitiveASCII(
          system_id,
          u"http://www.ibm.com/data/dtd/v11/ibmxhtml1-transitional.dtd") ||
      (system_id.empty() && frameset_or_transitional)) {
    return Mode::kQuirks;
  }
  if (StartsWithIgnoringCase(public_id, u"-//w3c//dtd xhtml 1.0 frameset//") ||
      StartsWithIgnoringCase(public_id,
                             u"-//w3c//dtd xhtml 1.0 transitional//") ||
      (!system_id.empty() && frameset_or_transitional)) {
    return Mode::kLimitedQuirks;
  }
  return Mode::kNoQuirks;
}

HtmlToken StartTag(std::u16string_view name) {
  HtmlToken token;
  token.type = HtmlToken::Type::kStartTag;
  token.name = name;
  return token;
}

HtmlToken EndTag(std::u16string_view name) {
  HtmlToken token;
  token.type = HtmlToken::Type::kEndTag;
  token.name = name;
  return token;
}

// Blink's limit on how deep the parser nests elements. An element deeper goes
// in beside its parent.
constexpr size_t kMaximumDomTreeDepth = 512;

// Where a node goes: before `next_child` in `parent`, or at its end.
struct InsertionLocation {
  cppgc::Persistent<Node> parent;
  cppgc::Persistent<Node> next_child;
};

}  // namespace

// The tree construction stage, as Blink's HTMLTreeBuilder and
// HTMLConstructionSite have it, without the parts of Blink's that a Page has
// no use for: document patching, custom elements and the counters of its
// use.
bool IsForeignContentBreakoutStartTag(const HtmlToken& token) {
  if (token.name == u"font") {
    return FindTokenAttribute(token, u"color") ||
           FindTokenAttribute(token, u"face") ||
           FindTokenAttribute(token, u"size");
  }
  return IsOneOf(token.name, kForeignContentBreakoutNames);
}

class HtmlTreeBuilder {
 public:
  // For a document. What the builder refers to stays in `references`, which
  // outlives it.
  HtmlTreeBuilder(HtmlTreeBuilderReferences& references,
                  HtmlTokenizer& tokenizer,
                  const HtmlParserOptions& options)
      : references_(references),
        document_(&references.document()),
        tokenizer_(tokenizer),
        scripting_flag_(options.scripting_flag),
        include_shadow_roots_(options.include_shadow_roots),
        registry_(references.document().CustomElementRegistry()),
        sanitizer_(options.sanitizer) {}

  // For a fragment whose context is `context`, as the standard's fragment
  // parsing algorithm sets the builder up. Blink's root is the fragment
  // itself, where the standard's is an html element: the nodes that the
  // fragment ends up with are the same.
  HtmlTreeBuilder(HtmlTreeBuilderReferences& references,
                  Element& context,
                  HtmlTokenizer& tokenizer,
                  const HtmlParserOptions& options)
      : references_(references),
        document_(&references.document()),
        tokenizer_(tokenizer),
        scripting_flag_(options.scripting_flag),
        include_shadow_roots_(options.include_shadow_roots),
        registry_(options.fragment_registry),
        sanitizer_(options.sanitizer),
        fragment_context_(&context),
        context_entry_{&context, IsHtmlAnnotationXml(context)} {
    references_->Keep(&context);
    root_ = document_->CreateElement(html_names::kXhtmlNamespace, std::nullopt,
                                     u"html");
    references_->Keep(root_);
    open_elements_.push_back({root_, false});
    // Blink's TokenizerStateForContextElement(), which starts in PLAINTEXT
    // where the standard starts in RAWTEXT or script data, as Blink's fragment
    // parser reports no errors.
    if (IsHTMLElementNamed(context, {u"title", u"textarea"})) {
      tokenizer_->SetState(HtmlTokenizer::State::kRcdata);
    } else if (IsHTMLElementNamed(context,
                                  {u"style", u"xmp", u"iframe", u"noembed",
                                   u"noframes", u"script", u"plaintext"}) ||
               (scripting_flag_ &&
                IsHTMLElementNamed(context, {u"noscript"}))) {
      tokenizer_->SetState(HtmlTokenizer::State::kPlaintext);
    }
    if (context.HasHTMLTagName(u"template")) {
      template_modes_.push_back(Mode::kTemplateContents);
    }
    ResetInsertionModeAppropriately();
    // Blink leaves the form element pointer null for a context in a
    // template's contents, whose document is a template document.
    for (Node* node = context.GetDocument().IsTemplateDocument() ? nullptr
                                                                 : &context;
         node; node = node->ParentNode()) {
      if (node->IsElementNode() &&
          static_cast<Element*>(node)->HasHTMLTagName(u"form")) {
        form_element_ = static_cast<Element*>(node);
        references_->Keep(form_element_);
        break;
      }
    }
    UpdateTokenizerFlags();
  }

  HtmlTreeBuilder(const HtmlTreeBuilder&) = delete;
  HtmlTreeBuilder& operator=(const HtmlTreeBuilder&) = delete;

  // Processes one token. Returns the script element whose end tag it was.
  Element* ProcessToken(HtmlToken& token) {
    ended_script_ = nullptr;
    CompactReferences();
    if (ShouldProcessTokenInForeignContent(token)) {
      ProcessTokenInForeignContent(token);
    } else {
      ProcessTokenInHtmlContent(token);
    }
    UpdateTokenizerFlags();
    return std::exchange(ended_script_, nullptr).get();
  }

  Element* fragment_root() const { return root_; }
  // HTMLTreeBuilder::SetShouldSkipLeadingNewline().
  void SetShouldSkipLeadingNewline(bool skip) { skip_leading_newline_ = skip; }
  // Blink's kAllowScriptingContentAndDoNotMarkAlreadyStarted: the script
  // elements are neither the parser's nor already started.
  void SetScriptsRunnable() { scripts_parser_inserted_ = false; }
  // Blink's kAllowScriptingContentAndMarkAsParserInserted, which a stream
  // with runScripts parses with: the script elements of the fragment are the
  // parser's but not already started, so that the stream's script runner
  // runs them (html_stream.cc).
  void SetScriptsMarkedAsParserInserted() {
    fragment_scripts_already_started_ = false;
  }
  // Blink's ParserRootInsertionPoint, for a fragment that a stream parses:
  // what the fragment's root would take goes into `target`, before
  // `ref_node` while that is still its child, or at its end.
  // Blink's HTMLDocumentParser::StopParsing() of a fragment: an open script
  // element has already started, so that what is left of it never runs, and
  // every open element leaves the stack, as the HTML Standard aborts a
  // parser, so that a style element that a stream left open still gets its
  // sheet.
  void StopParsing() {
    for (const OpenElement& entry : open_elements_) {
      Element& element = *entry.element;
      if (element.HasHTMLTagName(u"script")) {
        static_cast<HTMLScriptElement&>(element).SetAlreadyStarted();
      } else if (element.LocalName() == u"script" &&
                 element.NamespaceURI() == html_names::kSvgNamespace) {
        static_cast<SVGScriptElement&>(element).SetAlreadyStarted();
      }
    }
    PopAll();
  }
  void SetRootInsertionPoint(Node& target, Node* ref_node) {
    root_target_ = &target;
    root_ref_ = ref_node;
    references_->Keep(&target);
    if (ref_node) {
      references_->Keep(ref_node);
    }
  }

 private:
  enum class Mode {
    kInitial,
    kBeforeHtml,
    kBeforeHead,
    kInHead,
    kInHeadNoscript,
    kAfterHead,
    kInBody,
    kText,
    kInTable,
    kInTableText,
    kInCaption,
    kInColumnGroup,
    kInTableBody,
    kInRow,
    kInCell,
    kTemplateContents,
    kAfterBody,
    kInFrameset,
    kAfterFrameset,
    kAfterAfterBody,
    kAfterAfterFrameset,
  };

  // An element on the stack of open elements.
  struct OpenElement {
    CPPGC_PLUGIN_IGNORE("|references_| holds it.")
    raw_ptr<Element> element;
    // Whether it is a MathML annotation-xml element whose start tag gave it
    // an encoding that makes it an HTML integration point. Blink reads the
    // attribute from the token, which a script cannot change.
    bool html_annotation_xml = false;
    // Where its children go, once foster parenting found where it would go
    // and the sanitizer puts its children in its place, as Blink's
    // HTMLStackItem::SetReplacedInsertionLocation() keeps it.
    bool replaced_with_children = false;
    CPPGC_PLUGIN_IGNORE("|references_| holds it.")
    raw_ptr<Node> replaced_parent;
    CPPGC_PLUGIN_IGNORE("|references_| holds it.")
    raw_ptr<Node> replaced_next_child;
  };

  // An entry of the list of active formatting elements: an element, with the
  // start tag that made it, or a marker.
  struct FormattingEntry {
    bool IsMarker() const { return !element; }

    CPPGC_PLUGIN_IGNORE("|references_| holds it.")
    raw_ptr<Element> element;
    HtmlToken token;
  };

  // Blink's Patch, for a template whose for attribute names markers, as
  // DocumentPatching, on for stable in the Engine Release, has it: the
  // template's children go in `parent`, and the template goes nowhere.
  // DeclarativeFragment, which would buffer a patch or fetch it, is
  // experimental, so no patch here does.
  struct Patch {
    CPPGC_PLUGIN_IGNORE("|references_| holds it.")
    raw_ptr<Node> parent;
    CPPGC_PLUGIN_IGNORE("|references_| holds it.")
    raw_ptr<Node> start_marker;
    // None for a start marker with no end marker.
    CPPGC_PLUGIN_IGNORE("|references_| holds it.")
    raw_ptr<Node> end_marker;
  };

  static bool IsHtmlAnnotationXml(const Element& element) {
    if (!IsMathMlElementNamed(element, {u"annotation-xml"})) {
      return false;
    }
    const std::u16string* encoding = element.FindAttribute(u"encoding");
    return encoding &&
           (base::EqualsCaseInsensitiveASCII(*encoding, u"text/html") ||
            base::EqualsCaseInsensitiveASCII(*encoding,
                                             u"application/xhtml+xml"));
  }

  static bool IsHtmlIntegrationPoint(const OpenElement& entry) {
    return entry.html_annotation_xml ||
           IsSvgElementNamed(*entry.element,
                             {u"foreignObject", u"desc", u"title"});
  }

  static bool IsMathMlTextIntegrationPoint(const Element& element) {
    return IsMathMlElementNamed(element,
                                {u"mi", u"mo", u"mn", u"ms", u"mtext"});
  }

  // The elements of other namespaces that Blink takes for scope markers and
  // special elements.
  static bool IsForeignScopeMarker(const Element& element) {
    return IsMathMlElementNamed(element, {u"mi", u"mo", u"mn", u"ms", u"mtext",
                                          u"annotation-xml"}) ||
           IsSvgElementNamed(element, {u"foreignObject", u"desc", u"title"});
  }

  static bool IsSpecial(const Element& element) {
    return element.IsHTMLElement() ? IsOneOf(element.LocalName(), kSpecialNames)
                                   : IsForeignScopeMarker(element);
  }

  bool IsFragment() const { return fragment_context_; }

  // Whether a template is open, which Blink's IsParsingTemplateContents()
  // asks.
  bool IsParsingTemplateContents() const {
    return std::any_of(open_elements_.begin(), open_elements_.end(),
                       [](const OpenElement& entry) {
                         return entry.element->HasHTMLTagName(u"template");
                       });
  }

  // The tokenizer's flags for the next token, as Blink's
  // UpdateTokenizerFlags() sets them.
  void UpdateTokenizerFlags() {
    bool in_other_namespace = false;
    bool in_foreign_content = false;
    if (!open_elements_.empty()) {
      const OpenElement& adjusted = AdjustedCurrentEntry();
      in_other_namespace = !adjusted.element->IsHTMLElement();
      in_foreign_content = in_other_namespace &&
                           !IsHtmlIntegrationPoint(adjusted) &&
                           !IsMathMlTextIntegrationPoint(*adjusted.element);
    }
    tokenizer_->SetForceNullCharacterReplacement(mode_ == Mode::kText ||
                                                 in_foreign_content);
    tokenizer_->SetAllowCdata(in_other_namespace);
  }

  // The stack of open elements.

  Element& CurrentNode() const { return *open_elements_.back().element; }
  bool CurrentNodeIs(std::u16string_view name) const {
    return !open_elements_.empty() && CurrentNode().HasHTMLTagName(name);
  }
  bool CurrentIsRootNode() const { return open_elements_.size() == 1; }

  // The standard's adjusted current node.
  const OpenElement& AdjustedCurrentEntry() const {
    if (IsFragment() && open_elements_.size() == 1) {
      return context_entry_;
    }
    return open_elements_.back();
  }

  void Push(Element* element, const HtmlToken* token = nullptr) {
    bool html_annotation_xml = false;
    if (token && IsMathMlElementNamed(*element, {u"annotation-xml"})) {
      const std::u16string* encoding = FindTokenAttribute(*token, u"encoding");
      html_annotation_xml =
          encoding &&
          (base::EqualsCaseInsensitiveASCII(*encoding, u"text/html") ||
           base::EqualsCaseInsensitiveASCII(*encoding,
                                            u"application/xhtml+xml"));
    }
    open_elements_.push_back({element, html_annotation_xml});
  }

  // Each element that leaves the stack finishes its children.
  void Pop() {
    CHECK_GT(open_elements_.size(), 1u);
    Element& element = *open_elements_.back().element;
    open_elements_.pop_back();
    FinishParsingChildren(element);
  }

  // Pops elements until one of the HTML namespace named `name` is popped.
  void PopUntilPopped(std::u16string_view name) {
    while (!CurrentNode().HasHTMLTagName(name)) {
      Pop();
    }
    Pop();
  }

  void PopUntilPopped(const Element& element) {
    while (&CurrentNode() != &element) {
      Pop();
    }
    Pop();
  }

  void PopUntilNumberedHeaderPopped() {
    while (!IsHTMLElementNamed(CurrentNode(), kHeadingNames)) {
      Pop();
    }
    Pop();
  }

  // Blink's PopUntilTableScopeMarker() and its kin, which stop at the root.
  void PopUntil(Names names) {
    while (!CurrentIsRootNode() && !IsHTMLElementNamed(CurrentNode(), names)) {
      Pop();
    }
  }
  void PopUntilTableScopeMarker() {
    PopUntil({u"table", u"template", u"html"});
  }
  void PopUntilTableBodyScopeMarker() {
    PopUntil({u"tbody", u"tfoot", u"thead", u"template", u"html"});
  }
  void PopUntilTableRowScopeMarker() {
    PopUntil({u"tr", u"template", u"html"});
  }

  void PopUntilForeignContentScopeMarker() {
    while (true) {
      const OpenElement& entry = open_elements_.back();
      if (entry.element->IsHTMLElement() ||
          IsMathMlTextIntegrationPoint(*entry.element) ||
          IsHtmlIntegrationPoint(entry)) {
        return;
      }
      Pop();
    }
  }

  void PopAll() {
    while (!open_elements_.empty()) {
      Element& element = *open_elements_.back().element;
      open_elements_.pop_back();
      FinishParsingChildren(element);
    }
  }

  // The index of `element` in the stack.
  std::optional<size_t> StackIndexOf(const Element* element) const {
    for (size_t i = open_elements_.size(); i > 0; --i) {
      if (open_elements_[i - 1].element.get() == element) {
        return i - 1;
      }
    }
    return std::nullopt;
  }

  bool StackContains(const Element* element) const {
    return StackIndexOf(element).has_value();
  }

  void RemoveFromStack(Element* element) {
    if (const std::optional<size_t> index = StackIndexOf(element)) {
      open_elements_.erase(open_elements_.begin() +
                           static_cast<ptrdiff_t>(*index));
      FinishParsingChildren(*element);
    }
  }

  // The topmost HTML element named `name` on the stack, as an index.
  std::optional<size_t> Topmost(std::u16string_view name) const {
    for (size_t i = open_elements_.size(); i > 0; --i) {
      if (open_elements_[i - 1].element->HasHTMLTagName(name)) {
        return i - 1;
      }
    }
    return std::nullopt;
  }

  enum class Scope {
    kDefault,
    kListItem,
    kButton,
    kTable,
  };

  // Blink's scope markers, under which select is one, and so are the
  // elements of other namespaces that IsScopeMarkerNonHTML() names.
  static bool IsScopeMarker(const Element& element, Scope scope) {
    if (scope == Scope::kTable) {
      return IsHTMLElementNamed(element, {u"html", u"table", u"template"});
    }
    if (!element.IsHTMLElement()) {
      return IsForeignScopeMarker(element);
    }
    if (IsOneOf(element.LocalName(),
                {u"applet", u"caption", u"html", u"marquee", u"object",
                 u"table", u"td", u"template", u"th", u"select"})) {
      return true;
    }
    switch (scope) {
      case Scope::kListItem:
        return IsOneOf(element.LocalName(), {u"ol", u"ul"});
      case Scope::kButton:
        return element.LocalName() == u"button";
      default:
        return false;
    }
  }

  bool InScope(Names names, Scope scope = Scope::kDefault) const {
    for (size_t i = open_elements_.size(); i > 0; --i) {
      const Element& element = *open_elements_[i - 1].element;
      if (IsHTMLElementNamed(element, names)) {
        return true;
      }
      if (IsScopeMarker(element, scope)) {
        return false;
      }
    }
    return false;
  }

  bool InScope(const Element& target) const {
    for (size_t i = open_elements_.size(); i > 0; --i) {
      const Element& element = *open_elements_[i - 1].element;
      if (&element == &target) {
        return true;
      }
      if (IsScopeMarker(element, Scope::kDefault)) {
        return false;
      }
    }
    return false;
  }

  bool InTableScope(Names names) const { return InScope(names, Scope::kTable); }

  void GenerateImpliedEndTags(std::u16string_view except = u"") {
    while (IsHTMLElementNamed(CurrentNode(), kImpliedEndTagNames) &&
           CurrentNode().LocalName() != except) {
      Pop();
    }
  }

  // The list of active formatting elements.

  std::optional<size_t> FormattingIndexOf(const Element* element) const {
    for (size_t i = formatting_elements_.size(); i > 0; --i) {
      if (formatting_elements_[i - 1].element.get() == element) {
        return i - 1;
      }
    }
    return std::nullopt;
  }

  bool FormattingContains(const Element* element) const {
    return FormattingIndexOf(element).has_value();
  }

  void RemoveFromFormatting(const Element* element) {
    if (const std::optional<size_t> index = FormattingIndexOf(element)) {
      formatting_elements_.erase(formatting_elements_.begin() +
                                 static_cast<ptrdiff_t>(*index));
    }
  }

  void AppendMarker() { formatting_elements_.push_back({}); }

  void ClearFormattingToLastMarker() {
    while (!formatting_elements_.empty()) {
      const bool marker = formatting_elements_.back().IsMarker();
      formatting_elements_.pop_back();
      if (marker) {
        return;
      }
    }
  }

  // Blink's ClosestElementInScopeWithName(): the last element of the HTML
  // namespace named `name` after the last marker.
  Element* FormattingElementAfterLastMarker(std::u16string_view name) const {
    for (size_t i = formatting_elements_.size(); i > 0; --i) {
      const FormattingEntry& entry = formatting_elements_[i - 1];
      if (entry.IsMarker()) {
        return nullptr;
      }
      if (entry.element->HasHTMLTagName(name)) {
        return entry.element.get();
      }
    }
    return nullptr;
  }

  // Appends the current node with the token that made it, after the Noah's
  // Ark clause: no more than three of the same name and attributes after the
  // last marker.
  void AppendFormattingElement(const HtmlToken& token) {
    constexpr size_t kNoahsArkCapacity = 3;
    CPPGC_PLUGIN_IGNORE("|references_| holds them.")
    std::vector<const Element*> candidates;
    for (size_t i = formatting_elements_.size(); i > 0; --i) {
      const FormattingEntry& entry = formatting_elements_[i - 1];
      if (entry.IsMarker()) {
        break;
      }
      if (entry.token.name != token.name ||
          entry.element->NamespaceURI() != CurrentNode().NamespaceURI() ||
          entry.token.attributes.size() != token.attributes.size()) {
        continue;
      }
      const bool same_attributes =
          std::all_of(token.attributes.begin(), token.attributes.end(),
                      [&entry](const HtmlAttribute& attribute) {
                        const std::u16string* value =
                            FindTokenAttribute(entry.token, attribute.name);
                        return value && *value == attribute.value;
                      });
      if (same_attributes) {
        candidates.push_back(entry.element.get());
      }
    }
    for (size_t i = kNoahsArkCapacity - 1; i < candidates.size(); ++i) {
      RemoveFromFormatting(candidates[i]);
    }
    formatting_elements_.push_back({&CurrentNode(), token});
  }

  // Blink's IndexOfFirstUnopenFormattingElement().
  std::optional<size_t> FirstUnopenFormattingIndex() const {
    if (formatting_elements_.empty()) {
      return std::nullopt;
    }
    for (size_t i = formatting_elements_.size(); i > 0; --i) {
      const FormattingEntry& entry = formatting_elements_[i - 1];
      if (entry.IsMarker() || StackContains(entry.element.get())) {
        if (i < formatting_elements_.size()) {
          return i;
        }
        return std::nullopt;
      }
    }
    return 0;
  }

  void ReconstructActiveFormattingElements() {
    while (const std::optional<size_t> index = FirstUnopenFormattingIndex()) {
      const HtmlToken token = formatting_elements_[*index].token;
      Element* const element =
          CreateElement(token, html_names::kXhtmlNamespace);
      AttachOrFosterParent(element, &token);
      formatting_elements_[*index].element = element;
    }
  }

  // Making and inserting nodes, as Blink's HTMLConstructionSite does.

  static bool IsTemplate(const Node& node) {
    return node.IsElementNode() &&
           static_cast<const Element&>(node).HasHTMLTagName(u"template");
  }

  // Blink's OwnerDocumentForCurrentNode(): the document of where what the
  // parser makes goes, the current node, or where the sanitizer or a
  // stream's root insertion point moves it, which for a template is its
  // contents' template document, or for a patching one the document of where
  // its patch puts its children.
  Document& OwnerDocumentForCurrentNode() const {
    if (open_elements_.empty()) {
      return *document_;
    }
    Node* node =
        AdjustInsertionLocation(CurrentInsertionLocation()).parent.Get();
    while (IsTemplate(*node)) {
      // A declarative template's children are its host's document's.
      if (const auto target = shadow_targets_.find(static_cast<Element*>(node));
          target != shadow_targets_.end()) {
        return target->second->GetDocument();
      }
      const auto it = patches_.find(static_cast<Element*>(node));
      if (it == patches_.end()) {
        return static_cast<HTMLTemplateElement*>(node)
            ->Content()
            ->GetDocument();
      }
      node = it->second.parent;
    }
    return node->GetDocument();
  }

  // Blink's "create an element for the token". The attributes of a foreign
  // element that "adjust foreign attributes" names go in their namespaces.
  // With a sanitizer, an element that it does not keep is made in the
  // template document, where it fetches nothing and no definition takes it,
  // and the is attribute counts only where the sanitizer keeps it. A fragment
  // that a sanitizer cleans is made in a template document, of no registry,
  // but a stream's, which Blink's HTMLStream makes in its container's
  // document, with the container's registry.
  // `document_registry` takes the registry of the document of the current
  // node, Blink's DefaultRegistry(), as its InsertScriptElement() and
  // InsertHTMLHtmlStartTagBeforeHTML() do, in place of the intended
  // parent's.
  Element* CreateElement(const HtmlToken& token,
                         const char16_t* namespace_uri,
                         bool document_registry = false) {
    const bool foreign = namespace_uri != html_names::kXhtmlNamespace;
    CustomElementRegistry* const registry =
        document_registry
            ? OwnerDocumentForCurrentNode().CustomElementRegistry()
            : RegistryForToken(token);
    if (!foreign && !IsFragment() && !sanitizer_) {
      if (CustomElementDefinition* const definition =
              DefinitionForToken(token, registry)) {
        return CreateDefinedElement(token, *definition);
      }
    }
    std::optional<SanitizerName> sanitizer_name;
    if (sanitizer_) {
      sanitizer_name =
          SanitizerName{.local_name = token.name,
                        .namespace_uri = std::u16string(namespace_uri)};
    }
    // Whether the token's is attribute counts: always without a sanitizer,
    // and with one only where it keeps the attribute, as Blink's
    // sanitizer_allows_is_attribute has it.
    const bool is_allowed =
        !sanitizer_name ||
        sanitizer_->configuration.AllowIsAttribute(*sanitizer_name);
    // An HTML element's is value goes into its creation, which looks its
    // definition up with it in the registry, which the element keeps, as
    // Blink's HTMLConstructionSite does, so that a fragment's customized
    // built-in element gets its upgrade reaction. An element that the
    // sanitizer does not keep is made in the template document, of no
    // registry, as Blink looks no definition up for it, so that none takes
    // it.
    const bool element_allowed =
        !sanitizer_name ||
        sanitizer_->configuration.IsElementAllowed(*sanitizer_name);
    Document& document = OwnerDocumentForCurrentNode();
    Element* const element =
        (element_allowed ? document : document.EnsureTemplateDocument())
            .CreateElement(
                namespace_uri, std::nullopt, token.name,
                foreign || !is_allowed ? std::nullopt : IsAttributeOf(token),
                element_allowed ? registry : nullptr);
    // CreateElementFlags::ByParser() and ByFragmentParser(): the link and
    // style elements that the parser makes hold scripts back, and an object
    // loads nothing until the parser has put in its children.
    if (!foreign && token.name == u"link") {
      static_cast<HTMLLinkElement*>(element)->SetCreatedByParser();
    } else if (StyleElement* const style = StyleElement::From(*element)) {
      style->SetCreatedByParser();
    } else if (element->HasHTMLTagName(u"object")) {
      static_cast<HTMLObjectElement*>(element)->SetCreatedByParser();
    }
    if (!foreign) {
      AssociateWithFormElementPointer(*element);
    }
    // An input's type waits for all of its attributes, as
    // CreateElementFlags::ByParser() and Element::ParserSetAttributes() have
    // it, unless a constructor has already given it some.
    HTMLInputElement* const parser_input =
        !foreign && element->HasHTMLTagName(u"input") &&
                !element->HasAttributes()
            ? static_cast<HTMLInputElement*>(element)
            : nullptr;
    if (parser_input) {
      parser_input->SetCreatedByParser();
    }
    const bool has_own_attributes = element->HasAttributes();
    for (const HtmlAttribute& attribute : token.attributes) {
      if (const std::optional<QualifiedName> name =
              foreign ? ForeignAttributeName(attribute.name) : std::nullopt) {
        element->SetAttributeWithoutValidation(*name, attribute.value);
      } else {
        element->SetAttributeWithoutValidation(attribute.name, attribute.value);
      }
    }
    if (!has_own_attributes) {
      element->SetHasShareableData();
    }
    if (token.has_duplicate_attribute) {
      element->SetHasDuplicateAttribute();
    }
    if (parser_input) {
      parser_input->ParserDidSetAttributes();
    }
    // The token's is attribute gives a foreign element its is value, where
    // the sanitizer keeps it.
    if (foreign && is_allowed) {
      if (const std::u16string* const is = element->FindAttribute(u"is")) {
        element->SetIsValue(*is);
      }
    }
    references_->Keep(element);
    return element;
  }

  // HTMLConstructionSite::CreateElement(), step 12: a form-associated
  // element of a window's document, made while the form element pointer is
  // set, is associated with that form, if connected, before its attributes
  // go on, so that its form attribute then resets its form owner. Blink asks
  // for the document's frame, which a document of no browsing context, such
  // as a template's contents', DOMParser's or createHTMLDocument()'s, lacks,
  // as it has no window in a Page. An element whose definition the parser
  // runs is not associated, as in Blink.
  void AssociateWithFormElementPointer(Element& element) {
    if (!form_element_ || !element.IsHTMLElement() ||
        !element.GetDocument().DefaultView()) {
      return;
    }
    auto* const form = static_cast<HTMLFormElement*>(form_element_.get());
    auto& html_element = static_cast<HTMLElement&>(element);
    if (ListedElement* const listed = html_element.ToListedElementOrNull()) {
      listed->AssociateByParser(form);
    } else if (html_element.HasHTMLTagName(u"img")) {
      static_cast<HTMLImageElement&>(html_element).AssociateByParser(form);
    }
  }

  // The value of the token's is attribute, or nothing.
  static std::optional<std::u16string> IsAttributeOf(const HtmlToken& token) {
    for (const HtmlAttribute& attribute : token.attributes) {
      if (attribute.name == u"is") {
        return attribute.value;
      }
    }
    return std::nullopt;
  }

  // HTMLConstructionSite::CreateElement()'s "look up a custom element
  // registry given intended parent": the parser's own (registry_), but for
  // a parent that may have another, the parent's, a template's contents
  // having none, but a declarative template's, its shadow root's; and none
  // for a token with a customelementregistry attribute.
  CustomElementRegistry* RegistryForToken(const HtmlToken& token) {
    CustomElementRegistry* registry = registry_;
    Document& document = OwnerDocumentForCurrentNode();
    // The intended parent is where the element would go: the current node,
    // or with a sanitizer that puts an open element's children in its place,
    // where that element would go, as Blink walks the stack for it. The root
    // of a stream's fragment stays the root, so that its top-level elements
    // take the registry that the stream began with.
    Node* const intended_parent =
        open_elements_.empty()
            ? static_cast<Node*>(document_.get())
            : AdjustForUnwrappedElements({&CurrentNode(), nullptr})
                  .parent.Get();
    if (open_elements_.empty() ||
        intended_parent != open_elements_.front().element.get()) {
      if (IsTemplate(*intended_parent)) {
        auto* const template_element = static_cast<Element*>(intended_parent);
        // A patch, which is never buffered, keeps the parser's.
        if (patches_.contains(template_element)) {
        } else if (const auto target = shadow_targets_.find(template_element);
                   target != shadow_targets_.end()) {
          registry = target->second->CustomElementRegistry();
        } else {
          registry = nullptr;
        }
      } else if (document.IsTemplateDocument()) {
        registry = nullptr;
      } else if (IsFragment() || document.ScopedCustomElementRegistryUsed() ||
                 &document != document_) {
        if (intended_parent->IsElementNode()) {
          registry =
              static_cast<Element*>(intended_parent)->CustomElementRegistry();
        } else if (intended_parent->IsShadowRoot()) {
          registry = static_cast<ShadowRoot*>(intended_parent)
                         ->CustomElementRegistry();
        }
      }
    }
    if (registry && HasCustomElementRegistryAttribute(token)) {
      document.SetScopedCustomElementRegistryUsed();
      registry = nullptr;
    }
    return registry;
  }

  static bool HasCustomElementRegistryAttribute(const HtmlToken& token) {
    for (const HtmlAttribute& attribute : token.attributes) {
      if (attribute.name == u"customelementregistry") {
        return true;
      }
    }
    return false;
  }

  // HTMLConstructionSite::LookUpCustomElementDefinition(): the definition
  // that `registry` has for the token's name and is attribute.
  CustomElementDefinition* DefinitionForToken(const HtmlToken& token,
                                              CustomElementRegistry* registry) {
    if (!registry) {
      return nullptr;
    }
    const std::optional<std::u16string> is = IsAttributeOf(token);
    return registry->DefinitionFor(is ? *is : token.name, token.name);
  }

  // The steps that "will execute script" gives "create an element for the
  // token", which a document's parser takes for a defined name, as Blink's
  // HTMLConstructionSite::CreateElement() does: with document.open() and
  // write() throwing, a microtask checkpoint if no script runs, and an element
  // queue of its own, the constructor runs now, and the token's attributes go
  // on with setAttribute(), as the constructor may have set some, which
  // queues attributeChangedCallback for those observed. The queue's reactions
  // run as the steps end.
  Element* CreateDefinedElement(const HtmlToken& token,
                                CustomElementDefinition& definition) {
    Document& document = OwnerDocumentForCurrentNode();
    const ThrowOnDynamicMarkupInsertionCountIncrementer throw_on_insertion(
        document);
    // Blink takes the script nesting level for the JavaScript execution
    // context stack.
    const DocumentParser* const parser = references_->document().Parser();
    if (!parser || !parser->IsExecutingScript()) {
      v8::MicrotasksScope::PerformCheckpoint(v8::Isolate::GetCurrent());
    }
    cppgc::Persistent<Element> element;
    {
      const CEReactionsScope reactions(v8::Isolate::GetCurrent());
      element = definition.CreateElement(
          document,
          QualifiedName{
              .local_name = token.name,
              .namespace_uri = std::u16string(html_names::kXhtmlNamespace)},
          /*asynchronous=*/false);
      // A customized built-in object loads nothing until the parser has put
      // in its children, as an object that the parser makes.
      if (element->HasHTMLTagName(u"object")) {
        static_cast<HTMLObjectElement*>(element.Get())->SetCreatedByParser();
      }
      for (const HtmlAttribute& attribute : token.attributes) {
        element->SetAttributeWithoutValidation(attribute.name, attribute.value);
      }
      if (token.has_duplicate_attribute) {
        element->SetHasDuplicateAttribute();
      }
    }
    references_->Keep(element.Get());
    return element.Get();
  }

  // Lets go of the elements that the builder no longer refers to, once they
  // are many, so that elements that a script removed can go.
  void CompactReferences() {
    size_t live = 3 * open_elements_.size() + formatting_elements_.size() +
                  4 * patches_.size() + shadow_targets_.size() + 6;
    if (references_->size() <= 2 * live + 256) {
      return;
    }
    CPPGC_PLUGIN_IGNORE("|references_| holds them.")
    std::vector<Node*> nodes;
    nodes.reserve(live);
    for (const OpenElement& entry : open_elements_) {
      nodes.push_back(entry.element);
      for (Node* const node :
           {entry.replaced_parent.get(), entry.replaced_next_child.get()}) {
        if (node) {
          nodes.push_back(node);
        }
      }
    }
    for (const FormattingEntry& entry : formatting_elements_) {
      if (!entry.IsMarker()) {
        nodes.push_back(entry.element);
      }
    }
    for (Element* const element :
         {static_cast<Element*>(fragment_context_),
          static_cast<Element*>(root_), static_cast<Element*>(head_element_),
          static_cast<Element*>(form_element_)}) {
      if (element) {
        nodes.push_back(element);
      }
    }
    for (const auto& [template_element, patch] : patches_) {
      for (Node* const node :
           {static_cast<Node*>(template_element), patch.parent.get(),
            patch.start_marker.get(), patch.end_marker.get()}) {
        if (node) {
          nodes.push_back(node);
        }
      }
    }
    for (const auto& [template_element, shadow_root] : shadow_targets_) {
      nodes.push_back(shadow_root);
    }
    for (Node* const node : {root_target_.get(), root_ref_.get()}) {
      if (node) {
        nodes.push_back(node);
      }
    }
    references_->KeepOnly(nodes);
  }

  static void DetachFromParent(Node& node) {
    if (Node* const parent = node.ParentNode()) {
      parent->ParserRemoveChild(node);
    }
  }

  // The standard's "appropriate place for inserting a node" for a template:
  // the end of its contents, or where its patch puts its children
  // (Patch::Apply()): before the patch's end marker while that is still in
  // the patch's parent, else at the parent's end.
  void AdjustForTemplate(InsertionLocation& location) const {
    if (!IsTemplate(*location.parent)) {
      return;
    }
    auto* const template_element =
        static_cast<HTMLTemplateElement*>(location.parent.Get());
    // A declarative template's children go into its shadow root.
    if (const auto target = shadow_targets_.find(template_element);
        target != shadow_targets_.end()) {
      location.parent = target->second;
      location.next_child = nullptr;
      return;
    }
    if (const auto it = patches_.find(template_element); it != patches_.end()) {
      const Patch& patch = it->second;
      location.parent = patch.parent.get();
      location.next_child =
          patch.end_marker && patch.end_marker->ParentNode() == patch.parent
              ? patch.end_marker.get()
              : nullptr;
      return;
    }
    location.parent = template_element->Content();
    location.next_child = nullptr;
  }

  // Blink's InsertionLocation::IsValid(): the child that a node goes before is
  // still in the parent. A script or a custom element's callback may have
  // moved it, a stream's reference node among them.
  static bool IsValid(const InsertionLocation& location) {
    return !location.next_child ||
           location.next_child->ParentNode() == location.parent.Get();
  }

  // Blink's Insert(): nothing goes in where the location is no longer valid.
  void Insert(InsertionLocation location, Node* child) {
    if (!IsValid(location)) {
      return;
    }
    AdjustForTemplate(location);
    // Blink's Insert(): an element queue of its own around the insertion, as
    // "insert a foreign element" pushes one, so that a custom element's
    // callbacks, of leaving where a script put it too, run before the parser
    // goes on.
    const CEReactionsScope reactions(v8::Isolate::GetCurrent());
    DetachFromParent(*child);
    if (location.next_child &&
        location.next_child->ParentNode() == location.parent.Get()) {
      location.parent->ParserInsertBefore(child, *location.next_child,
                                          /*from_parser=*/true);
    } else {
      location.parent->ParserAppendChild(child, /*from_parser=*/true);
    }
  }

  // The sanitizer's part of the construction site, as Blink's
  // HTMLConstructionSite has it. DeclarativeFragment, which gives a patching
  // template a sanitizer of its own, is experimental, so the active
  // sanitizer is always the parse's.
  using SanitizerAction = SanitizerConfiguration::Action;

  // Blink's SanitizeAndReturnAction(): sanitizes `node`'s attributes, if it
  // stays, and says what to do with it.
  SanitizerAction SanitizeAndReturnAction(Node& node) const {
    return sanitizer_ ? sanitizer_->SanitizeAndReturnAction(node)
                      : SanitizerAction::kKeep;
  }

  // Blink's CheckSanitizerAction(): what to do with `node`, which it leaves
  // as it is.
  SanitizerAction CheckSanitizerAction(const Node& node) const {
    return sanitizer_ ? sanitizer_->CheckSanitizerAction(node)
                      : SanitizerAction::kKeep;
  }

  // Blink's ShouldInsertChild(): whether `child`, sanitized, goes in at
  // `location`. Whatever goes in a document stays.
  bool ShouldInsertChild(const InsertionLocation& location, Node& child) const {
    return !sanitizer_ || location.parent->IsDocumentNode() ||
           sanitizer_->Sanitize(child);
  }

  // Blink's IsUnwrappedBySanitizer(): whether the open element at `index`,
  // not the root, is one whose children the sanitizer puts in its place, so
  // that what goes in it goes where it would. A template's contents go with
  // it.
  bool IsUnwrappedBySanitizer(size_t index) const {
    const Element& element = *open_elements_[index].element;
    return index > 0 && !IsTemplate(element) &&
           sanitizer_->CheckSanitizerAction(element) ==
               SanitizerAction::kReplaceWithChildren;
  }

  // The sanitizer's part of Blink's AdjustInsertionLocation(): a location in
  // an open element whose children the sanitizer puts in its place moves to
  // where the element would go.
  InsertionLocation AdjustForUnwrappedElements(
      InsertionLocation location) const {
    if (!sanitizer_ || !location.parent->IsElementNode()) {
      return location;
    }
    for (std::optional<size_t> index =
             StackIndexOf(static_cast<Element*>(location.parent.Get()));
         index && IsUnwrappedBySanitizer(*index); index = *index - 1) {
      const OpenElement& entry = open_elements_[*index];
      if (entry.replaced_with_children) {
        return {entry.replaced_parent.get(), entry.replaced_next_child.get()};
      }
      location.parent = open_elements_[*index - 1].element.get();
    }
    return location;
  }

  // Blink's AdjustInsertionLocation(): a location in an open element whose
  // children the sanitizer puts in its place moves to where the element
  // would go, the parent's, or where foster parenting found for it; and one
  // in the root of a fragment that a stream parses moves to the root
  // insertion point.
  InsertionLocation AdjustInsertionLocation(InsertionLocation location) const {
    location = AdjustForUnwrappedElements(std::move(location));
    if (!root_target_ || location.parent.Get() != root_.get()) {
      return location;
    }
    return {root_target_.get(), root_ref_.get()};
  }

  // Blink's Attach(): inserts `child` at `location`, or beside its parent
  // once the stack is deeper than Blink allows, if the sanitizer keeps it.
  // An element begins its children once it is in, and a self-closing one
  // finishes them at once.
  void Attach(InsertionLocation location,
              Node* child,
              bool self_closing = false) {
    if (open_elements_.size() > kMaximumDomTreeDepth + 1 &&
        location.parent->ParentNode()) {
      location.parent = location.parent->ParentNode();
    }
    location = AdjustInsertionLocation(std::move(location));
    if (!ShouldInsertChild(location, *child)) {
      return;
    }
    Insert(std::move(location), child);
    if (child->IsElementNode()) {
      auto* const element = static_cast<Element*>(child);
      element->BeginParsingChildren();
      if (self_closing) {
        if (StyleElement* const style = StyleElement::From(*element)) {
          style->FinishParsingText();
        }
        element->FinishParsingChildren();
      }
    }
  }

  // Blink's CurrentInsertionLocation(): in the current node, or at the root
  // insertion point for the root of a fragment that a stream parses.
  InsertionLocation CurrentInsertionLocation() const {
    if (root_target_ && &CurrentNode() == root_) {
      return {root_target_.get(), root_ref_.get()};
    }
    return {&CurrentNode(), nullptr};
  }

  bool ShouldFosterParent() const {
    return redirect_to_foster_parent_ &&
           IsHTMLElementNamed(CurrentNode(), kFosterParentingNames);
  }

  // Blink's FindFosterSite(), the substeps of step 2 of the standard's
  // "appropriate place for inserting a node".
  InsertionLocation FindFosterSite() const {
    const std::optional<size_t> last_template = Topmost(u"template");
    const std::optional<size_t> last_table = Topmost(u"table");
    if (last_template && (!last_table || *last_template > *last_table)) {
      return {open_elements_[*last_template].element.get(), nullptr};
    }
    if (!last_table) {
      return {open_elements_.front().element.get(), nullptr};
    }
    // Step 2.5 of Blink's: a table whose children the sanitizer puts in its
    // place stands where foster parenting found for it.
    if (const OpenElement& entry = open_elements_[*last_table];
        entry.replaced_with_children) {
      return {entry.replaced_parent.get(), entry.replaced_next_child.get()};
    }
    Element& table = *open_elements_[*last_table].element;
    if (Node* const parent = table.ParentNode()) {
      const bool is_template =
          parent->IsElementNode() &&
          static_cast<Element*>(parent)->HasHTMLTagName(u"template");
      return {parent, is_template ? nullptr : &table};
    }
    return {open_elements_[*last_table - 1].element.get(), nullptr};
  }

  // Blink's FosterParent(): inserts `node` where foster parenting puts it,
  // if the sanitizer keeps it. An open element whose children the sanitizer
  // puts in its place keeps that place for them.
  void FosterParent(Node* node) {
    const InsertionLocation location =
        AdjustInsertionLocation(FindFosterSite());
    if (ShouldInsertChild(location, *node)) {
      Insert(location, node);
      // Blink's begins an element's children here, and finishes none, even
      // of a self-closing one.
      if (node->IsElementNode()) {
        static_cast<Element*>(node)->BeginParsingChildren();
      }
      return;
    }
    if (!node->IsElementNode() ||
        CheckSanitizerAction(*node) != SanitizerAction::kReplaceWithChildren) {
      return;
    }
    if (const std::optional<size_t> index =
            StackIndexOf(static_cast<Element*>(node))) {
      OpenElement& entry = open_elements_[*index];
      entry.replaced_with_children = true;
      entry.replaced_parent = location.parent.Get();
      entry.replaced_next_child = location.next_child.Get();
      references_->Keep(location.parent.Get());
      if (location.next_child) {
        references_->Keep(location.next_child.Get());
      }
    }
  }

  // Pushes `element` if `token` is not null, and inserts it where the current
  // node takes it or where foster parenting puts it. One that it does not
  // push is self-closing.
  void AttachOrFosterParent(Element* element, const HtmlToken* token) {
    const bool should_foster_parent = ShouldFosterParent();
    const InsertionLocation location = CurrentInsertionLocation();
    if (token) {
      Push(element, token);
    }
    if (should_foster_parent) {
      FosterParent(element);
    } else {
      Attach(location, element, /*self_closing=*/!token);
    }
  }

  void InsertHTMLElement(const HtmlToken& token) {
    AttachOrFosterParent(CreateElement(token, html_names::kXhtmlNamespace),
                         &token);
  }

  void InsertSelfClosingHTMLElement(const HtmlToken& token) {
    Element* const element = CreateElement(token, html_names::kXhtmlNamespace);
    AttachOrFosterParent(element, nullptr);
    // HTMLConstructionSite finishes a self-closing element's children as it
    // inserts it, which ends a link's mark of the parser.
    if (element->HasHTMLTagName(u"link")) {
      static_cast<HTMLLinkElement*>(element)->FinishParsingChildren();
    }
  }

  void InsertFormattingElement(const HtmlToken& token) {
    InsertHTMLElement(token);
    // Blink's feature CustomElementsDisableFormattingFixups, on for stable,
    // keeps customized built-in elements off the list.
    if (FindTokenAttribute(token, u"is")) {
      return;
    }
    AppendFormattingElement(token);
  }

  void InsertForeignElement(const HtmlToken& token,
                            const char16_t* namespace_uri) {
    Element* const element = CreateElement(token, namespace_uri);
    // SVG's script element is the parser's, as Blink's SVGScriptElement
    // takes the parser's CreateElementFlags: already started in a fragment,
    // so that it never runs, and where its text starts.
    const bool svg_script =
        std::u16string_view(namespace_uri) == html_names::kSvgNamespace &&
        element->LocalName() == u"script";
    if (svg_script) {
      auto* const script = static_cast<SVGScriptElement*>(element);
      if (scripts_parser_inserted_) {
        script->SetCreatedByParser(*document_);
        if (IsFragment() && fragment_scripts_already_started_) {
          script->SetAlreadyStarted();
        }
      }
      const HtmlTokenizer::ZeroBasedPosition position =
          tokenizer_->TextPosition();
      script->SetStartPosition(position.line, position.column);
    }
    AttachOrFosterParent(element, token.self_closing ? nullptr : &token);
    // A self-closing one acts as its end tag, which processes the script.
    if (svg_script && token.self_closing) {
      ended_script_ = element;
    }
  }

  void InsertHTMLFormElement(const HtmlToken& token) {
    Element* const form = CreateElement(token, html_names::kXhtmlNamespace);
    if (!IsParsingTemplateContents()) {
      form_element_ = form;
    }
    AttachOrFosterParent(form, &token);
  }

  void InsertHTMLHeadElement(const HtmlToken& token) {
    Element* const head = CreateElement(token, html_names::kXhtmlNamespace);
    head_element_ = head;
    Attach(CurrentInsertionLocation(), head);
    Push(head);
  }

  void InsertHTMLBodyElement(const HtmlToken& token) {
    Element* const body = CreateElement(token, html_names::kXhtmlNamespace);
    Attach(CurrentInsertionLocation(), body);
    Push(body);
    // HTMLConstructionSite::InsertHTMLBodyElement().
    document_->WillInsertBody();
  }

  // Blink's InsertHTMLHtmlStartTagBeforeHTML(): the root goes in the
  // document. A sanitizer asks nothing of it as it goes in: it is made in the
  // document itself, as Blink makes it, and the sanitizer's
  // DidParseDocument() acts on it once the parse ends. A document of no
  // window, as parseHTML()'s, has no definition for its is value.
  void InsertHTMLHtmlElement(const HtmlToken& token) {
    HtmlToken html = token;
    html.name = u"html";
    Element* element = nullptr;
    if (sanitizer_) {
      element =
          document_->CreateElement(html_names::kXhtmlNamespace, std::nullopt,
                                   u"html", IsAttributeOf(html));
      for (const HtmlAttribute& attribute : html.attributes) {
        element->SetAttributeWithoutValidation(attribute.name, attribute.value);
      }
      references_->Keep(element);
    } else {
      element = CreateElement(html, html_names::kXhtmlNamespace,
                              /*document_registry=*/true);
    }
    document_->ParserAppendChild(element);
    element->BeginParsingChildren();
    Push(element);
  }

  // Blink's InsertHTMLTemplateElement(). A template with a shadowrootmode,
  // where the parse takes declarative shadow roots, attaches one to the
  // current node: the template stays on the stack of open elements, its
  // children go into the root, and it goes nowhere. One whose root cannot
  // attach goes in as an ordinary template. A template whose for attribute
  // names markers that a patch finds goes nowhere either: its children go
  // where the markers are.
  //
  // With a sanitizer, a template that would attach a root or patch is
  // sanitized first: one that goes, or loses its shadowrootmode or for
  // attribute, does neither. No root attaches to an element whose children
  // the sanitizer puts in its place.
  void InsertHTMLTemplateElement(const HtmlToken& token) {
    Element* const element = CreateElement(token, html_names::kXhtmlNamespace);
    bool may_attach = true;
    bool may_patch = true;
    if (sanitizer_ && (HasDeclarativeShadowRootMode(*element) ||
                       element->FindAttribute(u"for"))) {
      const bool kept = sanitizer_->Sanitize(*element);
      may_attach = kept && element->FindAttribute(u"shadowrootmode");
      may_patch = kept && element->FindAttribute(u"for");
    }
    if (may_attach && CheckSanitizerAction(CurrentNode()) !=
                          SanitizerAction::kReplaceWithChildren) {
      if (ShadowRoot* const shadow_root =
              AttachDeclarativeShadowRoot(*element)) {
        references_->Keep(shadow_root);
        shadow_targets_.emplace(element, shadow_root);
        Push(element, &token);
        return;
      }
    }
    const InsertionLocation location = CurrentInsertionLocation();
    Push(element, &token);
    if (const std::u16string* const target =
            may_patch ? element->FindAttribute(u"for") : nullptr) {
      if (const std::optional<Patch> patch =
              PreparePatch(location.parent.Get(), *target)) {
        patches_.emplace(element, *patch);
        for (Node* const node : {patch->parent.get(), patch->start_marker.get(),
                                 patch->end_marker.get()}) {
          if (node) {
            references_->Keep(node);
          }
        }
        return;
      }
    }
    Attach(location, element);
  }

  // Blink's DeclarativeShadowRootModeFromToken() and the attachment of
  // InsertHTMLTemplateElement(): the shadow root that `template_element`'s
  // shadowrootmode attaches to the current node, with what its other
  // attributes say, or null. A parse that takes none logs Blink's warning.
  ShadowRoot* AttachDeclarativeShadowRoot(Element& template_element) {
    const std::u16string* const mode =
        template_element.FindAttribute(u"shadowrootmode");
    if (!mode) {
      return nullptr;
    }
    if (!include_shadow_roots_) {
      if (Window* const window = OwnerDocumentForCurrentNode().DefaultView()) {
        window->AddConsoleMessage(
            ConsoleLevel::kWarning,
            "Found declarative shadowrootmode attribute on a template, but "
            "declarative Shadow DOM is not being parsed. Use setHTMLUnsafe() "
            "or parseHTMLUnsafe() instead.");
      }
      return nullptr;
    }
    // At the top of a fragment, whose root Blink's stack holds as the
    // fragment itself, there is no host to try.
    if (IsFragment() && &CurrentNode() == root_) {
      return nullptr;
    }
    const auto has = [&template_element](std::u16string_view name) {
      return template_element.FindAttribute(name) != nullptr;
    };
    // Any slot assignment but "manual" is named.
    const std::u16string* const slotting =
        template_element.FindAttribute(u"shadowrootslotassignment");
    const bool manual =
        IsFeatureEnabled(bindings::RuntimeFeature::kShadowRootSlotAssignment) &&
        slotting && base::EqualsCaseInsensitiveASCII(*slotting, u"manual");
    std::optional<std::u16string> reference_target;
    if (IsFeatureEnabled(
            bindings::RuntimeFeature::kShadowRootReferenceTarget)) {
      if (const std::u16string* const target =
              template_element.FindAttribute(u"shadowrootreferencetarget")) {
        reference_target = *target;
      }
    }
    Element& host = CurrentNode();
    if (!host.AttachDeclarativeShadowRoot(
            *mode, has(u"shadowrootdelegatesfocus"),
            manual ? SlotAssignmentMode::kManual : SlotAssignmentMode::kNamed,
            has(u"shadowrootserializable"), has(u"shadowrootclonable"),
            reference_target, has(u"shadowrootcustomelementregistry"))) {
      return nullptr;
    }
    return host.GetShadowRoot();
  }

  // Whether Blink's DeclarativeShadowRootModeFromToken() gives
  // `template_element` a mode, of any value: a shadowrootmode where the parse
  // takes declarative shadow roots.
  bool HasDeclarativeShadowRootMode(const Element& template_element) const {
    return include_shadow_roots_ &&
           template_element.FindAttribute(u"shadowrootmode");
  }

  static bool IsFeatureEnabled(bindings::RuntimeFeature feature) {
    v8::Isolate* const isolate = v8::Isolate::TryGetCurrent();
    const bindings::RuntimeFeatureSet* const features =
        isolate ? bindings::PerIsolateData::FeaturesOf(isolate) : nullptr;
    return features && features->IsEnabled(feature);
  }

  // Blink's Patch::Prepare() for `<template for=marker_name>`, whose children
  // would go in `scope`: the markers named so in the nearest scope that is no
  // template, the document's element for the body. A <?marker name=…> patch
  // goes before the marker; a <?start name=…> one replaces what lies between
  // it and its <?end>, which a page's removal takes out at once, or all that
  // follows it with no end. None for an empty name, which DeclarativeFragment,
  // experimental, would take.
  std::optional<Patch> PreparePatch(Node* scope,
                                    const std::u16string& marker_name) {
    while (IsTemplate(*scope)) {
      if (const auto target =
              shadow_targets_.find(static_cast<Element*>(scope));
          target != shadow_targets_.end()) {
        scope = target->second;
        break;
      }
      const auto it = patches_.find(static_cast<Element*>(scope));
      scope = it != patches_.end()
                  ? it->second.parent.get()
                  : static_cast<HTMLTemplateElement*>(scope)->Content();
    }
    if (marker_name.empty()) {
      return std::nullopt;
    }
    Document& document = scope->GetDocument();
    if (scope == document.Body()) {
      scope = document.DocumentElement();
    }
    for (Node* node = scope->FirstChild(); node;
         node = NextInTree(*node, *scope)) {
      if (node->GetNodeType() != Node::kProcessingInstructionNode) {
        continue;
      }
      auto* const marker = static_cast<ProcessingInstruction*>(node);
      if (marker->GetAttribute(u"name").value_or(u"") != marker_name) {
        continue;
      }
      if (marker->Target() == u"marker") {
        return Patch{marker->ParentNode(), marker, marker};
      }
      if (marker->Target() != u"start") {
        continue;
      }
      Node* const parent = marker->ParentNode();
      Node* end_marker = nullptr;
      std::vector<cppgc::Persistent<Node>> removed;
      int depth = 0;
      for (Node* next = marker->NextSibling(); next;
           next = next->NextSibling()) {
        if (next->GetNodeType() == Node::kProcessingInstructionNode) {
          const std::u16string& target =
              static_cast<ProcessingInstruction*>(next)->Target();
          if (target == u"start") {
            ++depth;
          } else if (target == u"end") {
            if (depth == 0) {
              end_marker = next;
              break;
            }
            --depth;
          }
        }
        removed.emplace_back(next);
      }
      // NodeRemovalScope: the page's removal, which mutation observers hear
      // of, while document.write() throws.
      {
        const ThrowOnDynamicMarkupInsertionCountIncrementer throw_on_write(
            document);
        for (const cppgc::Persistent<Node>& removed_node : removed) {
          bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
          removed_node->Remove(exception_state);
        }
      }
      return Patch{parent, marker, end_marker};
    }
    return std::nullopt;
  }

  // NodeTraversal::Next() within `root`: the node after `node` in tree order.
  static Node* NextInTree(const Node& node, const Node& root) {
    if (Node* const child = node.FirstChild()) {
      return child;
    }
    for (const Node* current = &node; current != &root;
         current = current->ParentNode()) {
      if (Node* const next = current->NextSibling()) {
        return next;
      }
    }
    return nullptr;
  }

  // Blink's FinishParsingChildren() of an element that leaves the stack of
  // open elements, Element's and the element's own, in the order that its
  // override has them: a patching template's patch finishes
  // (Patch::Finalize()), its markers and the template going.
  void FinishParsingChildren(Element& element) {
    if (StyleElement* const style = StyleElement::From(element)) {
      // A style element's processes the style sheet first.
      style->FinishParsingText();
      element.FinishParsingChildren();
    } else {
      element.FinishParsingChildren();
      FinishParsingChildrenOfClass(element);
    }
    shadow_targets_.erase(&element);
    const auto it = patches_.find(&element);
    if (it == patches_.end()) {
      return;
    }
    const Patch patch = it->second;
    patches_.erase(it);
    DetachFromParent(*patch.start_marker);
    if (patch.end_marker && patch.end_marker != patch.start_marker) {
      DetachFromParent(*patch.end_marker);
    }
    DetachFromParent(element);
    // What finishing the parent's children does, which Patch::Finalize()
    // does for the patch's.
    if (patch.parent->IsElementNode()) {
      static_cast<Element*>(patch.parent.get())->DidFinishParsingChildren();
    }
  }

  // The overrides of FinishParsingChildren() that run after Element's.
  static void FinishParsingChildrenOfClass(Element& element) {
    if (element.HasHTMLTagName(u"form")) {
      static_cast<HTMLFormElement&>(element).FinishParsingChildren();
    } else if (element.HasHTMLTagName(u"object")) {
      static_cast<HTMLObjectElement&>(element).FinishParsingChildren();
    } else if (element.HasHTMLTagName(u"option")) {
      static_cast<HTMLOptionElement&>(element).FinishParsingChildren();
    } else if (element.HasHTMLTagName(u"script")) {
      static_cast<HTMLScriptElement&>(element).FinishParsingChildren();
    } else if (IsSvgElementNamed(element, {u"script"})) {
      static_cast<SVGScriptElement&>(element).FinishParsingChildren();
    }
  }

  // Blink's MergeAttributesFromTokenIntoElement(), which sanitizes the
  // element once the attributes are in, and hides a nonce among them.
  void MergeAttributes(Element& element, const HtmlToken& token) {
    if (token.attributes.empty()) {
      return;
    }
    for (const HtmlAttribute& attribute : token.attributes) {
      if (!element.FindAttribute(attribute.name)) {
        element.SetAttributeWithoutValidation(attribute.name, attribute.value);
      }
    }
    if (sanitizer_) {
      sanitizer_->Sanitize(element);
    }
    element.HideNonce();
  }

  // Blink's InsertTextNode(), which adds to the Text node before where the
  // characters go.
  void InsertText(std::u16string_view text) {
    if (text.empty()) {
      return;
    }
    InsertionLocation location = AdjustInsertionLocation(
        ShouldFosterParent() ? FindFosterSite() : CurrentInsertionLocation());
    if (!IsValid(location)) {
      return;
    }
    AdjustForTemplate(location);
    Node* const previous = location.next_child
                               ? location.next_child->PreviousSibling()
                               : location.parent->LastChild();
    if (previous && previous->IsTextNode()) {
      static_cast<Text*>(previous)->ParserAppendData(std::u16string(text));
      return;
    }
    Document& document = location.parent->GetDocument();
    Insert(std::move(location), Text::Create(document, std::u16string(text)));
  }

  void InsertComment(const std::u16string& data) {
    Attach(CurrentInsertionLocation(),
           Comment::Create(OwnerDocumentForCurrentNode(), data));
  }

  // Blink's RemoveChildIfValidForRemoval(): a node that cannot go in
  // `parent`, because it holds `parent`, through a template's contents or a
  // shadow root's host too, as Blink's ContainsIncludingHostElements(), or
  // `parent` is a document that has its element, is taken out and goes
  // nowhere.
  static bool RemoveIfCannotInsert(Node& parent, Node& child) {
    if ((parent.IsDocumentNode() &&
         static_cast<Document&>(parent).DocumentElement()) ||
        child.IsHostIncludingInclusiveAncestorOf(parent)) {
      DetachFromParent(child);
      return true;
    }
    return false;
  }

  // Blink's Reparent(): moves `child` to the end of `new_parent`, if the
  // sanitizer keeps it.
  void Reparent(Element& new_parent, Node& child) {
    if (RemoveIfCannotInsert(new_parent, child)) {
      return;
    }
    const InsertionLocation location =
        AdjustInsertionLocation({&new_parent, nullptr});
    if (!ShouldInsertChild(location, child)) {
      return;
    }
    Insert(location, &child);
  }

  // Blink's InsertAlreadyParsedChild() and FosterParentAlreadyParsedChild().
  void InsertAlreadyParsedChild(Element& new_parent, Node& child) {
    if (IsHTMLElementNamed(new_parent, kFosterParentingNames)) {
      const InsertionLocation site = FindFosterSite();
      if (RemoveIfCannotInsert(*site.parent, child)) {
        return;
      }
      const InsertionLocation location = AdjustInsertionLocation(site);
      if (!ShouldInsertChild(location, child)) {
        return;
      }
      Insert(location, &child);
      return;
    }
    Reparent(new_parent, child);
  }

  // Blink's TakeAllChildren(): to where the sanitizer puts what goes in
  // `new_parent`.
  void TakeAllChildren(Element& new_parent, Element& old_parent) {
    Node& parent = *AdjustInsertionLocation({&new_parent, nullptr}).parent;
    while (Node* const child = old_parent.FirstChild()) {
      old_parent.ParserRemoveChild(*child);
      parent.ParserAppendChild(child, /*from_parser=*/true);
    }
  }

  // Tokens.

  void ProcessTokenInHtmlContent(HtmlToken& token) {
    if (token.type == HtmlToken::Type::kCharacter) {
      ProcessCharacters(token.data);
      return;
    }
    skip_leading_newline_ = false;
    switch (token.type) {
      case HtmlToken::Type::kDoctype:
        ProcessDoctype(token);
        return;
      case HtmlToken::Type::kStartTag:
        ProcessStartTag(token);
        return;
      case HtmlToken::Type::kEndTag:
        ProcessEndTag(token);
        return;
      case HtmlToken::Type::kComment:
        ProcessComment(token);
        return;
      case HtmlToken::Type::kProcessingInstruction:
        ProcessProcessingInstruction(token);
        return;
      case HtmlToken::Type::kEndOfFile:
        ProcessEndOfFile();
        return;
      case HtmlToken::Type::kCharacter:
      case HtmlToken::Type::kUninitialized:
        NOTREACHED();
    }
  }

  // Blink's ProcessProcessingInstruction(), as HTMLProcessingInstruction, on
  // for stable in the Engine Release, has it: in the document's modes before
  // and after its element, on the document, and in "after body" on the html
  // element, as a comment goes.
  void ProcessProcessingInstruction(const HtmlToken& token) {
    switch (mode_) {
      case Mode::kInitial:
      case Mode::kBeforeHtml:
      case Mode::kAfterAfterBody:
      case Mode::kAfterAfterFrameset:
        Attach(
            {document_.get(), nullptr},
            ProcessingInstruction::Create(*document_, token.name, token.data));
        return;
      case Mode::kAfterBody:
        Attach(
            {open_elements_.front().element.get(), nullptr},
            ProcessingInstruction::Create(*document_, token.name, token.data));
        return;
      case Mode::kInTableText:
        DefaultForInTableText();
        ProcessProcessingInstruction(token);
        return;
      default:
        InsertProcessingInstruction(token);
        return;
    }
  }

  void InsertProcessingInstruction(const HtmlToken& token) {
    Attach(CurrentInsertionLocation(),
           ProcessingInstruction::Create(OwnerDocumentForCurrentNode(),
                                         token.name, token.data));
  }

  void ProcessDoctype(const HtmlToken& token) {
    if (mode_ == Mode::kInitial) {
      document_->ParserAppendChild(DocumentType::Create(
          *document_, token.name, token.public_identifier.value_or(u""),
          token.system_identifier.value_or(u"")));
      document_->SetCompatibilityMode(CompatibilityModeFromDoctype(token));
      mode_ = Mode::kBeforeHtml;
      return;
    }
    if (mode_ == Mode::kInTableText) {
      DefaultForInTableText();
      ProcessDoctype(token);
    }
  }

  void ProcessComment(const HtmlToken& token) {
    switch (mode_) {
      case Mode::kInitial:
      case Mode::kBeforeHtml:
      case Mode::kAfterAfterBody:
      case Mode::kAfterAfterFrameset:
        Attach({document_.get(), nullptr},
               Comment::Create(*document_, token.data));
        return;
      case Mode::kAfterBody:
        Attach({open_elements_.front().element.get(), nullptr},
               Comment::Create(*document_, token.data));
        return;
      case Mode::kInTableText:
        DefaultForInTableText();
        ProcessComment(token);
        return;
      default:
        InsertComment(token.data);
        return;
    }
  }

  // "Anything else" in the modes before the body.

  void DefaultForInitial() {
    if (!IsFragment()) {
      document_->SetCompatibilityMode(Document::CompatibilityMode::kQuirks);
    }
    mode_ = Mode::kBeforeHtml;
  }

  void DefaultForBeforeHtml() {
    InsertHTMLHtmlElement(StartTag(u"html"));
    mode_ = Mode::kBeforeHead;
  }

  void DefaultForBeforeHead() {
    HtmlToken head = StartTag(u"head");
    ProcessStartTag(head);
  }

  void DefaultForInHead() { ProcessEndTag(EndTag(u"head")); }

  void DefaultForInHeadNoscript() { ProcessEndTag(EndTag(u"noscript")); }

  void DefaultForAfterHead() {
    HtmlToken body = StartTag(u"body");
    ProcessStartTag(body);
    frameset_ok_ = true;
  }

  void DefaultForInTableText() {
    const std::u16string characters = std::move(pending_table_characters_);
    pending_table_characters_.clear();
    if (!IsAllHtmlSpace(characters)) {
      const base::AutoReset<bool> redirect(&redirect_to_foster_parent_, true);
      ReconstructActiveFormattingElements();
      InsertText(characters);
      frameset_ok_ = false;
      mode_ = original_mode_;
      return;
    }
    InsertText(characters);
    mode_ = original_mode_;
  }

  // Characters.

  // The run of whitespace that `text` starts with, which it removes.
  static std::u16string_view TakeLeadingWhitespace(std::u16string_view& text) {
    size_t length = 0;
    while (length < text.size() && IsHtmlSpace(text[length])) {
      ++length;
    }
    const std::u16string_view whitespace = text.substr(0, length);
    text.remove_prefix(length);
    return whitespace;
  }

  void ProcessCharacters(std::u16string_view text) {
    if (skip_leading_newline_) {
      skip_leading_newline_ = false;
      if (!text.empty() && text[0] == '\n') {
        text.remove_prefix(1);
      }
    }
    while (!text.empty()) {
      switch (mode_) {
        case Mode::kInHeadNoscript:
          InsertText(TakeLeadingWhitespace(text));
          if (text.empty()) {
            return;
          }
          DefaultForInHeadNoscript();
          continue;
        case Mode::kInitial:
          TakeLeadingWhitespace(text);
          if (text.empty()) {
            return;
          }
          DefaultForInitial();
          [[fallthrough]];
        case Mode::kBeforeHtml:
          TakeLeadingWhitespace(text);
          if (text.empty()) {
            return;
          }
          DefaultForBeforeHtml();
          [[fallthrough]];
        case Mode::kBeforeHead:
          TakeLeadingWhitespace(text);
          if (text.empty()) {
            return;
          }
          DefaultForBeforeHead();
          [[fallthrough]];
        case Mode::kInHead:
          InsertText(TakeLeadingWhitespace(text));
          if (text.empty()) {
            return;
          }
          DefaultForInHead();
          [[fallthrough]];
        case Mode::kAfterHead:
          InsertText(TakeLeadingWhitespace(text));
          if (text.empty()) {
            return;
          }
          DefaultForAfterHead();
          [[fallthrough]];
        case Mode::kInBody:
        case Mode::kInCaption:
        case Mode::kInCell:
        case Mode::kTemplateContents:
          ProcessCharactersInBody(text);
          return;
        case Mode::kInTable:
        case Mode::kInTableBody:
        case Mode::kInRow:
          if (IsHTMLElementNamed(CurrentNode(), kFosterParentingNames)) {
            original_mode_ = mode_;
            mode_ = Mode::kInTableText;
            pending_table_characters_ += text;
          } else {
            const base::AutoReset<bool> redirect(&redirect_to_foster_parent_,
                                                 true);
            ProcessCharactersInBody(text);
          }
          return;
        case Mode::kInTableText:
          pending_table_characters_ += text;
          return;
        case Mode::kInColumnGroup:
          InsertText(TakeLeadingWhitespace(text));
          if (text.empty()) {
            return;
          }
          if (!ProcessColgroupEndTagForInColumnGroup()) {
            // The standard drops these characters.
            while (!text.empty() && !IsHtmlSpace(text[0])) {
              text.remove_prefix(1);
            }
          }
          continue;
        case Mode::kAfterBody:
        case Mode::kAfterAfterBody:
          // Blink inserts the whitespace in the current node without
          // reconstructing the active formatting elements, where the standard
          // takes it by the "in body" rules, which would.
          InsertText(TakeLeadingWhitespace(text));
          if (text.empty()) {
            return;
          }
          mode_ = Mode::kInBody;
          continue;
        case Mode::kText:
          InsertText(text);
          return;
        case Mode::kInFrameset:
        case Mode::kAfterFrameset:
        case Mode::kAfterAfterFrameset: {
          // Blink keeps the whitespace and drops the rest.
          std::u16string whitespace;
          for (const char16_t c : text) {
            if (IsHtmlSpace(c)) {
              whitespace += c;
            }
          }
          if (!whitespace.empty() && mode_ == Mode::kAfterAfterFrameset) {
            ReconstructActiveFormattingElements();
          }
          InsertText(whitespace);
          return;
        }
      }
    }
  }

  void ProcessCharactersInBody(std::u16string_view text) {
    ReconstructActiveFormattingElements();
    InsertText(text);
    if (frameset_ok_ && !IsAllHtmlSpaceOrReplacement(text)) {
      frameset_ok_ = false;
    }
  }

  // Start tags.

  void ProcessStartTag(HtmlToken& token) {
    const std::u16string& name = token.name;
    switch (mode_) {
      case Mode::kInHeadNoscript:
        if (name == u"html") {
          ProcessHtmlStartTagInBody(token);
          return;
        }
        if (IsOneOf(name, {u"basefont", u"bgsound", u"link", u"meta",
                           u"noframes", u"style"})) {
          ProcessStartTagForInHead(token);
          return;
        }
        // Blink's HTMLParserIgnoreHeadInNoscript, on for stable in the Engine
        // Release, ignores head here, as the standard ignores noscript.
        if (name == u"head" || name == u"noscript") {
          return;
        }
        DefaultForInHeadNoscript();
        ProcessStartTag(token);
        return;
      case Mode::kInitial:
        DefaultForInitial();
        [[fallthrough]];
      case Mode::kBeforeHtml:
        if (name == u"html") {
          InsertHTMLHtmlElement(token);
          mode_ = Mode::kBeforeHead;
          return;
        }
        DefaultForBeforeHtml();
        [[fallthrough]];
      case Mode::kBeforeHead:
        if (name == u"html") {
          ProcessHtmlStartTagInBody(token);
          return;
        }
        if (name == u"head") {
          InsertHTMLHeadElement(token);
          mode_ = Mode::kInHead;
          return;
        }
        DefaultForBeforeHead();
        [[fallthrough]];
      case Mode::kInHead:
        if (ProcessStartTagForInHead(token)) {
          return;
        }
        DefaultForInHead();
        [[fallthrough]];
      case Mode::kAfterHead:
        if (name == u"html") {
          ProcessHtmlStartTagInBody(token);
          return;
        }
        if (name == u"body") {
          frameset_ok_ = false;
          InsertHTMLBodyElement(token);
          mode_ = Mode::kInBody;
          return;
        }
        if (name == u"frameset") {
          InsertHTMLElement(token);
          mode_ = Mode::kInFrameset;
          return;
        }
        if (IsOneOf(name, {u"base", u"basefont", u"bgsound", u"link", u"meta",
                           u"noframes", u"script", u"style", u"template",
                           u"title"})) {
          // A parse error: the element goes in the head all the same.
          CHECK(head_element_);
          const cppgc::Persistent<Element> head = head_element_.get();
          Push(head.Get());
          ProcessStartTagForInHead(token);
          RemoveFromStack(head.Get());
          return;
        }
        if (name == u"head") {
          return;
        }
        DefaultForAfterHead();
        [[fallthrough]];
      case Mode::kInBody:
        ProcessStartTagForInBody(token);
        return;
      case Mode::kInTable:
        ProcessStartTagForInTable(token);
        return;
      case Mode::kInCaption:
        if (IsOneOf(name, {u"caption", u"col", u"colgroup", u"tbody", u"tfoot",
                           u"thead", u"td", u"th", u"tr"})) {
          if (!ProcessCaptionEndTagForInCaption()) {
            return;
          }
          ProcessStartTag(token);
          return;
        }
        ProcessStartTagForInBody(token);
        return;
      case Mode::kInColumnGroup:
        if (name == u"html") {
          ProcessHtmlStartTagInBody(token);
          return;
        }
        if (name == u"col") {
          InsertSelfClosingHTMLElement(token);
          return;
        }
        if (name == u"template") {
          ProcessTemplateStartTag(token);
          return;
        }
        if (!ProcessColgroupEndTagForInColumnGroup()) {
          return;
        }
        ProcessStartTag(token);
        return;
      case Mode::kInTableBody:
        if (name == u"tr") {
          PopUntilTableBodyScopeMarker();
          InsertHTMLElement(token);
          mode_ = Mode::kInRow;
          return;
        }
        if (name == u"td" || name == u"th") {
          HtmlToken tr = StartTag(u"tr");
          ProcessStartTag(tr);
          ProcessStartTag(token);
          return;
        }
        if (IsOneOf(name, {u"caption", u"col", u"colgroup", u"tbody", u"tfoot",
                           u"thead"})) {
          if (!InTableScope(kTableBodyNames)) {
            return;
          }
          PopUntilTableBodyScopeMarker();
          ProcessEndTag(EndTag(CurrentNode().LocalName()));
          ProcessStartTag(token);
          return;
        }
        ProcessStartTagForInTable(token);
        return;
      case Mode::kInRow:
        if (name == u"td" || name == u"th") {
          PopUntilTableRowScopeMarker();
          InsertHTMLElement(token);
          mode_ = Mode::kInCell;
          AppendMarker();
          return;
        }
        if (IsOneOf(name, {u"tr", u"caption", u"col", u"colgroup", u"tbody",
                           u"tfoot", u"thead"})) {
          if (!ProcessTrEndTagForInRow()) {
            return;
          }
          ProcessStartTag(token);
          return;
        }
        ProcessStartTagForInTable(token);
        return;
      case Mode::kInCell:
        if (IsOneOf(name, {u"caption", u"col", u"colgroup", u"td", u"th", u"tr",
                           u"tbody", u"tfoot", u"thead"})) {
          if (!InTableScope({u"td"}) && !InTableScope({u"th"})) {
            return;
          }
          CloseTheCell();
          ProcessStartTag(token);
          return;
        }
        ProcessStartTagForInBody(token);
        return;
      case Mode::kAfterBody:
      case Mode::kAfterAfterBody:
        if (name == u"html") {
          ProcessHtmlStartTagInBody(token);
          return;
        }
        mode_ = Mode::kInBody;
        ProcessStartTag(token);
        return;
      case Mode::kInFrameset:
        if (name == u"html") {
          ProcessHtmlStartTagInBody(token);
        } else if (name == u"frameset") {
          InsertHTMLElement(token);
        } else if (name == u"frame") {
          InsertSelfClosingHTMLElement(token);
        } else if (name == u"noframes") {
          ProcessStartTagForInHead(token);
        }
        return;
      case Mode::kAfterFrameset:
      case Mode::kAfterAfterFrameset:
        if (name == u"html") {
          ProcessHtmlStartTagInBody(token);
        } else if (name == u"noframes") {
          ProcessStartTagForInHead(token);
        }
        return;
      case Mode::kInTableText:
        DefaultForInTableText();
        ProcessStartTag(token);
        return;
      case Mode::kText:
        NOTREACHED();
      case Mode::kTemplateContents: {
        if (name == u"template") {
          ProcessTemplateStartTag(token);
          return;
        }
        if (IsOneOf(name, {u"link", u"script", u"style", u"meta"})) {
          ProcessStartTagForInHead(token);
          return;
        }
        Mode mode = Mode::kInBody;
        if (name == u"col") {
          mode = Mode::kInColumnGroup;
        } else if (IsOneOf(name, {u"caption", u"colgroup", u"tbody", u"tfoot",
                                  u"thead"})) {
          mode = Mode::kInTable;
        } else if (name == u"tr") {
          mode = Mode::kInTableBody;
        } else if (name == u"td" || name == u"th") {
          mode = Mode::kInRow;
        }
        CHECK(!template_modes_.empty());
        template_modes_.back() = mode;
        mode_ = mode;
        ProcessStartTag(token);
        return;
      }
    }
  }

  void ProcessHtmlStartTagInBody(const HtmlToken& token) {
    if (IsParsingTemplateContents() || IsFragment()) {
      return;
    }
    MergeAttributes(*open_elements_.front().element, token);
  }

  // The "in head" insertion mode's start tags. Returns false for "anything
  // else".
  bool ProcessStartTagForInHead(HtmlToken& token) {
    const std::u16string& name = token.name;
    if (name == u"html") {
      ProcessHtmlStartTagInBody(token);
      return true;
    }
    if (IsOneOf(name, {u"base", u"basefont", u"bgsound", u"link", u"meta"})) {
      InsertSelfClosingHTMLElement(token);
      return true;
    }
    if (name == u"title") {
      ProcessGenericTextStartTag(token, HtmlTokenizer::State::kRcdata);
      return true;
    }
    if (name == u"noscript" && !scripting_flag_) {
      InsertHTMLElement(token);
      mode_ = Mode::kInHeadNoscript;
      return true;
    }
    if (IsOneOf(name, {u"noscript", u"noframes", u"style"})) {
      ProcessGenericTextStartTag(token, HtmlTokenizer::State::kRawtext);
      return true;
    }
    if (name == u"script") {
      ProcessScriptStartTag(token);
      return true;
    }
    if (name == u"template") {
      ProcessTemplateStartTag(token);
      return true;
    }
    return name == u"head";
  }

  // The standard's generic raw text and RCDATA element parsing algorithms.
  void ProcessGenericTextStartTag(const HtmlToken& token,
                                  HtmlTokenizer::State state) {
    tokenizer_->SetState(state);
    original_mode_ = mode_;
    mode_ = Mode::kText;
    InsertHTMLElement(token);
  }

  // Blink's ProcessScriptStartTag() and InsertScriptElement(): the parser
  // marks the script it makes as its own, already started in a fragment, so
  // that it never runs, and gives it where its text starts.
  void ProcessScriptStartTag(const HtmlToken& token) {
    tokenizer_->SetState(HtmlTokenizer::State::kScriptData);
    original_mode_ = mode_;
    const HtmlTokenizer::ZeroBasedPosition position =
        tokenizer_->TextPosition();
    mode_ = Mode::kText;
    auto* const script = static_cast<HTMLScriptElement*>(CreateElement(
        token, html_names::kXhtmlNamespace, /*document_registry=*/true));
    if (scripts_parser_inserted_) {
      script->SetCreatedByParser(*document_);
      if (IsFragment() && fragment_scripts_already_started_) {
        script->SetAlreadyStarted();
      }
    }
    script->SetStartPosition(position.line, position.column);
    AttachOrFosterParent(script, &token);
  }

  void ProcessTemplateStartTag(const HtmlToken& token) {
    AppendMarker();
    InsertHTMLTemplateElement(token);
    frameset_ok_ = false;
    template_modes_.push_back(Mode::kTemplateContents);
    mode_ = Mode::kTemplateContents;
  }

  void ProcessFakePEndTagIfPInButtonScope() {
    if (InScope({u"p"}, Scope::kButton)) {
      ProcessEndTag(EndTag(u"p"));
    }
  }

  // Blink's ProcessCloseWhenNestedTag(), for li, dd and dt.
  void ProcessCloseWhenNestedTag(const HtmlToken& token, Names closes) {
    frameset_ok_ = false;
    for (size_t i = open_elements_.size(); i > 0; --i) {
      const Element& node = *open_elements_[i - 1].element;
      if (IsHTMLElementNamed(node, closes)) {
        ProcessEndTag(EndTag(node.LocalName()));
        break;
      }
      if (IsSpecial(node) &&
          !IsHTMLElementNamed(node, {u"address", u"div", u"p"})) {
        break;
      }
    }
    ProcessFakePEndTagIfPInButtonScope();
    InsertHTMLElement(token);
  }

  bool SecondElementIsBody() const {
    return open_elements_.size() >= 2 &&
           open_elements_[1].element->HasHTMLTagName(u"body");
  }

  void ProcessStartTagForInBody(HtmlToken& token) {
    const std::u16string& name = token.name;
    if (name == u"html") {
      ProcessHtmlStartTagInBody(token);
      return;
    }
    if (IsOneOf(name,
                {u"base", u"basefont", u"bgsound", u"link", u"meta",
                 u"noframes", u"script", u"style", u"title", u"template"})) {
      ProcessStartTagForInHead(token);
      return;
    }
    if (name == u"body") {
      if (!SecondElementIsBody() || IsParsingTemplateContents()) {
        return;
      }
      frameset_ok_ = false;
      Element& body = *open_elements_[1].element;
      MergeAttributes(body, token);
      // InsertHTMLBodyStartTagInBody(): a customelementregistry attribute
      // leaves the body waiting for a scoped registry, as it would one that
      // the token made.
      if (HasCustomElementRegistryAttribute(token)) {
        body.SetCustomElementRegistry(RegistryAssignment::kWait, nullptr);
        document_->SetScopedCustomElementRegistryUsed();
      }
      return;
    }
    if (name == u"frameset") {
      if (!SecondElementIsBody() || !frameset_ok_) {
        return;
      }
      const cppgc::Persistent<Element> body = open_elements_[1].element.get();
      DetachFromParent(*body);
      PopUntilPopped(*body);
      InsertHTMLElement(token);
      mode_ = Mode::kInFrameset;
      return;
    }
    if (IsOneOf(
            name,
            {u"address",  u"article",    u"aside",   u"blockquote", u"center",
             u"details",  u"dialog",     u"dir",     u"div",        u"dl",
             u"fieldset", u"figcaption", u"figure",  u"footer",     u"header",
             u"hgroup",   u"main",       u"menu",    u"nav",        u"ol",
             u"p",        u"search",     u"section", u"summary",    u"ul"})) {
      ProcessFakePEndTagIfPInButtonScope();
      InsertHTMLElement(token);
      return;
    }
    if (name == u"li") {
      ProcessCloseWhenNestedTag(token, {u"li"});
      return;
    }
    if (name == u"dd" || name == u"dt") {
      ProcessCloseWhenNestedTag(token, {u"dd", u"dt"});
      return;
    }
    if (name == u"input") {
      // Blink closes an open select, as its feature InputInSelect, which
      // would keep it open before the first option, is not on for stable.
      if (InScope({u"select"})) {
        ProcessEndTag(EndTag(u"select"));
      }
      const std::u16string* type = FindTokenAttribute(token, u"type");
      const bool disable_frameset =
          !type || !base::EqualsCaseInsensitiveASCII(*type, u"hidden");
      ReconstructActiveFormattingElements();
      InsertSelfClosingHTMLElement(token);
      if (disable_frameset) {
        frameset_ok_ = false;
      }
      return;
    }
    if (name == u"button") {
      if (InScope({u"button"})) {
        ProcessEndTag(EndTag(u"button"));
        ProcessStartTag(token);
        return;
      }
      ReconstructActiveFormattingElements();
      InsertHTMLElement(token);
      frameset_ok_ = false;
      return;
    }
    if (IsOneOf(name, kHeadingNames)) {
      ProcessFakePEndTagIfPInButtonScope();
      if (IsHTMLElementNamed(CurrentNode(), kHeadingNames)) {
        Pop();
      }
      InsertHTMLElement(token);
      return;
    }
    if (name == u"pre" || name == u"listing") {
      ProcessFakePEndTagIfPInButtonScope();
      InsertHTMLElement(token);
      skip_leading_newline_ = true;
      frameset_ok_ = false;
      return;
    }
    if (name == u"form") {
      if (form_element_ && !IsParsingTemplateContents()) {
        return;
      }
      ProcessFakePEndTagIfPInButtonScope();
      InsertHTMLFormElement(token);
      return;
    }
    if (name == u"plaintext") {
      ProcessFakePEndTagIfPInButtonScope();
      InsertHTMLElement(token);
      tokenizer_->SetState(HtmlTokenizer::State::kPlaintext);
      return;
    }
    if (name == u"a") {
      if (Element* const active_a = FormattingElementAfterLastMarker(u"a")) {
        const cppgc::Persistent<Element> a = active_a;
        ProcessEndTag(EndTag(u"a"));
        RemoveFromFormatting(a.Get());
        RemoveFromStack(a.Get());
      }
      ReconstructActiveFormattingElements();
      InsertFormattingElement(token);
      return;
    }
    if (name == u"nobr") {
      ReconstructActiveFormattingElements();
      if (InScope({u"nobr"})) {
        ProcessEndTag(EndTag(u"nobr"));
        ReconstructActiveFormattingElements();
      }
      InsertFormattingElement(token);
      return;
    }
    if (IsOneOf(name, kFormattingNames)) {
      ReconstructActiveFormattingElements();
      InsertFormattingElement(token);
      return;
    }
    if (IsOneOf(name, {u"applet", u"marquee", u"object"})) {
      ReconstructActiveFormattingElements();
      InsertHTMLElement(token);
      AppendMarker();
      frameset_ok_ = false;
      return;
    }
    if (name == u"table") {
      if (!document_->InQuirksMode() && InScope({u"p"}, Scope::kButton)) {
        ProcessEndTag(EndTag(u"p"));
      }
      InsertHTMLElement(token);
      frameset_ok_ = false;
      mode_ = Mode::kInTable;
      return;
    }
    if (IsOneOf(name, {u"area", u"br", u"embed", u"img", u"keygen", u"wbr",
                       u"image"})) {
      if (name == u"image") {
        token.name = u"img";
      }
      ReconstructActiveFormattingElements();
      InsertSelfClosingHTMLElement(token);
      frameset_ok_ = false;
      return;
    }
    if (IsOneOf(name, {u"param", u"source", u"track"})) {
      InsertSelfClosingHTMLElement(token);
      return;
    }
    if (name == u"hr") {
      ProcessFakePEndTagIfPInButtonScope();
      if (InScope({u"select"})) {
        GenerateImpliedEndTags();
      }
      InsertSelfClosingHTMLElement(token);
      frameset_ok_ = false;
      return;
    }
    if (name == u"textarea") {
      skip_leading_newline_ = true;
      tokenizer_->SetState(HtmlTokenizer::State::kRcdata);
      original_mode_ = mode_;
      frameset_ok_ = false;
      mode_ = Mode::kText;
      InsertHTMLElement(token);
      return;
    }
    if (name == u"xmp") {
      ProcessFakePEndTagIfPInButtonScope();
      ReconstructActiveFormattingElements();
      frameset_ok_ = false;
      ProcessGenericTextStartTag(token, HtmlTokenizer::State::kRawtext);
      return;
    }
    if (name == u"iframe") {
      frameset_ok_ = false;
      ProcessGenericTextStartTag(token, HtmlTokenizer::State::kRawtext);
      return;
    }
    if (name == u"noscript" && !scripting_flag_) {
      ReconstructActiveFormattingElements();
      InsertHTMLElement(token);
      return;
    }
    if (name == u"noembed" || name == u"noscript") {
      ProcessGenericTextStartTag(token, HtmlTokenizer::State::kRawtext);
      return;
    }
    // select, option and optgroup as the Engine Release parses them, with no
    // insertion mode of their own: a select inside another closes it.
    if (name == u"select") {
      if (IsFragment() && fragment_context_->HasHTMLTagName(u"select")) {
        return;
      }
      if (InScope({u"select"})) {
        ProcessEndTag(EndTag(u"select"));
        return;
      }
      ReconstructActiveFormattingElements();
      InsertHTMLElement(token);
      frameset_ok_ = false;
      return;
    }
    if (name == u"optgroup" || name == u"option") {
      if (InScope({u"select"})) {
        GenerateImpliedEndTags(name == u"option" ? u"optgroup" : u"");
      } else if (CurrentNodeIs(u"option")) {
        ProcessEndTag(EndTag(u"option"));
      }
      ReconstructActiveFormattingElements();
      InsertHTMLElement(token);
      return;
    }
    if (name == u"rb" || name == u"rtc") {
      if (InScope({u"ruby"})) {
        GenerateImpliedEndTags();
      }
      InsertHTMLElement(token);
      return;
    }
    if (name == u"rp" || name == u"rt") {
      if (InScope({u"ruby"})) {
        GenerateImpliedEndTags(u"rtc");
      }
      InsertHTMLElement(token);
      return;
    }
    if (IsOneOf(name, {u"caption", u"col", u"colgroup", u"frame", u"head",
                       u"tbody", u"tfoot", u"thead", u"th", u"td", u"tr"})) {
      return;  // A parse error, which the standard ignores.
    }
    if (name == u"math") {
      ReconstructActiveFormattingElements();
      AdjustMathMlAttributes(token);
      InsertForeignElement(token, html_names::kMathMlNamespace);
      return;
    }
    if (name == u"svg") {
      ReconstructActiveFormattingElements();
      AdjustSvgAttributes(token);
      InsertForeignElement(token, html_names::kSvgNamespace);
      return;
    }
    ReconstructActiveFormattingElements();
    InsertHTMLElement(token);
  }

  void ProcessStartTagForInTable(HtmlToken& token) {
    const std::u16string& name = token.name;
    if (name == u"caption") {
      PopUntilTableScopeMarker();
      AppendMarker();
      InsertHTMLElement(token);
      mode_ = Mode::kInCaption;
      return;
    }
    if (name == u"colgroup") {
      PopUntilTableScopeMarker();
      InsertHTMLElement(token);
      mode_ = Mode::kInColumnGroup;
      return;
    }
    if (name == u"col") {
      HtmlToken colgroup = StartTag(u"colgroup");
      ProcessStartTag(colgroup);
      ProcessStartTag(token);
      return;
    }
    if (IsOneOf(name, kTableBodyNames)) {
      PopUntilTableScopeMarker();
      InsertHTMLElement(token);
      mode_ = Mode::kInTableBody;
      return;
    }
    if (IsOneOf(name, {u"td", u"th", u"tr"})) {
      HtmlToken tbody = StartTag(u"tbody");
      ProcessStartTag(tbody);
      ProcessStartTag(token);
      return;
    }
    if (name == u"table") {
      if (!ProcessTableEndTagForInTable()) {
        return;
      }
      ProcessStartTag(token);
      return;
    }
    if (name == u"style" || name == u"script") {
      ProcessStartTagForInHead(token);
      return;
    }
    if (name == u"input") {
      const std::u16string* type = FindTokenAttribute(token, u"type");
      if (type && base::EqualsCaseInsensitiveASCII(*type, u"hidden")) {
        InsertSelfClosingHTMLElement(token);
        return;
      }
    } else if (name == u"form") {
      if (form_element_ && !IsParsingTemplateContents()) {
        return;
      }
      InsertHTMLFormElement(token);
      Pop();
      return;
    } else if (name == u"template") {
      ProcessTemplateStartTag(token);
      return;
    }
    const base::AutoReset<bool> redirect(&redirect_to_foster_parent_, true);
    ProcessStartTagForInBody(token);
  }

  // End tags.

  void ProcessEndTag(const HtmlToken& token) {
    const std::u16string& name = token.name;
    switch (mode_) {
      case Mode::kInHeadNoscript:
        if (name == u"noscript") {
          Pop();
          mode_ = Mode::kInHead;
          return;
        }
        if (name != u"br") {
          return;
        }
        DefaultForInHeadNoscript();
        ProcessEndTag(token);
        return;
      case Mode::kInitial:
        DefaultForInitial();
        [[fallthrough]];
      case Mode::kBeforeHtml:
        if (!IsOneOf(name, {u"head", u"body", u"html", u"br"})) {
          return;
        }
        DefaultForBeforeHtml();
        [[fallthrough]];
      case Mode::kBeforeHead:
        if (!IsOneOf(name, {u"head", u"body", u"html", u"br"})) {
          return;
        }
        DefaultForBeforeHead();
        [[fallthrough]];
      case Mode::kInHead:
        if (name == u"template") {
          ProcessTemplateEndTag();
          return;
        }
        if (name == u"head") {
          Pop();
          mode_ = Mode::kAfterHead;
          return;
        }
        if (!IsOneOf(name, {u"body", u"html", u"br"})) {
          return;
        }
        DefaultForInHead();
        [[fallthrough]];
      case Mode::kAfterHead:
        if (!IsOneOf(name, {u"body", u"html", u"br"})) {
          return;
        }
        DefaultForAfterHead();
        [[fallthrough]];
      case Mode::kInBody:
        ProcessEndTagForInBody(token);
        return;
      case Mode::kInTable:
        ProcessEndTagForInTable(token);
        return;
      case Mode::kInCaption:
        if (name == u"caption") {
          ProcessCaptionEndTagForInCaption();
          return;
        }
        if (name == u"table") {
          if (!ProcessCaptionEndTagForInCaption()) {
            return;
          }
          ProcessEndTag(token);
          return;
        }
        if (IsOneOf(name, {u"body", u"col", u"colgroup", u"html", u"tbody",
                           u"tfoot", u"thead", u"td", u"th", u"tr"})) {
          return;
        }
        ProcessEndTagForInBody(token);
        return;
      case Mode::kInColumnGroup:
        if (name == u"colgroup") {
          ProcessColgroupEndTagForInColumnGroup();
          return;
        }
        if (name == u"col") {
          return;
        }
        if (name == u"template") {
          ProcessTemplateEndTag();
          return;
        }
        if (!ProcessColgroupEndTagForInColumnGroup()) {
          return;
        }
        ProcessEndTag(token);
        return;
      case Mode::kInRow:
        ProcessEndTagForInRow(token);
        return;
      case Mode::kInCell:
        ProcessEndTagForInCell(token);
        return;
      case Mode::kInTableBody:
        ProcessEndTagForInTableBody(token);
        return;
      case Mode::kAfterBody:
        if (name == u"html") {
          if (!IsFragment()) {
            mode_ = Mode::kAfterAfterBody;
          }
          return;
        }
        [[fallthrough]];
      case Mode::kAfterAfterBody:
        mode_ = Mode::kInBody;
        ProcessEndTag(token);
        return;
      case Mode::kText:
        if (name == u"script" && CurrentNodeIs(u"script")) {
          ended_script_ = &CurrentNode();
          Pop();
          mode_ = original_mode_;
          tokenizer_->SetState(HtmlTokenizer::State::kData);
          return;
        }
        Pop();
        mode_ = original_mode_;
        return;
      case Mode::kInFrameset:
        if (name == u"frameset") {
          if (CurrentIsRootNode() || IsParsingTemplateContents()) {
            return;
          }
          Pop();
          if (!IsFragment() && !CurrentNodeIs(u"frameset")) {
            mode_ = Mode::kAfterFrameset;
          }
        }
        return;
      case Mode::kAfterFrameset:
        if (name == u"html") {
          mode_ = Mode::kAfterAfterFrameset;
        }
        return;
      case Mode::kAfterAfterFrameset:
        return;
      case Mode::kInTableText:
        DefaultForInTableText();
        ProcessEndTag(token);
        return;
      case Mode::kTemplateContents:
        if (name == u"template") {
          ProcessTemplateEndTag();
        }
        return;
    }
  }

  // Returns false where the standard ignores the end tag.
  bool ProcessTemplateEndTag() {
    if (!IsParsingTemplateContents()) {
      return false;
    }
    GenerateImpliedEndTags();
    PopUntilPopped(u"template");
    ClearFormattingToLastMarker();
    template_modes_.pop_back();
    ResetInsertionModeAppropriately();
    return true;
  }

  bool ProcessBodyEndTagForInBody() {
    if (!InScope({u"body"})) {
      return false;
    }
    mode_ = Mode::kAfterBody;
    return true;
  }

  void ProcessAnyOtherEndTagForInBody(const HtmlToken& token) {
    for (size_t i = open_elements_.size(); i > 0; --i) {
      Element& node = *open_elements_[i - 1].element;
      if (node.HasHTMLTagName(token.name)) {
        const cppgc::Persistent<Element> found = &node;
        GenerateImpliedEndTags(token.name);
        PopUntilPopped(*found);
        return;
      }
      if (IsSpecial(node)) {
        return;
      }
    }
  }

  void ProcessEndTagForInBody(const HtmlToken& token) {
    const std::u16string& name = token.name;
    if (name == u"body") {
      ProcessBodyEndTagForInBody();
      return;
    }
    if (name == u"html") {
      if (ProcessBodyEndTagForInBody()) {
        ProcessEndTag(token);
      }
      return;
    }
    if (IsOneOf(name, {u"address",    u"article", u"aside",   u"blockquote",
                       u"button",     u"center",  u"details", u"dialog",
                       u"dir",        u"div",     u"dl",      u"fieldset",
                       u"figcaption", u"figure",  u"footer",  u"header",
                       u"hgroup",     u"listing", u"main",    u"menu",
                       u"nav",        u"ol",      u"pre",     u"search",
                       u"section",    u"summary", u"select",  u"ul"})) {
      if (!InScope({name})) {
        return;
      }
      GenerateImpliedEndTags();
      PopUntilPopped(name);
      return;
    }
    if (name == u"form") {
      // Blink's feature CorrectTemplateFormParsing is not on for stable: so
      // "any other end tag" follows, inside a template's contents and out.
      if (!IsParsingTemplateContents()) {
        const cppgc::Persistent<Element> form = form_element_.get();
        form_element_ = nullptr;
        if (!form || !InScope(*form)) {
          return;
        }
        GenerateImpliedEndTags();
        RemoveFromStack(form.Get());
      }
      ProcessAnyOtherEndTagForInBody(token);
      return;
    }
    if (name == u"p") {
      if (!InScope({u"p"}, Scope::kButton)) {
        HtmlToken p = StartTag(u"p");
        ProcessStartTag(p);
        ProcessEndTag(token);
        return;
      }
      GenerateImpliedEndTags(u"p");
      PopUntilPopped(u"p");
      return;
    }
    if (name == u"li") {
      if (!InScope({u"li"}, Scope::kListItem)) {
        return;
      }
      GenerateImpliedEndTags(u"li");
      PopUntilPopped(u"li");
      return;
    }
    if (name == u"dd" || name == u"dt") {
      if (!InScope({name})) {
        return;
      }
      GenerateImpliedEndTags(name);
      PopUntilPopped(name);
      return;
    }
    if (IsOneOf(name, kHeadingNames)) {
      if (!InScope(kHeadingNames)) {
        return;
      }
      GenerateImpliedEndTags();
      PopUntilNumberedHeaderPopped();
      return;
    }
    if (IsOneOf(name, kFormattingNames)) {
      CallTheAdoptionAgency(token);
      return;
    }
    if (IsOneOf(name, {u"applet", u"marquee", u"object"})) {
      if (!InScope({name})) {
        return;
      }
      GenerateImpliedEndTags();
      PopUntilPopped(name);
      ClearFormattingToLastMarker();
      return;
    }
    if (name == u"br") {
      HtmlToken br = StartTag(u"br");
      ProcessStartTag(br);
      return;
    }
    if (name == u"template") {
      ProcessTemplateEndTag();
      return;
    }
    ProcessAnyOtherEndTagForInBody(token);
  }

  // The adoption agency algorithm, with the steps that Blink's feature
  // HTMLAdoptionAlgorithmNewSteps, on for stable, takes.
  void CallTheAdoptionAgency(const HtmlToken& token) {
    constexpr int kOuterIterationLimit = 8;
    constexpr int kInnerIterationLimit = 3;

    // Blink matches the current node's local name in any namespace.
    if (CurrentNode().LocalName() == token.name &&
        !FormattingContains(&CurrentNode())) {
      Pop();
      return;
    }

    for (int i = 0; i < kOuterIterationLimit; ++i) {
      const cppgc::Persistent<Element> formatting_element =
          FormattingElementAfterLastMarker(token.name);
      if (!formatting_element) {
        ProcessAnyOtherEndTagForInBody(token);
        return;
      }
      const std::optional<size_t> formatting_index =
          StackIndexOf(formatting_element.Get());
      if (!formatting_index) {
        RemoveFromFormatting(formatting_element.Get());
        return;
      }
      if (!InScope(*formatting_element)) {
        return;
      }
      // The furthest block: the lowest special element above the formatting
      // element.
      cppgc::Persistent<Element> furthest_block;
      for (size_t index = open_elements_.size() - 1; index > *formatting_index;
           --index) {
        if (IsSpecial(*open_elements_[index].element)) {
          furthest_block = open_elements_[index].element.get();
        }
      }
      if (!furthest_block) {
        PopUntilPopped(*formatting_element);
        RemoveFromFormatting(formatting_element.Get());
        return;
      }
      const cppgc::Persistent<Element> common_ancestor =
          open_elements_[*formatting_index - 1].element.get();
      // The bookmark: the element after which the new formatting element goes
      // in the list, or the formatting element itself while it has not moved.
      cppgc::Persistent<Element> bookmark = formatting_element;
      bool bookmark_moved = false;

      cppgc::Persistent<Element> node = furthest_block;
      cppgc::Persistent<Element> next_node =
          open_elements_[*StackIndexOf(node.Get()) - 1].element.get();
      // The sanitizer's actions, as Blink's: what it does not keep as it is
      // moves nowhere.
      cppgc::Persistent<Element> last_node = furthest_block;
      if (SanitizeAndReturnAction(*last_node) != SanitizerAction::kKeep) {
        last_node = nullptr;
      }
      int inner_loop_counter = 0;
      while (true) {
        ++inner_loop_counter;
        node = next_node;
        next_node = open_elements_[*StackIndexOf(node.Get()) - 1].element.get();
        if (node == formatting_element) {
          break;
        }
        bool in_formatting_list = FormattingContains(node.Get());
        if (inner_loop_counter > kInnerIterationLimit && in_formatting_list) {
          RemoveFromFormatting(node.Get());
          in_formatting_list = false;
        }
        if (!in_formatting_list) {
          RemoveFromStack(node.Get());
          continue;
        }
        const size_t entry_index = *FormattingIndexOf(node.Get());
        Element* const new_element =
            CreateElement(formatting_elements_[entry_index].token,
                          html_names::kXhtmlNamespace);
        formatting_elements_[entry_index].element = new_element;
        open_elements_[*StackIndexOf(node.Get())] = {new_element};
        node = new_element;
        if (last_node == furthest_block) {
          bookmark = node;
          bookmark_moved = true;
        }
        switch (SanitizeAndReturnAction(*node)) {
          case SanitizerAction::kKeep:
          case SanitizerAction::kKeepElement:
            if (last_node) {
              Reparent(*node, *last_node);
            }
            last_node = node;
            break;
          case SanitizerAction::kDrop:
            if (last_node) {
              DetachFromParent(*last_node);
            }
            last_node = nullptr;
            break;
          case SanitizerAction::kReplaceWithChildren:
            break;
        }
      }
      if (last_node) {
        InsertAlreadyParsedChild(*common_ancestor, *last_node);
      }
      if (!StackContains(formatting_element.Get()) ||
          !StackContains(furthest_block.Get())) {
        return;
      }
      const std::optional<size_t> entry_index =
          FormattingIndexOf(formatting_element.Get());
      CHECK(entry_index);
      const HtmlToken formatting_token =
          formatting_elements_[*entry_index].token;
      Element* const new_element =
          CreateElement(formatting_token, html_names::kXhtmlNamespace);
      const SanitizerAction action = SanitizeAndReturnAction(*new_element);
      // Blink's SwapTo().
      if (!bookmark_moved) {
        formatting_elements_[*entry_index].element = new_element;
      } else {
        if (const std::optional<size_t> mark =
                FormattingIndexOf(bookmark.Get())) {
          formatting_elements_.insert(
              formatting_elements_.begin() + static_cast<ptrdiff_t>(*mark) + 1,
              {new_element, formatting_token});
        }
        RemoveFromFormatting(formatting_element.Get());
      }
      RemoveFromStack(formatting_element.Get());
      const size_t furthest_index = *StackIndexOf(furthest_block.Get());
      open_elements_.insert(
          open_elements_.begin() + static_cast<ptrdiff_t>(furthest_index) + 1,
          {new_element, false});
      // Blink's InsertAbove() begins its children, before it goes in.
      new_element->BeginParsingChildren();
      switch (action) {
        case SanitizerAction::kReplaceWithChildren:
          // The children stay in the furthest block.
          break;
        case SanitizerAction::kDrop:
          // They go with the new element, which goes nowhere.
          TakeAllChildren(*new_element, *furthest_block);
          break;
        case SanitizerAction::kKeep:
        case SanitizerAction::kKeepElement:
          TakeAllChildren(*new_element, *furthest_block);
          Reparent(*furthest_block, *new_element);
          break;
      }
    }
  }

  void ResetInsertionModeAppropriately() {
    for (size_t i = open_elements_.size(); i > 0; --i) {
      const bool last = i == 1;
      const Element& node = (last && IsFragment())
                                ? *fragment_context_
                                : *open_elements_[i - 1].element;
      if (node.IsHTMLElement()) {
        const std::u16string& name = node.LocalName();
        if ((name == u"td" || name == u"th") && !last) {
          mode_ = Mode::kInCell;
          return;
        }
        if (name == u"tr") {
          mode_ = Mode::kInRow;
          return;
        }
        if (IsOneOf(name, kTableBodyNames)) {
          mode_ = Mode::kInTableBody;
          return;
        }
        if (name == u"caption") {
          mode_ = Mode::kInCaption;
          return;
        }
        if (name == u"colgroup") {
          mode_ = Mode::kInColumnGroup;
          return;
        }
        if (name == u"table") {
          mode_ = Mode::kInTable;
          return;
        }
        if (name == u"template") {
          CHECK(!template_modes_.empty());
          mode_ = template_modes_.back();
          return;
        }
        if (name == u"head" && !last) {
          mode_ = Mode::kInHead;
          return;
        }
        if (name == u"body") {
          mode_ = Mode::kInBody;
          return;
        }
        if (name == u"frameset") {
          mode_ = Mode::kInFrameset;
          return;
        }
        if (name == u"html") {
          mode_ = head_element_ ? Mode::kAfterHead : Mode::kBeforeHead;
          return;
        }
      }
      if (last) {
        mode_ = Mode::kInBody;
        return;
      }
    }
  }

  void ProcessEndTagForInTable(const HtmlToken& token) {
    const std::u16string& name = token.name;
    if (name == u"table") {
      ProcessTableEndTagForInTable();
      return;
    }
    if (IsOneOf(name, {u"body", u"caption", u"col", u"colgroup", u"html",
                       u"tbody", u"tfoot", u"thead", u"td", u"th", u"tr"})) {
      return;
    }
    const base::AutoReset<bool> redirect(&redirect_to_foster_parent_, true);
    ProcessEndTagForInBody(token);
  }

  void ProcessEndTagForInTableBody(const HtmlToken& token) {
    const std::u16string& name = token.name;
    if (IsOneOf(name, kTableBodyNames)) {
      if (!InTableScope({name})) {
        return;
      }
      PopUntilTableBodyScopeMarker();
      Pop();
      mode_ = Mode::kInTable;
      return;
    }
    if (name == u"table") {
      if (!InTableScope(kTableBodyNames)) {
        return;
      }
      PopUntilTableBodyScopeMarker();
      ProcessEndTag(EndTag(CurrentNode().LocalName()));
      ProcessEndTag(token);
      return;
    }
    if (IsOneOf(name, {u"body", u"caption", u"col", u"colgroup", u"html", u"td",
                       u"th", u"tr"})) {
      return;
    }
    ProcessEndTagForInTable(token);
  }

  void ProcessEndTagForInRow(const HtmlToken& token) {
    const std::u16string& name = token.name;
    if (name == u"tr") {
      ProcessTrEndTagForInRow();
      return;
    }
    if (name == u"table") {
      if (!ProcessTrEndTagForInRow()) {
        return;
      }
      ProcessEndTag(token);
      return;
    }
    if (IsOneOf(name, kTableBodyNames)) {
      if (!InTableScope({name})) {
        return;
      }
      ProcessEndTag(EndTag(u"tr"));
      ProcessEndTag(token);
      return;
    }
    if (IsOneOf(name, {u"body", u"caption", u"col", u"colgroup", u"html", u"td",
                       u"th"})) {
      return;
    }
    ProcessEndTagForInTable(token);
  }

  void ProcessEndTagForInCell(const HtmlToken& token) {
    const std::u16string& name = token.name;
    if (name == u"td" || name == u"th") {
      if (!InTableScope({name})) {
        return;
      }
      GenerateImpliedEndTags();
      PopUntilPopped(name);
      ClearFormattingToLastMarker();
      mode_ = Mode::kInRow;
      return;
    }
    if (IsOneOf(name, {u"body", u"caption", u"col", u"colgroup", u"html"})) {
      return;
    }
    if (IsOneOf(name, {u"table", u"tr", u"tbody", u"tfoot", u"thead"})) {
      if (!InTableScope({name})) {
        return;
      }
      CloseTheCell();
      ProcessEndTag(token);
      return;
    }
    ProcessEndTagForInBody(token);
  }

  bool ProcessCaptionEndTagForInCaption() {
    if (!InTableScope({u"caption"})) {
      return false;
    }
    GenerateImpliedEndTags();
    PopUntilPopped(u"caption");
    ClearFormattingToLastMarker();
    mode_ = Mode::kInTable;
    return true;
  }

  bool ProcessTrEndTagForInRow() {
    if (!InTableScope({u"tr"})) {
      return false;
    }
    PopUntilTableRowScopeMarker();
    Pop();
    mode_ = Mode::kInTableBody;
    return true;
  }

  bool ProcessTableEndTagForInTable() {
    if (!InTableScope({u"table"})) {
      return false;
    }
    PopUntilPopped(u"table");
    ResetInsertionModeAppropriately();
    return true;
  }

  bool ProcessColgroupEndTagForInColumnGroup() {
    if (CurrentIsRootNode() || CurrentNodeIs(u"template")) {
      return false;
    }
    Pop();
    mode_ = Mode::kInTable;
    return true;
  }

  void CloseTheCell() {
    ProcessEndTag(EndTag(InTableScope({u"td"}) ? u"td" : u"th"));
  }

  // The end of the input.

  bool ProcessEndOfFileForInTemplateContents() {
    if (!ProcessTemplateEndTag()) {
      return false;
    }
    ProcessEndOfFile();
    return true;
  }

  void ProcessEndOfFile() {
    switch (mode_) {
      case Mode::kInHeadNoscript:
        DefaultForInHeadNoscript();
        ProcessEndOfFile();
        return;
      case Mode::kInitial:
        DefaultForInitial();
        [[fallthrough]];
      case Mode::kBeforeHtml:
        DefaultForBeforeHtml();
        [[fallthrough]];
      case Mode::kBeforeHead:
        DefaultForBeforeHead();
        [[fallthrough]];
      case Mode::kInHead:
        DefaultForInHead();
        [[fallthrough]];
      case Mode::kAfterHead:
        DefaultForAfterHead();
        [[fallthrough]];
      case Mode::kInBody:
      case Mode::kInCell:
      case Mode::kInCaption:
      case Mode::kInRow:
        if (!template_modes_.empty() &&
            ProcessEndOfFileForInTemplateContents()) {
          return;
        }
        break;
      case Mode::kAfterBody:
      case Mode::kAfterAfterBody:
      case Mode::kAfterFrameset:
      case Mode::kAfterAfterFrameset:
        break;
      case Mode::kInColumnGroup:
        if (CurrentIsRootNode()) {
          return;
        }
        ProcessColgroupEndTagForInColumnGroup();
        [[fallthrough]];
      case Mode::kInFrameset:
      case Mode::kInTable:
      case Mode::kInTableBody:
        if (!template_modes_.empty() &&
            ProcessEndOfFileForInTemplateContents()) {
          return;
        }
        break;
      case Mode::kInTableText:
        DefaultForInTableText();
        ProcessEndOfFile();
        return;
      case Mode::kText:
        // The HTML Standard marks a script that the input leaves open as
        // already started, so that it never runs. Blink does so only for a
        // fragment, such as Range.createContextualFragment()'s, whose
        // scripts can run: a document's unclosed script still runs in Chrome
        // 157.
        if (IsFragment() && CurrentNodeIs(u"script")) {
          static_cast<HTMLScriptElement&>(CurrentNode()).SetAlreadyStarted();
        }
        Pop();
        mode_ = original_mode_;
        ProcessEndOfFile();
        return;
      case Mode::kTemplateContents:
        if (ProcessEndOfFileForInTemplateContents()) {
          return;
        }
        break;
    }
    // The standard's "stop parsing".
    PopAll();
  }

  // Foreign content.

  bool ShouldProcessTokenInForeignContent(const HtmlToken& token) const {
    if (open_elements_.empty()) {
      return false;
    }
    const OpenElement& adjusted = AdjustedCurrentEntry();
    const Element& node = *adjusted.element;
    if (node.IsHTMLElement()) {
      return false;
    }
    const bool start_tag = token.type == HtmlToken::Type::kStartTag;
    const bool character = token.type == HtmlToken::Type::kCharacter;
    if (IsMathMlTextIntegrationPoint(node)) {
      if (start_tag && token.name != u"mglyph" && token.name != u"malignmark") {
        return false;
      }
      if (character) {
        return false;
      }
    }
    if (IsMathMlElementNamed(node, {u"annotation-xml"}) && start_tag &&
        token.name == u"svg") {
      return false;
    }
    if (IsHtmlIntegrationPoint(adjusted) && (start_tag || character)) {
      return false;
    }
    return token.type != HtmlToken::Type::kEndOfFile;
  }

  static bool IsForeignContentBreakout(const HtmlToken& token) {
    return IsForeignContentBreakoutStartTag(token);
  }

  void ProcessTokenInForeignContent(HtmlToken& token) {
    switch (token.type) {
      case HtmlToken::Type::kCharacter:
        InsertText(token.data);
        if (frameset_ok_ && !IsAllHtmlSpaceOrReplacement(token.data)) {
          frameset_ok_ = false;
        }
        return;
      case HtmlToken::Type::kDoctype:
        return;
      case HtmlToken::Type::kProcessingInstruction:
        InsertProcessingInstruction(token);
        return;
      case HtmlToken::Type::kComment:
        InsertComment(token.data);
        return;
      case HtmlToken::Type::kStartTag: {
        // Blink pops back to HTML content in a fragment too, where the
        // standard would insert the element in the context's namespace.
        if (IsForeignContentBreakout(token)) {
          PopUntilForeignContentScopeMarker();
          ProcessStartTag(token);
          return;
        }
        const Element& adjusted = *AdjustedCurrentEntry().element;
        const char16_t* const namespace_uri =
            adjusted.NamespaceURI() == html_names::kMathMlNamespace
                ? html_names::kMathMlNamespace
                : html_names::kSvgNamespace;
        if (namespace_uri == html_names::kMathMlNamespace) {
          AdjustMathMlAttributes(token);
        } else {
          AdjustName(token.name, kSvgTagNames);
          AdjustSvgAttributes(token);
        }
        if (token.name == u"script" && token.self_closing &&
            namespace_uri == html_names::kSvgNamespace) {
          token.self_closing = false;
          InsertForeignElement(token, namespace_uri);
          HtmlToken end_script = EndTag(u"script");
          ProcessTokenInForeignContent(end_script);
          return;
        }
        InsertForeignElement(token, namespace_uri);
        return;
      }
      case HtmlToken::Type::kEndTag: {
        if (AdjustedCurrentEntry().element->NamespaceURI() ==
            html_names::kSvgNamespace) {
          AdjustName(token.name, kSvgTagNames);
        }
        if (token.name == u"script" &&
            IsSvgElementNamed(CurrentNode(), {u"script"})) {
          // The parser processes the script once the element is popped, as
          // Blink's HTMLTreeBuilder gives its script to process.
          ended_script_ = &CurrentNode();
          Pop();
          return;
        }
        if (token.name == u"br" || token.name == u"p") {
          PopUntilForeignContentScopeMarker();
          ProcessEndTag(token);
          return;
        }
        if (!CurrentNode().IsHTMLElement()) {
          for (size_t i = open_elements_.size(); i > 0; --i) {
            Element& node = *open_elements_[i - 1].element;
            if (node.LocalName() == token.name) {
              const cppgc::Persistent<Element> found = &node;
              PopUntilPopped(*found);
              return;
            }
            if (i >= 2 && open_elements_[i - 2].element->IsHTMLElement()) {
              break;
            }
          }
        }
        ProcessEndTag(token);
        return;
      }
      case HtmlToken::Type::kEndOfFile:
      case HtmlToken::Type::kUninitialized:
        NOTREACHED();
    }
  }

  // What keeps the document and the elements below alive.
  CPPGC_PLUGIN_IGNORE("The builder's owner traces or holds it.")
  const raw_ref<HtmlTreeBuilderReferences> references_;
  CPPGC_PLUGIN_IGNORE("|references_| holds it.")
  const raw_ptr<Document> document_;
  const raw_ref<HtmlTokenizer> tokenizer_;
  const bool scripting_flag_;
  const bool include_shadow_roots_;
  // HTMLConstructionSite's custom element registry: the document's, or the
  // fragment's, which its context or its target keeps wherever it goes.
  CPPGC_PLUGIN_IGNORE("|references_| holds the nodes that keep it.")
  const raw_ptr<CustomElementRegistry> registry_;
  const raw_ptr<const StreamingSanitizer> sanitizer_;
  CPPGC_PLUGIN_IGNORE("|references_| holds it.")
  const raw_ptr<Element> fragment_context_;
  // Whether the script elements it makes are the parser's, and whether, in a
  // fragment, they have already started.
  bool scripts_parser_inserted_ = true;
  bool fragment_scripts_already_started_ = true;
  // The context element as the adjusted current node of a fragment takes it.
  const OpenElement context_entry_;
  CPPGC_PLUGIN_IGNORE("|references_| holds it.")
  raw_ptr<Element> root_;
  // The root insertion point of a fragment that a stream parses, if any.
  CPPGC_PLUGIN_IGNORE("|references_| holds it.")
  raw_ptr<Node> root_target_;
  CPPGC_PLUGIN_IGNORE("|references_| holds it.")
  raw_ptr<Node> root_ref_;
  Mode mode_ = Mode::kInitial;
  Mode original_mode_ = Mode::kInitial;
  std::vector<Mode> template_modes_;
  std::vector<OpenElement> open_elements_;
  std::vector<FormattingEntry> formatting_elements_;
  CPPGC_PLUGIN_IGNORE("|references_| holds it.")
  raw_ptr<Element> head_element_;
  CPPGC_PLUGIN_IGNORE("|references_| holds it.")
  raw_ptr<Element> form_element_;
  std::u16string pending_table_characters_;
  bool frameset_ok_ = true;
  bool skip_leading_newline_ = false;
  bool redirect_to_foster_parent_ = false;
  CPPGC_PLUGIN_IGNORE("|references_| holds it.")
  raw_ptr<Element> ended_script_;
  // The patch of each patching template that is still open.
  CPPGC_PLUGIN_IGNORE("|references_| holds them.")
  std::map<Element*, Patch> patches_;
  // The shadow root that each declarative template that is still open
  // attached, where its children go, as Blink's override insertion target.
  CPPGC_PLUGIN_IGNORE("|references_| holds them.")
  std::map<Element*, ShadowRoot*> shadow_targets_;
};

namespace {

HtmlTokenizer::Options TokenizerOptions() {
  return HtmlTokenizer::Options();
}

}  // namespace

HtmlTreeBuilderReferences::HtmlTreeBuilderReferences(Document& document)
    : document_(&document) {}

HtmlTreeBuilderReferences::~HtmlTreeBuilderReferences() = default;

void HtmlTreeBuilderReferences::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(document_);
  visitor->Trace(nodes_);
}

void HtmlTreeBuilderReferences::Keep(Node* node) {
  nodes_.push_back(node);
}

void HtmlTreeBuilderReferences::KeepOnly(const std::vector<Node*>& nodes) {
  // In place, with nothing allocated on the C++ heap, so that no collection
  // runs while a node that the builder still holds is out of the list.
  CPPGC_PLUGIN_IGNORE("Nothing is allocated on the C++ heap meanwhile.")
  const std::unordered_set<const Node*> kept(nodes.begin(), nodes.end());
  nodes_.EraseIf([&kept](Node* node) { return !kept.contains(node); });
}

HtmlParserOptions HtmlParserOptions::ForDocument(const Document& document) {
  HtmlParserOptions options;
  Window* const window = document.DefaultView();
  options.scripting_flag =
      window && window->CanExecuteScripts(/*about_to_execute=*/false);
  options.include_shadow_roots = document.AllowsDeclarativeShadowRoots();
  return options;
}

namespace {

// The options of a document's parser: the document's, with the sanitizer of
// the SetContent() that opens it, as Blink's HTMLDocumentParser takes the
// document's.
HtmlParserOptions DocumentParserOptions(const Document& document) {
  HtmlParserOptions options = HtmlParserOptions::ForDocument(document);
  options.sanitizer = document.ContentSanitizer();
  return options;
}

}  // namespace

HtmlDocumentParser::HtmlDocumentParser(Document& document,
                                       HtmlTreeBuilderReferences* references)
    : HtmlDocumentParser(document,
                         DocumentParserOptions(document),
                         references) {}

HtmlDocumentParser::HtmlDocumentParser(Document& document,
                                       const HtmlParserOptions& options,
                                       HtmlTreeBuilderReferences* references)
    : own_references_(
          references
              ? nullptr
              : bindings::MakeGarbageCollected<HtmlTreeBuilderReferences>(
                    document)),
      tokenizer_(std::make_unique<HtmlTokenizer>(TokenizerOptions())),
      tree_builder_(std::make_unique<HtmlTreeBuilder>(
          references ? *references : *own_references_,
          *tokenizer_,
          options)) {
  CHECK(!document.HasChildren());
}

HtmlDocumentParser::~HtmlDocumentParser() = default;

void HtmlDocumentParser::Append(std::u16string_view markup) {
  tokenizer_->Append(markup);
}

void HtmlDocumentParser::Finish() {
  tokenizer_->Finish();
}

bool HtmlDocumentParser::HasSeenEndOfFile() const {
  return tokenizer_->HasSeenEndOfFile();
}

MarkupPosition HtmlDocumentParser::TextPosition() const {
  const HtmlTokenizer::ZeroBasedPosition position = tokenizer_->TextPosition();
  return {position.line, position.column};
}

void HtmlDocumentParser::PushInsertionPoint() {
  tokenizer_->PushInsertionPoint();
}

void HtmlDocumentParser::PopInsertionPoint() {
  tokenizer_->PopInsertionPoint();
}

bool HtmlDocumentParser::HasInsertionPoint() const {
  return tokenizer_->HasInsertionPoint();
}

void HtmlDocumentParser::Insert(std::u16string_view markup) {
  tokenizer_->Insert(markup);
}

std::u16string_view HtmlDocumentParser::UnreadInput() const {
  return tokenizer_->UnreadInput();
}

Element* HtmlDocumentParser::Pump() {
  HtmlToken token;
  while (tokenizer_->NextToken(token)) {
    if (Element* const script = tree_builder_->ProcessToken(token)) {
      return script;
    }
    if (should_pause_ && should_pause_.Run()) {
      return nullptr;
    }
  }
  return nullptr;
}

void HtmlDocumentParser::StartTextDocument() {
  // Two tokens that no markup gave, so that the tokenizer's positions stay
  // those of the text.
  HtmlToken meta;
  meta.type = HtmlToken::Type::kStartTag;
  meta.name = u"meta";
  meta.attributes = {{u"name", u"color-scheme"}, {u"content", u"light dark"}};
  tree_builder_->ProcessToken(meta);
  HtmlToken pre;
  pre.type = HtmlToken::Type::kStartTag;
  pre.name = u"pre";
  pre.attributes = {
      {u"style", u"word-wrap: break-word; white-space: pre-wrap;"}};
  tree_builder_->ProcessToken(pre);
  // The text's first line feed stays, as the pre's would not, and the rest
  // is text, as plaintext's is.
  tree_builder_->SetShouldSkipLeadingNewline(false);
  tokenizer_->SetState(HtmlTokenizer::State::kPlaintext);
}

void ParseHtmlDocument(Document& document, std::u16string_view markup) {
  ParseHtmlDocument(document, markup, HtmlParserOptions::ForDocument(document));
}

void ParseHtmlDocument(Document& document,
                       std::u16string_view markup,
                       const HtmlParserOptions& options) {
  HtmlDocumentParser parser(document, options);
  parser.Append(markup);
  parser.Finish();
  while (parser.Pump()) {
  }
}

HtmlStreamParser::HtmlStreamParser(HtmlTreeBuilderReferences& references,
                                   Element& context,
                                   Node& target,
                                   Node* ref_node,
                                   const HtmlParserOptions& options)
    : tokenizer_(std::make_unique<HtmlTokenizer>(TokenizerOptions())),
      tree_builder_(std::make_unique<HtmlTreeBuilder>(references,
                                                      context,
                                                      *tokenizer_,
                                                      options)) {
  CHECK_EQ(&references.document(), &target.GetDocument());
  tree_builder_->SetRootInsertionPoint(target, ref_node);
}

HtmlStreamParser::~HtmlStreamParser() = default;

void HtmlStreamParser::SetScriptsMarkedAsParserInserted() {
  tree_builder_->SetScriptsMarkedAsParserInserted();
}

void HtmlStreamParser::Append(std::u16string_view markup) {
  if (stopped_) {
    return;
  }
  tokenizer_->Append(markup);
}

void HtmlStreamParser::Finish() {
  if (stopped_) {
    return;
  }
  tokenizer_->Finish();
}

void HtmlStreamParser::Stop() {
  if (stopped_) {
    return;
  }
  stopped_ = true;
  tree_builder_->StopParsing();
}

Element* HtmlStreamParser::Pump() {
  HtmlToken token;
  while (!stopped_ && tokenizer_->NextToken(token)) {
    if (Element* const script = tree_builder_->ProcessToken(token)) {
      return script;
    }
  }
  return nullptr;
}

HtmlParserOptions FragmentParserOptions(const Element& context) {
  // ParseHTMLFragmentInternal() makes a template's fragment in the template's
  // contents' document, which has no window. A fragment attaches no
  // declarative shadow roots, but setHTMLUnsafe()'s.
  HtmlParserOptions options =
      context.HasHTMLTagName(u"template")
          ? HtmlParserOptions()
          : HtmlParserOptions::ForDocument(context.GetDocument());
  options.include_shadow_roots = false;
  // A template's fragment goes in a fragment of no window, of no registry,
  // as Blink's CustomElementRegistryForInnerHTML() gives.
  options.fragment_registry = context.HasHTMLTagName(u"template")
                                  ? nullptr
                                  : context.CustomElementRegistry();
  return options;
}

NodeVector ParseHtmlFragment(Element& context, std::u16string_view markup) {
  return ParseHtmlFragment(context, markup, FragmentParserOptions(context));
}

NodeVector ParseHtmlFragment(Element& context,
                             std::u16string_view markup,
                             const HtmlParserOptions& options,
                             FragmentScripts scripts) {
  // Blink's ParseHTMLFragmentInternal(): a template's fragment is made in its
  // contents' document, and so is one with a sanitizer (ForceInertTemplate),
  // so that what the sanitizer takes out fetches nothing and runs no
  // constructor, with that document's options: it has no window, so the
  // scripting flag is off. The document that the fragment is made in keeps
  // whether this parse took declarative shadow roots, for the parser that its
  // next document.open() starts.
  Document& document =
      context.HasHTMLTagName(u"template")
          ? static_cast<HTMLTemplateElement&>(context).Content()->GetDocument()
      : options.sanitizer ? context.GetDocument().EnsureTemplateDocument()
                          : context.GetDocument();
  HtmlParserOptions document_options = options;
  if (options.sanitizer) {
    document_options.scripting_flag = false;
  }
  document.SetAllowDeclarativeShadowRoots(options.include_shadow_roots);
  HtmlTokenizer tokenizer(TokenizerOptions());
  const cppgc::Persistent<HtmlTreeBuilderReferences> references =
      bindings::MakeGarbageCollected<HtmlTreeBuilderReferences>(document);
  HtmlTreeBuilder tree_builder(*references, context, tokenizer,
                               document_options);
  if (scripts == FragmentScripts::kRunnable) {
    tree_builder.SetScriptsRunnable();
  }
  tokenizer.Append(markup);
  tokenizer.Finish();
  HtmlToken token;
  while (tokenizer.NextToken(token)) {
    tree_builder.ProcessToken(token);
  }
  Element* const root = tree_builder.fragment_root();
  NodeVector nodes;
  while (Node* const child = root->FirstChild()) {
    nodes.emplace_back(child);
    root->ParserRemoveChild(*child);
  }
  return nodes;
}

}  // namespace mitto
