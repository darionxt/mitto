// Copyright 2015 The Chromium Authors
// Copyright 2012 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2006, 2007, 2010, 2011 Apple Inc. All rights reserved.
//           (C) 2007 Graham Dennis (graham.dennis@gmail.com)
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
//
// 1.  Redistributions of source code must retain the above copyright
//     notice, this list of conditions and the following disclaimer.
// 2.  Redistributions in binary form must reproduce the above copyright
//     notice, this list of conditions and the following disclaimer in the
//     documentation and/or other materials provided with the distribution.
// 3.  Neither the name of Apple Computer, Inc. ("Apple") nor the names of
//     its contributors may be used to endorse or promote products derived
//     from this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY APPLE AND ITS CONTRIBUTORS "AS IS" AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
// WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
// DISCLAIMED. IN NO EVENT SHALL APPLE OR ITS CONTRIBUTORS BE LIABLE FOR ANY
// DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
// (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
// LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
// ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
// THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/dom/module_script_loader.h"

#include <memory>
#include <optional>
#include <utility>

#include "base/check.h"
#include "base/memory/raw_ptr.h"
#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "mitto/bindings/per_context_data.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/blob_url_registry.h"
#include "mitto/dom/data_url.h"
#include "mitto/dom/document.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/fetcher.h"
#include "mitto/dom/frame_navigation.h"
#include "mitto/dom/local_scheme_fetch.h"
#include "mitto/dom/mixed_content_checker.h"
#include "mitto/dom/pending_script.h"
#include "mitto/dom/public_url_manager.h"
#include "mitto/dom/resource.h"
#include "mitto/dom/resource_fetcher.h"
#include "mitto/dom/window.h"
#include "mitto/dom/window_task.h"
#include "mitto/dom/worker_global_scope.h"
#include "mitto/dom/worklet_global_scope.h"
#include "mitto/encoding/content_type.h"
#include "mitto/encoding/text_resource_decoder.h"
#include "mitto/header_rules.h"
#include "mitto/ip_address_space.h"
#include "mitto/url_user_info.h"
#include "url/origin.h"
#include "url/scheme_host_port.h"
#include "url/url_constants.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"

namespace mitto {
namespace {

// MIMETypeRegistry::IsSupportedJavaScriptMIMEType(), for a MIME type that is
// already in lower case.
bool IsSupportedJavaScriptMimeType(std::string_view mime_type) {
  static constexpr std::string_view kJavaScriptMimeTypes[] = {
      "application/ecmascript",
      "application/javascript",
      "application/x-ecmascript",
      "application/x-javascript",
      "text/ecmascript",
      "text/javascript",
      "text/javascript1.0",
      "text/javascript1.1",
      "text/javascript1.2",
      "text/javascript1.3",
      "text/javascript1.4",
      "text/javascript1.5",
      "text/jscript",
      "text/livescript",
      "text/x-ecmascript",
      "text/x-javascript",
  };
  for (const std::string_view javascript : kJavaScriptMimeTypes) {
    if (mime_type == javascript) {
      return true;
    }
  }
  return false;
}

// IsJSONMimeType(), for a MIME type in lower case without parameters, as
// net::MatchesMimeType() takes its patterns: application/json, text/json, or
// a type and subtype that are both tokens, whose subtype ends in +json.
// Upstream: third_party/blink/common/mime_util/mime_util.cc
// Upstream: net/base/mime_util.cc
bool IsJsonMimeType(std::string_view mime_type) {
  if (mime_type == "application/json" || mime_type == "text/json") {
    return true;
  }
  const size_t slash = mime_type.find('/');
  return slash != std::string_view::npos &&
         IsHttpToken(mime_type.substr(0, slash)) &&
         IsHttpToken(mime_type.substr(slash + 1)) &&
         mime_type.ends_with("+json");
}

// The destination that a module of `type` is fetched as: the fetch
// destination from module type, as kFetchDestinationJsonCssModules has it,
// and for a JavaScript module its graph's, `destination`.
FetchDestination DestinationOf(ModuleType type, FetchDestination destination) {
  switch (type) {
    case ModuleType::kJSON:
      return FetchDestination::kJson;
    case ModuleType::kCSS:
      return FetchDestination::kStyle;
    case ModuleType::kText:
      return FetchDestination::kText;
    case ModuleType::kJavaScriptOrWasm:
    case ModuleType::kInvalid:
      return destination;
  }
}

}  // namespace

// Upstream: third_party/blink/renderer/core/loader/modulescript/module_script_fetcher.cc
std::optional<ResolvedModuleType> ResolveFetchedModuleType(
    const std::string& headers,
    ModuleType expected,
    std::string* message) {
  // The type that the response says, which no sniffing rewrites.
  const std::string mime_type = HttpContentType(headers);
  if (expected == ModuleType::kJavaScriptOrWasm &&
      IsSupportedJavaScriptMimeType(mime_type)) {
    return ResolvedModuleType::kJavaScript;
  }
  if (expected == ModuleType::kJSON && IsJsonMimeType(mime_type)) {
    return ResolvedModuleType::kJSON;
  }
  if (expected == ModuleType::kCSS && mime_type == "text/css") {
    return ResolvedModuleType::kCSS;
  }
  if (expected == ModuleType::kText) {
    return ResolvedModuleType::kText;
  }
  *message = base::StrCat(
      {"Failed to load module script: Expected a ",
       ModuleScriptCreationParams::ModuleTypeToString(expected),
       " module script but the server responded with a MIME type of \"",
       HeaderBytesToUtf8(mime_type),
       "\". Strict MIME type checking is enforced for module scripts per HTML "
       "spec."});
  return std::nullopt;
}

// What a module's fetch hears, which keeps the loader until the fetch ends,
// and fails it as a worker's ResourceLoader does.
// Upstream: third_party/blink/renderer/platform/loader/fetch/resource_loader.cc
class ModuleScriptLoader::FetchClient final : public mitto::FetchClient {
 public:
  explicit FetchClient(ModuleScriptLoader& loader) : loader_(&loader) {}

  FetchClient(const FetchClient&) = delete;
  FetchClient& operator=(const FetchClient&) = delete;

  ~FetchClient() override = default;

  // FetchClient:
  void OnStarted(FetchController& controller) override {
    controller_ = &controller;
  }
  void OnResponseStarted(const FetchResponseHead& head) override {
    status_ = head.status;
    response_url_ = GURL(head.url);
    headers_ = head.headers;
    opaque_ = head.opaque;
    loader_->has_cors_response_ = head.cors;
    unencoded_digests_ = head.unencoded_digests;
    // ResourceLoader::DidReceiveResponseInternal(): a status of 400 or more
    // fails a script resource as its response comes, which in a worker no
    // background processor holds back, and its entry counts none of the body.
    if (status_ >= 400) {
      controller_->CountNoBodyInEntry();
      Fail();
    }
  }
  void OnResponseBody(std::string bytes) override {
    body_ += bytes;
    controller_->TookBody(bytes.size());
  }
  void OnResponseEnded(int net_error) override {
    // A fetch that failed, or whose status fails a script resource, is not
    // checked.
    IntegrityResult integrity;
    if (net_error == 0 && status_ < 400) {
      integrity = loader_->CheckIntegrity(unencoded_digests_, body_,
                                          WithoutUserInfo(loader_->url_),
                                          opaque_, headers_);
    }
    loader_->NotifyFetchFinished(net_error, status_, response_url_, headers_,
                                 opaque_, std::move(body_),
                                 std::move(integrity));
  }

 private:
  // HandleError(): the request ends, which destroys this once the call to it
  // has returned, if not at once, and the module fails, with none of the body
  // that was still to come.
  void Fail() {
    const cppgc::Persistent<ModuleScriptLoader> loader = loader_;
    const int status = status_;
    const GURL response_url = response_url_;
    const std::string headers = headers_;
    const bool opaque = opaque_;
    controller_->Cancel();
    loader->NotifyFetchFinished(kHttpResponseCodeFailure, status, response_url,
                                headers, opaque, /*body=*/std::string(),
                                IntegrityResult());
  }

  const cppgc::Persistent<ModuleScriptLoader> loader_;
  raw_ptr<FetchController> controller_ = nullptr;
  int status_ = 0;
  GURL response_url_;
  std::string headers_;
  bool opaque_ = false;
  std::vector<IntegrityMetadata> unencoded_digests_;
  std::string body_;
};

// static
ModuleScriptLoader* ModuleScriptLoader::Fetch(
    const ModuleScriptFetchRequest& request,
    ModuleGraphLevel level,
    Modulator& modulator,
    ModuleScriptLoaderClient& client) {
  ModuleScriptLoader* const loader =
      bindings::MakeGarbageCollected<ModuleScriptLoader>(
          modulator, request.options, client);
  loader->FetchInternal(request, level);
  return loader->finished_ ? nullptr : loader;
}

ModuleScriptLoader::ModuleScriptLoader(Modulator& modulator,
                                       const ScriptFetchOptions& options,
                                       ModuleScriptLoaderClient& client)
    : modulator_(&modulator), options_(options), client_(&client) {}

ModuleScriptLoader::~ModuleScriptLoader() = default;

void ModuleScriptLoader::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(modulator_);
  visitor->Trace(client_);
}

void ModuleScriptLoader::FetchInternal(const ModuleScriptFetchRequest& request,
                                       ModuleGraphLevel level) {
  url_ = request.url;
  expected_module_type_ = request.expected_module_type;
  // The root of a module worker's graph is the response that its creator
  // took, as WorkerModuleScriptFetcher hands it over.
  if (request.main_script) {
    const ModuleWorkerMainScript& main_script = *request.main_script;
    NotifyFetchFinished(
        /*net_error=*/0, main_script.status, main_script.url,
        main_script.headers, /*opaque=*/false, main_script.body,
        CheckIntegrity(/*digests=*/{}, main_script.body, main_script.url,
                       /*opaque=*/false, main_script.headers));
    return;
  }
  ExecutionContext* const context = modulator_->GetExecutionContext();
  if (context && context->IsWindow()) {
    FetchThroughDocument(request, *static_cast<Window*>(context));
    return;
  }
  if (context && context->IsWorklet()) {
    FetchThroughResponsesMap(request,
                             *static_cast<WorkletGlobalScope*>(context));
    return;
  }
  // The worker's ResourceFetcher holds it to the policies of its fetch client
  // settings first, a data: or blob: URL too: for a module worker's top-level
  // graph, the outside settings', its creator's, and otherwise the worker's
  // own. One that they refuse fails as the fetcher fails it.
  ContentSecurityPolicy* const csp =
      !context ? nullptr
      : request.destination == FetchDestination::kWorker
          ? static_cast<WorkerGlobalScope*>(context)
                ->OutsideContentSecurityPolicy()
          : context->GetContentSecurityPolicy();
  // The report-only ones first, then upgrade-insecure-requests of the same
  // settings upgrades it, and the enforced ones hold it after CanRequest()
  // has refused a URL that the fetch client settings may not show, before it
  // blocks mixed content, and last a URL that may be dangling markup.
  // Without policies, it copies no URL.
  const bool outside_settings =
      request.destination == FetchDestination::kWorker;
  const ContentSecurityPolicy::RequestContext request_context =
      RequestContextOf(
          DestinationOf(request.expected_module_type, request.destination));
  const RequestCSPOptions csp_options{
      .nonce = options_.nonce,
      .integrity_metadata = &options_.integrity_metadata,
      .parser_disposition = options_.parser_state};
  const bool checks_csp = csp && !csp->GetParsedPolicies().empty();
  GURL url = WithoutUserInfo(request.url);
  if (checks_csp) {
    ExecutionContext::CheckCSPForRequest(csp, request_context, url,
                                         csp_options);
  }
  const bool upgrade_if_insecure =
      context && MixedContentChecker::UpgradeInsecureRequest(
                     *context, request_context, url, outside_settings);
  // Neither the enforced policies nor mixed content hold a URL that the
  // settings may not show, which CanRequest() refuses first.
  const bool displayable =
      context &&
      CanDisplaySubresource(
          outside_settings
              ? static_cast<WorkerGlobalScope*>(context)->OutsideOrigin()
              : context->GetSecurityOrigin(),
          url);
  bool blocked = false;
  if (checks_csp) {
    blocked = displayable && !ExecutionContext::AllowedByEnforcedCSP(
                                 csp, request_context, url, csp_options);
  }
  if (!blocked && displayable) {
    blocked = MixedContentChecker::ShouldBlockFetch(
                  *context, request_context, url, url,
                  ContentSecurityPolicy::ReportingDisposition::kReport,
                  outside_settings) ||
              ExecutionContext::BlocksDanglingMarkup(url);
  }
  // A worker's data: URL is answered in the Page, with no request, as
  // Blink's ResourceFetcher answers one from its static data, and one that
  // does not parse fails as its loader would.
  if (!blocked && request.url.SchemeIs(url::kDataScheme)) {
    std::optional<DataUrlResponse> response = ParseDataUrl(request.url);
    if (!response) {
      Finish(nullptr);
      return;
    }
    const std::string headers =
        base::StrCat({"Content-Type: ", response->content_type, "\n"});
    IntegrityResult integrity =
        CheckIntegrity(/*digests=*/{}, response->body, request.url,
                       /*opaque=*/false, headers);
    NotifyFetchFinished(/*net_error=*/0, /*status=*/200, request.url, headers,
                        /*opaque=*/false, std::move(response->body),
                        std::move(integrity));
    return;
  }
  // A worker's blob: URL is answered from the blob it names, of the origin of
  // the fetch's settings, as the browser's BlobURLLoader answers it, from
  // later tasks: the worker's, or for its top-level graph, which has the
  // destination worker, its creator's, whose outside settings fetch it.
  if (!blocked && request.url.SchemeIsBlob() && context &&
      context->HasContext()) {
    std::optional<BlobUrlRegistry::Entry> entry =
        PublicUrlManager::Resolve(*context, request.url);
    const url::Origin& settings_origin =
        request.destination == FetchDestination::kWorker
            ? static_cast<WorkerGlobalScope*>(context)->OutsideOrigin()
            : context->GetSecurityOrigin();
    LocalSchemeFetch::Answer answer =
        entry && entry->origin.IsSameOriginWith(settings_origin)
            ? LocalSchemeFetch::AnswerBlobUrl(
                  request.url, std::move(entry->blob), "GET", std::nullopt)
            : LocalSchemeFetch::AnswerRefusedBlobUrl();
    LocalSchemeFetch::Start(std::move(answer),
                            std::make_unique<FetchClient>(*this), *context);
    return;
  }
  Fetcher* const fetcher = context ? context->GetFetcher() : nullptr;
  if (!fetcher) {
    Finish(nullptr);
    return;
  }
  // Step 8 to 12: a request of mode cors, with the credentials mode, the
  // referrer policy and the integrity of the options, and the referrer that
  // the caller gives, of the destination of its module type.
  FetchRequestData data;
  data.method = "GET";
  // FetchParameters::SetCrossOriginAccessControl().
  data.url = url.spec();
  data.upgrade_if_insecure = upgrade_if_insecure;
  data.destination =
      DestinationOf(request.expected_module_type, request.destination);
  data.is_module = true;
  data.mode = FetchMode::kCors;
  data.credentials = options_.credentials_mode;
  data.expected_public_keys = ExpectedPublicKeysOf(options_.integrity_metadata);
  // A request whose policy is the empty string goes with that of its fetch
  // client settings: for a module worker's top-level graph, which only has
  // the destination worker, its creator's, as Blink fetches it through the
  // outside settings, and otherwise its context's.
  data.referrer_policy = request.options.referrer_policy;
  if (data.referrer_policy == FetchReferrerPolicy::kDefault) {
    data.referrer_policy =
        request.destination == FetchDestination::kWorker
            ? static_cast<WorkerGlobalScope*>(context)->OutsideReferrerPolicy()
            : context->GetReferrerPolicy();
  }
  data.referrer = ReferrerOf(request, *context, *fetcher);
  // A module script's priority is its destination's whatever its scheduling,
  // which only its fetchpriority moves, as ResourceFetcher holds the lazy
  // load's low priority to classic scripts.
  data.priority = ComputeFetchPriority(
      /*lazy=*/false, options_.fetch_priority_hint,
      options_.render_blocking == RenderBlockingBehavior::kBlocking);
  data.render_blocking =
      options_.render_blocking == RenderBlockingBehavior::kBlocking;
  data.blocked = blocked;
  // What its redirects are held to, as its first URL was.
  data.csp_nonce = options_.nonce;
  data.csp_integrity = options_.integrity_metadata;
  data.csp_parser_disposition = options_.parser_state;
  data.csp_outside_settings = outside_settings;
  fetcher->Fetch(std::move(data), std::make_unique<FetchClient>(*this));
}

void ModuleScriptLoader::FetchThroughDocument(
    const ModuleScriptFetchRequest& request,
    Window& window) {
  // DocumentModuleScriptFetcher::Fetch(): ScriptResource::Fetch() through
  // the document's ResourceFetcher, which answers a data: URL from its
  // static data. A module of a URL, its fragment aside, that the document
  // has fetched while it loads, or that is on its way, takes that resource,
  // whatever its module type, even a classic script's or a link preload's of
  // the same modes and integrity, as Blink's DetermineRevalidationPolicy()
  // uses it. Its response URL, the first request's, is the module script's.
  FetchParameters params;
  params.url = request.url;
  params.type = ResourceType::kScript;
  params.module_destination =
      DestinationOf(request.expected_module_type, request.destination);
  // Step 8 to 12: mode cors, with the credentials mode, the referrer policy,
  // which the fetcher fills in with the document's where it is the empty
  // string, and the integrity of the options.
  params.mode = FetchMode::kCors;
  params.credentials = options_.credentials_mode;
  params.referrer_policy = request.options.referrer_policy;
  params.integrity = options_.integrity_metadata;
  params.nonce = options_.nonce;
  params.parser_disposition = options_.parser_state;
  params.priority_hint = options_.fetch_priority_hint;
  params.render_blocking =
      options_.render_blocking == RenderBlockingBehavior::kBlocking;
  // TextResourceDecoderOptions::CreateUTF8Decode(), which decodes the
  // resource for a classic script that takes it too.
  params.charset = "UTF-8";
  if (const Fetcher* const fetcher = window.GetFetcher()) {
    params.referrer = ReferrerOf(request, window, *fetcher);
  }
  Resource* const resource =
      window.GetDocument().Fetcher().RequestResource(params);
  if (!resource) {
    Finish(nullptr);
    return;
  }
  // A resource that has ended tells the loader at once.
  resource->AddClient(this);
}

void ModuleScriptLoader::FetchThroughResponsesMap(
    const ModuleScriptFetchRequest& request,
    WorkletGlobalScope& global_scope) {
  // FetchParameters::SetCrossOriginAccessControl() has taken a user and a
  // password from it by then.
  url_ = WithoutUserInfo(request.url);
  if (global_scope.GetModuleResponsesMap()->GetEntry(
          url_, expected_module_type_, *this)) {
    return;
  }
  // The fetch client settings are the window's (CreateOutsideSettingsFetcher()
  // of its FetchClientSettingsObjectSnapshot), but the policies are the
  // worklet's copy of the window's, whose violations only the console hears of.
  Window& window = global_scope.GetWindow();
  ContentSecurityPolicy& csp = *global_scope.GetContentSecurityPolicy();
  const FetchDestination destination =
      DestinationOf(request.expected_module_type, request.destination);
  const ContentSecurityPolicy::RequestContext request_context =
      RequestContextOf(destination);
  const RequestCSPOptions csp_options{
      .nonce = options_.nonce,
      .integrity_metadata = &options_.integrity_metadata,
      .parser_disposition = options_.parser_state};
  GURL url = url_;
  ExecutionContext::CheckCSPForRequest(&csp, request_context, url, csp_options);
  CHECK(request.worklet_settings);
  const bool upgrade_if_insecure =
      MixedContentChecker::UpgradeInsecureRequestOfWorklet(
          request.worklet_settings->insecure_request_policy, url);
  const bool displayable =
      CanDisplaySubresource(window.GetSecurityOrigin(), url);
  if (!displayable) {
    // BaseFetchContext::CanRequestInternal().
    global_scope.AddConsoleMessage(
        ConsoleLevel::kError,
        base::StrCat({"Not allowed to load local resource: ",
                      url.possibly_invalid_spec()}));
  }
  refused_access_ =
      !displayable ||
      !ExecutionContext::AllowedByEnforcedCSP(&csp, request_context, url,
                                              csp_options) ||
      MixedContentChecker::ShouldBlockFetchOfWorklet(window, csp, url, url) ||
      ExecutionContext::BlocksDanglingMarkup(url);
  // A data: URL is answered in the Page, with no request, from a task.
  if (!refused_access_ &&
      (url.SchemeIs(url::kDataScheme) || url.SchemeIsBlob())) {
    LocalSchemeFetch::Answer answer;
    if (url.SchemeIs(url::kDataScheme)) {
      answer = LocalSchemeFetch::AnswerDataUrl(url, "GET");
    } else {
      std::optional<BlobUrlRegistry::Entry> entry =
          PublicUrlManager::Resolve(window, url);
      answer =
          entry && entry->origin.IsSameOriginWith(window.GetSecurityOrigin())
              ? LocalSchemeFetch::AnswerBlobUrl(url, std::move(entry->blob),
                                                "GET", std::nullopt)
              : LocalSchemeFetch::AnswerRefusedBlobUrl();
    }
    LocalSchemeFetch::Start(std::move(answer),
                            std::make_unique<FetchClient>(*this), window,
                            /*of_worklet=*/true);
    return;
  }
  Fetcher* const fetcher = window.GetFetcher();
  if (!fetcher) {
    global_scope.GetModuleResponsesMap()->SetEntryError(
        url_, expected_module_type_,
        {.type = WorkletModuleError::Type::kNetwork});
    return;
  }
  FetchRequestData data;
  data.method = "GET";
  data.url = url.spec();
  data.upgrade_if_insecure = upgrade_if_insecure;
  data.destination = destination;
  data.is_module = true;
  data.mode = FetchMode::kCors;
  data.credentials = options_.credentials_mode;
  data.expected_public_keys = ExpectedPublicKeysOf(options_.integrity_metadata);
  data.referrer_policy = request.options.referrer_policy;
  if (data.referrer_policy == FetchReferrerPolicy::kDefault) {
    data.referrer_policy = request.worklet_settings->referrer_policy;
  }
  data.referrer = ReferrerOf(request, window, *fetcher);
  data.priority =
      ComputeFetchPriority(/*lazy=*/false, options_.fetch_priority_hint,
                           /*render_blocking=*/false);
  data.blocked = refused_access_;
  data.csp_nonce = options_.nonce;
  data.csp_integrity = options_.integrity_metadata;
  data.csp_parser_disposition = options_.parser_state;
  data.csp_of_worklet = &csp;
  RunInContext(&window, [&] {
    fetcher->Fetch(std::move(data), std::make_unique<FetchClient>(*this));
  });
}

std::string ModuleScriptLoader::ReferrerOf(
    const ModuleScriptFetchRequest& request,
    const ExecutionContext& context,
    const Fetcher& fetcher) const {
  // The referrer is the base URL of the script that imports it, which the
  // Session takes from the context's origin, a srcdoc's or a frame's
  // about:blank's being its parent's, or as the final URL of a response that
  // the document has had, such as a module's of another origin. One that is
  // neither, as the base URL of an inline script beneath a base element of
  // another origin, is the document's URL: a Known Gap. One of a local scheme,
  // as a module worker's of a data: URL is, gives no Referer, as Referrer
  // Policy strips it to none.
  if (request.referrer == kNoReferrer) {
    return std::string(kNoReferrer);
  }
  if (request.referrer != kClientReferrer) {
    const GURL referrer(request.referrer);
    if (referrer.is_valid() && !referrer.SchemeIsHTTPOrHTTPS()) {
      return std::string(kNoReferrer);
    }
    // A document's opaque origin, which a sandbox or a data: URL gives it, is
    // made for one whose URLs may be its scripts' base URLs.
    const url::Origin origin = context.GetSecurityOrigin();
    const bool own = origin.IsSameOriginWith(referrer) ||
                     (context.IsWindow() && origin.opaque() &&
                      origin.GetTupleOrPrecursorTupleIfOpaque() ==
                          url::SchemeHostPort(referrer));
    if (referrer.is_valid() &&
        (own || fetcher.HasFinishedResponse(referrer.spec()))) {
      return referrer.spec();
    }
  }
  return std::string(kClientReferrer);
}

void ModuleScriptLoader::NotifyFinished(Resource& resource) {
  if (finished_) {
    return;
  }
  const FetchResponseHead& head = resource.Response();
  IntegrityResult integrity;
  integrity.passed = resource.PassedIntegrityChecks();
  integrity.report = resource.IntegrityReport();
  NotifyFetchFinished(resource.NetError(), head.status, GURL(head.url),
                      head.headers, head.opaque, resource.Body(),
                      std::move(integrity));
}

ModuleScriptLoader::IntegrityResult::IntegrityResult() = default;
ModuleScriptLoader::IntegrityResult::IntegrityResult(IntegrityResult&&) =
    default;
ModuleScriptLoader::IntegrityResult&
ModuleScriptLoader::IntegrityResult::operator=(IntegrityResult&&) = default;
ModuleScriptLoader::IntegrityResult::~IntegrityResult() = default;

ModuleScriptLoader::IntegrityResult ModuleScriptLoader::CheckIntegrity(
    const std::vector<IntegrityMetadata>& digests,
    const std::string& body,
    const GURL& requested_url,
    bool opaque,
    const std::string& headers) const {
  IntegrityResult result;
  if (!CheckUnencodedDigests(digests, body)) {
    result.passed = false;
    result.report.push_back(
        UnencodedDigestMismatchMessage(ElidedUrl(requested_url)));
  } else if (!options_.integrity_metadata.empty()) {
    result.passed = CheckSubresourceIntegrity(options_.integrity_metadata, body,
                                              ElidedUrl(requested_url), !opaque,
                                              headers, result.report);
  }
  return result;
}

void ModuleScriptLoader::NotifyFetchFinished(int net_error,
                                             int status,
                                             const GURL& response_url,
                                             const std::string& headers,
                                             bool opaque,
                                             std::string body,
                                             IntegrityResult integrity) {
  // Abort the steps if the browsing context is discarded.
  ExecutionContext* const context = modulator_->GetExecutionContext();
  if (!modulator_->HasValidContext() || !context) {
    Finish(nullptr);
    return;
  }
  std::vector<std::string> messages;
  std::optional<ModuleScriptCreationParams> params = CreationParamsOf(
      net_error, status, response_url, headers, body, integrity, messages);
  if (context->IsWorklet()) {
    NotifyWorkletFetchFinished(*static_cast<WorkletGlobalScope*>(context),
                               net_error, status, integrity.passed,
                               std::move(params), std::move(messages));
    return;
  }
  for (std::string& message : messages) {
    context->AddConsoleMessage(ConsoleLevel::kError, std::move(message));
  }
  if (!params) {
    Finish(nullptr);
    return;
  }
  NotifyFetchSucceeded(*params);
}

std::optional<ModuleScriptCreationParams> ModuleScriptLoader::CreationParamsOf(
    int net_error,
    int status,
    const GURL& response_url,
    const std::string& headers,
    const std::string& body,
    const IntegrityResult& integrity,
    std::vector<std::string>& messages) const {
  // Step 13.1, WasModuleLoadSuccessful(): the integrity report's errors
  // first, then a body that failed or did not pass integrity, whatever the
  // module's own metadata, and a status that is not ok.
  messages.insert(messages.end(), integrity.report.begin(),
                  integrity.report.end());
  if (net_error != 0 || !integrity.passed || status < 200 || status > 299) {
    return std::nullopt;
  }
  std::string mime_message;
  const std::optional<ResolvedModuleType> resolved_type =
      ResolveFetchedModuleType(headers, expected_module_type_, &mime_message);
  if (!resolved_type) {
    messages.push_back(std::move(mime_message));
    return std::nullopt;
  }
  // DocumentModuleScriptFetcher::NotifyFinished(): an external module
  // script's base URL is its source URL, the response's, decoded as UTF-8.
  ModuleScriptCreationParams params;
  params.source_url = response_url;
  params.base_url = response_url;
  params.module_type = *resolved_type;
  TextResourceDecoder decoder(TextResourceDecoderOptions::CreateUtf8Decode());
  params.source_text = decoder.Decode(base::as_byte_span(body));
  params.source_text += decoder.Flush();
  // Step 12.5: the response's Referrer-Policy, as its fetches go on with it.
  const std::string referrer_policy_header =
      HeaderField(headers, "referrer-policy");
  if (!referrer_policy_header.empty()) {
    params.response_referrer_policy =
        FetchReferrerPolicyFromHeaderValue(referrer_policy_header);
  }
  return params;
}

void ModuleScriptLoader::NotifyWorkletFetchFinished(
    WorkletGlobalScope& global_scope,
    int net_error,
    int status,
    bool passed_integrity,
    std::optional<ModuleScriptCreationParams> params,
    std::vector<std::string> messages) {
  WorkletModuleResponsesMap& map = *global_scope.GetModuleResponsesMap();
  if (params) {
    map.SetEntryParams(url_, expected_module_type_, *params);
    return;
  }
  // Local Network Access has errors of its own, each an access check of
  // Blink's. The Session fails a response that CORS refuses with ERR_FAILED,
  // and one whose redirect the policies refuse with ERR_BLOCKED_BY_CLIENT, and
  // no request in mode cors takes a URL of another scheme than its own and
  // those that the Page answers, as CorsURLLoader's kCorsDisabledScheme says. A
  // blob: URL that names nothing for the window fails with ERR_FAILED too, with
  // no check of access.
  constexpr int kNetErrorFailed = -2;
  const bool answered_in_page =
      url_.SchemeIsBlob() || url_.SchemeIs(url::kDataScheme);
  const bool is_cors_or_access_check =
      net_error != 0 && (refused_access_ || net_error == kBlockedByClient ||
                         network::IsLocalNetworkAccessError(net_error) ||
                         (!answered_in_page && (net_error == kNetErrorFailed ||
                                                !url_.SchemeIsHTTPOrHTTPS())));
  Window& window = global_scope.GetWindow();
  const bool is_url_cross_origin = !window.GetSecurityOrigin().IsSameOriginWith(
      PublicUrlManager::OriginOf(url_, &window));
  const bool is_opaque_cross_origin =
      (is_url_cross_origin && !has_cors_response_) || is_cors_or_access_check;
  WorkletModuleError error;
  error.is_cross_origin = is_opaque_cross_origin;
  if (is_cors_or_access_check) {
    error.type = WorkletModuleError::Type::kCors;
  } else if (net_error == kHttpResponseCodeFailure ||
             (net_error == 0 && (status < 200 || status > 299))) {
    if (is_opaque_cross_origin) {
      error.type = WorkletModuleError::Type::kNetwork;
    } else {
      error.type = WorkletModuleError::Type::kHttp;
      error.http_status_code = status;
    }
  } else if (net_error != 0) {
    error.type = WorkletModuleError::Type::kNetwork;
  } else if (!messages.empty()) {
    error.type = passed_integrity ? WorkletModuleError::Type::kMime
                                  : WorkletModuleError::Type::kIntegrity;
  }
  if (messages.empty()) {
    messages.push_back(base::StrCat(
        {"Failed to load worklet module script: ", url_.possibly_invalid_spec(),
         WorkletModuleErrorSuffix(error)}));
  }
  for (std::string& message : messages) {
    global_scope.AddConsoleMessage(ConsoleLevel::kError, std::move(message));
  }
  map.SetEntryError(url_, expected_module_type_, error);
}

void ModuleScriptLoader::PostTask(base::OnceClosure task) {
  modulator_->PostTask(std::move(task));
}

void ModuleScriptLoader::OnFetched(const ModuleScriptCreationParams& params) {
  NotifyFetchSucceeded(params);
}

void ModuleScriptLoader::OnFailed() {
  Finish(nullptr);
}

void ModuleScriptLoader::NotifyFetchSucceeded(
    const ModuleScriptCreationParams& params) {
  if (params.response_referrer_policy != FetchReferrerPolicy::kDefault) {
    options_.referrer_policy = params.response_referrer_policy;
  }
  Finish(CreateModuleScript(params));
}

ModuleScript* ModuleScriptLoader::CreateModuleScript(
    const ModuleScriptCreationParams& params) {
  // The script is of the settings object's realm, which is not the current one
  // where a script of another window has the fetch of a data: URL end at once.
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::HandleScope handle_scope(isolate);
  v8::Local<v8::Context> context;
  if (!ExecutionContext::V8ContextOf(isolate, modulator_->GetExecutionContext())
           .ToLocal(&context)) {
    return nullptr;
  }
  const v8::Context::Scope context_scope(context);
  // Nor is the realm of the receiver whose member has the fetch started, such
  // as a link that the window has adopted from another's document.
  const bindings::ReceiverRealmScope module_realm(isolate, context);
  switch (params.module_type) {
    case ResolvedModuleType::kJSON:
      return ValueWrapperSyntheticModuleScript::
          CreateJSONWrapperSyntheticModuleScript(params, modulator_.Get());
    case ResolvedModuleType::kText:
      return ValueWrapperSyntheticModuleScript::
          CreateTextWrapperSyntheticModuleScript(params, modulator_.Get());
    case ResolvedModuleType::kCSS:
      return ValueWrapperSyntheticModuleScript::
          CreateCSSWrapperSyntheticModuleScript(params, modulator_.Get());
    case ResolvedModuleType::kJavaScript:
      return JSModuleScript::Create(params, modulator_.Get(), options_);
  }
}

void ModuleScriptLoader::Finish(ModuleScript* module_script) {
  CHECK(!finished_);
  finished_ = true;
  client_->NotifyNewSingleModuleFinished(module_script);
}

}  // namespace mitto
