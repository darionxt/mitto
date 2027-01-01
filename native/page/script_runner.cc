// Copyright 2013 The Chromium Authors
// Copyright 2026 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/page/script_runner.h"

#include <algorithm>
#include <array>
#include <memory>
#include <set>
#include <utility>
#include <vector>

#include "base/check.h"
#include "base/compiler_specific.h"
#include "base/containers/span.h"
#include "base/functional/bind.h"
#include "base/location.h"
#include "base/numerics/safe_conversions.h"
#include "base/rand_util.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/current_thread.h"
#include "base/task/single_thread_task_runner.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/content_security_policy.h"
#include "mitto/dom/animation/animation_clock.h"
#include "mitto/dom/content_security_policy.h"
#include "mitto/dom/document.h"
#include "mitto/dom/dom_window_storage.h"
#include "mitto/dom/event_loop.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/frame_widget.h"
#include "mitto/dom/window.h"
#include "mitto/page/chrome_object.h"
#include "mitto/page/page_frame.h"
#include "mitto/page/page_requests.h"
#include "mitto/page/page_storage_hosts.h"
#include "mitto/page/page_window.h"
#include "mitto/page/session_cookie_jar.h"
#include "mitto/page/session_local_network_permissions.h"
#include "third_party/icu/source/common/unicode/locid.h"
#include "third_party/icu/source/common/unicode/stringpiece.h"
#include "third_party/icu/source/common/unicode/unistr.h"
#include "third_party/icu/source/common/unicode/utypes.h"
#include "third_party/icu/source/i18n/unicode/timezone.h"
#include "url/gurl.h"
#include "url/origin.h"
#include "url/url_constants.h"
#include "v8/include/v8-container.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-external.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-json.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-microtask-queue.h"
#include "v8/include/v8-platform.h"
#include "v8/include/v8-primitive.h"
#include "v8/include/v8-script.h"
#include "v8/include/v8-value.h"

namespace mitto {
namespace {

// net::HostStringIsLocalhost(): a loopback address, or the name localhost or
// one under it.
// Upstream: net/base/url_util.cc
bool IsLocalhost(const GURL& url) {
  std::string_view host = url.HostNoBracketsPiece();
  if (url.HostIsIPAddress()) {
    return host.starts_with("127.") || host == "::1";
  }
  if (host.ends_with('.')) {
    host.remove_suffix(1);
  }
  return host == "localhost" || host.ends_with(".localhost");
}

// What v8::JSON::Stringify() hands back when JSON.stringify() writes nothing,
// as for undefined, a function or a symbol. No JSON reads so.
constexpr std::string_view kNothingWritten = "undefined";

constexpr std::string_view kUncaught = "Uncaught ";
// As Chrome's console says of a promise rejected with no handler.
constexpr std::string_view kUncaughtInPromise = "Uncaught (in promise) ";

// Returns why a call failed, from what `try_catch` caught.
std::string Failure(v8::Isolate* isolate,
                    v8::Local<v8::Context> context,
                    const v8::TryCatch& try_catch) {
  if (!try_catch.HasCaught()) {
    return base::StrCat({kUncaught, "exception"});
  }
  return DescribeUncaught(isolate, context, try_catch.Exception(), kUncaught,
                          kMaxEvaluatedTextSize);
}

}  // namespace

// Upstream: gin/v8_initializer.cc
bool GenerateEntropy(unsigned char* buffer, size_t size) {
  // SAFETY: V8 gives a buffer of `size` bytes.
  base::RandBytes(UNSAFE_BUFFERS(base::span(buffer, size)));
  return true;
}

// Upstream: net/base/is_potentially_trustworthy.cc
bool IsOriginPotentiallyTrustworthy(const url::Origin& origin) {
  if (origin.opaque()) {
    return false;
  }
  return GURL::SchemeIsCryptographic(origin.scheme()) ||
         IsLocalhost(origin.GetURL()) || origin.scheme() == url::kFileScheme;
}

ScriptRunner::ScriptRunner(v8::Isolate* isolate) : isolate_(isolate) {}

ScriptRunner::~ScriptRunner() {
  if (started_) {
    base::CurrentThread::Get()->RemoveTaskObserver(this);
    isolate_->RemoveMicrotasksCompletedCallback(
        &ScriptRunner::OnMicrotasksCompleted, this);
  }
}

std::optional<std::string> ScriptRunner::Start(
    const PageStart& start,
    scoped_refptr<SessionSender> sender,
    base::RepeatingCallback<void(std::string why)> refuse,
    SessionCookieJar& cookie_jar) {
  sender_ = std::move(sender);
  send_ = base::BindRepeating(&SessionSender::Send, sender_);
  start_ = start;
  cookie_jar_ = &cookie_jar;
  cookie_jar_->SetSend(send_);
  refuse_ = refuse;
  requests_ = std::make_unique<PageRequests>(sender_, std::move(refuse));
  // The Page program makes the event loop before any frame.
  CHECK(EventLoop::Get());
  local_network_permissions_ = std::make_unique<SessionLocalNetworkPermissions>(
      sender_, EventLoop::Get()->TaskRunner(TaskType::kPermission));
  // The Page's own window, the first of its browsing context group, whose
  // top-level frame is the Page's first.
  windows_.push_back(std::make_unique<PageWindow>(
      *this, /*frame_id=*/1, BrowsingContextGroups::kFirstGroup,
      /*opened_by_dom=*/false));
  PageFrame& frame = windows_.front()->frame();
  // The browser's record of each navigation's agent cluster request, for the
  // tree of the window that navigates, and of each frame's response that it
  // picked the frame host of.
  requests_->SetAgentClusterRecorders(
      base::BindRepeating(&ScriptRunner::RecordOriginAgentClusterRequest,
                          base::Unretained(this)),
      base::BindRepeating(&ScriptRunner::RegisterOriginAgentClusterResponse,
                          base::Unretained(this)));
  frame.ExpectOpeningNavigation();
  // As Blink sets the time zone that its browser process reads.
  // Upstream: third_party/blink/renderer/core/timezone/timezone_controller.cc
  std::unique_ptr<icu::TimeZone> time_zone(icu::TimeZone::createTimeZone(
      icu::UnicodeString::fromUTF8(start.time_zone)));
  if (!time_zone || *time_zone == icu::TimeZone::getUnknown()) {
    return base::StrCat({"the time zone \"", start.time_zone, "\" is unknown"});
  }
  UErrorCode status = U_ZERO_ERROR;
  const icu::Locale locale = icu::Locale::forLanguageTag(start.locale, status);
  if (U_FAILURE(status) || locale.isBogus()) {
    return base::StrCat(
        {"the locale \"", start.locale, "\" is not a BCP 47 tag"});
  }
  icu::Locale::setDefault(locale, status);
  if (U_FAILURE(status)) {
    return base::StrCat({"the locale \"", start.locale, "\" cannot be set"});
  }
  icu::TimeZone::adoptDefault(time_zone.release());
  // The frames begin at the vsyncs of the Machine's display.
  EventLoop::Get()->SetRefreshRate(start.refresh_rate);
  isolate_->DateTimeConfigurationChangeNotification(
      v8::Isolate::TimeZoneDetection::kSkip);
  isolate_->LocaleConfigurationChangeNotification();
  reporter_ = std::make_unique<PageReporter>(isolate_, send_);
  bindings::PerIsolateData::From(isolate_)->SetExceptionReporter(
      base::BindRepeating(&PageReporter::ReportException,
                          base::Unretained(reporter_.get())));
  bindings::PerIsolateData::From(isolate_)->SetConsoleWarningReporter(
      base::BindRepeating([](std::string_view message) {
        ExecutionContext::Current().AddConsoleMessage(ConsoleLevel::kWarning,
                                                      std::string(message));
      }));
  // The first time each document reaches a Known Gap, the Session hears of it.
  bindings::PerIsolateData::From(isolate_)->SetKnownGapReporter(
      base::BindRepeating(
          [](const SendFrame& send, std::string_view name) {
            send.Run(EncodeKnownGap(name));
          },
          send_));

  const v8::HandleScope handle_scope(isolate_);
  frame.Start(start_.connection);
  started_ = true;
  base::CurrentThread::Get()->AddTaskObserver(this);
  isolate_->AddMicrotasksCompletedCallback(&ScriptRunner::OnMicrotasksCompleted,
                                           this);
  return std::nullopt;
}

ChromeObjectData& ScriptRunner::NewChromeObjectData(
    base::TimeTicks navigation_start) {
  chrome_object_data_.push_back(
      std::make_unique<ChromeObjectData>(navigation_start));
  return *chrome_object_data_.back();
}

void ScriptRunner::KeepStorage(std::unique_ptr<PageStorageHosts> storage) {
  kept_storage_.push_back(std::move(storage));
}

void ScriptRunner::KeepRemovedFrame(std::unique_ptr<PageFrame> frame) {
  removed_frames_.push_back(std::move(frame));
}

size_t ScriptRunner::FrameCount(const PageWindow& window) const {
  size_t count = 0;
  std::vector<const Frame*> pending = {&window.frame()};
  while (!pending.empty()) {
    const Frame* const frame = pending.back();
    pending.pop_back();
    ++count;
    for (size_t index = 0; index < frame->ChildCount(); ++index) {
      pending.push_back(frame->ChildAt(index));
    }
  }
  return count;
}

void ScriptRunner::TopLevelContextGoes(uint64_t window) {
  for (auto waiting = waiting_calls_.begin();
       waiting != waiting_calls_.end();) {
    if (waiting->second != window) {
      ++waiting;
      continue;
    }
    Settle(EncodeEvaluated(
        FailureOf(waiting->first, std::string(kContextDestroyed))));
    waiting = waiting_calls_.erase(waiting);
  }
}

PageFrame* ScriptRunner::FindFrameOfDocument(uint64_t document) {
  for (const std::unique_ptr<PageWindow>& window : windows_) {
    if (PageFrame* const frame =
            window->frame().FindFrameOfDocument(document)) {
      return frame;
    }
  }
  return nullptr;
}

std::vector<PageWindow*> ScriptRunner::Windows() const {
  std::vector<PageWindow*> windows;
  for (const std::unique_ptr<PageWindow>& window : windows_) {
    windows.push_back(window.get());
  }
  return windows;
}

PageWindow* ScriptRunner::FindWindow(uint64_t id) const {
  const auto found = std::ranges::find(windows_, id, &PageWindow::id);
  return found != windows_.end() ? found->get() : nullptr;
}

PageFrame* ScriptRunner::OpenWindow(PageFrame& opener,
                                    const NewWindowParams& params) {
  // Chrome's pop-up blocker lets every window open in a Session that allows
  // pop-ups, as the content setting does, and else those that the user's
  // activation lets open, which each that opens uses up.
  if (!start_.allow_popups && !params.user_gesture) {
    return nullptr;
  }
  opener.ConsumeTransientUserActivation();
  PageWindow& opener_window = opener.page_window();
  // A window with an opener is related to its opener's, after which Blink
  // links it, and one with none, which Chrome's browser opens, as it does a
  // credentialless document's, begins a browsing context group of its own.
  const uint64_t group =
      params.opener_suppressed ? groups_.NewGroup() : opener_window.group();
  auto window = std::make_unique<PageWindow>(*this, NextFrameId(), group,
                                             /*opened_by_dom=*/true);
  PageWindow& opened = *window;
  const auto after = std::ranges::find(windows_, &opener_window,
                                       &std::unique_ptr<PageWindow>::get);
  windows_.insert(after == windows_.end() ? after : std::next(after),
                  std::move(window));
  const v8::HandleScope handle_scope(isolate_);
  opened.frame().StartWindow(start_.connection, opener, params);
  return &opened.frame();
}

std::vector<Frame*> ScriptRunner::RelatedPages(const PageWindow& window) const {
  const auto at =
      std::ranges::find(windows_, &window, &std::unique_ptr<PageWindow>::get);
  std::vector<Frame*> related;
  if (at == windows_.end()) {
    return related;
  }
  // The ring from the window after it, round to the one before it.
  const size_t start = static_cast<size_t>(at - windows_.begin());
  for (size_t step = 1; step < windows_.size(); ++step) {
    const PageWindow& other = *windows_[(start + step) % windows_.size()];
    if (other.group() == window.group() && !other.closing()) {
      related.push_back(&other.frame());
    }
  }
  return related;
}

bool ScriptRunner::HasRelatedWindow(const PageWindow& window,
                                    uint64_t browsing_instance) const {
  return std::ranges::any_of(
      windows_, [&window, browsing_instance](const auto& other) {
        return other.get() != &window &&
               other->frame().browsing_instance() == browsing_instance;
      });
}

void ScriptRunner::KeepLiveOriginAgentClusters() {
  // The last browsing instance, which a commit may go into next, too.
  std::set<uint64_t> live = {groups_.last_browsing_instance()};
  for (const std::unique_ptr<PageWindow>& window : windows_) {
    window->frame().CollectLiveBrowsingInstances(live);
  }
  groups_.origin_agent_clusters().KeepOnly(live);
}

void ScriptRunner::CloseWindow(PageWindow& window) {
  const auto found =
      std::ranges::find(windows_, &window, &std::unique_ptr<PageWindow>::get);
  if (found == windows_.end()) {
    return;
  }
  const uint64_t id = window.id();
  window.frame().CloseWindow();
  // Now, as what it settles goes out at the end of the task, and the widget
  // goes only then.
  window.frame().GetFrameWidget().Close();
  // Its frames go once the task ends, as a removed frame's do. What its
  // scripts made of its windows stays, closed, with no frame.
  const auto at =
      std::ranges::find(windows_, &window, &std::unique_ptr<PageWindow>::get);
  closed_windows_.insert(id);
  removed_windows_.push_back(std::move(*at));
  windows_.erase(at);
  StorageController::Get().ReleaseSessionStorageNamespace(id);
  TopLevelContextGoes(id);
  sender_->SendWindowClosed(id);
  if (on_window_closed_) {
    on_window_closed_.Run(id);
  }
  KeepLiveOriginAgentClusters();
}

void ScriptRunner::RecordOriginAgentClusterRequest(
    uint64_t window,
    const GURL& url,
    OriginAgentClusterValue requested) {
  // The window whose frame tree the navigation is of, if it is still open.
  if (PageWindow* const found = FindWindow(window)) {
    found->frame().RecordOriginAgentClusterRequest(url, requested);
  }
}

void ScriptRunner::RegisterOriginAgentClusterResponse(
    const GURL& url,
    OriginAgentClusterValue requested,
    uint64_t browsing_instance) {
  // Of no window's frame tree: the browsing instance names the record, which
  // the Page's browsing context groups hold, so any window's frame can take
  // it.
  windows_.front()->frame().RegisterOriginAgentClusterResponse(
      url, requested, browsing_instance);
}

void ScriptRunner::WillProcessTask(const base::PendingTask& pending_task,
                                   bool was_blocked_or_low_priority) {
  AnimationClock::NotifyTaskStart();
}

void ScriptRunner::DidProcessTask(const base::PendingTask& pending_task) {
  EndTask();
  // No script runs now, so the frames that the task removed go, and the
  // windows that it closed.
  std::vector<std::unique_ptr<PageFrame>> removed;
  removed.swap(removed_frames_);
  std::vector<std::unique_ptr<PageWindow>> closed;
  closed.swap(removed_windows_);
}

void ScriptRunner::Evaluate(uint64_t call,
                            uint64_t window,
                            std::string_view script) {
  // Start() failed, and the Page is about to end.
  if (!started_) {
    send_.Run(EncodeEvaluated(FailureOf(call, "the Page did not start")));
    return;
  }
  PageWindow* const found = FindWindow(window);
  if (!found) {
    // A window that has closed has no context, as one whose document went.
    if (HasClosed(window)) {
      Settle(EncodeEvaluated(FailureOf(call, std::string(kContextDestroyed))));
      return;
    }
    refuse_.Run(
        base::StrCat({"an evaluation in window ", base::NumberToString(window),
                      ", which the Page never opened"}));
    return;
  }
  const v8::HandleScope handle_scope(isolate_);
  const v8::Local<v8::Context> context = found->frame().context();
  const v8::Context::Scope context_scope(context);
  std::optional<PageEvaluated> evaluated;
  v8::Local<v8::Value> result;
  {
    // The script's microtasks run when it returns, as Blink runs them once a
    // script it ran returns, after the TryCatch has gone, so that what they
    // throw is reported rather than taken for the script's.
    const v8::MicrotasksScope microtasks_scope(
        context, v8::MicrotasksScope::kRunMicrotasks);
    const v8::TryCatch try_catch(isolate_);
    v8::Local<v8::String> source;
    v8::Local<v8::Script> compiled;
    // As DevTools' EvaluateGlobal() compiles what it evaluates: with no name,
    // and errors that the window's error listeners see as they are.
    v8::ScriptOrigin origin(
        v8::String::Empty(isolate_), /*resource_line_offset=*/0,
        /*resource_column_offset=*/0,
        /*resource_is_shared_cross_origin=*/true, /*script_id=*/-1,
        /*source_map_url=*/v8::Local<v8::Value>(), /*resource_is_opaque=*/true);
    if (!v8::String::NewFromUtf8(isolate_, script.data(),
                                 v8::NewStringType::kNormal,
                                 base::checked_cast<int>(script.size()))
             .ToLocal(&source) ||
        !v8::Script::Compile(context, source, &origin).ToLocal(&compiled) ||
        !compiled->Run(context).ToLocal(&result)) {
      evaluated = FailureOf(call, Failure(isolate_, context, try_catch));
    }
  }
  if (!evaluated) {
    if (result->IsPromise()) {
      // The microtasks of the script have run, so what they settle has
      // settled.
      evaluated =
          SettledResultOf(call, window, context, result.As<v8::Promise>());
    } else {
      evaluated = ResultOf(call, context, result);
    }
  }
  if (evaluated) {
    Settle(EncodeEvaluated(*evaluated));
  }
}

void ScriptRunner::EndTask() {
  if (!started_) {
    return;
  }
  const v8::HandleScope handle_scope(isolate_);
  // As Blink's scheduler does after each task. Its end queues the report of
  // the promises left rejected with no handler, as every checkpoint's does.
  v8::MicrotasksScope::PerformCheckpoint(isolate_);
  for (const std::unique_ptr<PageWindow>& window : windows_) {
    window->frame().PauseStoredMicrotasks();
  }
  QueueRejectionReport();
  // Results wait for the reports queued before them.
  if (reports_queued_ > 0) {
    return;
  }
  std::vector<std::string> settled;
  settled.swap(settled_);
  for (std::string& result : settled) {
    send_.Run(std::move(result));
  }
}

// static
void ScriptRunner::OnMicrotasksCompleted(v8::Isolate* isolate, void* data) {
  static_cast<ScriptRunner*>(data)->QueueRejectionReport();
}

void ScriptRunner::QueueRejectionReport() {
  if (!started_) {
    return;
  }
  // As Blink's RejectedPromises::ProcessQueue(): the promises rejected with no
  // handler since the last checkpoint are reported from a task of their own,
  // so that a handler that a task queued before it adds is in time.
  std::vector<PageReporter::Rejection> rejections =
      reporter_->TakeUnhandledRejections();
  if (rejections.empty()) {
    return;
  }
  ++reports_queued_;
  EventLoop::Get()
      ->TaskRunner(TaskType::kDOMManipulation)
      ->PostTask(FROM_HERE,
                 base::BindOnce(&ScriptRunner::ReportRejections,
                                base::Unretained(this), std::move(rejections)));
}

void ScriptRunner::ReportRejections(
    std::vector<PageReporter::Rejection> rejections) {
  --reports_queued_;
  const v8::HandleScope handle_scope(isolate_);
  reporter_->ReportUnhandledRejections(std::move(rejections));
}

void ScriptRunner::OnResponseStarted(PageResponseStarted response) {
  RunTask(base::BindOnce(&PageRequests::OnResponseStarted,
                         base::Unretained(requests_.get()),
                         std::move(response)));
}

void ScriptRunner::OnResponseBody(PageResponseBody body) {
  RunTask(base::BindOnce(&PageRequests::OnResponseBody,
                         base::Unretained(requests_.get()), std::move(body)));
}

void ScriptRunner::OnResponseEnded(PageResponseEnded ended) {
  RunTask(base::BindOnce(&PageRequests::OnResponseEnded,
                         base::Unretained(requests_.get()), std::move(ended)));
}

void ScriptRunner::OnRequestBodyCredit(PageCredit credit) {
  RunTask(base::BindOnce(&PageRequests::OnRequestBodyCredit,
                         base::Unretained(requests_.get()), credit));
}

void ScriptRunner::OnUploadProgress(PageUploadProgress progress) {
  RunTask(base::BindOnce(&PageRequests::OnUploadProgress,
                         base::Unretained(requests_.get()), progress));
}

void ScriptRunner::OnCorsError(PageCorsError error) {
  RunTask(base::BindOnce(&PageRequests::OnCorsError,
                         base::Unretained(requests_.get()), error));
}

void ScriptRunner::OnRedirect(PageRedirect redirect) {
  RunTask(base::BindOnce(&PageRequests::OnRedirect,
                         base::Unretained(requests_.get()),
                         std::move(redirect)));
}

void ScriptRunner::OnIsolation(PageIsolation isolation) {
  RunTask(base::BindOnce(&PageRequests::OnIsolation,
                         base::Unretained(requests_.get()), isolation));
}

void ScriptRunner::OnAgentClusterRequest(PageAgentClusterRequest request) {
  RunTask(base::BindOnce(&PageRequests::OnAgentClusterRequest,
                         base::Unretained(requests_.get()),
                         std::move(request)));
}

void ScriptRunner::OnRestore(uint64_t number) {
  RunTask(base::BindOnce(&PageRequests::OnRestore,
                         base::Unretained(requests_.get()), number));
}

void ScriptRunner::OnEvictDocument(uint64_t document) {
  RunTask(base::BindOnce(
      [](ScriptRunner* runner, uint64_t document) {
        // The window whose back/forward cache keeps it, or waits to restore
        // it: the others have no such document.
        for (PageWindow* const window : runner->Windows()) {
          window->frame().OnEvictDocument(document);
        }
      },
      base::Unretained(this), document));
}

void ScriptRunner::OnPermissionsPolicy(PagePermissionsPolicy policy) {
  RunTask(base::BindOnce(&PageRequests::OnPermissionsPolicy,
                         base::Unretained(requests_.get()), std::move(policy)));
}

void ScriptRunner::OnViolation(PageViolation violation) {
  RunTask(base::BindOnce(&ScriptRunner::ReportViolation, base::Unretained(this),
                         std::move(violation)));
}

void ScriptRunner::ReportViolation(const PageViolation& found) {
  // A document that has gone hears nothing.
  PageFrame* const frame = FindFrameOfDocument(found.document);
  Window* const window = frame ? frame->DomWindow() : nullptr;
  if (!window || !window->HasContext()) {
    return;
  }
  const v8::Context::Scope context_scope(frame->context());
  network::CSPViolation violation;
  violation.directive = found.directive;
  violation.effective_directive = found.effective_directive;
  violation.console_message = found.console_message;
  violation.blocked_url = GURL(found.blocked_url);
  violation.header = found.header;
  violation.type = found.report_only
                       ? network::ContentSecurityPolicyType::kReport
                       : network::ContentSecurityPolicyType::kEnforce;
  violation.source_location.url = found.source_url;
  violation.source_location.line = found.source_line;
  violation.source_location.column = found.source_column;
  window->GetDocument().GetContentSecurityPolicy()->ReportBrowserViolation(
      violation);
}

void ScriptRunner::OnMixedContentFound(PageMixedContent found) {
  RunTask(base::BindOnce(&ScriptRunner::ReportMixedContentFound,
                         base::Unretained(this), std::move(found)));
}

void ScriptRunner::ReportMixedContentFound(const PageMixedContent& found) {
  // A document that has gone hears nothing, nor does one that makes it mixed
  // content and has gone, whose frame's documents have gone with it.
  PageFrame* const frame = FindFrameOfDocument(found.document);
  PageFrame* const mixed = FindFrameOfDocument(found.mixed_content_document);
  Window* const window = frame ? frame->DomWindow() : nullptr;
  const Window* const mixed_window = mixed ? mixed->DomWindow() : nullptr;
  if (!window || !window->HasContext() || !mixed_window) {
    return;
  }
  // InWhichFrameIsContentMixed(): the Session finds it of a frame's
  // navigation only, made mixed content by the root's document or the
  // parent's.
  if (!frame->Parent() || (mixed != frame->Parent() && mixed->Parent())) {
    refuse_.Run(
        base::StrCat({"mixed content for document ",
                      base::NumberToString(found.document), ", which document ",
                      base::NumberToString(found.mixed_content_document),
                      " does not make mixed content"}));
    return;
  }
  const v8::Context::Scope context_scope(frame->context());
  if (!frame->MixedContentFound(found, *mixed_window)) {
    refuse_.Run(base::StrCat(
        {"mixed content of request ", base::NumberToString(found.navigation),
         ", which is no open navigation of the frame of document ",
         base::NumberToString(found.document)}));
  }
}

void ScriptRunner::RunTask(base::OnceClosure task) {
  // Start() failed, and the Page is about to end.
  if (!started_) {
    return;
  }
  const v8::HandleScope handle_scope(isolate_);
  std::move(task).Run();
}

void ScriptRunner::Settle(std::string result) {
  settled_.push_back(std::move(result));
}

PageEvaluated ScriptRunner::ResultOf(uint64_t call,
                                     v8::Local<v8::Context> context,
                                     v8::Local<v8::Value> value) {
  const v8::TryCatch try_catch(isolate_);
  v8::Local<v8::String> json;
  if (!v8::JSON::Stringify(context, value).ToLocal(&json)) {
    return FailureOf(call, Failure(isolate_, context, try_catch));
  }
  PageEvaluated evaluated;
  evaluated.call = call;
  const v8::String::Utf8Value text(isolate_, json);
  // SAFETY: Utf8Value holds length() bytes at *text.
  evaluated.text =
      UNSAFE_BUFFERS(std::string(*text, static_cast<size_t>(text.length())));
  if (evaluated.text == kNothingWritten) {
    evaluated.text.clear();
  }
  if (evaluated.text.size() > kMaxEvaluatedTextSize) {
    evaluated.failed = true;
    evaluated.text = base::StrCat(
        {"the result is ", base::NumberToString(evaluated.text.size()),
         " bytes of JSON, more than the channel carries"});
  }
  return evaluated;
}

PageEvaluated ScriptRunner::FailureOf(uint64_t call, std::string text) {
  PageEvaluated evaluated;
  evaluated.call = call;
  evaluated.failed = true;
  evaluated.text = std::move(text);
  return evaluated;
}

std::optional<PageEvaluated> ScriptRunner::SettledResultOf(
    uint64_t call,
    uint64_t window,
    v8::Local<v8::Context> context,
    v8::Local<v8::Promise> promise) {
  switch (promise->State()) {
    case v8::Promise::kFulfilled:
      return ResultOf(call, context, promise->Result());
    case v8::Promise::kRejected:
      // The call takes it, so that it is no uncaught error too.
      promise->MarkAsHandled();
      return FailureOf(
          call, DescribeUncaught(isolate_, context, promise->Result(),
                                 kUncaughtInPromise, kMaxEvaluatedTextSize));
    case v8::Promise::kPending:
      waiting_calls_.emplace(call, window);
      break;
  }
  // As V8's inspector waits for a promise that DevTools evaluates.
  std::array<v8::Local<v8::Value>, 2> items = {
      v8::External::New(isolate_, this, v8::kExternalPointerTypeTagDefault),
      v8::BigInt::NewFromUnsigned(isolate_, call)};
  const v8::Local<v8::Array> data =
      v8::Array::New(isolate_, items.data(), items.size());
  const v8::TryCatch try_catch(isolate_);
  v8::Local<v8::Function> on_fulfilled;
  v8::Local<v8::Function> on_rejected;
  // A script can make Then() throw, through the constructor of the promise.
  if (!v8::Function::New(context, &ScriptRunner::OnFulfilled, data)
           .ToLocal(&on_fulfilled) ||
      !v8::Function::New(context, &ScriptRunner::OnRejected, data)
           .ToLocal(&on_rejected) ||
      promise->Then(context, on_fulfilled, on_rejected).IsEmpty()) {
    waiting_calls_.erase(call);
    return FailureOf(call, Failure(isolate_, context, try_catch));
  }
  return std::nullopt;
}

// static
ScriptRunner& ScriptRunner::FromCallback(
    const v8::FunctionCallbackInfo<v8::Value>& info,
    uint64_t& call) {
  const v8::Local<v8::Context> context = info.GetIsolate()->GetCurrentContext();
  const v8::Local<v8::Array> data = info.Data().As<v8::Array>();
  call = data->Get(context, 1).ToLocalChecked().As<v8::BigInt>()->Uint64Value();
  return *static_cast<ScriptRunner*>(
      data->Get(context, 0)
          .ToLocalChecked()
          .As<v8::External>()
          ->Value(v8::kExternalPointerTypeTagDefault));
}

// static
void ScriptRunner::OnFulfilled(
    const v8::FunctionCallbackInfo<v8::Value>& info) {
  uint64_t call = 0;
  ScriptRunner& runner = FromCallback(info, call);
  // A call whose context went has failed already.
  if (runner.waiting_calls_.erase(call) == 0) {
    return;
  }
  runner.Settle(EncodeEvaluated(
      runner.ResultOf(call, info.GetIsolate()->GetCurrentContext(), info[0])));
}

// static
void ScriptRunner::OnRejected(const v8::FunctionCallbackInfo<v8::Value>& info) {
  uint64_t call = 0;
  ScriptRunner& runner = FromCallback(info, call);
  if (runner.waiting_calls_.erase(call) == 0) {
    return;
  }
  v8::Isolate* const isolate = info.GetIsolate();
  runner.Settle(EncodeEvaluated(runner.FailureOf(
      call, DescribeUncaught(isolate, isolate->GetCurrentContext(), info[0],
                             kUncaughtInPromise, kMaxEvaluatedTextSize))));
}

}  // namespace mitto
