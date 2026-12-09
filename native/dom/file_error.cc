// Copyright (C) 2013 Google Inc. All rights reserved.
// Copyright (C) 2010 Google Inc.  All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/dom/file_error.h"

#include "base/notreached.h"
#include "mitto/dom/dom_exception.h"

namespace mitto {

DOMException* CreateFileErrorDOMException(FileErrorCode code) {
  const char16_t* name = nullptr;
  const char16_t* message = nullptr;
  switch (code) {
    case FileErrorCode::kNotFoundErr:
      name = u"NotFoundError";
      message =
          u"A requested file or directory could not be found at the time an "
          "operation was processed.";
      break;
    case FileErrorCode::kSecurityErr:
      name = u"SecurityError";
      message =
          u"It was determined that certain files are unsafe for access within "
          u"a "
          "Web application, or that too many calls are being made on file "
          "resources.";
      break;
    case FileErrorCode::kAbortErr:
      name = u"AbortError";
      message =
          u"An ongoing operation was aborted, typically with a call to "
          u"abort().";
      break;
    case FileErrorCode::kNotReadableErr:
      name = u"NotReadableError";
      message =
          u"The requested file could not be read, typically due to permission "
          "problems that have occurred after a reference to a file was "
          "acquired.";
      break;
    case FileErrorCode::kOK:
      NOTREACHED();
  }
  return DOMException::Create(message, name);
}

}  // namespace mitto
