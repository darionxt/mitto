// The HTML Standard's Navigator, a window's `navigator`, with what the
// Session's Persona says of the browser, its user agent, client hints and
// languages, and what its Machine says of the computer: processors, memory and
// touch points, and the PDF viewer's plugins, and sendBeacon(). Its other
// members are Known Gaps.
//
// Upstream: third_party/blink/renderer/core/frame/navigator.cc
// Upstream: third_party/blink/renderer/core/frame/navigator_id.cc
// Upstream: third_party/blink/renderer/core/frame/navigator_language.cc
// Upstream: third_party/blink/renderer/core/frame/navigator_device_memory.cc
// Upstream: third_party/blink/renderer/core/frame/navigator_concurrent_hardware.cc
// Upstream: third_party/blink/renderer/core/frame/navigator_ua.cc
// Upstream: third_party/blink/renderer/core/execution_context/navigator_base.cc
// Upstream: third_party/blink/renderer/modules/plugins/navigator_plugins.cc
// Upstream: third_party/blink/renderer/modules/gamepad/navigator_gamepad.cc
// Upstream: device/gamepad/public/cpp/gamepads.h
// Upstream: third_party/blink/renderer/modules/beacon/navigator_beacon.cc
// Upstream: third_party/blink/renderer/core/loader/ping_loader.cc
// Upstream: third_party/blink/renderer/core/loader/beacon_data.cc

#ifndef MITTO_DOM_NAVIGATOR_H_
#define MITTO_DOM_NAVIGATOR_H_

#include <stddef.h>
#include <stdint.h>

#include <optional>
#include <string>
#include <vector>

#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/page_messages.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-container.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-promise.h"
#include "v8/include/v8-traced-handle.h"

namespace mitto {

class CredentialsContainer;
class Geolocation;
class Keyboard;
class MediaDevices;
class MimeTypeArray;
class LockManager;
class NavigatorUAData;
class NetworkInformation;
class Permissions;
class PluginArray;
class StorageBucketManager;
class StorageManager;
class Window;

class Navigator final : public bindings::ScriptWrappable {
 public:
  // What `start` says of the browser and the machine, with `connection` for
  // the window's document, of `window`, or of none behind a worker's.
  static Navigator* Create(const PageStart& start,
                           const PageConnection& connection,
                           Window* window);

  Navigator(const PageStart& start,
            const PageConnection& connection,
            Window* window);
  ~Navigator() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  uint64_t HardwareConcurrency() const;
  bool CookieEnabled() const;
  std::u16string AppCodeName() const;
  std::u16string AppName() const;
  std::u16string AppVersion() const;
  std::u16string Platform() const;
  std::u16string Product() const;
  std::u16string ProductSub() const;
  std::u16string UserAgent() const;
  std::u16string Vendor() const;
  std::u16string VendorSub() const;
  std::u16string Language() const;
  // The same frozen array each time, as [CachedAttribute] keeps it.
  v8::Local<v8::Value> Languages();
  bool OnLine() const;
  bool Webdriver() const;
  bool PdfViewerEnabled() const;
  // The same object each time, [SameObject], made the first time a page asks,
  // as NavigatorPlugins keeps them.
  PluginArray* Plugins();
  MimeTypeArray* MimeTypes();
  bool JavaEnabled() const;
  NetworkInformation* Connection();
  float DeviceMemory() const;
  // A new object each time, as Blink makes one.
  NavigatorUAData* UserAgentData() const;
  // The window's Web Locks, made the first time.
  mitto::LockManager* Locks();
  int32_t MaxTouchPoints() const;
  std::optional<std::u16string> DoNotTrack() const;
  // [SameObject], each made the first time a page asks.
  mitto::Permissions* Permissions();
  mitto::Geolocation* Geolocation();
  StorageManager* Storage();
  StorageBucketManager* StorageBuckets();
  // The Credential Management API's container, [SameObject], made the first
  // time a page asks.
  CredentialsContainer* Credentials();
  // Whether the browser holds a WebAuthn request of the container's.
  bool HasPublicKeyRequest() const;
  // How many of navigator.geolocation's requests wait on a timer.
  size_t GeolocationTimerCount() const;
  // A new array each time, of kItemsLengthCap nulls: no gamepad is there. It
  // throws where the document's permissions policy withholds them.
  std::vector<bindings::ScriptWrappable*> GetGamepads(
      bindings::ExceptionState& exception_state) const;
  // The same promise each time, which resolves from a task of its own with
  // the BatteryManager once the device service gives its first reading.
  v8::Local<v8::Promise> GetBattery();
  // [SameObject], made the first time a page asks.
  mitto::Keyboard* Keyboard();
  // [SameObject], of the Machine's media devices.
  mitto::MediaDevices* MediaDevices();
  // NavigatorCPUPerformance: Chrome's tier of the processors, from their
  // number, as content::cpu_performance gives it for an AMD or Intel CPU of
  // none of the models it singles out.
  uint16_t CpuPerformance() const;
  // Sends `data` to `url` in a POST that outlives the document, as Blink's
  // NavigatorBeacon does, and returns whether it went: false for a detached
  // window, and for one past the keepalive quota of the document's requests.
  bool SendBeacon(
      const std::u16string& url,
      const std::optional<
          bindings::
              ReadableStreamOrBlobOrArrayBufferOrArrayBufferViewOrFormDataOrURLSearchParamsOrUSVString>&
          data,
      bindings::ExceptionState& exception_state);
  // NavigatorContentUtils: the navigator's window's checks of the scheme and
  // the URL, each refusal thrown as Chrome throws it
  // (navigator_content_utils.h). A call that passes asks Chrome's browser for
  // what the page never sees, so it does nothing more.
  void RegisterProtocolHandler(const std::u16string& scheme,
                               const std::u16string& url,
                               bindings::ExceptionState& exception_state);
  void UnregisterProtocolHandler(const std::u16string& scheme,
                                 const std::u16string& url,
                                 bindings::ExceptionState& exception_state);

 private:
  const cppgc::Member<Window> window_;
  const PageNavigator navigator_;
  // navigator.languages, from the languages of Chrome's setting, or the
  // Persona's locale for none.
  const std::vector<std::u16string> languages_;
  const int processors_;
  const int memory_;
  const int touch_points_;
  const PageConnection connection_values_;
  const PageMediaDevices media_devices_;
  const std::string effective_type_;
  v8::TracedReference<v8::Array> languages_array_;
  v8::TracedReference<v8::Promise> battery_promise_;
  cppgc::Member<NetworkInformation> connection_;
  cppgc::Member<PluginArray> plugins_;
  cppgc::Member<MimeTypeArray> mime_types_;
  cppgc::Member<mitto::Permissions> permissions_;
  cppgc::Member<mitto::Geolocation> geolocation_;
  cppgc::Member<StorageManager> storage_;
  cppgc::Member<StorageBucketManager> storage_buckets_;
  cppgc::Member<mitto::Keyboard> keyboard_;
  cppgc::Member<mitto::MediaDevices> media_devices_object_;
  cppgc::Member<mitto::LockManager> locks_;
  cppgc::Member<CredentialsContainer> credentials_;
};

}  // namespace mitto

#endif  // MITTO_DOM_NAVIGATOR_H_
