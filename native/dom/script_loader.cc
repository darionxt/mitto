// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008 Apple Inc. All rights
// reserved.
// Copyright (C) 2008 Nikolas Zimmermann <zimmermann@kde.org>
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.
//
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/script_loader.h"

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/check.h"
#include "base/functional/bind.h"
#include "base/notreached.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/classic_pending_script.h"
#include "mitto/dom/content_security_policy.h"
#include "mitto/dom/document.h"
#include "mitto/dom/document_script_runner.h"
#include "mitto/dom/document_write_intervention.h"
#include "mitto/dom/fetcher.h"
#include "mitto/dom/html_script_element.h"
#include "mitto/dom/modulator.h"
#include "mitto/dom/module_pending_script.h"
#include "mitto/dom/module_script.h"
#include "mitto/dom/pending_import_map.h"
#include "mitto/dom/render_blocking_resource_manager.h"
#include "mitto/dom/resource_fetcher.h"
#include "mitto/dom/script_element_base.h"
#include "mitto/dom/script_fetch_options.h"
#include "mitto/dom/subresource_integrity.h"
#include "mitto/dom/trusted_types_util.h"
#include "mitto/dom/window.h"
#include "mitto/dom/window_tasks.h"
#include "mitto/encoding/text_encoding_registry.h"
#include "third_party/icu/source/common/unicode/uchar.h"
#include "url/gurl.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {
namespace {

// Blink's IsSpaceOrNewline(): ASCII whitespace with the vertical tab, and
// beyond ASCII each character whose bidirectional class is white space, such
// as U+1680 and U+3000.
bool IsSpaceOrNewline(char16_t c) {
  return c <= 0x7F ? c == u' ' || (c >= u'\t' && c <= u'\r')
                   : u_charDirection(c) == U_WHITE_SPACE_NEUTRAL;
}

// Blink's String::StripWhiteSpace().
std::u16string StripWhiteSpace(std::u16string_view text) {
  size_t start = 0;
  size_t end = text.size();
  while (start < end && IsSpaceOrNewline(text[start])) {
    ++start;
  }
  while (end > start && IsSpaceOrNewline(text[end - 1])) {
    --end;
  }
  return std::u16string(text.substr(start, end - start));
}

// StripLeadingAndTrailingHtmlSpaces(): the HTML Standard's ASCII whitespace.
std::u16string StripHtmlSpaces(std::u16string_view text) {
  return std::u16string(base::TrimString(text, u" \t\n\f\r", base::TRIM_ALL));
}

// MIMETypeRegistry::IsSupportedJavaScriptMIMEType(), which ignores case.
bool IsSupportedJavaScriptMimeType(std::u16string_view mime_type) {
  static constexpr std::u16string_view kJavaScriptMimeTypes[] = {
      u"application/ecmascript",
      u"application/javascript",
      u"application/x-ecmascript",
      u"application/x-javascript",
      u"text/ecmascript",
      u"text/javascript",
      u"text/javascript1.0",
      u"text/javascript1.1",
      u"text/javascript1.2",
      u"text/javascript1.3",
      u"text/javascript1.4",
      u"text/javascript1.5",
      u"text/jscript",
      u"text/livescript",
      u"text/x-ecmascript",
      u"text/x-javascript",
  };
  for (const std::u16string_view javascript : kJavaScriptMimeTypes) {
    if (base::EqualsCaseInsensitiveASCII(mime_type, javascript)) {
      return true;
    }
  }
  return false;
}

// IsValidClassicScriptTypeAndLanguage(): steps 8 and 9 of prepare the script
// element.
bool IsValidClassicScriptTypeAndLanguage(
    const std::optional<std::u16string>& type,
    const std::optional<std::u16string>& language) {
  if (!type) {
    if (!language || language->empty()) {
      return true;
    }
    return IsSupportedJavaScriptMimeType(u"text/" + *language);
  }
  if (type->empty()) {
    return true;
  }
  return IsSupportedJavaScriptMimeType(StripWhiteSpace(*type));
}

bool TypeIs(const std::optional<std::u16string>& type,
            std::u16string_view name) {
  return type && base::EqualsCaseInsensitiveASCII(*type, name);
}

// Queues an element task on the DOM manipulation task source to fire error
// at `element`.
void QueueErrorEvent(ScriptElementBase& element) {
  Window* const window = element.AsElement().GetDocument().DefaultView();
  WindowTasks* const tasks = window ? window->GetTasks() : nullptr;
  if (!tasks) {
    return;
  }
  tasks->PostTask(TaskType::kDOMManipulation,
                  base::BindOnce(
                      [](const cppgc::Persistent<Element>& element) {
                        ToScriptElement(*element)->DispatchErrorEvent();
                      },
                      cppgc::Persistent<Element>(&element.AsElement())));
}

// Steps 18, 25 and 26's request of a classic script: the mode and credentials
// mode that its crossorigin attribute asks for, its referrerpolicy, and the
// priority that Blink gives it, which a lazy one starts low at, as an async,
// deferred or script-inserted one is, and which its fetchpriority and its
// blocking rendering move.
// Upstream: third_party/blink/renderer/core/script/script_loader.cc
// Upstream: third_party/blink/renderer/core/html/cross_origin_attribute.cc
FetchParameters ClassicScriptParams(ScriptElementBase& element,
                                    const GURL& url,
                                    bool parser_inserted,
                                    bool render_blocking) {
  FetchParameters params;
  params.url = url;
  params.type = ResourceType::kScript;
  if (const std::optional<std::u16string> cross_origin =
          element.CrossOriginAttributeValue()) {
    params.mode = FetchMode::kCors;
    params.credentials =
        base::EqualsCaseInsensitiveASCII(*cross_origin, u"use-credentials")
            ? FetchCredentialsMode::kInclude
            : FetchCredentialsMode::kSameOrigin;
  }
  params.referrer_policy = FetchReferrerPolicyFromString(
      element.ReferrerPolicyAttributeValue().value_or(u""));
  params.lazy = !parser_inserted || element.AsyncAttributeValue() ||
                element.DeferAttributeValue();
  params.priority_hint = FetchPriorityHintFromAttribute(
      element.FetchPriorityAttributeValue().value_or(u""));
  params.render_blocking = render_blocking;
  return params;
}

// ModuleScriptCredentialsMode(): the credentials mode of step 22, which the
// crossorigin attribute gives a module script and its imports.
FetchCredentialsMode ModuleScriptCredentialsMode(
    const std::optional<std::u16string>& cross_origin) {
  return cross_origin && base::EqualsCaseInsensitiveASCII(*cross_origin,
                                                          u"use-credentials")
             ? FetchCredentialsMode::kInclude
             : FetchCredentialsMode::kSameOrigin;
}

}  // namespace

ScriptLoader::ScriptLoader(ScriptElementBase& element)
    : element_(&element.AsElement()) {}

ScriptElementBase& ScriptLoader::ScriptElement() const {
  return *ToScriptElement(*element_);
}

ScriptLoader::~ScriptLoader() = default;

void ScriptLoader::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(element_);
  visitor->Trace(parser_document_);
  visitor->Trace(prepared_pending_script_);
}

// static
ScriptLoader::ScriptTypeAtPrepare ScriptLoader::GetScriptTypeAtPrepare(
    const std::optional<std::u16string>& type,
    const std::optional<std::u16string>& language) {
  if (IsValidClassicScriptTypeAndLanguage(type, language)) {
    return ScriptTypeAtPrepare::kClassic;
  }
  if (TypeIs(type, u"module")) {
    return ScriptTypeAtPrepare::kModule;
  }
  if (TypeIs(type, u"importmap")) {
    return ScriptTypeAtPrepare::kImportMap;
  }
  if (TypeIs(type, u"speculationrules")) {
    return ScriptTypeAtPrepare::kSpeculationRules;
  }
  if (TypeIs(type, u"webbundle")) {
    return ScriptTypeAtPrepare::kWebBundle;
  }
  return ScriptTypeAtPrepare::kInvalid;
}

void ScriptLoader::SetCreatedByParser(Document& document) {
  parser_inserted_ = true;
  parser_document_ = &document;
  force_async_ = false;
}

void ScriptLoader::DidNotifySubtreeInsertionsToDocument() {
  if (!parser_inserted_) {
    PrepareScript(ParserBlockingInlineOption::kDeny);
  }
}

void ScriptLoader::ChildrenChanged(bool child_insertion) {
  if (child_insertion && !parser_inserted_ && element_->IsConnected()) {
    PrepareScript(ParserBlockingInlineOption::kDeny);
  }
}

void ScriptLoader::HandleSourceAttribute(const std::u16string& source) {
  if (!parser_inserted_ && element_->IsConnected() && !source.empty()) {
    PrepareScript(ParserBlockingInlineOption::kDeny);
  }
}

bool ScriptLoader::IsScriptForEventSupported() const {
  const std::optional<std::u16string> event =
      ScriptElement().EventAttributeValue();
  const std::optional<std::u16string> for_attribute =
      ScriptElement().ForAttributeValue();
  if (script_type_ != ScriptTypeAtPrepare::kClassic || !event ||
      !for_attribute) {
    return true;
  }
  if (!base::EqualsCaseInsensitiveASCII(StripWhiteSpace(*for_attribute),
                                        u"window")) {
    return false;
  }
  const std::u16string stripped_event = StripWhiteSpace(*event);
  return base::EqualsCaseInsensitiveASCII(stripped_event, u"onload") ||
         base::EqualsCaseInsensitiveASCII(stripped_event, u"onload()");
}

void ScriptLoader::SetAlreadyStarted() {
  already_started_ = true;
  ScriptElement().ReleaseScriptText();
}

std::optional<std::u16string> ScriptLoader::GetScriptText() const {
  // Step 3 of
  // https://w3c.github.io/trusted-types/dist/spec/#abstract-opdef-prepare-the-script-url-and-text
  // called from § 4.1.3.3, step 4 of
  // https://w3c.github.io/trusted-types/dist/spec/#slot-value-verification
  std::u16string child_text_content = element_->ChildTextContent();
  if (ScriptElement().ChildTextIsScriptText(child_text_content)) {
    return child_text_content;
  }
  return GetStringForScriptExecution(
      child_text_content, ScriptElement().InterfaceName(),
      TrustedTypesContextOf(element_->GetDocument()));
}

PendingScript* ScriptLoader::PrepareScript(ParserBlockingInlineOption option) {
  // Step 1.
  if (already_started_) {
    return nullptr;
  }
  // Steps 2 to 4.
  const bool was_parser_inserted = parser_inserted_;
  parser_inserted_ = false;
  if (was_parser_inserted && !ScriptElement().AsyncAttributeValue()) {
    force_async_ = true;
  }
  // Steps 5 to 7.
  //
  // Trusted Types additionally requires:
  // https://w3c.github.io/trusted-types/dist/spec/#slot-value-verification
  // - Step 4: Execute the Prepare the script URL and text algorithm upon the
  //     script element. If that algorithm threw an error, then return. The
  //     script is not executed.
  // - Step 5: Let source text be the element's [[ScriptText]] internal slot
  //     value.
  const std::u16string source_text = GetScriptText().value_or(u"");
  const std::optional<std::u16string> src =
      ScriptElement().SourceAttributeValue();
  if (!src && source_text.empty()) {
    return nullptr;
  }
  if (!element_->IsConnected()) {
    return nullptr;
  }
  Document& element_document = element_->GetDocument();
  Window* const context_window = element_document.DefaultView();
  // Steps 8 to 11.
  script_type_ =
      GetScriptTypeAtPrepare(ScriptElement().TypeAttributeValue(),
                             ScriptElement().LanguageAttributeValue());
  if (script_type_ == ScriptTypeAtPrepare::kInvalid) {
    return nullptr;
  }
  // Steps 12 and 13.
  if (was_parser_inserted) {
    parser_inserted_ = true;
    force_async_ = false;
  }
  SetAlreadyStarted();
  // Step 15.
  if (parser_inserted_ && parser_document_ != &element_document) {
    return nullptr;
  }
  // Step 16: scripting is disabled for a document without a window, or one
  // that a sandbox withholds scripts from.
  if (!context_window ||
      !context_window->CanExecuteScripts(/*about_to_execute=*/true)) {
    return nullptr;
  }
  // Step 17.
  if (script_type_ == ScriptTypeAtPrepare::kClassic &&
      ScriptElement().NomoduleAttributeValue()) {
    return nullptr;
  }
  // <spec step="18">If el does not have a src content attribute, and the Should
  // element's inline behavior be blocked by Content Security Policy? algorithm
  // returns "Blocked" when given el, "script", and source text, then return.
  // [CSP]</spec>
  //
  // The script's place, which a violation names, resets for a write, as
  // Blink's does. Without policies, which allow everything, the document's URL,
  // which a data: URL's document holds whole, is not copied for each script.
  ContentSecurityPolicy* const csp = context_window->GetContentSecurityPolicy();
  if (!src && !csp->GetParsedPolicies().empty()) {
    ContentSecurityPolicy::ContextLocation location{
        .url = element_document.url(), .line = 1, .column = 1};
    if (!element_document.IsInDocumentWrite()) {
      location.line = ScriptElement().StartLine() + 1;
      location.column = ScriptElement().StartColumn() + 1;
    }
    if (!csp->AllowInline(
            // HTMLScriptElement::AllowInlineScriptForCSP(); an SVG script's
            // is always a script's.
            script_type_ == ScriptTypeAtPrepare::kSpeculationRules &&
                    element_->HasHTMLTagName(u"script")
                ? ContentSecurityPolicy::InlineType::kScriptSpeculationRules
                : ContentSecurityPolicy::InlineType::kScript,
            element_.Get(), source_text,
            ContentSecurityPolicy::IsNonceableElement(*element_)
                ? element_->Nonce()
                : std::u16string(),
            location)) {
      return nullptr;
    }
  }
  // Step 19.
  if (!IsScriptForEventSupported()) {
    return nullptr;
  }
  // Step 24, with Blink's console errors for what the integrity attribute
  // skips.
  IntegrityMetadataSet integrity;
  const std::optional<std::u16string> integrity_attribute =
      ScriptElement().IntegrityAttributeValue();
  if (src) {
    if (integrity_attribute && !integrity_attribute->empty()) {
      std::vector<std::string> messages;
      integrity = ParseIntegrityAttribute(*integrity_attribute, &messages);
      for (std::string& message : messages) {
        context_window->AddConsoleMessage(ConsoleLevel::kError,
                                          std::move(message));
      }
    }
  }
  // Steps 21 and 22: the encoding that the charset attribute names, with no
  // white space trimmed, or else the node document's.
  const std::optional<std::u16string> charset =
      ScriptElement().CharsetAttributeValue();
  std::string encoding = charset ? CanonicalTextEncodingName(*charset) : "";
  if (encoding.empty()) {
    encoding = element_document.Encoding();
  }
  const bool potentially_render_blocking =
      ScriptElement().IsPotentiallyRenderBlocking();
  // Step 29: the script fetch options, which a module script and the
  // import() calls of any script take: the nonce, the integrity metadata,
  // the parser metadata, the module script credentials mode of step 22, the
  // referrer policy and the fetch priority.
  ScriptFetchOptions options;
  // GetNonceForElement(): none for a script that is not nonceable, as the
  // inline check has it.
  if (ContentSecurityPolicy::IsNonceableElement(*element_)) {
    options.nonce = element_->Nonce();
  }
  options.integrity_metadata = integrity;
  options.integrity_attribute = integrity_attribute;
  options.parser_state = parser_inserted_
                             ? ParserDisposition::kParserInserted
                             : ParserDisposition::kNotParserInserted;
  options.credentials_mode =
      ModuleScriptCredentialsMode(ScriptElement().CrossOriginAttributeValue());
  options.referrer_policy = FetchReferrerPolicyFromString(
      ScriptElement().ReferrerPolicyAttributeValue().value_or(u""));
  options.fetch_priority_hint = FetchPriorityHintFromAttribute(
      ScriptElement().FetchPriorityAttributeValue().value_or(u""));
  options.render_blocking = potentially_render_blocking
                                ? RenderBlockingBehavior::kBlocking
                                : RenderBlockingBehavior::kNonBlocking;

  if (src) {
    // Step 31.
    if (script_type_ == ScriptTypeAtPrepare::kImportMap) {
      QueueErrorEvent(ScriptElement());
      return nullptr;
    }
    const std::u16string stripped_src = StripHtmlSpaces(*src);
    if (stripped_src.empty()) {
      QueueErrorEvent(ScriptElement());
      return nullptr;
    }
    is_external_script_ = true;
    const GURL url = element_document.CompleteUrl(stripped_src);
    if (!url.is_valid()) {
      QueueErrorEvent(ScriptElement());
      return nullptr;
    }
    switch (script_type_) {
      case ScriptTypeAtPrepare::kInvalid:
      case ScriptTypeAtPrepare::kImportMap:
        NOTREACHED();
      case ScriptTypeAtPrepare::kSpeculationRules:
        context_window->AddConsoleMessage(
            ConsoleLevel::kError,
            "External speculation rules are not yet supported.");
        QueueErrorEvent(ScriptElement());
        return nullptr;
      case ScriptTypeAtPrepare::kWebBundle:
        context_window->AddConsoleMessage(
            ConsoleLevel::kError, "External webbundle is not yet supported.");
        QueueErrorEvent(ScriptElement());
        return nullptr;
      case ScriptTypeAtPrepare::kModule: {
        // Step 31.7: block rendering on el.
        if (potentially_render_blocking) {
          if (RenderBlockingResourceManager* const manager =
                  element_document.GetRenderBlockingResourceManager()) {
            manager->AddPendingScript(ScriptElement().AsElement());
          }
        }
        // Step 31.11.B: fetch an external module script graph, whose
        // integrity metadata is the import map's for the URL without an
        // integrity attribute.
        Modulator* const modulator = context_window->GetModulator();
        if (!integrity_attribute) {
          options.integrity_metadata = modulator->GetIntegrityMetadata(url);
          options.integrity_attribute =
              modulator->GetIntegrityMetadataString(url);
        }
        auto* const module_tree_client =
            bindings::MakeGarbageCollected<ModulePendingScriptTreeClient>();
        modulator->FetchTree(url, ModuleType::kJavaScriptOrWasm, options,
                             module_tree_client);
        prepared_pending_script_ =
            bindings::MakeGarbageCollected<ModulePendingScript>(
                ScriptElement(), *module_tree_client, is_external_script_);
        break;
      }
      case ScriptTypeAtPrepare::kClassic:
        // Step 31.7: block rendering on el, which Blink does ahead of the
        // steps of each type.
        if (potentially_render_blocking) {
          if (RenderBlockingResourceManager* const manager =
                  element_document.GetRenderBlockingResourceManager()) {
            manager->AddPendingScript(ScriptElement().AsElement());
          }
        }
        // Chrome's intervention against a script of another site that
        // blocks the parser and that document.write() inserted.
        MaybeDisallowFetchForDocWrittenScript(
            url,
            !parser_inserted_ || ScriptElement().AsyncAttributeValue() ||
                ScriptElement().DeferAttributeValue(),
            element_document);
        FetchParameters params =
            ClassicScriptParams(ScriptElement(), url, parser_inserted_,
                                potentially_render_blocking);
        params.integrity = std::move(integrity);
        params.charset = std::move(encoding);
        // ScriptResource::Fetch(): the options' nonce and parser metadata,
        // which the document's policies take.
        params.nonce = options.nonce;
        params.parser_disposition = options.parser_state;
        prepared_pending_script_ =
            ClassicPendingScript::Fetch(ScriptElement(), params, options);
        break;
    }
  } else {
    // Step 32: the base URL is the document's base URL. DevTools names an
    // inline script that the parser inserted after its document, with its
    // errors counted from where its text starts, and one that the DOM
    // inserted, or that document.write() wrote, after nothing, from its
    // start, as Blink resets the position in a write.
    const GURL base_url = element_document.BaseUrl();
    const bool named =
        parser_inserted_ && !element_document.IsInDocumentWrite();
    GURL source_url = named ? GURL(element_document.UrlForBinding()) : GURL();
    const int start_line = named ? ScriptElement().StartLine() : 0;
    const int start_column = named ? ScriptElement().StartColumn() : 0;
    switch (script_type_) {
      case ScriptTypeAtPrepare::kInvalid:
        NOTREACHED();
      case ScriptTypeAtPrepare::kImportMap:
        // Step 32.2.C: an import map parse result, registered at once, as
        // Blink has only inline import maps.
        PendingImportMap::CreateInline(ScriptElement(), source_text, base_url)
            ->RegisterImportMap();
        return nullptr;
      case ScriptTypeAtPrepare::kWebBundle:
      case ScriptTypeAtPrepare::kSpeculationRules:
        // Web bundles and speculation rules are Known Gaps.
        return nullptr;
      case ScriptTypeAtPrepare::kClassic:
        prepared_pending_script_ = ClassicPendingScript::CreateInline(
            ScriptElement(), source_text, std::move(source_url), base_url,
            options, start_line, start_column);
        break;
      case ScriptTypeAtPrepare::kModule: {
        // Step 32.2.B: fetch an inline module script graph. DevTools gets
        // its source URL without a fragment.
        GURL::Replacements no_fragment;
        no_fragment.ClearRef();
        ModuleScriptCreationParams params;
        params.source_url = source_url.ReplaceComponents(no_fragment);
        params.base_url = base_url;
        params.module_type = ResolvedModuleType::kJavaScript;
        params.source_text = source_text;
        Modulator* const modulator = context_window->GetModulator();
        ModuleScript* const module_script = JSModuleScript::Create(
            params, modulator, options, start_line, start_column);
        // Step 31.7: block rendering on el.
        if (potentially_render_blocking) {
          if (RenderBlockingResourceManager* const manager =
                  element_document.GetRenderBlockingResourceManager()) {
            manager->AddPendingScript(ScriptElement().AsElement());
          }
        }
        auto* const module_tree_client =
            bindings::MakeGarbageCollected<ModulePendingScriptTreeClient>();
        modulator->FetchDescendantsForInlineScript(module_script,
                                                   module_tree_client);
        prepared_pending_script_ =
            bindings::MakeGarbageCollected<ModulePendingScript>(
                ScriptElement(), *module_tree_client, is_external_script_);
        break;
      }
    }
  }

  const ScriptSchedulingType scheduling_type =
      GetScriptSchedulingTypePerSpec(element_document, option);
  switch (scheduling_type) {
    case ScriptSchedulingType::kAsync:
    case ScriptSchedulingType::kInOrder:
      context_window->GetDocument().GetScriptRunner().QueueScriptForExecution(
          TakePendingScript(scheduling_type));
      return nullptr;
    case ScriptSchedulingType::kDefer:
    case ScriptSchedulingType::kParserBlocking:
    case ScriptSchedulingType::kParserBlockingInline:
      DCHECK(parser_inserted_);
      return TakePendingScript(scheduling_type);
    case ScriptSchedulingType::kImmediate:
      TakePendingScript(ScriptSchedulingType::kImmediate)->ExecuteScriptBlock();
      return nullptr;
    case ScriptSchedulingType::kNotSet:
      NOTREACHED();
  }
}

ScriptSchedulingType ScriptLoader::GetScriptSchedulingTypePerSpec(
    Document& element_document,
    ParserBlockingInlineOption option) const {
  // Step 31 for an external classic script, or a module script.
  if (is_external_script_ || script_type_ == ScriptTypeAtPrepare::kModule) {
    if (ScriptElement().AsyncAttributeValue() || force_async_) {
      return ScriptSchedulingType::kAsync;
    }
    if (!parser_inserted_) {
      return ScriptSchedulingType::kInOrder;
    }
    if (ScriptElement().DeferAttributeValue() ||
        script_type_ == ScriptTypeAtPrepare::kModule) {
      return ScriptSchedulingType::kDefer;
    }
    return ScriptSchedulingType::kParserBlocking;
  }
  // Step 32.
  if (parser_inserted_ && option == ParserBlockingInlineOption::kAllow &&
      !element_document.IsScriptExecutionReady()) {
    return ScriptSchedulingType::kParserBlockingInline;
  }
  return ScriptSchedulingType::kImmediate;
}

PendingScript* ScriptLoader::TakePendingScript(ScriptSchedulingType type) {
  CHECK(prepared_pending_script_);
  PendingScript* const pending_script = prepared_pending_script_.Get();
  prepared_pending_script_ = nullptr;
  pending_script->set_scheduling_type(type);
  return pending_script;
}

}  // namespace mitto
