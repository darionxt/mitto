// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Trusted Types' checks of the sinks of HTML, as Blink's trusted_types_util
// makes them: once a policy of the document or worker requires Trusted Types
// for scripts, a string that reaches a sink goes through the page's default
// policy, whose createHTML() gives what the sink takes, and fails the
// assignment if there is none or it gives null; the options of an
// HTML-setting method that ask for what a page has to vet go through its
// createParserOptions(). A failure reports a violation of each policy that
// requires Trusted Types (ContentSecurityPolicy::
// AllowTrustedTypeAssignmentFailure()) and throws Blink's TypeError unless
// each is report-only. A TrustedHTML passes as its data.
//
// Upstream: third_party/blink/renderer/core/trustedtypes/trusted_types_util.h
// Upstream: third_party/blink/renderer/core/trustedtypes/trusted_types_util.cc

#ifndef MITTO_DOM_TRUSTED_TYPES_UTIL_H_
#define MITTO_DOM_TRUSTED_TYPES_UTIL_H_

#include <optional>
#include <string>
#include <string_view>

namespace mitto {

namespace bindings {
class ExceptionState;
struct TrustedString;
}  // namespace bindings

class Document;
class ExecutionContext;
struct HtmlSettingOptions;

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
