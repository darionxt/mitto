// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The font of a face that a url() names. It loads once text uses the face, or a
// script asks for it, and until then and while it loads the text has the next
// font of its style. What of `font-display` shows in a Page is whether a font
// that comes late is still taken: a Page paints nothing, so text that waits
// unseen for its font is like text that shows the next one meanwhile.
//
// Upstream: third_party/blink/renderer/core/css/remote_font_face_source.h

#ifndef MITTO_DOM_REMOTE_FONT_FACE_SOURCE_H_
#define MITTO_DOM_REMOTE_FONT_FACE_SOURCE_H_

#include "base/memory/scoped_refptr.h"
#include "mitto/css/font_display.h"
#include "mitto/dom/css_font_face_source.h"
#include "mitto/dom/resource.h"
#include "mitto/fonts/custom_font_data.h"
#include "mitto/fonts/font_custom_platform_data.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class CssFontFace;
class Document;

class RemoteFontFaceSource final : public CssFontFaceSource,
                                   public ResourceClient {
 public:
  // Of `font_face`, a face of `document`.
  RemoteFontFaceSource(Document& document,
                       CssFontFace& font_face,
                       FontDisplay display);
  ~RemoteFontFaceSource() override;

  void Trace(cppgc::Visitor* visitor) const override;

  // The resource of the url(), once, which may have ended.
  void SetResource(Resource& resource);

  // CssFontFaceSource:
  bool IsLoading() const override;
  bool IsLoaded() const override;
  bool IsValid() const override;
  void BeginLoadIfNeeded() override;
  void SetDisplay(FontDisplay display) override;
  bool IsInFailurePeriod() const override;
  bool AwaitsFallback() const override;
  void DidPaint() override;

  // ResourceClient:
  void NotifyFinished(Resource& resource) override;
  void FontLoadShortLimitExceeded(Resource& resource) override;
  void FontLoadLongLimitExceeded(Resource& resource) override;

 protected:
  scoped_refptr<const fonts::SimpleFontData> CreateFontData(
      const fonts::FontDescription& description,
      const fonts::FontSelectionCapabilities& capabilities) override;

 private:
  // What a font that stands in for this one tells the text that has it.
  class LoadedFontData;
  class LoadingFontData;

  enum class Phase {
    kNoLimitExceeded,
    kShortLimitExceeded,
    kLongLimitExceeded
  };

  // https://drafts.csswg.org/css-fonts-4/#font-display-timeline
  enum class DisplayPeriod { kNotApplicable, kBlock, kSwap, kFailure };

  DisplayPeriod ComputePeriod() const;
  void UpdatePeriod();
  // Notes that text waits for the font, or no longer does.
  void NoteBeginOfWait();
  void NoteEndOfWait();

  bool IsPendingDataUrl() const;

  const cppgc::Member<Document> document_;
  const cppgc::Member<CssFontFace> font_face_;
  // Until it has loaded or failed.
  cppgc::Member<Resource> resource_;
  // Null before that, and after a failure.
  scoped_refptr<const fonts::FontCustomPlatformData> font_;

  FontDisplay display_;
  Phase phase_ = Phase::kNoLimitExceeded;
  // Whether text had a font that stands in, and whether a frame showed it.
  bool has_fallback_ = false;
  // CustomFontData::GetFramesOfWait().
  fonts::FramesOfWait frames_of_wait_;
  bool was_painted_while_pending_ = false;
  bool has_finished_before_rendering_began_ = false;
  // Whether another face or a preload had loaded it before this one asked.
  bool has_finished_from_memory_cache_ = false;
  // Goes by all of these.
  DisplayPeriod period_;
};

}  // namespace mitto

#endif  // MITTO_DOM_REMOTE_FONT_FACE_SOURCE_H_
