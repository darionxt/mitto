// Feeds any bytes to the code that reads what a Page sends its Session over
// their channel: the frame reader and the checks of each message. They come
// from the Page process, which runs a site's scripts and may be hostile. Each
// frame goes to the Page's reader of what a Session sends too, which refuses
// one that only a Page sends, and reads a Cache API answer, the tables of a
// font, a caller's input, a response's end and the error of a request's address
// back as their bytes.
//
// The first byte of the input says how the channel cuts up the rest, which is
// the frames.

#include "mitto/page_messages.h"

#include <stddef.h>
#include <stdint.h>

#include <algorithm>
#include <string>

#include "base/check.h"
#include "base/check_op.h"
#include "base/compiler_specific.h"
#include "base/containers/span.h"
#include "base/notreached.h"
#include "base/strings/string_util.h"
#include "base/types/expected.h"
#include "mitto/cache_storage_messages.h"
#include "mitto/font_messages.h"
#include "mitto/header_rules.h"
#include "mitto/input_messages.h"

namespace {

// What the Page reads of a frame, as one that its Session sent.
void ReadAsFromSession(uint32_t type, const std::string& payload) {
  const base::expected<mitto::FrameFromSession, std::string> frame =
      mitto::ReadFrameFromSession(type, payload);
  if (!frame.has_value()) {
    CHECK(!frame.error().empty());
    return;
  }
  CHECK_EQ(static_cast<uint32_t>(frame->type), type);
  if (frame->type == mitto::PageMessage::kCacheStorageAnswer) {
    CHECK_EQ(mitto::EncodeCacheStorageAnswer(frame->cache_storage_answer),
             payload);
  }
  if (frame->type == mitto::PageMessage::kFontTables) {
    CHECK_EQ(mitto::EncodeFontAnswer(frame->font_tables), payload);
  }
  if (frame->type == mitto::PageMessage::kLocate) {
    CHECK_EQ(mitto::EncodeLocate(frame->locate).substr(mitto::kFrameHeaderSize),
             payload);
  }
  // An input, whose samples the player walks once more.
  if (frame->type == mitto::PageMessage::kInput) {
    CHECK_EQ(mitto::EncodeInput(frame->input).substr(mitto::kFrameHeaderSize),
             payload);
    size_t count = 0;
    uint64_t duration = 0;
    mitto::InputSampleReader samples(frame->input.samples);
    while (!samples.done()) {
      const base::expected<mitto::InputSample, std::string> sample =
          samples.Next();
      CHECK(sample.has_value());
      ++count;
      duration += sample->wait;
    }
    CHECK_GT(count, 0u);
    CHECK_LE(count, mitto::kMaxInputSamples);
    CHECK_LE(duration, mitto::kMaxInputDuration);
  }
  // The error of an address, in spaces that give it.
  if (frame->type == mitto::PageMessage::kCorsError) {
    using mitto::network::CorsError;
    using mitto::network::IPAddressSpace;
    const mitto::network::CorsErrorStatus& status = frame->cors_error.status;
    if (status.cors_error == CorsError::kInvalidLocalNetworkAccess) {
      CHECK(status.resource_address_space != status.inconsistent_address_space);
    } else {
      CHECK(status.resource_address_space == IPAddressSpace::kLoopback ||
            status.resource_address_space == IPAddressSpace::kLocal);
      CHECK(status.inconsistent_address_space == IPAddressSpace::kUnknown);
    }
    CHECK_EQ(mitto::EncodeCorsError(frame->cors_error)
                 .substr(mitto::kFrameHeaderSize),
             payload);
  }
  // The permissions of a context, as an answer or unasked.
  if (frame->type == mitto::PageMessage::kLocalNetworkPermissions) {
    CHECK_NE(frame->local_network_permissions.context, mitto::kNoDocument);
    CHECK_EQ(
        mitto::EncodeLocalNetworkPermissions(frame->local_network_permissions)
            .substr(mitto::kFrameHeaderSize),
        payload);
  }
  // An end, with the last bytes of a body that may come in it.
  if (frame->type == mitto::PageMessage::kResponseEnded) {
    CHECK_LE(frame->ended.body.size(), mitto::kBodyWindow);
    CHECK_EQ(mitto::EncodeResponseEnded(frame->ended)
                 .substr(mitto::kFrameHeaderSize),
             payload);
  }
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  // SAFETY: libFuzzer says `data` holds `size` bytes.
  base::span<const uint8_t> input = UNSAFE_BUFFERS(base::span(data, size));
  if (input.empty()) {
    return 0;
  }
  const size_t piece = std::max<size_t>(input.front(), 1);
  input = input.subspan(1u);

  mitto::FrameReader reader;
  while (!input.empty()) {
    const size_t taken = std::min(piece, input.size());
    reader.Append(input.first(taken));
    input = input.subspan(taken);
    uint32_t type = 0;
    std::string payload;
    size_t frame_size = 0;
    while (true) {
      const mitto::FrameReader::Result result =
          reader.Next(type, payload, frame_size);
      if (result == mitto::FrameReader::Result::kNeedMore) {
        break;
      }
      if (result == mitto::FrameReader::Result::kTooLarge) {
        CHECK_GT(frame_size, mitto::kMaxPayloadSize);
        return 0;
      }
      CHECK_LE(payload.size(), mitto::kMaxPayloadSize);
      ReadAsFromSession(type, payload);
      const base::expected<mitto::FrameFromPage, std::string> frame =
          mitto::ReadFrameFromPage(type, payload);
      if (!frame.has_value()) {
        CHECK(!frame.error().empty());
        continue;
      }
      // A message of a document names it first, never as 0.
      if (mitto::NamesDocument(frame->type)) {
        CHECK_GE(payload.size(), 8u);
        CHECK_NE(frame->document, mitto::kNoDocument);
      } else {
        CHECK_EQ(frame->document, mitto::kNoDocument);
      }
      switch (frame->type) {
        case mitto::PageMessage::kHello:
          CHECK_EQ(payload.size(), 4u);
          break;
        case mitto::PageMessage::kRefused:
          CHECK(base::IsStringUTF8AllowingNoncharacters(frame->reason));
          break;
        case mitto::PageMessage::kEvaluated:
          CHECK(base::IsStringUTF8AllowingNoncharacters(frame->evaluated.text));
          CHECK_EQ(frame->evaluated.text.size() + 9, payload.size());
          break;
        case mitto::PageMessage::kInputPlayed:
          CHECK_EQ(mitto::EncodeInputPlayed(frame->input_played)
                       .substr(mitto::kFrameHeaderSize),
                   payload);
          break;
        case mitto::PageMessage::kLocated:
          CHECK_EQ(mitto::EncodeLocated(frame->located)
                       .substr(mitto::kFrameHeaderSize),
                   payload);
          break;
        case mitto::PageMessage::kConsole:
          CHECK(base::IsStringUTF8AllowingNoncharacters(frame->console.text));
          CHECK_EQ(frame->console.text.size() + 1, payload.size());
          break;
        case mitto::PageMessage::kUncaughtError:
          CHECK(base::IsStringUTF8AllowingNoncharacters(frame->uncaught_error));
          break;
        case mitto::PageMessage::kRequest:
          CHECK_NE(frame->request.number, mitto::kNavigationRequest);
          // Only a navigation has a navigation's flags, only a fetch, a beacon
          // or a ping outlives its document, a frame's navigation always names
          // a target, and a top-level one may name another window's.
          CHECK((!frame->request.user_activation && !frame->request.reload) ||
                frame->request.kind == mitto::PageRequestKind::kNavigation ||
                mitto::IsFrameNavigationKind(frame->request.kind));
          CHECK(!frame->request.keepalive ||
                frame->request.kind == mitto::PageRequestKind::kFetch ||
                frame->request.kind == mitto::PageRequestKind::kBeacon ||
                frame->request.kind == mitto::PageRequestKind::kPing);
          CHECK(mitto::IsFrameNavigationKind(frame->request.kind)
                    ? frame->request.target != 0
                    : frame->request.target == 0 ||
                          frame->request.kind ==
                              mitto::PageRequestKind::kNavigation);
          CHECK(!frame->request.no_referrer || frame->request.referrer.empty());
          // Only a fetch has a cache mode or a redirect mode of its own, but
          // another request may take its frame's force-cache.
          CHECK(frame->request.kind == mitto::PageRequestKind::kFetch ||
                (frame->request.redirect_mode ==
                     mitto::PageRedirectMode::kFollow &&
                 (frame->request.cache_mode == mitto::PageCacheMode::kDefault ||
                  (frame->request.cache_mode ==
                       mitto::PageCacheMode::kForceCache &&
                   mitto::TakesFrameCacheMode(frame->request.kind)))));
          // Only an XMLHttpRequest forces a preflight, and only an asynchronous
          // one with a body reports its upload.
          CHECK(!frame->request.force_preflight ||
                frame->request.kind == mitto::PageRequestKind::kXhr);
          CHECK(!frame->request.reports_upload ||
                (frame->request.kind == mitto::PageRequestKind::kXhr &&
                 frame->request.body && !frame->request.synchronous));
          // Only a subresource's GET may take a stale response.
          CHECK(!frame->request.allows_stale ||
                (frame->request.method == "GET" &&
                 frame->request.kind != mitto::PageRequestKind::kNavigation &&
                 !mitto::IsFrameNavigationKind(frame->request.kind)));
          // Only a fetch's body streams, and then none comes with it.
          CHECK(!frame->request.streams_body ||
                (frame->request.kind == mitto::PageRequestKind::kFetch &&
                 !frame->request.body));
          // A navigation's request has a method, lines or a body only as a
          // form's POST of a body of the top-level frame, of an iframe or of a
          // frame element's frame.
          CHECK((frame->request.kind != mitto::PageRequestKind::kNavigation &&
                 !mitto::IsFrameNavigationKind(frame->request.kind)) ||
                (frame->request.method == "GET" &&
                 frame->request.headers.empty() && !frame->request.body) ||
                ((frame->request.kind == mitto::PageRequestKind::kNavigation ||
                  frame->request.kind == mitto::PageRequestKind::kIframe ||
                  frame->request.kind == mitto::PageRequestKind::kFrame) &&
                 frame->request.method == "POST" && frame->request.body));
          // An object's or an embed's image goes as an image element's, and a
          // text track as a media element's resource: in mode no-cors with
          // credentials, or in mode cors with them or with those of the same
          // origin.
          CHECK((frame->request.kind != mitto::PageRequestKind::kObjectImage &&
                 frame->request.kind != mitto::PageRequestKind::kEmbedImage &&
                 frame->request.kind != mitto::PageRequestKind::kTrack) ||
                (frame->request.mode == mitto::PageRequestMode::kCors
                     ? frame->request.credentials !=
                           mitto::PageCredentialsMode::kOmit
                     : ((frame->request.mode ==
                             mitto::PageRequestMode::kKindDefault ||
                         frame->request.mode ==
                             mitto::PageRequestMode::kNoCors) &&
                        (frame->request.credentials ==
                             mitto::PageCredentialsMode::kKindDefault ||
                         frame->request.credentials ==
                             mitto::PageCredentialsMode::kInclude))));
          // Only a fetch of mode same-origin asks the cache alone.
          CHECK(frame->request.cache_mode !=
                    mitto::PageCacheMode::kOnlyIfCached ||
                frame->request.mode == mitto::PageRequestMode::kSameOrigin);
          CHECK(base::IsStringUTF8AllowingNoncharacters(frame->request.url));
          CHECK(
              base::IsStringUTF8AllowingNoncharacters(frame->request.referrer));
          CHECK(mitto::IsHttpToken(frame->request.method));
          CHECK(!mitto::IsForbiddenMethod(frame->request.method));
          // Only a kind whose fetch has integrity metadata carries expected
          // public keys: each of 32 bytes, none twice, and at most one empty
          // entry for keys of another size.
          CHECK(frame->request.expected_public_keys.empty() ||
                frame->request.kind == mitto::PageRequestKind::kScript ||
                frame->request.kind == mitto::PageRequestKind::kFetch ||
                frame->request.kind == mitto::PageRequestKind::kStyle ||
                frame->request.kind == mitto::PageRequestKind::kFont ||
                frame->request.kind == mitto::PageRequestKind::kModule ||
                frame->request.kind == mitto::PageRequestKind::kModuleJson ||
                frame->request.kind == mitto::PageRequestKind::kModuleCss);
          CHECK_LE(frame->request.expected_public_keys.size(),
                   mitto::kMaxExpectedPublicKeys);
          CHECK_LE(std::ranges::count_if(
                       frame->request.expected_public_keys,
                       [](const std::string& key) { return key.empty(); }),
                   1);
          for (const std::string& key : frame->request.expected_public_keys) {
            CHECK(key.empty() || key.size() == mitto::kEd25519PublicKeySize);
          }
          // Only a navigation submits a form or says where it started.
          CHECK(!frame->request.form_submission ||
                frame->request.kind == mitto::PageRequestKind::kNavigation ||
                mitto::IsFrameNavigationKind(frame->request.kind));
          CHECK((frame->request.source_url.empty() &&
                 frame->request.source_line == 0 &&
                 frame->request.source_column == 0) ||
                frame->request.kind == mitto::PageRequestKind::kNavigation ||
                mitto::IsFrameNavigationKind(frame->request.kind));
          CHECK(base::IsStringUTF8AllowingNoncharacters(
              frame->request.source_url));
          // A navigation's redirects are the Session's to upgrade.
          CHECK(!frame->request.upgrade_if_insecure ||
                (frame->request.kind != mitto::PageRequestKind::kNavigation &&
                 !mitto::IsFrameNavigationKind(frame->request.kind)));
          // Only a ping says whether it sends Ping-From.
          CHECK(!frame->request.ping_from ||
                frame->request.kind == mitto::PageRequestKind::kPing);
          // Only a fetch's GET as an element makes it is a link's preload,
          // never in mode same-origin or without credentials, and in mode
          // no-cors only with them.
          CHECK(!frame->request.link_preload ||
                (frame->request.kind == mitto::PageRequestKind::kFetch &&
                 frame->request.method == "GET" &&
                 frame->request.headers.empty() && !frame->request.body &&
                 !frame->request.keepalive && !frame->request.deferred &&
                 !frame->request.synchronous && !frame->request.streams_body &&
                 frame->request.redirect_mode ==
                     mitto::PageRedirectMode::kFollow &&
                 frame->request.mode != mitto::PageRequestMode::kSameOrigin &&
                 frame->request.credentials !=
                     mitto::PageCredentialsMode::kOmit &&
                 (frame->request.mode != mitto::PageRequestMode::kNoCors ||
                  frame->request.credentials ==
                      mitto::PageCredentialsMode::kInclude)));
          // Read back, it is the same frame.
          CHECK_EQ(mitto::EncodeRequest(frame->document, frame->request)
                       .substr(mitto::kFrameHeaderSize),
                   payload);
          break;
        case mitto::PageMessage::kUploadProgressTaken:
          CHECK_EQ(payload.size(), 8u);
          break;
        case mitto::PageMessage::kCredit:
          CHECK_GT(frame->credit.bytes, 0u);
          CHECK_LE(frame->credit.bytes, mitto::kBodyWindow);
          break;
        case mitto::PageMessage::kGetCookies:
          CHECK_EQ(payload.size(), 16u);
          break;
        case mitto::PageMessage::kSetCookie:
          CHECK(base::IsStringUTF8AllowingNoncharacters(frame->cookie_line));
          break;
        case mitto::PageMessage::kLoaded:
          CHECK_EQ(payload.size(), 8u);
          break;
        case mitto::PageMessage::kCancel:
        case mitto::PageMessage::kSendDeferredRequest:
        case mitto::PageMessage::kFollowRedirect:
          CHECK_EQ(payload.size(), 8u);
          break;
        case mitto::PageMessage::kRequestPriority:
          CHECK_EQ(payload.size(), 9u);
          CHECK_GE(frame->request_priority.priority, 3);
          CHECK_LE(frame->request_priority.priority, 6);
          break;
        case mitto::PageMessage::kKnownGap:
          CHECK(base::IsStringUTF8AllowingNoncharacters(frame->known_gap));
          CHECK_EQ(frame->known_gap.size(), payload.size());
          break;
        case mitto::PageMessage::kCookieStoreGet: {
          const mitto::PageCookieStoreGet& get = frame->cookie_store_get;
          CHECK(base::IsStringUTF8AllowingNoncharacters(get.name));
          CHECK(!get.all || get.name.empty());
          CHECK_EQ(get.name.size() + 17, payload.size());
          break;
        }
        case mitto::PageMessage::kCookieStoreSet: {
          const mitto::PageCookieStoreSet& set = frame->cookie_store_set;
          CHECK(base::IsStringUTF8AllowingNoncharacters(set.name));
          CHECK(base::IsStringUTF8AllowingNoncharacters(set.value));
          CHECK(base::IsStringUTF8AllowingNoncharacters(set.domain));
          CHECK(base::IsStringUTF8AllowingNoncharacters(set.path));
          CHECK_NE(set.same_site, mitto::PageCookieSameSite::kNone);
          CHECK_LE(
              static_cast<uint8_t>(set.same_site),
              static_cast<uint8_t>(mitto::PageCookieSameSite::kNoRestriction));
          CHECK_EQ(set.name.size() + set.value.size() + set.domain.size() +
                       set.path.size() + 38,
                   payload.size());
          break;
        }
        case mitto::PageMessage::kCookieStoreListen:
          CHECK_EQ(payload.size(), 16u);
          break;
        case mitto::PageMessage::kBroadcast: {
          const mitto::PageBroadcast& broadcast = frame->broadcast;
          CHECK(base::IsStringUTF8AllowingNoncharacters(broadcast.name));
          CHECK(mitto::BroadcastFits(broadcast));
          CHECK_EQ(broadcast.name.size() + broadcast.data.size() + 13,
                   payload.size());
          break;
        }
        case mitto::PageMessage::kCacheStorage:
          // What the reader takes is exactly what the writer writes, after
          // the document's ID.
          CHECK_EQ(mitto::EncodeCacheStorageCall(frame->cache_storage_call),
                   std::string_view(payload).substr(8));
          break;
        case mitto::PageMessage::kSameDocumentNavigation:
          CHECK(base::IsStringUTF8AllowingNoncharacters(
              frame->same_document_url));
          CHECK_EQ(frame->same_document_url.size() + 8, payload.size());
          break;
        case mitto::PageMessage::kAboutBlankNavigation:
          CHECK_EQ(frame->about_blank_initiator == mitto::kNoDocument,
                   mitto::LocalNavigationEnded(frame->local_navigation_kind));
          CHECK_EQ(mitto::LocalNavigationNamesUrl(frame->local_navigation_kind),
                   !frame->local_navigation_url.empty());
          CHECK(base::IsStringUTF8AllowingNoncharacters(
              frame->local_navigation_url));
          // A traversal takes no policies, and names its number last.
          if (frame->local_navigation_kind ==
              mitto::PageLocalNavigationKind::kTraversal) {
            CHECK_EQ(frame->local_navigation_policy_count, 0u);
            CHECK_EQ(payload.size(), 29u + frame->local_navigation_url.size());
            // Read back, it is the same frame.
            CHECK_EQ(mitto::EncodeLocalTraversal(frame->document,
                                                 frame->about_blank_initiator,
                                                 frame->local_navigation_url,
                                                 frame->local_traversal_number)
                         .substr(mitto::kFrameHeaderSize),
                     payload);
            break;
          }
          CHECK_EQ(frame->local_traversal_number, 0u);
          CHECK_EQ(payload.size(), 21u + frame->local_navigation_url.size());
          // Read back, it is the same frame.
          CHECK_EQ(mitto::EncodeAboutBlankNavigation(
                       frame->document, frame->about_blank_initiator,
                       frame->local_navigation_kind,
                       frame->local_navigation_policy_count,
                       frame->local_navigation_url)
                       .substr(mitto::kFrameHeaderSize),
                   payload);
          break;
        case mitto::PageMessage::kDocumentOpened:
          CHECK_NE(frame->opener, mitto::kNoDocument);
          CHECK_EQ(payload.size(), 16u);
          break;
        case mitto::PageMessage::kIndexedDb:
          CHECK_EQ(mitto::EncodeIndexedDbCall(frame->indexed_db_call),
                   std::string_view(payload).substr(8));
          break;
        case mitto::PageMessage::kStorageBuckets:
          CHECK_EQ(mitto::EncodeStorageBucketCall(frame->storage_bucket_call),
                   std::string_view(payload).substr(8));
          break;
        case mitto::PageMessage::kGetLocalNetworkPermissions:
          CHECK_EQ(frame->local_network_question.number == 0,
                   frame->local_network_question.asked_for.has_value());
          CHECK_EQ(mitto::EncodeGetLocalNetworkPermissions(
                       frame->document, frame->local_network_question)
                       .substr(mitto::kFrameHeaderSize),
                   payload);
          break;
        case mitto::PageMessage::kGetFontTables:
          CHECK_EQ(mitto::EncodeFontQuestion(frame->font_face), payload);
          break;
        case mitto::PageMessage::kDocumentCommitted: {
          const mitto::PageDocumentCommitted& committed = frame->committed;
          CHECK_NE(committed.document, mitto::kNoDocument);
          CHECK_NE(committed.document, committed.parent);
          // The byte of flags.
          CHECK_EQ(payload[9],
                   (committed.sandboxed_origin ? 1 : 0) |
                       (committed.credentialless ? 2 : 0) |
                       (committed.downloads_sandboxed ? 4 : 0) |
                       (committed.holds_record ? 8 : 0) |
                       (committed.continues_document_sequence ? 16 : 0));
          // Only an error page's entry holds it as its record.
          CHECK(!committed.holds_record ||
                committed.source == mitto::PageDocumentSource::kErrorPage);
          // A navigation's response, a srcdoc and an error page name one more
          // ID, the number of the navigation or the document that it
          // replaces, and an about:blank, a data: or a blob: URL's document
          // two, its initiator and what it replaces.
          switch (committed.source) {
            case mitto::PageDocumentSource::kInitialEmpty:
              CHECK_EQ(payload.size(), 18u);
              break;
            case mitto::PageDocumentSource::kNavigationResponse:
            case mitto::PageDocumentSource::kSrcdoc:
            case mitto::PageDocumentSource::kErrorPage:
              CHECK_EQ(payload.size(), 26u);
              break;
            case mitto::PageDocumentSource::kAboutBlank:
              CHECK_EQ(payload.size(), 34u);
              break;
            // A data: or blob: URL's document names its URL after them.
            case mitto::PageDocumentSource::kDataUrl:
            case mitto::PageDocumentSource::kBlob:
              CHECK_GT(payload.size(), 34u);
              CHECK_EQ(committed.url.size(), payload.size() - 34u);
              break;
            // A replacement names the document that it replaces, its reason,
            // a transform's result or a javascript: URL's string, and its URL.
            case mitto::PageDocumentSource::kReplacement:
              CHECK_GT(payload.size(), 27u);
              CHECK_EQ(static_cast<uint8_t>(payload[26]),
                       static_cast<uint8_t>(committed.reason));
              CHECK(committed.reason ==
                        mitto::PageReplacementReason::kXsltResult ||
                    committed.reason ==
                        mitto::PageReplacementReason::kJavaScriptUrlResult);
              CHECK_EQ(committed.url.size(), payload.size() - 27u);
              break;
          }
          break;
        }
        case mitto::PageMessage::kWorkerStarted: {
          const mitto::PageWorkerStarted& started = frame->worker_started;
          CHECK_NE(started.worker, mitto::kNoDocument);
          CHECK_NE(started.creator, mitto::kNoDocument);
          CHECK_NE(started.worker, started.creator);
          // Only a script's response names its request, and only a blob: URL
          // is named.
          CHECK_EQ(started.source == mitto::PageWorkerSource::kScriptResponse,
                   started.request != mitto::kNavigationRequest);
          CHECK_EQ(started.source == mitto::PageWorkerSource::kBlob,
                   !started.url.empty());
          CHECK(base::IsStringUTF8AllowingNoncharacters(started.url));
          CHECK_EQ(started.url.size() + 26, payload.size());
          break;
        }
        case mitto::PageMessage::kTraversalRequest:
          CHECK_NE(frame->traversal.record, mitto::kNoDocument);
          CHECK(base::IsStringUTF8AllowingNoncharacters(frame->traversal.url));
          CHECK_EQ(
              mitto::EncodeTraversalRequest(frame->document, frame->traversal)
                  .substr(mitto::kFrameHeaderSize),
              payload);
          break;
        case mitto::PageMessage::kRecordsReleased:
          CHECK(!frame->released_records.empty());
          CHECK_EQ(mitto::EncodeRecordsReleased(frame->released_records)
                       .substr(mitto::kFrameHeaderSize),
                   payload);
          break;
        case mitto::PageMessage::kPolicyAdded:
          CHECK(base::IsStringUTF8AllowingNoncharacters(frame->policy_added));
          CHECK_EQ(
              mitto::EncodePolicyAdded(frame->document, frame->policy_added)
                  .substr(mitto::kFrameHeaderSize),
              payload);
          break;
        case mitto::PageMessage::kFrameAttributes:
          CHECK(base::IsStringASCII(frame->frame_csp_attribute));
          CHECK(mitto::IsValidHeaderValue(frame->frame_csp_attribute));
          CHECK_LE(frame->frame_csp_attribute.size(),
                   mitto::kMaxCspAttributeSize);
          CHECK_EQ(
              mitto::EncodeFrameAttributes(
                  frame->document, frame->frame_credentialless,
                  frame->frame_downloads_sandboxed, frame->frame_csp_attribute)
                  .substr(mitto::kFrameHeaderSize),
              payload);
          break;
        case mitto::PageMessage::kDocumentStored:
        case mitto::PageMessage::kDocumentRestored:
        case mitto::PageMessage::kDocumentEvicted:
          CHECK_NE(frame->cached_document, mitto::kNoDocument);
          CHECK_EQ(payload.size(), 8u);
          break;
        case mitto::PageMessage::kContextGone:
          CHECK_NE(frame->gone_context, mitto::kNoDocument);
          CHECK_EQ(payload.size(), 8u);
          break;
        case mitto::PageMessage::kWindowOpened:
          CHECK_NE(frame->window_opened.window, mitto::kNoDocument);
          CHECK_NE(frame->window_opened.opener, mitto::kNoDocument);
          CHECK_EQ(frame->window_opened.flags &
                       ~(mitto::kWindowNoOpener | mitto::kWindowSandboxed),
                   0);
          // Read back, it is the same frame.
          CHECK_EQ(mitto::EncodeWindowOpened(frame->window_opened)
                       .substr(mitto::kFrameHeaderSize),
                   payload);
          break;
        case mitto::PageMessage::kWindowClosed:
          CHECK_NE(frame->closed_window, mitto::kOwnWindow);
          CHECK_EQ(payload.size(), 8u);
          break;
        case mitto::PageMessage::kStorageBind:
          CHECK_EQ(payload.size(), 25u);
          CHECK(frame->storage_bind.kind == mitto::PageStorageKind::kLocal ||
                frame->storage_bind.kind == mitto::PageStorageKind::kSession);
          break;
        case mitto::PageMessage::kStorageGetAll:
          CHECK_EQ(payload.size(), 16u);
          break;
        case mitto::PageMessage::kStoragePut:
        case mitto::PageMessage::kStorageDelete:
        case mitto::PageMessage::kStorageDeleteAll: {
          const mitto::PageStorageMutation& mutation = frame->storage_mutation;
          CHECK(base::IsStringUTF8AllowingNoncharacters(
              mutation.source.page_url));
          CHECK(mitto::StorageMutationFits(mutation));
          // Read back, it is the same frame.
          CHECK_EQ(mitto::EncodeStorageMutation(frame->type, mutation)
                       .substr(mitto::kFrameHeaderSize),
                   payload);
          break;
        }
        case mitto::PageMessage::kStorageUnbind:
          CHECK_EQ(payload.size(), 8u);
          break;
        case mitto::PageMessage::kNetworkHint: {
          const mitto::PageNetworkHint& hint = frame->network_hint;
          // Only a preconnect may carry credentials.
          CHECK(!hint.allow_credentials ||
                hint.type == mitto::PageNetworkHintType::kPreconnect);
          CHECK(base::IsStringUTF8AllowingNoncharacters(hint.url));
          CHECK_EQ(mitto::EncodeNetworkHint(frame->document, hint)
                       .substr(mitto::kFrameHeaderSize),
                   payload);
          break;
        }
        case mitto::PageMessage::kRequestBodyPart:
          CHECK_GT(frame->request_body_part.bytes.size(), 0u);
          CHECK_LE(frame->request_body_part.bytes.size(), mitto::kBodyWindow);
          CHECK_EQ(frame->request_body_part.bytes.size() + 8, payload.size());
          break;
        case mitto::PageMessage::kRequestBodyEnded:
          CHECK_EQ(payload.size(), 9u);
          break;
        case mitto::PageMessage::kStart:
        case mitto::PageMessage::kEvaluate:
        case mitto::PageMessage::kInput:
        case mitto::PageMessage::kLocate:
        case mitto::PageMessage::kResponseStarted:
        case mitto::PageMessage::kResponseBody:
        case mitto::PageMessage::kResponseEnded:
        case mitto::PageMessage::kCookies:
        case mitto::PageMessage::kCookieStoreCookies:
        case mitto::PageMessage::kCookieStoreStored:
        case mitto::PageMessage::kCookieStoreChange:
        case mitto::PageMessage::kBroadcastReceived:
        case mitto::PageMessage::kStorageEntries:
        case mitto::PageMessage::kStorageKeyChanged:
        case mitto::PageMessage::kStorageKeyChangeFailed:
        case mitto::PageMessage::kStorageKeyDeleted:
        case mitto::PageMessage::kStorageAllDeleted:
        case mitto::PageMessage::kStoragePart:
        case mitto::PageMessage::kCacheStorageAnswer:
        case mitto::PageMessage::kIndexedDbCallback:
        case mitto::PageMessage::kStorageBucketsAnswer:
        case mitto::PageMessage::kRequestBodyCredit:
        case mitto::PageMessage::kUploadProgress:
        case mitto::PageMessage::kLocalNetworkPermissions:
        case mitto::PageMessage::kCorsError:
        case mitto::PageMessage::kPermissionsPolicy:
        case mitto::PageMessage::kIsolation:
        case mitto::PageMessage::kAgentClusterRequest:
        case mitto::PageMessage::kRestore:
        case mitto::PageMessage::kEvictDocument:
        case mitto::PageMessage::kRedirect:
        case mitto::PageMessage::kViolation:
        case mitto::PageMessage::kMixedContentFound:
        case mitto::PageMessage::kFontTables:
          // Only a Session sends these.
          NOTREACHED();
      }
    }
  }
  return 0;
}
