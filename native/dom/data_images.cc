#include "mitto/dom/data_images.h"

#include <stddef.h>

#include <vector>

#include "base/functional/function_ref.h"
#include "base/no_destructor.h"
#include "mitto/dom/document.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/remote_window.h"
#include "mitto/dom/resource.h"
#include "mitto/dom/resource_fetcher.h"
#include "mitto/dom/window.h"
#include "url/gurl.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {

namespace {

// An image of a data: URL that waited for its place when it was put here.
struct WaitingImage {
  cppgc::WeakPersistent<Resource> image;
  cppgc::WeakPersistent<const Document> document;
};

// The images that wait, few of which a page has, so that every other image
// loads without a look through the documents. Those that have gone or loaded
// leave it from time to time.
std::vector<WaitingImage>& WaitingImages() {
  static base::NoDestructor<std::vector<WaitingImage>> images;
  return *images;
}

void ForgetImagesThatWaitNoMore() {
  std::erase_if(WaitingImages(), [](const WaitingImage& each) {
    return !each.image || !each.image->StillNeedsLoad() || !each.document ||
           !each.document->IsCurrentDocumentOfItsWindow();
  });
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

void DataImageWillWait(const Document& document, Resource& image) {
  std::vector<WaitingImage>& images = WaitingImages();
  if (images.size() == images.capacity()) {
    ForgetImagesThatWaitNoMore();
  }
  images.push_back({.image = &image, .document = &document});
}

void LoadWaitingDataImages(const Document& document, const GURL& url) {
  const Window* const window = document.DefaultView();
  if (!window || WaitingImages().empty()) {
    return;
  }
  ForgetImagesThatWaitNoMore();
  const RendererProcess process = window->Process();
  std::vector<cppgc::Persistent<Resource>> images;
  for (const WaitingImage& each : WaitingImages()) {
    if (each.image->Url() == url && each.image->HasClients() &&
        IsInSameProcess(each.document->DefaultView()->Process(), process)) {
      images.emplace_back(each.image.Get());
    }
  }
  for (const cppgc::Persistent<Resource>& image : images) {
    image->StartLoadIfNeeded(/*load_blocking=*/false);
  }
}

}  // namespace mitto
