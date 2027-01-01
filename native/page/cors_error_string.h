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
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What Blink writes to the console of a document or worker whose request its
// network service ends with a CORS error, of the errors that the library tells
// a Page of (cors_error_status.h). A Page writes none of the others, such as
// that a response lets no other origin read it: a Known Gap.
//
// Upstream: third_party/blink/renderer/platform/loader/cors/cors_error_string.cc
// Upstream: third_party/blink/renderer/platform/loader/fetch/resource.cc

#ifndef MITTO_PAGE_CORS_ERROR_STRING_H_
#define MITTO_PAGE_CORS_ERROR_STRING_H_

#include <string>
#include <string_view>

#include "mitto/cors_error_status.h"
#include "mitto/page_messages.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace mitto {

// Resource::ResourceTypeToString() of the resource that `request` loads, whose
// entry in the Performance Timeline has the type `initiator_type`, in the case
// that the message has it in.
std::string_view ResourceTypeToString(const PageRequest& request,
                                      std::u16string_view initiator_type);

// cors::GetErrorStringForConsoleMessage() of a request of `origin` for a
// resource of `resource_type`, as ResourceTypeToString() names it, which
// started at `initial_request_url` and was at `last_request_url` when `status`
// ended it.
std::string GetErrorStringForConsoleMessage(
    const network::CorsErrorStatus& status,
    const GURL& initial_request_url,
    const GURL& last_request_url,
    const url::Origin& origin,
    std::string_view resource_type);

}  // namespace mitto

#endif  // MITTO_PAGE_CORS_ERROR_STRING_H_
