// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Links the libraries of //mitto/libraries and calls each one, so that every
// Host's build shows that the source export holds all that their first user
// needs: they are built before anything in the Page program calls them.
//
//   libraries_test
//
// It prints each check that fails, and then exits with an error.
//
// Upstream: third_party/blink/renderer/platform/text/emoji_segmentation_category.h

#include <hb-fontations.h>
#include <hb.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include <array>
#include <memory>
#include <string>

#include "third_party/ots/src/include/opentype-sanitiser.h"
#include "third_party/ots/src/include/ots-memory-stream.h"
#include "third_party/skia/include/core/SkPath.h"
#include "third_party/skia/include/core/SkPathBuilder.h"
#include "third_party/skia/include/core/SkPathMeasure.h"
#include "third_party/skia/include/core/SkStrokeRec.h"
#include "third_party/woff2/include/woff2/decode.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/transform.h"

// The scanner reads a category for each character. Its functions are static.
using emoji_text_iter_t = const char*;
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-but-set-variable"
#include "third_party/emoji-segmenter/src/emoji_presentation_scanner.c"
#pragma clang diagnostic pop

namespace {

int g_failures = 0;

void Expect(bool ok, const std::string& what) {
  if (!ok) {
    printf("failed: %s\n", what.c_str());
    ++g_failures;
  }
}

void TestPaths() {
  // A shape like a D, whose round side is one curve.
  const SkPath shape = SkPathBuilder()
                           .moveTo(0, 0)
                           .cubicTo(20, 0, 20, 20, 0, 20)
                           .close()
                           .detach();
  Expect(shape.contains({10, 10}), "a point inside a curve");
  Expect(!shape.contains({16, 10}), "a point outside a curve");
  Expect(!shape.contains({10, 1}), "a point above a curve");

  const SkPath line = SkPathBuilder().moveTo(0, 0).lineTo(30, 40).detach();
  Expect(SkPathMeasure(line, false).getLength() == 50, "a line's length");

  SkStrokeRec stroke(SkStrokeRec::kFill_InitStyle);
  stroke.setStrokeStyle(4);
  SkPathBuilder outline;
  Expect(stroke.applyToPath(&outline, line), "a line's outline");
  const SkPath outlined = outline.detach();
  Expect(outlined.contains({15, 20}), "a point on a stroke");
  Expect(!outlined.contains({20, 20}), "a point beside a stroke");
}

void TestTransforms() {
  gfx::Transform transform;
  transform.Translate(10, 0);
  transform.Rotate(90);
  const gfx::PointF point = transform.MapPoint(gfx::PointF(5, 0));
  Expect(point.x() == 10 && point.y() == 5, "a transform's point");
  Expect(transform.GetCheckedInverse().MapPoint(point) == gfx::PointF(5, 0),
         "a transform's inverse");
}

// A face that has none of its tables gives each letter the glyph 0. HarfBuzz
// shapes nothing with the one that hb_face_get_empty() gives.
void TestHarfBuzz() {
  hb_face_t* const face = hb_face_create_for_tables(
      [](hb_face_t*, hb_tag_t, void*) -> hb_blob_t* { return nullptr; },
      nullptr, nullptr);
  hb_font_t* const font = hb_font_create(face);
  hb_fontations_font_set_funcs(font);
  hb_buffer_t* const buffer = hb_buffer_create();
  hb_buffer_add_utf8(buffer, "ab", -1, 0, -1);
  hb_buffer_guess_segment_properties(buffer);
  Expect(hb_shape_full(font, buffer, nullptr, 0, nullptr),
         "HarfBuzz's shaping");
  Expect(hb_buffer_get_content_type(buffer) == HB_BUFFER_CONTENT_TYPE_GLYPHS &&
             hb_buffer_get_length(buffer) == 2,
         "HarfBuzz's glyphs of two letters");
  hb_buffer_destroy(buffer);
  hb_font_destroy(font);
  hb_face_destroy(face);
}

// Neither takes a file that ends after its signature.
void TestWebFonts() {
  constexpr std::array<uint8_t, 8> kFont = {'w', 'O', 'F', '2', 0, 1, 0, 0};
  std::array<uint8_t, 64> output;
  ots::MemoryStream stream(output.data(), output.size());
  Expect(!ots::OTSContext().Process(&stream, kFont.data(), kFont.size()),
         "OTS on half a font");
  Expect(woff2::ComputeWOFF2FinalSize(kFont.data(), kFont.size()) == 0,
         "woff2 on half a font");
}

void TestEmojiScanner() {
  // A keycap by the grammar's categories: KEYCAP_BASE, VS16 and
  // COMBINING_ENCLOSING_KEYCAP.
  constexpr std::array<char, 3> kKeycap = {7, 12, 8};
  bool is_emoji = false;
  bool has_vs = false;
  const char* const begin = kKeycap.data();
  const char* const end = std::to_address(kKeycap.end());
  Expect(scan_emoji_presentation(begin, end, &is_emoji, &has_vs) == end,
         "the end of a keycap");
  Expect(is_emoji, "a keycap as emoji");
}

}  // namespace

int main() {
  TestPaths();
  TestTransforms();
  TestHarfBuzz();
  TestWebFonts();
  TestEmojiScanner();
  if (g_failures == 0) {
    printf("every library links and answers\n");
  }
  return g_failures == 0 ? 0 : 1;
}
