// The images of data: URLs that the documents of a renderer share. Blink's
// memory cache keeps one resource of a URL for all of them, so an image that
// one document has loaded is there at once in another, and one that waits for
// its place gets its size as soon as another document loads it. In a Page each
// document has a resource of its own, which are found here. No server sees a
// load of such an image, unlike one of another URL (docs/runtime.md, Images).

#ifndef MITTO_DOM_DATA_IMAGES_H_
#define MITTO_DOM_DATA_IMAGES_H_

#include "base/memory/stack_allocated.h"

class GURL;

namespace mitto {

class Document;
class Resource;

// What the documents of a process have of an image's URL.
struct DataImage {
  STACK_ALLOCATED();

 public:
  // The oldest resource, whose request Blink's one would have, and the document
  // that asked for it. Null for none, as for one that turned out to be no
  // image, which leaves Blink's memory cache.
  const Resource* first = nullptr;
  const Document* requestor = nullptr;
  // Whether any document has loaded the image.
  bool is_loaded = false;
};

// Looks in each document of the process of `document`, in the frames of its
// window and of those that it opened or was opened by.
DataImage FindDataImage(const Document& document, const GURL& url);

// `image` of a data: URL is about to wait for its place in `document`.
void DataImageWillWait(const Document& document, Resource& image);

// Loads the images of `url` that wait for their place in any of the documents
// that FindDataImage() looks in, as `document` has started to load one, whether
// it turns out to be an image or not. None holds back a load event.
void LoadWaitingDataImages(const Document& document, const GURL& url);

}  // namespace mitto

#endif  // MITTO_DOM_DATA_IMAGES_H_
