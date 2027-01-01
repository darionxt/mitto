// Copyright 2014 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Copyright 2021 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Copyright 2024 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/permissions.h"

#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

#include "base/functional/bind.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_context.h"
#include "mitto/bindings/per_context_data.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/bindings/v8_permissions.h"
#include "mitto/dom/document.h"
#include "mitto/dom/event_loop.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/local_network_permission_host.h"
#include "mitto/dom/permission_status.h"
#include "mitto/dom/permission_status_listener.h"
#include "mitto/dom/script_values.h"
#include "mitto/dom/window.h"
#include "net/base/url_util.h"
#include "url/gurl.h"
#include "url/origin.h"
#include "v8/include/cppgc/allocation.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-cppgc.h"
#include "v8/include/v8-microtask-queue.h"
#include "v8/include/v8-primitive.h"
#include "v8/include/v8-traced-handle.h"

namespace mitto {

namespace {

using bindings::RuntimeFeature;

// The kinds of permission that Chrome's browser keeps, blink::PermissionType,
// of those that a descriptor can name.
enum class Kind {
  kGeolocation,
  kGeolocationApproximate,
  kNotifications,
  kMidi,
  kMidiSysex,
  kVideoCapture,
  kCameraPanTiltZoom,
  kAudioCapture,
  kBackgroundFetch,
  kBackgroundSync,
  kDurableStorage,
  kSensors,
  kWakeLockScreen,
  kWakeLockSystem,
  kNfc,
  kDisplayCapture,
  kClipboardReadWrite,
  kClipboardSanitizedWrite,
  kPaymentHandler,
  kIdleDetection,
  kPeriodicBackgroundSync,
  kStorageAccessGrant,
  kWindowManagement,
  kLocalFonts,
  kTopLevelStorageAccess,
  kCapturedSurfaceControl,
  kSpeakerSelection,
  kKeyboardLock,
  kPointerLock,
  kAutomaticFullscreen,
  kWebAppInstallation,
  kLocalNetworkAccess,
  kLocalNetwork,
  kLoopbackNetwork,
};

// What a descriptor asks about: the kind of permission, and the name that
// PermissionNameToString() gives its blink::mojom::PermissionName.
struct Descriptor {
  Kind kind;
  std::u16string_view name;
};

// The values of the IDL's enumeration PermissionName.
constexpr auto kPermissionNames = std::to_array<std::u16string_view>({
    u"geolocation",
    u"notifications",
    u"push",
    u"midi",
    u"camera",
    u"microphone",
    u"background-fetch",
    u"background-sync",
    u"persistent-storage",
    u"ambient-light-sensor",
    u"accelerometer",
    u"gyroscope",
    u"magnetometer",
    u"screen-wake-lock",
    u"nfc",
    u"display-capture",
    u"clipboard-read",
    u"clipboard-write",
    u"payment-handler",
    u"idle-detection",
    u"periodic-background-sync",
    u"system-wake-lock",
    u"storage-access",
    u"window-management",
    u"local-fonts",
    u"top-level-storage-access",
    u"captured-surface-control",
    u"speaker-selection",
    u"keyboard-lock",
    u"pointer-lock",
    u"fullscreen",
    u"web-app-installation",
    u"local-network-access",
    u"local-network",
    u"loopback-network",
    u"geolocation-approximate",
});

bool Enabled(v8::Isolate* isolate, RuntimeFeature feature) {
  return bindings::PerIsolateData::From(isolate)->features().IsEnabled(feature);
}

// A member of `object` as a dictionary reads it, undefined when absent.
// Returns false if its getter threw.
bool Read(v8::Isolate* isolate,
          v8::Local<v8::Object> object,
          bindings::DictionaryConversionScope& scope,
          const char* member,
          v8::Local<v8::Value>* value) {
  scope.SetCurrentPropertyName(member);
  return object
      ->Get(isolate->GetCurrentContext(),
            bindings::ToV8StringFromUtf8(isolate, member))
      .ToLocal(value);
}

// PermissionDescriptor's required member `name`, as NativeValueTraits of the
// descriptor `dictionary` reads it first, which its own members follow.
bool ReadName(v8::Isolate* isolate,
              v8::Local<v8::Object> object,
              bindings::ExceptionState& exception_state,
              std::u16string* name) {
  bindings::DictionaryConversionScope scope(isolate, "PermissionDescriptor");
  v8::Local<v8::Value> value;
  if (!Read(isolate, object, scope, "name", &value)) {
    return false;
  }
  if (value->IsUndefined()) {
    exception_state.ThrowTypeError("Required member is undefined.");
    return false;
  }
  return bindings::FromV8Enumeration(isolate, value, kPermissionNames,
                                     "PermissionName", name);
}

// A boolean member of a descriptor that inherits from PermissionDescriptor,
// false by default, read after its name as Blink's NativeValueTraits read it.
bool ReadBoolean(v8::Isolate* isolate,
                 v8::Local<v8::Object> object,
                 const char* dictionary,
                 const char* member,
                 bindings::ExceptionState& exception_state,
                 bool* result) {
  std::u16string name;
  if (!ReadName(isolate, object, exception_state, &name)) {
    return false;
  }
  bindings::DictionaryConversionScope scope(isolate, dictionary);
  v8::Local<v8::Value> value;
  if (!Read(isolate, object, scope, member, &value)) {
    return false;
  }
  *result = !value->IsUndefined() && value->BooleanValue(isolate);
  return true;
}

// Blink's ParsePermissionDescriptor(): the descriptor's kind, or nullopt if
// it threw.
std::optional<Descriptor> Parse(v8::Isolate* isolate,
                                v8::Local<v8::Object> object,
                                bindings::ExceptionState& exception_state) {
  std::u16string name;
  if (!ReadName(isolate, object, exception_state, &name)) {
    return std::nullopt;
  }
  const auto type_error = [&](std::string_view message) {
    exception_state.ThrowTypeError(message);
    return std::nullopt;
  };
  if (name == u"geolocation") {
    if (Enabled(isolate, RuntimeFeature::kApproximateGeolocationPermission) &&
        !Enabled(isolate,
                 RuntimeFeature::kApproximateGeolocationPermissionAPI)) {
      return Descriptor{Kind::kGeolocationApproximate, u"geolocation"};
    }
    return Descriptor{Kind::kGeolocation, u"geolocation"};
  }
  if (name == u"geolocation-approximate") {
    if (!Enabled(isolate,
                 RuntimeFeature::kApproximateGeolocationPermissionAPI)) {
      return type_error(
          "Permission API support for approximate geolocation is not "
          "enabled.");
    }
    return Descriptor{Kind::kGeolocationApproximate,
                      u"geolocation-approximate"};
  }
  if (name == u"notifications") {
    return Descriptor{Kind::kNotifications, u"notifications"};
  }
  if (name == u"push") {
    bool user_visible_only = false;
    if (!ReadBoolean(isolate, object, "PushPermissionDescriptor",
                     "userVisibleOnly", exception_state, &user_visible_only)) {
      return std::nullopt;
    }
    if (!user_visible_only) {
      exception_state.ThrowDOMException(
          "NotSupportedError",
          "Push Permission without userVisibleOnly:true isn't supported yet.");
      return std::nullopt;
    }
    return Descriptor{Kind::kNotifications, u"notifications"};
  }
  if (name == u"midi") {
    bool sysex = false;
    if (!ReadBoolean(isolate, object, "MidiPermissionDescriptor", "sysex",
                     exception_state, &sysex)) {
      return std::nullopt;
    }
    return Descriptor{sysex ? Kind::kMidiSysex : Kind::kMidi, u"midi"};
  }
  if (name == u"camera") {
    bool pan_tilt_zoom = false;
    if (!ReadBoolean(isolate, object, "CameraDevicePermissionDescriptor",
                     "panTiltZoom", exception_state, &pan_tilt_zoom)) {
      return std::nullopt;
    }
    return Descriptor{
        pan_tilt_zoom ? Kind::kCameraPanTiltZoom : Kind::kVideoCapture,
        u"video_capture"};
  }
  if (name == u"microphone") {
    return Descriptor{Kind::kAudioCapture, u"audio_capture"};
  }
  if (name == u"background-fetch") {
    return Descriptor{Kind::kBackgroundFetch, u"background_fetch"};
  }
  if (name == u"background-sync") {
    return Descriptor{Kind::kBackgroundSync, u"background_sync"};
  }
  if (name == u"persistent-storage") {
    return Descriptor{Kind::kDurableStorage, u"durable_storage"};
  }
  if (name == u"ambient-light-sensor" &&
      !Enabled(isolate, RuntimeFeature::kSensorExtraClasses)) {
    return type_error("GenericSensorExtraClasses flag is not enabled.");
  }
  if (name == u"ambient-light-sensor" || name == u"accelerometer" ||
      name == u"gyroscope" || name == u"magnetometer") {
    return Descriptor{Kind::kSensors, u"sensors"};
  }
  if (name == u"screen-wake-lock") {
    return Descriptor{Kind::kWakeLockScreen, u"screen_wake_lock"};
  }
  if (name == u"nfc") {
    if (!Enabled(isolate, RuntimeFeature::kWebNFC)) {
      return type_error("Web NFC is not enabled.");
    }
    return Descriptor{Kind::kNfc, u"nfc"};
  }
  if (name == u"display-capture") {
    return Descriptor{Kind::kDisplayCapture, u"display_capture"};
  }
  if (name == u"clipboard-read" || name == u"clipboard-write") {
    bool allow_without_gesture = false;
    bool allow_without_sanitization = false;
    if (!ReadBoolean(isolate, object, "ClipboardPermissionDescriptor",
                     "allowWithoutGesture", exception_state,
                     &allow_without_gesture)) {
      return std::nullopt;
    }
    {
      bindings::DictionaryConversionScope scope(
          isolate, "ClipboardPermissionDescriptor");
      v8::Local<v8::Value> value;
      if (!Read(isolate, object, scope, "allowWithoutSanitization", &value)) {
        return std::nullopt;
      }
      allow_without_sanitization =
          !value->IsUndefined() && value->BooleanValue(isolate);
    }
    // A write with a gesture and sanitized is its own kind, which Chrome
    // always grants (blink::PermissionDescriptorToPermissionType()).
    if (name == u"clipboard-write" && !allow_without_gesture &&
        !allow_without_sanitization) {
      return Descriptor{Kind::kClipboardSanitizedWrite, u"clipboard_write"};
    }
    return Descriptor{Kind::kClipboardReadWrite, name == u"clipboard-read"
                                                     ? u"clipboard_read"
                                                     : u"clipboard_write"};
  }
  if (name == u"payment-handler") {
    return Descriptor{Kind::kPaymentHandler, u"payment_handler"};
  }
  if (name == u"idle-detection") {
    return Descriptor{Kind::kIdleDetection, u"idle_detection"};
  }
  if (name == u"periodic-background-sync") {
    return Descriptor{Kind::kPeriodicBackgroundSync,
                      u"periodic_background_sync"};
  }
  if (name == u"system-wake-lock") {
    if (!Enabled(isolate, RuntimeFeature::kSystemWakeLock)) {
      return type_error("System Wake Lock is not enabled.");
    }
    return Descriptor{Kind::kWakeLockSystem, u"system_wake_lock"};
  }
  if (name == u"storage-access") {
    return Descriptor{Kind::kStorageAccessGrant, u"storage-access"};
  }
  if (name == u"window-management") {
    return Descriptor{Kind::kWindowManagement, u"window-management"};
  }
  if (name == u"local-fonts") {
    if (!Enabled(isolate, RuntimeFeature::kFontAccess)) {
      return type_error("Local Fonts Access API is not enabled.");
    }
    return Descriptor{Kind::kLocalFonts, u"local_fonts"};
  }
  if (name == u"top-level-storage-access") {
    // The descriptor reads its name again before its own member, as for the
    // other descriptors.
    std::u16string again;
    if (!ReadName(isolate, object, exception_state, &again)) {
      return std::nullopt;
    }
    std::u16string requested_origin;
    {
      bindings::DictionaryConversionScope scope(
          isolate, "TopLevelStorageAccessPermissionDescriptor");
      v8::Local<v8::Value> value;
      if (!Read(isolate, object, scope, "requestedOrigin", &value)) {
        return std::nullopt;
      }
      if (!value->IsUndefined() &&
          !bindings::FromV8USVString(isolate, value, &requested_origin)) {
        return std::nullopt;
      }
    }
    if (!GURL(base::UTF16ToUTF8(requested_origin)).is_valid()) {
      return type_error("The requested origin is invalid.");
    }
    return Descriptor{Kind::kTopLevelStorageAccess,
                      u"top-level-storage-access"};
  }
  if (name == u"captured-surface-control") {
    if (!Enabled(isolate, RuntimeFeature::kCapturedSurfaceControl)) {
      return type_error("The Captured Surface Control API is not enabled.");
    }
    return Descriptor{Kind::kCapturedSurfaceControl,
                      u"captured-surface-control"};
  }
  if (name == u"speaker-selection") {
    if (!Enabled(isolate, RuntimeFeature::kSpeakerSelection)) {
      return type_error("The Speaker Selection API is not enabled.");
    }
    return Descriptor{Kind::kSpeakerSelection, u"speaker-selection"};
  }
  if (name == u"keyboard-lock") {
    return Descriptor{Kind::kKeyboardLock, u"keyboard-lock"};
  }
  if (name == u"pointer-lock") {
    return Descriptor{Kind::kPointerLock, u"pointer-lock"};
  }
  if (name == u"fullscreen") {
    bool allow_without_gesture = false;
    if (!ReadBoolean(isolate, object, "FullscreenPermissionDescriptor",
                     "allowWithoutGesture", exception_state,
                     &allow_without_gesture)) {
      return std::nullopt;
    }
    if (!allow_without_gesture) {
      return type_error(
          "Fullscreen Permission only supports allowWithoutGesture:true.");
    }
    return Descriptor{Kind::kAutomaticFullscreen, u"fullscreen"};
  }
  if (name == u"web-app-installation") {
    if (!Enabled(isolate, RuntimeFeature::kWebAppInstallation)) {
      return type_error("The Web App Install API is not enabled.");
    }
    return Descriptor{Kind::kWebAppInstallation, u"web-app-installation"};
  }
  if (name == u"local-network-access") {
    return Descriptor{Kind::kLocalNetworkAccess, u"local-network-access"};
  }
  if (name == u"local-network") {
    return Descriptor{Kind::kLocalNetwork, u"local-network"};
  }
  return Descriptor{Kind::kLoopbackNetwork, u"loopback-network"};
}

// The feature of the permissions policy that a kind of permission needs, as
// PermissionTypeToPermissionsPolicyFeature() has it, or none.
std::string_view FeatureOf(Kind kind) {
  switch (kind) {
    case Kind::kGeolocation:
    case Kind::kGeolocationApproximate:
      return "geolocation";
    case Kind::kMidi:
    case Kind::kMidiSysex:
      return "midi";
    case Kind::kVideoCapture:
      return "camera";
    case Kind::kAudioCapture:
      return "microphone";
    case Kind::kWakeLockScreen:
      return "screen-wake-lock";
    case Kind::kDisplayCapture:
      return "display-capture";
    case Kind::kClipboardReadWrite:
      return "clipboard-read";
    case Kind::kClipboardSanitizedWrite:
      return "clipboard-write";
    case Kind::kIdleDetection:
      return "idle-detection";
    case Kind::kStorageAccessGrant:
    case Kind::kTopLevelStorageAccess:
      return "storage-access";
    case Kind::kWindowManagement:
      return "window-management";
    case Kind::kLocalFonts:
      return "local-fonts";
    case Kind::kCapturedSurfaceControl:
      return "captured-surface-control";
    case Kind::kSpeakerSelection:
      return "speaker-selection";
    case Kind::kAutomaticFullscreen:
      return "fullscreen";
    case Kind::kWebAppInstallation:
      return "web-app-installation";
    case Kind::kLocalNetworkAccess:
      return "local-network-access";
    case Kind::kLocalNetwork:
      return "local-network";
    case Kind::kLoopbackNetwork:
      return "loopback-network";
    case Kind::kNotifications:
    case Kind::kCameraPanTiltZoom:
    case Kind::kBackgroundFetch:
    case Kind::kBackgroundSync:
    case Kind::kDurableStorage:
    case Kind::kSensors:
    case Kind::kWakeLockSystem:
    case Kind::kNfc:
    case Kind::kPaymentHandler:
    case Kind::kPeriodicBackgroundSync:
    case Kind::kKeyboardLock:
    case Kind::kPointerLock:
      return {};
  }
}

// Whether the document's permissions policy withholds a kind of permission.
bool IsWithheld(Kind kind, Document& document) {
  const std::string_view feature = FeatureOf(kind);
  if (feature.empty()) {
    return false;
  }
  // LocalNetworkAccessCompatPermissionContext: either of the two that it names.
  return !document.IsFeatureEnabled(feature) ||
         (kind == Kind::kLocalNetworkAccess &&
          !document.IsFeatureEnabled("local-network") &&
          !document.IsFeatureEnabled("loopback-network"));
}

// network::IsOriginPotentiallyTrustworthy().
bool IsTrustworthy(const url::Origin& origin) {
  return !origin.opaque() && (GURL::SchemeIsCryptographic(origin.scheme()) ||
                              net::IsLocalhost(origin.GetURL()));
}

// Whether a kind of permission is asked of secure origins, as
// PermissionContextBase::IsPermissionAvailableToOrigins() has it of the
// origins that PermissionUtil::GetCanonicalOrigin() gives it: the top-level
// page's, but for the permissions that are not delegated to its frames, which
// take the document's own too, whatever its ancestors.
bool IsOfSecureOrigins(Kind kind, Window& window) {
  const bool own = kind == Kind::kNotifications ||
                   kind == Kind::kStorageAccessGrant ||
                   kind == Kind::kTopLevelStorageAccess;
  if (own && window.IsInFrame() && !IsTrustworthy(window.GetSecurityOrigin())) {
    return false;
  }
  Window* const top =
      window.GetFrame() ? window.GetFrame()->Top().DomWindow() : &window;
  return top->IsSecureContextForBindings();
}

// What Chrome's browser answers for a kind of permission in a profile that
// has granted and denied nothing: that the document's permissions policy
// withholds it, a permission context's own answer, or else its content
// setting's default. Every context is restricted to secure origins, so a page
// that is not a secure context gets "denied", but for the storage access
// grant, whose context turns that into "ask".
std::u16string_view StateOf(Kind kind, ExecutionContext& context) {
  Window* const window =
      context.IsWindow() ? static_cast<Window*>(&context) : nullptr;
  if (window && IsWithheld(kind, window->GetDocument())) {
    return u"denied";
  }
  // A worker asks as its own origin, whatever its creator's context.
  const bool secure = window ? IsOfSecureOrigins(kind, *window)
                             : IsTrustworthy(context.GetSecurityOrigin());
  if (!secure) {
    return kind == Kind::kStorageAccessGrant ? u"prompt" : u"denied";
  }
  switch (kind) {
    case Kind::kBackgroundFetch:
    case Kind::kStorageAccessGrant:
      // They answer for the top-level frame: another, as a worker, which has
      // none, gets the default, ask.
      return window && !window->IsInFrame() ? u"granted" : u"prompt";
    case Kind::kNotifications:
      // Notifications are asked for by the top-level page's origin alone.
      return window && window->IsCrossOriginToTop() ? u"denied" : u"prompt";
    case Kind::kSensors:
    case Kind::kBackgroundSync:
    case Kind::kClipboardSanitizedWrite:
    case Kind::kKeyboardLock:
    case Kind::kPaymentHandler:
    case Kind::kPointerLock:
    case Kind::kWakeLockScreen:
      return u"granted";
    case Kind::kPeriodicBackgroundSync:
    case Kind::kAutomaticFullscreen:
    case Kind::kWakeLockSystem:
    case Kind::kNfc:
      return u"denied";
    default:
      return u"prompt";
  }
}

// The permissions of Local Network Access, in the order in which the browser
// tells of a refusal: the one that was refused, and then the one that stands
// for either.
constexpr auto kLocalNetworkKinds = std::to_array<Kind>({
    Kind::kLoopbackNetwork,
    Kind::kLocalNetwork,
    Kind::kLocalNetworkAccess,
});

// Whether `kind` is one of them and `refusals` deny it, as its content setting,
// and LocalNetworkAccessCompatPermissionContext for the one that stands for
// either, which is denied as soon as one of the two is.
bool IsRefused(Kind kind, const network::LocalNetworkRefusals& refusals) {
  switch (kind) {
    case Kind::kLocalNetworkAccess:
      return refusals.local_network || refusals.loopback_network;
    case Kind::kLocalNetwork:
      return refusals.local_network;
    case Kind::kLoopbackNetwork:
      return refusals.loopback_network;
    default:
      return false;
  }
}

}  // namespace

class Permissions::PendingQuery final
    : public cppgc::GarbageCollected<PendingQuery> {
 public:
  // `question` is the number of the one that the Session has to answer, or 0
  // for a query that only waits for those before it.
  PendingQuery(v8::Isolate* isolate,
               v8::Local<v8::Promise::Resolver> resolver,
               PermissionStatusListener& listener,
               std::u16string_view state,
               uint64_t question)
      : resolver_(isolate, resolver),
        listener_(&listener),
        state_(state),
        question_(question) {}

  void Trace(cppgc::Visitor* visitor) const {
    visitor->Trace(resolver_);
    visitor->Trace(listener_);
  }

  v8::Local<v8::Promise::Resolver> resolver(v8::Isolate* isolate) const {
    return resolver_.Get(isolate);
  }
  PermissionStatusListener& listener() const { return *listener_; }
  std::u16string_view state() const { return state_; }
  uint64_t question() const { return question_; }
  void Answered() { question_ = 0; }

 private:
  const v8::TracedReference<v8::Promise::Resolver> resolver_;
  const cppgc::Member<PermissionStatusListener> listener_;
  // StateOf()'s, which is a literal.
  const std::u16string_view state_;
  uint64_t question_;
};

// static
Permissions* Permissions::Create() {
  return bindings::MakeGarbageCollected<Permissions>();
}

Permissions::Permissions() = default;
Permissions::~Permissions() = default;

const bindings::WrapperTypeInfo* Permissions::GetWrapperTypeInfo() const {
  return &bindings::V8Permissions::kWrapperTypeInfo;
}

void Permissions::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(listeners_);
  visitor->Trace(pending_);
  bindings::ScriptWrappable::Trace(visitor);
}

v8::Local<v8::Promise> Permissions::Query(
    v8::Local<v8::Object> permission,
    bindings::ExceptionState& exception_state) {
  v8::Isolate* const isolate = exception_state.GetIsolate();
  if (!ExecutionContext::OfReceiver().HasContext()) {
    exception_state.ThrowDOMException("InvalidStateError",
                                      "The document is not active");
    return v8::Local<v8::Promise>();
  }
  const std::optional<Descriptor> descriptor =
      Parse(isolate, permission, exception_state);
  if (!descriptor) {
    return v8::Local<v8::Promise>();
  }
  // The receiver's document or worker asks, whose promise it is.
  const v8::Context::Scope receiver_scope(
      bindings::ReceiverRealmScope::CreationContext(isolate));
  v8::Local<v8::Promise::Resolver> resolver;
  if (!v8::Promise::Resolver::New(isolate->GetCurrentContext())
           .ToLocal(&resolver)) {
    return v8::Local<v8::Promise>();
  }
  PermissionStatusListener& listener =
      ListenerOf(static_cast<int>(descriptor->kind), descriptor->name);
  ExecutionContext& context = ExecutionContext::Current();
  // A page that the permission is withheld from, or that is not secure, is
  // denied whatever the Session remembers.
  const std::u16string_view state = StateOf(descriptor->kind, context);
  const uint64_t question =
      std::ranges::contains(kLocalNetworkKinds, descriptor->kind) &&
              state == u"prompt"
          ? AskSession(context)
          : 0;
  if (question == 0 && pending_.empty()) {
    // Once the browser has answered, which takes a task.
    ResolveFromTaskWith(
        isolate, resolver,
        base::BindOnce(
            [](const cppgc::Persistent<Permissions>& self,
               const cppgc::Persistent<ExecutionContext>& context,
               const cppgc::Persistent<PermissionStatusListener>& listener,
               std::u16string_view state, v8::Isolate* isolate) {
              return self->NewStatus(isolate, *context, *listener, state);
            },
            cppgc::Persistent<Permissions>(this),
            cppgc::Persistent<ExecutionContext>(&context),
            cppgc::Persistent<PermissionStatusListener>(&listener), state));
  } else {
    pending_.push_back(cppgc::MakeGarbageCollected<PendingQuery>(
        isolate->GetCppHeap()->GetAllocationHandle(), isolate, resolver,
        listener, state, question));
  }
  return resolver->GetPromise();
}

PermissionStatusListener& Permissions::ListenerOf(int kind,
                                                  std::u16string_view name) {
  for (size_t i = 0; i < listeners_.size(); ++i) {
    if (listeners_[i]->kind() == kind) {
      return *listeners_[i];
    }
  }
  listeners_.push_back(cppgc::MakeGarbageCollected<PermissionStatusListener>(
      v8::Isolate::GetCurrent()->GetCppHeap()->GetAllocationHandle(), kind,
      std::u16string(name)));
  return *listeners_.back();
}

uint64_t Permissions::AskSession(ExecutionContext& context) {
  LocalNetworkPermissionHost* const host =
      context.GetLocalNetworkPermissionHost();
  if (!host) {
    return 0;
  }
  if (asked_as_.empty()) {
    context.AddContextDestroyedCallback(base::BindOnce(
        [](const cppgc::WeakPersistent<Permissions>& self,
           const cppgc::WeakPersistent<ExecutionContext>& context) {
          if (self && context) {
            self->ContextDestroyed(*context);
          }
        },
        cppgc::WeakPersistent<Permissions>(this),
        cppgc::WeakPersistent<ExecutionContext>(&context)));
  }
  const uint64_t id = context.ContextId();
  asked_as_.insert(id);
  return host->Ask(
      id, base::BindRepeating(
              [](const cppgc::WeakPersistent<Permissions>& self,
                 const cppgc::WeakPersistent<ExecutionContext>& context,
                 uint64_t asked_as, uint64_t question,
                 network::LocalNetworkRefusals refusals) {
                if (self && context) {
                  self->OnLocalNetworkPermissions(*context, asked_as, question,
                                                  refusals);
                }
              },
              cppgc::WeakPersistent<Permissions>(this),
              cppgc::WeakPersistent<ExecutionContext>(&context), id));
}

void Permissions::OnLocalNetworkPermissions(
    ExecutionContext& context,
    uint64_t asked_as,
    uint64_t question,
    network::LocalNetworkRefusals refusals) {
  if (!context.HasContext()) {
    return;
  }
  // The queues of a page that the back/forward cache keeps stand still.
  if (context.IsInBackForwardCache()) {
    context.HoldTask(
        TaskType::kPermission,
        base::BindOnce(
            [](const cppgc::WeakPersistent<Permissions>& self,
               const cppgc::WeakPersistent<ExecutionContext>& context,
               uint64_t asked_as, uint64_t question,
               network::LocalNetworkRefusals refusals) {
              if (self && context) {
                self->OnLocalNetworkPermissions(*context, asked_as, question,
                                                refusals);
              }
            },
            cppgc::WeakPersistent<Permissions>(this),
            cppgc::WeakPersistent<ExecutionContext>(&context), asked_as,
            question, refusals));
    return;
  }
  // The Session only ever adds to them, but for an origin that it no longer
  // remembers, which a later query finds out.
  refusals_ = refusals;
  for (const Kind kind : kLocalNetworkKinds) {
    // Or the policy of a document that came after the query was answered.
    if (!IsRefused(kind, refusals) && StateOf(kind, context) != u"denied") {
      continue;
    }
    for (size_t i = 0; i < listeners_.size(); ++i) {
      if (listeners_[i]->kind() == static_cast<int>(kind)) {
        if (listeners_[i]->listens_as() == asked_as) {
          listeners_[i]->OnPermissionStatusChange(u"denied");
        }
        break;
      }
    }
  }
  if (question == 0) {
    return;
  }
  for (size_t i = 0; i < pending_.size(); ++i) {
    if (pending_[i]->question() == question) {
      pending_[i]->Answered();
      break;
    }
  }
  // TaskComplete(): the answer's own task resolves the promise, so that the
  // page hears a change that comes right behind the answer as one. The queries
  // that waited for it have answers of their own in Chrome, whose tasks each
  // run what the one before left.
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::HandleScope handle_scope(isolate);
  while (!pending_.empty() && pending_[0]->question() == 0) {
    PendingQuery* const query = pending_[0];
    pending_.erase(0);
    const v8::Local<v8::Promise::Resolver> resolver = query->resolver(isolate);
    v8::Local<v8::Context> realm;
    if (resolver->GetCreationContext(isolate).ToLocal(&realm)) {
      const v8::Context::Scope context_scope(realm);
      const v8::MicrotasksScope microtasks_scope(
          realm, v8::MicrotasksScope::kRunMicrotasks);
      std::ignore = resolver->Resolve(
          realm,
          NewStatus(isolate, context, query->listener(), query->state()));
    }
  }
}

v8::Local<v8::Value> Permissions::NewStatus(v8::Isolate* isolate,
                                            ExecutionContext& context,
                                            PermissionStatusListener& listener,
                                            std::u16string_view state) {
  const Kind kind = static_cast<Kind>(listener.kind());
  listener.SetStatus(
      std::u16string(IsRefused(kind, refusals_) ? u"denied" : state));
  PermissionStatus* const status = PermissionStatus::Create(listener);
  if (std::ranges::contains(kLocalNetworkKinds, kind)) {
    if (listener.listens_as() == 0) {
      listener.StartListening(context.ContextId());
      // AddPermissionObserver(), which tells of a change since the answer. The
      // Session tells only a document that has asked, and this one may have
      // come since the query did.
      if (listener.state() == u"prompt" &&
          !asked_as_.contains(context.ContextId())) {
        AskSession(context);
      }
    }
    listener.AddObserver(*status);
  }
  return status->ToV8(isolate);
}

void Permissions::ContextDestroyed(ExecutionContext& context) {
  if (LocalNetworkPermissionHost* const host =
          context.GetLocalNetworkPermissionHost()) {
    for (const uint64_t id : asked_as_) {
      host->Forget(id);
    }
  }
  asked_as_.clear();
  pending_.clear();
  for (size_t i = 0; i < listeners_.size(); ++i) {
    listeners_[i]->ContextDestroyed();
  }
}

}  // namespace mitto
