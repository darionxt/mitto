// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2004, 2006, 2007, 2008, 2009 Apple Inc. All rights reserved.
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008 Apple Inc. All rights
// reserved.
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
// Portions are Copyright (C) 2002 Netscape Communications Corporation.
// Other contributors: David Baron <dbaron@dbaron.org>
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Lesser General Public
// License as published by the Free Software Foundation; either
// version 2.1 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Lesser General Public License for more details.
//
// You should have received a copy of the GNU Lesser General Public
// License along with this library; if not, write to the Free Software
// Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301 USA
//
// Alternatively, the document type parsing portions of this file may be used
// under the terms of either the Mozilla Public License Version 1.1, found at
// http://www.mozilla.org/MPL/ (the "MPL") or the GNU General Public
// License Version 2.0, found at http://www.fsf.org/copyleft/gpl.html
// (the "GPL"), in which case the provisions of the MPL or the GPL are
// applicable instead of those above.  If you wish to allow use of your
// version of this file only under the terms of one of those two
// licenses (the MPL or the GPL) and not to allow others to use your
// version of this file under the LGPL, indicate your decision by
// deleting the provisions above and replace them with the notice and
// other provisions required by the MPL or the GPL, as the case may be.
// If you do not delete the provisions above, a recipient may use your
// version of this file under any of the LGPL, the MPL or the GPL.
//
// The HTML Standard's HTMLDocument, the interface of a window's document and of
// the documents the HTML parser makes. It adds nothing to Document but a
// named getter, which Blink writes without its bindings: a window's
// document's wrapper has a property of each of the document's named items
// (document_named_properties.h).
//
// Upstream: third_party/blink/renderer/core/html/html_document.h
// Upstream: third_party/blink/renderer/core/html/html_document.cc

#ifndef MITTO_DOM_HTML_DOCUMENT_H_
#define MITTO_DOM_HTML_DOCUMENT_H_

#include "mitto/dom/document.h"

namespace mitto {

class HTMLDocument final : public Document {
 public:
  // An HTML document at about:blank.
  static HTMLDocument* Create();

  HTMLDocument();
  ~HTMLDocument() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
};

}  // namespace mitto

#endif  // MITTO_DOM_HTML_DOCUMENT_H_
