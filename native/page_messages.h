// The messages between a Page and its Session, and the frames that carry them
// over the channel between their two processes. The library and the Page
// program both build this file. The Session reads what a Page sends as hostile
// input, so each frame from a Page is checked here, field by field, before the
// library acts on it.
//
// docs/runtime.md describes the channel and each message.

#ifndef MITTO_PAGE_MESSAGES_H_
#define MITTO_PAGE_MESSAGES_H_

#include <stddef.h>
#include <stdint.h>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/containers/span.h"
#include "base/token.h"
#include "base/types/expected.h"
#include "mitto/cache_storage_messages.h"
#include "mitto/cors_error_status.h"
#include "mitto/font_messages.h"
#include "mitto/indexed_db_messages.h"
#include "mitto/input_messages.h"
#include "mitto/policy_allowlist.h"
#include "mitto/storage_bucket_messages.h"

namespace base {
class DictValue;
}  // namespace base

namespace mitto {

// What the padding of an opaque response is below, as Chrome's kPaddingRange
// (response_padding.h).
inline constexpr int64_t kResponsePaddingRange = 14431 * 1024;

// A frame is the size of its payload and its type, each a 32-bit little-endian
// number, and then the payload.
inline constexpr size_t kFrameHeaderSize = 8;

// Each end refuses a frame with a larger payload, so that the other cannot make
// it hold more than this for one message.
inline constexpr size_t kMaxPayloadSize = 16 * 1024 * 1024;

// What a kRequest's payload holds beside its URL, method, header lines,
// referrer, public keys, source URL and body: the document's ID, the number,
// nine bytes of kind, flags, modes, policy, priority and the cache and
// redirect modes, the byte of what it allows of the cache, the target, four
// sizes, the count of keys, the byte of a form's submission, the source URL's
// size, its line and column, the bytes of upgrade_if_insecure, ping_from and
// link_preload, and the byte that says whether a body follows.
inline constexpr size_t kRequestOverhead = 68;

// The longest script that one kEvaluate carries.
inline constexpr size_t kMaxScriptSize = kMaxPayloadSize - 16;

// The longest result or reason that one kEvaluated carries.
inline constexpr size_t kMaxEvaluatedTextSize = kMaxPayloadSize - 9;

// The most bytes of samples that one kInput carries, and the longest reason of
// one kInputPlayed.
inline constexpr size_t kMaxInputSamplesSize = kMaxPayloadSize - 17;
inline constexpr size_t kMaxInputPlayedMessageSize = kMaxPayloadSize - 9;
// The longest reason of one kLocated.
inline constexpr size_t kMaxLocatedMessageSize = kMaxPayloadSize - 49;

// The longest text that one kConsole carries.
inline constexpr size_t kMaxConsoleTextSize = kMaxPayloadSize - 1;

// The longest line that one kSetCookie carries, after its document's ID.
inline constexpr size_t kMaxCookieLineSize = kMaxPayloadSize - 8;

// The longest csp attribute of a frame that a Frame attributes message
// carries, as RenderFrameHostImpl's ValidateIframeAttributeHeaderValue() and
// Blink's HTMLIFrameElement cap it.
inline constexpr size_t kMaxCspAttributeSize = 4096;

// The number of the request that the Session makes when the Page opens: its
// navigation, whose response is the Page's document. The Page numbers its own
// requests from 1 up.
inline constexpr uint64_t kNavigationRequest = 0;

// Each document that a Page makes has an ID that the Page picks, larger than
// that of each document before it, from 1 up, and each message that comes from
// a document names it, so that the library works out its Initiator and its
// cookies from what it loaded itself, and never from what the Page says.
inline constexpr uint64_t kNoDocument = 0;

// The net error of a kResponseEnded whose request has all of its body:
// net::OK, which the Page program, with no //net, cannot name.
inline constexpr int32_t kResponseComplete = 0;

// How many bytes of a response's body the Session sends before the Page gives
// credit for them, as much as RequestChannel holds for a caller. Each request
// starts with this much.
inline constexpr uint32_t kBodyWindow = 64 * 1024;

// The argument that starts the Page program for a Session:
// "--session=CHANNEL,PARENT", where CHANNEL is the descriptor of its end of the
// channel on macOS and Linux and the value of its handle on Windows, and PARENT
// is the process ID of the process that holds the library.
inline constexpr std::string_view kSessionArgumentPrefix = "--session=";

// How the Page program ends, beside a crash or a kill. 0 says that the channel
// closed.
//
// The Page refused a message, or could not start.
inline constexpr int kPageExitRefused = 1;
// V8 ran out of memory.
inline constexpr int kPageExitOutOfMemory = 3;

// The types of message. Each says which way it goes and what its payload holds.
enum class PageMessage : uint32_t {
  // Each way, first and only once: the version of these messages that the
  // sender speaks, a 32-bit fingerprint of them (EncodeHello()).
  kHello = 1,
  // Each way: why the sender refuses what it got, in UTF-8. The sender closes
  // the channel after it.
  kRefused = 2,
  // To the Page, once, right after kHello: what the Page starts with, as the
  // JSON object that EncodeStart() writes.
  kStart = 3,
  // To the Page: the number of a call, as a 64-bit number, the window that it
  // runs in, a 64-bit number, 0 for the Page's own and otherwise one that
  // kWindowOpened named, and then a script, in UTF-8.
  kEvaluate = 4,
  // To the Session: the number of the call, a byte that is 0 if the script has
  // a result and 1 if it failed, and then the result as JSON, or why it
  // failed, in UTF-8.
  kEvaluated = 5,
  // To the Session: a byte that holds a ConsoleLevel, and then the text of a
  // message that a script wrote to the console, in UTF-8.
  kConsole = 6,
  // To the Session: an error that no script caught, such as a promise rejected
  // with no handler, in UTF-8.
  kUncaughtError = 7,
  // To the Session: the ID of the document that asks, as a 64-bit number, and
  // a request of the Page's, as PageRequest says. Its number is larger than
  // that of each request before it.
  kRequest = 8,
  // To the Session: the number of a request, as a 64-bit number, and how many
  // more bytes of its body the Page has taken, as a 32-bit number. The Session
  // may send that many more.
  kCredit = 9,
  // To the Session: the ID of the document, and the number of a question for
  // its cookies, each a 64-bit number. kCookies answers it.
  kGetCookies = 10,
  // To the Session: the ID of the document, and what a script set its cookie
  // to, in UTF-8.
  kSetCookie = 11,
  // To the Session: the ID of a document whose window's load event has been
  // dispatched.
  kLoaded = 12,
  // To the Page: the response of a request, as PageResponseStarted says.
  kResponseStarted = 13,
  // To the Page: the number of a request, as a 64-bit number, and the next
  // bytes of its body, at most as many as the Page has given credit for.
  kResponseBody = 14,
  // To the Page: the number of a request, as a 64-bit number, and a net error,
  // as a 32-bit number: 0 when all of the body has come, and otherwise why the
  // request failed, with or without a response. Then what the request took,
  // and the last bytes of a navigation's body that came with its end, as
  // PageResponseEnded says.
  kResponseEnded = 15,
  // To the Page: the number of a kGetCookies, as a 64-bit number, and the
  // document's cookies as a Cookie header's line holds them.
  kCookies = 16,
  // To the Session: the number of a request, as a 64-bit number, which the
  // Page no longer wants. Its end follows, unless it has ended already: 0,
  // after the rest of its body, when all of that has come and the Page has
  // credit for it, and otherwise net::ERR_ABORTED.
  kCancel = 17,
  // To the Session: the name of a member whose behaviour the Runtime lacks, a
  // Known Gap, such as "URL.prototype.href", in UTF-8, the first time the
  // document reaches it.
  kKnownGap = 18,
  // To the Session: the ID of the document, and a question of its
  // CookieStore, as PageCookieStoreGet says. kCookieStoreCookies answers it.
  kCookieStoreGet = 19,
  // To the Session: the ID of the document, and a cookie for its CookieStore
  // to store, as PageCookieStoreSet says. kCookieStoreStored answers it.
  kCookieStoreSet = 20,
  // To the Session: the ID of the document, and a 64-bit number: that of a
  // new subscription of its CookieStore, larger than that of each subscription
  // of the Page before it, for the store to hear of each change to its cookies
  // from then on, in place of any subscription it had, or 0 to stop, as Blink's
  // CookieStore binds a new pipe for each subscription and drops it to stop.
  kCookieStoreListen = 21,
  // To the Page: the cookies that a kCookieStoreGet asked for, as
  // PageCookieStoreCookies says.
  kCookieStoreCookies = 22,
  // To the Page: the number of a kCookieStoreSet, as a 64-bit number, and a
  // byte, 1 if the cookie was stored and 0 if not.
  kCookieStoreStored = 23,
  // To the Page, while a document's CookieStore listens: a change to its
  // cookies, for the subscription that heard of it, as PageCookieStoreChange
  // says.
  kCookieStoreChange = 24,
  // To the Session: the ID of the document, and a message of one of its
  // BroadcastChannels, as PageBroadcast says, for the Session's other Pages
  // whose documents are of the same origin.
  kBroadcast = 25,
  // To the Page: a message of a BroadcastChannel of another Page of the
  // Session whose context is of the origin it names, as PageBroadcast says.
  kBroadcastReceived = 26,
  // To the Session: a storage area of a document's storage key, which the Page
  // numbers, and an observer of it, as PageStorageBind says. Blink binds a
  // StorageArea and adds its observer when a window first reaches its Storage.
  kStorageBind = 27,
  // To the Session: the number of an area, as a 64-bit number, and of a new
  // observer that takes the place of the area's, as another 64-bit number.
  // kStorageEntries answers it, and the Page waits for the answer, as Blink's
  // GetAll() is a synchronous call.
  kStorageGetAll = 28,
  // To the Session: a change to an area, as PageStorageMutation says. The
  // Session tells each observer of the area of it, or that it failed.
  kStoragePut = 29,
  kStorageDelete = 30,
  kStorageDeleteAll = 31,
  // To the Session: the number of an area, as a 64-bit number, which the Page
  // no longer uses.
  kStorageUnbind = 32,
  // To the Page: what an area holds, as PageStorageEntries says, in one frame
  // or more, the last of which says so.
  kStorageEntries = 33,
  // To the Page: what happened to an area, for an observer of it, as
  // PageStorageEvent says: Blink's StorageAreaObserver.
  kStorageKeyChanged = 34,
  kStorageKeyChangeFailed = 35,
  kStorageKeyDeleted = 36,
  kStorageAllDeleted = 37,
  // To the Page: the next part of the payload of a storage event that does not
  // fit in one frame, as Chrome's pipes carry messages far larger than a frame.
  // The Page joins the parts and the payload of the event that follows them.
  kStoragePart = 38,
  // To the Session: what the document's CacheStorage or one of its Caches
  // asks, as cache_storage_messages.h says.
  kCacheStorage = 40,
  // To the Page: what the Session answers the Cache API, as
  // cache_storage_messages.h says.
  kCacheStorageAnswer = 41,
  // To the Session: what the document's IDBFactory, or one of its
  // IDBDatabases, IDBTransactions or IDBCursors, asks, as
  // indexed_db_messages.h says.
  kIndexedDb = 42,
  // To the Page: what the Session answers IndexedDB, and what it tells a
  // connection, as indexed_db_messages.h says.
  kIndexedDbCallback = 43,
  // To the Session: a document that the Page has made, as
  // PageDocumentCommitted says. It takes the place of the document before it,
  // whose messages all came before this.
  kDocumentCommitted = 70,
  // To the Session: the ID of a document, and the URL in UTF-8 that a
  // navigation within it gave it, such as one to a fragment, which is of the
  // document's origin.
  kSameDocumentNavigation = 71,
  // To the Session: the ID of a frame's document, the ID of the document that
  // has started a navigation of the frame to about:blank or to a data: URL,
  // or of the parent of a frame whose srcdoc it navigates to, which commits
  // without the network from a later task, and a byte for which
  // (PageLocalNavigationKind). The about:blank takes the origin, embedder
  // policy and cookie URL that its initiator has now, the data: URL's
  // document the embedder policy, and the srcdoc the parent's policies, as
  // the browser's NavigationRequest holds them from its start, whether or not
  // the initiator is still there when it commits. Kind 2, with no initiator,
  // says that the one that waited ended with no document.
  kAboutBlankNavigation = 72,
  // To the Session: the ID of a document, and the ID of the document of
  // another window, of its origin, that has opened it with document.open(),
  // whose URL, without its fragment, and cookie URL it takes, as the browser
  // takes the URL with DidOpenDocumentInputStream().
  kDocumentOpened = 73,
  // To the Session: a dedicated worker that a context of the Page has
  // started, as PageWorkerStarted says. Its ID is one of the documents', in
  // the same order.
  kWorkerStarted = 100,
  // To the Session: the ID of a context that goes while its parent stays, a
  // frame's document that its element let go or a worker that ended, which
  // the Page names no more. The contexts under it go with it.
  kContextGone = 101,
  // To the Session: the ID of the document, and a connection that it hints it
  // will want, as PageNetworkHint says: Blink's WebPrescientNetworking, which
  // a link of rel dns-prefetch or preconnect asks.
  kNetworkHint = 140,
  // To the Session: what the document's StorageBucketManager or one of its
  // StorageBuckets asks, as storage_bucket_messages.h says.
  kStorageBuckets = 180,
  // To the Page: what the Session answers the Storage Buckets API, as
  // storage_bucket_messages.h says.
  kStorageBucketsAnswer = 181,
  // To the Session: the next part of the body of a request whose body
  // streams, as PageRequestBodyPart says, which the Page has credit for.
  kRequestBodyPart = 160,
  // To the Session: the end of the body of a request whose body streams, as
  // PageRequestBodyEnded says.
  kRequestBodyEnded = 161,
  // To the Page: how much more of the body of a request whose body streams
  // the Session takes, as PageCredit says, once //net has taken as much.
  kRequestBodyCredit = 162,
  // To the Session: the number of a deferred request, as a 64-bit number,
  // which the Session sends now, as Blink's DeferredLoader asks the browser's
  // FetchLaterLoader to once fetchLater()'s activateAfter has passed. Nothing
  // of it comes back.
  kSendDeferredRequest = 220,
  // To the Page: how far the body of an XMLHttpRequest has gone, as
  // PageUploadProgress says.
  kUploadProgress = 221,
  // To the Session: the number of the XMLHttpRequest whose last
  // kUploadProgress the Page has taken, as Blink acknowledges each report,
  // before which the Session sends no other but the last.
  kUploadProgressTaken = 222,
  // To the Page: what the Permissions-Policy, Feature-Policy and
  // Document-Policy headers of a navigation's response say, as
  // PagePermissionsPolicy says, just before the response starts, for a response
  // that has any that says something.
  kPermissionsPolicy = 251,
  // To the Session: the ID of the frame's document that a traversal of the
  // session history leaves, and the navigation that repeats the navigation of
  // a document that the entry holds, as PageTraversalRequest says.
  kTraversalRequest = 280,
  // To the Session: the IDs of documents whose navigations no entry of the
  // session history holds any more, each a 64-bit number, one at least.
  kRecordsReleased = 281,
  // To the Session: the ID of the top-level document that the back/forward
  // cache keeps, a 64-bit number, as the next document takes its place.
  kDocumentStored = 282,
  // To the Page: the number of a traversal request to the entry of a
  // document that the back/forward cache keeps, a 64-bit number, which the
  // Session answers by restoring that document in place of a response.
  kRestore = 283,
  // To the Session: the ID of the document that the back/forward cache kept
  // and that is the top-level document again, a 64-bit number.
  kDocumentRestored = 284,
  // To the Session: the ID of a document that the back/forward cache kept
  // and that goes, a 64-bit number.
  kDocumentEvicted = 285,
  // To the Page: the ID of a document that the back/forward cache keeps, a
  // 64-bit number, which goes from it, as another document of the Session
  // waits for what it holds.
  kEvictDocument = 286,
  // To the Session: the attributes of the frame whose document it names, as
  // Chrome's renderer reports an iframe's with DidChangeIframeAttributes() and
  // its frame policy with DidChangeFramePolicy(): a byte of flags, 1 for
  // credentialless and 2 for a sandbox that withholds downloads. The Page
  // sends it once the frame's initial about:blank is made, if its element has
  // an attribute, on each change of the element's after, and before a
  // navigation whose sandbox withholds downloads otherwise than the last
  // said, and the frame's navigations take the last.
  kFrameAttributes = 250,
  // To the Page: whether the document that a navigation's response makes is
  // cross-origin isolated, its embedder policy, its opener policy and whether
  // it commits in a browsing context group of its own for that, as
  // PageIsolation says, just before the response starts, as Chrome's browser
  // gives the renderer the document's agent cluster and policy container.
  kIsolation = 300,
  // To the Page: what a navigation's final response asks of its document's
  // agent cluster with its Origin-Agent-Cluster header, as
  // PageAgentClusterRequest says, once Chrome's browser would have recorded it
  // as NavigationRequest::OnResponseStarted() does, and before anything else
  // of the response: also for one that makes no document, or that the Session
  // refuses then.
  kAgentClusterRequest = 301,
  // To the Page: a redirect of a request of the Page that the Session would
  // follow, as PageRedirect says. The Page checks it as Blink's
  // ResourceLoader::WillFollowRedirect() does, and answers each one, with
  // kFollowRedirect, or kCancel to refuse it. None comes for a navigation, a
  // deferred request, or a keepalive request whose document has gone.
  kRedirect = 320,
  // To the Session: the number of a request whose kRedirect the Page took and
  // whose redirect it follows, a 64-bit number.
  kFollowRedirect = 321,
  // To the Session: the content of a meta element whose http-equiv is
  // Content-Security-Policy, which the document that it names took, in the
  // head, as Blink's HttpEquiv adds it to the document's policy container,
  // an enforced policy that the browser's PolicyContainerHost keeps too.
  kPolicyAdded = 322,
  // To the Page: a violation of a document's policies that the Session found
  // as one of its navigations started or followed a redirect, as PageViolation
  // says, which Chrome's browser reports to that document's frame with
  // LocalFrame::ReportContentSecurityPolicyViolation(). It comes before the
  // end of a navigation that it refuses.
  kViolation = 323,
  // To the Page: mixed content that the Session found as a frame's navigation
  // started or followed a redirect, as PageMixedContent says, which Chrome's
  // browser tells the navigating frame of with MixedContentFound(), whether
  // it blocked the navigation or not. It comes before the navigation's end.
  kMixedContentFound = 324,
  // To the Session: a page of the Page opened a window, with the activation
  // that an input gave or in a Session that allows pop-ups, as
  // PageWindowOpened says. A kDocumentCommitted of
  // the window's initial about:blank, which names the window from then on,
  // follows at once.
  kWindowOpened = 340,
  // To the Session: the ID of a window that closed, a 64-bit number, once its
  // documents' unload listeners have run and each document of its that the
  // back/forward cache kept has gone.
  kWindowClosed = 341,
  // To the Session: a face, whose tables the Page's main thread waits for, as
  // font_messages.h says. The Page asks once for each face, and only if its
  // start says that the Session has the caller's fonts.
  kGetFontTables = 400,
  // To the Page: the answer to kGetFontTables, as font_messages.h says.
  kFontTables = 401,
  // To the Page: keys that a caller presses in a window, each at its time, as
  // input_messages.h says. The Page plays one call after the other.
  kInput = 440,
  // To the Session: how a kInput went, once the page has run the events and
  // the default actions of its last sample, as input_messages.h says.
  kInputPlayed = 441,
  // To the Page: a question for where in the viewport a person sees the first
  // element that a selector matches, and the mouse, as input_messages.h says.
  // It waits behind no kInput, but until a scroll has ended.
  kLocate = 442,
  // To the Session: the answer to a kLocate, as input_messages.h says.
  kLocated = 443,
  // To the Session: an image's request that goes on with a higher priority, as
  // PageRequestPriority says, once a layout has found the image in the
  // viewport, as Blink's
  // ResourceFetcher::UpdateImagePrioritiesAndSpeculativeDecodes() raises it.
  kRequestPriority = 620,
  // To the Session: a question of a document or worker for the permissions of
  // Local Network Access, as PageLocalNetworkQuestion says. The Session answers
  // one that reads them with a kLocalNetworkPermissions, and tells the context
  // of each later change.
  kGetLocalNetworkPermissions = 660,
  // To the Page: the answer, or a change, as PageLocalNetworkPermissions says.
  kLocalNetworkPermissions = 661,
  // To the Page: why Local Network Access ends a request, as PageCorsError
  // says, just before its kResponseEnded.
  kCorsError = 662,
};

// The quota of an area of localStorage or sessionStorage, as Blink's
// mojom::StorageArea says, counted as Blink counts it: two bytes for each
// character of its keys and values.
inline constexpr size_t kPerStorageAreaQuota = 10 * 1024 * 1024;

// How many storage areas a Page may have bound at once. A document binds at
// most one of localStorage and one of sessionStorage, and a Page, which has at
// most 1,001 documents, lets go of those that no document uses once it has half
// as many bound, so a Page that binds more is refused.
inline constexpr size_t kMaxPageStorageAreas = 4096;

// The most that the payload of a storage event, joined from its parts, holds:
// more than the largest that a change to an area of the quota makes, with its
// key and both values, and the writer's URL.
inline constexpr size_t kMaxStorageEventSize = 4 * kPerStorageAreaQuota;

// Whether an area is of localStorage or sessionStorage.
enum class PageStorageKind : uint8_t {
  kLocal = 1,
  kSession = 2,
};

// What a document's network hint asks the browser to do with an origin.
enum class PageNetworkHintType : uint8_t {
  // Resolve its host's name, as NetworkHintsHandler's PrefetchDNS().
  kPrefetchDns = 0,
  // Resolve it and open a connection to it, as Preconnect().
  kPreconnect = 1,
};

// A network hint of a document.
struct PageNetworkHint {
  PageNetworkHintType type = PageNetworkHintType::kPrefetchDns;
  // For a preconnect, whether the connection may carry credentials, for a
  // link with no crossorigin or a use-credentials one. A DNS prefetch has
  // none.
  bool allow_credentials = false;
  // The origin, in UTF-8, as an HTTP or HTTPS URL with the path "/" and
  // nothing after it.
  std::string url;
};

// Whether a message of `type` names the document it comes from: each of the
// Page's that a document sends. The ID comes first in its payload.
bool NamesDocument(PageMessage type);

// Whether `type` is a MIME type that net::SniffMimeType() gives, such as
// text/html, as message 13 carries one: a type and a subtype of a name's
// characters in lower case, of at most 128 characters, more than the longest
// that it gives, the 73 of OOXML's presentation type.
bool IsSniffedMimeType(std::string_view type);

// The Request Kinds that a Page asks its Session for, beside the navigation
// that opens it: a navigation is one that its document starts.
enum class PageRequestKind : uint8_t {
  kScript = 1,
  kFetch = 2,
  kNavigation = 3,
  kImage = 4,
  kStyle = 5,
  kFont = 6,
  kModule = 7,
  kXhr = 8,
  kWorker = 9,
  kBeacon = 10,
  kIframe = 11,
  kFavicon = 12,
  // What a module imports with `with {type: "json"}`.
  kModuleJson = 13,
  // What a link with rel prefetch asks for.
  kPrefetch = 14,
  // The navigation of the frame of a frameset's frame element, to the
  // destination frame, which goes as an iframe's does otherwise.
  kFrame = 15,
  // An XSLT style sheet: what an xml-stylesheet processing instruction, an
  // xsl:import or an xsl:include asks for, in mode same-origin.
  kXslt = 16,
  // 17 is kept for what XSLT's document() asks for, should it differ from a
  // fetch's.
  // A hyperlink's ping: a keepalive POST of "PING" with the one line Ping-To,
  // which a followed link with a ping attribute sends to each of its URLs.
  kPing = 18,
  // An EventSource's GET of its event stream, in mode cors, whose one line, if
  // any, says the last event's ID.
  kEventSource = 19,
  // The navigations of the frames of an object and of an embed element, to
  // the destinations object and embed, which name the frame's document as
  // an iframe's does.
  kObject = 20,
  kEmbed = 21,
  // The images of an object and of an embed element of an image's type, to
  // the destinations object and embed, which Blink's image loader asks for
  // as an image element's.
  kObjectImage = 22,
  kEmbedImage = 23,
  // A text track, to the destination track, which a link preloads, as
  // Blink's RawResource::FetchTextTrack() asks for it.
  kTrack = 24,
  // What a module imports with `with {type: "css"}`.
  kModuleCss = 25,
  // A module of a paint worklet, whose destination is paintworklet, and what
  // it imports.
  kPaintWorklet = 26,
};

// Whether `kind` is that of a frame's navigation, an iframe's, a frame
// element's, an object's or an embed's, which names the frame's document.
bool IsFrameNavigationKind(PageRequestKind kind);

// Whether a request of `kind` goes through Blink's ResourceFetcher with the
// default cache mode, which takes its frame's force-cache while a document
// that a traversal of the session history loaded loads: not a navigation's
// or a worker's script, which the browser starts, a favicon's, which it
// fetches, or an EventSource's, which has no-store of its own.
bool TakesFrameCacheMode(PageRequestKind kind);

// What a Page's request says of its mode, as Fetch names it, where 0 leaves
// the Request Kind's own.
enum class PageRequestMode : uint8_t {
  kKindDefault = 0,
  kNavigate = 1,
  kSameOrigin = 2,
  kNoCors = 3,
  kCors = 4,
};

// What a Page's request says of its credentials mode, where 0 leaves the
// Request Kind's own.
enum class PageCredentialsMode : uint8_t {
  kKindDefault = 0,
  kOmit = 1,
  kSameOrigin = 2,
  kInclude = 3,
};

// A referrer policy, as the Referrer Policy standard names it, where 0 leaves
// the document's: strict-origin-when-cross-origin, which no page of a Page
// changes yet.
enum class PageReferrerPolicy : uint8_t {
  kDocument = 0,
  kNoReferrer = 1,
  kNoReferrerWhenDowngrade = 2,
  kOrigin = 3,
  kOriginWhenCrossOrigin = 4,
  kSameOrigin = 5,
  kStrictOrigin = 6,
  kStrictOriginWhenCrossOrigin = 7,
  kUnsafeUrl = 8,
};

// The level of a console message, as the console method that wrote it says.
enum class ConsoleLevel : uint8_t {
  kDebug = 1,
  kLog = 2,
  kInfo = 3,
  kWarning = 4,
  kError = 5,
};

// A message that a script wrote to the console.
struct PageConsoleMessage {
  PageConsoleMessage();
  PageConsoleMessage(PageConsoleMessage&&);
  PageConsoleMessage& operator=(PageConsoleMessage&&);
  ~PageConsoleMessage();

  ConsoleLevel level = ConsoleLevel::kLog;
  std::string text;
};

// Whether Chrome's window fills the work area.
enum class WindowState : uint8_t {
  kMaximised = 1,
  kNormal = 2,
};

// A brand of the browser and its version, as sec-ch-ua lists them.
struct PageBrandVersion {
  std::string brand;
  std::string version;

  friend bool operator==(const PageBrandVersion&,
                         const PageBrandVersion&) = default;
};

// What the browser tells each renderer of its user agent, which
// navigator.userAgentData gives a page: blink::UserAgentMetadata, from which
// the user agent client hints of the Session's requests come too.
struct PageUserAgentData {
  PageUserAgentData();
  PageUserAgentData(const PageUserAgentData&);
  PageUserAgentData& operator=(const PageUserAgentData&);
  ~PageUserAgentData();

  // In the order of sec-ch-ua.
  std::vector<PageBrandVersion> brands;
  // In the order of sec-ch-ua-full-version-list.
  std::vector<PageBrandVersion> full_version_list;
  bool mobile = false;
  // Such as "Windows".
  std::string platform;
  // Such as "19.0.0": the Machine's.
  std::string platform_version;
  std::string architecture;
  std::string bitness;
  std::string model;
  std::string ua_full_version;
  bool wow64 = false;
  std::vector<std::string> form_factors;
};

// What the browser tells each renderer of itself, which navigator reads.
struct PageNavigator {
  PageNavigator();
  PageNavigator(const PageNavigator&);
  PageNavigator& operator=(const PageNavigator&);
  ~PageNavigator();

  // The User-Agent of the Session.
  std::string user_agent;
  // What navigator.platform gives, such as "Win32".
  std::string platform;
  // The languages of Chrome's setting, separated by commas, such as
  // "en-US,en", which the Session's Accept-Language comes from.
  std::string languages;
  PageUserAgentData user_agent_data;
};

// What navigator.connection gives a document: the Session's network estimate,
// with the noise that the renderer process of the document's site adds for
// its host, capped and rounded. It is what a fetch() from that document to its
// own host sends in rtt and downlink.
struct PageConnection {
  // A multiple of 50 milliseconds, at most 3000.
  uint32_t rtt = 0;
  // In Mbps, a multiple of 0.05, at most 10.
  double downlink = 0;
};

// What a page reads of the Machine's GPU, which Chrome's GPU process works out
// from it and its driver. The Page itself draws on none.
struct PageGpu {
  PageGpu();
  PageGpu(const PageGpu&);
  PageGpu& operator=(const PageGpu&);
  ~PageGpu();

  // WebGL's UNMASKED_VENDOR_WEBGL and UNMASKED_RENDERER_WEBGL.
  std::string vendor;
  std::string renderer;
  // WebGL's MAX_VERTEX_UNIFORM_VECTORS.
  int max_vertex_uniform_vectors = 0;
  // WebGL 2's MAX_SAMPLES, which each format that WebGL draws into takes.
  int max_samples = 0;
  // The video formats that the GPU decodes for Chrome, each once, such as
  // "h264" and "av1-main". It is empty for a GPU whose decoder Chrome does not
  // use.
  std::vector<std::string> video_formats;
};

// The kinds of media device that the Machine has, which
// navigator.mediaDevices.enumerateDevices() lists one entry of each for.
struct PageMediaDevices {
  bool audio_input = false;
  bool video_input = false;
  bool audio_output = false;
};

// How the last hop of a request went, as //net's LoadTimingInfo has it and
// Chrome's network service hands it to Blink for the Performance Timeline:
// each a time of base::TimeTicks in microseconds, which every process of the
// machine shares, and 0 for a step that did not happen.
struct PageLoadTiming {
  // When the hop started: the request's start, or when it followed its last
  // redirect.
  int64_t request_start = 0;
  int64_t domain_lookup_start = 0;
  int64_t domain_lookup_end = 0;
  // From the start of the connection, its DNS lookup included, to the end of
  // its TLS handshake.
  int64_t connect_start = 0;
  int64_t connect_end = 0;
  int64_t ssl_start = 0;
  int64_t send_start = 0;
  // The first and last byte of the headers, an informational response's
  // included, and the first byte of the final response's headers.
  int64_t receive_headers_start = 0;
  int64_t receive_headers_end = 0;
  int64_t receive_non_informational_headers_start = 0;
  // Whether the hop reused a connection.
  bool socket_reused = false;
};

// What the variations seed of a Page's Chrome Release says of
// kDeprecateUnload, which takes "unload" out of the permissions policy of the
// pages it covers.
struct DeprecatedUnload {
  // kDeprecateUnloadByBucket's parameters: the share of hosts covered, which
  // hosts those are for this installation.
  struct ByBucket {
    int percent = 100;
    // None where the seed gives each installation a bucket of its own, which
    // only a percent between 0 and 100 needs: then no host is in the share.
    std::optional<int> bucket;
  };

  DeprecatedUnload();
  DeprecatedUnload(const DeprecatedUnload&);
  DeprecatedUnload& operator=(const DeprecatedUnload&);
  ~DeprecatedUnload();

  // Whether kDeprecateUnload is on.
  bool enabled = false;
  // The hosts of kDeprecateUnloadByAllowList's "allowlist" when that feature
  // is on, where an empty list covers every host.
  std::optional<std::vector<std::string>> allow_list;
  // kDeprecateUnloadByBucket's parameters when that feature is on.
  std::optional<ByBucket> by_bucket;
};

// What a Page turns on and off beside the Engine Release's runtime-enabled
// features and V8's defaults, as its Persona says: what its Chrome Release did
// not ship yet, and what the variations seed of that release switches.
struct PageFeatures {
  PageFeatures();
  PageFeatures(const PageFeatures&);
  PageFeatures& operator=(const PageFeatures&);
  ~PageFeatures();

  // Names of runtime-enabled features to turn on, and then off, as Chrome's
  // --enable-blink-features and --disable-blink-features take them. Which
  // features exist only the Page knows, because only it holds the bindings.
  std::vector<std::string> enable_blink_features;
  std::vector<std::string> disable_blink_features;
  // V8's flags, such as "--no-foo" or "--foo=1", in the order to set them,
  // after those of the Engine Release.
  std::vector<std::string> v8_flags;
  DeprecatedUnload deprecated_unload;
};

// What a Page starts with, which it would otherwise read from the machine and
// the browser: what its Session's Machine, Persona and settings say. Places and
// sizes on the desktop are in device-independent pixels, from the display's
// top left corner.
struct PageStart {
  PageStart();
  PageStart(const PageStart&);
  PageStart& operator=(const PageStart&);
  ~PageStart();

  // The IANA name of the time zone that ICU, and so V8, reports, as Chrome on
  // Windows names it.
  std::string time_zone;
  // The BCP 47 tag of ICU's default locale, which Intl falls back to: the
  // Persona's.
  std::string locale;
  // The number of logical processors, which navigator.hardwareConcurrency
  // gives.
  int processors = 0;
  // How many touch points the touch screen takes, or 0 without one, which
  // navigator.maxTouchPoints gives.
  int touch_points = 0;
  // The display less the taskbar.
  int work_area_x = 0;
  int work_area_y = 0;
  int work_area_width = 0;
  int work_area_height = 0;
  WindowState window_state = WindowState::kMaximised;
  // Chrome's window, with its bars and borders.
  int window_x = 0;
  int window_y = 0;
  int window_width = 0;
  int window_height = 0;
  // Windows' contrast theme, such as "aquatic", or "none".
  std::string contrast_theme;
  // Whether Windows' colour filter inverts colours.
  bool inverted_colors = false;
  // The memory in GiB as Chrome rounds it, 2, 4, 8, 16 or 32, which
  // navigator.deviceMemory gives, and from which V8 works out its heap's
  // limits, as gin works them out from the machine's.
  int memory = 0;
  // The primary display.
  int screen_width = 0;
  int screen_height = 0;
  // The display's scale, such as 1.25, which devicePixelRatio gives.
  double scale = 1;
  // The display's refresh rate in hertz, at whose vsyncs the Page begins
  // frames, as Chrome does.
  int refresh_rate = 60;
  // The window's page area.
  int viewport_width = 0;
  int viewport_height = 0;
  // The frames per second at which Windows mixes sound for the output, how many
  // of them the output takes at a time, and its channels. They say nothing
  // where `media_devices` has no audio output.
  int audio_output_sample_rate = 0;
  int audio_output_period_frames = 0;
  int audio_output_channels = 0;
  // "light" or "dark".
  std::string color_scheme;
  // "no-preference" or "reduce".
  std::string reduced_motion;
  std::string reduced_transparency;
  // The effective connection type, such as "4g", as the ect hint says.
  std::string effective_type;
  PageNavigator navigator;
  // What about:blank's document reads, which the library works out and adds
  // to what the "start" option of mitto_page_open() holds.
  PageConnection connection;
  // What the Persona's Chrome Release turns on and off.
  PageFeatures features;
  PageMediaDevices media_devices;
  PageGpu gpu;
  // Whether the Session lets the Page's pages open windows without the user's
  // activation, as Chrome does where its content setting allows pop-ups.
  bool allow_popups = false;
  // Whether the Session has a folder with the caller's copies of Windows' font
  // files, which the library adds as it does the connection. A Page asks for
  // the tables of a face only with one.
  bool windows_fonts = false;
};

// What a call to a Page gave back.
struct PageEvaluated {
  PageEvaluated();
  PageEvaluated(PageEvaluated&&);
  PageEvaluated& operator=(PageEvaluated&&);
  ~PageEvaluated();

  uint64_t call = 0;
  // Whether the script failed, and `text` says why. Otherwise `text` is the
  // result as JSON, empty if JSON.stringify() writes nothing for it.
  bool failed = false;
  std::string text;
};

// The Fetch Standard's cache mode of a request, which gives its load flags,
// as Blink's WebURLRequest::GetLoadFlagsForWebUrlRequest() does.
enum class PageCacheMode : uint8_t {
  kDefault = 0,
  kNoStore = 1,
  kReload = 2,
  kNoCache = 3,
  kForceCache = 4,
  kOnlyIfCached = 5,
};

// The Fetch Standard's redirect mode of a request: a redirect that is not
// followed is the response, which the Page makes a network error of, or an
// opaque-redirect filtered response.
enum class PageRedirectMode : uint8_t {
  kFollow = 0,
  kError = 1,
  kManual = 2,
};

// A request that a Page asks its Session for. Its Initiator is the document
// that asks, as the Session loaded it, so the Page names the document and does
// not say its URL.
//
// Its payload is the number, as a 64-bit number, the Kind, as a byte, a byte
// of flags, 1 for an XHR that forces a CORS preflight, 2 for a navigation that
// the user activated, 4 for a navigation that reloads, 8 for a request that
// outlives its document, 16 for a synchronous one, 32 for one with no
// referrer, 64 for one whose body streams and 128 for a deferred one, then a
// byte each of the mode, the credentials mode, the referrer policy, the
// priority, whether it is incremental, the cache mode and the redirect mode,
// the target as a 64-bit number, the URL, the method, the header lines and the
// referrer, each after its size as a 32-bit number, and then a byte that is 1
// if a body follows, which is the rest, and 2 if it does and the Page wants to
// hear how it goes.
// The size of an Ed25519 public key, and how many of them a request carries
// at most.
inline constexpr size_t kEd25519PublicKeySize = 32;
inline constexpr size_t kMaxExpectedPublicKeys = 255;

struct PageRequest {
  PageRequest();
  // A stale revalidation copies the request that it revalidates.
  PageRequest(const PageRequest&);
  PageRequest& operator=(const PageRequest&);
  PageRequest(PageRequest&&);
  PageRequest& operator=(PageRequest&&);
  ~PageRequest();

  uint64_t number = 0;
  PageRequestKind kind = PageRequestKind::kScript;
  // In UTF-8, as the Page resolved it. The Session checks that it is a URL.
  std::string url;
  // A token that is not a forbidden method: GET, and no lines and no body, for
  // a script.
  std::string method = "GET";
  // What the page's script set, in its order, each "name: value" and a line
  // feed, with a token for a name and no forbidden request header among them.
  std::string headers;
  // None with GET or HEAD.
  std::optional<std::string> body;
  // A navigation whose document had transient user activation, which sends
  // Sec-Fetch-User.
  bool user_activation = false;
  // A navigation that reloads the document, as location.reload() does, which
  // validates what the cache holds.
  bool reload = false;
  // A request that outlives its document, as fetch()'s keepalive and
  // sendBeacon() make one: the Session finishes it after the document or the
  // Page has gone.
  bool keepalive = false;
  // fetchLater()'s request, which is keepalive too: the Session holds it
  // until a kSendDeferredRequest, its document goes or its Page ends, and
  // the Page hears nothing of it.
  bool deferred = false;
  // A synchronous request, which Blink gives the highest priority.
  bool synchronous = false;
  // A request that sends no Referer at all, as fetch()'s referrer: "" asks.
  bool no_referrer = false;
  // Its mode, credentials mode and referrer policy, each the kind's own or
  // the document's by default.
  PageRequestMode mode = PageRequestMode::kKindDefault;
  PageCredentialsMode credentials = PageCredentialsMode::kKindDefault;
  PageReferrerPolicy referrer_policy = PageReferrerPolicy::kDocument;
  // 0 for the kind's own priority, or 1 and net::RequestPriority, from 1 for
  // THROTTLED to 6 for HIGHEST, as Blink works one out.
  uint8_t priority = 0;
  // 0 for the kind's own, 1 for a response that is not used as it arrives,
  // and 2 for one that is.
  uint8_t incremental = 0;
  PageCacheMode cache_mode = PageCacheMode::kDefault;
  PageRedirectMode redirect_mode = PageRedirectMode::kFollow;
  // Whether the HTTP cache may answer it with a stale response that its
  // stale-while-revalidate allows, and ask the Page to revalidate it, as
  // Blink's ResourceRequest::AllowsStaleResponse() says of every GET that a
  // ResourceFetcher makes but a stale revalidation's, which Chrome sends with
  // net::LOAD_SUPPORT_ASYNC_REVALIDATION. Never for a navigation.
  bool allows_stale = false;
  // For a frame's navigation, the document that it replaces. For a top-level
  // one, the current top-level document of the window that it navigates, where
  // that is another window than the asking document's, such as a window that
  // window.open() opened, whose first navigation replaces its initial
  // about:blank. 0 otherwise.
  uint64_t target = 0;
  // In UTF-8: a URL of the document's origin that Referer starts from, as
  // fetch()'s referrer asks, or empty for the document's own URL.
  std::string referrer;
  // The Ed25519 public keys that its integrity metadata names, as Blink's
  // ResourceRequestHead::SetExpectedPublicKeys() takes them, in their order
  // and without repeats: each of kEd25519PublicKeySize bytes, and one empty
  // entry for any keys of another size, which no signature names but which
  // ask for one all the same. At most kMaxExpectedPublicKeys, and only for the
  // kinds whose fetches carry integrity metadata.
  std::vector<std::string> expected_public_keys;
  // Whether the Page wants to hear how the body goes, with kUploadProgress, as
  // only an asynchronous XHR may.
  bool reports_upload = false;
  // An XHR to another origin that makes a CORS preflight whatever its method
  // and lines, as one whose upload has listeners does.
  bool force_preflight = false;
  // A fetch whose body streams in parts after it, kRequestBodyPart and
  // kRequestBodyEnded, as a ReadableStream gives it: no body here, a method
  // with a body, and no keepalive.
  bool streams_body = false;
  // A navigation of a form's submission, which its initiator's form-action
  // holds as it starts and at each redirect, as Blink's
  // BeginNavigationParams::is_form_submission says it. Only a navigation.
  bool form_submission = false;
  // Where a navigation started, as Blink's FrameLoadRequest captured it: the
  // script's URL, line and column, or the parser's, which a violation that it
  // causes names. Empty and 0 for any request that is not a navigation.
  std::string source_url;
  uint32_t source_line = 0;
  uint32_t source_column = 0;
  // Whether the Session upgrades each redirect of it to an http: URL to
  // https:, as Blink sets network::ResourceRequest's upgrade_if_insecure for
  // a request of a context under upgrade-insecure-requests and for an image
  // that it upgrades of itself, or might have, as mixed content. Never for a
  // navigation, whose redirects Chrome's browser upgrades by rules of its
  // own.
  bool upgrade_if_insecure = false;
  // Whether a ping sends Ping-From, as Blink's PingLoader::SendLinkAuditPing()
  // decides it of the URL before any upgrade: from an http: document, or to a
  // URL of an origin that the window's can access. The Session writes the
  // window's URL, which it knows. Never for any other kind.
  bool ping_from = false;
  // Whether a fetch is a link's preload as fetch, whose request context
  // Blink makes SUBRESOURCE, not a fetch()'s FETCH, so that Chrome's network
  // service sniffs its response's MIME type, as Blink's ResourceLoader asks
  // for any request context but FETCH. Only on a fetch that an element would
  // make: a GET with no header lines, no body and redirect mode follow, that
  // is neither keepalive, deferred, synchronous nor streaming, in mode no-cors
  // with credentials or cors with any but none.
  bool link_preload = false;
};

// How much more of a request's body a Page has taken, or, for a body that
// streams to the Session, how much more of it the Session takes.
struct PageCredit {
  uint64_t number = 0;
  uint32_t bytes = 0;
};

// The new priority of an image's request.
struct PageRequestPriority {
  uint64_t number = 0;
  // As PageRequest's, from 3 for LOWEST, since the Page only ever raises one.
  uint8_t priority = 0;
};

// How far the body of an XMLHttpRequest's request has gone, of which the Page
// hears each 100 ms while it makes progress.
struct PageUploadProgress {
  uint64_t number = 0;
  // Of `size` bytes, which is not 0.
  uint64_t position = 0;
  uint64_t size = 0;
};

// The next part of a body that streams to the Session: at most as many bytes
// as the Page has credit for, and at least one.
struct PageRequestBodyPart {
  uint64_t number = 0;
  std::string bytes;
};

// The end of a body that streams to the Session: all of it has gone, or its
// stream errored.
struct PageRequestBodyEnded {
  uint64_t number = 0;
  bool errored = false;
};

// Whether a document is cross-origin isolated, and by what, as the agent
// cluster key that Chrome's browser commits a document with says: a bit for
// each of the two.
enum class PageCrossOriginIsolation : uint8_t {
  kNone = 0,
  // Cross-Origin-Opener-Policy "same-origin" with a
  // Cross-Origin-Embedder-Policy that is compatible with cross-origin
  // isolation, which isolates its page's agent cluster.
  kCoopAndCoep = 1,
  // The document's own Document-Isolation-Policy, which gives it an agent
  // cluster of its own, of its origin, apart from one of the same origin
  // without it, cross-origin isolated whatever its permissions policy says.
  kDocumentIsolationPolicy = 2,
  // Both, for a document of a page that COOP and COEP isolate, whose own
  // policy gives it an agent cluster of its own.
  kCoopAndCoepAndDocumentIsolationPolicy = 3,
};

// Whether the isolation is its page's agent cluster's, and whether it is the
// document's own.
inline bool IsolatesAgentCluster(PageCrossOriginIsolation isolation) {
  return (static_cast<uint8_t>(isolation) &
          static_cast<uint8_t>(PageCrossOriginIsolation::kCoopAndCoep)) != 0;
}
inline bool IsolatesByDocumentPolicy(PageCrossOriginIsolation isolation) {
  return (static_cast<uint8_t>(isolation) &
          static_cast<uint8_t>(
              PageCrossOriginIsolation::kDocumentIsolationPolicy)) != 0;
}

// A document's enforced Cross-Origin-Embedder-Policy.
enum class PageEmbedderPolicy : uint8_t {
  kNone = 0,
  kCredentialless = 1,
  kRequireCorp = 2,
};

// network::mojom::CrossOriginOpenerPolicyValue: a top-level document's
// Cross-Origin-Opener-Policy, as Chrome's browser commits it with the
// document's policy container, augmented with its embedder policy.
enum class PageOpenerPolicy : uint8_t {
  kUnsafeNone = 0,
  kSameOriginAllowPopups = 1,
  kSameOrigin = 2,
  kSameOriginPlusCoep = 3,
  kNoopenerAllowPopups = 4,
};

// The flags of a navigation's PageIsolation.
enum PageIsolationFlags : uint8_t {
  // The document commits in a browsing context group of its own, as Chrome's
  // browser swaps browsing instances for its opener policy
  // (BrowsingContextGroupSwap's kCoopSwap): its window loses its opener, each
  // window that it opened loses theirs, its name is cleared, and the windows
  // of its old group see it closed.
  kIsolationCoopSwap = 1 << 0,
};

// The cross-origin isolation of the document that the response of
// navigation `navigation` makes, kNavigationRequest for the navigation that
// opened the Page: its agent cluster's, the top-level document's, but none for
// a frame's response whose Content-Security-Policy sandboxes it, kCoopAndCoep
// for isolated, which the Page ANDs with the document's cross-origin-isolated
// feature, and kDocumentIsolationPolicy too for one that its own response's
// policy isolates. And its embedder policy, which its frames' documents of no
// response take from it, a top-level document's opener policy, unsafe-none
// for a frame's, and PageIsolationFlags. Its payload is the navigation's
// number, then a byte for each of the four.
struct PageIsolation {
  uint64_t navigation = kNavigationRequest;
  PageCrossOriginIsolation isolation = PageCrossOriginIsolation::kNone;
  PageEmbedderPolicy embedder_policy = PageEmbedderPolicy::kNone;
  PageOpenerPolicy opener_policy = PageOpenerPolicy::kUnsafeNone;
  uint8_t flags = 0;
};

// network::mojom::OriginAgentClusterValue: what a navigation's final response
// asks of its document's agent cluster with its Origin-Agent-Cluster header,
// as network::ParseOriginAgentCluster() reads it: a Structured Field Item that
// is a Boolean, with any parameters, `?1` for an origin-keyed agent cluster and
// `?0` for a site-keyed one, and anything else, two lines too, for nothing.
enum class OriginAgentClusterValue : uint8_t {
  kAbsent = 0,
  kTrue = 1,
  kFalse = 2,
};

// What the final response of navigation `navigation`, at `url`, asks of its
// document's agent cluster, which Chrome's browser records for the response's
// origin as NavigationRequest::CheckForIsolationOptIn() does, whatever comes of
// the response then. Its payload is the navigation's number, a byte whose bits
// 0 and 1 hold `requested` and whose bit 2 says
// `refused_after_frame_host_picked`, and the URL in UTF-8 as the rest.
struct PageAgentClusterRequest {
  uint64_t navigation = kNavigationRequest;
  OriginAgentClusterValue requested = OriginAgentClusterValue::kAbsent;
  // Whether the Session refuses the response after Chrome's browser would have
  // picked the frame host that commits it, and so registered its request in
  // the browsing instance, as NavigationRequest::
  // SelectFrameHostForOnResponseStarted() does before it fails a download and
  // checks the parent's frame-src, and before AncestorThrottle checks
  // frame-ancestors and X-Frame-Options.
  bool refused_after_frame_host_picked = false;
  std::string url;
};

// A redirect of request `number` of the Page, to `new_url`, which the Session
// holds until the Page answers. Its payload is the number, a byte, 1 if the
// Session upgraded the redirect's http: URL to https: for the request's
// upgrade_if_insecure, as net's RedirectInfo says, and 0 otherwise, and the
// new URL in UTF-8 as the rest.
struct PageRedirect {
  uint64_t number = 0;
  // Whether the Session made `new_url` https: from http:, as Blink's
  // ResourceLoader::WillFollowRedirect() hears it, which puts http: back for
  // the report-only policies.
  bool insecure_scheme_was_upgraded = false;
  std::string new_url;
};

// A violation that the Session found, as Chrome's network::mojom::CSPViolation
// carries it, but for the report endpoints, since Reporting is left out.
struct PageViolation {
  PageViolation();
  PageViolation(const PageViolation&);
  PageViolation(PageViolation&&);
  PageViolation& operator=(const PageViolation&);
  PageViolation& operator=(PageViolation&&);
  ~PageViolation();

  // The document that hears of it, a window's.
  uint64_t document = 0;
  // Whether the policy only reports.
  bool report_only = false;
  // The directive of the policy that held the URL, which may be the fallback
  // of the effective one, and the effective one, as Chrome names them.
  std::string directive;
  std::string effective_directive;
  // The line that the console shows, as the network service wrote it.
  std::string console_message;
  // In UTF-8: the URL that the policy blocked, as much of it as the document
  // may see.
  std::string blocked_url;
  // The policy's header value.
  std::string header;
  // Where the navigation started, as much of it as the document may see.
  std::string source_url;
  uint32_t source_line = 0;
  uint32_t source_column = 0;
};

// Mixed content that the Session found of a frame's navigation, as Chrome's
// MixedContentNavigationThrottle tells the navigating frame of it.
struct PageMixedContent {
  PageMixedContent();
  PageMixedContent(const PageMixedContent&);
  PageMixedContent(PageMixedContent&&);
  PageMixedContent& operator=(const PageMixedContent&);
  PageMixedContent& operator=(PageMixedContent&&);
  ~PageMixedContent();

  // The navigating frame's current document, which hears of it.
  uint64_t document = 0;
  // The document that makes it mixed content: the root's or the parent's.
  uint64_t mixed_content_document = 0;
  // The number of the navigation, a request's of the document or a
  // traversal's, from which the Page names the request's context.
  uint64_t navigation = 0;
  // Whether the navigation goes on, as one to a host of a local network does.
  bool allowed = false;
  // Whether the navigation had followed a redirect.
  bool had_redirect = false;
  // In UTF-8: the URL that is mixed content, the navigation's URL before its
  // redirects, where the navigation started, empty for none, and the URL that
  // Chrome's browser last committed for the document that makes it mixed
  // content, which document.open() leaves.
  std::string mixed_content_url;
  std::string url_before_redirects;
  std::string source_url;
  std::string mixed_content_document_url;
  uint32_t source_line = 0;
  uint32_t source_column = 0;
};

// What the headers of the response of navigation `navigation` say of its
// document's permissions policy, kNavigationRequest for the navigation that
// opened the Page. Its payload is the number, and Feature-Policy's node and
// Permissions-Policy's: the messages, each a byte that is 1 for an error and
// its text, and the entries, each its feature and its tokens, with how many
// there are before each list, a 32-bit number, as a text's size is. A byte of
// flags ends it: 1 if its Document-Policy says expect-no-linked-resources.
struct PagePermissionsPolicy {
  uint64_t navigation = kNavigationRequest;
  PermissionsPolicyHeaders headers;
  bool expects_no_linked_resources = false;
};

// A traversal of the session history to an entry of another document, which
// repeats the navigation that made document `record`, as Chrome's browser
// repeats an entry's own navigation, whose Initiator and Referer the Session
// keeps. Its payload is the number, as a request's, the record and the stored
// document, each a 64-bit number, a byte of flags, 1 for an entry that a
// navigation within that document made, a byte of the referrer policy, as a
// request's, and then the URL in UTF-8, which is the rest: the record's URL for
// an entry of its navigation, or one that a navigation within it gave it.
struct PageTraversalRequest {
  uint64_t number = 0;
  uint64_t record = kNoDocument;
  bool same_document_entry = false;
  // The policy that the record's Referer goes with: kDocument for the policy
  // of the navigation's own request, and for an entry that a navigation
  // within the document made, the document's policy when it made it, as
  // Chrome's FrameNavigationEntry keeps the referrer of each commit.
  PageReferrerPolicy referrer_policy = PageReferrerPolicy::kDocument;
  // The document that was at the entry when the back/forward cache took it,
  // which the Session may answer with a restore, and which is not always the
  // record's: kNoDocument for none.
  uint64_t stored_document = kNoDocument;
  std::string url;
};

// What a document that the Page has made is made of.
enum class PageDocumentSource : uint8_t {
  // A frame's first document, about:blank: the Page's, whose origin is
  // opaque, or a child frame's, of its parent's origin.
  kInitialEmpty = 0,
  // The response of a navigation, whose URL after its redirects is the
  // document's.
  kNavigationResponse = 1,
  // An about:blank that a navigation of a frame commits, of the origin of the
  // document that started it, its initiator.
  kAboutBlank = 2,
  // A frame's srcdoc document, about:srcdoc, of its parent's origin, whose
  // requests' referrer is its parent's.
  kSrcdoc = 3,
  // Chrome's error page, chrome-error://chromewebdata/, of an opaque origin,
  // which a frame commits once its navigation fails without a response.
  kErrorPage = 4,
  // A frame's document of a data: URL, of an opaque origin, which the Page
  // answers itself, as Chrome's browser does with no request on the wire.
  kDataUrl = 5,
  // A document of a blob: URL, which the Page answers itself from its Blob, of
  // the origin of the URL, which the document that started its navigation
  // has.
  kBlob = 6,
  // A document that takes the place of its frame's current document at the
  // same URL, in a new window of the same origin, with no navigation, for the
  // reason that a byte after the replaced document's ID gives.
  kReplacement = 7,
};

// Why a document of source 7 takes the place of its frame's.
enum class PageReplacementReason : uint8_t {
  // The result of the XSLT transform that an xml-stylesheet processing
  // instruction of the replaced document asked for, as Blink commits it with
  // CommitReason::kXSLT.
  kXsltResult = 1,
  // The string that the script of a javascript: URL gave, as Blink commits it
  // with CommitReason::kJavascriptUrl.
  kJavaScriptUrlResult = 2,
};

// What a navigation of type 72 is.
enum class PageLocalNavigationKind : uint8_t {
  // An about:blank, which commits as a document of source 2.
  kAboutBlank = 0,
  // A frame's data: URL, which commits as a document of source 5.
  kDataUrl = 1,
  // The frame's about:blank, data: or blob: URL that waited ended with no
  // document: a download of a data: URL, or one that a newer navigation or
  // document.open() canceled.
  kEnded = 2,
  // A blob: URL whose Blob the Page holds, of its initiator's origin, which
  // commits as a document of source 6 from a later task, or ends with kEnded
  // or kDownloaded. Its URL follows.
  kBlobUrl = 3,
  // The blob: URL that waited ended as a download, with no document, as a
  // response that is no document does.
  kDownloaded = 4,
  // A blob: URL that the Page holds no Blob of for its initiator, which
  // Chrome's browser fails with ERR_FILE_NOT_FOUND, and the frame keeps its
  // document. Its URL follows.
  kBlobUrlNotFound = 5,
  // An iframe's srcdoc, which commits as a document of source 3. Its
  // initiator is the frame's parent's document, whose policies it takes as
  // they are now, as the browser's NavigationPolicyContainerBuilder keeps
  // its parent's from its start.
  kSrcdoc = 6,
  // A frame's traversal to the entry of an about:blank's, a data: URL's or a
  // blob: URL's document that the Page made, which commits as a document of
  // that one's source, with the initiator's origin and policies that the
  // library kept of it, as Chrome's FrameNavigationEntry keeps them. In place
  // of an initiator it names that document, the entry's record, with no
  // policies, and the entry's URL follows, then the traversal's number, a
  // 64-bit number from the count of requests and traversals. The Session
  // answers that number with kResponseEnded alone: net::OK to commit, and
  // net::ERR_ABORTED for a record that the bound of records let go of, when
  // the traversal goes nowhere, as one through the Session to such a record.
  kTraversal = 7,
};

// Whether a navigation of type 72 of `kind` ended, and so names no initiator.
constexpr bool LocalNavigationEnded(PageLocalNavigationKind kind) {
  return kind == PageLocalNavigationKind::kEnded ||
         kind == PageLocalNavigationKind::kDownloaded;
}

// Whether a navigation of type 72 of `kind` names its URL.
constexpr bool LocalNavigationNamesUrl(PageLocalNavigationKind kind) {
  return kind == PageLocalNavigationKind::kBlobUrl ||
         kind == PageLocalNavigationKind::kBlobUrlNotFound ||
         kind == PageLocalNavigationKind::kTraversal;
}

// The URL of Chrome's error page, kUnreachableWebDataURL.
inline constexpr char kErrorPageUrl[] = "chrome-error://chromewebdata/";

// A document that a Page has made. Its payload is the ID, a 64-bit number, the
// source, a byte, a byte of flags, 1 for a sandboxed origin, 2 for a
// credentialless document, 4 for a sandbox that withholds downloads and 8 for
// an error page whose entry holds it as its record, the
// parent, a 64-bit number, then for a navigation's
// response
// the navigation's number, for an about:blank the initiator and the document
// that it replaces, and for a srcdoc document or an error page the document
// that it replaces, each a 64-bit number, and for a data: or blob: URL's
// document the initiator and the document that it replaces, then the URL, the
// rest of the payload, and for a replacement the document that it replaces, a
// byte for why, and the URL, the rest of the payload.
struct PageDocumentCommitted {
  uint64_t document = kNoDocument;
  PageDocumentSource source = PageDocumentSource::kInitialEmpty;
  // The document whose frame element holds this document's frame, or
  // kNoDocument for the top-level document.
  uint64_t parent = kNoDocument;
  // For kNavigationResponse.
  uint64_t navigation = kNavigationRequest;
  // For kAboutBlank, kDataUrl and kBlob: the document that started its
  // navigation.
  uint64_t initiator = kNoDocument;
  // For kAboutBlank, kSrcdoc, kErrorPage, kDataUrl, kBlob and kReplacement:
  // the frame's document that it takes the place of.
  uint64_t replaces = kNoDocument;
  // For kReplacement: why it takes that document's place.
  PageReplacementReason reason = PageReplacementReason::kXsltResult;
  // For kDataUrl, kBlob and kReplacement: the URL.
  std::string url;
  // Whether a sandbox makes its origin opaque, as it does that of every
  // document under it.
  bool sandboxed_origin = false;
  // Whether its sandbox withholds downloads, which its navigations then may
  // not start, as Blink's FrameLoader tells the browser with
  // initiator_frame_has_download_sandbox_flag.
  bool downloads_sandboxed = false;
  // Whether it is credentialless, as each document under it is, as its policy
  // container's is_credentialless says. The Page sends it for a document of
  // no network, and the library works it out for a navigation's response.
  bool credentialless = false;
  // For kErrorPage: whether its frame's entry in the session history names it
  // as the record of what a traversal to the entry repeats, the navigation
  // that failed, as Chrome's FrameNavigationEntry keeps the URL that failed;
  // not for a traversal's, whose entry keeps its own.
  bool holds_record = false;
  // Whether it goes on with the document sequence of the entry before it: a
  // traversal's, in the entry that it went to, with no redirect, and a reload's
  // or a replace's that keeps the old entry's, as HistoryItem::ForCommit()
  // has it, which the library takes for whether it shares that document's
  // history bases, or the record's, in a frame.
  bool continues_document_sequence = false;
};

// The window of a Page that it started with, which Evaluate names as 0.
inline constexpr uint64_t kOwnWindow = 0;

// Why a call fails whose context went before it settled, or that came for a
// window that has closed, as DevTools says when a page navigates while it
// waits.
inline constexpr std::string_view kContextDestroyed =
    "Execution context was destroyed.";

// The flags of a window that a page opened.
enum PageWindowFlags : uint8_t {
  // It has no opener, as noopener or noreferrer asked: a browsing context
  // group of its own, with no copy of its opener's sessionStorage, which
  // counts for no related window of its opener's. A window that a
  // credentialless document opens has no opener either, as the library tells
  // for itself, but a copy of the sessionStorage all the same, without it.
  kWindowNoOpener = 1 << 0,
  // It took sandbox flags of its opener's document, as Blink's
  // CreateNewWindow() gives a window those that propagate to auxiliary
  // browsing contexts, which Chrome's browser keeps as the frame policy of its
  // top-level frame: CrossOriginOpenerPolicyStatus::SanitizeResponse() fails
  // each of its navigations to a response whose opener policy is not
  // unsafe-none.
  kWindowSandboxed = 1 << 1,
};

// A window that a page of a Page opened. Its payload is the ID of the window's
// initial about:blank, which names the window from then on, a 64-bit number,
// the ID of the current document of the frame whose window.open() opened it, a
// 64-bit number, and a byte of PageWindowFlags.
struct PageWindowOpened {
  uint64_t window = kNoDocument;
  uint64_t opener = kNoDocument;
  uint8_t flags = 0;
};

// Where a dedicated worker's script comes from.
enum class PageWorkerSource : uint8_t {
  // The response of a request of Kind worker that the worker's creator made.
  kScriptResponse = 1,
  // A blob: URL of the creator's origin.
  kBlob = 2,
  // A data: URL, which gives the worker an opaque origin.
  kData = 3,
};

// A dedicated worker that a context of the Page has started. Its payload is
// the worker's ID, a 64-bit number larger than that of each document and
// worker before it, the ID of the context that started it, a 64-bit number,
// the source, a byte, a byte of flags, 1 for a module worker, the number of
// the request that fetched its script for kScriptResponse, and 0 for the
// others, a 64-bit number, and then, for kBlob, its URL in UTF-8, which is the
// rest.
struct PageWorkerStarted {
  PageWorkerStarted();
  PageWorkerStarted(PageWorkerStarted&&);
  PageWorkerStarted& operator=(PageWorkerStarted&&);
  ~PageWorkerStarted();

  uint64_t worker = kNoDocument;
  uint64_t creator = kNoDocument;
  PageWorkerSource source = PageWorkerSource::kScriptResponse;
  bool module = false;
  uint64_t request = 0;
  std::string url;
};

// network.mojom.UnencodedDigest: a digest that a response's Unencoded-Digest
// line asserts of its body, once decoded.
enum class PageDigestAlgorithm : uint8_t { kSha256 = 1, kSha512 = 2 };
struct PageUnencodedDigest {
  PageDigestAlgorithm algorithm = PageDigestAlgorithm::kSha256;
  // 32 bytes of SHA-256, or 64 of SHA-512.
  std::string digest;

  friend bool operator==(const PageUnencodedDigest&,
                         const PageUnencodedDigest&) = default;
};

// The response of a request, after any redirects, which the Session follows
// as a request of its own does.
struct PageResponseStarted {
  PageResponseStarted();
  PageResponseStarted(const PageResponseStarted&);
  PageResponseStarted& operator=(const PageResponseStarted&);
  PageResponseStarted(PageResponseStarted&&);
  PageResponseStarted& operator=(PageResponseStarted&&);
  ~PageResponseStarted();

  uint64_t number = 0;
  int32_t status = 0;
  // Whether the request followed a redirect to get here.
  bool redirected = false;
  // Whether the response's tainting is cors: a hop of the request went to
  // another origin than the document's, so the page's scripts read only the
  // header names that CORS lets them.
  bool cors = false;
  // For the navigation, when it started, as base::TimeTicks holds it, which
  // every process of the machine shares: what the document's
  // performance.timeOrigin counts from. 0 for the Page's own requests.
  int64_t navigation_start = 0;
  // Of the connection, as net::HttpResponseInfo has it: whether it went over
  // HTTP/2 or QUIC, and whether ALPN chose a protocol.
  bool was_fetched_via_spdy = false;
  bool was_alpn_negotiated = false;
  // For the navigation, what the document's navigator.connection gives. 0 for
  // the Page's own requests.
  PageConnection connection;
  // The URL of the response, in UTF-8.
  std::string url;
  // The status line's reason phrase, in bytes.
  std::string status_text;
  // What net::HttpConnectionInfoToString() calls the connection's protocol,
  // such as "h2", and the protocol that ALPN chose, "unknown" for none, each
  // a name of at most 64 characters.
  std::string connection_info;
  std::string alpn_negotiated_protocol;
  // For the navigation of a document, the Referer that its last hop sent, as
  // //net kept it through each redirect, which the document gives as
  // document.referrer: empty for none and for every other request.
  std::string referrer;
  // For the navigation of a document, whether its last hop was a POST: a
  // form's, which a 307 or a 308 keeps, or a traversal's that repeats one,
  // as Chrome's browser keeps the method that the frame committed with
  // last. Its back/forward cache keeps no document of a POST
  // (kHTTPMethodNotGET), and the document's entry keeps the form's data for
  // a reload to send again. False for every other request.
  bool posted = false;
  // The MIME type that the network service sniffed from the start of the
  // body of a response that it held back, which its URLResponseHead gives
  // Blink as the response's, and which a document then takes in place of
  // the Content-Type line's: IsSniffedMimeType(), or empty for a response
  // that was not sniffed.
  std::string sniffed_mime_type;
  // The header lines, each "name: value" and a line feed, as the C API's
  // events hold them, but for Set-Cookie and Set-Cookie2.
  std::string headers;
  // For the Performance Timeline, as Chrome's network service tells Blink:
  // how the last hop went;
  PageLoadTiming timing;
  // whether the response passed the Fetch Standard's TAO check on each hop,
  // and whether its tainting is opaque, as a script's is once a hop has gone
  // to another origin than the document's;
  bool timing_allow_passed = false;
  bool opaque = false;
  // whether the cache had the server validate it, and how many bytes had
  // come by its start, headers included, none for one from the cache;
  bool validated = false;
  int64_t received_bytes = 0;
  // how many redirects it followed, at most 20, and whether one went to
  // another origin than the URL it came from;
  uint32_t redirect_count = 0;
  bool cross_origin_redirect = false;
  // for the navigation, whether it restarted for Critical-CH, which Chrome
  // makes a redirect to where it started;
  bool restarted_for_critical_ch = false;
  // whether the HTTP cache answered it, or a redirect on its way, with a
  // stale response that stale-while-revalidate allows, and asks the Page to
  // revalidate it, as net::HttpResponseInfo's async_revalidation_requested
  // says of a request that allowed one, which Blink's
  // Resource::StaleRevalidationRequested() reads on each hop;
  bool async_revalidation_requested = false;
  // when its first hop started, when the last redirect's headers ended, 0
  // without one, and when the navigation restarted for Critical-CH, if no
  // redirect came after.
  int64_t first_request_start = 0;
  int64_t last_redirect_end = 0;
  int64_t critical_ch_restart = 0;
  // an opaque response's padding, which the Cache API counts beside its size
  // (response_padding.h), 0 for any other.
  int64_t padding = 0;
  // The digests that its Unencoded-Digest line asserts, as the network
  // service parses them: at most one of each algorithm.
  std::vector<PageUnencodedDigest> unencoded_digests;
};

// Bytes of a response's body.
struct PageResponseBody {
  PageResponseBody();
  PageResponseBody(PageResponseBody&&);
  PageResponseBody& operator=(PageResponseBody&&);
  ~PageResponseBody();

  uint64_t number = 0;
  std::string bytes;
};

// The end of a request.
struct PageResponseEnded {
  PageResponseEnded();
  PageResponseEnded(const PageResponseEnded&);
  PageResponseEnded(PageResponseEnded&&);
  PageResponseEnded& operator=(const PageResponseEnded&);
  PageResponseEnded& operator=(PageResponseEnded&&);
  ~PageResponseEnded();

  uint64_t number = 0;
  // net::OK when all of the body has come.
  int32_t net_error = 0;
  // What it took, as Chrome's network service tells Blink at its completion:
  // the body's bytes as they came over the wire, before any content coding
  // was undone, every byte received, headers included, and when it ended, a
  // time of base::TimeTicks in microseconds, 0 for a request that the library
  // refused before it started, as Blink fails such a fetch before it loads.
  int64_t encoded_body_size = 0;
  int64_t received_bytes = 0;
  int64_t completion_time = 0;
  // The last bytes of a navigation's body, at most kBodyWindow, that the
  // Session read at once with its end, which the Page takes with the end, in
  // one task, as Chrome's commit finds a body that has all come with its
  // completion (NavigationBodyLoader::StartLoadingBody()). Empty for any
  // other end.
  std::string body;
};

// Why Local Network Access ends a request of the Page's, as the
// cors_error_status of Chrome's URLLoaderCompletionStatus tells Blink. Its
// payload is the request's number, a byte for the error, 1 to 3 in the order of
// network::CorsError, and one for each of the two address spaces, 1 for
// loopback, 2 for local, 3 for public and 0 for unknown.
struct PageCorsError {
  uint64_t number = 0;
  network::CorsErrorStatus status;
};

// What a document or worker asks about the permissions of Local Network Access:
// what they are, for a script's query, under a number that the answer has too,
// or for one of them, which a request of its needs, as Chrome's browser asks
// for it in the document's name. The Session denies that one, as headless
// Chrome does, and remembers it, and answers nothing. The payload after the
// context's ID is the number, a 64-bit number, which is 0 for the ask alone,
// and a byte: 0 reads, 1 asks for the local network and 2 for loopback.
struct PageLocalNetworkQuestion {
  uint64_t number = 0;
  // Local or loopback, for the ask.
  std::optional<network::IPAddressSpace> asked_for;
};

// The permissions of Local Network Access that the Session holds to be refused
// for a document or worker. Its payload is the context, the number of the
// question that it answers, or 0 for a change that comes unasked, each a 64-bit
// number, and a byte of flags: 1 for the local network, 2 for loopback.
struct PageLocalNetworkPermissions {
  uint64_t context = kNoDocument;
  uint64_t question = 0;
  network::LocalNetworkRefusals refusals;
};

// CookieSameSite's values, and none for a cookie whose same-site mode is
// unspecified.
enum class PageCookieSameSite : uint8_t {
  kNone = 0,
  kStrict = 1,
  kLax = 2,
  kNoRestriction = 3,
};

// A cookie as the CookieStore hands it to a page, a CookieListItem: the
// cookie's own fields, its same-site mode as its access says, and when it
// expires, in microseconds since the Unix epoch, for one that does.
struct PageCookie {
  PageCookie();
  PageCookie(const PageCookie&);
  PageCookie& operator=(const PageCookie&);
  PageCookie(PageCookie&&);
  PageCookie& operator=(PageCookie&&);
  ~PageCookie();

  std::string name;
  std::string value;
  // As the cookie holds it: with a leading dot for a domain cookie.
  std::string domain;
  std::string path;
  std::optional<int64_t> expires;
  bool secure = false;
  PageCookieSameSite same_site = PageCookieSameSite::kNone;
  bool partitioned = false;
};

// A question of a CookieStore: the cookies of the document named `name`, or
// all of them.
struct PageCookieStoreGet {
  uint64_t question = 0;
  bool all = false;
  std::string name;
};

// A cookie that a CookieStore sets, as Blink's ToCookieParams() gives it to
// RestrictedCookieManager: always secure and never HttpOnly.
struct PageCookieStoreSet {
  PageCookieStoreSet();
  PageCookieStoreSet(PageCookieStoreSet&&);
  PageCookieStoreSet& operator=(PageCookieStoreSet&&);
  ~PageCookieStoreSet();

  uint64_t question = 0;
  std::string name;
  std::string value;
  // Empty for a host cookie, and otherwise with a leading dot.
  std::string domain;
  std::string path;
  // When it expires, a base::Time in microseconds since the Windows epoch: 0
  // for a session cookie, and the earliest time for one already expired.
  int64_t expiry = 0;
  // Strict, lax or no restriction.
  PageCookieSameSite same_site = PageCookieSameSite::kStrict;
  bool partitioned = false;
};

// The answer to a PageCookieStoreGet, in the order of the Session's cookie
// store.
struct PageCookieStoreCookies {
  PageCookieStoreCookies();
  PageCookieStoreCookies(PageCookieStoreCookies&&);
  PageCookieStoreCookies& operator=(PageCookieStoreCookies&&);
  ~PageCookieStoreCookies();

  uint64_t question = 0;
  std::vector<PageCookie> cookies;
};

// A change to the document's cookies that a CookieStore hears of: a cookie
// that was set, or one that went, whose value and expiry it does not hand on.
// Its payload names the document whose CookieStore listens first, then the
// subscription that heard of the change, a 64-bit number that a
// kCookieStoreListen gave, so that a change of a subscription that has ended
// goes unheard, as it goes with Blink's pipe, then a byte that is 1 for a
// cookie that went, and the cookie.
struct PageCookieStoreChange {
  uint64_t document = kNoDocument;
  uint64_t subscription = 0;
  bool deleted = false;
  PageCookie cookie;
};

// A message of a BroadcastChannel, as Chrome's browser process passes it
// between tabs: the channel's name, whether the message is locked to the
// agent cluster of the Page that sent it, as one that holds a WebAssembly
// module is, and the bytes of the message as SerializedScriptValue writes
// them, which the Session does not read. Its payload is the name after its
// size as a 32-bit number, the byte, and then the bytes, which are the rest.
struct PageBroadcast {
  PageBroadcast();
  PageBroadcast(const PageBroadcast&);
  PageBroadcast& operator=(const PageBroadcast&);
  PageBroadcast(PageBroadcast&&);
  PageBroadcast& operator=(PageBroadcast&&);
  ~PageBroadcast();

  // In UTF-8.
  std::string name;
  bool locked = false;
  std::string data;
  // For kBroadcastReceived: the serialized storage key of the context that
  // sent it, whose channels alone it reaches. Its payload starts with it, after
  // its size.
  std::string storage_key;
};

// Where a change to a storage area comes from, as Blink's StorageAreaSource
// says: a random token of the Storage object of the window that made it, by
// which that window drops its own echo, and the URL of its document, which a
// storage event gives other windows. The Session hands both on as they come,
// as Chrome's browser does. Its payload is the token's two 64-bit halves and
// then the URL after its size.
struct PageStorageSource {
  PageStorageSource();
  PageStorageSource(const PageStorageSource&);
  PageStorageSource& operator=(const PageStorageSource&);
  ~PageStorageSource();

  base::Token token;
  // In UTF-8.
  std::string page_url;
};

// A storage area that a document binds: the area's number, which the Page
// picks and never uses again, whether it is of localStorage or sessionStorage,
// and the number of its first observer, also new. The Session works out the
// area's storage key from the URL it loaded the document at, and the area
// stays the Page's after the document goes, as Blink's cached area stays the
// renderer's. Its payload is the document's ID, the area's number, the kind as
// a byte and the observer's number.
struct PageStorageBind {
  uint64_t area = 0;
  PageStorageKind kind = PageStorageKind::kLocal;
  uint64_t observer = 0;
};

// What kStorageGetAll asks for.
struct PageStorageGetAll {
  uint64_t area = 0;
  uint64_t observer = 0;
};

// A change that the Page makes to an area. A key and a value are the bytes
// that Blink sends: for localStorage a byte that says whether Latin-1 or
// UTF-16 follows, and for sessionStorage a key in UTF-8 and a value in UTF-16.
// The Session keeps them as they come.
//
// kStoragePut's payload is the area's number, the source, the key after its
// size, and the value, which is the rest. kStorageDelete's is the area's
// number, the source and the key, which is the rest. kStorageDeleteAll's is the
// area's number, the number of a new observer of the area or 0, and the
// source: Blink's Clear() takes a new observer when the window has not read the
// area, so that the first event the new one hears of is this one.
struct PageStorageMutation {
  PageStorageMutation();
  PageStorageMutation(PageStorageMutation&&);
  PageStorageMutation& operator=(PageStorageMutation&&);
  ~PageStorageMutation();

  uint64_t area = 0;
  PageStorageSource source;
  std::string key;
  std::string value;
  // kStorageDeleteAll's new observer, or 0.
  uint64_t observer = 0;
};

// What an area holds, which kStorageGetAll asked for: the area's number, a
// byte that is 1 in the last frame of the answer, and then the keys and values,
// each after its size, in the order of the Session's map.
struct PageStorageEntries {
  PageStorageEntries();
  PageStorageEntries(PageStorageEntries&&);
  PageStorageEntries& operator=(PageStorageEntries&&);
  ~PageStorageEntries();

  uint64_t area = 0;
  bool last = true;
  std::vector<std::pair<std::string, std::string>> entries;
};

// What happened to an area, which the Session tells each of its observers.
//
// kStorageKeyChanged's payload is the observer's number, the source, the key
// and the new value after their sizes, and then a byte that is 1 if the old
// value follows, which is the rest. kStorageKeyChangeFailed's is the
// observer's number, the source and the key, which is the rest.
// kStorageKeyDeleted's is the observer's number, the source, the key after its
// size, and a byte that is 1 if the old value follows. kStorageAllDeleted's is
// the observer's number, a byte that is 1 if the area held anything, and the
// source.
struct PageStorageEvent {
  PageStorageEvent();
  PageStorageEvent(const PageStorageEvent&);
  PageStorageEvent& operator=(const PageStorageEvent&);
  PageStorageEvent(PageStorageEvent&&);
  PageStorageEvent& operator=(PageStorageEvent&&);
  ~PageStorageEvent();

  uint64_t observer = 0;
  PageStorageSource source;
  std::string key;
  std::string new_value;
  std::optional<std::string> old_value;
  // kStorageAllDeleted.
  bool was_nonempty = false;
};

// A frame from a Page, once checked. Which fields it uses depends on `type`.
struct FrameFromPage {
  FrameFromPage();
  FrameFromPage(FrameFromPage&&);
  FrameFromPage& operator=(FrameFromPage&&);
  ~FrameFromPage();

  PageMessage type = PageMessage::kHello;
  // The document that a message of a type that NamesDocument() comes from.
  uint64_t document = kNoDocument;
  // kHello.
  uint32_t version = 0;
  // kRefused: why the Page refused.
  std::string reason;
  // kEvaluated.
  PageEvaluated evaluated;
  // kInputPlayed.
  PageInputPlayed input_played;
  // kLocated.
  PageLocated located;
  // kConsole.
  PageConsoleMessage console;
  // kUncaughtError.
  std::string uncaught_error;
  // kKnownGap.
  std::string known_gap;
  // kRequest.
  PageRequest request;
  // kCredit.
  PageCredit credit;
  // kGetCookies.
  uint64_t cookies_question = 0;
  // kSetCookie.
  std::string cookie_line;
  // kCancel.
  uint64_t cancelled = 0;
  // kSendDeferredRequest.
  uint64_t deferred_to_send = 0;
  // kRequestPriority.
  PageRequestPriority request_priority;
  // kFollowRedirect.
  uint64_t redirect_followed = 0;
  // kPolicyAdded: the meta element's content.
  std::string policy_added;
  // kCookieStoreGet.
  PageCookieStoreGet cookie_store_get;
  // kCookieStoreSet.
  PageCookieStoreSet cookie_store_set;
  // kCookieStoreListen: the number of a new subscription, or 0 to stop.
  uint64_t cookie_store_subscription = 0;
  // kBroadcast.
  PageBroadcast broadcast;
  // kCacheStorage.
  PageCacheStorageCall cache_storage_call;
  // kIndexedDb.
  PageIndexedDbCall indexed_db_call;
  // kStorageBuckets.
  PageStorageBucketCall storage_bucket_call;
  // kGetLocalNetworkPermissions.
  PageLocalNetworkQuestion local_network_question;
  // kGetFontTables.
  fonts::FaceFile font_face;
  // kDocumentCommitted.
  PageDocumentCommitted committed;
  // kFrameAttributes: whether the frame's element is credentialless, and
  // whether its sandbox withholds downloads, and its csp attribute, empty for
  // none.
  bool frame_credentialless = false;
  bool frame_downloads_sandboxed = false;
  std::string frame_csp_attribute;
  // kWorkerStarted.
  PageWorkerStarted worker_started;
  // kContextGone.
  uint64_t gone_context = kNoDocument;
  // kRequestBodyPart.
  PageRequestBodyPart request_body_part;
  // kRequestBodyEnded.
  PageRequestBodyEnded request_body_ended;
  // kUploadProgressTaken.
  uint64_t upload_progress_taken = 0;
  // kSameDocumentNavigation: the document's new URL.
  std::string same_document_url;
  // kAboutBlankNavigation: the document that started it, or for kTraversal
  // the entry's record, what it is, how many of the initiator's policies, the
  // first, its document takes, the URL of a blob: one and of kTraversal, and
  // kTraversal's number.
  uint64_t about_blank_initiator = kNoDocument;
  PageLocalNavigationKind local_navigation_kind =
      PageLocalNavigationKind::kAboutBlank;
  uint32_t local_navigation_policy_count = 0;
  std::string local_navigation_url;
  uint64_t local_traversal_number = 0;
  // kDocumentOpened: the document that opened it.
  uint64_t opener = kNoDocument;
  // kStorageBind.
  PageStorageBind storage_bind;
  // kStorageGetAll.
  PageStorageGetAll storage_get_all;
  // kStoragePut, kStorageDelete and kStorageDeleteAll.
  PageStorageMutation storage_mutation;
  // kStorageUnbind.
  uint64_t storage_unbind = 0;
  // kNetworkHint.
  PageNetworkHint network_hint;
  // kTraversalRequest.
  PageTraversalRequest traversal;
  // kRecordsReleased.
  std::vector<uint64_t> released_records;
  // kDocumentStored, kDocumentRestored and kDocumentEvicted.
  uint64_t cached_document = kNoDocument;
  // kWindowOpened.
  PageWindowOpened window_opened;
  // kWindowClosed.
  uint64_t closed_window = kNoDocument;
};

// A frame from a Session, once checked. Which fields it uses depends on
// `type`.
struct FrameFromSession {
  FrameFromSession();
  FrameFromSession(FrameFromSession&&);
  FrameFromSession& operator=(FrameFromSession&&);
  ~FrameFromSession();

  PageMessage type = PageMessage::kHello;
  // kHello.
  uint32_t version = 0;
  // kRefused: why the Session refused.
  std::string reason;
  // kStart.
  PageStart start;
  // kEvaluate.
  uint64_t call = 0;
  uint64_t window = kOwnWindow;
  std::string script;
  // kResponseStarted.
  PageResponseStarted response;
  // kResponseBody.
  PageResponseBody body;
  // kResponseEnded.
  PageResponseEnded ended;
  // kCorsError.
  PageCorsError cors_error;
  // kLocalNetworkPermissions.
  PageLocalNetworkPermissions local_network_permissions;
  // kCookies: the number of the question, and the line.
  uint64_t cookies_answer = 0;
  std::string cookies;
  // kCookieStoreCookies.
  PageCookieStoreCookies cookie_store_cookies;
  // kCookieStoreStored: the number of the question, and whether the cookie
  // was stored.
  uint64_t cookie_store_stored_answer = 0;
  bool cookie_store_stored = false;
  // kCookieStoreChange.
  PageCookieStoreChange cookie_store_change;
  // kBroadcastReceived.
  PageBroadcast broadcast;
  // kCacheStorageAnswer.
  PageCacheStorageAnswer cache_storage_answer;
  // kIndexedDbCallback.
  PageIndexedDbCallback indexed_db_callback;
  // kStorageBucketsAnswer.
  PageStorageBucketAnswer storage_bucket_answer;
  // kFontTables.
  PageFontTables font_tables;
  // kInput.
  PageInput input;
  // kLocate.
  PageLocate locate;
  // kRequestBodyCredit.
  PageCredit request_body_credit;
  // kUploadProgress.
  PageUploadProgress upload_progress;
  // kIsolation.
  PageIsolation isolation;
  // kAgentClusterRequest.
  PageAgentClusterRequest agent_cluster_request;
  // kRestore: the number of the traversal request.
  uint64_t restore = 0;
  // kEvictDocument: the document.
  uint64_t evicted_document = kNoDocument;
  // kRedirect.
  PageRedirect redirect;
  // kViolation.
  PageViolation violation;
  // kMixedContentFound.
  PageMixedContent mixed_content;
  // kPermissionsPolicy.
  PagePermissionsPolicy permissions_policy;
  // kStorageEntries.
  PageStorageEntries storage_entries;
  // kStorageKeyChanged, kStorageKeyChangeFailed, kStorageKeyDeleted and
  // kStorageAllDeleted.
  PageStorageEvent storage_event;
  // kStoragePart: a part of the next event's payload.
  std::string storage_part;
};

// Returns the frame of a message of `type` with `payload`, which is at most
// kMaxPayloadSize bytes.
std::string EncodeFrame(PageMessage type, std::string_view payload);

// Both ends speak exactly one version of the messages, kPageProtocolVersion,
// and refuse any other, because the Page program ships beside the library,
// built from the same tree. The build works it out as a fingerprint of the
// files that define the bytes of a message (page_protocol_version.py), into a
// header that only page_messages.cc reads, so a change to the messages needs no
// change to it.
std::string EncodeHello();
// Why an end refuses the other's hello of `version`, naming both versions, or
// nothing if it speaks that version too. `sender` and `receiver` name the two
// ends, as "the Page" and "the library".
std::optional<std::string> HelloRefusal(uint32_t version,
                                        std::string_view sender,
                                        std::string_view receiver);
// With the start's connection and fonts.
std::string EncodeStart(const PageStart& start);

// Returns what a Page starts with, from the "start" of mitto_page_open()'s
// options, or why it is not that. It has no connection and no fonts, which the
// library adds before it sends the start on.
base::expected<PageStart, std::string> ReadStart(const base::DictValue& dict);
// `script` is at most kMaxScriptSize bytes.
std::string EncodeEvaluate(uint64_t call,
                           uint64_t window,
                           std::string_view script);
// `evaluated.text` is at most kMaxEvaluatedTextSize bytes.
std::string EncodeEvaluated(const PageEvaluated& evaluated);
// `message.text` is at most kMaxConsoleTextSize bytes.
std::string EncodeConsole(const PageConsoleMessage& message);
// `text` is at most kMaxPayloadSize bytes.
std::string EncodeUncaughtError(std::string_view text);
// `name` is at most kMaxPayloadSize bytes.
std::string EncodeKnownGap(std::string_view name);
// The request fits in a frame.
// Each of the Page's messages that NamesDocument() takes the document's ID
// first.
std::string EncodeRequest(uint64_t document, const PageRequest& request);
std::string EncodeCancel(uint64_t number);
std::string EncodeSendDeferredRequest(uint64_t number);
std::string EncodeRequestPriority(const PageRequestPriority& priority);
std::string EncodeCredit(const PageCredit& credit);
// `part`'s bytes are at most kBodyWindow bytes.
std::string EncodeRequestBodyPart(const PageRequestBodyPart& part);
std::string EncodeRequestBodyEnded(const PageRequestBodyEnded& ended);
std::string EncodeRequestBodyCredit(const PageCredit& credit);
std::string EncodeUploadProgress(const PageUploadProgress& progress);
std::string EncodeUploadProgressTaken(uint64_t number);
std::string EncodeIsolation(const PageIsolation& isolation);
std::string EncodeAgentClusterRequest(const PageAgentClusterRequest& request);
// The URL fits in a frame.
std::string EncodeRedirect(const PageRedirect& redirect);
std::string EncodeFollowRedirect(uint64_t number);
std::string EncodePolicyAdded(uint64_t document, std::string_view content);
// Whether `violation` fits in a frame, which EncodeViolation() needs.
bool ViolationFits(const PageViolation& violation);
std::string EncodeViolation(const PageViolation& violation);
// Whether `found` fits in a frame, which EncodeMixedContentFound() needs.
bool MixedContentFits(const PageMixedContent& found);
std::string EncodeMixedContentFound(const PageMixedContent& found);
std::string EncodePermissionsPolicy(const PagePermissionsPolicy& policy);
std::string EncodeGetCookies(uint64_t document, uint64_t question);
// `line` is at most kMaxCookieLineSize bytes.
std::string EncodeSetCookie(uint64_t document, std::string_view line);
std::string EncodeLoaded(uint64_t document);
// The URL and the headers fit in a frame.
std::string EncodeResponseStarted(const PageResponseStarted& response);
// `bytes` is at most kBodyWindow bytes.
std::string EncodeResponseBody(uint64_t number, std::string_view bytes);
std::string EncodeResponseEnded(const PageResponseEnded& ended);
std::string EncodeCorsError(const PageCorsError& error);
std::string EncodeGetLocalNetworkPermissions(
    uint64_t context,
    const PageLocalNetworkQuestion& question);
std::string EncodeLocalNetworkPermissions(
    const PageLocalNetworkPermissions& permissions);
// `line` is at most kMaxPayloadSize - 8 bytes.
std::string EncodeCookies(uint64_t answer, std::string_view line);
// The name fits in a frame.
std::string EncodeCookieStoreGet(uint64_t document,
                                 const PageCookieStoreGet& get);
// The cookie fits in a frame.
std::string EncodeCookieStoreSet(uint64_t document,
                                 const PageCookieStoreSet& set);
// `subscription` is that of a new subscription, or 0 to stop.
std::string EncodeCookieStoreListen(uint64_t document, uint64_t subscription);
// The cookies fit in a frame.
std::string EncodeCookieStoreCookies(const PageCookieStoreCookies& cookies);
std::string EncodeCookieStoreStored(uint64_t answer, bool stored);
// The cookie fits in a frame.
std::string EncodeCookieStoreChange(const PageCookieStoreChange& change);
// Whether a broadcast fits in a frame, with the ID of its document.
bool BroadcastFits(const PageBroadcast& broadcast);
// Whether a received broadcast fits in a frame, with its origin.
bool BroadcastReceivedFits(const PageBroadcast& broadcast);
// The broadcast fits in a frame.
std::string EncodeBroadcast(uint64_t document, const PageBroadcast& broadcast);
// The frame of a call of document `document`'s Cache API.
std::string EncodeCacheStorage(uint64_t document,
                               const PageCacheStorageCall& call);
// The frame of a call of document `document`'s IndexedDB.
std::string EncodeIndexedDb(uint64_t document, const PageIndexedDbCall& call);
// The frame of a call of document `document`'s Storage Buckets API.
std::string EncodeStorageBuckets(uint64_t document,
                                 const PageStorageBucketCall& call);
// The frame of an answer of the Storage Buckets API, which fits.
std::string EncodeStorageBucketsAnswer(const PageStorageBucketAnswer& answer);
// The frame of a question for the tables of a face.
std::string EncodeGetFontTables(const fonts::FaceFile& face);
// The frame of the answer to one, as EncodeFontAnswer() says.
std::string EncodeFontTables(const PageFontTables& answer);

// `input.samples` are some that InputSamplesRefusal() finds nothing wrong with,
// at most kMaxInputSamplesSize bytes.
std::string EncodeInput(const PageInput& input);
std::string EncodeInputPlayed(const PageInputPlayed& played);
// `locate.selector` is one that SelectorRefusal() finds nothing wrong with.
std::string EncodeLocate(const PageLocate& locate);
std::string EncodeLocated(const PageLocated& located);
std::string EncodeBroadcastReceived(const PageBroadcast& broadcast);
std::string EncodeDocumentCommitted(const PageDocumentCommitted& committed);
// `csp_attribute` is at most kMaxCspAttributeSize bytes.
std::string EncodeFrameAttributes(uint64_t document,
                                  bool credentialless,
                                  bool downloads_sandboxed,
                                  std::string_view csp_attribute);
std::string EncodeWorkerStarted(const PageWorkerStarted& started);
std::string EncodeContextGone(uint64_t context);
// `url` is at most kMaxPayloadSize - 8 bytes.
std::string EncodeSameDocumentNavigation(uint64_t document,
                                         std::string_view url);
// `traversal.url` is at most kMaxPayloadSize - 26 bytes.
std::string EncodeTraversalRequest(uint64_t document,
                                   const PageTraversalRequest& traversal);
// `records` holds one at least, and at most kMaxPayloadSize / 8.
std::string EncodeRecordsReleased(const std::vector<uint64_t>& records);
std::string EncodeDocumentStored(uint64_t document);
std::string EncodeRestore(uint64_t number);
std::string EncodeDocumentRestored(uint64_t document);
std::string EncodeDocumentEvicted(uint64_t document);
std::string EncodeEvictDocument(uint64_t document);
// `policy_count` is how many of the initiator's policies the document takes,
// and `url` a blob: one's, for a kind that names it, and empty for another.
std::string EncodeAboutBlankNavigation(uint64_t document,
                                       uint64_t initiator,
                                       PageLocalNavigationKind kind,
                                       uint32_t policy_count,
                                       std::string_view url = {});
// Message 72 of kind kTraversal, of `document`'s frame to the entry of
// `record` at `url`, numbered `number`.
std::string EncodeLocalTraversal(uint64_t document,
                                 uint64_t record,
                                 std::string_view url,
                                 uint64_t number);
std::string EncodeDocumentOpened(uint64_t document, uint64_t opener);
std::string EncodeWindowOpened(const PageWindowOpened& opened);
std::string EncodeWindowClosed(uint64_t window);
std::string EncodeStorageBind(uint64_t document, const PageStorageBind& bind);
std::string EncodeStorageGetAll(const PageStorageGetAll& get_all);
// Whether a mutation fits in a frame.
bool StorageMutationFits(const PageStorageMutation& mutation);
// The mutation fits in a frame. `type` is kStoragePut, kStorageDelete or
// kStorageDeleteAll, which reads only the area, the observer and the source.
std::string EncodeStorageMutation(PageMessage type,
                                  const PageStorageMutation& mutation);
std::string EncodeStorageUnbind(uint64_t area);
// The hint's URL fits in a frame.
std::string EncodeNetworkHint(uint64_t document, const PageNetworkHint& hint);
// Returns the frames that hold what an area holds, at most kMaxPayloadSize
// bytes each, the last of which says so. An entry that cannot fit in a frame
// of its own is left out, which no area that the Session keeps holds.
std::vector<std::string> EncodeStorageEntries(
    uint64_t area,
    const std::vector<std::pair<std::string, std::string>>& entries);
// Whether an event's payload is at most kMaxStorageEventSize bytes.
bool StorageEventFits(const PageStorageEvent& event);
// Returns the frames of an event that fits: one, or parts of type
// kStoragePart and then the event's frame with the rest. `type` is
// kStorageKeyChanged, kStorageKeyChangeFailed, kStorageKeyDeleted or
// kStorageAllDeleted.
std::vector<std::string> EncodeStorageEvent(PageMessage type,
                                            const PageStorageEvent& event);

// Returns what a frame from a Page says, or why the Session refuses it.
base::expected<FrameFromPage, std::string> ReadFrameFromPage(
    uint32_t type,
    std::string payload);

// Returns what a frame from a Session says, or why the Page refuses it.
base::expected<FrameFromSession, std::string> ReadFrameFromSession(
    uint32_t type,
    std::string payload);

// Cuts the bytes that arrive into frames.
class FrameReader {
 public:
  enum class Result {
    kFrame,
    kNeedMore,
    // The next frame's payload is larger than kMaxPayloadSize, and nothing more
    // can be read.
    kTooLarge,
  };

  FrameReader();

  FrameReader(const FrameReader&) = delete;
  FrameReader& operator=(const FrameReader&) = delete;

  ~FrameReader();

  void Append(base::span<const uint8_t> bytes);

  // Takes the next whole frame into `type` and `payload`, if one has arrived.
  // After kTooLarge, `size` holds the size that the frame claimed.
  Result Next(uint32_t& type, std::string& payload, size_t& size);

 private:
  std::string buffer_;
  // Where the next frame starts in `buffer_`.
  size_t offset_ = 0;
};

}  // namespace mitto

#endif  // MITTO_PAGE_MESSAGES_H_
