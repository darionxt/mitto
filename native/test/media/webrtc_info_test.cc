// What decodingInfo() and encodingInfo() say of a call, where the answer
// follows more than whether there is a codec: the sound beside the video, the
// size and the frame rate. tests/test_page_media_capabilities.py compares a
// Page's answers with Chrome's.

#include "mitto/media/webrtc_info.h"

#include <stdint.h>

#include <optional>
#include <string>

#include "base/strings/stringprintf.h"
#include "mitto/media/decoding_info.h"
#include "mitto/media/platform_decoders.h"
#include "mitto/media/video_codecs.h"
#include "mitto/test/unit_test.h"

namespace mitto::media {

namespace {

WebrtcVideo Video(const std::string& name,
                  uint32_t width = 1280,
                  uint32_t height = 720,
                  double framerate = 30) {
  return {.format = SdpVideoFormat(name, {}),
          .width = width,
          .height = height,
          .framerate = framerate};
}

// A digit each for supported, smooth and power efficient.
std::string Digits(const CapabilitiesInfo& info) {
  return std::string(info.supported ? "1" : "0") + (info.smooth ? "1" : "0") +
         (info.power_efficient ? "1" : "0");
}

CapabilitiesInfo Decoding(const std::optional<std::string>& audio,
                          const std::optional<WebrtcVideo>& video) {
  return GetWebrtcDecodingInfo(audio, video, /*spatial_scalability=*/false,
                               {.gpu_profiles = {VideoCodecProfile::kAV1Main}});
}

CapabilitiesInfo Encoding(const std::optional<std::string>& audio,
                          const std::optional<WebrtcVideo>& video) {
  return GetWebrtcEncodingInfo(audio, video, std::nullopt);
}

}  // namespace

TEST(WebrtcInfoTest, Audio) {
  for (const char* codec : {"opus", "G722", "PCMU", "pcma"}) {
    SCOPED_TRACE(codec);
    EXPECT_EQ("111", Digits(Decoding(codec, std::nullopt)));
    EXPECT_EQ("111", Digits(Encoding(codec, std::nullopt)));
    EXPECT_FALSE(Decoding(codec, std::nullopt).asks_browser);
  }
  for (const char* codec : {"red", "telephone-event", "CN", "aac", ""}) {
    SCOPED_TRACE(codec);
    EXPECT_EQ("000", Digits(Decoding(codec, std::nullopt)));
    EXPECT_EQ("000", Digits(Encoding(codec, std::nullopt)));
  }
}

TEST(WebrtcInfoTest, AudioWithVideo) {
  // The video's answer, unless Chrome does not have the sound's codec.
  EXPECT_EQ("110", Digits(Decoding("opus", Video("VP8"))));
  EXPECT_EQ("110", Digits(Encoding("opus", Video("VP8"))));
  EXPECT_EQ("000", Digits(Decoding("opus", Video("theora"))));
  EXPECT_EQ("000", Digits(Decoding("aac", Video("VP8"))));
  EXPECT_EQ("000", Digits(Encoding("aac", Video("VP8"))));
}

TEST(WebrtcInfoTest, VideoOnTheGpu) {
  EXPECT_EQ("111", Digits(Decoding(std::nullopt, Video("AV1"))));
  EXPECT_FALSE(Decoding(std::nullopt, Video("AV1")).asks_browser);
  EXPECT_EQ("110", Digits(Decoding(std::nullopt, Video("VP8"))));
  EXPECT_TRUE(Decoding(std::nullopt, Video("VP8")).asks_browser);
  // No Machine says what its GPU encodes.
  EXPECT_EQ("110", Digits(Encoding(std::nullopt, Video("AV1"))));
}

TEST(WebrtcInfoTest, SizesAndFrameRates) {
  // Ten frames of 4K are the most that Chrome takes, and 1,000 a second.
  const struct {
    WebrtcVideo video;
    const char* decoding;
    const char* encoding;
  } kCases[] = {
      {Video("VP8", 38400, 2160), "110", "110"},
      {Video("VP8", 38401, 2160), "100", "100"},
      {Video("VP8", 1280, 720, 1000), "110", "110"},
      {Video("VP8", 1280, 720, 1001), "100", "100"},
      {Video("VP8", 1280, 720, 1000.4), "110", "110"},
      {Video("VP8", 1280, 720, 0.4), "100", "100"},
      {Video("VP8", 1280, 720, 1e300), "100", "100"},
      // Chrome asks nothing for a video of no size, and takes it to be smooth.
      {Video("VP8", 0, 720), "110", "110"},
      // A decoder's product of the sides that does not fit counts as none, and
      // an encoder's wraps: to 0 here, and to 65,536 below.
      {Video("VP8", 65536, 65536), "110", "110"},
      {Video("VP8", 65536, 65537), "110", "110"},
      // Then to a number below 0, which is no size of a video.
      {Video("VP8", 65536, 32768), "110", "100"},
  };
  for (const auto& expected : kCases) {
    SCOPED_TRACE(base::StringPrintf("%u x %u, %g", expected.video.width,
                                    expected.video.height,
                                    expected.video.framerate));
    EXPECT_EQ(expected.decoding,
              Digits(Decoding(std::nullopt, expected.video)));
    EXPECT_EQ(expected.encoding,
              Digits(Encoding(std::nullopt, expected.video)));
  }
}

}  // namespace mitto::media
