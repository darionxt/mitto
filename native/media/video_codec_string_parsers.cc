// Copyright 2024 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/media/video_codec_string_parsers.h"

#include <stddef.h>
#include <stdint.h>

#include <array>
#include <vector>

#include "base/check.h"
#include "base/containers/span.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_split.h"

namespace mitto::media {

namespace {

// VideoColorSpace's GetPrimaryID(), GetTransferID() and GetMatrixID(): whether
// a number of ITU-T H.273's tables is one that Chrome knows.
bool IsPrimaryID(int primary) {
  return (primary >= 1 && primary <= 12 && primary != 3) || primary == 22;
}

bool IsTransferID(int transfer) {
  return transfer >= 1 && transfer <= 18 && transfer != 3;
}

bool IsMatrixID(int matrix) {
  return matrix >= 0 && matrix <= 11 && matrix != 3 && matrix != 10;
}

// The colors that the fields of a codec string name from the one at `first`
// on: its primaries, its transfer function and its matrix. Those that it
// leaves out are BT.709's.
VideoColorSpace ColorSpaceOf(base::span<const int> values, size_t first) {
  VideoColorSpace color_space;
  if (values.size() > first) {
    color_space.primaries = values[first];
  }
  if (values.size() > first + 1) {
    color_space.transfer = values[first + 1];
  }
  if (values.size() > first + 2) {
    color_space.matrix = values[first + 2];
  }
  return color_space;
}

bool IsDolbyVisionAVCCodecId(std::string_view codec_id) {
  return codec_id.starts_with("dva1.") || codec_id.starts_with("dvav.");
}

bool IsDolbyVisionHEVCCodecId(std::string_view codec_id) {
  return codec_id.starts_with("dvh1.") || codec_id.starts_with("dvhe.");
}

bool IsDolbyVisionAV1CodecId(std::string_view codec_id) {
  return codec_id.starts_with("dav1.");
}

}  // namespace

std::optional<VideoType> ParseNewStyleVp9CodecID(std::string_view codec_id) {
  const std::vector<std::string_view> fields = base::SplitStringPiece(
      codec_id, ".", base::KEEP_WHITESPACE, base::SPLIT_WANT_ALL);

  // First four fields are mandatory. No more than 9 fields are expected.
  if (fields.size() < 4 || fields.size() > 9) {
    return std::nullopt;
  }

  if (fields[0] != "vp09") {
    return std::nullopt;
  }

  std::vector<int> values;
  values.reserve(fields.size() - 1);
  for (size_t i = 1; i < fields.size(); ++i) {
    // Missing value is not allowed.
    int value = 0;
    if (!base::StringToInt(fields[i], &value) || value < 0) {
      return std::nullopt;
    }
    values.push_back(value);
  }

  VideoType result = {.codec = VideoCodec::kVP9};
  switch (values[0]) {
    case 0:
      result.profile = VideoCodecProfile::kVP9Profile0;
      break;
    case 1:
      result.profile = VideoCodecProfile::kVP9Profile1;
      break;
    case 2:
      result.profile = VideoCodecProfile::kVP9Profile2;
      break;
    case 3:
      result.profile = VideoCodecProfile::kVP9Profile3;
      break;
    default:
      return std::nullopt;
  }

  switch (values[1]) {
    case 10:
    case 11:
    case 20:
    case 21:
    case 30:
    case 31:
    case 40:
    case 41:
    case 50:
    case 51:
    case 52:
    case 60:
    case 61:
    case 62:
      result.level = static_cast<uint32_t>(values[1]);
      break;
    default:
      return std::nullopt;
  }

  // Chrome keeps the bit depth in a byte before it checks it, so that 264
  // passes for 8.
  const uint8_t bit_depth = static_cast<uint8_t>(values[2]);
  if (bit_depth != 8 && bit_depth != 10 && bit_depth != 12) {
    return std::nullopt;
  }

  // 4:2:2 and 4:4:4 are only supported in profiles 1 and 3, but Chrome takes
  // them in the others too.
  if (values.size() > 3 && values[3] > 3) {
    return std::nullopt;
  }
  if (values.size() > 4 && !IsPrimaryID(values[4])) {
    return std::nullopt;
  }
  if (values.size() > 5 && !IsTransferID(values[5])) {
    return std::nullopt;
  }
  if (values.size() > 6 && !IsMatrixID(values[6])) {
    return std::nullopt;
  }
  // The full range flag.
  if (values.size() > 7 && values[7] > 1) {
    return std::nullopt;
  }
  result.color_space = ColorSpaceOf(base::span(values), 4);
  return result;
}

std::optional<VideoType> ParseLegacyVp9CodecID(std::string_view codec_id) {
  if (codec_id == "vp9" || codec_id == "vp9.0") {
    // Profile is not included in the codec string. Consumers of parsed codec
    // should handle by rejecting ambiguous string or resolving to a default
    // profile.
    return VideoType{.codec = VideoCodec::kVP9};
  }
  return std::nullopt;
}

std::optional<VideoType> ParseAv1CodecId(std::string_view codec_id) {
  // The codecs parameter string for the AOM AV1 codec is as follows:
  // See https://aomediacodec.github.io/av1-isobmff/#codecsparam.
  //
  // <sample entry4CC>.<profile>.<level><tier>.<bitDepth>.<monochrome>.
  // <chromaSubsampling>.<colorPrimaries>.<transferCharacteristics>.
  // <matrixCoefficients>.<videoFullRangeFlag>
  std::vector<std::string_view> fields = base::SplitStringPiece(
      codec_id, ".", base::KEEP_WHITESPACE, base::SPLIT_WANT_ALL);

  // The parameters sample entry 4CC, profile, level, tier, and bitDepth are all
  // mandatory fields. If any of these fields are empty, or not within their
  // allowed range, the processing device SHOULD treat it as an error.
  if (fields.size() < 4 || fields.size() > 10) {
    return std::nullopt;
  }

  if (fields[0] != "av01") {
    return std::nullopt;
  }

  // The level parameter value SHALL equal the first level value indicated by
  // seq_level_idx in the Sequence Header. The tier parameter value SHALL be
  // equal to M when the first seq_tier value in the Sequence Header is equal to
  // 0, and H when it is equal to 1.
  if (fields[2].size() != 3 || (fields[2][2] != 'M' && fields[2][2] != 'H')) {
    return std::nullopt;
  }

  // Since tier has been validated, strip the trailing tier indicator to allow
  // int conversion below.
  fields[2] = fields[2].substr(0, 2);

  // Fill with dummy values to ensure parallel indices with fields.
  std::vector<int> values(fields.size(), 0);
  for (size_t i = 1; i < fields.size(); ++i) {
    if (!base::StringToInt(fields[i], &values[i]) || values[i] < 0) {
      return std::nullopt;
    }
  }

  VideoType result = {.codec = VideoCodec::kAV1};
  // The profile parameter value, represented by a single digit decimal, SHALL
  // equal the value of seq_profile in the Sequence Header.
  switch (fields[1].size() == 1 ? values[1] : -1) {
    case 0:
      result.profile = VideoCodecProfile::kAV1Main;
      break;
    case 1:
      result.profile = VideoCodecProfile::kAV1High;
      break;
    case 2:
      result.profile = VideoCodecProfile::kAV1Pro;
      break;
    default:
      return std::nullopt;
  }

  // The level parameter value SHALL equal the first level value indicated by
  // seq_level_idx in the Sequence Header. Note: We validate that this field has
  // the required leading zeros above.
  if (values[2] > 31) {
    return std::nullopt;
  }
  result.level = static_cast<uint32_t>(values[2]);

  // The bitDepth parameter value SHALL equal the value of BitDepth variable as
  // defined in [AV1] derived from the Sequence Header. Leading zeros required.
  if (fields[3].size() != 2 ||
      (values[3] != 8 && values[3] != 10 && values[3] != 12)) {
    return std::nullopt;
  }

  if (values.size() <= 4) {
    return result;
  }

  // The monochrome parameter value, represented by a single digit decimal,
  // SHALL equal the value of mono_chrome in the Sequence Header.
  const int monochrome = values[4];
  if (fields[4].size() != 1 || monochrome > 1) {
    return std::nullopt;
  }
  if (monochrome == 1 && result.profile == VideoCodecProfile::kAV1High) {
    return std::nullopt;
  }

  if (values.size() <= 5) {
    return result;
  }

  // The chromaSubsampling parameter value, represented by a three-digit
  // decimal, SHALL have its first digit equal to subsampling_x and its second
  // digit equal to subsampling_y. If both subsampling_x and subsampling_y are
  // set to 1, then the third digit SHALL be equal to chroma_sample_position,
  // otherwise it SHALL be set to 0.
  if (fields[5].size() != 3) {
    return std::nullopt;
  }

  const char subsampling_x = fields[5][0];
  const char subsampling_y = fields[5][1];
  const char chroma_sample_position = fields[5][2];
  if ((subsampling_x < '0' || subsampling_x > '1') ||
      (subsampling_y < '0' || subsampling_y > '1') ||
      (chroma_sample_position < '0' || chroma_sample_position > '3')) {
    return std::nullopt;
  }

  if ((subsampling_x == '0' || subsampling_y == '0') &&
      chroma_sample_position != '0') {
    return std::nullopt;
  }

  // The colorPrimaries, transferCharacteristics, matrixCoefficients and
  // videoFullRangeFlag parameter values SHALL equal the value of matching
  // fields in the Sequence Header, if color_description_present_flag is set to
  // 1, otherwise they SHOULD not be set, defaulting to the values below. The
  // videoFullRangeFlag is represented by a single digit.
  if (values.size() > 6 && (fields[6].size() != 2 || !IsPrimaryID(values[6]))) {
    return std::nullopt;
  }
  if (values.size() > 7 &&
      (fields[7].size() != 2 || !IsTransferID(values[7]))) {
    return std::nullopt;
  }
  if (values.size() > 8 && (fields[8].size() != 2 || !IsMatrixID(values[8]))) {
    return std::nullopt;
  }
  if (values.size() > 9 && (fields[9].size() != 1 || values[9] > 1)) {
    return std::nullopt;
  }
  result.color_space = ColorSpaceOf(base::span(values), 6);
  return result;
}

std::optional<VideoType> ParseAVCCodecId(std::string_view codec_id) {
  // Make sure we have avc1.xxxxxx or avc3.xxxxxx , where xxxxxx are hex digits
  if (!codec_id.starts_with("avc1.") && !codec_id.starts_with("avc3.")) {
    return std::nullopt;
  }
  uint32_t elem = 0;
  if (codec_id.size() != 11 ||
      !base::HexStringToUInt(codec_id.substr(5), &elem)) {
    return std::nullopt;
  }

  const uint8_t level_byte = elem & 0xFF;
  const uint8_t constraints_byte = (elem >> 8) & 0xFF;
  const uint8_t profile_idc = (elem >> 16) & 0xFF;

  // Check that the lower two bits of `constraints_byte` are zero (those are
  // reserved and must be zero according to ISO IEC 14496-10).
  if (constraints_byte & 3) {
    return std::nullopt;
  }

  VideoCodecProfile profile = VideoCodecProfile::kUnknown;
  // profile_idc values for each profile are taken from ISO IEC 14496-10 and
  // https://en.wikipedia.org/wiki/H.264/MPEG-4_AVC#Profiles
  switch (profile_idc) {
    case 66:
      profile = VideoCodecProfile::kH264Baseline;
      break;
    case 77:
      profile = VideoCodecProfile::kH264Main;
      break;
    case 83:
      profile = VideoCodecProfile::kH264ScalableBaseline;
      break;
    case 86:
      profile = VideoCodecProfile::kH264ScalableHigh;
      break;
    case 88:
      profile = VideoCodecProfile::kH264Extended;
      break;
    case 100:
      profile = VideoCodecProfile::kH264High;
      break;
    case 110:
      profile = VideoCodecProfile::kH264High10;
      break;
    case 118:
      profile = VideoCodecProfile::kH264MultiviewHigh;
      break;
    case 122:
      profile = VideoCodecProfile::kH264High422;
      break;
    case 128:
      profile = VideoCodecProfile::kH264StereoHigh;
      break;
    case 244:
      profile = VideoCodecProfile::kH264High444Predictive;
      break;
    default:
      return std::nullopt;
  }

  // Constraint set flags 0 to 2 lower the profile to one that the stream keeps
  // to as well.
  if ((constraints_byte & 0x20) && profile > VideoCodecProfile::kH264Extended) {
    profile = VideoCodecProfile::kH264Extended;
  }
  if ((constraints_byte & 0x40) && profile > VideoCodecProfile::kH264Main) {
    profile = VideoCodecProfile::kH264Main;
  }
  if ((constraints_byte & 0x80) && profile > VideoCodecProfile::kH264Baseline) {
    profile = VideoCodecProfile::kH264Baseline;
  }

  return VideoType{
      .codec = VideoCodec::kH264, .profile = profile, .level = level_byte};
}

// The specification for HEVC codec id strings can be found in ISO IEC 14496-15
// dated 2012 or newer in the Annex E.3
std::optional<VideoType> ParseHEVCCodecId(std::string_view codec_id) {
  if (!codec_id.starts_with("hev1.") && !codec_id.starts_with("hvc1.")) {
    return std::nullopt;
  }

  // HEVC codec id consists of:
  constexpr size_t kMaxHevcCodecIdLength =
      5 +  // 'hev1.' or 'hvc1.' prefix (5 chars)
      4 +  // profile, e.g. '.A12' (max 4 chars)
      9 +  // profile_compatibility, dot + 32-bit hex number (max 9 chars)
      5 +  // tier and level, e.g. '.H120' (max 5 chars)
      18;  // up to 6 constraint bytes, bytes are dot-separated and hex-encoded.
  if (codec_id.size() > kMaxHevcCodecIdLength) {
    return std::nullopt;
  }

  std::vector<std::string_view> elem = base::SplitStringPiece(
      codec_id, ".", base::TRIM_WHITESPACE, base::SPLIT_WANT_ALL);
  if (elem.size() < 4) {
    return std::nullopt;
  }

  // The profile space.
  if (elem[1].starts_with('A') || elem[1].starts_with('B') ||
      elem[1].starts_with('C')) {
    elem[1] = elem[1].substr(1);
  }

  unsigned general_profile_idc = 0;
  if (!base::StringToUint(elem[1], &general_profile_idc) ||
      general_profile_idc > 0x1f) {
    return std::nullopt;
  }

  uint32_t general_profile_compatibility_flags = 0;
  if (!base::HexStringToUInt(elem[2], &general_profile_compatibility_flags)) {
    return std::nullopt;
  }

  // The last of these that a string names, or is compatible with, is its
  // profile, so their order matters: main still picture wins over main, and
  // main over main 10. The specification's sections are, in order, A.3.8,
  // H.11.1.2, A.3.7, I.11.1.1, H.11.1.1, G.11.1.1, A.3.6, A.3.5, A.3.3, A.3.2
  // and A.3.4.
  struct Profile {
    unsigned idc;
    VideoCodecProfile profile;
  };
  static constexpr auto kProfiles = std::to_array<Profile>({
      {11, VideoCodecProfile::kHEVCHighThroughputScreenExtended},
      {10, VideoCodecProfile::kHEVCScalableRext},
      {9, VideoCodecProfile::kHEVCScreenExtended},
      {8, VideoCodecProfile::kHEVC3DMain},
      {7, VideoCodecProfile::kHEVCScalableMain},
      {6, VideoCodecProfile::kHEVCMultiviewMain},
      {5, VideoCodecProfile::kHEVCHighThroughput},
      {4, VideoCodecProfile::kHEVCRext},
      {2, VideoCodecProfile::kHEVCMain10},
      {1, VideoCodecProfile::kHEVCMain},
      {3, VideoCodecProfile::kHEVCMainStillPicture},
  });
  VideoCodecProfile profile = VideoCodecProfile::kUnknown;
  for (const Profile& one : kProfiles) {
    if (general_profile_idc == one.idc ||
        (general_profile_compatibility_flags & (1u << one.idc))) {
      profile = one.profile;
    }
  }
  if (profile == VideoCodecProfile::kUnknown) {
    return std::nullopt;
  }

  // The tier.
  if (!elem[3].starts_with('L') && !elem[3].starts_with('H')) {
    return std::nullopt;
  }
  unsigned general_level_idc = 0;
  if (!base::StringToUint(elem[3].substr(1), &general_level_idc) ||
      general_level_idc > 0xff) {
    return std::nullopt;
  }

  if (elem.size() > 10) {
    return std::nullopt;
  }

  // ISO/IEC 14496-15, section E.3:
  // Each of the 6 bytes of the constraint flags from SPS profile-tier-level
  // syntax, starting from the byte containing the
  // general_progressive_source_flag, each encoded as a hex number, and the
  // encoding of each byte is separated by a period; trailing bytes that are
  // zero may be omitted.
  std::array<uint8_t, 6> constraint_flags = {};
  for (size_t i = 4; i < elem.size(); ++i) {
    unsigned constr_byte = 0;
    if (!base::HexStringToUInt(elem[i], &constr_byte) || constr_byte > 0xFF) {
      return std::nullopt;
    }
    constraint_flags[i - 4] = static_cast<uint8_t>(constr_byte);
  }

  // HEVC spec 7.3.3:
  // For range extension, low 4-bits of constraint_flags[0] contain the max
  // bit constraint flags for 12b/10b/8b, followed by yuv422 chroma sampling
  // constraint flag; constraint_flags[1] contains yuv420 chroma sampling, and
  // monochrome constraint flags.
  if (profile == VideoCodecProfile::kHEVCRext) {
    const uint8_t max_bits_flag = (constraint_flags[0] >> 1) & 0b111;
    const bool max_422_flag = constraint_flags[0] & 0b1;
    const bool max_420_flag = constraint_flags[1] >> 7;
    const bool max_monochrome_flag = (constraint_flags[1] >> 6) & 0b1;

    // Spec Table A.2: 16, 12, 10 and 8 bits.
    if (max_bits_flag != 0b000 && max_bits_flag != 0b100 &&
        max_bits_flag != 0b110 && max_bits_flag != 0b111) {
      return std::nullopt;
    }
    if (max_monochrome_flag && (!max_422_flag || !max_420_flag)) {
      return std::nullopt;
    }
    if (max_420_flag && !max_422_flag) {
      return std::nullopt;
    }
  }

  return VideoType{.codec = VideoCodec::kHEVC,
                   .profile = profile,
                   .level = general_level_idc};
}

std::optional<VideoType> ParseDolbyVisionCodecId(std::string_view codec_id) {
  if (!IsDolbyVisionAVCCodecId(codec_id) &&
      !IsDolbyVisionHEVCCodecId(codec_id) &&
      !IsDolbyVisionAV1CodecId(codec_id)) {
    return std::nullopt;
  }

  constexpr size_t kMaxDvCodecIdLength = 5     // FOURCC string
                                         + 1   // delimiting period
                                         + 2   // profile id as 2 digit string
                                         + 1   // delimiting period
                                         + 2;  // level id as 2 digit string.
  if (codec_id.size() > kMaxDvCodecIdLength) {
    return std::nullopt;
  }

  const std::vector<std::string_view> elem = base::SplitStringPiece(
      codec_id, ".", base::TRIM_WHITESPACE, base::SPLIT_WANT_ALL);
  if (elem.size() != 3) {
    return std::nullopt;
  }

  // Profile string should be two digits.
  unsigned profile_id = 0;
  if (elem[1].size() != 2 || !base::StringToUint(elem[1], &profile_id)) {
    return std::nullopt;
  }

  // Only profiles 0, 5, 7, 8, 9, 10 and 20 are valid. Profile 0 and 9 are
  // encoded based on AVC, profile 5, 7, 8 and 20 are based on HEVC, profile 10
  // is based on AV1.
  switch (profile_id) {
    case 0:
    case 9:
      if (!IsDolbyVisionAVCCodecId(codec_id)) {
        return std::nullopt;
      }
      break;
    case 5:
    case 7:
    case 8:
    case 20:
      if (!IsDolbyVisionHEVCCodecId(codec_id)) {
        return std::nullopt;
      }
      break;
    case 10:
      if (!IsDolbyVisionAV1CodecId(codec_id)) {
        return std::nullopt;
      }
      break;
    default:
      return std::nullopt;
  }

  // Level string should be two digits.
  unsigned level_id = 0;
  if (elem[2].size() != 2 || !base::StringToUint(elem[2], &level_id) ||
      level_id > 13 || level_id < 1) {
    return std::nullopt;
  }
  return VideoType{.codec = VideoCodec::kDolbyVision, .level = level_id};
}

}  // namespace mitto::media
