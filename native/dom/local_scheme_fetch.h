// Copyright 2014 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2006, 2007, 2010, 2011 Apple Inc. All rights reserved.
//           (C) 2007 Graham Dennis (graham.dennis@gmail.com)
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
//
// 1.  Redistributions of source code must retain the above copyright
//     notice, this list of conditions and the following disclaimer.
// 2.  Redistributions in binary form must reproduce the above copyright
//     notice, this list of conditions and the following disclaimer in the
//     documentation and/or other materials provided with the distribution.
// 3.  Neither the name of Apple Computer, Inc. ("Apple") nor the names of
//     its contributors may be used to endorse or promote products derived
//     from this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY APPLE AND ITS CONTRIBUTORS "AS IS" AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
// WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
// DISCLAIMED. IN NO EVENT SHALL APPLE OR ITS CONTRIBUTORS BE LIABLE FOR ANY
// DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
// (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
// LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
// ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
// THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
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
// A fetch() that Chrome answers without its network service: a data: URL,
// which Blink's ResourceLoader answers in the renderer, from a task of its
// own, and a blob: URL, which the browser's BlobURLLoader answers from the
// blob's bytes, after a hop to the browser and back, a data pipe's worth at a
// time. A Page holds the blobs itself, so it posts the same tasks. Neither
// adds an entry to the Performance Timeline, as in Chrome. It also fails a
// fetch() that its context refused before it went, from a task, as Blink's
// Resource posts the failure of a raw resource that failed as it started.
//
// Upstream: third_party/blink/renderer/core/fetch/fetch_manager.cc
// Upstream: third_party/blink/renderer/platform/loader/fetch/resource_loader.cc
// Upstream: third_party/blink/renderer/platform/loader/fetch/resource.cc
// Upstream: storage/browser/blob/blob_url_loader.cc
// Upstream: storage/browser/blob/mojo_blob_reader.cc

#ifndef MITTO_DOM_LOCAL_SCHEME_FETCH_H_
#define MITTO_DOM_LOCAL_SCHEME_FETCH_H_

#include <stddef.h>

#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "base/memory/scoped_refptr.h"
#include "base/memory/weak_ptr.h"
#include "mitto/dom/blob_data.h"
#include "mitto/dom/fetcher.h"
#include "url/gurl.h"
#include "v8/include/cppgc/persistent.h"


namespace mitto {

class ExecutionContext;

class LocalSchemeFetch final : public FetchController {
 public:
  // What answers the fetch: a response and its body, or a net error.
  struct Answer {
    Answer();
    Answer(Answer&&);
    Answer& operator=(Answer&&);
    ~Answer();

    // 0 for a response, and otherwise why it fails.
    int net_error = 0;
    FetchResponseHead head;
    // The body: bytes of its own, or `blob_length` bytes of `blob` from
    // `blob_offset`, which are copied a piece at a time as they go.
    std::string body;
    scoped_refptr<BlobDataHandle> blob;
    size_t blob_offset = 0;
    size_t blob_length = 0;

    // A data: URL and its method, which the task decodes, with nothing else.
    std::optional<GURL> data_url;
    std::string method;

    // All of the body at once, for a worker's script, which reads it whole.
    std::string TakeBody();
    // Whether the browser answers it, after a hop there and back, in pieces
    // of at most `pipe_capacity` bytes, each from a task of its own.
    bool from_browser = false;
    size_t pipe_capacity = 0;
  };

  // What Blink's data: URL fetch gives for `url` and `method`: a response of
  // the URL's bytes and type, with no body for HEAD, or ERR_INVALID_URL for a
  // URL that does not parse.
  static Answer AnswerDataUrl(const GURL& url, std::string_view method);
  // The same with the URL decoded now, for a synchronous request.
  static Answer DecodeDataUrl(const GURL& url, std::string_view method);
  // What the browser's BlobURLLoader gives for `url`, which names `blob`, or
  // nothing that the Request found when it was made: ERR_FILE_NOT_FOUND for
  // no blob, ERR_METHOD_NOT_SUPPORTED for any method but GET, and for a Range
  // header, `range`, the bytes that it names with a 206 and Content-Range,
  // or ERR_REQUEST_RANGE_NOT_SATISFIABLE for one that is not one range in
  // the Fetch Standard's grammar or fits nothing.
  static Answer AnswerBlobUrl(const GURL& url,
                              scoped_refptr<BlobDataHandle> blob,
                              std::string_view method,
                              const std::optional<std::string>& range);

  // ERR_FAILED, as a blob: URL of another origin gives.
  static Answer AnswerRefusedBlobUrl();
  // ERR_ABORTED, as ResourceFetcher::ResourceForBlockedRequest() fails a
  // request that the context refused.
  static Answer AnswerBlocked();

  // Answers `client` with `answer`, from tasks of `context`. It owns itself
  // until the client's end, or until the context goes, which destroys the
  // client with no word, as Blink's FetchManager disposes its loaders. One of
  // a worklet's module, `of_worklet`, goes on as its window stops loading.
  static void Start(Answer answer,
                    std::unique_ptr<FetchClient> client,
                    ExecutionContext& context,
                    bool of_worklet = false);

  LocalSchemeFetch(const LocalSchemeFetch&) = delete;
  LocalSchemeFetch& operator=(const LocalSchemeFetch&) = delete;
  ~LocalSchemeFetch() override;

  // FetchController: taking a blob's bytes makes room in the pipe for more.
  void TookBody(size_t bytes) override;
  void Cancel() override;

 private:
  LocalSchemeFetch(Answer answer,
                   std::unique_ptr<FetchClient> client,
                   ExecutionContext& context);

  // The context's going, which cancels the fetch, once any call to the
  // client has returned.
  void OnContextDestroyed();
  // The context's frame goes: a client that ends then hears ERR_ABORTED.
  void OnStopLoading();
  // After a call to the client: whether the fetch goes on, or was cancelled
  // under the call, which destroys it now.
  bool ReturnedFromClient();
  // Posts `step` to run from a later task of the context.
  void Post(void (LocalSchemeFetch::*step)());
  // The browser's answer, from the task after this one's.
  void PostRespond();
  void Respond();
  void SendResponseBody();
  // Tells the client of the end, and destroys both.
  void End(int net_error);
  size_t BodySize() const {
    return answer_.blob ? answer_.blob_length : answer_.body.size();
  }

  Answer answer_;
  std::unique_ptr<FetchClient> client_;
  cppgc::WeakPersistent<ExecutionContext> context_;
  uint64_t context_destroyed_callback_ = 0;
  std::optional<uint64_t> stop_loading_callback_;
  size_t body_sent_ = 0;
  // The bytes of a blob that the client has been given and not taken, at most
  // the pipe's capacity, and whether a piece waits for room.
  size_t in_pipe_ = 0;
  bool waiting_for_room_ = false;
  // Whether the client is being called, and whether the fetch was cancelled
  // under the call.
  bool calling_client_ = false;
  bool cancel_pending_ = false;
  base::WeakPtrFactory<LocalSchemeFetch> weak_factory_{this};
};

}  // namespace mitto

#endif  // MITTO_DOM_LOCAL_SCHEME_FETCH_H_
