#include "mitto/dom/public_url_manager.h"

#include <stdint.h>

#include <utility>

#include "base/functional/bind.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/dom/blob_url_registry.h"
#include "mitto/dom/execution_context.h"
#include "url/gurl.h"

namespace mitto {

// static
std::u16string PublicUrlManager::RegisterUrl(
    ExecutionContext& context,
    scoped_refptr<BlobDataHandle> blob) {
  if (!context.HasContext()) {
    return std::u16string();
  }
  BlobUrlRegistry& registry = BlobUrlRegistry::Get();
  const uint64_t context_id = context.ContextId();
  if (registry.StartObserving(context_id)) {
    context.AddContextDestroyedCallback(base::BindOnce(
        [](uint64_t id) { BlobUrlRegistry::Get().RevokeAllOf(id); },
        context_id));
  }
  return base::UTF8ToUTF16(registry.Register(std::move(blob),
                                             context.GetSecurityOrigin(),
                                             context.StorageKey(), context_id));
}

// static
void PublicUrlManager::Revoke(ExecutionContext& context, const GURL& url) {
  // A URL that cannot have been registered is left alone.
  if (!context.HasContext() || !url.SchemeIs("blob") || url.has_ref()) {
    return;
  }
  BlobUrlRegistry::Get().Revoke(url, context.GetSecurityOrigin(),
                                context.StorageKey());
}

// static
std::optional<BlobUrlRegistry::Entry> PublicUrlManager::Resolve(
    const ExecutionContext& context,
    const GURL& url) {
  // A context that has gone resolves nothing, as Blink's stopped
  // PublicURLManager does, so a Request that a removed frame's constructor
  // makes names no blob.
  if (!context.HasContext()) {
    return std::nullopt;
  }
  // The browser lets a top-level blob: document load its own URL from any
  // partition. No URL of another partition outlives the navigation to it
  // here, as a frame's go with the document it is under, where the back/
  // forward cache keeps them in Chrome, so nothing here needs that.
  return BlobUrlRegistry::Get().ResolveEntryInPartition(
      url, context.GetSecurityOrigin(), context.StorageKey());
}

}  // namespace mitto
