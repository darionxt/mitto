// Copyright (C) 2011 Google Inc. All Rights Reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE AND ITS CONTRIBUTORS ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright (C) 1998 Lars Knoll (knoll@mpi-hd.mpg.de)
// Copyright (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2002 Waldo Bastian (bastian@kde.org)
// Copyright (C) 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.
//
// A fetch() that takes what a link preloaded as fetch, as Blink's
// ResourceFetcher::MatchPreload() gives ThreadableLoader the document's raw
// resource: it makes no request of its own, and its client hears the
// resource's response and body as a RawResource's client does, from a task
// for what has come already and as the rest comes.
//
// Upstream: third_party/blink/renderer/platform/loader/fetch/raw_resource.cc
// Upstream: third_party/blink/renderer/platform/loader/fetch/resource.cc

#ifndef MITTO_DOM_PRELOADED_FETCH_H_
#define MITTO_DOM_PRELOADED_FETCH_H_

#include <stdint.h>

#include <cstddef>
#include <memory>

#include "base/memory/weak_ptr.h"
#include "mitto/dom/fetcher.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {

class ExecutionContext;
class Resource;

class PreloadedFetch final : public FetchController {
 public:
  // Starts `client` on `resource`, which it hears of from a task of
  // `context`, a window with tasks. It owns itself until the client's end,
  // or until the context goes, which destroys the client with no word, as
  // Blink's FetchManager disposes its loaders when its context is destroyed.
  // A frame that goes first ends a client that ends then
  // (FetchClient::EndsAsFrameGoes()), as the preload's load stops in Chrome.
  static void Start(Resource& resource,
                    std::unique_ptr<FetchClient> client,
                    ExecutionContext& context);

  PreloadedFetch(const PreloadedFetch&) = delete;
  PreloadedFetch& operator=(const PreloadedFetch&) = delete;
  ~PreloadedFetch() override;

  // FetchController: the resource keeps its whole body, so taking it lets
  // nothing more come.
  void TookBody(size_t bytes) override {}
  void Cancel() override;

 private:
  // The resource's client, which the resource holds weakly.
  class Observer;

  PreloadedFetch(Resource& resource, std::unique_ptr<FetchClient> client);

  static void Attach(std::unique_ptr<PreloadedFetch> fetch);
  // The client hears of the end, and then this is destroyed.
  void NotifyFinished();
  // The context's frame goes: a client that ends then hears ERR_ABORTED.
  void StopLoading();
  // Tells the client of the response, once it has started, and of the body
  // that it has not heard of yet.
  void Forward();
  // After a call to the client: whether the fetch goes on, or was cancelled
  // under the call, which destroys it now.
  bool ReturnedFromClient();

  cppgc::Persistent<Resource> resource_;
  // The context whose frame's going it hears of, while this lives.
  cppgc::WeakPersistent<ExecutionContext> context_;
  uint64_t stop_loading_callback_ = 0;
  // The resource's client while this lives, but for one that the client
  // cancelled before the task.
  cppgc::Persistent<Observer> observer_;
  std::unique_ptr<FetchClient> client_;
  // Whether the task has come, after which the client hears what comes.
  bool delivering_ = false;
  bool response_started_ = false;
  // Whether the client is being called, and whether the fetch was cancelled
  // under the call.
  bool calling_client_ = false;
  bool cancel_pending_ = false;
  // Whether the frame went under the call.
  bool stop_pending_ = false;
  size_t body_sent_ = 0;
  base::WeakPtrFactory<PreloadedFetch> weak_factory_{this};
};

}  // namespace mitto

#endif  // MITTO_DOM_PRELOADED_FETCH_H_
