#include "mitto/dom/data_images.h"

#include <stddef.h>

#include "base/functional/function_ref.h"
#include "mitto/dom/document.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/remote_window.h"
#include "mitto/dom/resource.h"
#include "mitto/dom/resource_fetcher.h"
#include "mitto/dom/window.h"
#include "url/gurl.h"

namespace mitto {

namespace {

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
    if (Resource* const image =
            fetcher ? fetcher->CachedResource(url) : nullptr) {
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
    if (!first || image.Number() < first->Number()) {
      first = &image;
      requestor = &each;
    }
    is_loaded |= image.IsLoaded() && !image.ErrorOccurred();
  });
  return {.first = first, .requestor = requestor, .is_loaded = is_loaded};
}

void LoadWaitingDataImages(const Document& document, const GURL& url) {
  ForEachImage(document, url, [](const Document&, Resource& image) {
    image.StartLoadIfNeeded(/*load_blocking=*/false);
  });
}

}  // namespace mitto
