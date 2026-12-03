// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/trustedtypes/trusted_type_policy_factory.cc

#include "mitto/dom/trusted_type_policy_factory.h"

#include <algorithm>
#include <string_view>

#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/bindings/v8_trusted_html.h"
#include "mitto/bindings/v8_trusted_script.h"
#include "mitto/bindings/v8_trusted_script_url.h"
#include "mitto/bindings/v8_trusted_type_policy_factory.h"
#include "mitto/dom/content_security_policy.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/html_names.h"
#include "mitto/dom/trusted_html.h"
#include "mitto/dom/trusted_script.h"
#include "mitto/dom/trusted_type_policy.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"

namespace mitto {

namespace {

constexpr char16_t kXlinkNamespace[] = u"http://www.w3.org/1999/xlink";
constexpr char16_t kTrustedHTML[] = u"TrustedHTML";
constexpr char16_t kTrustedScript[] = u"TrustedScript";
constexpr char16_t kTrustedScriptURL[] = u"TrustedScriptURL";

// An entry of BuildAttributeVector()'s table: an element in a namespace, an
// attribute in a namespace or none, and the trusted type it takes.
struct AttributeType {
  std::u16string_view element;
  std::u16string_view element_namespace;
  std::u16string_view attribute;
  std::u16string_view attribute_namespace;
  const char16_t* type;
};

// An entry of BuildPropertyVector()'s table: an element of a namespace, or of
// any for an empty one, and a property, compared as it is, with the trusted
// type it takes.
struct PropertyType {
  std::u16string_view element;
  std::u16string_view element_namespace;
  std::u16string_view property;
  const char16_t* type;
};

constexpr PropertyType kPropertyTypes[] = {
    {u"embed", html_names::kXhtmlNamespace, u"src", kTrustedScriptURL},
    {u"iframe", html_names::kXhtmlNamespace, u"srcdoc", kTrustedHTML},
    {u"object", html_names::kXhtmlNamespace, u"codeBase", kTrustedScriptURL},
    {u"object", html_names::kXhtmlNamespace, u"data", kTrustedScriptURL},
    {u"script", html_names::kXhtmlNamespace, u"innerText", kTrustedScript},
    {u"script", html_names::kXhtmlNamespace, u"src", kTrustedScriptURL},
    {u"script", html_names::kXhtmlNamespace, u"text", kTrustedScript},
    {u"script", html_names::kXhtmlNamespace, u"textContent", kTrustedScript},
    {u"script", html_names::kSvgNamespace, u"href", kTrustedScriptURL},
    {u"*", u"", u"innerHTML", kTrustedHTML},
    {u"*", u"", u"outerHTML", kTrustedHTML},
};

constexpr AttributeType kAttributeTypes[] = {
    {u"embed", html_names::kXhtmlNamespace, u"src", u"", kTrustedScriptURL},
    {u"iframe", html_names::kXhtmlNamespace, u"srcdoc", u"", kTrustedHTML},
    {u"object", html_names::kXhtmlNamespace, u"codebase", u"",
     kTrustedScriptURL},
    {u"object", html_names::kXhtmlNamespace, u"data", u"", kTrustedScriptURL},
    {u"script", html_names::kXhtmlNamespace, u"src", u"", kTrustedScriptURL},
    {u"script", html_names::kSvgNamespace, u"href", u"", kTrustedScriptURL},
    {u"script", html_names::kSvgNamespace, u"href", kXlinkNamespace,
     kTrustedScriptURL},
};

// Blink's EVENT_HANDLER_LIST of the Engine Release, which
// generate_eventhandler_names.py writes from the Web IDL database's event
// handler attributes, the event types of event_type_names.json5 with "on"
// before them, and the attributes beginning with "on" of the HTML, SVG and
// MathML attribute names, sorted. Each is the content attribute of an event
// handler, which takes a TrustedScript on any element.
constexpr std::u16string_view kEventHandlers[] = {
    u"onabort",
    u"onabortpayment",
    u"onactivate",
    u"onactive",
    u"onaddsourcebuffer",
    u"onaddstream",
    u"onaddtrack",
    u"onadvertisementreceived",
    u"onafterprint",
    u"onanimationcancel",
    u"onanimationend",
    u"onanimationiteration",
    u"onanimationstart",
    u"onappinstalled",
    u"onaudioend",
    u"onaudioprocess",
    u"onaudiostart",
    u"onautofill",
    u"onauxclick",
    u"onbackgroundfetchabort",
    u"onbackgroundfetchclick",
    u"onbackgroundfetchfail",
    u"onbackgroundfetchsuccess",
    u"onbeforecopy",
    u"onbeforecreatepolicy",
    u"onbeforecut",
    u"onbeforefilter",
    u"onbeforeinput",
    u"onbeforeinstallprompt",
    u"onbeforematch",
    u"onbeforepaste",
    u"onbeforeprint",
    u"onbeforetoggle",
    u"onbeforeunload",
    u"onbeforexrselect",
    u"onbegin",
    u"onbeginevent",
    u"onbitrateinfochange",
    u"onblocked",
    u"onblur",
    u"onboundary",
    u"onbufferedamountlow",
    u"oncancel",
    u"oncanmakepayment",
    u"oncanplay",
    u"oncanplaythrough",
    u"oncapturedmousechange",
    u"oncapturehandlechange",
    u"onchange",
    u"oncharacterboundsupdate",
    u"oncharacteristicvaluechanged",
    u"onchargingchange",
    u"onchargingtimechange",
    u"onchecked",
    u"onclick",
    u"onclipboardchange",
    u"onclose",
    u"onclosing",
    u"oncommand",
    u"oncomplete",
    u"oncompositionend",
    u"oncompositionstart",
    u"oncompositionupdate",
    u"onconfigurationchange",
    u"onconnect",
    u"onconnecting",
    u"onconnectionavailable",
    u"onconnectionstatechange",
    u"oncontentdelete",
    u"oncontentvisibilityautostatechange",
    u"oncontextlost",
    u"oncontextmenu",
    u"oncontextoverflow",
    u"oncontextrestored",
    u"oncontrollerchange",
    u"oncookiechange",
    u"oncopy",
    u"oncuechange",
    u"oncurrententrychange",
    u"oncurrentscreenchange",
    u"oncut",
    u"ondataavailable",
    u"ondatachannel",
    u"ondblclick",
    u"ondequeue",
    u"ondevicechange",
    u"ondevicemotion",
    u"ondeviceorientation",
    u"ondeviceorientationabsolute",
    u"ondischargingtimechange",
    u"ondisconnect",
    u"ondispose",
    u"ondomactivate",
    u"ondomcontentloaded",
    u"ondomfocusin",
    u"ondomfocusout",
    u"ondownloadprogress",
    u"ondrag",
    u"ondragend",
    u"ondragenter",
    u"ondragleave",
    u"ondragover",
    u"ondragstart",
    u"ondrop",
    u"ondurationchange",
    u"onelementgeometryupdate",
    u"onemptied",
    u"onencrypted",
    u"onend",
    u"onended",
    u"onendevent",
    u"onenter",
    u"onenterpictureinpicture",
    u"onerror",
    u"onexit",
    u"onfetch",
    u"onfinish",
    u"onfocus",
    u"onfocusin",
    u"onfocusout",
    u"onfocusreset",
    u"onformdata",
    u"onframeratechange",
    u"onfreeze",
    u"onfullscreenchange",
    u"onfullscreenerror",
    u"ongamepadconnected",
    u"ongamepaddisconnected",
    u"ongamepadrawinputchanged",
    u"ongatheringstatechange",
    u"ongattserverdisconnected",
    u"ongeometrychange",
    u"ongestureflingstart",
    u"ongesturelongpress",
    u"ongestureshowpress",
    u"ongesturetap",
    u"ongesturetapdown",
    u"ongesturetapunconfirmed",
    u"ongotpointercapture",
    u"onhashchange",
    u"onhdrheadroomchange",
    u"onicecandidate",
    u"onicecandidateerror",
    u"oniceconnectionstatechange",
    u"onicegatheringstatechange",
    u"oninactive",
    u"oninput",
    u"oninputreport",
    u"oninputsourceschange",
    u"oninstall",
    u"oninstallresult",
    u"oninterest",
    u"oninterfacerequest",
    u"oninvalid",
    u"onjobstatechange",
    u"onkeydown",
    u"onkeyframerequest",
    u"onkeypress",
    u"onkeystatuseschange",
    u"onkeyup",
    u"onlanguagechange",
    u"onleavepictureinpicture",
    u"onlevelchange",
    u"onload",
    u"onloadeddata",
    u"onloadedmetadata",
    u"onloadend",
    u"onloading",
    u"onloadingdone",
    u"onloadingerror",
    u"onloadstart",
    u"onlocation",
    u"onloseinterest",
    u"onlostpointercapture",
    u"onmanagedconfigurationchange",
    u"onmark",
    u"onmessage",
    u"onmessageerror",
    u"onmidimessage",
    u"onmousedown",
    u"onmouseenter",
    u"onmouseleave",
    u"onmousemove",
    u"onmouseout",
    u"onmouseover",
    u"onmouseup",
    u"onmousewheel",
    u"onmove",
    u"onmute",
    u"onnavigate",
    u"onnavigateerror",
    u"onnavigatesuccess",
    u"onnegotiationneeded",
    u"onnomatch",
    u"onnotificationclick",
    u"onnotificationclose",
    u"onoffline",
    u"ononline",
    u"onopen",
    u"onopenerchange",
    u"onorientationchange",
    u"onoverscrollcancel",
    u"onoverscrollchanging",
    u"onoverscrollend",
    u"onoverscrollstart",
    u"onpagehide",
    u"onpagereveal",
    u"onpageshow",
    u"onpageswap",
    u"onpaint",
    u"onpaste",
    u"onpause",
    u"onpayerdetailchange",
    u"onpaymentmethodchange",
    u"onpaymentrequest",
    u"onperiodicsync",
    u"onplay",
    u"onplaying",
    u"onpointercancel",
    u"onpointerdown",
    u"onpointerenter",
    u"onpointerleave",
    u"onpointerlockchange",
    u"onpointerlockerror",
    u"onpointermove",
    u"onpointerout",
    u"onpointerover",
    u"onpointerrawupdate",
    u"onpointerup",
    u"onpopoverhide",
    u"onpopovershow",
    u"onpopstate",
    u"onprerenderingchange",
    u"onprioritychange",
    u"onprocessorerror",
    u"onprogress",
    u"onpromptaction",
    u"onpromptdismiss",
    u"onpush",
    u"onpushsubscriptionchange",
    u"onquotaoverflow",
    u"onratechange",
    u"onreading",
    u"onreadingerror",
    u"onreadystatechange",
    u"onredraw",
    u"onreflectionchange",
    u"onrejectionhandled",
    u"onrelease",
    u"onremove",
    u"onremovesourcebuffer",
    u"onremovestream",
    u"onremovetrack",
    u"onrepeat",
    u"onrepeatevent",
    u"onreset",
    u"onresize",
    u"onresourcetimingbufferfull",
    u"onresult",
    u"onresume",
    u"onrtcsenderencodedsource",
    u"onrtctransform",
    u"onsamplebufferfull",
    u"onscreenschange",
    u"onscroll",
    u"onscrollend",
    u"onscrollsnapchange",
    u"onscrollsnapchanging",
    u"onsearch",
    u"onsecuritypolicyviolation",
    u"onseeked",
    u"onseeking",
    u"onselect",
    u"onselectedcandidatepairchange",
    u"onselectend",
    u"onselectionchange",
    u"onselectstart",
    u"onshippingaddresschange",
    u"onshippingoptionchange",
    u"onshow",
    u"onsignalingstatechange",
    u"onsinkchange",
    u"onslotchange",
    u"onsoundend",
    u"onsoundstart",
    u"onsourceclose",
    u"onsourceended",
    u"onsourceopen",
    u"onspeechend",
    u"onspeechstart",
    u"onsqueeze",
    u"onsqueezeend",
    u"onsqueezestart",
    u"onstalled",
    u"onstart",
    u"onstatechange",
    u"onstop",
    u"onstorage",
    u"onstream",
    u"onsubmit",
    u"onsuccess",
    u"onsuspend",
    u"onsync",
    u"onterminate",
    u"ontextformatupdate",
    u"ontextinput",
    u"ontextupdate",
    u"ontimeout",
    u"ontimeupdate",
    u"ontimezonechange",
    u"ontoggle",
    u"ontonechange",
    u"ontoolactivated",
    u"ontoolcancel",
    u"ontoolchange",
    u"ontouchcancel",
    u"ontouchend",
    u"ontouchmove",
    u"ontouchstart",
    u"ontrack",
    u"ontransitioncancel",
    u"ontransitionend",
    u"ontransitionrun",
    u"ontransitionstart",
    u"ontypechange",
    u"onuareplaceend",
    u"onuareplacestart",
    u"onunbounded",
    u"onuncapturederror",
    u"onunhandledrejection",
    u"onunload",
    u"onunmute",
    u"onupdate",
    u"onupdateend",
    u"onupdatefound",
    u"onupdatestart",
    u"onupgradeneeded",
    u"onvalidationstatuschange",
    u"onversionchange",
    u"onvisibilitychange",
    u"onvisibilitymaskchange",
    u"onvoiceschanged",
    u"onvolumechange",
    u"onwaiting",
    u"onwaitingforkey",
    u"onwebglcontextcreationerror",
    u"onwebglcontextlost",
    u"onwebglcontextrestored",
    u"onwebkitanimationend",
    u"onwebkitanimationiteration",
    u"onwebkitanimationstart",
    u"onwebkitbeforetextinserted",
    u"onwebkiteditablecontentchanged",
    u"onwebkitfullscreenchange",
    u"onwebkitfullscreenerror",
    u"onwebkitspeechchange",
    u"onwebkittransitionend",
    u"onwebkitvisibilitychange",
    u"onwheel",
    u"onwritablechange",
    u"onwrite",
    u"onwriteend",
    u"onwritestart",
    u"onzoomlevelchange",
};

bool IsInstance(v8::Local<v8::Value> value,
                const bindings::WrapperTypeInfo& info) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  return bindings::PerIsolateData::From(isolate)->HasInstance(isolate, info,
                                                              value);
}

}  // namespace

TrustedTypePolicyFactory::TrustedTypePolicyFactory(ExecutionContext& owner)
    : owner_(&owner) {}
TrustedTypePolicyFactory::~TrustedTypePolicyFactory() = default;

const bindings::WrapperTypeInfo* TrustedTypePolicyFactory::GetWrapperTypeInfo()
    const {
  return &bindings::V8TrustedTypePolicyFactory::kWrapperTypeInfo;
}

void TrustedTypePolicyFactory::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(owner_);
  visitor->Trace(default_policy_);
  visitor->Trace(empty_html_);
  visitor->Trace(empty_script_);
  bindings::ScriptWrappable::Trace(visitor);
}

TrustedTypePolicy* TrustedTypePolicyFactory::CreatePolicy(
    const std::u16string& policy_name,
    const std::optional<bindings::TrustedTypePolicyOptions>& policy_options,
    bindings::ExceptionState& exception_state) {
  v8::Isolate* const isolate = exception_state.GetIsolate();
  // Blink's factory is its window's or worker's ExecutionContextClient, which
  // has none once that context is destroyed, as a removed frame's window is,
  // whichever realm reached it.
  if (!owner_ || !owner_->HasContext()) {
    exception_state.ThrowDOMException("InvalidStateError",
                                      "The document is detached.");
    return nullptr;
  }
  // TT requires two validity checks: One against the CSP, and one for the
  // default policy. Use |disallowed| (and |violation_details|) to aggregate
  // these, so we can have unified error handling.
  //
  // Spec ref:
  // https://www.w3.org/TR/2022/WD-trusted-types-20220927/#create-trusted-type-policy-algorithm,
  // steps 2 + 3
  bool disallowed = false;
  ContentSecurityPolicy::AllowTrustedTypePolicyDetails violation_details =
      ContentSecurityPolicy::AllowTrustedTypePolicyDetails::kAllowed;
  if (ContentSecurityPolicy* const csp = owner_->GetContentSecurityPolicy()) {
    disallowed = !csp->AllowTrustedTypePolicy(
        policy_name, policy_names_.contains(policy_name), violation_details);
  }
  if (!disallowed && policy_name == u"default" && default_policy_) {
    disallowed = true;
    violation_details = ContentSecurityPolicy::AllowTrustedTypePolicyDetails::
        kDisallowedDuplicateName;
  }
  if (disallowed) {
    // For a better error message, we'd like to disambiguate between
    // "disallowed" and "disallowed because of a duplicate name".
    const std::string name = base::UTF16ToUTF8(policy_name);
    exception_state.ThrowTypeError(
        violation_details ==
                ContentSecurityPolicy::AllowTrustedTypePolicyDetails::
                    kDisallowedDuplicateName
            ? base::StrCat({"Policy with name \"", name, "\" already exists."})
            : base::StrCat({"Policy \"", name, "\" disallowed."}));
    return nullptr;
  }
  auto* const policy = bindings::MakeGarbageCollected<TrustedTypePolicy>(
      isolate, policy_name,
      policy_options.value_or(bindings::TrustedTypePolicyOptions()));
  if (policy_name == u"default") {
    default_policy_ = policy;
  }
  policy_names_.insert(policy_name);
  return policy;
}

TrustedHTML* TrustedTypePolicyFactory::EmptyHTML() {
  if (!empty_html_) {
    empty_html_ = bindings::MakeGarbageCollected<TrustedHTML>(u"");
  }
  return empty_html_.Get();
}

TrustedScript* TrustedTypePolicyFactory::EmptyScript() {
  if (!empty_script_) {
    empty_script_ = bindings::MakeGarbageCollected<TrustedScript>(u"");
  }
  return empty_script_.Get();
}

std::optional<std::u16string> TrustedTypePolicyFactory::GetPropertyType(
    const std::u16string& tag_name,
    const std::u16string& property,
    const std::optional<std::u16string>& element_ns) const {
  // FindEntryInAttributeTypeVector() of the property table: the element in
  // lower case, the property as it is, an empty or null namespace HTML's, and
  // "*" any element of any namespace.
  const std::u16string element = base::ToLowerASCII(tag_name);
  const std::u16string_view element_namespace =
      element_ns.value_or(u"").empty() ? html_names::kXhtmlNamespace
                                       : std::u16string_view(*element_ns);
  for (const PropertyType& entry : kPropertyTypes) {
    const bool element_matches =
        entry.element == u"*" || (entry.element == element &&
                                  entry.element_namespace == element_namespace);
    if (element_matches && entry.property == property) {
      return std::u16string(entry.type);
    }
  }
  return std::nullopt;
}

v8::Local<v8::Value> TrustedTypePolicyFactory::GetTypeMapping(
    const std::optional<std::u16string>& ns) const {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  if (ns && !ns->empty()) {
    return v8::Null(isolate);
  }
  const v8::Local<v8::Context> context = isolate->GetCurrentContext();
  const v8::Local<v8::Object> top = v8::Object::New(isolate);
  // EnsureAttributeAndPropertiesDict() and PopulateTypeMapping(): each entry
  // in order, under its element's local name, whatever its namespace, and "*"
  // for any element, through ordinary Has(), Get() and Set(). Where one
  // throws, false, with the exception for the caller.
  const auto add = [&](std::u16string_view element, const char* kind,
                       std::u16string_view name, const char16_t* type) {
    const v8::Local<v8::String> element_key =
        bindings::ToV8String(isolate, element);
    const v8::Local<v8::String> kind_key =
        bindings::ToV8StringFromUtf8(isolate, kind);
    const auto get_object = [&](v8::Local<v8::Object> holder,
                                v8::Local<v8::String> key,
                                v8::Local<v8::Object>* result) {
      v8::Local<v8::Value> value;
      return holder->Get(context, key).ToLocal(&value) &&
             value->ToObject(context).ToLocal(result);
    };
    const auto ensure = [&](v8::Local<v8::Object> holder,
                            v8::Local<v8::String> key) {
      bool has = false;
      return holder->Has(context, key).To(&has) &&
             (has ||
              !holder->Set(context, key, v8::Object::New(isolate)).IsNothing());
    };
    // EnsureAttributeAndPropertiesDict(), then PopulateTypeMapping(), which
    // reads the element's object again.
    v8::Local<v8::Object> middle;
    v8::Local<v8::Object> again;
    v8::Local<v8::Object> bottom;
    return ensure(top, element_key) && get_object(top, element_key, &middle) &&
           ensure(middle, kind_key) && get_object(top, element_key, &again) &&
           get_object(again, kind_key, &bottom) &&
           !bottom
                ->Set(context, bindings::ToV8String(isolate, name),
                      bindings::ToV8String(isolate, type))
                .IsNothing();
  };
  for (const AttributeType& entry : kAttributeTypes) {
    if (!add(entry.element, "attributes", entry.attribute, entry.type)) {
      return {};
    }
  }
  for (const std::u16string_view name : kEventHandlers) {
    if (!add(u"*", "attributes", name, kTrustedScript)) {
      return {};
    }
  }
  for (const PropertyType& entry : kPropertyTypes) {
    if (!add(entry.element, "properties", entry.property, entry.type)) {
      return {};
    }
  }
  return top;
}

bool TrustedTypePolicyFactory::IsHTML(
    v8::Local<v8::Value> checked_object) const {
  return IsInstance(checked_object, bindings::V8TrustedHTML::kWrapperTypeInfo);
}

bool TrustedTypePolicyFactory::IsScript(
    v8::Local<v8::Value> checked_object) const {
  return IsInstance(checked_object,
                    bindings::V8TrustedScript::kWrapperTypeInfo);
}

bool TrustedTypePolicyFactory::IsScriptURL(
    v8::Local<v8::Value> checked_object) const {
  return IsInstance(checked_object,
                    bindings::V8TrustedScriptURL::kWrapperTypeInfo);
}

// static
bool TrustedTypePolicyFactory::IsEventHandlerAttributeName(
    std::u16string_view name) {
  return std::ranges::binary_search(kEventHandlers, name);
}

std::optional<std::u16string> TrustedTypePolicyFactory::GetAttributeType(
    const std::u16string& tag_name,
    const std::u16string& attribute,
    const std::optional<std::u16string>& element_ns,
    const std::optional<std::u16string>& attr_ns) const {
  // FindEntryInAttributeTypeVector(): names compare in lower case, an empty
  // or null element namespace is HTML's, and an empty or null attribute
  // namespace is none.
  const std::u16string element = base::ToLowerASCII(tag_name);
  const std::u16string name = base::ToLowerASCII(attribute);
  const std::u16string_view element_namespace =
      element_ns.value_or(u"").empty() ? html_names::kXhtmlNamespace
                                       : std::u16string_view(*element_ns);
  const std::u16string_view attribute_namespace =
      attr_ns ? std::u16string_view(*attr_ns) : std::u16string_view();
  for (const AttributeType& entry : kAttributeTypes) {
    if (entry.element == element &&
        entry.element_namespace == element_namespace &&
        entry.attribute == name &&
        entry.attribute_namespace == attribute_namespace) {
      return std::u16string(entry.type);
    }
  }
  // An event handler matches any element of the HTML, SVG and MathML
  // namespaces, with no attribute namespace.
  const bool any_element = element_namespace == html_names::kXhtmlNamespace ||
                           element_namespace == html_names::kSvgNamespace ||
                           element_namespace == html_names::kMathMlNamespace;
  if (any_element && attribute_namespace.empty() &&
      std::ranges::binary_search(kEventHandlers, std::u16string_view(name))) {
    return std::u16string(kTrustedScript);
  }
  return std::nullopt;
}

}  // namespace mitto
