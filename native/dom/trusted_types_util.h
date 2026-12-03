// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Trusted Types' checks of the sinks of HTML, scripts and script URLs, the
// attributes among them, as Blink's trusted_types_util makes them: once a
// policy of the document or worker requires Trusted Types for scripts, a
// string that reaches a sink goes through the page's default policy, whose
// createHTML(), createScript() or createScriptURL() gives what the sink takes,
// and fails the assignment if there is none or it gives null; the options of
// an HTML-setting method that ask for what a page has to vet go through its
// createParserOptions(). A failure reports a violation of each policy that
// requires Trusted Types (ContentSecurityPolicy::
// AllowTrustedTypeAssignmentFailure()) and throws Blink's TypeError unless
// each is report-only. A trusted type of the sink's type passes as its data.
//
// Upstream: third_party/blink/renderer/core/trustedtypes/trusted_types_util.h
// Upstream: third_party/blink/renderer/core/trustedtypes/trusted_types_util.cc

#ifndef MITTO_DOM_TRUSTED_TYPES_UTIL_H_
#define MITTO_DOM_TRUSTED_TYPES_UTIL_H_

#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "mitto/bindings/trusted_string.h"
#include "v8/include/v8-forward.h"
#include "v8/include/v8-local-handle.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class Document;
class Element;
class ExecutionContext;
struct HtmlSettingOptions;
struct QualifiedName;

// The execution context whose policies the sinks of `document` follow, as
// Blink's GetExecutionContext() gives it: the window that shows the document,
// none once that window has lost its context or shows another, as Blink's
// Document::Shutdown() leaves it, or for a document of no window, the window
// that made it.
ExecutionContext* TrustedTypesContextOf(Document& document);

// Whether a policy of `context` requires Trusted Types for scripts.
bool RequireTrustedTypesCheck(ExecutionContext* context);

// What the sink `property_name` of `interface_name`, such as Element's
// innerHTML, takes for `html`: `html` itself while no policy requires Trusted
// Types, or else what the default policy's createHTML() gives for it, which
// goes to `compliant`. Empty, with `exception_state` holding the error, once
// the assignment failed or the policy threw.
const std::u16string& TrustedTypesCheckForHTML(
    const std::u16string& html,
    ExecutionContext* context,
    std::string_view interface_name,
    std::string_view property_name,
    std::u16string& compliant,
    bindings::ExceptionState& exception_state);
// The same for a sink's value, whose TrustedHTML passes as its data.
const std::u16string& TrustedTypesCheckForHTML(
    const bindings::TrustedString& html,
    ExecutionContext* context,
    std::string_view interface_name,
    std::string_view property_name,
    std::u16string& compliant,
    bindings::ExceptionState& exception_state);

// The same for the sinks of scripts and of script URLs, whose strings go to the
// default policy's createScript() and createScriptURL().
const std::u16string& TrustedTypesCheckForScript(
    const std::u16string& script,
    ExecutionContext* context,
    std::string_view interface_name,
    std::string_view property_name,
    std::u16string& compliant,
    bindings::ExceptionState& exception_state);
const std::u16string& TrustedTypesCheckForScriptURL(
    const std::u16string& script_url,
    ExecutionContext* context,
    std::string_view interface_name,
    std::string_view property_name,
    std::u16string& compliant,
    bindings::ExceptionState& exception_state);

// Blink's TrustedTypesCheckFor(): what a sink of the trusted type `type`, such
// as an attribute, takes for `value`: its data if it is of that type or the
// sink takes none, or else what the type's check gives for its string, a
// trusted type of another kind as its data.
const std::u16string& TrustedTypesCheckFor(
    bindings::TrustedString::Type type,
    const bindings::TrustedString& value,
    ExecutionContext* context,
    std::string_view interface_name,
    std::string_view property_name,
    std::u16string& compliant,
    bindings::ExceptionState& exception_state);

// The trusted type that the attribute `name` of `element` takes, none for
// most, and the interface whose sink it is, as Blink's
// GetTrustedTypeDataForAttribute() gives them, the sink being named after the
// attribute's local name.
struct AttributeTrustedType {
  bindings::TrustedString::Type type = bindings::TrustedString::Type::kNone;
  std::string_view interface_name = "Element";
};
AttributeTrustedType TrustedTypeOfAttribute(const Element& element,
                                            const QualifiedName& name);

// Blink's Element::TrustedTypesCheckForAttribute(): what the attribute `name`
// of `element` takes for `value`, as TrustedTypesCheckFor() gives it for the
// trusted type of Blink's GetTrustedTypeDataForAttribute(): a TrustedScript
// for an event handler's content attribute of no namespace on an element of
// HTML, SVG or MathML, the sink of Element named after the attribute, and for
// a script's src, an embed's src, an object's data and codebase, an SVG
// script's href or xlink:href and an iframe's srcdoc the type of that sink of
// the element's interface; none for any other attribute, whose value passes.
// A check that runs the default policy may change the element's attributes.
const std::u16string& TrustedTypesCheckForAttribute(
    Element& element,
    const QualifiedName& name,
    const bindings::TrustedString& value,
    std::u16string& compliant,
    bindings::ExceptionState& exception_state);
// The same for an attribute whose TrustedTypeOfAttribute() is `data`.
const std::u16string& TrustedTypesCheckForAttribute(
    Element& element,
    const QualifiedName& name,
    const AttributeTrustedType& data,
    const bindings::TrustedString& value,
    std::u16string& compliant,
    bindings::ExceptionState& exception_state);

// Blink's GetStringForScriptExecution(): the text that a script element of
// `element_name`, such as "HTMLScriptElement", runs once something other than
// its parser and its setters of a TrustedScript changed it, which goes
// through the default policy's createScript() as the sink "text"; nothing,
// with Blink's console error, once that failed, and the script does not run.
std::optional<std::u16string> GetStringForScriptExecution(
    const std::u16string& script,
    std::string_view element_name,
    ExecutionContext* context);

// Blink's TrustedTypesCheckForJavascriptURLinNavigation(): the script of a
// javascript: URL, after its scheme, that a navigation runs, which goes
// through the default policy's createScript() as "Location href" and has to
// make a valid URL again; nothing once that failed, and nothing runs.
std::optional<std::u16string> TrustedTypesCheckForJavascriptURLinNavigation(
    const std::u16string& javascript_url,
    ExecutionContext* context);

// Blink's TrustedTypesCodeGenerationCheck(), which the code generation
// callback runs for what eval() and Function() compile: whether it may, and
// the source it compiles, none for an object that is neither a string nor a
// TrustedScript, which goes back as it is. A string goes through the default
// policy's createScript() as "eval", or "Function" for the Function
// constructor's source; a policy that changes it, or any error, blocks the
// compilation, and the error goes nowhere.
std::pair<bool, v8::MaybeLocal<v8::String>> TrustedTypesCodeGenerationCheck(
    v8::Local<v8::Context> context,
    v8::Local<v8::Value> source);

// The check of an HTML-setting method that takes parser options, such as
// setHTMLUnsafe(): outside an XML document, `resolved_options` that no policy
// vetted go through the default policy's createParserOptions() first, failing
// only if they ask for it, and become what it gave; then a TrustedHTML, or any
// markup with vetted options, passes as it is, and other markup goes through
// TrustedTypesCheckForHTML(). Empty once it threw.
const std::u16string& TrustedTypesCheckForFragment(
    const bindings::TrustedString& html,
    HtmlSettingOptions& resolved_options,
    ExecutionContext* context,
    std::string_view interface_name,
    std::string_view property_name,
    bool is_xml_document,
    std::u16string& compliant,
    bindings::ExceptionState& exception_state);

// The same for innerHTML and outerHTML, whose default options, which
// `resolved_options` becomes, the default policy may vet too.
const std::u16string& TrustedTypesCheckForLegacyFragment(
    const bindings::TrustedString& html,
    HtmlSettingOptions& resolved_options,
    ExecutionContext* context,
    std::string_view interface_name,
    std::string_view property_name,
    bool is_xml_document,
    std::u16string& compliant,
    bindings::ExceptionState& exception_state);

// The check of a streaming HTML-setting method, such as streamHTMLUnsafe(),
// whose chunks are no sink: its options go through the default policy's
// createParserOptions(), which has to exist once a policy requires Trusted
// Types, unless a policy vetted them. Nothing once it threw.
std::optional<HtmlSettingOptions> TrustedTypesCheckForStreaming(
    HtmlSettingOptions options,
    ExecutionContext* context,
    std::string_view interface_name,
    std::string_view property_name,
    bindings::ExceptionState& exception_state);

}  // namespace mitto

#endif  // MITTO_DOM_TRUSTED_TYPES_UTIL_H_
