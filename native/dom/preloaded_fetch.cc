#include "mitto/dom/preloaded_fetch.h"

#include <string>
#include <utility>

#include "base/functional/bind.h"
#include "base/memory/ptr_util.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/event_loop.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/resource.h"
#include "mitto/dom/window_tasks.h"
#include "v8/include/cppgc/garbage-collected.h"

namespace mitto {
namespace {

// net::ERR_ABORTED, which the Page program, with no //net, names by number.
constexpr int kAborted = -3;

}  // namespace

class PreloadedFetch::Observer final : public cppgc::GarbageCollected<Observer>,
                                       public ResourceClient {
 public:
  explicit Observer(base::WeakPtr<PreloadedFetch> fetch)
      : fetch_(std::move(fetch)) {}

  void Trace(cppgc::Visitor* visitor) const override {}

  // ResourceClient:
  void NotifyFinished(Resource& resource) override {
    if (PreloadedFetch* const fetch = fetch_.get()) {
      fetch->NotifyFinished();
    }
  }
  void ResponseReceived(Resource& resource) override {
    if (PreloadedFetch* const fetch = fetch_.get()) {
      fetch->Forward();
    }
  }
  void DataReceived(Resource& resource) override {
    if (PreloadedFetch* const fetch = fetch_.get()) {
      fetch->Forward();
    }
  }

 private:
  const base::WeakPtr<PreloadedFetch> fetch_;
};

// static
void PreloadedFetch::Start(Resource& resource,
                           std::unique_ptr<FetchClient> client,
                           ExecutionContext& context) {
  WindowTasks* const tasks = context.GetTasks();
  CHECK(tasks);
  auto fetch =
      base::WrapUnique(new PreloadedFetch(resource, std::move(client)));
  fetch->client_->OnStarted(*fetch);
  // A navigation lets the context go before its fetches, whose requests end
  // with no word to their clients, so the resource might never end.
  context.AddContextDestroyedCallback(base::BindOnce(
      &PreloadedFetch::Cancel, fetch->weak_factory_.GetWeakPtr()));
  fetch->context_ = &context;
  fetch->stop_loading_callback_ = context.AddStopLoadingCallback(base::BindOnce(
      &PreloadedFetch::StopLoading, fetch->weak_factory_.GetWeakPtr()));
  // It is the resource's client at once, as ThreadableLoader is, which keeps
  // a load going that nothing else uses, and hears of what has come from a
  // task, as Resource::AddClient() tells a client.
  fetch->observer_ = bindings::MakeGarbageCollected<Observer>(
      fetch->weak_factory_.GetWeakPtr());
  resource.AddClient(fetch->observer_.Get());
  tasks->PostTask(TaskType::kNetworking,
                  base::BindOnce(&PreloadedFetch::Attach, std::move(fetch)));
}

PreloadedFetch::PreloadedFetch(Resource& resource,
                               std::unique_ptr<FetchClient> client)
    : resource_(&resource), client_(std::move(client)) {}

PreloadedFetch::~PreloadedFetch() {
  if (Observer* const observer = observer_.Get()) {
    resource_->RemoveClient(observer);
  }
  if (ExecutionContext* const context = context_.Get()) {
    context->RemoveStopLoadingCallback(stop_loading_callback_);
  }
}

// static
void PreloadedFetch::Attach(std::unique_ptr<PreloadedFetch> fetch) {
  if (!fetch->client_) {
    // Cancelled before.
    return;
  }
  PreloadedFetch* const self = fetch.release();
  self->delivering_ = true;
  if (self->resource_->IsLoaded()) {
    self->NotifyFinished();
  } else {
    self->Forward();
  }
}

void PreloadedFetch::NotifyFinished() {
  if (!delivering_) {
    return;
  }
  const base::WeakPtr<PreloadedFetch> weak = weak_factory_.GetWeakPtr();
  const Resource& resource = *resource_;
  if (!resource.ErrorOccurred()) {
    Forward();
    if (!weak) {
      return;
    }
  }
  // The client goes after its end, as a Fetcher's does.
  const std::unique_ptr<FetchClient> client = std::move(client_);
  client->OnResponseEnded(resource.ErrorOccurred() ? resource.NetError() : 0);
  if (weak) {
    delete this;
  }
}

void PreloadedFetch::Cancel() {
  // A cancel under a call to the client, as when a script that resolving the
  // fetch's promise runs aborts it or lets the context go: the client goes
  // once the call has returned, not under it.
  if (calling_client_) {
    cancel_pending_ = true;
    return;
  }
  if (!delivering_) {
    // Before the task, which destroys this: the resource may let its load go
    // now.
    if (Observer* const observer = observer_.Get()) {
      resource_->RemoveClient(observer);
      observer_.Clear();
    }
    client_.reset();
    return;
  }
  delete this;
}

void PreloadedFetch::Forward() {
  const base::WeakPtr<PreloadedFetch> weak = weak_factory_.GetWeakPtr();
  const Resource& resource = *resource_;
  if (!delivering_ || !client_) {
    return;
  }
  if (!response_started_) {
    // A response starts with its status.
    if (!resource.HttpStatus() || resource.ErrorOccurred()) {
      return;
    }
    response_started_ = true;
    calling_client_ = true;
    client_->OnResponseStarted(resource.Response());
    if (!weak || !ReturnedFromClient() || !client_) {
      return;
    }
  }
  const std::string& body = resource.Body();
  if (body.size() > body_sent_) {
    std::string bytes = body.substr(body_sent_);
    body_sent_ = body.size();
    calling_client_ = true;
    client_->OnResponseBody(std::move(bytes));
    if (weak) {
      ReturnedFromClient();
    }
  }
}

void PreloadedFetch::StopLoading() {
  stop_loading_callback_ = 0;
  // A preload that has loaded has no load for the frame to stop: what waits
  // to hand it over goes with the context.
  if (!client_ || !client_->EndsAsFrameGoes() || !resource_->IsLoading()) {
    return;
  }
  if (calling_client_) {
    stop_pending_ = true;
    return;
  }
  if (Observer* const observer = observer_.Get()) {
    resource_->RemoveClient(observer);
    observer_.Clear();
  }
  // Before the task, which owns this and destroys it once it finds no
  // client, and otherwise destroyed here.
  const bool owns_itself = delivering_;
  const base::WeakPtr<PreloadedFetch> weak = weak_factory_.GetWeakPtr();
  const std::unique_ptr<FetchClient> client = std::move(client_);
  client->OnResponseEnded(kAborted);
  if (owns_itself && weak) {
    delete this;
  }
}

bool PreloadedFetch::ReturnedFromClient() {
  calling_client_ = false;
  if (cancel_pending_) {
    cancel_pending_ = false;
    Cancel();
    return false;
  }
  if (stop_pending_) {
    stop_pending_ = false;
    StopLoading();
    return false;
  }
  return true;
}

}  // namespace mitto
