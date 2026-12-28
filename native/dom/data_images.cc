#include "mitto/dom/data_images.h"

#include <stddef.h>

#include <algorithm>
#include <functional>
#include <map>
#include <string>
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

// The images that wait, few of which a page has, by the hashes of their URLs,
// so that an image of any other URL loads without a look at them.
struct WaitingImages {
  std::multimap<size_t, WaitingImage> images;
  // How many there may be before those that have gone or loaded leave.
  size_t limit = 16;
};

WaitingImages& ImagesThatWait() {
  static base::NoDestructor<WaitingImages> images;
  return *images;
}

size_t HashOf(const GURL& url) {
  return std::hash<std::string>()(url.possibly_invalid_spec());
}

bool StillWaits(const WaitingImage& waiting) {
  return waiting.image && waiting.image->StillNeedsLoad() && waiting.document &&
         waiting.document->IsCurrentDocumentOfItsWindow();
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
    if (!first || image.Number() < first->Number()) {
      first = &image;
      requestor = &each;
    }
    is_loaded |= image.IsLoaded();
  });
  return {.first = first, .requestor = requestor, .is_loaded = is_loaded};
}

void DataImageWillWait(const Document& document, Resource& image) {
  WaitingImages& waiting = ImagesThatWait();
  if (waiting.images.size() >= waiting.limit) {
    std::erase_if(waiting.images,
                  [](const auto& entry) { return !StillWaits(entry.second); });
    waiting.limit = std::max<size_t>(16, 2 * waiting.images.size());
  }
  waiting.images.emplace(HashOf(image.Url()),
                         WaitingImage{.image = &image, .document = &document});
}

bool LoadWaitingDataImages(const Document& document, const GURL& url) {
  WaitingImages& waiting = ImagesThatWait();
  const Window* const window = document.DefaultView();
  Frame* const frame = window ? window->GetFrame() : nullptr;
  if (!frame || waiting.images.empty()) {
    return false;
  }
  const auto [begin, end] = waiting.images.equal_range(HashOf(url));
  if (begin == end) {
    return false;
  }
  const RendererProcess process = window->Process();
  std::vector<Frame*> pages = frame->RelatedPages();
  pages.push_back(&frame->Top());
  bool found = false;
  std::vector<cppgc::Persistent<Resource>> images;
  for (auto entry = begin; entry != end;) {
    const WaitingImage& each = entry->second;
    if (!StillWaits(each)) {
      entry = waiting.images.erase(entry);
      continue;
    }
    ++entry;
    if (each.image->Url() != url) {
      continue;
    }
    const Window& other = *each.document->DefaultView();
    Frame* const other_frame = other.GetFrame();
    ResourceFetcher* const fetcher = each.document->ExistingFetcher();
    // One whose place a font of the URL took waits on, as it left Blink's
    // memory cache.
    if (other_frame && fetcher && fetcher->IsInMemoryCache(*each.image) &&
        std::ranges::contains(pages, &other_frame->Top()) &&
        IsInSameProcess(other.Process(), process)) {
      found = true;
      if (each.image->HasClients()) {
        images.emplace_back(each.image.Get());
      } else {
        // No element uses it any more, and the next one finds what `document`
        // has.
        fetcher->RemoveFromMemoryCache(*each.image);
      }
    }
  }
  for (const cppgc::Persistent<Resource>& image : images) {
    image->StartLoadIfNeeded(/*load_blocking=*/false);
  }
  return found;
}

}  // namespace mitto
