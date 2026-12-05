// The HTML Standard's Origin: an origin that a script holds, a tuple or an
// opaque one, which it makes new, or takes with Origin.from() from a string
// that parses as a URL, from another Origin, or from one of the objects that
// Blink's DOMOriginUtils covers, and compares with another for the same origin
// or the same site, as Blink's DOMOrigin does. An opaque origin is the same
// only as itself and its copies.
//
// Upstream: third_party/blink/renderer/core/url/dom_origin.h
// Upstream: third_party/blink/renderer/core/url/dom_origin.cc
// Upstream: third_party/blink/renderer/core/url/dom_origin_utils.h
// Upstream: third_party/blink/renderer/core/frame/dom_window.cc
// Upstream: third_party/blink/renderer/core/html/html_anchor_element.cc
// Upstream: third_party/blink/renderer/core/svg/svg_a_element.cc
// Upstream: third_party/blink/renderer/core/url/url.cc
// Upstream: third_party/blink/renderer/core/workers/worker_global_scope.cc
// Upstream: third_party/blink/renderer/core/events/message_event.cc
// Upstream: third_party/blink/renderer/platform/weborigin/security_origin.cc
// Upstream: third_party/blink/renderer/platform/blob/blob_url_null_origin_map.cc
// Upstream: services/network/public/cpp/cors/origin_access_entry.cc

#ifndef MITTO_DOM_ORIGIN_H_
#define MITTO_DOM_ORIGIN_H_

#include "mitto/bindings/script_wrappable.h"
#include "url/origin.h"
#include "v8/include/v8-forward.h"
#include "v8/include/v8-local-handle.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class Origin final : public bindings::ScriptWrappable {
 public:
  explicit Origin(url::Origin origin);
  ~Origin() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  const url::Origin& origin() const { return origin_; }

  // The members of the interface.
  //
  // `new Origin()`: a new opaque origin.
  static Origin* Create();
  // Origin.from(): the origin of a string that parses as an absolute URL, of
  // an Origin, a copy of it, or of a window that the current one may access,
  // a worker's global scope, a message event that a message, not a script,
  // made, a URL object, or an <a>, <area> or SVG <a> with an href; a
  // TypeError otherwise.
  static Origin* From(v8::Local<v8::Value> value,
                      bindings::ExceptionState& exception_state);
  bool Opaque() const { return origin_.opaque(); }
  bool IsSameOrigin(const Origin* other) const;
  // SecurityOrigin::IsSameSiteWith(): both opaque and the same, or both
  // tuples of one scheme and of one registrable domain, or of one host where
  // the host has none, such as an IP address or a public suffix.
  bool IsSameSite(const Origin* other) const;

 private:
  const url::Origin origin_;
};

}  // namespace mitto

#endif  // MITTO_DOM_ORIGIN_H_
