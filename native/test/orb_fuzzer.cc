// Feeds any bytes to Opaque Response Blocking, as the library holds a Page's
// response of mode no-cors to it: a server's status line and header lines, and
// the first bytes of the body, which ORB sniffs.
//
// The first byte's lowest bit says whether the request is of an empty
// destination, and the next whether a range response came before for the same
// URL. What follows up to the first empty line is the response's head, a
// status line and header lines, and the rest its body, which arrives in pieces
// of the sizes that the second byte gives.

#include "mitto/orb.h"

#include <stddef.h>
#include <stdint.h>

#include <algorithm>
#include <string>
#include <string_view>
#include <tuple>

#include "base/check.h"
#include "base/check_op.h"
#include "base/compiler_specific.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/orb_sniffers.h"
#include "net/base/mime_sniffer.h"
#include "net/http/http_response_headers.h"
#include "net/http/http_util.h"
#include "url/gurl.h"
#include "url/origin.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  if (size < 2) {
    return 0;
  }
  // SAFETY: libFuzzer says `data` holds `size` bytes.
  const std::string input =
      UNSAFE_BUFFERS(std::string(reinterpret_cast<const char*>(data), size));
  const uint8_t flags = static_cast<uint8_t>(input[0]);
  const size_t piece = 1 + static_cast<uint8_t>(input[1]);
  const std::string_view rest = std::string_view(input).substr(2);
  const size_t blank = rest.find("\n\n");
  const std::string_view head = rest.substr(0, blank);
  const std::string_view body = blank == std::string_view::npos
                                    ? std::string_view()
                                    : rest.substr(blank + 2);

  // The sniffers alone, on what a body may start with.
  std::ignore = mitto::network::orb::SniffForHTML(body);
  std::ignore = mitto::network::orb::SniffForXML(body);
  std::ignore = mitto::network::orb::SniffForJSON(body);
  std::ignore = mitto::network::orb::SniffForFetchOnlyResource(body);

  const scoped_refptr<net::HttpResponseHeaders> headers =
      base::MakeRefCounted<net::HttpResponseHeaders>(
          net::HttpUtil::AssembleRawHeaders(head));
  const GURL url("https://other.example/resource");
  mitto::network::orb::PerFactoryState state;
  if (flags & 2) {
    state.insert(url);
  }
  mitto::network::orb::ResponseAnalyzer analyzer(state);
  using Decision = mitto::network::orb::ResponseAnalyzer::Decision;
  Decision decision =
      analyzer.Init(url, url::Origin::Create(GURL("https://page.example/")),
                    /*no_cors=*/true, /*empty_destination=*/(flags & 1) != 0,
                    *headers, mitto::network::orb::ContentLengthOf(*headers));
  // URLLoader::DidRead() sniffs what has come so far, up to
  // net::kMaxBytesToSniff bytes, until a decision.
  const std::string_view sniffable = body.substr(
      0, std::min(body.size(), static_cast<size_t>(net::kMaxBytesToSniff)));
  for (size_t read = 0;
       decision == Decision::kSniffMore && read < sniffable.size();) {
    read = std::min(sniffable.size(), read + piece);
    decision = analyzer.Sniff(sniffable.substr(0, read));
  }
  if (decision == Decision::kSniffMore) {
    decision = analyzer.HandleEndOfSniffableResponseBody();
    CHECK_NE(decision, Decision::kSniffMore);
  }
  if (decision == Decision::kBlock) {
    std::ignore = analyzer.ShouldReportBlockedResponse();
    std::ignore = analyzer.ShouldHandleBlockedResponseAs();
    int64_t content_length = mitto::network::orb::ContentLengthOf(*headers);
    mitto::network::orb::SanitizeBlockedResponseHeaders(*headers,
                                                        content_length);
    CHECK_EQ(content_length, 0);
    size_t iterator = 0;
    std::string name;
    std::string value;
    CHECK(!headers->EnumerateHeaderLines(&iterator, &name, &value));
  }
  return 0;
}
