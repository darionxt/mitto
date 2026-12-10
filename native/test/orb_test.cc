// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Runs the cases of the network service's Opaque Response Blocking tests
// against the library's (native/orb.h):
//
//   orb_test
//
// It prints each check that fails and exits with an error if any does. The
// cases are the upstream tests', as the Engine Release has them, run as their
// test of ORB runs them: whatever the packet that decides, with the three
// range responses that ORB blocks where CORB would not. A small stand-in for
// the checks of GoogleTest that the upstream tests call keeps their text.
//
// Upstream: services/network/public/cpp/orb/orb_impl_unittest.cc
// Upstream: services/network/public/cpp/orb/orb_sniffers_unittest.cc
// Upstream: services/network/public/cpp/orb/orb_mimetypes_unittest.cc

#include "mitto/orb.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include <array>
#include <initializer_list>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "base/no_destructor.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/orb_mimetypes.h"
#include "mitto/orb_sniffers.h"
#include "net/base/mime_sniffer.h"
#include "net/http/http_response_headers.h"
#include "net/http/http_util.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace testing {

// GoogleTest's Message: what a trace or a failed check says.
class Message {
 public:
  template <typename T>
  Message& operator<<(const T& value) {
    stream_ << value;
    return *this;
  }
  std::string str() const { return stream_.str(); }

 private:
  std::ostringstream stream_;
};

}  // namespace testing

namespace mitto::network::orb {
namespace {

int g_checks = 0;
int g_failures = 0;

// What the checks that run now are of.
std::string& TraceText() {
  static base::NoDestructor<std::string> trace;
  return *trace;
}

void Report(const std::string& message) {
  fprintf(stdout, "%s", message.c_str());
}

// The trace of the checks of a scope, as SCOPED_TRACE gives one.
class Trace {
 public:
  explicit Trace(std::string_view name) : old_(std::move(TraceText())) {
    TraceText() = base::StrCat({old_, old_.empty() ? "" : " / ", name});
  }
  explicit Trace(const testing::Message& message) : Trace(message.str()) {}
  ~Trace() { TraceText() = std::move(old_); }

 private:
  std::string old_;
};

// A check, which says what failed as it goes, with what the code wrote to it.
class Expectation {
 public:
  Expectation(bool passed, const char* what, int line)
      : passed_(passed), what_(what), line_(line) {
    ++g_checks;
  }
  ~Expectation() {
    if (!passed_) {
      ++g_failures;
      Report(
          base::StrCat({"FAIL line ", base::NumberToString(line_), " ",
                        TraceText(), ": ", what_, " ", message_.str(), "\n"}));
    }
  }
  template <typename T>
  Expectation& operator<<(const T& value) {
    if (!passed_) {
      message_ << value;
    }
    return *this;
  }

 private:
  const bool passed_;
  const char* const what_;
  const int line_;
  std::ostringstream message_;
};

#define EXPECT_EQ(a, b) Expectation((a) == (b), #a " == " #b, __LINE__)
#define EXPECT_NE(a, b) Expectation((a) != (b), #a " != " #b, __LINE__)
#define EXPECT_LT(a, b) Expectation((a) < (b), #a " < " #b, __LINE__)
#define MITTO_TRACE_NAME2(line) scoped_trace_##line
#define MITTO_TRACE_NAME(line) MITTO_TRACE_NAME2(line)
#define SCOPED_TRACE(message) Trace MITTO_TRACE_NAME(__LINE__)(message)

// CORB's verdict on a given scenario. kAllowBecauseOutOfData occurs when one of
// the sniffers still desires more data but the response has run out, or
// net::kMaxBytesToSniff has been reached.
enum class Verdict {
  kAllow,
  kBlock,
  kAllowBecauseOutOfData,
};

constexpr int kVerdictPacketForHeadersBasedVerdict = -1;
constexpr int kVerdictPacketForInconclusiveSniffing = 99999;

// This struct is used to describe each test case in this file.  It's passed as
// a test parameter to each TEST_P test.
struct TestScenario {
  // Attributes to make test failure messages useful.
  const char* description;
  int source_line;

  // Attributes of the HTTP Request.
  const char* target_url;
  const char* initiator_origin;

  // Attributes of the HTTP response.
  const char* response_headers;
  const char* response_content_type;
  MimeType canonical_mime_type;
  // |packets| specifies the response data which may arrive over the course of
  // several writes.
  std::initializer_list<const char*> packets;

  std::string data() const {
    std::string data;
    for (const char* packet : packets) {
      data += packet;
    }
    return data;
  }

  // Whether the resource should seem sensitive (either through the CORS
  // heuristic or the Cache heuristic). This is used for testing that CORB would
  // have protected the resource, were it requested cross-origin.
  bool resource_is_sensitive;

  // Expected result.
  Verdict verdict;
  // The packet number during which the verdict is decided.
  // kVerdictPacketForHeadersBasedVerdict means that the verdict can be decided
  // before the first packet's data is available. |packets.size()| means that
  // the verdict is decided during the end-of-stream call.
  int verdict_packet;
};

// An HTML response with an HTML comment that's longer than the sniffing
// threshold. We don't sniff past net::kMaxBytesToSniff, so these are not
// protected
const char kHTMLWithTooLongComment[] =
    "<!--.............................................................72 chars"
    "................................................................144 chars"
    "................................................................216 chars"
    "................................................................288 chars"
    "................................................................360 chars"
    "................................................................432 chars"
    "................................................................504 chars"
    "................................................................576 chars"
    "................................................................648 chars"
    "................................................................720 chars"
    "................................................................792 chars"
    "................................................................864 chars"
    "................................................................936 chars"
    "...............................................................1008 chars"
    "...............................................................1080 chars"
    "--><html><head>";

// A set of test cases that verify CrossSiteDocumentResourceHandler correctly
// classifies network responses as allowed or blocked. These TestScenarios are
// passed to the TEST_P tests below as test parameters.
const TestScenario kScenarios[] = {

    // Allowed responses (without sniffing):
    {
        "Allowed: Same-origin XHR to HTML",
        __LINE__,
        "http://www.a.com/resource.html",           // target_url
        "http://www.a.com/",                        // initiator_origin
        "HTTP/1.1 200 OK",                          // response_headers
        "text/html",                                // response_content_type
        MimeType::kHtml,                            // canonical_mime_type
        {"<html><head>this should sniff as HTML"},  // packets
        false,                                      // resource_is_sensitive
        Verdict::kAllow,                            // verdict
        kVerdictPacketForHeadersBasedVerdict,       // verdict_packet
    },
    {
        "Allowed: Same-origin JSON with parser breaker and HTML mime type",
        __LINE__,
        "http://www.a.com/resource.html",  // target_url
        "http://www.a.com/",               // initiator_origin
        "HTTP/1.1 200 OK",                 // response_headers
        "text/html",                       // response_content_type
        MimeType::kHtml,                   // canonical_mime_type
        {")]}',\n[true, true, false, \"user@chromium.org\"]"},  // packets
        false,                                 // resource_is_sensitive
        Verdict::kAllow,                       // verdict
        kVerdictPacketForHeadersBasedVerdict,  // verdict_packet
    },
    {
        "Allowed: Same-origin JSON with parser breaker and JSON mime type",
        __LINE__,
        "http://www.a.com/resource.html",  // target_url
        "http://www.a.com/",               // initiator_origin
        "HTTP/1.1 200 OK",                 // response_headers
        "text/json",                       // response_content_type
        MimeType::kJson,                   // canonical_mime_type
        {")]}'\n[true, true, false, \"user@chromium.org\"]"},  // packets
        false,                                 // resource_is_sensitive
        Verdict::kAllow,                       // verdict
        kVerdictPacketForHeadersBasedVerdict,  // verdict_packet
    },
    {
        "Allowed: Cross-site script without parser breaker",
        __LINE__,
        "http://www.b.com/resource.html",  // target_url
        "http://www.a.com/",               // initiator_origin
        "HTTP/1.1 200 OK",                 // response_headers
        "application/javascript",          // response_content_type
        MimeType::kOthers,                 // canonical_mime_type
        {"var x=3;"},                      // packets
        false,                             // resource_is_sensitive
        Verdict::kAllow,                   // verdict
        0,                                 // verdict_packet
    },
    {
        "Allowed: Cross-site XHR to HTML with CORS for origin",
        __LINE__,
        "http://www.b.com/resource.html",  // target_url
        "http://www.a.com/",               // initiator_origin
        "HTTP/1.1 200 OK\n"
        "Access-Control-Allow-Origin: http://www.a.com/",  // response_headers
        "text/html",                                // response_content_type
        MimeType::kHtml,                            // canonical_mime_type
        {"<html><head>this should sniff as HTML"},  // packets
        true,                                       // resource_is_sensitive
        Verdict::kAllow,                            // verdict
        0,                                          // verdict_packet
    },
    {
        "Allowed: Cross-site XHR to XML with CORS for any",
        __LINE__,
        "http://www.b.com/resource.html",  // target_url
        "http://www.a.com/",               // initiator_origin
        "HTTP/1.1 200 OK\n"
        "Access-Control-Allow-Origin: *",  // response_headers
        "application/rss+xml",             // response_content_type
        MimeType::kXml,                    // canonical_mime_type
        {"<?xml version=\"1.0\" encoding=\"UTF-8\" ?>"},  // packets
        false,                                 // resource_is_sensitive
        Verdict::kAllow,                       // verdict
        kVerdictPacketForHeadersBasedVerdict,  // verdict_packet
    },
    {
        "Allowed: Cross-site XHR to JSON with CORS for null",
        __LINE__,
        "http://www.b.com/resource.html",  // target_url
        "http://www.a.com/",               // initiator_origin
        "HTTP/1.1 200 OK\n"
        "Access-Control-Allow-Origin: null",   // response_headers
        "text/json",                           // response_content_type
        MimeType::kJson,                       // canonical_mime_type
        {"{\"x\" : 3}"},                       // packets
        false,                                 // resource_is_sensitive
        Verdict::kAllow,                       // verdict
        kVerdictPacketForHeadersBasedVerdict,  // verdict_packet
    },
    {
        // This case won't be reached in practice today, because CORB is only
        // used by certain URLLoaderFactories (e.g. in the NetworkService, when
        // handling http(s) URLs) and is not used for ftp://... URLs.
        "Blocked: Cross-site XHR to HTML over FTP",
        __LINE__,
        "ftp://www.b.com/resource.html",            // target_url
        "http://www.a.com/",                        // initiator_origin
        "HTTP/1.1 200 OK",                          // response_headers
        "text/html",                                // response_content_type
        MimeType::kHtml,                            // canonical_mime_type
        {"<html><head>this should sniff as HTML"},  // packets
        false,                                      // resource_is_sensitive
        Verdict::kBlock,                            // verdict
        0,                                          // verdict_packet
    },
    {
        // This case won't be reached in practice today, because CORB is only
        // used by certain URLLoaderFactories (e.g. in the NetworkService, when
        // handling http(s) URLs) and is not used for file://... URLs.
        "Blocked: Cross-site XHR to HTML from file://",
        __LINE__,
        "file:///foo/resource.html",                // target_url
        "http://www.a.com/",                        // initiator_origin
        "HTTP/1.1 200 OK",                          // response_headers
        "text/html",                                // response_content_type
        MimeType::kHtml,                            // canonical_mime_type
        {"<html><head>this should sniff as HTML"},  // packets
        false,                                      // resource_is_sensitive
        Verdict::kBlock,                            // verdict
        0,                                          // verdict_packet
    },
    {
        // Blocked. (Simulating a behavior of a compromised renderer that only
        // pretends to be hosting PDF).
        "Blocked: Cross-site fetch HTML from Flash without CORS",
        __LINE__,
        "http://www.b.com/plugin.html",  // target_url
        "http://www.a.com/",             // initiator_origin
        "HTTP/1.1 200 OK\n"
        "X-Content-Type-Options: nosniff",          // response_headers
        "text/html",                                // response_content_type
        MimeType::kHtml,                            // canonical_mime_type
        {"<html><head>this should sniff as HTML"},  // packets
        false,                                      // resource_is_sensitive
        Verdict::kBlock,                            // verdict
        kVerdictPacketForHeadersBasedVerdict,       // verdict_packet
    },
    {
        "Allowed: Cross-site fetch HTML from NaCl with CORS response",
        __LINE__,
        "http://www.b.com/plugin.html",  // target_url
        "http://www.a.com/",             // initiator_origin
        "HTTP/1.1 200 OK\n"
        "X-Content-Type-Options: nosniff\n"
        "Access-Control-Allow-Origin: http://www.a.com/",  // response_headers
        "text/html",                                // response_content_type
        MimeType::kHtml,                            // canonical_mime_type
        {"<html><head>this should sniff as HTML"},  // first_chunk
        true,                                       // resource_is_sensitive
        Verdict::kAllow,                            // verdict
        kVerdictPacketForHeadersBasedVerdict,       // verdict_packet
    },
    {
        "Allowed: JSON object + CORS with parser-breaker labeled as JavaScript",
        __LINE__,
        "http://www.b.com/resource.html",  // target_url
        "http://www.a.com/",               // initiator_origin
        "HTTP/1.1 200 OK\n"
        "X-Content-Type-Options: nosniff\n"
        "Access-Control-Allow-Origin: *",      // response_headers
        "application/javascript",              // response_content_type
        MimeType::kOthers,                     // canonical_mime_type
        {")]}'\n[true, false]"},               // packets
        false,                                 // resource_is_sensitive
        Verdict::kAllow,                       // verdict
        kVerdictPacketForHeadersBasedVerdict,  // verdict_packet
    },
    {
        "Blocked: JSON object labeled as JavaScript with a no-sniff header",
        __LINE__,
        "http://www.b.com/resource.html",  // target_url
        "http://www.a.com/",               // initiator_origin
        "HTTP/1.1 200 OK\n"
        "X-Content-Type-Options: nosniff",  // response_headers
        "application/javascript",           // response_content_type
        MimeType::kOthers,                  // canonical_mime_type
        {"{ \"key\"", ": true }"},          // packets
        false,                              // resource_is_sensitive
        Verdict::kBlock,                    // verdict
        1,                                  // verdict_packet
    },
    {
        "Allowed: Empty response with PNG mime type",
        __LINE__,
        "http://www.b.com/resource.html",       // target_url
        "http://www.a.com/",                    // initiator_origin
        "HTTP/1.1 200 OK",                      // response_headers
        "image/png",                            // response_content_type
        MimeType::kOthers,                      // canonical_mime_type
        {},                                     // packets
        false,                                  // resource_is_sensitive
        Verdict::kAllowBecauseOutOfData,        // verdict
        kVerdictPacketForInconclusiveSniffing,  // verdict_packet
    },
    {
        "Allowed: Empty response with PNG mime type and nosniff header",
        __LINE__,
        "http://www.b.com/resource.html",  // target_url
        "http://www.a.com/",               // initiator_origin
        "HTTP/1.1 200 OK\n"
        "X-Content-Type-Options: nosniff",      // response_headers
        "image/png",                            // response_content_type
        MimeType::kOthers,                      // canonical_mime_type
        {},                                     // packets
        false,                                  // resource_is_sensitive
        Verdict::kAllowBecauseOutOfData,        // verdict
        kVerdictPacketForInconclusiveSniffing,  // verdict_packet
    },

    // Allowed responses due to sniffing:
    {
        "Allowed: Cross-site script to JSONP labeled as HTML",
        __LINE__,
        "http://www.b.com/resource.html",  // target_url
        "http://www.a.com/",               // initiator_origin
        "HTTP/1.1 200 OK",                 // response_headers
        "text/html",                       // response_content_type
        MimeType::kHtml,                   // canonical_mime_type
        {"foo({\"x\" : 3})"},              // packets
        false,                             // resource_is_sensitive
        Verdict::kAllow,                   // verdict
        0,                                 // verdict_packet
    },
    {
        "Allowed: Cross-site script to JavaScript labeled as text",
        __LINE__,
        "http://www.b.com/resource.html",  // target_url
        "http://www.a.com/",               // initiator_origin
        "HTTP/1.1 200 OK",                 // response_headers
        "text/plain",                      // response_content_type
        MimeType::kPlain,                  // canonical_mime_type
        {"var x = 3;"},                    // packets
        false,                             // resource_is_sensitive
        Verdict::kAllow,                   // verdict
        0,                                 // verdict_packet
    },
    {
        "Allowed: JSON-like JavaScript labeled as text",
        __LINE__,
        "http://www.b.com/resource.html",  // target_url
        "http://www.a.com/",               // initiator_origin
        "HTTP/1.1 200 OK",                 // response_headers
        "text/plain",                      // response_content_type
        MimeType::kPlain,                  // canonical_mime_type
        {"{", "    \n", "var x = 3;\n", "console.log('hello');"},  // packets
        false,            // resource_is_sensitive
        Verdict::kAllow,  // verdict
        2,                // verdict_packet
    },

    {
        "Allowed: JSONP labeled as JSON",
        __LINE__,
        "http://www.b.com/resource.html",  // target_url
        "http://www.a.com/",               // initiator_origin
        "HTTP/1.1 200 OK",                 // response_headers
        "text/json",                       // response_content_type
        MimeType::kJson,                   // canonical_mime_type
        {"invoke({ \"key\": true });"},    // packets
        false,                             // resource_is_sensitive
        Verdict::kAllow,                   // verdict
        0,                                 // verdict_packet
    },
    {
        "Allowed (for now): JSON array literal labeled as text/plain",
        __LINE__,
        "http://www.b.com/resource.html",      // target_url
        "http://www.a.com/",                   // initiator_origin
        "HTTP/1.1 200 OK",                     // response_headers
        "text/plain",                          // response_content_type
        MimeType::kPlain,                      // canonical_mime_type
        {"[1, 2, {}, true, false, \"yay\"]"},  // packets
        false,                                 // resource_is_sensitive
        Verdict::kAllow,                       // verdict
        0,                                     // verdict_packet
    },
    {
        "Allowed: JSON array literal on which a function is called.",
        __LINE__,
        "http://www.b.com/resource.html",  // target_url
        "http://www.a.com/",               // initiator_origin
        "HTTP/1.1 200 OK",                 // response_headers
        "text/plain",                      // response_content_type
        MimeType::kPlain,                  // canonical_mime_type
        {"[1, 2, {}, true, false, \"yay\"]", ".map(x => console.log(x))",
         ".map(x => console.log(x));"},  // packets
        false,                           // resource_is_sensitive
        Verdict::kAllow,                 // verdict
        0,                               // verdict_packet
    },
    {
        "Allowed: Cross-site XHR to nonsense labeled as XML",
        __LINE__,
        "http://www.b.com/resource.html",  // target_url
        "http://www.a.com/",               // initiator_origin
        "HTTP/1.1 200 OK",                 // response_headers
        "application/xml",                 // response_content_type
        MimeType::kXml,                    // canonical_mime_type
        {"Won't sniff as XML"},            // packets
        false,                             // resource_is_sensitive
        Verdict::kAllow,                   // verdict
        0,                                 // verdict_packet
    },
    {
        "Allowed: Cross-site XHR to nonsense labeled as JSON",
        __LINE__,
        "http://www.b.com/resource.html",  // target_url
        "http://www.a.com/",               // initiator_origin
        "HTTP/1.1 200 OK",                 // response_headers
        "text/json",                       // response_content_type
        MimeType::kJson,                   // canonical_mime_type
        {"Won't sniff as JSON"},           // packets
        false,                             // resource_is_sensitive
        Verdict::kAllow,                   // verdict
        0,                                 // verdict_packet
    },
    {
        "Allowed: Cross-site XHR to partial match for <HTML> tag",
        __LINE__,
        "http://www.b.com/resource.html",       // target_url
        "http://www.a.com/",                    // initiator_origin
        "HTTP/1.1 200 OK",                      // response_headers
        "text/html",                            // response_content_type
        MimeType::kHtml,                        // canonical_mime_type
        {"<htm"},                               // packets
        false,                                  // resource_is_sensitive
        Verdict::kAllowBecauseOutOfData,        // verdict
        kVerdictPacketForInconclusiveSniffing,  // verdict_packet
    },
    {
        "Allowed: HTML tag appears only after net::kMaxBytesToSniff",
        __LINE__,
        "http://www.b.com/resource.html",       // target_url
        "http://www.a.com/",                    // initiator_origin
        "HTTP/1.1 200 OK",                      // response_headers
        "text/html",                            // response_content_type
        MimeType::kHtml,                        // canonical_mime_type
        {kHTMLWithTooLongComment},              // packets
        false,                                  // resource_is_sensitive
        Verdict::kAllowBecauseOutOfData,        // verdict
        kVerdictPacketForInconclusiveSniffing,  // verdict_packet
    },
    {
        "Allowed: Empty response with html mime type",
        __LINE__,
        "http://www.b.com/resource.html",       // target_url
        "http://www.a.com/",                    // initiator_origin
        "HTTP/1.1 200 OK",                      // response_headers
        "text/html",                            // response_content_type
        MimeType::kHtml,                        // canonical_mime_type
        {},                                     // packets
        false,                                  // resource_is_sensitive
        Verdict::kAllowBecauseOutOfData,        // verdict
        kVerdictPacketForInconclusiveSniffing,  // verdict_packet
    },
    {
        "Allowed: Same-origin XHR to a filesystem URI",
        __LINE__,
        "filesystem:http://www.a.com/file.html",    // target_url
        "http://www.a.com/",                        // initiator_origin
        "HTTP/1.1 200 OK",                          // response_headers
        "text/html",                                // response_content_type
        MimeType::kHtml,                            // canonical_mime_type
        {"<html><head>this should sniff as HTML"},  // packets
        false,                                      // resource_is_sensitive
        Verdict::kAllow,                            // verdict
        kVerdictPacketForHeadersBasedVerdict,       // verdict_packet
    },
    {
        "Allowed: Same-origin XHR to a blob URI",
        __LINE__,
        "blob:http://www.a.com/guid-goes-here",     // target_url
        "http://www.a.com/",                        // initiator_origin
        "HTTP/1.1 200 OK",                          // response_headers
        "text/html",                                // response_content_type
        MimeType::kHtml,                            // canonical_mime_type
        {"<html><head>this should sniff as HTML"},  // packets
        false,                                      // resource_is_sensitive
        Verdict::kAllow,                            // verdict
        kVerdictPacketForHeadersBasedVerdict,       // verdict_packet
    },

    // Blocked responses (without sniffing):
    {
        "Blocked: Cross-site XHR to nosniff HTML without CORS",
        __LINE__,
        "http://www.b.com/resource.html",  // target_url
        "http://www.a.com/",               // initiator_origin
        "HTTP/1.1 200 OK\n"
        "X-Content-Type-Options: nosniff",          // response_headers
        "text/html",                                // response_content_type
        MimeType::kHtml,                            // canonical_mime_type
        {"<html><head>this should sniff as HTML"},  // packets
        false,                                      // resource_is_sensitive
        Verdict::kBlock,                            // verdict
        kVerdictPacketForHeadersBasedVerdict,       // verdict_packet
    },
    {
        "Blocked: nosniff + Content-Type: text/html; charset=utf-8",
        __LINE__,
        "http://www.b.com/resource.html",  // target_url
        "http://www.a.com/",               // initiator_origin
        "HTTP/1.1 200 OK\n"
        "X-Content-Type-Options: nosniff",          // response_headers
        "text/html; charset=utf-8",                 // response_content_type
        MimeType::kHtml,                            // canonical_mime_type
        {"<html><head>this should sniff as HTML"},  // packets
        false,                                      // resource_is_sensitive
        Verdict::kBlock,                            // verdict
        kVerdictPacketForHeadersBasedVerdict,       // verdict_packet
    },
    {
        "Blocked: Cross-site XHR to nosniff response without CORS",
        __LINE__,
        "http://www.b.com/resource.html",  // target_url
        "http://www.a.com/",               // initiator_origin
        "HTTP/1.1 200 OK\n"
        "X-Content-Type-Options: nosniff",     // response_headers
        "text/html",                           // response_content_type
        MimeType::kHtml,                       // canonical_mime_type
        {"Wouldn't sniff as HTML"},            // packets
        false,                                 // resource_is_sensitive
        Verdict::kBlock,                       // verdict
        kVerdictPacketForHeadersBasedVerdict,  // verdict_packet
    },
    {
        "Blocked: Cross-origin, same-site XHR to nosniff HTML without CORS",
        __LINE__,
        "https://foo.site.com/resource.html",  // target_url
        "https://bar.site.com/",               // initiator_origin
        "HTTP/1.1 200 OK\n"
        "X-Content-Type-Options: nosniff",          // response_headers
        "text/html",                                // response_content_type
        MimeType::kHtml,                            // canonical_mime_type
        {"<html><head>this should sniff as HTML"},  // packets
        false,                                      // resource_is_sensitive
        Verdict::kBlock,                            // verdict
        kVerdictPacketForHeadersBasedVerdict,       // verdict_packet
    },
    {
        "Blocked: Cross-site JSON with parser breaker/html/nosniff",
        __LINE__,
        "http://a.com/resource.html",  // target_url
        "http://c.com/",               // initiator_origin
        "HTTP/1.1 200 OK\n"
        "X-Content-Type-Options: nosniff",  // response_headers
        "text/html",                        // response_content_type
        MimeType::kHtml,                    // canonical_mime_type
        {")]", "}'\n[true, true, false, \"user@chromium.org\"]"},  // packets
        false,                                 // resource_is_sensitive
        Verdict::kBlock,                       // verdict
        kVerdictPacketForHeadersBasedVerdict,  // verdict_packet
    },

    {
        // This scenario is unusual, since there's no difference between
        // a blocked response and a non-blocked response.
        "Blocked(-ish?): Nosniff header + empty response",
        __LINE__,
        "http://www.b.com/resource.html",  // target_url
        "http://www.a.com/",               // initiator_origin
        "HTTP/1.1 200 OK\n"
        "X-Content-Type-Options: nosniff",     // response_headers
        "text/html",                           // response_content_type
        MimeType::kHtml,                       // canonical_mime_type
        {},                                    // packets
        false,                                 // resource_is_sensitive
        Verdict::kBlock,                       // verdict
        kVerdictPacketForHeadersBasedVerdict,  // verdict_packet
    },

    // CORB only applies to `no-cors` responses.
    {
        "Allowed: CORB N/A for CORS requests: Cross-site XHR + same-site CORS",
        // Note that initiator_origin is cross-origin, but same-site in relation
        // to the CORS response (the Access-Control-Allow-Origin header).
        __LINE__,
        "http://www.b.com/resource.html",  // target_url
        "http://foo.example.com/",         // initiator_origin
        "HTTP/1.1 200 OK\n"
        "Access-Control-Allow-Origin: http://example.com",  // response_headers
        "text/html",                                // response_content_type
        MimeType::kHtml,                            // canonical_mime_type
        {"<hTmL><head>this should sniff as HTML"},  // packets
        true,                                       // resource_is_sensitive
        Verdict::kAllow,                            // verdict
        0,                                          // verdict_packet
    },
    {
        "Allowed: CORB N/A for CORS requests: Cross-site XHR with wrong CORS",
        __LINE__,
        "http://www.b.com/resource.html",  // target_url
        "http://www.a.com/",               // initiator_origin
        "HTTP/1.1 200 OK\n"
        "Access-Control-Allow-Origin: http://example.com",  // response_headers
        "text/html",                                // response_content_type
        MimeType::kHtml,                            // canonical_mime_type
        {"<hTmL><head>this should sniff as HTML"},  // packets
        true,                                       // resource_is_sensitive
        Verdict::kAllow,                            // verdict
        0,                                          // verdict_packet
    },
    {
        "Allowed: CORB N/A for CORS requests: JSON parser-breaker + wrong CORS",
        __LINE__,
        "http://www.b.com/resource.html",  // target_url
        "http://www.a.com/",               // initiator_origin
        "HTTP/1.1 200 OK\n"
        "Access-Control-Allow-Origin: http://example.com\n"
        "X-Content-Type-Options: nosniff",  // response_headers
        "application/javascript",           // response_content_type
        MimeType::kOthers,                  // canonical_mime_type
        {")]}'\n[true, false]"},            // packets
        true,                               // resource_is_sensitive
        Verdict::kAllow,                    // verdict
        0,                                  // verdict_packet
    },

    // Blocked responses due to sniffing:
    {
        "Blocked: Cross-site XHR to HTML without CORS",
        __LINE__,
        "http://www.b.com/resource.html",           // target_url
        "http://www.a.com/",                        // initiator_origin
        "HTTP/1.1 200 OK",                          // response_headers
        "text/html",                                // response_content_type
        MimeType::kHtml,                            // canonical_mime_type
        {"<html><head>this should sniff as HTML"},  // packets
        false,                                      // resource_is_sensitive
        Verdict::kBlock,                            // verdict
        0,                                          // verdict_packet
    },
    {
        "Blocked: Cross-site XHR to XML without CORS",
        __LINE__,
        "http://www.b.com/resource.html",  // target_url
        "http://www.a.com/",               // initiator_origin
        "HTTP/1.1 200 OK",                 // response_headers
        "application/xml",                 // response_content_type
        MimeType::kXml,                    // canonical_mime_type
        {"<?xml version=\"1.0\" encoding=\"UTF-8\" ?>"},  // packets
        false,            // resource_is_sensitive
        Verdict::kBlock,  // verdict
        0,                // verdict_packet
    },
    {
        "Blocked: Cross-site XHR to JSON without CORS",
        __LINE__,
        "http://www.b.com/resource.html",  // target_url
        "http://www.a.com/",               // initiator_origin
        "HTTP/1.1 200 OK",                 // response_headers
        "application/json",                // response_content_type
        MimeType::kJson,                   // canonical_mime_type
        {"{\"x\" : 3}"},                   // packets
        false,                             // resource_is_sensitive
        Verdict::kBlock,                   // verdict
        0,                                 // verdict_packet
    },
    {
        "Blocked: slow-arriving JSON labeled as text/plain",
        __LINE__,
        "http://www.b.com/resource.html",             // target_url
        "http://www.a.com/",                          // initiator_origin
        "HTTP/1.1 200 OK",                            // response_headers
        "text/plain",                                 // response_content_type
        MimeType::kPlain,                             // canonical_mime_type
        {"    ", "\t", "{", "\"x\" ", "  ", ": 3}"},  // packets
        false,                                        // resource_is_sensitive
        Verdict::kBlock,                              // verdict
        5,                                            // verdict_packet
    },
    {
        "Blocked: slow-arriving xml labeled as text/plain",
        __LINE__,
        "http://www.b.com/resource.html",              // target_url
        "http://www.a.com/",                           // initiator_origin
        "HTTP/1.1 200 OK",                             // response_headers
        "text/plain",                                  // response_content_type
        MimeType::kPlain,                              // canonical_mime_type
        {"    ", "\t", "<", "?", "x", "m", "l", ">"},  // packets
        false,                                         // resource_is_sensitive
        Verdict::kBlock,                               // verdict
        6,                                             // verdict_packet
    },
    {
        "Blocked: slow-arriving html labeled as text/plain",
        __LINE__,
        "http://www.b.com/resource.html",  // target_url
        "http://www.a.com/",               // initiator_origin
        "HTTP/1.1 200 OK",                 // response_headers
        "text/plain",                      // response_content_type
        MimeType::kPlain,                  // canonical_mime_type
        {"    <!--", "\t -", "-", "->", "\n", "<", "s", "c", "r", "i", "p",
         "t"},            // packets
        false,            // resource_is_sensitive
        Verdict::kBlock,  // verdict
        11,               // verdict_packet
    },
    {
        "Blocked: slow-arriving html with commented-out xml tag",
        __LINE__,
        "http://www.b.com/resource.html",  // target_url
        "http://www.a.com/",               // initiator_origin
        "HTTP/1.1 200 OK",                 // response_headers
        "text/plain",                      // response_content_type
        MimeType::kPlain,                  // canonical_mime_type
        {"    <!--", " <?xml ", "-->\n", "<", "h", "e", "a", "d"},  // packets
        false,            // resource_is_sensitive
        Verdict::kBlock,  // verdict
        7,                // verdict_packet
    },
    {
        "Blocked: Cross-site XHR to HTML labeled as text without CORS",
        __LINE__,
        "http://www.b.com/resource.html",           // target_url
        "http://www.a.com/",                        // initiator_origin
        "HTTP/1.1 200 OK",                          // response_headers
        "text/plain",                               // response_content_type
        MimeType::kPlain,                           // canonical_mime_type
        {"<html><head>this should sniff as HTML"},  // packets
        false,                                      // resource_is_sensitive
        Verdict::kBlock,                            // verdict
        0,                                          // verdict_packet
    },
    {
        "Blocked: Cross-site <script> inclusion of HTML w/ DTD without CORS",
        __LINE__,
        "http://www.b.com/resource.html",  // target_url
        "http://www.a.com/",               // initiator_origin
        "HTTP/1.1 200 OK",                 // response_headers
        "text/html",                       // response_content_type
        MimeType::kHtml,                   // canonical_mime_type
        {"<!doc", "type html><html itemscope=\"\" ",
         "itemtype=\"http://schema.org/SearchResultsPage\" ",
         "lang=\"en\"><head>"},  // packets
        false,                   // resource_is_sensitive
        Verdict::kBlock,         // verdict
        1,                       // verdict_packet
    },
    {
        "Blocked: Cross-site fetch HTML from NaCl without CORS response",
        __LINE__,
        "http://www.b.com/plugin.html",             // target_url
        "http://www.a.com/",                        // initiator_origin
        "HTTP/1.1 200 OK",                          // response_headers
        "text/html",                                // response_content_type
        MimeType::kHtml,                            // canonical_mime_type
        {"<html><head>this should sniff as HTML"},  // first_chunk
        false,                                      // resource_is_sensitive
        Verdict::kBlock,                            // verdict
        0,                                          // verdict_packet
    },
    {
        "Blocked: Cross-site JSON with parser breaker and JSON mime type",
        __LINE__,
        "http://a.com/resource.html",  // target_url
        "http://c.com/",               // initiator_origin
        "HTTP/1.1 200 OK",             // response_headers
        "text/json",                   // response_content_type
        MimeType::kJson,               // canonical_mime_type
        {")]", "}'\n[true, true, false, \"user@chromium.org\"]"},  // packets
        false,            // resource_is_sensitive
        Verdict::kBlock,  // verdict
        1,                // verdict_packet
    },
    {
        "Blocked: Cross-site JSON with parser breaker/nosniff/other mime type",
        __LINE__,
        "http://a.com/resource.html",  // target_url
        "http://c.com/",               // initiator_origin
        "HTTP/1.1 200 OK\n"
        "X-Content-Type-Options: nosniff",  // response_headers
        "application/octet-stream",         // response_content_type
        MimeType::kOthers,                  // canonical_mime_type
        {")]", "}'\n[true, true, false, \"user@chromium.org\"]"},  // packets
        false,            // resource_is_sensitive
        Verdict::kBlock,  // verdict
        1,                // verdict_packet
    },
    {
        "Blocked: Cross-site JSON with parser breaker and other mime type",
        __LINE__,
        "http://a.com/resource.html",  // target_url
        "http://c.com/",               // initiator_origin
        "HTTP/1.1 200 OK",             // response_headers
        "application/javascript",      // response_content_type
        MimeType::kOthers,             // canonical_mime_type
        {"for(;;)", ";[true, true, false, \"user@chromium.org\"]"},  // packets
        false,            // resource_is_sensitive
        Verdict::kBlock,  // verdict
        1,                // verdict_packet
    },
    {
        // Test based on wpt/.../corb/.../css-with-json-parser-breaker.css
        "Blocked: Cross-site CSS with parser breaker and text/css mime type",
        __LINE__,
        "http://a.com/resource.css",           // target_url
        "http://c.com/",                       // initiator_origin
        "HTTP/1.1 200 OK",                     // response_headers
        "text/css",                            // response_content_type
        MimeType::kOthers,                     // canonical_mime_type
        {R"()]}'
            {}
            #header { color: red; } )"},       // packets
        false,                                 // resource_is_sensitive
        Verdict::kAllow,                       // verdict
        kVerdictPacketForHeadersBasedVerdict,  // verdict_packet
    },
    {
        // Test based on http/tests/security/resources/xorigincss1.css
        "Blocked: Cross-site HTML/CSS polyglot with text/css mime type",
        __LINE__,
        "http://a.com/resource.css",           // target_url
        "http://c.com/",                       // initiator_origin
        "HTTP/1.1 200 OK",                     // response_headers
        "text/css",                            // response_content_type
        MimeType::kOthers,                     // canonical_mime_type
        {R"(  <html>{}\n"
              .id3 {
                background-color: yellow;
              }
              </html> )"},                     // packets
        false,                                 // resource_is_sensitive
        Verdict::kAllow,                       // verdict
        kVerdictPacketForHeadersBasedVerdict,  // verdict_packet
    },
    {
        "Blocked: Cross-site XHR to a filesystem URI",
        __LINE__,
        "filesystem:http://www.b.com/file.html",    // target_url
        "http://www.a.com/",                        // initiator_origin
        "HTTP/1.1 200 OK",                          // response_headers
        "text/html",                                // response_content_type
        MimeType::kHtml,                            // canonical_mime_type
        {"<html><head>this should sniff as HTML"},  // packets
        false,                                      // resource_is_sensitive
        Verdict::kBlock,                            // verdict
        0,                                          // verdict_packet
    },
    {
        "Blocked: Cross-site XHR to a blob URI",
        __LINE__,
        "blob:http://www.b.com/guid-goes-here",     // target_url
        "http://www.a.com/",                        // initiator_origin
        "HTTP/1.1 200 OK",                          // response_headers
        "text/html",                                // response_content_type
        MimeType::kHtml,                            // canonical_mime_type
        {"<html><head>this should sniff as HTML"},  // packets
        false,                                      // resource_is_sensitive
        Verdict::kBlock,                            // verdict
        0,                                          // verdict_packet
    },
    // Range response. The product code doesn't currently look at the exact
    // range specified, so we can get away with testing with arbitrary/random
    // values.
    {
        "Blocked-by-ORB: Javascript 206",
        __LINE__,
        "http://www.b.com/script.js",  // target_url
        "http://www.a.com/",           // initiator_origin
        "HTTP/1.1 206 OK\n"
        "Content-Range: bytes 200-1000/67589",  // response_headers
        "application/javascript",               // response_content_type
        MimeType::kOthers,                      // canonical_mime_type
        {"x = 1;"},                             // packets
        false,                                  // resource_is_sensitive
        Verdict::kAllow,                        // verdict
        kVerdictPacketForHeadersBasedVerdict,   // verdict_packet
    },
    {
        // Here the resources is allowed cross-origin from b.com to a.com
        // because of the CORS header. However CORB still blocks c.com from
        // accessing it (so the protection decision should be kBlock).
        "Allowed: text/html 206 media with CORS",
        __LINE__,
        "http://www.b.com/movie.html",  // target_url
        "http://www.a.com/",            // initiator_origin
        "HTTP/1.1 206 OK\n"
        "Content-Range: bytes 200-1000/67589\n"
        "Access-Control-Allow-Origin: http://www.a.com/",  // response_headers
        "text/html",                             // response_content_type
        MimeType::kHtml,                         // canonical_mime_type
        {"simulated *middle*-of-html content"},  // packets
        true,                                    // resource_is_sensitive
        Verdict::kAllow,                         // verdict
        kVerdictPacketForHeadersBasedVerdict,    // verdict_packet
    },
    {
        "Blocked-by-ORB: text/plain 206 media",
        __LINE__,
        "http://www.b.com/movie.txt",  // target_url
        "http://www.a.com/",           // initiator_origin
        "HTTP/1.1 206 OK\n"
        "Content-Range: bytes 200-1000/67589",  // response_headers
        "text/plain",                           // response_content_type
        MimeType::kPlain,                       // canonical_mime_type
        {"movie content"},                      // packets
        false,                                  // resource_is_sensitive
        Verdict::kAllow,                        // verdict
        kVerdictPacketForHeadersBasedVerdict,   // verdict_packet
    },
    {
        "Blocked: text/html 206 media",
        __LINE__,
        "http://www.b.com/movie.html",  // target_url
        "http://www.a.com/",            // initiator_origin
        "HTTP/1.1 206 OK\n"
        "Content-Range: bytes 200-1000/67589",   // response_headers
        "text/html",                             // response_content_type
        MimeType::kHtml,                         // canonical_mime_type
        {"these middle bytes are unsniffable"},  // packets
        false,                                   // resource_is_sensitive
        Verdict::kBlock,                         // verdict
        kVerdictPacketForHeadersBasedVerdict,    // verdict_packet
    },
    {
        "Blocked-by-ORB: application/octet-stream 206 (middle)",
        __LINE__,
        "http://www.b.com/movie.html",  // target_url
        "http://www.a.com/",            // initiator_origin
        "HTTP/1.1 206 OK\n"
        "Content-Range: bytes 200-1000/67589",   // response_headers
        "application/octet-stream",              // response_content_type
        MimeType::kOthers,                       // canonical_mime_type
        {"these middle bytes are unsniffable"},  // packets
        false,                                   // resource_is_sensitive
        Verdict::kAllow,                         // verdict
        kVerdictPacketForHeadersBasedVerdict,    // verdict_packet
    },
    {
        "Allowed: application/octet-stream 206 media - beginning of video",
        __LINE__,
        "http://www.b.com/movie.mp4",  // target_url
        "http://www.a.com/",           // initiator_origin
        "HTTP/1.1 206 OK\n"
        "Content-Range: bytes 0-800/67589",  // response_headers
        "application/octet-stream",          // response_content_type
        MimeType::kOthers,                   // canonical_mime_type
        // Body of test response is based on:
        // 1) net/base/mime_sniffer.cc
        // 2) https://mimesniff.spec.whatwg.org/#signature-for-mp4
        {"....ftypmp4...."},                   // packets
        false,                                 // resource_is_sensitive
        Verdict::kAllow,                       // verdict
        kVerdictPacketForHeadersBasedVerdict,  // verdict_packet
    },
    {
        "Allowed: video/mp4 206 media - beginning of resource",
        __LINE__,
        "http://www.b.com/movie.mp4",  // target_url
        "http://www.a.com/",           // initiator_origin
        "HTTP/1.1 206 OK\n"
        "Content-Range: bytes 0-800/67589",  // response_headers
        "video/mp4",                         // response_content_type
        MimeType::kOthers,                   // canonical_mime_type
        // Body of test response is based on:
        // 1) net/base/mime_sniffer.cc
        // 2) https://mimesniff.spec.whatwg.org/#signature-for-mp4
        {"MIME type means this doesn't have to sniff as video"},  // packets
        false,                                 // resource_is_sensitive
        Verdict::kAllow,                       // verdict
        kVerdictPacketForHeadersBasedVerdict,  // verdict_packet
    },
    {
        "Allowed: video/mp4 206 media - middle of resource",
        __LINE__,
        "http://www.b.com/movie.mp4",  // target_url
        "http://www.a.com/",           // initiator_origin
        "HTTP/1.1 206 OK\n"
        "Content-Range: bytes 200-1000/67589",   // response_headers
        "video/mp4",                             // response_content_type
        MimeType::kOthers,                       // canonical_mime_type
        {"these middle bytes are unsniffable"},  // packets
        false,                                   // resource_is_sensitive
        Verdict::kAllow,                         // verdict
        kVerdictPacketForHeadersBasedVerdict,    // verdict_packet
    },
    // Responses with no data.
    {
        "Allowed: same-origin 204 response with no data",
        __LINE__,
        "http://a.com/resource.html",              // target_url
        "http://a.com/",                           // initiator_origin
        "HTTP/1.1 204 NO CONTENT",                 // response_headers
        "text/html",                               // response_content_type
        MimeType::kHtml,                           // canonical_mime_type
        {/* empty body doesn't sniff as html */},  // packets
        false,                                     // resource_is_sensitive
        Verdict::kAllow,                           // verdict
        kVerdictPacketForHeadersBasedVerdict,      // verdict_packet
    },
    {
        "Allowed after sniffing: cross-site 204 response with no data",
        __LINE__,
        "http://a.com/resource.html",              // target_url
        "http://b.com/",                           // initiator_origin
        "HTTP/1.1 204 NO CONTENT",                 // response_headers
        "text/html",                               // response_content_type
        MimeType::kHtml,                           // canonical_mime_type
        {/* empty body doesn't sniff as html */},  // packets
        false,                                     // resource_is_sensitive
        Verdict::kAllowBecauseOutOfData,           // verdict
        kVerdictPacketForInconclusiveSniffing,     // verdict_packet
    },

    // Testing the CORB protection logging.
    {
        "Not Sensitive: script without CORS or Cache heuristic",
        __LINE__,
        "http://www.a.com/resource.js",  // target_url
        "http://www.a.com/",             // initiator_origin
        "HTTP/1.1 200 OK\n"
        "Vary: Origin",                        // response_headers
        "application/javascript",              // response_content_type
        MimeType::kOthers,                     // canonical_mime_type
        {"var x=3;"},                          // packets
        false,                                 // resource_is_sensitive
        Verdict::kAllow,                       // verdict
        kVerdictPacketForHeadersBasedVerdict,  // verdict_packet
    },
    {
        "Not Sensitive: vary user-agent is present and should be ignored",
        __LINE__,
        "http://www.a.com/resource.js",  // target_url
        "http://www.a.com/",             // initiator_origin
        "HTTP/1.1 200 OK\n"
        "Vary: Origin, User-Agent",            // response_headers
        "application/javascript",              // response_content_type
        MimeType::kOthers,                     // canonical_mime_type
        {"var x=3;"},                          // packets
        false,                                 // resource_is_sensitive
        Verdict::kAllow,                       // verdict
        kVerdictPacketForHeadersBasedVerdict,  // verdict_packet
    },
    {
        "Not Sensitive: cache-control no-store should be ignored",
        __LINE__,
        "http://www.a.com/resource.js",  // target_url
        "http://www.a.com/",             // initiator_origin
        "HTTP/1.1 200 OK\n"
        "Vary: Origin\n"
        "Cache-Control: No-Store",             // response_headers
        "application/javascript",              // response_content_type
        MimeType::kOthers,                     // canonical_mime_type
        {"var x=3;"},                          // packets
        false,                                 // resource_is_sensitive
        Verdict::kAllow,                       // verdict
        kVerdictPacketForHeadersBasedVerdict,  // verdict_packet
    },
    // Responses with the Access-Control-Allow-Origin header value other than *.
    {
        "Sensitive, Allowed: script with CORS heuristic and range header",
        __LINE__,
        "http://www.a.com/resource.js",  // target_url
        "http://www.a.com/",             // initiator_origin
        "HTTP/1.1 206 OK\n"
        "Vary: Origin\n"
        "Access-Control-Allow-Origin: http://www.a.com/\n"
        "Content-Range: bytes 200-1000/67589",  // response_headers
        "application/javascript",               // response_content_type
        MimeType::kOthers,                      // canonical_mime_type
        {"var x=3;"},                           // packets
        true,                                   // resource_is_sensitive
        Verdict::kAllow,                        // verdict
        kVerdictPacketForHeadersBasedVerdict,   // verdict_packet
    },
    {
        "Sensitive, Blocked: html with CORS heuristic and no sniff",
        __LINE__,
        "http://www.a.com/resource.html",  // target_url
        "http://www.a.com/",               // initiator_origin
        "HTTP/1.1 200 OK\n"
        "Vary: Origin\n"
        "X-Content-Type-Options: nosniff\n"
        "Access-Control-Allow-Origin: http://www.a.com/",  // response_headers
        "text/html",                                // response_content_type
        MimeType::kHtml,                            // canonical_mime_type
        {"<html><head>this should sniff as HTML"},  // packets
        true,                                       // resource_is_sensitive
        Verdict::kAllow,                            // verdict
        kVerdictPacketForHeadersBasedVerdict,       // verdict_packet
    },
    {
        "Sensitive, Blocked after sniffing: html with CORS heuristic",
        __LINE__,
        "http://www.a.com/resource.html",  // target_url
        "http://www.a.com/",               // initiator_origin
        "HTTP/1.1 200 OK\n"
        "Vary: Origin\n"
        "Access-Control-Allow-Origin: http://www.a.com/",  // response_headers
        "text/html",                                // response_content_type
        MimeType::kHtml,                            // canonical_mime_type
        {"<html><head>this should sniff as HTML"},  // packets
        true,                                       // resource_is_sensitive
        Verdict::kAllow,                            // verdict
        0,                                          // verdict_packet
    },
    {
        "Sensitive, Allowed after sniffing: javascript with CORS heuristic",
        __LINE__,
        "http://www.a.com/resource.html",  // target_url
        "http://www.a.com/",               // initiator_origin
        "HTTP/1.1 200 OK\n"
        "Vary: Origin\n"
        "Access-Control-Allow-Origin: http://www.a.com/",  // response_headers
        "application/javascript",  // response_content_type
        MimeType::kOthers,         // canonical_mime_type
        {"var x=3;"},              // packets
        true,                      // resource_is_sensitive
        Verdict::kAllow,           // verdict
        0,                         // verdict_packet
    },
    {
        "Sensitive slow-arriving JSON with CORS heurisitic. Only needs "
        "sniffing for the CORP protection statistics.",
        __LINE__,
        "http://www.a.com/resource.html",  // target_url
        "http://www.a.com/",               // initiator_origin
        "HTTP/1.1 200 OK\n"
        "Access-Control-Allow-Origin: http://www.a.com/",  // response_headers
        "text/json",                                  // response_content_type
        MimeType::kJson,                              // canonical_mime_type
        {"    ", "\t", "{", "\"x\" ", "  ", ": 3}"},  // packets
        true,                                         // resource_is_sensitive
        Verdict::kAllow,                              // verdict
        5,                                            // verdict_packet
    },

    // Responses with Vary: Origin and Cache-Control: Private headers.
    {
        "Sensitive, Allowed: script with cache heuristic and range header",
        __LINE__,
        "http://www.a.com/resource.js",  // target_url
        "http://www.a.com/",             // initiator_origin
        "HTTP/1.1 206 OK\n"
        "Vary: Origin\n"
        "Cache-Control: Private\n"
        "Content-Range: bytes 200-1000/67589",  // response_headers
        "application/javascript",               // response_content_type
        MimeType::kOthers,                      // canonical_mime_type
        {"var x=3;"},                           // packets
        true,                                   // resource_is_sensitive
        Verdict::kAllow,                        // verdict
        kVerdictPacketForHeadersBasedVerdict,   // verdict_packet
    },
    {
        "Sensitive, Allowed: script with cache heuristic and range "
        "header. Has vary user agent + cache no store which should not "
        "confuse the cache heuristic.",
        __LINE__,
        "http://www.a.com/resource.js",  // target_url
        "http://www.a.com/",             // initiator_origin
        "HTTP/1.1 206 OK\n"
        "Vary: Origin, User-Agent\n"
        "Cache-Control: Private, No-Store\n"
        "Content-Range: bytes 200-1000/67589",  // response_headers
        "application/javascript",               // response_content_type
        MimeType::kOthers,                      // canonical_mime_type
        {"var x=3;"},                           // packets
        true,                                   // resource_is_sensitive
        Verdict::kAllow,                        // verdict
        kVerdictPacketForHeadersBasedVerdict,   // verdict_packet
    },
    {
        "Sensitive, Blocked: html with cache heuristic and no sniff",
        __LINE__,
        "http://www.a.com/resource.html",  // target_url
        "http://www.a.com/",               // initiator_origin
        "HTTP/1.1 200 OK\n"
        "X-Content-Type-Options: nosniff\n"
        "Vary: Origin\n"
        "Cache-Control: Private",                   // response_headers
        "text/html",                                // response_content_type
        MimeType::kHtml,                            // canonical_mime_type
        {"<html><head>this should sniff as HTML"},  // packets
        true,                                       // resource_is_sensitive
        Verdict::kAllow,                            // verdict
        kVerdictPacketForHeadersBasedVerdict,       // verdict_packet
    },
    {
        "Sensitive, Blocked after sniffing: html with cache heuristic",
        __LINE__,
        "http://www.a.com/resource.html",  // target_url
        "http://www.a.com/",               // initiator_origin
        "HTTP/1.1 200 OK\n"
        "Vary: Origin\n"
        "Cache-Control: Private",                   // response_headers
        "text/html",                                // response_content_type
        MimeType::kHtml,                            // canonical_mime_type
        {"<html><head>this should sniff as HTML"},  // packets
        true,                                       // resource_is_sensitive
        Verdict::kAllow,                            // verdict
        0,                                          // verdict_packet
    },
    {
        "Sensitive, Allowed after sniffing: javascript with cache heuristic",
        __LINE__,
        "http://www.a.com/resource.html",  // target_url
        "http://www.a.com/",               // initiator_origin
        "HTTP/1.1 200 OK\n"
        "Vary: Origin\n"
        "Cache-Control: Private",  // response_headers
        "application/javascript",  // response_content_type
        MimeType::kOthers,         // canonical_mime_type
        {"var x=3;"},              // packets
        true,                      // resource_is_sensitive
        Verdict::kAllow,           // verdict
        0,                         // verdict_packet
    },
    {
        "Sensitive slow-arriving JSON with cache heurisitic. Only needs "
        "sniffing for the CORP protection statistics.",
        __LINE__,
        "http://www.a.com/resource.html",  // target_url
        "http://www.a.com/",               // initiator_origin
        "HTTP/1.1 200 OK\n"
        "Vary: Origin\n"
        "Cache-Control: Private",                     // response_headers
        "text/json",                                  // response_content_type
        MimeType::kJson,                              // canonical_mime_type
        {"    ", "\t", "{", "\"x\" ", "  ", ": 3}"},  // packets
        true,                                         // resource_is_sensitive
        Verdict::kAllow,                              // verdict
        5,                                            // verdict_packet
    },

    // The next two tests together ensure that when CORB blocks and strips the
    // cache/vary headers from a sensitive response the CORB protection logging
    // still correctly identifies the response as sensitive and reports it.
    //
    // In this first test, the protection logging reports immediately (without
    // sniffing). So we can (somewhat) safely assume the response is being
    // correctly reported as sensitive. Thus this test ensures the testing
    // infrastructure itself is also correctly idenitfying the response as
    // sensitive.
    {
        "Sensitive cache heuristic, both CORB and the protection stats block",
        __LINE__,
        "http://www.a.com/resource.html",  // target_url
        "http://www.b.com/",               // initiator_origin
        "HTTP/1.1 200 OK\n"
        "X-Content-Type-Options: nosniff\n"
        "Vary: Origin\n"
        "Cache-Control: Private",                   // response_headers
        "text/html",                                // response_content_type
        MimeType::kHtml,                            // canonical_mime_type
        {"<html><head>this should sniff as HTML"},  // packets
        true,                                       // resource_is_sensitive
        Verdict::kBlock,                            // verdict
        kVerdictPacketForHeadersBasedVerdict,       // verdict_packet
    },
    // Here the protection logging only reports after sniffing. Despite this,
    // the resource should still be identified as sensitive.
    {
        "Sensitive cache heuristic, both CORB and the protection stats block",
        __LINE__,
        "http://www.a.com/resource.html",  // target_url
        "http://www.b.com/",               // initiator_origin
        "HTTP/1.1 200 OK\n"
        "Vary: Origin\n"
        "Cache-Control: Private",                   // response_headers
        "text/html",                                // response_content_type
        MimeType::kHtml,                            // canonical_mime_type
        {"<html><head>this should sniff as HTML"},  // packets
        true,                                       // resource_is_sensitive
        Verdict::kBlock,                            // verdict
        0,                                          // verdict_packet
    },

    // A test that makes sure we don't double log the CORB protection stats.
    // Because the request is cross-origin + same-site and has a same-site CORP
    // header, CORB needs to sniff. However CORB protection logging makes the
    // request cross-site and so needs no sniffing. We don't want the protection
    // logging to be triggered a second time after the sniffing.
    {
        "Sensitive, CORB and CORB protection stats need sniffing",
        __LINE__,
        "http://www.a.com/resource.html",  // target_url
        "http://www.foo.a.com/",           // initiator_origin
        "HTTP/1.1 200 OK\n"
        "Cross-Origin-Resource-Policy: same-site\n"
        "Vary: Origin\n"
        "Cache-Control: Private",                   // response_headers
        "text/html",                                // response_content_type
        MimeType::kHtml,                            // canonical_mime_type
        {"<html><head>this should sniff as HTML"},  // packets
        true,                                       // resource_is_sensitive
        Verdict::kBlock,                            // verdict
        0,                                          // verdict_packet
    },

    // Response with an unknown MIME type.
    {
        "Sensitive, Allowed: unknown MIME type with CORS heuristic and range "
        "header",
        __LINE__,
        "http://www.a.com/resource.js",  // target_url
        "http://www.a.com/",             // initiator_origin
        "HTTP/1.1 206 OK\n"
        "Vary: Origin\n"
        "Content-Range: bytes 200-1000/67589\n"
        "Access-Control-Allow-Origin: http://www.a.com/",  // response_headers
        "unknown/mime_type",                   // response_content_type
        MimeType::kOthers,                     // canonical_mime_type
        {"var x=3;"},                          // packets
        true,                                  // resource_is_sensitive
        Verdict::kAllow,                       // verdict
        kVerdictPacketForHeadersBasedVerdict,  // verdict_packet
    },

    // Responses with the accept-ranges header.
    {
        "Sensitive response with an accept-ranges header.",
        __LINE__,
        "http://www.a.com/resource.html",  // target_url
        "http://www.a.com/",               // initiator_origin
        "HTTP/1.1 200 OK\n"
        "Accept-Ranges: bytes\n"
        "Access-Control-Allow-Origin: http://www.a.com/",  // response_headers
        "text/html",                                // response_content_type
        MimeType::kHtml,                            // canonical_mime_type
        {"<html><head>this should sniff as HTML"},  // packets
        true,                                       // resource_is_sensitive
        Verdict::kAllow,                            // verdict
        0,                                          // verdict_packet
    },
    {
        "Sensitive response with an accept-ranges header but value |none|.",
        __LINE__,
        "http://www.a.com/resource.html",  // target_url
        "http://www.a.com/",               // initiator_origin
        "HTTP/1.1 200 OK\n"
        "Accept-Ranges: none\n"
        "Access-Control-Allow-Origin: http://www.a.com/",  // response_headers
        "text/html",                                // response_content_type
        MimeType::kHtml,                            // canonical_mime_type
        {"<html><head>this should sniff as HTML"},  // packets
        true,                                       // resource_is_sensitive
        Verdict::kAllow,                            // verdict
        0,                                          // verdict_packet
    },
    {
        "Non-sensitive response with an accept-ranges header.",
        __LINE__,
        "http://www.a.com/resource.html",  // target_url
        "http://www.a.com/",               // initiator_origin
        "HTTP/1.1 200 OK\n"
        "Accept-Ranges: bytes",                     // response_headers
        "text/html",                                // response_content_type
        MimeType::kHtml,                            // canonical_mime_type
        {"<html><head>this should sniff as HTML"},  // packets
        false,                                      // resource_is_sensitive
        Verdict::kAllow,                            // verdict
        kVerdictPacketForHeadersBasedVerdict,       // verdict_packet
    },
    // Sensitive responses with the accept-ranges header, a protected MIME type
    // and protection decision = kBlock.
    {
        "CORS-heuristic response with an accept-ranges header.",
        __LINE__,
        "http://www.a.com/resource.html",  // target_url
        "http://www.a.com/",               // initiator_origin
        "HTTP/1.1 200 OK\n"
        "X-Content-Type-Options: nosniff\n"
        "Accept-Ranges: bytes\n"
        "Access-Control-Allow-Origin: http://www.a.com/",  // response_headers
        "text/html",                                // response_content_type
        MimeType::kHtml,                            // canonical_mime_type
        {"<html><head>this should sniff as HTML"},  // packets
        true,                                       // resource_is_sensitive
        Verdict::kAllow,                            // verdict
        kVerdictPacketForHeadersBasedVerdict,       // verdict_packet
    },
    {
        "Cache-heuristic response with an accept-ranges header.",
        __LINE__,
        "http://www.a.com/resource.html",  // target_url
        "http://www.a.com/",               // initiator_origin
        "HTTP/1.1 200 OK\n"
        "X-Content-Type-Options: nosniff\n"
        "Accept-Ranges: bytes\n"
        "Cache-Control: private\n"
        "Vary: origin",                             // response_headers
        "text/html",                                // response_content_type
        MimeType::kHtml,                            // canonical_mime_type
        {"<html><head>this should sniff as HTML"},  // packets
        true,                                       // resource_is_sensitive
        Verdict::kAllow,                            // verdict
        kVerdictPacketForHeadersBasedVerdict,       // verdict_packet
    },
    {
        "Cache + CORS heuristics, accept-ranges header says |none|.",
        __LINE__,
        "http://www.a.com/resource.html",  // target_url
        "http://www.a.com/",               // initiator_origin
        "HTTP/1.1 200 OK\n"
        "X-Content-Type-Options: nosniff\n"
        "Accept-Ranges: none\n"
        "Cache-Control: private\n"
        "Access-Control-Allow-Origin: http://www.a.com/\n"
        "Vary: origin",                             // response_headers
        "text/html",                                // response_content_type
        MimeType::kHtml,                            // canonical_mime_type
        {"<html><head>this should sniff as HTML"},  // packets
        true,                                       // resource_is_sensitive
        Verdict::kAllow,                            // verdict
        kVerdictPacketForHeadersBasedVerdict,       // verdict_packet
    },
    // Sensitive responses with the accept-ranges header, a protected MIME type
    // and protection decision = kBlockedAfterSniffing. (These tests are
    // identical to the previous 3, except they lack a nosniff header.)
    {
        "CORS-heuristic response with an accept-ranges header.",
        __LINE__,
        "http://www.a.com/resource.html",  // target_url
        "http://www.a.com/",               // initiator_origin
        "HTTP/1.1 200 OK\n"
        "Accept-Ranges: bytes\n"
        "Access-Control-Allow-Origin: http://www.a.com/",  // response_headers
        "text/html",                                // response_content_type
        MimeType::kHtml,                            // canonical_mime_type
        {"<html><head>this should sniff as HTML"},  // packets
        true,                                       // resource_is_sensitive
        Verdict::kAllow,                            // verdict
        0,                                          // verdict_packet
    },
    {
        "Cache-heuristic response with an accept-ranges header.",
        __LINE__,
        "http://www.a.com/resource.html",  // target_url
        "http://www.a.com/",               // initiator_origin
        "HTTP/1.1 200 OK\n"
        "Accept-Ranges: bytes\n"
        "Cache-Control: private\n"
        "Vary: origin",                             // response_headers
        "text/html",                                // response_content_type
        MimeType::kHtml,                            // canonical_mime_type
        {"<html><head>this should sniff as HTML"},  // packets
        true,                                       // resource_is_sensitive
        Verdict::kAllow,                            // verdict
        0,                                          // verdict_packet
    },
    {
        "Cache + CORS heuristics, accept-ranges header says |none|.",
        __LINE__,
        "http://www.a.com/resource.html",  // target_url
        "http://www.a.com/",               // initiator_origin
        "HTTP/1.1 200 OK\n"
        "Accept-Ranges: none\n"
        "Cache-Control: private\n"
        "Access-Control-Allow-Origin: http://www.a.com/\n"
        "Vary: origin",                             // response_headers
        "text/html",                                // response_content_type
        MimeType::kHtml,                            // canonical_mime_type
        {"<html><head>this should sniff as HTML"},  // packets
        true,                                       // resource_is_sensitive
        Verdict::kAllow,                            // verdict
        0,                                          // verdict_packet
    },
    // A Sensitive response with the accept-ranges header and a protected MIME
    // type but protection decision = kAllow (so the secondary accept-ranges
    // stats should not be reported).
    {
        "Sensitive + accept-ranges header but protection decision = kAllow.",
        __LINE__,
        "http://www.a.com/resource.js",  // target_url
        "http://www.a.com/",             // initiator_origin
        "HTTP/1.1 206 OK\n"
        "X-Content-Type-Options: nosniff\n"
        "Accept-Ranges: bytes\n"
        "Content-Range: bytes 200-1000/67589\n"
        "Access-Control-Allow-Origin: http://www.a.com/",  // response_headers
        "application/javascript",              // response_content_type
        MimeType::kOthers,                     // canonical_mime_type
        {"var x=3;"},                          // packets
        true,                                  // resource_is_sensitive
        Verdict::kAllow,                       // verdict
        kVerdictPacketForHeadersBasedVerdict,  // verdict_packet
    },
    // Sensitive responses with no data.
    {
        "Sensitive, allowed after sniffing: same-origin 204 with no data",
        __LINE__,
        "http://a.com/resource.html",  // target_url
        "http://a.com/",               // initiator_origin
        "HTTP/1.1 204 NO CONTENT\n"
        "Access-Control-Allow-Origin: http://www.a.com/",  // response_headers
        "text/html",                               // response_content_type
        MimeType::kHtml,                           // canonical_mime_type
        {/* empty body doesn't sniff as html */},  // packets
        true,                                      // resource_is_sensitive
        Verdict::kAllowBecauseOutOfData,           // verdict
        kVerdictPacketForInconclusiveSniffing,     // verdict_packet
    },

    // These responses confirm we are correctly reporting when a nosniff header
    // is present. This should *only* be reported when a blocked, sensitive,
    // protected mime-type response has a nosniff header.
    //
    // This first response satisfies all criteria except it does not have a
    // nosniff header.
    {
        "Cache heuristic with no nosniff header",
        __LINE__,
        "http://a.com/resource.html",  // target_url
        "http://a.com/",               // initiator_origin
        "HTTP/1.1 200 OK\n"
        "Cache-Control: private\n"
        "Vary: origin",                             // response_headers
        "text/html",                                // response_content_type
        MimeType::kHtml,                            // canonical_mime_type
        {"<html><head>this should sniff as HTML"},  // packets
        true,                                       // resource_is_sensitive
        Verdict::kAllow,                            // verdict
        0,                                          // verdict_packet
    },
    // These next responses have nosniff headers but are missing one of the
    // other criteria.
    {
        "Cache heuristic with nosniff header but not a protected type",
        __LINE__,
        "http://a.com/resource.js",  // target_url
        "http://a.com/",             // initiator_origin
        "HTTP/1.1 200 OK\n"
        "X-Content-Type-Options: nosniff\n"
        "Cache-Control: private\n"
        "Vary: origin",            // response_headers
        "application/javascript",  // response_content_type
        MimeType::kOthers,         // canonical_mime_type
        {"var x=3;"},              // packets
        true,                      // resource_is_sensitive
        Verdict::kAllow,           // verdict
        0,                         // verdict_packet
    },
    {
        "Cache heuristic with nosniff header and protection decision == kBlock",
        __LINE__,
        "http://a.com/resource.html",  // target_url
        "http://a.com/",               // initiator_origin
        "HTTP/1.1 200 OK\n"
        "X-Content-Type-Options: nosniff\n"
        "Access-Control-Allow-Origin: *\n"
        "Cache-Control: private\n"
        "Vary: origin",                             // response_headers
        "text/html",                                // response_content_type
        MimeType::kHtml,                            // canonical_mime_type
        {"<html><head>this should sniff as HTML"},  // packets
        true,                                       // resource_is_sensitive
        Verdict::kAllow,                            // verdict
        kVerdictPacketForHeadersBasedVerdict,       // verdict_packet
    },
    // These responses satisfies all criteria and should report its nosniff
    // header.
    {
        "Nosniff header and satisfies the CORS heuristic",
        __LINE__,
        "http://a.com/resource.html",  // target_url
        "http://a.com/",               // initiator_origin
        "HTTP/1.1 200 OK\n"
        "X-Content-Type-Options: nosniff\n"
        "Access-Control-Allow-Origin: http://www.a.com/",  // response_headers
        "text/html",                                // response_content_type
        MimeType::kHtml,                            // canonical_mime_type
        {"<html><head>this should sniff as HTML"},  // packets
        true,                                       // resource_is_sensitive
        Verdict::kAllow,                            // verdict
        kVerdictPacketForHeadersBasedVerdict,       // verdict_packet
    },
    {
        "Nosniff header and satisfies the Cache heuristic",
        __LINE__,
        "http://a.com/resource.html",  // target_url
        "http://a.com/",               // initiator_origin
        "HTTP/1.1 200 OK\n"
        "X-Content-Type-Options: nosniff\n"
        "Cache-Control: private\n"
        "Vary: origin",                            // response_headers
        "text/html",                               // response_content_type
        MimeType::kHtml,                           // canonical_mime_type
        {/* empty body doesn't sniff as html */},  // packets
        true,                                      // resource_is_sensitive
        Verdict::kAllow,                           // verdict
        kVerdictPacketForHeadersBasedVerdict,      // verdict_packet
    },
};

// The response headers of a TestScenario, as ResponseAnalyzerTest's
// CreateResponse() makes them.
scoped_refptr<net::HttpResponseHeaders> CreateScenarioHeaders(
    const std::string& response_content_type,
    const std::string& raw_response_headers) {
  scoped_refptr<net::HttpResponseHeaders> response_headers =
      base::MakeRefCounted<net::HttpResponseHeaders>(
          net::HttpUtil::AssembleRawHeaders(raw_response_headers));
  response_headers->SetHeader("Content-Type", response_content_type);
  return response_headers;
}

// ResponseAnalyzerTest's RunAnalyzerOnScenario(), as its ORB test runs it,
// with verify_when_decision_is_made false.
void RunAnalyzerOnScenario(const TestScenario& scenario,
                           const net::HttpResponseHeaders& headers,
                           ResponseAnalyzer& analyzer) {
  // Check if this is a CORS request.
  const bool no_cors =
      headers.GetNormalizedHeader("access-control-allow-origin")
          .value_or(std::string()) == "";

  ResponseAnalyzer::Decision decision = analyzer.Init(
      GURL(scenario.target_url),
      url::Origin::Create(GURL(scenario.initiator_origin)), no_cors,
      /*empty_destination=*/true, headers, ContentLengthOf(headers));

  // This vector holds the packets to be delivered.
  std::vector<const char*> packets_vector(scenario.packets);
  packets_vector.push_back("");  // End-of-stream is marked by an empty packet.

  // If the |verdict_packet| == kVerdictPacketForHeadersBasedVerdict = -1,
  // then the sniffing loop below will be skipped.
  if (scenario.verdict_packet != kVerdictPacketForInconclusiveSniffing &&
      scenario.verdict_packet != kVerdictPacketForHeadersBasedVerdict) {
    EXPECT_LT(scenario.verdict_packet, static_cast<int>(packets_vector.size()));
  }

  // Simulate the behaviour of the URLLoader by appending the packets into
  // |data_buffer| and feeding this to |analyzer|.
  if (decision == ResponseAnalyzer::Decision::kSniffMore) {
    std::string data_buffer;
    size_t data_offset = 0;
    for (size_t packet_index = 0; packet_index < packets_vector.size();
         packet_index++) {
      SCOPED_TRACE(testing::Message()
                   << "While delivering packet #" << packet_index);

      // At each iteration of the loop we feed a new packet to |analyzer|.
      // Since we haven't given the next packet to |analyzer| yet at this point
      // in the loop, it shouldn't have made a decision yet.
      EXPECT_EQ(decision, ResponseAnalyzer::Decision::kSniffMore);

      // Append the next packet of the response body. If appending the entire
      // packet would exceed net::kMaxBytesToSniff we truncate the data.
      size_t bytes_to_append = strlen(packets_vector[packet_index]);
      if (data_offset + bytes_to_append > net::kMaxBytesToSniff) {
        bytes_to_append = net::kMaxBytesToSniff - data_offset;
      }
      data_buffer.append(packets_vector[packet_index], bytes_to_append);

      // Hand |analyzer_| the data to sniff.
      decision = analyzer.Sniff(data_buffer);
      data_offset += bytes_to_append;
      if (decision != ResponseAnalyzer::Decision::kSniffMore) {
        break;
      }
    }
  }

  // Handle scenarios where no decision can be made before running out of data
  // to sniff.
  if (decision == ResponseAnalyzer::Decision::kSniffMore) {
    decision = analyzer.HandleEndOfSniffableResponseBody();

    // HandleEndOfSniffableResponseBody should never return kSniffMore.
    EXPECT_NE(decision, ResponseAnalyzer::Decision::kSniffMore);
  }

  // Confirm the analyzer is blocking or allowing correctly (now that we have
  // performed any needed sniffing).
  if (scenario.verdict == Verdict::kBlock) {
    EXPECT_EQ(decision, ResponseAnalyzer::Decision::kBlock);
  } else {
    EXPECT_EQ(decision, ResponseAnalyzer::Decision::kAllow);
  }
}

// TEST_P(ResponseAnalyzerTest, OpaqueResponseBlocking), for each scenario.
void OpaqueResponseBlocking() {
  for (TestScenario scenario : kScenarios) {
    SCOPED_TRACE(testing::Message()
                 << "Scenario at line " << scenario.source_line << ": "
                 << scenario.description);

    // Unlike CORB, ORB blocks all 206 responses, unless there was an earlier
    // request to the same URL and that earlier request was classified (based
    // on the MIME type or sniffing) as an audio-or-video response.
    std::string_view description = scenario.description;
    if (description == "Blocked-by-ORB: text/plain 206 media" ||
        description == "Blocked-by-ORB: Javascript 206" ||
        description ==
            "Blocked-by-ORB: application/octet-stream 206 (middle)") {
      scenario.verdict = Verdict::kBlock;
      scenario.verdict_packet = kVerdictPacketForHeadersBasedVerdict;
    }

    const scoped_refptr<net::HttpResponseHeaders> headers =
        CreateScenarioHeaders(scenario.response_content_type,
                              scenario.response_headers);

    PerFactoryState per_factory_state;
    ResponseAnalyzer analyzer(per_factory_state);
    RunAnalyzerOnScenario(scenario, *headers, analyzer);
  }
}

// The headers of a response, as the individual tests' CreateResponse() makes
// them.
scoped_refptr<net::HttpResponseHeaders> CreateHeaders(std::string raw_headers) {
  return base::MakeRefCounted<net::HttpResponseHeaders>(
      net::HttpUtil::AssembleRawHeaders(raw_headers));
}

// TEST(CrossOriginReadBlockingTest, NosniffSpecCompliance).
void NosniffSpecCompliance() {
  struct {
    const char* description;
    const char* header;
    bool expected_nosniff;
  } kTestCases[] = {
      {"Upper case", "X-Content-Type-Options: NOSNIFF\n", true},
      {"Mixed case", "x-content-type-OPTIONS: nosniff\n", true},
      {"Nosniff with junk after comma",
       "X-Content-Type-Options: nosniff,,@#$#%%&^&^*()()11!\n", true},
      {"Junk before nosniff",
       "X-Content-Type-Options: @#$#%%&^&^*()()11!,nosniff\n", false},
      {"Multiple headers, nosniff first",
       "X-Content-Type-Options: nosniff\n"
       "X-Content-Type-Options: no\n",
       true},
      {"Multiple headers, nosniff second",
       "X-Content-Type-Options: no\n"
       "X-Content-Type-Options: nosniff\n",
       false},
      {"Empty first header",
       "X-Content-Type-Options: \n"
       "X-Content-Type-Options: nosniff\n",
       false},
      {"Duplicate nosniff",
       "X-Content-Type-Options: nosniff\n"
       "X-Content-Type-Options: nosniff\n",
       true},
      {"Leading comma", "X-Content-Type-Options: ,nosniff\n", false},
      {"Trailing form feed", "X-Content-Type-Options: nosniff\f\n", false},
      {"Trailing vertical tab", "X-Content-Type-Options: nosniff\v\n", false},
      {"Trailing vertical tab before comma",
       "X-Content-Type-Options: nosniff\v,nosniff\n", false},
      {"Single quoted", "X-Content-Type-Options: 'NosniFF'\n", false},
      {"Double quoted", "X-Content-Type-Options: \"nosniFF\"\n", false},
      {"Missing X-", "Content-Type-Options: nosniff\n", false},
  };

  for (const auto& test_case : kTestCases) {
    SCOPED_TRACE(test_case.description);
    PerFactoryState per_factory_state;
    ResponseAnalyzer analyzer(per_factory_state);

    // Use application/json to ensure that nosniff detection leads to an
    // immediate block.
    const scoped_refptr<net::HttpResponseHeaders> headers = CreateHeaders(
        "HTTP/1.1 200 OK\n"
        "Content-Type: application/json\n" +
        std::string(test_case.header));

    ResponseAnalyzer::Decision decision =
        analyzer.Init(GURL("https://target.test"),
                      url::Origin::Create(GURL("https://initiator.test")),
                      /*no_cors=*/true, /*empty_destination=*/true, *headers,
                      ContentLengthOf(*headers));

    if (test_case.expected_nosniff) {
      EXPECT_EQ(ResponseAnalyzer::Decision::kBlock, decision);
    } else {
      EXPECT_EQ(ResponseAnalyzer::Decision::kSniffMore, decision);
    }
  }
}
// TEST(OrbSnifferTest, SniffForHTML).
void SniffForHTMLTest() {
  // Something that technically matches the start of a valid HTML tag.
  EXPECT_EQ(SniffingResult::kYes,
            SniffForHTML("  \t\r\n    <HtMladfokadfkado"));

  // HTML comment followed by whitespace and valid HTML tags.
  EXPECT_EQ(SniffingResult::kYes,
            SniffForHTML(" <!-- this is comment -->\n<html><body>"));

  // All whitespace characters listed by
  // https://infra.spec.whatwg.org/#ascii-whitespace
  // (regression test for https://crbug.com/527665262).
  const std::array<std::pair<std::string_view, std::string_view>, 5>
      kWhitespaceStrings{{
          {"\u0009", "tab"},
          {"\u000a", "lf"},
          {"\u000c", "ff"},
          {"\u000d", "cr"},
          {"\u0020", "space"},
      }};
  for (const auto& kTestInput : kWhitespaceStrings) {
    SCOPED_TRACE(testing::Message() << "Testing `" << kTestInput.second << "`");
    std::string input;
    input += kTestInput.first;
    input += "<html>";
    EXPECT_EQ(SniffingResult::kYes, SniffForHTML(input));
  }

  // HTML comment, whitespace, more HTML comments, HTML tags.
  EXPECT_EQ(
      SniffingResult::kYes,
      SniffForHTML(
          "<!-- this is comment -->\n<!-- this is comment -->\n<html><body>"));

  // HTML comment followed by valid HTML tag.
  EXPECT_EQ(SniffingResult::kYes,
            SniffForHTML("<!-- this is comment <!-- -->\n<script></script>"));

  // Whitespace followed by valid Javascript.
  EXPECT_EQ(SniffingResult::kNo,
            SniffForHTML("        var name=window.location;\nadfadf"));

  // HTML comment followed by valid Javascript.
  EXPECT_EQ(
      SniffingResult::kNo,
      SniffForHTML(
          " <!-- this is comment\n document.write(1);\n// -->\nwindow.open()"));

  // HTML/Javascript polyglot should return kNo.
  EXPECT_EQ(SniffingResult::kNo,
            SniffForHTML(
                "<!--/*--><html><body><script type='text/javascript'><!--//*/\n"
                "var blah = 123;\n"
                "//--></script></body></html>"));

  // Tests to cover more of MaybeSkipHtmlComment.
  EXPECT_EQ(SniffingResult::kMaybe, SniffForHTML("<!-- -/* --><html>"));
  EXPECT_EQ(SniffingResult::kMaybe, SniffForHTML("<!-- --/* --><html>"));
  EXPECT_EQ(SniffingResult::kYes, SniffForHTML("<!-- -/* -->\n<html>"));
  EXPECT_EQ(SniffingResult::kYes, SniffForHTML("<!-- --/* -->\n<html>"));
  EXPECT_EQ(SniffingResult::kMaybe, SniffForHTML("<!----> <html>"));
  EXPECT_EQ(SniffingResult::kYes, SniffForHTML("<!---->\n<html>"));
  EXPECT_EQ(SniffingResult::kYes, SniffForHTML("<!---->\r<html>"));
  EXPECT_EQ(SniffingResult::kYes, SniffForHTML("<!-- ---/-->\n<html><body>"));

  // HTML spec only allows *ASCII* whitespace before the first html element.
  // See also https://html.spec.whatwg.org/multipage/syntax.html and
  // https://infra.spec.whatwg.org/#ascii-whitespace.
  EXPECT_EQ(SniffingResult::kNo, SniffForHTML("<!---->\u2028<html>"));
  EXPECT_EQ(SniffingResult::kNo, SniffForHTML("<!---->\u2029<html>"));

  // Order of line terminators.
  EXPECT_EQ(SniffingResult::kYes, SniffForHTML("<!-- -->\n<b>\rx"));
  EXPECT_EQ(SniffingResult::kYes, SniffForHTML("<!-- -->\r<b>\nx"));
  EXPECT_EQ(SniffingResult::kNo, SniffForHTML("<!-- -->\nx\r<b>"));
  EXPECT_EQ(SniffingResult::kNo, SniffForHTML("<!-- -->\rx\n<b>"));
  EXPECT_EQ(SniffingResult::kYes, SniffForHTML("<!-- -->\n<b>\u2028x"));
  EXPECT_EQ(SniffingResult::kNo, SniffForHTML("<!-- -->\u2028<b>\n<b>"));

  // In UTF8 encoding <LS> is 0xE2 0x80 0xA8 and <PS> is 0xE2 0x80 0xA9.
  // Let's verify that presence of 0xE2 alone doesn't throw
  // FindFirstJavascriptLineTerminator into an infinite loop.
  EXPECT_EQ(SniffingResult::kYes, SniffForHTML("<!-- --> \xe2 \n<b"));
  EXPECT_EQ(SniffingResult::kYes, SniffForHTML("<!-- --> \xe2\x80 \n<b"));
  EXPECT_EQ(SniffingResult::kYes, SniffForHTML("<!-- --> \x80 \n<b"));

  // Commented out html tag followed by non-html (" x").
  std::string_view commented_out_html_tag_data(
      "<!-- <html> <?xml> \n<html>-->\nx");
  EXPECT_EQ(SniffingResult::kNo, SniffForHTML(commented_out_html_tag_data));

  // Prefixes of |commented_out_html_tag_data| should be indeterminate.
  // This covers testing "<!-" as well as "<!-- not terminated yet...".
  std::string_view almost_html = commented_out_html_tag_data;
  while (!almost_html.empty()) {
    almost_html.remove_suffix(1);
    EXPECT_EQ(SniffingResult::kMaybe, SniffForHTML(almost_html)) << almost_html;
  }

  // Explicit tests for an unfinished comment (some also covered by the prefix
  // tests above).
  EXPECT_EQ(SniffingResult::kMaybe, SniffForHTML(""));
  EXPECT_EQ(SniffingResult::kMaybe, SniffForHTML("<!"));
  EXPECT_EQ(SniffingResult::kMaybe, SniffForHTML("<!-- unterminated..."));
  EXPECT_EQ(SniffingResult::kMaybe,
            SniffForHTML("<!-- blah --> <html> no newline yet"));

  // UTF-8 BOM (https://en.wikipedia.org/wiki/Byte_order_mark#UTF-8) followed by
  // valid HTML tags.
  EXPECT_EQ(SniffingResult::kYes, SniffForHTML("\xEF\xBB\xBF<html><body>"));
}
// TEST(OrbSnifferTest, SniffForXML).
void SniffForXMLTest() {
  std::string_view xml_data(
      "   \t \r \n \f    <?xml version=\"1.0\"?>\n <catalog");
  std::string_view non_xml_data("        var name=window.location;\nadfadf");
  std::string_view empty_data("");

  EXPECT_EQ(SniffingResult::kYes, SniffForXML(xml_data));
  EXPECT_EQ(SniffingResult::kNo, SniffForXML(non_xml_data));

  // Empty string should be indeterminate.
  EXPECT_EQ(SniffingResult::kMaybe, SniffForXML(empty_data));

  // UTF-8 BOM (https://en.wikipedia.org/wiki/Byte_order_mark#UTF-8) followed by
  // valid XML tags.
  EXPECT_EQ(SniffingResult::kYes,
            SniffForXML("\xEF\xBB\xBF<?xml version=\"1.0\"?>\n <catalog"));
}
// TEST(OrbSnifferTest, SniffForJSON).
void SniffForJSONTest() {
  std::string_view json_data("\t\t\r\n   { \"name\" : \"chrome\", ");
  std::string_view json_corrupt_after_first_key(
      "\t\t\r\n\f   { \"name\" :^^^^!!@#\1\", ");
  std::string_view json_data2("{ \"key   \\\"  \"          \t\t\r\n:");
  std::string_view non_json_data0("\t\t\r\n   { name : \"chrome\", ");
  std::string_view non_json_data1("\t\t\r\n   foo({ \"name\" : \"chrome\", ");

  EXPECT_EQ(SniffingResult::kYes, SniffForJSON(json_data));
  EXPECT_EQ(SniffingResult::kYes, SniffForJSON(json_corrupt_after_first_key));

  EXPECT_EQ(SniffingResult::kYes, SniffForJSON(json_data2));

  // All prefixes prefixes of |json_data2| ought to be indeterminate.
  std::string_view almost_json = json_data2;
  while (!almost_json.empty()) {
    almost_json.remove_suffix(1);
    EXPECT_EQ(SniffingResult::kMaybe, SniffForJSON(almost_json)) << almost_json;
  }

  EXPECT_EQ(SniffingResult::kNo, SniffForJSON(non_json_data0));
  EXPECT_EQ(SniffingResult::kNo, SniffForJSON(non_json_data1));

  EXPECT_EQ(SniffingResult::kYes, SniffForJSON(R"({"" : 1})"))
      << "Empty strings are accepted";
  EXPECT_EQ(SniffingResult::kNo, SniffForJSON(R"({'' : 1})"))
      << "Single quotes are not accepted";
  EXPECT_EQ(SniffingResult::kYes, SniffForJSON("{\"\\\"\" : 1}"))
      << "Escaped quotes are recognized";
  EXPECT_EQ(SniffingResult::kYes, SniffForJSON(R"({"\\\u000a" : 1})"))
      << "Escaped control characters are recognized";
  EXPECT_EQ(SniffingResult::kMaybe, SniffForJSON(R"({"\\\u00)"))
      << "Incomplete escape results in maybe";
  EXPECT_EQ(SniffingResult::kMaybe, SniffForJSON("{\"\\"))
      << "Incomplete escape results in maybe";
  EXPECT_EQ(SniffingResult::kMaybe, SniffForJSON("{\"\\\""))
      << "Incomplete escape results in maybe";
  EXPECT_EQ(SniffingResult::kYes, SniffForJSON("{\"\n\" : true}"))
      << "Unescaped control characters are accepted (a bit more like "
      << "Javascript than strict reading of the JSON spec)";
  EXPECT_EQ(SniffingResult::kNo, SniffForJSON("{}"))
      << "Empty dictionary is not recognized (since it's valid JS too)";
  EXPECT_EQ(SniffingResult::kNo, SniffForJSON("[true, false, 1, 2]"))
      << "Lists dictionary are not recognized (since they're valid JS too)";
  EXPECT_EQ(SniffingResult::kNo, SniffForJSON(R"({":"})"))
      << "A colon character inside a string does not trigger a match";

  // UTF-8 BOM (https://en.wikipedia.org/wiki/Byte_order_mark#UTF-8) followed by
  // valid JSON.
  EXPECT_EQ(SniffingResult::kYes,
            SniffForJSON("\xEF\xBB\xBF   { \"name\" : \"chrome\", "));
}
// TEST(CrossOriginReadBlockingTest, GetCanonicalMimeType).
void GetCanonicalMimeTypeTest() {
  std::vector<std::pair<const char*, MimeType>> tests = {
      // Basic tests for things in the original implementation:
      {"text/html", MimeType::kHtml},
      {"text/xml", MimeType::kXml},
      {"application/rss+xml", MimeType::kXml},
      {"application/xml", MimeType::kXml},
      {"application/json", MimeType::kJson},
      {"text/json", MimeType::kJson},
      {"text/plain", MimeType::kPlain},

      // Other mime types:
      {"application/foobar", MimeType::kOthers},

      // Regression tests for https://crbug.com/799155 (prefix/suffix matching):
      {"application/activity+json", MimeType::kJson},
      {"text/foobar+xml", MimeType::kXml},
      // No match without a '+' character:
      {"application/jsonfoobar", MimeType::kOthers},
      {"application/foobarjson", MimeType::kOthers},
      {"application/xmlfoobar", MimeType::kOthers},
      {"application/foobarxml", MimeType::kOthers},

      // Case-insensitive comparison:
      {"APPLICATION/JSON", MimeType::kJson},
      {"APPLICATION/ACTIVITY+JSON", MimeType::kJson},
      {"appLICAtion/zIP", MimeType::kNeverSniffed},

      // Images are allowed cross-site, and SVG is an image, so we should
      // classify SVG as "other" instead of "xml" (even though it technically is
      // an xml document).  Same argument for DASH video format.
      {"image/svg+xml", MimeType::kOthers},
      {"application/dash+xml", MimeType::kOthers},

      // Javascript should not be blocked.
      {"application/javascript", MimeType::kOthers},
      {"application/jsonp", MimeType::kOthers},

      // TODO(lukasza): Remove in the future, once this MIME type is not used in
      // practice.  See also https://crbug.com/826756#c3
      {"application/json+protobuf", MimeType::kJson},
      {"APPLICATION/JSON+PROTOBUF", MimeType::kJson},

      // According to specs, these types are not XML or JSON.  See also:
      // - https://mimesniff.spec.whatwg.org/#xml-mime-type
      // - https://mimesniff.spec.whatwg.org/#json-mime-type
      {"text/x-json", MimeType::kOthers},
      {"text/json+blah", MimeType::kOthers},
      {"application/json+blah", MimeType::kOthers},
      {"text/xml+blah", MimeType::kOthers},
      {"application/xml+blah", MimeType::kOthers},

      // Types protected without sniffing.
      {"application/connect+proto", MimeType::kNeverSniffed},
      {"application/grpc-web+proto", MimeType::kNeverSniffed},
      {"application/gzip", MimeType::kNeverSniffed},
      {"application/openapi+yaml", MimeType::kNeverSniffed},
      {"application/pdf", MimeType::kNeverSniffed},
      {"application/proto", MimeType::kNeverSniffed},
      {"application/protobuf", MimeType::kNeverSniffed},
      {"application/rtf", MimeType::kNeverSniffed},
      {"application/vnd.google.protobuf", MimeType::kNeverSniffed},
      {"application/vnd.oasis.opendocument.presentation",
       MimeType::kNeverSniffed},
      {"application/vnd.oasis.opendocument.spreadsheet",
       MimeType::kNeverSniffed},
      {"application/vnd.oasis.opendocument.text", MimeType::kNeverSniffed},
      {"application/x-7z-compressed", MimeType::kNeverSniffed},
      {"application/x-gzip", MimeType::kNeverSniffed},
      {"application/x-protobuf", MimeType::kNeverSniffed},
      {"application/x-protobuffer", MimeType::kNeverSniffed},
      {"application/x-yaml", MimeType::kNeverSniffed},
      {"application/yaml", MimeType::kNeverSniffed},
      {"application/zip", MimeType::kNeverSniffed},
      {"multipart/byteranges", MimeType::kNeverSniffed},
      {"multipart/signed", MimeType::kNeverSniffed},
      {"text/calendar", MimeType::kNeverSniffed},
      {"text/csv", MimeType::kNeverSniffed},
      {"text/event-stream", MimeType::kNeverSniffed},
      {"text/pdf", MimeType::kNeverSniffed},
      {"text/rtf", MimeType::kNeverSniffed},
      {"text/tab-separated-values", MimeType::kNeverSniffed},
      {"text/vcard", MimeType::kNeverSniffed},
      {"text/x-vcard", MimeType::kNeverSniffed},
      {"text/x-yaml", MimeType::kNeverSniffed},
      {"text/yaml", MimeType::kNeverSniffed},
  };

  for (const auto& test : tests) {
    const char* input = test.first;  // e.g. "text/html"
    MimeType expected = test.second;
    MimeType actual = GetCanonicalMimeType(input);
    EXPECT_EQ(expected, actual)
        << "when testing with the following input: " << input;
  }
}
int RunAll() {
  OpaqueResponseBlocking();
  NosniffSpecCompliance();
  SniffForHTMLTest();
  SniffForXMLTest();
  SniffForJSONTest();
  GetCanonicalMimeTypeTest();
  if (g_failures) {
    Report(base::StrCat({base::NumberToString(g_failures), " of ",
                         base::NumberToString(g_checks), " checks failed\n"}));
    return 1;
  }
  Report(base::StrCat(
      {"all ", base::NumberToString(g_checks), " checks passed\n"}));
  return 0;
}

}  // namespace
}  // namespace mitto::network::orb

int main() {
  return mitto::network::orb::RunAll();
}
