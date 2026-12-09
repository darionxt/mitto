// Copyright 2013 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2009 Google Inc. All rights reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE INC. AND ITS CONTRIBUTORS ``AS IS''
// AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO,
// THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL APPLE INC. OR ITS CONTRIBUTORS
// BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
// CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
// SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
// INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
// CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
// ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF
// THE POSSIBILITY OF SUCH DAMAGE.
//
// What Chrome's renderer sets up on the isolate of its main thread and on each
// context it makes there, beside V8's flags: the isolate's limits and the
// callbacks through which V8 asks Blink, where they change what a page sees.
//
// Upstream: gin/isolate_holder.cc
// Upstream: third_party/blink/renderer/platform/bindings/v8_per_isolate_data.cc
// Upstream: third_party/blink/renderer/bindings/core/v8/v8_initializer.cc

#ifndef MITTO_PAGE_PAGE_ISOLATE_H_
#define MITTO_PAGE_PAGE_ISOLATE_H_

#include "v8/include/v8-forward.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

// Sets `params` as gin and Blink set them for a renderer's main thread: the
// heap's limits from `memory_gib`, the Machine's memory in GiB, where Chrome
// reads the machine's, and Atomics.wait() refused, as on every main thread.
void ConfigurePageIsolate(v8::Isolate::CreateParams& params, int memory_gib);

// Has `isolate` ask the Page what Blink answers for a renderer's main thread:
// whether a context has SharedArrayBuffer, what a DOMException is to
// Error.isError(), how big a module WebAssembly compiles there at once, whether
// it has WebAssembly's custom descriptors, and how
// WebAssembly.compileStreaming() reads a Response.
void InitializePageIsolate(v8::Isolate* isolate);

// Sets `params` as gin and Blink set them for a dedicated worker's thread: the
// heap's limits of a main thread's, from `memory_gib`, and Atomics.wait()
// allowed, as on every worker.
void ConfigureWorkerIsolate(v8::Isolate::CreateParams& params, int memory_gib);

// Has `isolate` ask the Page what Blink answers for a worker's thread, as
// V8Initializer::InitializeWorker() sets it up: as a main thread's, but with
// no limit on what WebAssembly compiles at once, and V8's stack limit 500 KB
// below where the thread's stack is now.
void InitializeWorkerIsolate(v8::Isolate* isolate);

// What Blink sets on each context it makes: the clock of Temporal.Now,
// coarsened as performance.now() is for a context that is not cross-origin
// isolated.
void InitializePageContext(v8::Local<v8::Context> context);

}  // namespace mitto

#endif  // MITTO_PAGE_PAGE_ISOLATE_H_
