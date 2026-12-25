// Copyright (C) 2007 Apple Computer, Inc.
// Copyright (c) 2007, 2008, 2009, Google Inc. All rights reserved.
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
//
// A face of a page's own, one of the Machine's or one from a file that the page
// has loaded, of which each style gets its font.
//
// Upstream: third_party/blink/renderer/platform/fonts/font_custom_platform_data.h

#ifndef MITTO_FONTS_FONT_CUSTOM_PLATFORM_DATA_H_
#define MITTO_FONTS_FONT_CUSTOM_PLATFORM_DATA_H_

// clang-format off
#include <hb.h>
#include <hb-cplusplus.hh>
// clang-format on
#include <stddef.h>

#include <vector>

#include "base/containers/lru_cache.h"
#include "base/memory/ref_counted.h"
#include "base/memory/ref_counted_memory.h"
#include "base/memory/scoped_refptr.h"
#include "base/types/pass_key.h"
#include "mitto/fonts/custom_font_data.h"
#include "mitto/fonts/font_selection_types.h"
#include "mitto/fonts/loaded_face.h"
#include "mitto/fonts/machine_face.h"
#include "mitto/fonts/simple_font_data.h"

namespace mitto::fonts {

struct FontDescription;

class FontCustomPlatformData : public base::RefCounted<FontCustomPlatformData> {
 public:
  using PassKey = base::PassKey<FontCustomPlatformData>;

  // The face of the Machine's that `local()` found, which for a variable font
  // is the one that its file has without any instance's coordinates.
  FontCustomPlatformData(scoped_refptr<const MachineFace> face,
                         bool is_bold,
                         bool is_italic);
  // For Create().
  FontCustomPlatformData(PassKey,
                         hb::unique_ptr<hb_face_t> file,
                         size_t data_size);

  // The face of one font's file, which the sanitizer has let through, and which
  // does not change. Null if no engine makes a font of it.
  static scoped_refptr<const FontCustomPlatformData> Create(
      scoped_refptr<const base::RefCountedMemory> sfnt);

  FontCustomPlatformData(const FontCustomPlatformData&) = delete;
  FontCustomPlatformData& operator=(const FontCustomPlatformData&) = delete;

  // The font for a style. `capabilities` are what the face's descriptors say it
  // has. A variable font takes the style's weight, width, slant and optical
  // size, and its `font-variation-settings`; a Machine's numbers have its named
  // instances alone, of which it is the nearest one. `custom_font_data` may be
  // null for a face that is there.
  scoped_refptr<const SimpleFontData> GetFontData(
      const FontDescription& description,
      const FontSelectionCapabilities& capabilities,
      scoped_refptr<const CustomFontData> custom_font_data = nullptr) const;

  // How many bytes the font's file has, or 0 for a face of the Machine's.
  size_t data_size() const { return data_size_; }

 private:
  friend class base::RefCounted<FontCustomPlatformData>;

  ~FontCustomPlatformData();

  // The loaded font at a place on its axes, in their order.
  scoped_refptr<const LoadedFace> GetLoadedFace(
      const std::vector<float>& place) const;

  // Either of the two is null.
  const scoped_refptr<const MachineFace> machine_face_;
  const hb::unique_ptr<hb_face_t> file_;
  const size_t data_size_ = 0;
  // Of a Machine's face. A made-up style of a loaded one changes no width, so
  // that nobody has to know how DirectWrite calls it.
  const bool is_bold_ = false;
  const bool is_italic_ = false;
  // The places that styles last asked for, by which all of a page's sizes share
  // a face.
  mutable base::LRUCache<std::vector<float>, scoped_refptr<const LoadedFace>>
      loaded_faces_;
};

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_FONT_CUSTOM_PLATFORM_DATA_H_
