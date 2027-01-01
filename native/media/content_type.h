// Copyright (C) 2006, 2008 Apple Inc.  All rights reserved.
// Copyright (C) 2008 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2009 Google Inc.  All rights reserved.
// Copyright (C) 2006 Apple Inc.  All rights reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright (C) 2006 George Staikos <staikos@kde.org>
// Copyright (C) 2006, 2008, 2009 Apple Inc. All rights reserved.
// Copyright (C) 2007-2009 Torch Mobile, Inc.
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller ( mueller@kde.org )
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009, 2013 Apple Inc. All
// rights reserved.
// Copyright (C) 2006 Andrew Wellington (proton@wiretapped.net)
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
// Blink's ContentType: a MIME type with its parameters, as the type checks of
// media read one that a page gives them. It is looser than the MIME Sniffing
// Standard: nothing is refused.
//
// Upstream: third_party/blink/renderer/platform/network/mime/content_type.cc
// Upstream: third_party/blink/renderer/platform/network/mime/content_type.h
// Upstream: third_party/blink/renderer/platform/wtf/text/string_impl.cc
// Upstream: third_party/blink/renderer/platform/wtf/text/unicode.h

#ifndef MITTO_MEDIA_CONTENT_TYPE_H_
#define MITTO_MEDIA_CONTENT_TYPE_H_

#include <string>
#include <string_view>

namespace mitto::media {

class ContentType {
 public:
  explicit ContentType(std::u16string_view content_type);
  ~ContentType();

  // The type without its parameters, in the case that it was written in.
  std::u16string GetType() const;

  // The value of its codecs parameter without any double quotes, or empty.
  std::u16string Codecs() const;

 private:
  const std::u16string type_;
};

}  // namespace mitto::media

#endif  // MITTO_MEDIA_CONTENT_TYPE_H_
