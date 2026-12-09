// What Chrome's favicon driver fetches of the top-level document: the icons
// that Blink's Document::IconURLs() gives, which LocalFrame::UpdateFaviconURL()
// sends the browser once the document's load event is done, and again each
// time an icon link changes and at the end of a navigation within the
// document. The browser's FaviconHandler starts over from the best candidate
// for each list that differs from the one before, and downloads it through
// the renderer's ImageDownloader, as a request of the kind favicon, and the
// next if no image comes of it. The favicon service keeps what it fetched, so
// the Page fetches an icon URL once.
//
// Upstream: third_party/blink/renderer/core/dom/document.cc
// Upstream: third_party/blink/renderer/core/dom/icon_url.cc
// Upstream: third_party/blink/renderer/core/frame/local_frame.cc
// Upstream: third_party/blink/renderer/platform/exported/web_icon_sizes_parser.cc
// Upstream: components/favicon/core/favicon_handler.cc
// Upstream: components/favicon/content/content_favicon_driver.cc

#ifndef MITTO_PAGE_FAVICON_LOADER_H_
#define MITTO_PAGE_FAVICON_LOADER_H_

namespace mitto {

class Document;

// LocalFrame::UpdateFaviconURL() of the top-level frame's `document`, which
// has dispatched its load event, and what the browser's FaviconHandler does
// with its icons: a list that differs from the last one drops what the search
// before it would still bring, and the first favicon candidate that the Page
// has not fetched yet goes, from a later task, as the favicon service answers
// from another thread, as a request of the kind favicon, and the next if no
// image comes of it. A data: icon fetches nothing.
void UpdateFaviconURL(Document& document);

// FrameLoader::DidFinishNavigation() as the top-level `document`'s load
// completes: ProgressTracker::ProgressCompleted() tells the browser of its
// icons, as UpdateFaviconURL() does, unless an intercepted navigation is
// ongoing, which holds the frame's progress until it finishes.
void DidFinishLoad(Document& document);

// FaviconHandler::FetchFavicon() for a navigation of the top-level frame to
// `document`, a new one or one that the back/forward cache kept: the search
// starts over, and drops what the one before would still bring, as the next
// list counts as new.
void DidCommitNavigation(Document& document);

// The same for a navigation within the top-level frame's `document` to
// another URL.
void DidNavigateWithinDocument(Document& document);

}  // namespace mitto

#endif  // MITTO_PAGE_FAVICON_LOADER_H_
