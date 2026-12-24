// Copyright (C) 2013 Google, Inc.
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
// What a font of a page's own face knows of the face's load.
//
// Upstream: third_party/blink/renderer/platform/fonts/custom_font_data.h

#ifndef MITTO_FONTS_CUSTOM_FONT_DATA_H_
#define MITTO_FONTS_CUSTOM_FONT_DATA_H_

#include "base/memory/ref_counted.h"

namespace mitto::fonts {

// This one is of a face that is there. Whoever loads faces derives another from
// it, for those that are not there yet. None of its functions runs script.
class CustomFontData : public base::RefCounted<CustomFontData> {
 public:
  CustomFontData() = default;

  CustomFontData(const CustomFontData&) = delete;
  CustomFontData& operator=(const CustomFontData&) = delete;

  virtual void BeginLoadIfNeeded() const {}
  virtual bool IsLoading() const { return false; }
  // Whether the font only stands in for one that is not there yet.
  virtual bool IsLoadingFallback() const { return false; }
  // Whether its text is not to be seen, as long as the page is to wait for the
  // font.
  virtual bool ShouldSkipDrawing() const { return false; }
  // Whether the font is in a `data:` URL, whose load takes nothing from the
  // network.
  virtual bool IsPendingDataUrl() const { return false; }

 protected:
  friend class base::RefCounted<CustomFontData>;

  virtual ~CustomFontData() = default;
};

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_CUSTOM_FONT_DATA_H_
