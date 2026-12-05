// What URL.createObjectURL() and revokeObjectURL() do for a context, and what
// a load of a blob: URL finds, as Blink's PublicURLManager does over the
// browser's BlobURLStore: a context registers its blob: URLs in the Page's
// registry (blob_url_registry.h), which revokes them once the context goes, as
// the browser does once a document or a worker goes.
//
// Upstream: third_party/blink/renderer/core/fileapi/public_url_manager.h
// Upstream: third_party/blink/renderer/core/fileapi/public_url_manager.cc
// Upstream: third_party/blink/renderer/core/fileapi/url_file_api.cc

#ifndef MITTO_DOM_PUBLIC_URL_MANAGER_H_
#define MITTO_DOM_PUBLIC_URL_MANAGER_H_

#include <optional>
#include <string>

#include "base/memory/scoped_refptr.h"
#include "mitto/dom/blob_data.h"
#include "mitto/dom/blob_url_registry.h"
#include "url/origin.h"

class GURL;

namespace mitto {

class ExecutionContext;

class PublicUrlManager {
 public:
  PublicUrlManager() = delete;

  // A new blob: URL of `context`'s origin for `blob`, or for nothing when
  // `blob` is null, as a MediaSource's URL is; empty in a context that has
  // gone, as Blink's stopped manager gives.
  static std::u16string RegisterUrl(ExecutionContext& context,
                                    scoped_refptr<BlobDataHandle> blob);
  // SecurityOrigin::Create() of `url` on the current thread, whose context is
  // `current`, null for none: a blob: URL's is its path's, parsed as a URL, and
  // a blob:null URL's origin is that of the context that made it, while it is
  // registered, only on that context's renderer thread, as Blink's
  // BlobURLNullOriginMap is the thread's, the worker's own or the main thread
  // of a window's process; a new opaque origin elsewhere, as for any URL of no
  // origin.
  static url::Origin OriginOf(const GURL& url, const ExecutionContext* current);
  // Revokes `url` if it is a blob: URL without a fragment of `context`'s origin
  // on its thread, by OriginOf(), that a context of `context`'s origin and
  // storage key made, as Blink's Revoke() and the
  // browser check.
  static void Revoke(ExecutionContext& context, const GURL& url);
  // What a load of `url` from `context` finds, as Resolve() asks the
  // browser's BlobURLStoreImpl::ResolveAsURLLoaderFactory(): nothing for a URL
  // of `context`'s origin that another partition made.
  static std::optional<BlobUrlRegistry::Entry> Resolve(
      const ExecutionContext& context,
      const GURL& url);
};

}  // namespace mitto

#endif  // MITTO_DOM_PUBLIC_URL_MANAGER_H_
