// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The cases of media/base's video_codec_string_parsers_unittest.cc, without
// what a string says of Dolby Vision's profile, its chroma subsampling and its
// bit depth, which the parsers here check and do not keep, and H.264's
// profiles, which that file has no cases of.
//
// Upstream: media/base/video_codec_string_parsers_unittest.cc

#include "mitto/media/video_codec_string_parsers.h"

#include <stdint.h>

#include <algorithm>
#include <optional>
#include <string>
#include <vector>

#include "base/strings/stringprintf.h"
#include "mitto/media/video_codecs.h"
#include "mitto/test/unit_test.h"

namespace mitto::media {

namespace {

// The profile that `result` names, or unknown for none.
VideoCodecProfile ProfileOf(const std::optional<VideoType>& result) {
  return result ? result->profile : VideoCodecProfile::kUnknown;
}

// The colors that it names, or none for none.
VideoColorSpace ColorSpaceOf(const std::optional<VideoType>& result) {
  return result ? result->color_space : VideoColorSpace{0, 0, 0};
}

}  // namespace

TEST(ParseVP9CodecId, NewStyleVP9CodecIDs) {
  // Old style is not subset of new style.
  EXPECT_FALSE(ParseNewStyleVp9CodecID("vp8"));
  EXPECT_FALSE(ParseNewStyleVp9CodecID("vp9"));

  // Parsing should fail when first 4 required fields are not provided.
  EXPECT_FALSE(ParseNewStyleVp9CodecID("vp09"));
  EXPECT_FALSE(ParseNewStyleVp9CodecID("vp09.00"));
  EXPECT_FALSE(ParseNewStyleVp9CodecID("vp09.00.10"));

  // Expect success when all required fields supplied (and valid).
  const std::optional<VideoType> result =
      ParseNewStyleVp9CodecID("vp09.00.10.08");
  ASSERT_TRUE(result);
  EXPECT_EQ(VideoCodec::kVP9, result->codec);
  EXPECT_EQ(VideoCodecProfile::kVP9Profile0, result->profile);
  EXPECT_EQ(10u, result->level);
  // TransferID not specified by string, should default to 709.
  EXPECT_EQ(VideoColorSpace::kTransferBT709, result->color_space.transfer);
  EXPECT_EQ(VideoColorSpace(), result->color_space);
  EXPECT_TRUE(result->color_space.IsSpecified());

  // Verify profile's 1, 2, and 3 parse correctly.
  EXPECT_EQ(VideoCodecProfile::kVP9Profile1,
            ProfileOf(ParseNewStyleVp9CodecID("vp09.01.10.08")));
  EXPECT_EQ(VideoCodecProfile::kVP9Profile2,
            ProfileOf(ParseNewStyleVp9CodecID("vp09.02.10.10")));
  EXPECT_EQ(VideoCodecProfile::kVP9Profile3,
            ProfileOf(ParseNewStyleVp9CodecID("vp09.03.10.12")));

  // Profile 4 is not a thing.
  EXPECT_FALSE(ParseNewStyleVp9CodecID("vp09.04.10.08"));

  // Verify valid levels parse correctly.
  static constexpr uint32_t kValidVp9Levels[] = {10, 11, 20, 21, 30, 31, 40,
                                                 41, 50, 51, 52, 60, 61, 62};
  for (uint32_t i = 0; i < 99; ++i) {
    // Write "i" as the level.
    const std::string codec_string = base::StringPrintf("vp09.00.%02d.08", i);
    SCOPED_TRACE(codec_string);
    const std::optional<VideoType> parsed =
        ParseNewStyleVp9CodecID(codec_string);
    ASSERT_EQ(std::ranges::contains(kValidVp9Levels, i), parsed.has_value());
    if (parsed) {
      EXPECT_EQ(VideoCodecProfile::kVP9Profile0, parsed->profile);
      EXPECT_EQ(i, parsed->level);
    }
  }

  // Verify bitdepths. Only 8, 10, 12 are valid.
  EXPECT_TRUE(ParseNewStyleVp9CodecID("vp09.02.10.8"));
  EXPECT_TRUE(ParseNewStyleVp9CodecID("vp09.02.10.10"));
  EXPECT_TRUE(ParseNewStyleVp9CodecID("vp09.02.10.12"));
  EXPECT_FALSE(ParseNewStyleVp9CodecID("vp09.02.10.13"));
  // Not upstream's: 264 is 8 in the byte that holds it, and 269 is 13.
  EXPECT_TRUE(ParseNewStyleVp9CodecID("vp09.02.10.264"));
  EXPECT_FALSE(ParseNewStyleVp9CodecID("vp09.02.10.269"));

  // Verify chroma subsampling values.
  for (const char* codec_id :
       {"vp09.02.10.10.00", "vp09.02.10.10.01", "vp09.01.10.10",
        "vp09.03.10.10", "vp09.01.10.10.02", "vp09.03.10.10.02",
        "vp09.01.10.10.03", "vp09.03.10.10.03",
        // Invalid profile + sampling combinations, which are in the wild.
        "vp09.00.10.10.02", "vp09.02.10.10.02", "vp09.02.10.10.03"}) {
    SCOPED_TRACE(codec_id);
    EXPECT_TRUE(ParseNewStyleVp9CodecID(codec_id));
  }

  // Values 4 - 7 are reserved.
  EXPECT_FALSE(ParseNewStyleVp9CodecID("vp09.02.10.10.04"));

  // Verify a few color profiles.
  EXPECT_EQ(
      VideoColorSpace::kPrimariesBT709,
      ColorSpaceOf(ParseNewStyleVp9CodecID("vp09.02.10.10.00.01")).primaries);
  EXPECT_EQ(
      VideoColorSpace::kPrimariesBT2020,
      ColorSpaceOf(ParseNewStyleVp9CodecID("vp09.02.10.10.00.09")).primaries);
  // 0 is invalid.
  EXPECT_FALSE(ParseNewStyleVp9CodecID("vp09.02.10.10.00.00"));
  // 23 - 255 are reserved.
  EXPECT_FALSE(ParseNewStyleVp9CodecID("vp09.02.10.10.00.23"));

  // Verify a few common EOTFs parse correctly.
  for (int eotf : {1, 4, 6, 14, 15, 13, 16}) {
    const std::string codec_string =
        base::StringPrintf("vp09.02.10.10.00.01.%02d", eotf);
    SCOPED_TRACE(codec_string);
    EXPECT_EQ(eotf,
              ColorSpaceOf(ParseNewStyleVp9CodecID(codec_string)).transfer);
  }

  // Verify 0 and 3 are reserved EOTF values.
  EXPECT_FALSE(ParseNewStyleVp9CodecID("vp09.02.10.08.00.01.00"));
  EXPECT_FALSE(ParseNewStyleVp9CodecID("vp09.02.10.08.00.01.03"));

  // Verify a few matrix coefficients.
  for (int matrix : {0, 1, 11}) {
    const std::string codec_string =
        base::StringPrintf("vp09.02.10.10.00.01.01.%02d", matrix);
    SCOPED_TRACE(codec_string);
    EXPECT_EQ(matrix,
              ColorSpaceOf(ParseNewStyleVp9CodecID(codec_string)).matrix);
  }
  // Not upstream's: one that is unspecified leaves the whole so.
  EXPECT_FALSE(ColorSpaceOf(ParseNewStyleVp9CodecID("vp09.02.10.10.00.02.01"))
                   .IsSpecified());
  // Values 12 - 255 reserved.
  EXPECT_FALSE(ParseNewStyleVp9CodecID("vp09.02.10.10.00.01.01.12"));

  // Verify full range flag (boolean 0 or 1).
  EXPECT_TRUE(ParseNewStyleVp9CodecID("vp09.02.10.10.00.01.01.01.00"));
  EXPECT_TRUE(ParseNewStyleVp9CodecID("vp09.02.10.10.00.01.01.01.01"));
  EXPECT_FALSE(ParseNewStyleVp9CodecID("vp09.02.10.10.00.01.01.01.02"));
}

TEST(ParseAv1CodecId, VerifyRequiredValues) {
  // Old style is not subset of new style.
  EXPECT_FALSE(ParseAv1CodecId("av1"));

  // Parsing should fail when first 4 required fields are not provided.
  EXPECT_FALSE(ParseAv1CodecId("av01"));
  EXPECT_FALSE(ParseAv1CodecId("av01.0"));
  EXPECT_FALSE(ParseAv1CodecId("av01.0.04M"));

  // Expect success when all required fields supplied (and valid).
  const std::optional<VideoType> result = ParseAv1CodecId("av01.0.04M.08");
  ASSERT_TRUE(result);
  EXPECT_EQ(VideoCodec::kAV1, result->codec);
  EXPECT_EQ(VideoCodecProfile::kAV1Main, result->profile);
  EXPECT_EQ(4u, result->level);

  // Verify high and pro profiles parse correctly.
  EXPECT_EQ(VideoCodecProfile::kAV1High,
            ProfileOf(ParseAv1CodecId("av01.1.04M.10")));
  EXPECT_EQ(VideoCodecProfile::kAV1Pro,
            ProfileOf(ParseAv1CodecId("av01.2.04M.12")));

  // Leading zeros or negative values are forbidden.
  EXPECT_FALSE(ParseAv1CodecId("av01.00.04M.08"));
  EXPECT_FALSE(ParseAv1CodecId("av01.-0.04M.08"));
  EXPECT_FALSE(ParseAv1CodecId("av01.-1.04M.08"));

  // There are no profile values > 2
  for (int i = 3; i <= 9; ++i) {
    const std::string codec_string = base::StringPrintf("av01.%d.00M.08", i);
    SCOPED_TRACE(codec_string);
    EXPECT_FALSE(ParseAv1CodecId(codec_string));
  }

  // Leading zeros are required for the level.
  EXPECT_FALSE(ParseAv1CodecId("av01.0.4M.08"));

  // Negative values are not allowed.
  EXPECT_FALSE(ParseAv1CodecId("av01.0.-4M.08"));

  // Verify valid levels parse correctly. Valid profiles are 00 -> 31.
  for (uint32_t i = 0; i < 99; ++i) {
    const std::string codec_string = base::StringPrintf("av01.0.%02dM.08", i);
    SCOPED_TRACE(codec_string);
    const std::optional<VideoType> parsed = ParseAv1CodecId(codec_string);
    ASSERT_EQ(i < 32, parsed.has_value());
    if (parsed) {
      EXPECT_EQ(VideoCodecProfile::kAV1Main, parsed->profile);
      EXPECT_EQ(i, parsed->level);
    }
  }

  // Verify tier parses correctly.
  for (int i = 0; i < 256; ++i) {
    std::string codec_string = "av01.1.00?.08";
    codec_string[9] = static_cast<char>(i);
    SCOPED_TRACE(codec_string);
    EXPECT_EQ(i == 'M' || i == 'H', ParseAv1CodecId(codec_string).has_value());
  }

  // Leading zeros are required for the bit depth.
  EXPECT_FALSE(ParseAv1CodecId("av01.0.04M.8"));

  // Verify bitdepths. Only 8, 10, 12 are valid.
  for (int i = 0; i < 99; ++i) {
    const std::string codec_string = base::StringPrintf("av01.0.00M.%02d", i);
    SCOPED_TRACE(codec_string);
    EXPECT_EQ(i == 8 || i == 10 || i == 12,
              ParseAv1CodecId(codec_string).has_value());
  }
}

TEST(ParseAv1CodecId, VerifyOptionalMonochrome) {
  // monochrome is either 0, 1 and leading zeros are not allowed.
  EXPECT_FALSE(ParseAv1CodecId("av01.0.04M.08.00"));

  // monochrome is not allowed with high profile.
  EXPECT_FALSE(ParseAv1CodecId("av01.1.04M.08.1"));

  for (int i = 0; i <= 9; ++i) {
    const std::string codec_string = base::StringPrintf("av01.0.00M.08.%d", i);
    SCOPED_TRACE(codec_string);
    EXPECT_EQ(i < 2, ParseAv1CodecId(codec_string).has_value());
  }
}

TEST(ParseAv1CodecId, VerifyOptionalSubsampling) {
  // chroma subsampling values are {0,1}{0,1}{0,3} with the last value always
  // zero if either of the first two values are zero.
  for (const char* codec_id :
       {"av01.1.00M.10.0.000", "av01.2.00M.10.0.000", "av01.2.00M.10.0.100",
        "av01.0.00M.10.0.010", "av01.0.00M.10.0.110", "av01.0.00M.10.0.111",
        "av01.0.00M.10.0.112", "av01.0.00M.10.0.113",
        // These are invalid, but are in the wild.
        "av01.0.00M.10.0.100", "av01.1.00M.10.0.100", "av01.0.00M.10.0.000"}) {
    SCOPED_TRACE(codec_id);
    EXPECT_TRUE(ParseAv1CodecId(codec_id));
  }

  // Invalid cases.
  for (const char* codec_id :
       {"av01.0.00M.10.0.101", "av01.0.00M.10.0.102", "av01.0.00M.10.0.103",
        "av01.0.00M.10.0.011", "av01.0.00M.10.0.012", "av01.0.00M.10.0.013"}) {
    SCOPED_TRACE(codec_id);
    EXPECT_FALSE(ParseAv1CodecId(codec_id));
  }

  for (int i = 2; i <= 9; ++i) {
    for (int j = 2; j <= 9; ++j) {
      for (int k = 4; k <= 9; ++k) {
        const std::string codec_string =
            base::StringPrintf("av01.0.00M.08.0.%d%d%d", i, j, k);
        SCOPED_TRACE(codec_string);
        EXPECT_FALSE(ParseAv1CodecId(codec_string));
      }
    }
  }
}

TEST(ParseAv1CodecId, VerifyOptionalColorProperties) {
  // Leading zeros must be provided.
  EXPECT_FALSE(ParseAv1CodecId("av01.0.00M.10.0.000.1"));
  // Negative values are not allowed.
  EXPECT_FALSE(ParseAv1CodecId("av01.0.00M.10.0.000.-1"));

  // BT709
  EXPECT_TRUE(ParseAv1CodecId("av01.0.00M.10.0.110.01"));
  // BT2020
  EXPECT_TRUE(ParseAv1CodecId("av01.0.00M.10.0.110.09"));
  // 0 is invalid.
  EXPECT_FALSE(ParseAv1CodecId("av01.0.00M.10.0.110.00"));
  // 23 - 255 are reserved.
  EXPECT_FALSE(ParseAv1CodecId("av01.0.00M.10.0.110.23"));

  // Leading zeros must be provided.
  EXPECT_FALSE(ParseAv1CodecId("av01.0.00M.10.0.110.01.1"));
  // Negative values are not allowed.
  EXPECT_FALSE(ParseAv1CodecId("av01.0.00M.10.0.110.01.-1"));

  // Verify a few common EOTFs parse correctly.
  for (int eotf : {1, 4, 6, 14, 15, 13, 16}) {
    const std::string codec_string =
        base::StringPrintf("av01.0.00M.10.0.110.01.%02d", eotf);
    SCOPED_TRACE(codec_string);
    EXPECT_TRUE(ParseAv1CodecId(codec_string));
  }

  // Verify 0 and 3 are reserved EOTF values.
  EXPECT_FALSE(ParseAv1CodecId("av01.0.00M.10.0.110.01.00"));
  EXPECT_FALSE(ParseAv1CodecId("av01.0.00M.10.0.110.01.03"));

  // Leading zeros must be provided.
  EXPECT_FALSE(ParseAv1CodecId("av01.0.00M.10.0.110.01.01.1"));
  // Negative values are not allowed.
  EXPECT_FALSE(ParseAv1CodecId("av01.0.00M.10.0.110.01.01.-1"));

  // Verify a few matrix coefficients.
  EXPECT_TRUE(ParseAv1CodecId("av01.0.00M.10.0.110.01.01.00"));
  EXPECT_TRUE(ParseAv1CodecId("av01.0.00M.10.0.110.01.01.01"));

  // Values 12 - 255 reserved. Though 12 at least is a valid value we should
  // support in the future. https://crbug.com/854290
  EXPECT_FALSE(ParseAv1CodecId("av01.0.00M.10.0.110.01.01.12"));

  // Leading zeros are not allowed.
  EXPECT_FALSE(ParseAv1CodecId("av01.0.00M.10.0.110.01.01.00.00"));
  // Negative values are not allowed.
  EXPECT_FALSE(ParseAv1CodecId("av01.0.00M.10.0.110.01.01.00.-1"));

  // Verify full range flag (boolean 0 or 1).
  EXPECT_TRUE(ParseAv1CodecId("av01.0.00M.10.0.110.01.01.00.0"));
  EXPECT_TRUE(ParseAv1CodecId("av01.0.00M.10.0.110.01.01.00.1"));
  EXPECT_FALSE(ParseAv1CodecId("av01.0.00M.10.0.110.01.01.00.2"));
}

TEST(ParseHEVCCodecIdTest, InvalidHEVCCodecIds) {
  // Both hev1 and hvc1 should be supported, with constraint bytes and without.
  for (const char* codec_id :
       {"hev1.1.6.L93.B0", "hvc1.1.6.L93.B0", "hev1.1.6.L93"}) {
    SCOPED_TRACE(codec_id);
    const std::optional<VideoType> result = ParseHEVCCodecId(codec_id);
    ASSERT_TRUE(result);
    EXPECT_EQ(VideoCodec::kHEVC, result->codec);
    EXPECT_EQ(VideoCodecProfile::kHEVCMain, result->profile);
    EXPECT_EQ(93u, result->level);
  }

  // Check that codec id string with insufficient number of dot-separated
  // elements are rejected. There must be at least 4 elements: hev1/hvc1 prefix,
  // profile, profile_compatibility, tier+level. So are those with empty
  // constraint bytes.
  for (const char* codec_id : {"hvc1",
                               "hev1",
                               "hvc1.",
                               "hvc1..",
                               "hvc1...",
                               "hvc1....",
                               "hvc1.1",
                               "hvc1.1.",
                               "hvc1.1..",
                               "hvc1.1...",
                               "hvc1.1.6",
                               "hvc1.1.6.",
                               "hvc1.1.6..",
                               "hvc1.1.6...",
                               "hvc1.1..L93",
                               "hvc1.1..L93.",
                               "hvc1.1..L93..",
                               "hvc1..6",
                               "hvc1..6.",
                               "hvc1..6..",
                               "hvc1..6...",
                               "hvc1..6.L93",
                               "hvc1..6.L93.",
                               "hvc1..6.L93..",
                               "hvc1.1.6.L93.",
                               "hvc1.1.6.L93..",
                               "hvc1.1.6.L93...",
                               "hvc1.1.6.L93....",
                               "hvc1.1.6.L93.....",
                               "hvc1.1.6.L93......",
                               "hvc1.1.6.L93.......",
                               "hvc1.1.6.L93.......0",
                               "hvc1.1.6.L93.0.",
                               "hvc1.1.6.L93.0..",
                               "hvc1.1.6.L93.0..0",
                               "hvc1.1.6.L93.0..0.0.0.0.0",
                               "hvc1.1.6.L93.0.0.0.0.0.0."}) {
    SCOPED_TRACE(codec_id);
    EXPECT_FALSE(ParseHEVCCodecId(codec_id));
  }

  // Different variations of general_profile_space (empty, 'A', 'B', 'C')
  EXPECT_TRUE(ParseHEVCCodecId("hvc1.1.6.L93.B0"));
  EXPECT_TRUE(ParseHEVCCodecId("hvc1.A1.6.L93.B0"));
  EXPECT_TRUE(ParseHEVCCodecId("hvc1.B1.6.L93.B0"));
  EXPECT_TRUE(ParseHEVCCodecId("hvc1.C1.6.L93.B0"));
  EXPECT_FALSE(ParseHEVCCodecId("hvc1.D1.6.L93.B0"));

  // general_profile_idc (the number after the first dot) must be a 5-bit
  // decimal-encoded number (between 0 and 31)
  EXPECT_TRUE(ParseHEVCCodecId("hvc1.0.6.L93.B0"));
  EXPECT_TRUE(ParseHEVCCodecId("hvc1.31.6.L93.B0"));

  // Each profile by its number, by its compatibility flag and by both.
  const struct {
    VideoCodecProfile profile;
    std::vector<const char*> codec_ids;
  } kProfiles[] = {
      {VideoCodecProfile::kHEVCMain,
       {"hvc1.1.6.L93.B0", "hvc1.1.0.L93.B0", "hvc1.0.6.L93.B0"}},
      {VideoCodecProfile::kHEVCMain10,
       {"hvc1.2.4.L93.B0", "hvc1.2.0.L93.B0", "hvc1.0.4.L93.B0"}},
      {VideoCodecProfile::kHEVCMainStillPicture,
       {"hvc1.3.E.L93.B0", "hvc1.0.E.L93.B0", "hvc1.3.0.L93.B0"}},
      {VideoCodecProfile::kHEVCRext,
       {"hvc1.4.10.L93.B0", "hvc1.4.0.L93.B0", "hvc1.0.10.L93.B0",
        // 8 bits and 4:4:4.
        "hvc1.4.10.L93.9E.28", "hvc1.4.10.L93.9E.20", "hvc1.4.10.L93.9E.8",
        // 10 bits and 4:2:2, then 4:4:4.
        "hvc1.4.10.L93.9D.28", "hvc1.4.10.L93.9D.20", "hvc1.4.10.L93.9D.8",
        "hvc1.4.10.L93.9C.28", "hvc1.4.10.L93.9C.20", "hvc1.4.10.L93.9C.8",
        // 12 bits and 4:2:0, then 4:2:2, then 4:4:4.
        "hvc1.4.10.L93.99.A0", "hvc1.4.10.L93.99.A8", "hvc1.4.10.L93.99.88",
        "hvc1.4.10.L93.99.20", "hvc1.4.10.L93.99.28", "hvc1.4.0.L93.99.8",
        "hvc1.4.10.L93.98.20", "hvc1.4.10.L93.98.28", "hvc1.4.0.L93.98.8",
        // 16 bits and monochrome, then 4:4:4.
        "hvc1.4.10.L93.91.C8", "hvc1.4.10.L93.90.20", "hvc1.4.10.L93.90.28"}},
      {VideoCodecProfile::kHEVCHighThroughput,
       {"hvc1.5.20.L93.B0", "hvc1.5.0.L93.B0", "hvc1.0.20.L93.B0"}},
      {VideoCodecProfile::kHEVCMultiviewMain,
       {"hvc1.6.40.L93.B0", "hvc1.6.0.L93.B0", "hvc1.0.40.L93.B0"}},
      {VideoCodecProfile::kHEVCScalableMain,
       {"hvc1.7.80.L93.B0", "hvc1.7.0.L93.B0", "hvc1.0.80.L93.B0"}},
      {VideoCodecProfile::kHEVC3DMain,
       {"hvc1.8.100.L93.B0", "hvc1.8.0.L93.B0", "hvc1.0.100.L93.B0"}},
      {VideoCodecProfile::kHEVCScreenExtended,
       {"hvc1.9.200.L93.B0", "hvc1.9.0.L93.B0", "hvc1.0.200.L93.B0"}},
      {VideoCodecProfile::kHEVCScalableRext,
       {"hvc1.10.400.L93.B0", "hvc1.10.0.L93.B0", "hvc1.0.400.L93.B0"}},
      {VideoCodecProfile::kHEVCHighThroughputScreenExtended,
       {"hvc1.11.800.L93.B0", "hvc1.11.0.L93.B0", "hvc1.0.800.L93.B0"}},
  };
  for (const auto& expected : kProfiles) {
    for (const char* codec_id : expected.codec_ids) {
      SCOPED_TRACE(codec_id);
      EXPECT_EQ(expected.profile, ProfileOf(ParseHEVCCodecId(codec_id)));
    }
  }

  // max_bits_flag must be valid for range extension.
  EXPECT_FALSE(ParseHEVCCodecId("hvc1.4.10.L93.90.C8"));

  // max_422_flag/max_444_flag/max_monochrome_flag combination must be valid.
  EXPECT_FALSE(ParseHEVCCodecId("hvc1.4.10.L93.99.48"));

  // Unmatched general_profile_idc and general_profile_compatibility_flags
  EXPECT_FALSE(ParseHEVCCodecId("hvc1.12.1000.L93.B0"));
  EXPECT_FALSE(ParseHEVCCodecId("hvc1.12.0.L93.B0"));
  EXPECT_FALSE(ParseHEVCCodecId("hvc1.0.1000.L93.B0"));

  EXPECT_FALSE(ParseHEVCCodecId("hvc1.-1.6.L93.B0"));
  EXPECT_FALSE(ParseHEVCCodecId("hvc1.32.6.L93.B0"));
  EXPECT_FALSE(ParseHEVCCodecId("hvc1.999.6.L93.B0"));
  EXPECT_FALSE(ParseHEVCCodecId("hvc1.A.6.L93.B0"));
  EXPECT_FALSE(ParseHEVCCodecId("hvc1.1F.6.L93.B0"));

  // general_profile_compatibility_flags is a 32-bit hex number
  EXPECT_TRUE(ParseHEVCCodecId("hvc1.1.0.L93.B0"));
  EXPECT_TRUE(ParseHEVCCodecId("hvc1.1.FF.L93.B0"));
  EXPECT_TRUE(ParseHEVCCodecId("hvc1.1.FFFF.L93.B0"));
  EXPECT_TRUE(ParseHEVCCodecId("hvc1.1.FFFFFFFF.L93.B0"));
  EXPECT_FALSE(ParseHEVCCodecId("hvc1.1.100000000.L93.B0"));
  EXPECT_FALSE(ParseHEVCCodecId("hvc1.1.FFFFFFFFF.L93.B0"));
  EXPECT_FALSE(ParseHEVCCodecId("hvc1.1.-1.L93.B0"));
  EXPECT_FALSE(ParseHEVCCodecId("hvc1.1.0G.L93.B0"));

  // general_tier_flag is encoded as either character 'L' (general_tier_flag==0)
  // or character 'H' (general_tier_flag==1) in the fourth element of the string
  EXPECT_TRUE(ParseHEVCCodecId("hvc1.1.6.L93.B0"));
  EXPECT_TRUE(ParseHEVCCodecId("hvc1.1.0.H93.B0"));
  EXPECT_FALSE(ParseHEVCCodecId("hvc1.1.0.93.B0"));
  EXPECT_FALSE(ParseHEVCCodecId("hvc1.1.0.A93.B0"));

  // general_level_idc is 8-bit decimal-encoded number after general_tier_flag.
  // Level 3.1 is 93 == 3.1 * 30, and level 5 is 150.
  for (uint32_t level : {0u, 1u, 93u, 150u, 255u}) {
    const std::string codec_string =
        base::StringPrintf("hvc1.1.6.L%u.B0", level);
    SCOPED_TRACE(codec_string);
    const std::optional<VideoType> result = ParseHEVCCodecId(codec_string);
    ASSERT_TRUE(result);
    EXPECT_EQ(level, result->level);
  }
  EXPECT_FALSE(ParseHEVCCodecId("hvc1.1.6.L256.B0"));
  EXPECT_FALSE(ParseHEVCCodecId("hvc1.1.6.L999.B0"));
  EXPECT_FALSE(ParseHEVCCodecId("hvc1.1.6.L-1.B0"));

  // The elements after the fourth dot are hex-encoded bytes containing
  // constraint flags (up to 6 bytes), trailing zero bytes may be omitted
  EXPECT_TRUE(ParseHEVCCodecId("hvc1.1.6.L0.0.0.0.0.0.0"));
  EXPECT_TRUE(ParseHEVCCodecId("hvc1.1.6.L0.00.00.00.00.00.00"));
  EXPECT_TRUE(ParseHEVCCodecId("hvc1.1.6.L0.12"));
  EXPECT_TRUE(ParseHEVCCodecId("hvc1.1.6.L0.12.34.56"));
  EXPECT_TRUE(ParseHEVCCodecId("hvc1.1.6.L0.12.34.56.78.9A.BC"));
  EXPECT_TRUE(ParseHEVCCodecId("hvc1.1.6.L0.FF.FF.FF.FF.FF.FF"));
  EXPECT_FALSE(ParseHEVCCodecId("hvc1.1.6.L0.FF.FF.FF.FF.FF.FF.0"));
  EXPECT_FALSE(ParseHEVCCodecId("hvc1.1.6.L0.100"));
  EXPECT_FALSE(ParseHEVCCodecId("hvc1.1.6.L0.1FF"));
  EXPECT_FALSE(ParseHEVCCodecId("hvc1.1.6.L0.-1"));
}

TEST(ParseAVCCodecId, ProfilesConstraintsAndLevels) {
  const std::optional<VideoType> result = ParseAVCCodecId("avc1.64001F");
  ASSERT_TRUE(result);
  EXPECT_EQ(VideoCodec::kH264, result->codec);
  EXPECT_EQ(VideoCodecProfile::kH264High, result->profile);
  EXPECT_EQ(31u, result->level);

  const struct {
    const char* codec_id;
    VideoCodecProfile profile;
  } kProfiles[] = {
      {"avc1.42001E", VideoCodecProfile::kH264Baseline},
      {"avc3.42001e", VideoCodecProfile::kH264Baseline},
      {"avc1.4D001E", VideoCodecProfile::kH264Main},
      {"avc1.53001E", VideoCodecProfile::kH264ScalableBaseline},
      {"avc1.56001E", VideoCodecProfile::kH264ScalableHigh},
      {"avc1.58001E", VideoCodecProfile::kH264Extended},
      {"avc1.6E001E", VideoCodecProfile::kH264High10},
      {"avc1.76001E", VideoCodecProfile::kH264MultiviewHigh},
      {"avc1.7A001E", VideoCodecProfile::kH264High422},
      {"avc1.80001E", VideoCodecProfile::kH264StereoHigh},
      {"avc1.F4001E", VideoCodecProfile::kH264High444Predictive},
      // Constraint set flags 0, 1 and 2 lower a profile, and never raise one.
      {"avc1.64801E", VideoCodecProfile::kH264Baseline},
      {"avc1.64401E", VideoCodecProfile::kH264Main},
      {"avc1.64201E", VideoCodecProfile::kH264Extended},
      {"avc1.64E01E", VideoCodecProfile::kH264Baseline},
      {"avc1.42401E", VideoCodecProfile::kH264Baseline},
  };
  for (const auto& expected : kProfiles) {
    SCOPED_TRACE(expected.codec_id);
    EXPECT_EQ(expected.profile, ProfileOf(ParseAVCCodecId(expected.codec_id)));
  }

  for (const char* codec_id :
       {"avc1", "avc1.", "avc2.42001E", "AVC1.42001E", "avc1.42001",
        "avc1.42001E0", "avc1.42001G", "avc1.66.30",
        // No such profile, then reserved constraint bits.
        "avc1.12001E", "avc1.42011E", "avc1.42021E"}) {
    SCOPED_TRACE(codec_id);
    EXPECT_FALSE(ParseAVCCodecId(codec_id));
  }
}

TEST(ParseDolbyVisionCodecIdTest, InvalidDolbyVisionCodecIds) {
  // Codec dvav/dva1 should only contain profile 0, and 9, which upstream's
  // cases leave out, dvhe/dvh1 profiles 5, 7, 8 and 20, and dav1 profile 10.
  for (const char* codec_id :
       {"dvav.00.07", "dva1.00.07", "dvav.09.07", "dvhe.05.07", "dvh1.05.07",
        "dvhe.07.07", "dvhe.08.07", "dvh1.20.07", "dav1.10.07"}) {
    SCOPED_TRACE(codec_id);
    const std::optional<VideoType> result = ParseDolbyVisionCodecId(codec_id);
    ASSERT_TRUE(result);
    EXPECT_EQ(VideoCodec::kDolbyVision, result->codec);
    EXPECT_EQ(7u, result->level);
  }
  for (const char* codec_id :
       {"dvav.04.07", "dva1.04.07", "dvav.05.07", "dva1.05.07", "dvav.07.07",
        "dva1.07.07", "dvhe.00.07", "dvh1.00.07", "dav1.05.07", "dav1.07.07",
        // Profiles 1, 2, 3, 4 and 6 are deprecated.
        "dvav.01.07", "dvhe.02.07", "dvhe.03.07", "dvhe.04.07", "dvhe.06.07",
        // Level should be two digit number and in the range [01, 13].
        "dvhe.05.00", "dvhe.05.14", "dvhe.05.20", "dvhe.05.99",
        // Valid codec string is <FourCC>.<two digits profile>.<two digits
        // level>.
        "dvhe", "dvhe.", "dvhe..", "dvhe...", "dvhe....", "dvhe.5", "dvhe.5.",
        "dvhe.5..", "dvhe.5...", "dvhe.5.7", "dvhe.5.7.", "dvhe.5.7..",
        "dvhe.5.7...", "dvhe.05.7", "dvhe.05.007", "dvhe..5"}) {
    SCOPED_TRACE(codec_id);
    EXPECT_FALSE(ParseDolbyVisionCodecId(codec_id));
  }
  for (const uint32_t level : {1, 9, 10, 13}) {
    const std::string codec_id = base::StringPrintf("dvhe.05.%02d", level);
    SCOPED_TRACE(codec_id);
    const std::optional<VideoType> result = ParseDolbyVisionCodecId(codec_id);
    ASSERT_TRUE(result);
    EXPECT_EQ(level, result->level);
  }
}

}  // namespace mitto::media
