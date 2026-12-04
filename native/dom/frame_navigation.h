// Which frame a link or window.open() names as its target, and whether a
// frame's document may navigate it, as Blink's FrameTree and LocalFrame have
// it.
//
// Upstream: third_party/blink/renderer/core/page/frame_tree.cc
// Upstream: third_party/blink/renderer/core/page/create_window.cc
// Upstream: third_party/blink/renderer/core/frame/local_frame.cc
// Upstream: third_party/blink/renderer/core/frame/local_dom_window.cc

#ifndef MITTO_DOM_FRAME_NAVIGATION_H_
#define MITTO_DOM_FRAME_NAVIGATION_H_

#include <string>
#include <string_view>

#include "url/gurl.h"

namespace mitto {

class Element;
class Frame;
class ExecutionContext;
class Window;

// LocalFrame::CanNavigate(): whether the document of `source` may navigate
// `target` to `url`, and if not, its console says why. A Page has no user
// activation, so nothing that takes one may.
bool CanNavigate(Frame& source, Frame& target, const GURL& url);

// SecurityOrigin::CanDisplay() and SchemeRegistry::IsDirectLaunchScheme():
// whether the document of `window` may show `url`, and if not, unless `report`
// is false, its console says why: no file: URL, no blob: or filesystem: URL of
// another origin, none of Chrome's own schemes, and none that starts Chrome.
bool CanDisplay(ExecutionContext& context, const GURL& url, bool report = true);
// The same of a subresource of `context`, a window or a worker, saying
// nothing: a direct-launch scheme holds navigations alone.
bool CanDisplaySubresource(ExecutionContext& context, const GURL& url);

// The script of the javascript: URL `url`: its text after the scheme, its
// escapes decoded as UTF-8, or as Latin-1 where they are not UTF-8.
std::u16string JavascriptUrlSource(const GURL& url);

// LocalDOMWindow::AllowInlineJavascriptUrl(): whether the policies of `window`
// let a javascript: URL whose script is `source` run, which they check as the
// whole URL, its escapes decoded, at line 1 of the window's URL. A refusal is
// reported at `element`, the element of the frame that it would navigate, if
// any.
bool AllowInlineJavascriptUrl(Window& window,
                              std::u16string_view source,
                              Element* element);

// FrameTree::FindOrCreateFrameForNavigation(): the frame that `name` names for
// a navigation of `source` to `url`, or null for one that it may not navigate,
// and for a new window, which a sandbox withholds, with its error in the
// console, or Chrome's pop-up blocker refuses.
Frame* FindFrameForNavigation(Frame& source,
                              std::u16string_view name,
                              const GURL& url);

}  // namespace mitto

#endif  // MITTO_DOM_FRAME_NAVIGATION_H_
