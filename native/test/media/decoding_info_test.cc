// What decodingInfo() says of a file and of a MediaSource, for a page and for a
// worker. tests/test_page_media_capabilities.py compares a Page's answers with
// Chrome's; the cases here are of the colors and the sizes that those leave
// out, and of GPUs that no computer of theirs has.

#include "mitto/media/decoding_info.h"

#include <stdint.h>

#include <initializer_list>
#include <string>
#include <utility>

#include "mitto/media/platform_decoders.h"
#include "mitto/media/video_codecs.h"
#include "mitto/test/unit_test.h"

namespace mitto::media {

namespace {

constexpr char16_t kAv1[] = u"av01.0.04M.08";
// With the colors of HDR10.
constexpr char16_t kHdr10[] = u"av01.0.04M.10.0.110.09.16.09.0";
constexpr char16_t kHevc[] = u"hvc1.1.6.L93.B0";

// The GPU of a computer that decodes H.264, HEVC and AV1, but no VP9.
PlatformDecoders WithGpu() {
  return {.xhe_aac = true,
          .gpu_profiles = {VideoCodecProfile::kH264Baseline,
                           VideoCodecProfile::kHEVCMain,
                           VideoCodecProfile::kAV1Main}};
}

DecodingQuery VideoQuery(std::u16string mime_type,
                         std::u16string codec,
                         uint32_t width = 1920,
                         uint32_t height = 1080) {
  DecodingQuery query;
  query.video = VideoStream();
  query.video->type = {.mime_type = std::move(mime_type),
                       .codec = std::move(codec)};
  query.video->width = width;
  query.video->height = height;
  return query;
}

DecodingQuery AudioQuery(std::u16string mime_type, std::u16string codec) {
  DecodingQuery query;
  query.audio =
      StreamType{.mime_type = std::move(mime_type), .codec = std::move(codec)};
  return query;
}

bool CanDecodeWith(const DecodingQuery& query,
                   const PlatformDecoders& decoders) {
  std::string console_warning;
  return CanDecode(query, decoders, console_warning);
}

// What the console gets for `query`, which Chrome does not play.
std::string WarningOf(const DecodingQuery& query) {
  std::string console_warning;
  EXPECT_FALSE(CanDecode(query, WithGpu(), console_warning));
  return console_warning;
}

// A digit each for supported, smooth and power efficient.
std::string AnswerTo(const DecodingQuery& query, bool asks_gpu) {
  const CapabilitiesInfo info = GetDecodingInfo(query, WithGpu(), asks_gpu);
  return std::string(info.supported ? "1" : "0") + (info.smooth ? "1" : "0") +
         (info.power_efficient ? "1" : "0");
}

// Whether Chrome plays `codec` as a video of `primaries` and `transfer`, with
// `metadata`.
bool CanDecodeColors(std::u16string codec,
                     int primaries,
                     int transfer,
                     HdrMetadataType metadata = HdrMetadataType::kNone) {
  DecodingQuery query = VideoQuery(u"video/mp4", std::move(codec));
  query.video->color_space.primaries = primaries;
  query.video->color_space.transfer = transfer;
  query.video->hdr_metadata = metadata;
  return CanDecodeWith(query, WithGpu());
}

}  // namespace

TEST(DecodingInfoTest, DecodersOfTheComputer) {
  const DecodingQuery hevc = VideoQuery(u"video/mp4", kHevc);
  EXPECT_TRUE(CanDecodeWith(hevc, WithGpu()));
  EXPECT_FALSE(CanDecodeWith(hevc, PlatformDecoders()));
  const DecodingQuery xhe_aac = AudioQuery(u"audio/mp4", u"mp4a.40.42");
  EXPECT_TRUE(CanDecodeWith(xhe_aac, WithGpu()));
  EXPECT_FALSE(CanDecodeWith(xhe_aac, PlatformDecoders()));
  // Of the two streams, one that does not play is enough.
  DecodingQuery both = VideoQuery(u"video/mp4", kAv1);
  both.audio = xhe_aac.audio;
  EXPECT_TRUE(CanDecodeWith(both, WithGpu()));
  EXPECT_FALSE(CanDecodeWith(both, PlatformDecoders()));
}

TEST(DecodingInfoTest, MediaSource) {
  // A source buffer takes no WAVE and no Ogg.
  for (DecodingQuery query :
       {AudioQuery(u"audio/wav", u"1"), AudioQuery(u"audio/ogg", u"opus")}) {
    EXPECT_TRUE(CanDecodeWith(query, WithGpu()));
    query.is_media_source = true;
    EXPECT_FALSE(CanDecodeWith(query, WithGpu()));
    // And Chrome says nothing of it to the console.
    EXPECT_EQ("", WarningOf(query));
  }
}

TEST(DecodingInfoTest, EncryptedDolbyVision) {
  // Of H.265, of H.264 and of AV1. Only the first two are left to the key
  // system, which the others would not reach.
  for (const auto& [codec, is_left] :
       std::initializer_list<std::pair<const char16_t*, bool>>{
           {u"dvh1.05.06", true},
           {u"dvhe.05.06", true},
           {u"dvav.09.05", false},
           {u"dav1.10.06", false}}) {
    DecodingQuery query = VideoQuery(u"video/mp4", codec);
    EXPECT_FALSE(CanDecodeWith(query, WithGpu()));
    query.is_encrypted = true;
    EXPECT_EQ(is_left, CanDecodeWith(query, WithGpu()));
  }

  // A profile that there is not, a container that does not hold it, and a
  // sound that does not play are still told at once.
  DecodingQuery query = VideoQuery(u"video/mp4", u"dvh1.06.06");
  query.is_encrypted = true;
  EXPECT_EQ("Failed to parse video contentType: video/mp4; codecs=dvh1.06.06",
            WarningOf(query));
  query = VideoQuery(u"video/webm", u"dvh1.05.06");
  query.is_encrypted = true;
  EXPECT_FALSE(CanDecodeWith(query, WithGpu()));
  query = VideoQuery(u"video/mp4", u"dvh1.05.06");
  query.is_encrypted = true;
  query.audio = AudioQuery(u"audio/mp4", u"mp4a.40.42").audio;
  EXPECT_TRUE(CanDecodeWith(query, WithGpu()));
  EXPECT_FALSE(CanDecodeWith(query, PlatformDecoders()));
}

TEST(DecodingInfoTest, ConsoleWarnings) {
  EXPECT_EQ("Failed to parse video contentType: video/webm; codecs=bogus",
            WarningOf(VideoQuery(u"video/webm", u"bogus")));
  EXPECT_EQ("Invalid (ambiguous) video codec string: video/webm; codecs=vp9",
            WarningOf(VideoQuery(u"video/webm", u"vp9")));
  EXPECT_EQ("Failed to parse audio contentType: audio/webm; codecs=vp8",
            WarningOf(AudioQuery(u"audio/webm", u"vp8")));
  EXPECT_EQ("Invalid (ambiguous) audio codec string: audio/mp4; codecs=mp4a.40",
            WarningOf(AudioQuery(u"audio/mp4", u"mp4a.40")));

  // A MediaSource has a parser of MPEG-2 TS, whose type is no video's here.
  DecodingQuery query = VideoQuery(u"video/mp2t", u"avc1.42E01E");
  query.is_media_source = true;
  EXPECT_EQ("Failed to parse video contentType: video/mp2t; codecs=avc1.42E01E",
            WarningOf(query));
}

TEST(DecodingInfoTest, Colors) {
  using Colors = VideoColorSpace;
  // BT.709's, which a string has that says nothing, and no others.
  EXPECT_TRUE(
      CanDecodeColors(kAv1, Colors::kPrimariesBT709, Colors::kTransferBT709));
  EXPECT_FALSE(
      CanDecodeColors(kAv1, Colors::kPrimariesBT2020, Colors::kTransferBT709));
  EXPECT_FALSE(CanDecodeColors(kAv1, Colors::kPrimariesBT709,
                               Colors::kTransferSMPTEST2084));
  EXPECT_TRUE(CanDecodeColors(kHdr10, Colors::kPrimariesBT2020,
                              Colors::kTransferSMPTEST2084));
  EXPECT_FALSE(
      CanDecodeColors(kHdr10, Colors::kPrimariesBT709, Colors::kTransferBT709));
  // One without the other counts for nothing.
  EXPECT_TRUE(
      CanDecodeColors(kAv1, Colors::kPrimariesBT2020, Colors::kUnspecified));
  EXPECT_TRUE(CanDecodeColors(kAv1, Colors::kUnspecified,
                              Colors::kTransferSMPTEST2084));
  // H.264's strings say nothing of colors, so any go.
  EXPECT_TRUE(CanDecodeColors(u"avc1.42E01E", Colors::kPrimariesBT2020,
                              Colors::kTransferAribStdB67));
}

TEST(DecodingInfoTest, HdrMetadata) {
  using Colors = VideoColorSpace;
  // SMPTE ST 2086's goes with the transfer function of SMPTE ST 2084, by the
  // string or by the configuration.
  EXPECT_TRUE(CanDecodeColors(kHdr10, Colors::kUnspecified,
                              Colors::kUnspecified,
                              HdrMetadataType::kSmpteSt2086));
  EXPECT_FALSE(CanDecodeColors(kAv1, Colors::kUnspecified, Colors::kUnspecified,
                               HdrMetadataType::kSmpteSt2086));
  EXPECT_TRUE(CanDecodeColors(u"avc1.42E01E", Colors::kPrimariesBT2020,
                              Colors::kTransferSMPTEST2084,
                              HdrMetadataType::kSmpteSt2086));
  // Chrome plays neither of the dynamic ones.
  for (const HdrMetadataType metadata :
       {HdrMetadataType::kSmpteSt2094_10, HdrMetadataType::kSmpteSt2094_40}) {
    EXPECT_FALSE(CanDecodeColors(kHdr10, Colors::kUnspecified,
                                 Colors::kUnspecified, metadata));
  }
}

TEST(DecodingInfoTest, PowerEfficient) {
  // On the GPU and in software, then a frame that is too small for the GPU.
  const DecodingQuery av1 = VideoQuery(u"video/mp4", kAv1);
  const DecodingQuery vp9 = VideoQuery(u"video/webm", u"vp09.00.10.08");
  const DecodingQuery small = VideoQuery(u"video/mp4", kAv1, 32, 32);
  EXPECT_EQ("111", AnswerTo(av1, /*asks_gpu=*/true));
  EXPECT_EQ("110", AnswerTo(vp9, /*asks_gpu=*/true));
  EXPECT_EQ("110", AnswerTo(small, /*asks_gpu=*/true));
  // A worker has no GPU to ask, and takes all to be efficient.
  for (const DecodingQuery& query : {av1, vp9, small}) {
    EXPECT_EQ("111", AnswerTo(query, /*asks_gpu=*/false));
  }
  EXPECT_TRUE(GetDecodingInfo(av1, WithGpu(), /*asks_gpu=*/true).asks_browser);

  const DecodingQuery opus = AudioQuery(u"audio/webm", u"opus");
  EXPECT_EQ("111", AnswerTo(opus, /*asks_gpu=*/true));
  EXPECT_FALSE(
      GetDecodingInfo(opus, WithGpu(), /*asks_gpu=*/true).asks_browser);
}

TEST(DecodingInfoTest, HevcThatTheGpuLeaves) {
  // No decoder plays this size, and Chrome says smooth all the same.
  const DecodingQuery small = VideoQuery(u"video/mp4", kHevc, 32, 32);
  EXPECT_TRUE(CanDecodeWith(small, WithGpu()));
  EXPECT_EQ("010", AnswerTo(small, /*asks_gpu=*/true));
  EXPECT_EQ("111", AnswerTo(small, /*asks_gpu=*/false));
  EXPECT_EQ("111", AnswerTo(VideoQuery(u"video/mp4", kHevc),
                            /*asks_gpu=*/true));
}

TEST(DecodingInfoTest, EncryptedStreams) {
  // Chrome decrypts a video in software and does not ask the GPU about it, not
  // even for a size of HEVC that the GPU leaves.
  for (DecodingQuery query : {VideoQuery(u"video/mp4", kAv1),
                              VideoQuery(u"video/mp4", kHevc, 32, 32)}) {
    query.is_encrypted = true;
    EXPECT_EQ("110", AnswerTo(query, /*asks_gpu=*/true));
    EXPECT_TRUE(
        GetDecodingInfo(query, WithGpu(), /*asks_gpu=*/true).asks_browser);
  }
  DecodingQuery opus = AudioQuery(u"audio/webm", u"opus");
  opus.is_encrypted = true;
  EXPECT_EQ("111", AnswerTo(opus, /*asks_gpu=*/true));
}

TEST(DecodingInfoTest, SideOfSize) {
  EXPECT_EQ(0, SideOfSize(0));
  EXPECT_EQ(1920, SideOfSize(1920));
  EXPECT_EQ(2147483647, SideOfSize(2147483647u));
  EXPECT_EQ(0, SideOfSize(2147483648u));
  EXPECT_EQ(0, SideOfSize(4294967295u));
}

}  // namespace mitto::media
