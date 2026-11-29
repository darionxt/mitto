#include "mitto/dom/request.h"

#include <stdint.h>

#include <limits>
#include <utility>
#include <variant>
#include <vector>

#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_messages.h"
#include "mitto/bindings/v8_blob.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/bindings/v8_form_data.h"
#include "mitto/bindings/v8_readable_stream.h"
#include "mitto/bindings/v8_request.h"
#include "mitto/bindings/v8_url_search_params.h"
#include "mitto/dom/abort_signal.h"
#include "mitto/dom/blob.h"
#include "mitto/dom/blob_bytes_consumer.h"
#include "mitto/dom/blob_data.h"
#include "mitto/dom/blob_url_registry.h"
#include "mitto/dom/body_stream_buffer.h"
#include "mitto/dom/bytes_consumer.h"
#include "mitto/dom/document.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/form_data.h"
#include "mitto/dom/form_data_bytes_consumer.h"
#include "mitto/dom/headers.h"
#include "mitto/dom/public_url_manager.h"
#include "mitto/dom/readable_stream.h"
#include "mitto/dom/url_search_params.h"
#include "mitto/header_rules.h"
#include "url/origin.h"
#include "url/url_constants.h"
#include "v8/include/v8-array-buffer.h"
#include "v8/include/v8-isolate.h"

namespace mitto {
namespace {

// The Fetch Standard's normalize: the methods that it writes in upper case
// however they are given.
std::string NormalizeMethod(const std::string& method) {
  for (const std::string_view normalized :
       {"DELETE", "GET", "HEAD", "OPTIONS", "POST", "PUT"}) {
    if (base::EqualsCaseInsensitiveASCII(method, normalized)) {
      return std::string(normalized);
    }
  }
  return method;
}

// Whether `init` sets a member whose behaviour the Runtime lacks, to a value
// other than its default.
bool HasMissingMember(const bindings::RequestInit& init) {
  return init.ad_auction_headers.has_value() ||
         (init.target_address_space &&
          *init.target_address_space != u"unknown") ||
         init.private_token.has_value() || init.retry_options.has_value();
}

// Whether `origin` made `url`, as SecurityOrigin::Create() reads it: a blob:
// URL of an opaque origin is of the origin that registered it.
bool IsSameOriginWithUrl(const url::Origin& origin, const GURL& url) {
  if (url.SchemeIsBlob()) {
    if (const std::optional<BlobUrlRegistry::Entry> entry =
            BlobUrlRegistry::Get().ResolveEntry(url)) {
      return origin.IsSameOriginWith(entry->origin);
    }
  }
  return origin.IsSameOriginWith(url);
}

// Whether `init` has any member, which resets what a Request takes from
// another.
bool AreAnyMembersPresent(const bindings::RequestInit& init) {
  return init.method || init.headers || init.body || init.referrer ||
         init.referrer_policy || init.mode || init.target_address_space ||
         init.credentials || init.cache || init.redirect || init.integrity ||
         init.keepalive || init.ad_auction_headers || init.priority ||
         init.signal || init.duplex || init.private_token || init.retry_options;
}

FetchMode ModeFromString(std::u16string_view mode) {
  if (mode == u"same-origin") {
    return FetchMode::kSameOrigin;
  }
  if (mode == u"no-cors") {
    return FetchMode::kNoCors;
  }
  return FetchMode::kCors;
}

FetchCacheMode CacheModeFromString(std::u16string_view cache) {
  static constexpr std::pair<std::u16string_view, FetchCacheMode> kModes[] = {
      {u"no-store", FetchCacheMode::kNoStore},
      {u"reload", FetchCacheMode::kReload},
      {u"no-cache", FetchCacheMode::kNoCache},
      {u"force-cache", FetchCacheMode::kForceCache},
      {u"only-if-cached", FetchCacheMode::kOnlyIfCached},
  };
  for (const auto& [name, mode] : kModes) {
    if (cache == name) {
      return mode;
    }
  }
  return FetchCacheMode::kDefault;
}

FetchRedirectMode RedirectModeFromString(std::u16string_view redirect) {
  if (redirect == u"error") {
    return FetchRedirectMode::kError;
  }
  if (redirect == u"manual") {
    return FetchRedirectMode::kManual;
  }
  return FetchRedirectMode::kFollow;
}

FetchCredentialsMode CredentialsFromString(std::u16string_view credentials) {
  if (credentials == u"omit") {
    return FetchCredentialsMode::kOmit;
  }
  if (credentials == u"include") {
    return FetchCredentialsMode::kInclude;
  }
  return FetchCredentialsMode::kSameOrigin;
}

}  // namespace

BodyStreamBuffer* ExtractBody(v8::Isolate* isolate,
                              v8::Local<v8::Value> value,
                              std::optional<std::string>* content_type,
                              bindings::ExceptionState& exception_state,
                              uint64_t* length) {
  uint64_t ignored_length = 0;
  if (!length) {
    length = &ignored_length;
  }
  if (Blob* const blob = bindings::V8Blob::ToWrappable(isolate, value)) {
    *length = blob->GetBlobDataHandle()->size();
    if (!blob->GetBlobDataHandle()->GetType().empty()) {
      *content_type = blob->GetBlobDataHandle()->GetType();
    }
    return BodyStreamBuffer::Create(
        isolate,
        bindings::MakeGarbageCollected<BlobBytesConsumer>(
            &ExecutionContext::Current(), blob->GetBlobDataHandle()),
        /*signal=*/nullptr);
  }
  if (FormData* const form_data =
          bindings::V8FormData::ToWrappable(isolate, value)) {
    FormData::MultipartBody body = form_data->EncodeMultiPartFormData();
    *content_type = body.ContentType();
    *length = body.bytes.size();
    if (!body.has_files) {
      return BodyStreamBuffer::Create(
          isolate,
          bindings::MakeGarbageCollected<FormDataBytesConsumer>(
              std::move(body.bytes)),
          /*signal=*/nullptr);
    }
    // Blink reads a body with a file's bytes in it as a blob of the whole
    // body, as DataAndEncodedFileOrBlobBytesConsumer does.
    return BodyStreamBuffer::Create(
        isolate,
        bindings::MakeGarbageCollected<BlobBytesConsumer>(
            &ExecutionContext::Current(),
            BlobDataHandle::Create(std::move(body.bytes), body.ContentType())),
        /*signal=*/nullptr);
  }
  if (URLSearchParams* const params =
          bindings::V8URLSearchParams::ToWrappable(isolate, value)) {
    *content_type = "application/x-www-form-urlencoded;charset=UTF-8";
    std::string encoded = base::UTF16ToUTF8(params->ToString());
    *length = encoded.size();
    return BodyStreamBuffer::Create(
        isolate,
        bindings::MakeGarbageCollected<FormDataBytesConsumer>(
            std::move(encoded)),
        /*signal=*/nullptr);
  }
  std::string bytes;
  if (value->IsArrayBuffer()) {
    const std::shared_ptr<v8::BackingStore> store =
        value.As<v8::ArrayBuffer>()->GetBackingStore();
    if (store->ByteLength() > std::numeric_limits<uint32_t>::max()) {
      exception_state.ThrowRangeError(
          "The provided ArrayBuffer exceeds the maximum supported size");
      return nullptr;
    }
    bytes.assign(static_cast<const char*>(store->Data()), store->ByteLength());
    *length = bytes.size();
  } else if (value->IsArrayBufferView()) {
    const v8::Local<v8::ArrayBufferView> view = value.As<v8::ArrayBufferView>();
    if (view->ByteLength() > std::numeric_limits<uint32_t>::max()) {
      exception_state.ThrowRangeError(
          "The provided ArrayBufferView exceeds the maximum supported size");
      return nullptr;
    }
    bytes.resize(view->ByteLength());
    view->CopyContents(bytes.data(), bytes.size());
    *length = bytes.size();
  } else {
    // What the page's own conversion throws reaches the caller through
    // `exception_state`.
    const bindings::TryRethrowScope rethrow_scope(isolate, exception_state);
    std::u16string text;
    if (!bindings::FromV8USVString(isolate, value, &text)) {
      return nullptr;
    }
    *content_type = "text/plain;charset=UTF-8";
    *length = text.size();
    bytes = base::UTF16ToUTF8(text);
  }
  return BodyStreamBuffer::Create(
      isolate,
      bindings::MakeGarbageCollected<FormDataBytesConsumer>(std::move(bytes)),
      /*signal=*/nullptr);
}

// static
Request* Request::Create(const bindings::RequestOrUSVString& input,
                         const bindings::RequestInit& init,
                         bindings::ExceptionState& exception_state) {
  return Create(input, init, ExecutionContext::Current(), exception_state);
}

// static
Request* Request::Create(const bindings::RequestOrUSVString& input,
                         const bindings::RequestInit& init,
                         ExecutionContext& context,
                         bindings::ExceptionState& exception_state) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  Request* const request = bindings::MakeGarbageCollected<Request>();
  Request* const input_request = std::holds_alternative<Request*>(input)
                                     ? std::get<Request*>(input)
                                     : nullptr;
  // The signal that the new one's follows: the input's, or init's, which may
  // be null.
  AbortSignal* signal = nullptr;
  if (input_request) {
    request->url_ = input_request->url_;
    request->method_ = input_request->method_;
    request->mode_ = input_request->mode_;
    request->credentials_ = input_request->credentials_;
    request->referrer_ = input_request->referrer_;
    request->referrer_policy_ = input_request->referrer_policy_;
    request->priority_ = input_request->priority_;
    request->keepalive_ = input_request->keepalive_;
    request->cache_mode_ = input_request->cache_mode_;
    request->redirect_mode_ = input_request->redirect_mode_;
    request->integrity_ = input_request->integrity_;
    request->blob_url_handle_ = input_request->blob_url_handle_;
    request->blob_url_origin_ = input_request->blob_url_origin_;
    signal = input_request->signal_.Get();
  } else {
    // The API base URL: the document's base URL, against which the input
    // parses as the URL Standard has it, with its query in UTF-8 whatever the
    // document's encoding, as Blink's KURL(base_url, input) does.
    const std::u16string& input_string = std::get<std::u16string>(input);
    const GURL parsed =
        ExecutionContext::Current().BaseUrl().Resolve(input_string);
    if (!parsed.is_valid()) {
      exception_state.ThrowTypeError(base::StrCat(
          {"Failed to parse URL from ", base::UTF16ToUTF8(input_string)}));
      return nullptr;
    }
    if (parsed.has_username() || parsed.has_password()) {
      exception_state.ThrowTypeError(
          base::StrCat({"Request cannot be constructed from a URL that "
                        "includes credentials: ",
                        base::UTF16ToUTF8(input_string)}));
      return nullptr;
    }
    request->url_ = parsed;
    // Parsing resolves a blob: URL, so that fetching it works after it is
    // revoked, as long as it named a blob of the context's partition when the
    // Request was made. Its origin is what SecurityOrigin::Create() reads,
    // from any partition, so that one of another partition fails as late as
    // in Chrome, at the browser's loader.
    if (parsed.SchemeIsBlob()) {
      if (std::optional<BlobUrlRegistry::Entry> entry =
              BlobUrlRegistry::Get().ResolveEntry(parsed)) {
        request->blob_url_origin_ = std::move(entry->origin);
      }
      if (std::optional<BlobUrlRegistry::Entry> entry =
              PublicUrlManager::Resolve(context, parsed)) {
        request->blob_url_handle_ = std::move(entry->blob);
      }
    }
  }
  // The document's, or the worker's.
  ExecutionContext& document = ExecutionContext::Current();
  if (AreAnyMembersPresent(init)) {
    request->referrer_ = kClientReferrer;
    request->referrer_policy_ = FetchReferrerPolicy::kDefault;
  }
  if (init.referrer) {
    if (init.referrer->empty()) {
      request->referrer_ = kNoReferrer;
    } else {
      const GURL parsed = document.BaseUrl().Resolve(*init.referrer);
      if (!parsed.is_valid()) {
        exception_state.ThrowTypeError(
            base::StrCat({"Referrer '", base::UTF16ToUTF8(*init.referrer),
                          "' is not a valid URL."}));
        return nullptr;
      }
      // about:client, or a URL of another origin than the document's, leaves
      // the document's URL. The origin is the context's, which a frame's
      // about:blank takes from its parent or initiator.
      const bool is_client = parsed.SchemeIs(url::kAboutScheme) &&
                             parsed.host().empty() &&
                             parsed.path() == "client";
      request->referrer_ =
          is_client ||
                  !IsSameOriginWithUrl(document.GetSecurityOrigin(), parsed)
              ? std::string(kClientReferrer)
              : parsed.spec();
    }
  }
  if (init.referrer_policy) {
    request->referrer_policy_ =
        FetchReferrerPolicyFromString(*init.referrer_policy);
  }
  if (init.mode && *init.mode == u"navigate") {
    exception_state.ThrowTypeError(
        "Cannot construct a Request with a RequestInit whose mode member is "
        "set as 'navigate'.");
    return nullptr;
  }
  if (HasMissingMember(init)) {
    exception_state.ThrowTypeError(
        bindings::ExceptionMessages::NotImplemented());
    return nullptr;
  }
  if (init.mode) {
    request->mode_ = ModeFromString(*init.mode);
  }
  if (init.priority) {
    request->priority_ = FetchPriorityHintFromAttribute(*init.priority);
  }
  if (init.credentials) {
    request->credentials_ = CredentialsFromString(*init.credentials);
  }
  if (init.cache) {
    request->cache_mode_ = CacheModeFromString(*init.cache);
  }
  if (request->cache_mode_ == FetchCacheMode::kOnlyIfCached &&
      request->mode_ != FetchMode::kSameOrigin) {
    exception_state.ThrowTypeError(
        "'only-if-cached' can be set only with 'same-origin' mode");
    return nullptr;
  }
  if (init.redirect) {
    request->redirect_mode_ = RedirectModeFromString(*init.redirect);
  }
  if (init.integrity) {
    request->integrity_ = *init.integrity;
  }
  if (init.keepalive) {
    request->keepalive_ = *init.keepalive;
  }
  if (init.method) {
    const std::string& method = *init.method;
    if (!IsHttpToken(method)) {
      exception_state.ThrowTypeError(
          base::StrCat({"'", method, "' is not a valid HTTP method."}));
      return nullptr;
    }
    if (IsForbiddenMethod(method)) {
      exception_state.ThrowTypeError(
          base::StrCat({"'", method, "' HTTP method is unsupported."}));
      return nullptr;
    }
    request->method_ = NormalizeMethod(method);
  }
  if (init.signal) {
    signal = *init.signal;
  }
  // A new dependent signal that follows it, as Blink makes before the
  // Request.
  std::vector<AbortSignal*> signals;
  if (signal) {
    signals.push_back(signal);
  }
  request->signal_ = AbortSignal::CreateComposite(signals);
  // A request of mode no-cors takes only a CORS-safelisted method, and only
  // no-CORS-safelisted header lines.
  if (request->mode_ == FetchMode::kNoCors &&
      !IsCorsSafelistedMethod(request->method_)) {
    exception_state.ThrowTypeError(base::StrCat(
        {"'", request->method_, "' is unsupported in no-cors mode."}));
    return nullptr;
  }
  request->headers_ = Headers::Create(request->mode_ == FetchMode::kNoCors
                                          ? Headers::Guard::kRequestNoCors
                                          : Headers::Guard::kRequest);
  if (init.headers) {
    request->headers_->FillWith(*init.headers, exception_state);
  } else if (input_request && AreAnyMembersPresent(init)) {
    for (const auto& [name, value] : input_request->headers_->list()) {
      request->headers_->Append(name, value, exception_state);
    }
  } else if (input_request) {
    // The input's list as it is, such as one from a cache, whose mode keeps
    // scripts from adding some of its lines.
    const Headers::Guard guard = request->headers_->guard();
    request->headers_ = input_request->headers_->Clone();
    request->headers_->set_guard(guard);
  }
  if (exception_state.HadException()) {
    return nullptr;
  }
  // The input's body, if it is a Request.
  BodyStreamBuffer* const input_body =
      input_request ? input_request->body_buffer_.Get() : nullptr;
  const bool has_init_body = init.body && !(*init.body)->IsNullOrUndefined();
  if ((has_init_body || input_body) &&
      (request->method_ == "GET" || request->method_ == "HEAD")) {
    exception_state.ThrowTypeError(
        "Request with GET/HEAD method cannot have body.");
    return nullptr;
  }
  BodyStreamBuffer* body = input_body;
  request->body_length_ = input_request ? input_request->body_length_ : 0;
  if (has_init_body) {
    ReadableStream* const stream =
        bindings::V8ReadableStream::ToWrappable(isolate, *init.body);
    // Extracting a body with the keepalive flag set throws for a stream.
    if (init.keepalive && *init.keepalive && stream) {
      exception_state.ThrowTypeError(
          "Keepalive request cannot have a ReadableStream body.");
      return nullptr;
    }
    std::optional<std::string> content_type;
    if (stream) {
      if (stream->IsDisturbed()) {
        exception_state.ThrowTypeError(
            "The provided ReadableStream is disturbed");
        return nullptr;
      }
      if (stream->IsLocked()) {
        exception_state.ThrowTypeError("The provided ReadableStream is locked");
        return nullptr;
      }
      body = bindings::MakeGarbageCollected<BodyStreamBuffer>(isolate, stream);
      request->body_length_ = 0;
    } else {
      body = ExtractBody(isolate, *init.body, &content_type, exception_state,
                         &request->body_length_);
      if (!body) {
        return nullptr;
      }
    }
    // Through the guard, as Blink's append() goes, so that a request of mode
    // no-cors takes only a CORS-safelisted type.
    if (content_type && !request->headers_->GetValue("content-type")) {
      request->headers_->Append("Content-Type", *content_type, exception_state);
      if (exception_state.HadException()) {
        return nullptr;
      }
    }
  }
  // A body whose source is null, a stream's.
  if (body && body->IsMadeFromReadableStream()) {
    if (has_init_body && !init.duplex) {
      exception_state.ThrowTypeError(
          "The `duplex` member must be specified for a request with a "
          "streaming body");
      return nullptr;
    }
    if (request->mode_ != FetchMode::kSameOrigin &&
        request->mode_ != FetchMode::kCors) {
      exception_state.ThrowTypeError(
          "If request is made from ReadableStream, mode should "
          "be\"same-origin\" or \"cors\"");
      return nullptr;
    }
    // "Set this's request's use-CORS-preflight flag": Blink's mode
    // cors-with-forced-preflight, which reads as "cors", even of a request
    // of mode same-origin. The Session makes the preflight of a fetch()
    // whose body streams.
    request->mode_ = FetchMode::kCors;
  }
  if (input_body == body && input_request &&
      (input_request->IsBodyUsed() || input_request->IsBodyLocked())) {
    exception_state.ThrowTypeError(
        "Cannot construct a Request with a Request object that has already "
        "been used.");
    return nullptr;
  }
  // Without a body of init's, the input's goes through a proxy, which leaves
  // the input's stream locked and disturbed.
  if (body && body == input_body) {
    body = input_body->CreateProxy(exception_state);
    if (exception_state.HadException()) {
      return nullptr;
    }
  }
  request->body_buffer_ = body;
  return request;
}

BodyStreamBuffer* Request::PassBody(bindings::ExceptionState& exception_state) {
  BodyStreamBuffer* const body = body_buffer_.Get();
  if (body) {
    v8::Isolate* const isolate = v8::Isolate::GetCurrent();
    body_buffer_ = BodyStreamBuffer::Create(
        isolate, BytesConsumer::CreateClosed(), /*signal=*/nullptr);
    body_buffer_->CloseAndLockAndDisturb(exception_state);
  }
  return body;
}

// static
Request* Request::CreateFromStored(
    GURL url,
    std::string method,
    const std::vector<std::pair<std::string, std::string>>& headers) {
  Request* const request = bindings::MakeGarbageCollected<Request>();
  request->url_ = std::move(url);
  request->method_ = std::move(method);
  // The rest is what network.mojom.FetchAPIRequest has where nothing sets it.
  request->mode_ = FetchMode::kNoCors;
  request->credentials_ = FetchCredentialsMode::kOmit;
  request->referrer_ = kNoReferrer;
  request->signal_ = AbortSignal::CreateComposite({});
  request->headers_ = Headers::Create(Headers::Guard::kRequest);
  for (const auto& [name, value] : headers) {
    request->headers_->AppendLine(name, value);
  }
  return request;
}

Request::Request() = default;
Request::~Request() = default;

std::u16string Request::Referrer() const {
  return base::UTF8ToUTF16(referrer_);
}

std::u16string Request::GetReferrerPolicy() const {
  switch (referrer_policy_) {
    case FetchReferrerPolicy::kDefault:
      return std::u16string();
    case FetchReferrerPolicy::kNoReferrer:
      return u"no-referrer";
    case FetchReferrerPolicy::kNoReferrerWhenDowngrade:
      return u"no-referrer-when-downgrade";
    case FetchReferrerPolicy::kOrigin:
      return u"origin";
    case FetchReferrerPolicy::kOriginWhenCrossOrigin:
      return u"origin-when-cross-origin";
    case FetchReferrerPolicy::kSameOrigin:
      return u"same-origin";
    case FetchReferrerPolicy::kStrictOrigin:
      return u"strict-origin";
    case FetchReferrerPolicy::kStrictOriginWhenCrossOrigin:
      return u"strict-origin-when-cross-origin";
    case FetchReferrerPolicy::kUnsafeUrl:
      return u"unsafe-url";
  }
}

std::u16string Request::Mode() const {
  switch (mode_) {
    case FetchMode::kCors:
      return u"cors";
    case FetchMode::kSameOrigin:
      return u"same-origin";
    case FetchMode::kNoCors:
      return u"no-cors";
  }
}

std::u16string Request::Integrity() const {
  return integrity_;
}

std::u16string Request::Cache() const {
  switch (cache_mode_) {
    case FetchCacheMode::kDefault:
      return u"default";
    case FetchCacheMode::kNoStore:
      return u"no-store";
    case FetchCacheMode::kReload:
      return u"reload";
    case FetchCacheMode::kNoCache:
      return u"no-cache";
    case FetchCacheMode::kForceCache:
      return u"force-cache";
    case FetchCacheMode::kOnlyIfCached:
      return u"only-if-cached";
  }
}

std::u16string Request::Redirect() const {
  switch (redirect_mode_) {
    case FetchRedirectMode::kFollow:
      return u"follow";
    case FetchRedirectMode::kError:
      return u"error";
    case FetchRedirectMode::kManual:
      return u"manual";
  }
}

std::u16string Request::Credentials() const {
  switch (credentials_) {
    case FetchCredentialsMode::kOmit:
      return u"omit";
    case FetchCredentialsMode::kSameOrigin:
      return u"same-origin";
    case FetchCredentialsMode::kInclude:
      return u"include";
  }
}

Request* Request::Clone(bindings::ExceptionState& exception_state) {
  if (IsBodyLocked() || IsBodyUsed()) {
    exception_state.ThrowTypeError("Request body is already used");
    return nullptr;
  }
  Request* const request = bindings::MakeGarbageCollected<Request>();
  // FetchRequestData::Clone(): the body goes to both through a tee.
  if (body_buffer_) {
    BodyStreamBuffer* branch1 = nullptr;
    BodyStreamBuffer* branch2 = nullptr;
    body_buffer_->Tee(&branch1, &branch2, exception_state);
    if (exception_state.HadException()) {
      return nullptr;
    }
    body_buffer_ = branch1;
    request->body_buffer_ = branch2;
    request->body_length_ = body_length_;
  }
  request->url_ = url_;
  request->method_ = method_;
  request->headers_ = headers_->Clone();
  request->mode_ = mode_;
  request->credentials_ = credentials_;
  request->referrer_ = referrer_;
  request->referrer_policy_ = referrer_policy_;
  request->priority_ = priority_;
  request->keepalive_ = keepalive_;
  request->cache_mode_ = cache_mode_;
  request->redirect_mode_ = redirect_mode_;
  request->integrity_ = integrity_;
  request->blob_url_handle_ = blob_url_handle_;
  request->blob_url_origin_ = blob_url_origin_;
  request->signal_ = AbortSignal::CreateComposite({signal_.Get()});
  return request;
}

std::string Request::ContentType() const {
  return headers_->GetValue("content-type").value_or("");
}

BodyStreamBuffer* Request::BodyBuffer() const {
  return body_buffer_.Get();
}

const bindings::WrapperTypeInfo* Request::GetWrapperTypeInfo() const {
  return &bindings::V8Request::kWrapperTypeInfo;
}

void Request::Trace(cppgc::Visitor* visitor) const {
  bindings::ScriptWrappable::Trace(visitor);
  visitor->Trace(headers_);
  visitor->Trace(body_buffer_);
  visitor->Trace(signal_);
}

std::u16string Request::Url() const {
  return base::UTF8ToUTF16(url_.spec());
}

}  // namespace mitto
