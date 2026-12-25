#include "mitto/dom/attribute_names.h"

#include <string_view>

#include "base/containers/fixed_flat_set.h"

namespace mitto {

namespace {

// html_attribute_names.json5, mathml_attribute_names.json5 and
// svg_attribute_names.json5, but for the event handlers.
// clang-format off
constexpr auto kNames = base::MakeFixedFlatSet<std::u16string_view>(
    base::sorted_unique,
    {
      u"abbr", u"accent", u"accentunder", u"accept", u"accept-charset",
      u"accesskey", u"accumulate", u"accuracymode", u"action",
      u"adauctionheaders", u"additive", u"align", u"alignment-baseline",
      u"alink", u"allow", u"allowfullscreen", u"allowpaymentrequest", u"alpha",
      u"alt", u"amplitude", u"animate", u"archive", u"arg", u"as", u"async",
      u"attributeName", u"attributeType", u"attributionsrc", u"autocapitalize",
      u"autocomplete", u"autocorrect", u"autofocus", u"autolocate", u"autoplay",
      u"axis", u"azimuth", u"background", u"baseFrequency", u"baseProfile",
      u"baseline-shift", u"begin", u"behavior", u"bgcolor", u"bias",
      u"blocking", u"border", u"bordercolor", u"browsingtopics", u"buffer",
      u"buffered-rendering", u"by", u"cachehint", u"calcMode", u"capture",
      u"cellpadding", u"cellspacing", u"challenge", u"char", u"charoff",
      u"charset", u"checkable", u"checked", u"cite", u"class", u"classid",
      u"clear", u"clientid", u"clip", u"clip-path", u"clip-rule",
      u"clipPathUnits", u"closedby", u"code", u"codebase", u"codetype",
      u"color", u"color-interpolation", u"color-interpolation-filters",
      u"color-rendering", u"colorspace", u"cols", u"colspan", u"columnspan",
      u"command", u"commandfor", u"compact", u"configurl",
      u"connectionallowlist", u"containertiming", u"containertiming-ignore",
      u"containertimingignore", u"content", u"contenteditable", u"controls",
      u"controlslist", u"coords", u"credentialless", u"crossorigin", u"csp",
      u"cursor", u"customelementregistry", u"cx", u"cy", u"d", u"data",
      u"datetime", u"declare", u"decoding", u"default", u"defaultchecked",
      u"defer", u"definitionURL", u"delegatesfocus", u"depth",
      u"diffuseConstant", u"dir", u"direction", u"dirname", u"disabled",
      u"disablepictureinpicture", u"disableremoteplayback", u"display",
      u"displaymode", u"displaystyle", u"divisor", u"domainhint",
      u"dominant-baseline", u"download", u"draggable", u"drawable", u"dur",
      u"dx", u"dy", u"edgeMode", u"elementtiming", u"elevation", u"encoding",
      u"enctype", u"end", u"enterkeyhint", u"event", u"exponent",
      u"exportparts", u"face", u"fence", u"fetchpriority", u"fields", u"fill",
      u"fill-opacity", u"fill-rule", u"filter", u"filterUnits", u"flood-color",
      u"flood-opacity", u"focusgroup", u"focusgroupstart", u"font-family",
      u"font-size", u"font-size-adjust", u"font-stretch", u"font-style",
      u"font-variant", u"font-weight", u"for", u"form", u"formaction",
      u"format", u"formenctype", u"formmethod", u"formnovalidate",
      u"formtarget", u"fr", u"frame", u"frameborder", u"from", u"fx", u"fy",
      u"g1", u"g2", u"glyphRef", u"gradientTransform", u"gradientUnits",
      u"headers", u"headingoffset", u"headingreset", u"height", u"hidden",
      u"high", u"href", u"hreflang", u"hreftranslate", u"hspace", u"http-equiv",
      u"id", u"image-rendering", u"imagesizes", u"imagesrcset", u"in", u"in2",
      u"incremental", u"inert", u"inputmode", u"installurl", u"integrity",
      u"intent", u"intercept", u"interestfor", u"invisible", u"is", u"ismap",
      u"itemprop", u"k", u"k1", u"k2", u"k3", u"k4", u"kernelMatrix",
      u"kernelUnitLength", u"keyPoints", u"keySplines", u"keyTimes", u"keytype",
      u"kind", u"label", u"lang", u"language", u"largeop", u"latencyhint",
      u"leftmargin", u"lengthAdjust", u"letter-spacing", u"lighting-color",
      u"limitingConeAngle", u"linethickness", u"link", u"list", u"loading",
      u"local", u"loginhint", u"longdesc", u"loop", u"low", u"lowsrc",
      u"lspace", u"manifest", u"manifestid", u"marginheight", u"marginwidth",
      u"marker", u"marker-end", u"marker-mid", u"marker-start", u"markerHeight",
      u"markerUnits", u"markerWidth", u"mask", u"mask-type",
      u"maskContentUnits", u"maskUnits", u"mathbackground", u"mathcolor",
      u"mathsize", u"mathvariant", u"max", u"maxlength", u"maxsize",
      u"mayscript", u"media", u"method", u"min", u"minlength", u"minsize",
      u"mode", u"movablelimits", u"multiple", u"muted", u"name", u"nohref",
      u"nomodule", u"nonce", u"noresize", u"noshade", u"novalidate", u"nowrap",
      u"numOctaves", u"object", u"offset", u"opacity", u"open", u"operator",
      u"optimum", u"order", u"orient", u"origin", u"overflow",
      u"overscrollarea", u"overscrollcontainer", u"paint-order", u"params",
      u"parseparts", u"part", u"path", u"pathLength", u"pattern",
      u"patternContentUnits", u"patternTransform", u"patternUnits", u"ping",
      u"placeholder", u"playsinline", u"pointer-events", u"points",
      u"pointsAtX", u"pointsAtY", u"pointsAtZ", u"policy", u"popover",
      u"popovertarget", u"popovertargetaction", u"poster", u"precise",
      u"preciselocation", u"preload", u"preserveAlpha", u"preserveAspectRatio",
      u"primitiveUnits", u"privatetoken", u"property", u"pseudo", u"r",
      u"radius", u"readonly", u"refX", u"refY", u"referrerpolicy", u"rel",
      u"repeatCount", u"repeatDur", u"required", u"requiredExtensions",
      u"requiredFeatures", u"restart", u"result", u"rev", u"reversed", u"role",
      u"rotate", u"rows", u"rowspan", u"rspace", u"rules", u"rx", u"ry",
      u"sandbox", u"sanitize", u"scale", u"scheme", u"scope", u"scriptlevel",
      u"scrollamount", u"scrolldelay", u"scrolling", u"seed", u"select",
      u"selected", u"selectedcontentelement", u"separator", u"shadowroot",
      u"shadowrootadoptedstylesheets", u"shadowrootclonable",
      u"shadowrootcustomelementregistry", u"shadowrootdelegatesfocus",
      u"shadowrootmode", u"shadowrootreferencetarget",
      u"shadowrootserializable", u"shadowrootslotassignment", u"shape",
      u"shape-rendering", u"side", u"signature", u"size", u"sizes", u"slope",
      u"slot", u"spacing", u"span", u"specifier", u"specularConstant",
      u"specularExponent", u"spellcheck", u"spreadMethod", u"src", u"srcdoc",
      u"srclang", u"srcset", u"standby", u"start", u"startOffset",
      u"stdDeviation", u"step", u"stitchTiles", u"stop-color", u"stop-opacity",
      u"stretchy", u"stroke", u"stroke-dasharray", u"stroke-dashoffset",
      u"stroke-linecap", u"stroke-linejoin", u"stroke-miterlimit",
      u"stroke-opacity", u"stroke-width", u"style", u"summary", u"surfaceScale",
      u"switch", u"symmetric", u"systemLanguage", u"tabindex", u"tableValues",
      u"target", u"targetX", u"targetY", u"text", u"text-anchor",
      u"text-decoration", u"text-overflow", u"text-rendering", u"textLength",
      u"title", u"to", u"toolautosubmit", u"tooldescription", u"toolname",
      u"toolparamdescription", u"tooltitle", u"topmargin", u"transform",
      u"transform-origin", u"translate", u"truespeed", u"type", u"u1", u"u2",
      u"unbounded", u"unicode-bidi", u"usemap", u"valign", u"value", u"values",
      u"valuetype", u"vector-effect", u"version", u"viewBox",
      u"virtualkeyboardpolicy", u"visibility", u"vlink", u"voffset", u"vspace",
      u"watch", u"webkitdirectory", u"white-space", u"width", u"word-spacing",
      u"wrap", u"writing-mode", u"writingsuggestions", u"x", u"x1", u"x2",
      u"xChannelSelector", u"y", u"y1", u"y2", u"yChannelSelector", u"z",
      u"zoomAndPan",
    });
// clang-format on

}  // namespace

bool IsKnownAttribute(std::u16string_view local_name) {
  return local_name.starts_with(u"on") || kNames.contains(local_name);
}

}  // namespace mitto
