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

#include <stdint.h>

#include "base/memory/ref_counted.h"

namespace mitto::fonts {

// The numbers of the frames, as PaintTiming counts them, in which a page waited
// for a font and showed no text of it: from `begin` on, and before `end`, each
// of which is 0 as long as nobody knows it.
struct FramesOfWait {
  uint32_t begin = 0;
  uint32_t end = 0;
};

// This one is of a face that is there. Whoever loads faces derives another from
// it, for those that are not there yet. None of its functions runs script.
class CustomFontData : public base::RefCounted<CustomFontData> {
 public:
  CustomFontData() = default;

  CustomFontData(const CustomFontData&) = delete;
  CustomFontData& operator=(const CustomFontData&) = delete;

  virtual void BeginLoadIfNeeded() const {}
  virtual bool IsLoading() const;
  // Whether the font only stands in for one that is not there yet.
  virtual bool IsLoadingFallback() const;
  // Whether its text is not to be seen, as long as the page is to wait for the
  // font.
  virtual bool ShouldSkipDrawing() const;
  // Whether the font is in a `data:` URL, whose load takes nothing from the
  // network.
  virtual bool IsPendingDataUrl() const;
  virtual FramesOfWait GetFramesOfWait() const;

 protected:
  friend class base::RefCounted<CustomFontData>;

  virtual ~CustomFontData() = default;
};

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_CUSTOM_FONT_DATA_H_
