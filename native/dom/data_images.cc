#include "mitto/dom/data_images.h"

#include <stddef.h>

#include <functional>
#include <set>
#include <string>

#include "base/functional/function_ref.h"
#include "base/no_destructor.h"
#include "mitto/dom/document.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/remote_window.h"
#include "mitto/dom/resource.h"
#include "mitto/dom/resource_fetcher.h"
#include "mitto/dom/window.h"
#include "url/gurl.h"

namespace mitto {

namespace {

// The hashes of the URLs whose images have waited, few of which a page has, so
// that every other image loads without a look through the documents.
std::set<size_t>& UrlsOfWaitingImages() {
  static base::NoDestructor<std::set<size_t>> urls;
  return *urls;
}

size_t HashOf(const GURL& url) {
  return std::hash<std::string>()(url.possibly_invalid_spec());
}

using ImageCallback =
    base::FunctionRef<void(const Document& document, Resource& image)>;

void ForEachImageIn(const Frame& frame,
                    const RendererProcess& process,
                    const GURL& url,
                    ImageCallback callback) {
  const Window* const window = frame.DomWindow();
  if (window && window->HasDocument() &&
      IsInSameProcess(window->Process(), process)) {
    const Document& document = window->GetDocument();
    const ResourceFetcher* const fetcher = document.ExistingFetcher();
    // Another type's of the URL, such as an unused font's, waits on.
    if (Resource* const image =
            fetcher ? fetcher->CachedResource(url) : nullptr;
        image && image->GetType() == ResourceType::kImage) {
      callback(document, *image);
    }
  }
  for (size_t i = 0; i < frame.ChildCount(); ++i) {
    ForEachImageIn(*frame.ChildAt(i), process, url, callback);
  }
}

void ForEachImage(const Document& document,
                  const GURL& url,
                  ImageCallback callback) {
  const Window* const window = document.DefaultView();
  Frame* const frame = window ? window->GetFrame() : nullptr;
  if (!frame) {
    return;
  }
  const RendererProcess process = window->Process();
  ForEachImageIn(frame->Top(), process, url, callback);
  for (const Frame* const page : frame->RelatedPages()) {
    ForEachImageIn(*page, process, url, callback);
  }
}

}  // namespace

DataImage FindDataImage(const Document& document, const GURL& url) {
  const Resource* first = nullptr;
  const Document* requestor = nullptr;
  bool is_loaded = false;
  ForEachImage(document, url, [&](const Document& each, Resource& image) {
    if (image.ErrorOccurred()) {
      return;
    }
    if (!first || image.Number() < first->Number()) {
      first = &image;
      requestor = &each;
    }
    is_loaded |= image.IsLoaded();
  });
  return {.first = first, .requestor = requestor, .is_loaded = is_loaded};
}

void WillWaitForDataImage(const GURL& url) {
  UrlsOfWaitingImages().insert(HashOf(url));
}

void LoadWaitingDataImages(const Document& document, const GURL& url) {
  if (UrlsOfWaitingImages().empty() ||
      !UrlsOfWaitingImages().contains(HashOf(url))) {
    return;
  }
  ForEachImage(document, url, [](const Document&, Resource& image) {
    image.StartLoadIfNeeded(/*load_blocking=*/false);
  });
}

}  // namespace mitto
