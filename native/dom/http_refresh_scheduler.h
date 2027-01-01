// Copyright (C) 2006, 2007, 2008, 2009, 2010 Apple Inc. All rights reserved.
// Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2009 Adam Barth. All rights reserved.
// Copyright (C) 2006 Alexey Proskuryakov (ap@webkit.org)
// Copyright (C) 2006, 2007, 2008, 2009 Apple Inc. All rights reserved.
// Copyright (C) 2009 Torch Mobile Inc. http://www.torchmobile.com/
// Copyright (C) 2009 Google Inc. All rights reserved.
// Copyright (C) 2011 Apple Inc. All Rights Reserved.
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
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
//           (C) 2006 Alexey Proskuryakov (ap@webkit.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2011, 2012 Apple Inc. All
// rights reserved.
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2008, 2009, 2011, 2012 Google Inc. All rights reserved.
// Copyright (C) 2010 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) Research In Motion Limited 2010-2011. All rights reserved.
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
// A document's refresh, which a Refresh header of its response or a
// <meta http-equiv="refresh"> asks for: a navigation that starts once the
// document's load event has finished and the delay has passed, as Blink's
// HttpRefreshScheduler has it. Of several, the one of the shortest delay wins,
// the newest of equal ones.
//
// Upstream: third_party/blink/renderer/core/loader/http_refresh_scheduler.cc
// Upstream: third_party/blink/renderer/core/dom/document.cc
// Upstream: third_party/blink/renderer/platform/network/http_parsers.cc

#ifndef MITTO_DOM_HTTP_REFRESH_SCHEDULER_H_
#define MITTO_DOM_HTTP_REFRESH_SCHEDULER_H_

#include <optional>
#include <string>
#include <string_view>

#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "base/time/time.h"
#include "mitto/dom/frame_loader.h"
#include "url/gurl.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

class Document;

// ParseHTTPRefresh(): a delay of whole seconds, from digits and full stops,
// then, after white space or one comma or semicolon, the URL, which may follow
// "url=" and stand in quotes, and which is null for none. nullopt for content
// that holds no delay. White space is the HTML Standard's for a meta element,
// and a space or a tab for a header.
struct HttpRefresh {
  base::TimeDelta delay;
  std::optional<std::u16string> url;
};
std::optional<HttpRefresh> ParseHttpRefresh(std::u16string_view content,
                                            bool html_white_space);

class HttpRefreshScheduler {
 public:
  // Where a refresh comes from.
  enum class Source {
    kHeader,
    kMetaTag,
  };

  explicit HttpRefreshScheduler(Document& document);

  HttpRefreshScheduler(const HttpRefreshScheduler&) = delete;
  HttpRefreshScheduler& operator=(const HttpRefreshScheduler&) = delete;

  ~HttpRefreshScheduler();

  // Document::MaybeHandleHttpRefresh(): schedules the refresh that `content`
  // says, of the document's own URL for none, and nothing for a document of
  // no window, a javascript: URL or a meta element of a document whose sandbox
  // withholds automatic features, which the console says of the last two.
  void MaybeHandle(std::u16string_view content, Source source);

  // Starts the delay of the refresh, if one waits and the document's load
  // event has finished.
  void MaybeStartTimer();

  // Drops the refresh, as when the document stops loading.
  void Cancel();
  // Whether a refresh waits whose delay is at most `interval`.
  bool IsScheduledWithin(base::TimeDelta interval) const {
    return refresh_ && refresh_->delay <= interval;
  }

 private:
  struct Refresh {
    base::TimeDelta delay;
    GURL url;
    ClientNavigationReason reason = ClientNavigationReason::kMetaTagRefresh;
  };

  void Schedule(base::TimeDelta delay,
                const GURL& url,
                ClientNavigationReason reason);
  // The refresh navigates: a reload to the document's own URL, a replace for
  // a delay of at most a second, and a new entry otherwise.
  void NavigateTask();

  CPPGC_PLUGIN_IGNORE("The document owns this.")
  const raw_ref<Document> document_;
  std::optional<Refresh> refresh_;
  bool timer_active_ = false;
  base::WeakPtrFactory<HttpRefreshScheduler> weak_factory_{this};
};

}  // namespace mitto

#endif  // MITTO_DOM_HTTP_REFRESH_SCHEDULER_H_
