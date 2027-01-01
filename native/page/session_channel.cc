#include "mitto/page/session_channel.h"

#include <stdint.h>

#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/check.h"
#include "base/functional/bind.h"
#include "base/functional/callback.h"
#include "base/location.h"
#include "base/memory/raw_ref.h"
#include "base/memory/scoped_refptr.h"
#include "base/message_loop/message_pump_type.h"
#include "base/notreached.h"
#include "base/process/process.h"
#include "base/run_loop.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_split.h"
#include "base/task/single_thread_task_runner.h"
#include "base/threading/thread.h"
#include "base/types/expected.h"
#include "build/build_config.h"
#include "mitto/dom/broadcast_channel_service.h"
#include "mitto/dom/event_loop.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/machine_mouse.h"
#include "mitto/dom/style_engine.h"
#include "mitto/fonts/font_copies.h"
#include "mitto/page/input_player.h"
#include "mitto/page/input_queue.h"
#include "mitto/page/input_receiver.h"
#include "mitto/page/script_runner.h"
#include "mitto/page/session_cookie_jar.h"
#include "mitto/page/session_fonts.h"
#include "mitto/page/session_sender.h"
#include "mitto/page/session_storage_backend.h"
#include "mitto/page_channel.h"
#include "mitto/page_messages.h"
#include "v8/include/v8-callbacks.h"
#include "v8/include/v8-isolate.h"

#if BUILDFLAG(IS_POSIX)
#include <unistd.h>
#endif

#if BUILDFLAG(IS_MAC)
#include <sys/event.h>

#include "base/files/scoped_file.h"
#include "base/message_loop/message_pump_for_io.h"
#include "base/task/current_thread.h"
#endif

namespace mitto {
namespace {

// Ends the Page process at once, from any thread, whatever its scripts are
// doing. A Page keeps nothing that has to be saved.
[[noreturn]] void EndProcess(int exit_code) {
  base::Process::TerminateCurrentProcessImmediately(exit_code);
}

// Ends the process with the code that says so, when V8 cannot get the memory
// it needs, rather than with the crash that V8 would make of it.
[[noreturn]] void OnOutOfMemory(const char* location,
                                const v8::OOMDetails& details) {
  EndProcess(kPageExitOutOfMemory);
}

// The Page's end of the channel, on the Page program's I/O thread. It hands
// each message to the main thread, which runs the scripts, and lives until the
// process ends.
class SessionLink final : public PageChannel::Delegate
#if BUILDFLAG(IS_MAC)
    ,
                          public base::MessagePumpForIO::FdWatcher
#endif
{
 public:
  // What the Session sends goes to the main thread on the queue of its task
  // type: the start on the queue of what belongs to no frame, a script to
  // evaluate on the inspector's, as DevTools' Runtime.evaluate, and each part
  // of a response on the loading queue, as Blink's URLLoader hands it over.
  // What a caller types goes to the input queue, a sample at a time.
  SessionLink(scoped_refptr<base::SingleThreadTaskRunner> main_thread,
              scoped_refptr<base::SingleThreadTaskRunner> inspector,
              scoped_refptr<base::SingleThreadTaskRunner> networking,
              scoped_refptr<base::SingleThreadTaskRunner> input,
              StartV8Callback start_v8,
              SessionCookieJar& cookie_jar,
              SessionStorageBackend& storage_backend,
              SessionFonts& session_fonts)
      : main_thread_(std::move(main_thread)),
        inspector_(std::move(inspector)),
        networking_(std::move(networking)),
        input_(std::move(input)),
        start_v8_(std::move(start_v8)),
        cookie_jar_(cookie_jar),
        storage_backend_(storage_backend),
        session_fonts_(session_fonts) {}

  SessionLink(const SessionLink&) = delete;
  SessionLink& operator=(const SessionLink&) = delete;

  ~SessionLink() override = default;

  void Start(SessionArgument session) {
    if (!WatchParent(session.parent)) {
      // The process that holds the library has gone already.
      EndProcess(0);
    }
    channel_ = PageChannel::Start(std::move(session.channel), *this);
    if (!channel_) {
      EndProcess(kPageExitRefused);
    }
    // What the Page's threads send, which this thread sends in the order it
    // came.
    sender_ = base::MakeRefCounted<SessionSender>(base::BindRepeating(
        [](scoped_refptr<base::SingleThreadTaskRunner> io_thread,
           SessionLink* link, std::string frame) {
          io_thread->PostTask(
              FROM_HERE,
              base::BindOnce(&SessionLink::SendToSession,
                             base::Unretained(link), std::move(frame)));
        },
        base::SingleThreadTaskRunner::GetCurrentDefault(),
        base::Unretained(this)));
    input_player_ = std::make_unique<InputPlayer>(base::BindRepeating(
        [](SessionLink* link, InputStep step) {
          link->input_queue_.Push(std::move(step));
          link->input_->PostTask(FROM_HERE,
                                 base::BindOnce(&SessionLink::InputOnMainThread,
                                                base::Unretained(link)));
        },
        base::Unretained(this)));
    channel_->Send(EncodeHello());
  }

  void SendToSession(std::string frame) { channel_->Send(std::move(frame)); }

  // Tells the Session why, and ends the process once it has been told.
  void Refuse(std::string why) {
    channel_->Send(EncodeFrame(PageMessage::kRefused, why));
    channel_->WhenWritten(base::BindOnce(&EndProcess, kPageExitRefused));
    refused_ = true;
  }

 private:
  // PageChannel::Delegate:
  void OnFrame(uint32_t type, std::string payload) override {
    if (refused_) {
      return;
    }
    // A storage event too large for a frame comes as parts before its own
    // frame, whose payload follows them.
    if (hello_received_ &&
        type == static_cast<uint32_t>(PageMessage::kStoragePart)) {
      if (payload.size() > kMaxStorageEventSize - storage_part_.size()) {
        Refuse("parts of a storage event larger than any");
        return;
      }
      storage_part_.append(payload);
      return;
    }
    if (!storage_part_.empty()) {
      if (type < static_cast<uint32_t>(PageMessage::kStorageKeyChanged) ||
          type > static_cast<uint32_t>(PageMessage::kStorageAllDeleted)) {
        Refuse("parts of a storage event before a message that is not one");
        return;
      }
      std::string joined = std::move(storage_part_);
      storage_part_ = std::string();
      joined.append(payload);
      payload = std::move(joined);
    }
    base::expected<FrameFromSession, std::string> frame =
        ReadFrameFromSession(type, std::move(payload));
    if (!frame.has_value()) {
      Refuse(std::move(frame).error());
      return;
    }
    if (frame->type == PageMessage::kRefused) {
      // The Session refused what this sent, and closes the channel.
      EndProcess(kPageExitRefused);
    }
    if (!hello_received_) {
      if (frame->type != PageMessage::kHello) {
        Refuse(base::StrCat({"message type ", base::NumberToString(type),
                             " came before the hello"}));
        return;
      }
      if (std::optional<std::string> refusal =
              HelloRefusal(frame->version, "the library", "the Page")) {
        Refuse(*std::move(refusal));
        return;
      }
      hello_received_ = true;
      return;
    }
    switch (frame->type) {
      case PageMessage::kHello:
        Refuse("a second hello");
        return;
      case PageMessage::kStart:
        if (started_) {
          Refuse("a second start");
          return;
        }
        started_ = true;
        main_thread_->PostTask(
            FROM_HERE,
            base::BindOnce(&SessionLink::StartOnMainThread,
                           base::Unretained(this),
                           base::SingleThreadTaskRunner::GetCurrentDefault(),
                           std::move(frame->start)));
        return;
      case PageMessage::kEvaluate:
        if (!started_) {
          Refuse("a script came before the start");
          return;
        }
        inspector_->PostTask(
            FROM_HERE, base::BindOnce(&SessionLink::EvaluateOnMainThread,
                                      base::Unretained(this), frame->call,
                                      frame->window, std::move(frame->script)));
        return;
      case PageMessage::kInput:
        if (!started_) {
          Refuse("an input came before the start");
          return;
        }
        input_player_->Play(std::move(frame->input));
        return;
      case PageMessage::kLocate:
        if (!started_) {
          Refuse("a question for an element came before the start");
          return;
        }
        input_player_->Locate(std::move(frame->locate));
        return;
      case PageMessage::kResponseStarted:
      case PageMessage::kResponseBody:
      case PageMessage::kResponseEnded:
      case PageMessage::kRequestBodyCredit:
      case PageMessage::kUploadProgress:
      case PageMessage::kCorsError:
      case PageMessage::kRedirect:
        if (!started_) {
          Refuse("a response came before the start");
          return;
        }
        // A worker's request goes to its thread.
        if (sender_->Route(*frame)) {
          return;
        }
        networking_->PostTask(
            FROM_HERE,
            base::BindOnce(&SessionLink::ResponseOnMainThread,
                           base::Unretained(this), *std::move(frame)));
        return;
      case PageMessage::kRestore:
        if (!started_) {
          Refuse("a restore came before the start");
          return;
        }
        // In place of a traversal's response, in order with the responses.
        networking_->PostTask(
            FROM_HERE,
            base::BindOnce(&SessionLink::ResponseOnMainThread,
                           base::Unretained(this), *std::move(frame)));
        return;
      case PageMessage::kEvictDocument:
        if (!started_) {
          Refuse("an eviction came before the start");
          return;
        }
        // In order with the restores.
        networking_->PostTask(
            FROM_HERE,
            base::BindOnce(&SessionLink::ResponseOnMainThread,
                           base::Unretained(this), *std::move(frame)));
        return;
      case PageMessage::kViolation:
        if (!started_) {
          Refuse("a violation came before the start");
          return;
        }
        if (!sender_->Named(frame->violation.document)) {
          Refuse(base::StrCat({"a violation for document ",
                               base::NumberToString(frame->violation.document),
                               ", which the Page never named"}));
          return;
        }
        // In order with the responses, before the end of the navigation that
        // it refuses.
        networking_->PostTask(
            FROM_HERE,
            base::BindOnce(&SessionLink::ResponseOnMainThread,
                           base::Unretained(this), *std::move(frame)));
        return;
      case PageMessage::kMixedContentFound:
        if (!started_) {
          Refuse("mixed content came before the start");
          return;
        }
        for (const uint64_t document :
             {frame->mixed_content.document,
              frame->mixed_content.mixed_content_document}) {
          if (!sender_->Named(document)) {
            Refuse(base::StrCat({"mixed content for document ",
                                 base::NumberToString(document),
                                 ", which the Page never named"}));
            return;
          }
        }
        // In order with the responses, before the end of the navigation.
        networking_->PostTask(
            FROM_HERE,
            base::BindOnce(&SessionLink::ResponseOnMainThread,
                           base::Unretained(this), *std::move(frame)));
        return;
      case PageMessage::kPermissionsPolicy:
        if (!started_) {
          Refuse("a permissions policy came before the start");
          return;
        }
        // As for an isolation.
        networking_->PostTask(
            FROM_HERE,
            base::BindOnce(&SessionLink::ResponseOnMainThread,
                           base::Unretained(this), *std::move(frame)));
        return;
      case PageMessage::kAgentClusterRequest:
        if (!started_) {
          Refuse("an agent cluster request came before the start");
          return;
        }
        // As for an isolation, which it comes before.
        networking_->PostTask(
            FROM_HERE,
            base::BindOnce(&SessionLink::ResponseOnMainThread,
                           base::Unretained(this), *std::move(frame)));
        return;
      case PageMessage::kIsolation:
        if (!started_) {
          Refuse("a cross-origin isolation came before the start");
          return;
        }
        // Only a document's navigation has one, which goes to the main
        // thread's networking queue in order with its response.
        networking_->PostTask(
            FROM_HERE,
            base::BindOnce(&SessionLink::ResponseOnMainThread,
                           base::Unretained(this), *std::move(frame)));
        return;
      case PageMessage::kCookies:
        // The main thread waits for this, so it is handed over here.
        if (!cookie_jar_->Answer(frame->cookies_answer,
                                 std::move(frame->cookies))) {
          Refuse(base::StrCat({"cookies for question ",
                               base::NumberToString(frame->cookies_answer),
                               ", which no script waits for"}));
        }
        return;
      case PageMessage::kCookieStoreCookies: {
        const uint64_t question = frame->cookie_store_cookies.question;
        if (!cookie_jar_->AnswerCookieStoreGet(
                std::move(frame->cookie_store_cookies))) {
          Refuse(base::StrCat({"cookies for CookieStore question ",
                               base::NumberToString(question),
                               ", which no script waits for"}));
        }
        return;
      }
      case PageMessage::kCookieStoreStored:
        if (!cookie_jar_->AnswerCookieStoreSet(
                frame->cookie_store_stored_answer,
                frame->cookie_store_stored)) {
          Refuse(base::StrCat(
              {"an answer for CookieStore question ",
               base::NumberToString(frame->cookie_store_stored_answer),
               ", which no script waits for"}));
        }
        return;
      case PageMessage::kCookieStoreChange: {
        const uint64_t subscription = frame->cookie_store_change.subscription;
        if (!cookie_jar_->CookieStoreChanged(
                std::move(frame->cookie_store_change))) {
          Refuse(base::StrCat({"a change of CookieStore subscription ",
                               base::NumberToString(subscription),
                               ", which the Page has not made"}));
        }
        return;
      }
      case PageMessage::kStorageEntries: {
        // The main thread waits for this, so it is handed over here.
        const uint64_t area = frame->storage_entries.area;
        if (!storage_backend_->AnswerEntries(
                std::move(frame->storage_entries))) {
          Refuse(base::StrCat({"entries of storage area ",
                               base::NumberToString(area),
                               ", which no script waits for"}));
        }
        return;
      }
      case PageMessage::kFontTables:
        // The main thread waits for this too.
        if (!session_fonts_->Answer(std::move(frame->font_tables))) {
          Refuse("tables of a font that no text waits for");
        }
        return;
      case PageMessage::kStorageKeyChanged:
      case PageMessage::kStorageKeyChangeFailed:
      case PageMessage::kStorageKeyDeleted:
      case PageMessage::kStorageAllDeleted:
        if (!started_) {
          Refuse("a storage event came before the start");
          return;
        }
        storage_backend_->OnEvent(frame->type, std::move(frame->storage_event));
        return;
      case PageMessage::kBroadcastReceived:
        if (!started_) {
          Refuse("a broadcast came before the start");
          return;
        }
        main_thread_->PostTask(
            FROM_HERE, base::BindOnce(&SessionLink::BroadcastOnMainThread,
                                      base::Unretained(this),
                                      std::move(frame->broadcast)));
        return;
      case PageMessage::kCacheStorageAnswer:
        if (!started_) {
          Refuse("a Cache API answer came before the start");
          return;
        }
        // To the queue of the context that asked, which Blink binds
        // CacheStorage and its Caches to.
        if (std::optional<std::string> why = sender_->RouteCacheStorage(
                std::move(frame->cache_storage_answer))) {
          Refuse(*std::move(why));
        }
        return;
      case PageMessage::kLocalNetworkPermissions:
        if (!started_) {
          Refuse("local network permissions came before the start");
          return;
        }
        // To the queue of the context that asked.
        if (std::optional<std::string> why =
                sender_->RouteLocalNetworkPermissions(
                    frame->local_network_permissions)) {
          Refuse(*std::move(why));
        }
        return;
      case PageMessage::kStorageBucketsAnswer:
        if (!started_) {
          Refuse("a Storage Buckets answer came before the start");
          return;
        }
        // To the queue of the context that asked, which Blink binds
        // StorageBucketManager to.
        if (std::optional<std::string> why = sender_->RouteStorageBucket(
                std::move(frame->storage_bucket_answer))) {
          Refuse(*std::move(why));
        }
        return;
      case PageMessage::kIndexedDbCallback:
        if (!started_) {
          Refuse("an IndexedDB callback came before the start");
          return;
        }
        // To the queue of the context that called, which Blink binds
        // IndexedDB's interfaces to.
        if (std::optional<std::string> why = sender_->RouteIndexedDb(
                std::move(frame->indexed_db_callback))) {
          Refuse(*std::move(why));
        }
        return;
      case PageMessage::kRefused:
      case PageMessage::kEvaluated:
      case PageMessage::kInputPlayed:
      case PageMessage::kLocated:
      case PageMessage::kConsole:
      case PageMessage::kUncaughtError:
      case PageMessage::kRequest:
      case PageMessage::kCredit:
      case PageMessage::kRequestBodyPart:
      case PageMessage::kRequestBodyEnded:
      case PageMessage::kUploadProgressTaken:
      case PageMessage::kGetCookies:
      case PageMessage::kSetCookie:
      case PageMessage::kLoaded:
      case PageMessage::kCancel:
      case PageMessage::kSendDeferredRequest:
      case PageMessage::kRequestPriority:
      case PageMessage::kFollowRedirect:
      case PageMessage::kKnownGap:
      case PageMessage::kCookieStoreGet:
      case PageMessage::kCookieStoreSet:
      case PageMessage::kCookieStoreListen:
      case PageMessage::kBroadcast:
      case PageMessage::kCacheStorage:
      case PageMessage::kIndexedDb:
      case PageMessage::kStorageBuckets:
      case PageMessage::kGetLocalNetworkPermissions:
      case PageMessage::kDocumentCommitted:
      case PageMessage::kSameDocumentNavigation:
      case PageMessage::kAboutBlankNavigation:
      case PageMessage::kDocumentOpened:
      case PageMessage::kWorkerStarted:
      case PageMessage::kContextGone:
      case PageMessage::kStorageBind:
      case PageMessage::kStorageGetAll:
      case PageMessage::kStoragePut:
      case PageMessage::kStorageDelete:
      case PageMessage::kStorageDeleteAll:
      case PageMessage::kStorageUnbind:
      case PageMessage::kStoragePart:
      case PageMessage::kNetworkHint:
      case PageMessage::kTraversalRequest:
      case PageMessage::kRecordsReleased:
      case PageMessage::kDocumentStored:
      case PageMessage::kDocumentRestored:
      case PageMessage::kDocumentEvicted:
      case PageMessage::kFrameAttributes:
      case PageMessage::kPolicyAdded:
      case PageMessage::kWindowOpened:
      case PageMessage::kWindowClosed:
      case PageMessage::kGetFontTables:
        // Handled above, or refused by ReadFrameFromSession().
        NOTREACHED();
    }
  }

  void OnChannelClosed(PageChannel::Closed closed, std::string why) override {
    if (closed == PageChannel::Closed::kFrameTooLarge && !refused_) {
      Refuse(std::move(why));
      return;
    }
    // The Session has closed the Page, or its process has gone.
    if (!refused_) {
      EndProcess(0);
    }
  }

  // These run on the main thread, and answer on the I/O thread.

  void StartOnMainThread(scoped_refptr<base::SingleThreadTaskRunner> io_thread,
                         PageStart start) {
    // What the Page sends, which the I/O thread sends in the order it came.
    SendFrame send = base::BindRepeating(&SessionSender::Send, sender_);
    // What the main thread refuses of what the Session sends, which the I/O
    // thread says.
    base::RepeatingCallback<void(std::string)> refuse = base::BindRepeating(
        [](scoped_refptr<base::SingleThreadTaskRunner> io_thread,
           SessionLink* link, std::string why) {
          io_thread->PostTask(FROM_HERE, base::BindOnce(&SessionLink::Refuse,
                                                        base::Unretained(link),
                                                        std::move(why)));
        },
        io_thread, base::Unretained(this));
    base::expected<v8::Isolate*, std::string> isolate =
        std::move(start_v8_).Run(start);
    if (!isolate.has_value()) {
      io_thread->PostTask(
          FROM_HERE,
          base::BindOnce(&SessionLink::Refuse, base::Unretained(this),
                         std::move(isolate).error()));
      return;
    }
    (*isolate)->SetOOMErrorHandler(&OnOutOfMemory);
    // What the Page's BroadcastChannels send to the Session's other Pages. A
    // message too large for a frame stays in the Page.
    BroadcastChannelService::Get().SetSessionSender(base::BindRepeating(
        [](scoped_refptr<SessionSender> sender, uint64_t context,
           const std::string& name, bool locked, std::vector<uint8_t> data) {
          PageBroadcast broadcast;
          broadcast.name = name;
          broadcast.locked = locked;
          broadcast.data.assign(data.begin(), data.end());
          if (BroadcastFits(broadcast)) {
            sender->SendFromContext(context,
                                    EncodeBroadcast(context, broadcast));
          }
        },
        sender_));
    // What the document's localStorage and sessionStorage ask of the Session.
    storage_backend_->SetSend(send);
    StorageBackend::Set(&*storage_backend_);
    // The caller's copies of the Machine's font files, if it has any, before a
    // document measures text.
    if (start.windows_fonts) {
      session_fonts_->SetSend(send);
      StyleEngine::SetFontCopies(
          base::MakeRefCounted<fonts::FontCopies>(base::BindRepeating(
              &SessionFonts::ReadTables, base::Unretained(&*session_fonts_))));
    }
    runner_ = std::make_unique<ScriptRunner>(*isolate);
    if (std::optional<std::string> why =
            runner_->Start(start, sender_, std::move(refuse), *cookie_jar_)) {
      io_thread->PostTask(
          FROM_HERE,
          base::BindOnce(&SessionLink::Refuse, base::Unretained(this), *why));
      return;
    }
    input_receiver_ = std::make_unique<InputReceiver>(
        *runner_, input_queue_, input_,
        base::BindRepeating(
            [](scoped_refptr<base::SingleThreadTaskRunner> io_thread,
               SessionLink* link, uint64_t call, bool goes_on) {
              io_thread->PostTask(
                  FROM_HERE,
                  base::BindOnce(&SessionLink::AnswerInput,
                                 base::Unretained(link), call, goes_on));
            },
            io_thread, base::Unretained(this)));
    runner_->SetWindowClosedCallback(base::BindRepeating(
        [](scoped_refptr<base::SingleThreadTaskRunner> io_thread,
           SessionLink* link, uint64_t window) {
          io_thread->PostTask(FROM_HERE,
                              base::BindOnce(&SessionLink::EndInputOf,
                                             base::Unretained(link), window));
        },
        io_thread, base::Unretained(this)));
    // Input goes before what the start is posted with.
    io_thread->PostTask(
        FROM_HERE,
        base::BindOnce(&SessionLink::StartInput, base::Unretained(this),
                       MachineMouse::Display::Of(start)));
  }

  void EvaluateOnMainThread(uint64_t call,
                            uint64_t window,
                            std::string script) {
    // None after a start that the Page refused, while the process ends.
    if (runner_) {
      runner_->Evaluate(call, window, script);
    }
  }

  void InputOnMainThread() {
    if (input_receiver_) {
      runner_->RunTask(base::BindOnce(&InputReceiver::Take,
                                      base::Unretained(input_receiver_.get()),
                                      input_queue_.Pop()));
    }
  }

  void BroadcastOnMainThread(PageBroadcast broadcast) {
    if (!runner_) {
      return;
    }
    BroadcastChannelService::Get().OnSessionMessage(
        broadcast.storage_key, broadcast.name, broadcast.locked,
        std::vector<uint8_t>(broadcast.data.begin(), broadcast.data.end()));
  }

  void ResponseOnMainThread(FrameFromSession frame) {
    if (!runner_) {
      return;
    }
    switch (frame.type) {
      case PageMessage::kResponseStarted:
        runner_->OnResponseStarted(std::move(frame.response));
        return;
      case PageMessage::kResponseBody:
        runner_->OnResponseBody(std::move(frame.body));
        return;
      case PageMessage::kResponseEnded:
        runner_->OnResponseEnded(std::move(frame.ended));
        return;
      case PageMessage::kRequestBodyCredit:
        runner_->OnRequestBodyCredit(frame.request_body_credit);
        return;
      case PageMessage::kUploadProgress:
        runner_->OnUploadProgress(frame.upload_progress);
        return;
      case PageMessage::kCorsError:
        runner_->OnCorsError(frame.cors_error);
        return;
      case PageMessage::kRedirect:
        runner_->OnRedirect(std::move(frame.redirect));
        return;
      case PageMessage::kPermissionsPolicy:
        runner_->OnPermissionsPolicy(std::move(frame.permissions_policy));
        return;
      case PageMessage::kIsolation:
        runner_->OnIsolation(frame.isolation);
        return;
      case PageMessage::kAgentClusterRequest:
        runner_->OnAgentClusterRequest(std::move(frame.agent_cluster_request));
        return;
      case PageMessage::kRestore:
        runner_->OnRestore(frame.restore);
        return;
      case PageMessage::kEvictDocument:
        runner_->OnEvictDocument(frame.evicted_document);
        return;
      case PageMessage::kViolation:
        runner_->OnViolation(std::move(frame.violation));
        return;
      case PageMessage::kMixedContentFound:
        runner_->OnMixedContentFound(std::move(frame.mixed_content));
        return;
      default:
        NOTREACHED();
    }
  }

  // What the main thread tells the player, on the I/O thread.
  void StartInput(const MachineMouse::Display& display) {
    input_player_->Start(display);
  }
  void EndInputOf(uint64_t window) { input_player_->OnWindowClosed(window); }
  void AnswerInput(uint64_t call, bool goes_on) {
    if (goes_on) {
      input_player_->Continue(call);
    } else {
      input_player_->Stop(call);
    }
  }

  // The end of the channel says that the process that holds the library has
  // gone, unless another process holds its end too, such as one that it forked
  // and that did not start another program. So the Page process also watches
  // that process. On Linux the library has the kernel kill the Page process
  // when it goes, and on Windows a job object does. Returns false if it has
  // gone already.
  bool WatchParent(base::ProcessId parent) {
#if BUILDFLAG(IS_POSIX)
    // The kernel may have given the Page another parent already.
    if (getppid() != parent) {
      return false;
    }
#endif
#if BUILDFLAG(IS_MAC)
    parent_watch_.reset(kqueue());
    if (!parent_watch_.is_valid()) {
      return false;
    }
    struct kevent change;
    EV_SET(&change, parent, EVFILT_PROC, EV_ADD | EV_ONESHOT, NOTE_EXIT, 0,
           nullptr);
    // Watched first and asked after, so that it cannot go in between unseen.
    if (kevent(parent_watch_.get(), &change, 1, nullptr, 0, nullptr) != 0 ||
        getppid() != parent) {
      return false;
    }
    return base::CurrentIOThread::Get()->WatchFileDescriptor(
        parent_watch_.get(), /*persistent=*/false,
        base::MessagePumpForIO::WATCH_READ, &parent_controller_, this);
#else
    return true;
#endif
  }

#if BUILDFLAG(IS_MAC)
  // base::MessagePumpForIO::FdWatcher, for the end of the parent:
  void OnFileCanReadWithoutBlocking(int fd) override { EndProcess(0); }
  void OnFileCanWriteWithoutBlocking(int fd) override {}
#endif

  const scoped_refptr<base::SingleThreadTaskRunner> main_thread_;
  const scoped_refptr<base::SingleThreadTaskRunner> inspector_;
  const scoped_refptr<base::SingleThreadTaskRunner> networking_;
  const scoped_refptr<base::SingleThreadTaskRunner> input_;
  // These are the main thread's. The runner lives from the start until the
  // process ends.
  StartV8Callback start_v8_;
  std::unique_ptr<ScriptRunner> runner_;
  std::unique_ptr<InputReceiver> input_receiver_;
  // These live until the process ends. The I/O thread hands them answers.
  const raw_ref<SessionCookieJar> cookie_jar_;
  const raw_ref<SessionStorageBackend> storage_backend_;
  const raw_ref<SessionFonts> session_fonts_;
  std::unique_ptr<PageChannel> channel_;
  // Made on the I/O thread before the start, which the main thread reads
  // after it.
  scoped_refptr<SessionSender> sender_;
  // The steps on their way from the I/O thread's player to the main thread.
  InputQueue input_queue_;
  // The I/O thread's.
  std::unique_ptr<InputPlayer> input_player_;
  bool hello_received_ = false;
  // The parts of a storage event that its frame has not yet come for.
  std::string storage_part_;
  bool started_ = false;
  bool refused_ = false;
#if BUILDFLAG(IS_MAC)
  base::ScopedFD parent_watch_;
  base::MessagePumpForIO::FdWatchController parent_controller_{FROM_HERE};
#endif
};

}  // namespace

SessionArgument::SessionArgument() = default;
SessionArgument::SessionArgument(SessionArgument&&) = default;
SessionArgument& SessionArgument::operator=(SessionArgument&&) = default;
SessionArgument::~SessionArgument() = default;

std::optional<SessionArgument> ParseSessionArgument(std::string_view argument) {
  if (!argument.starts_with(kSessionArgumentPrefix)) {
    return std::nullopt;
  }
  const std::vector<std::string_view> parts =
      base::SplitStringPiece(argument.substr(kSessionArgumentPrefix.size()),
                             ",", base::KEEP_WHITESPACE, base::SPLIT_WANT_ALL);
  int64_t parent = 0;
  if (parts.size() != 2 || !base::StringToInt64(parts[1], &parent) ||
      parent <= 0) {
    return std::nullopt;
  }
  SessionArgument session;
  session.channel = PageChannelEndFromArgument(parts[0]);
  if (!session.channel.is_valid()) {
    return std::nullopt;
  }
  session.parent = static_cast<base::ProcessId>(parent);
  return session;
}

void ServeSession(SessionArgument session,
                  scoped_refptr<base::SingleThreadTaskRunner> input,
                  StartV8Callback start_v8) {
  SessionCookieJar cookie_jar;
  SessionStorageBackend storage_backend;
  SessionFonts session_fonts;

  // Reads the channel while a script runs, so that the Page process ends when
  // it closes, even in the middle of a script that never ends.
  base::Thread io_thread("Page I/O");
  if (!io_thread.StartWithOptions(
          base::Thread::Options(base::MessagePumpType::IO, 0))) {
    return;
  }
  // The Page program makes the event loop first.
  EventLoop* const event_loop = EventLoop::Get();
  CHECK(event_loop);
  // Never destroyed: the process ends while the I/O thread uses it.
  SessionLink* const link =
      std::make_unique<SessionLink>(
          base::SingleThreadTaskRunner::GetCurrentDefault(),
          event_loop->TaskRunner(TaskType::kInternalInspector),
          event_loop->TaskRunner(TaskType::kNetworking), std::move(input),
          std::move(start_v8), cookie_jar, storage_backend, session_fonts)
          .release();
  io_thread.task_runner()->PostTask(
      FROM_HERE, base::BindOnce(&SessionLink::Start, base::Unretained(link),
                                std::move(session)));
  base::RunLoop().Run();
}

}  // namespace mitto
