// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream:
// third_party/blink/renderer/modules/eventsource/event_source_parser.cc

#include "mitto/dom/event_source_parser.h"

#include <algorithm>
#include <array>

#include "base/containers/span.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/dom/event_source.h"
#include "mitto/encoding/text_codec.h"
#include "mitto/encoding/text_encoding_registry.h"

namespace mitto {

namespace {

constexpr char16_t kMessage[] = u"message";
constexpr std::array<char, 3> kBom = {'\xef', '\xbb', '\xbf'};

bool IsAsciiDigit(char c) {
  return c >= '0' && c <= '9';
}

}  // namespace

EventSourceParser::EventSourceParser(const std::u16string& last_event_id,
                                     Client& client)
    : id_(last_event_id),
      last_event_id_(last_event_id),
      client_(client),
      codec_(NewTextCodec(kUtf8EncodingName)) {}

EventSourceParser::~EventSourceParser() = default;

void EventSourceParser::AddBytes(std::string_view bytes) {
  // A line is `line_` followed by bytes[start..(next line break)].
  size_t start = 0;
  for (size_t i = 0; i < bytes.size() && !is_stopped_; ++i) {
    // The byte order mark holds neither CR nor LF, so it and the line break
    // can be told apart.
    if (is_recognizing_bom_ && line_.size() + (i - start) == kBom.size()) {
      std::string line = line_;
      line.append(bytes.substr(start, i - start));
      is_recognizing_bom_ = false;
      if (std::ranges::equal(line, kBom)) {
        start = i;
        line_.clear();
        continue;
      }
    }
    if (is_recognizing_crlf_ && bytes[i] == '\n') {
      // The LF of a CRLF.
      is_recognizing_crlf_ = false;
      ++start;
      continue;
    }
    is_recognizing_crlf_ = false;
    if (bytes[i] == '\r' || bytes[i] == '\n') {
      line_.append(bytes.substr(start, i - start));
      ParseLine();
      line_.clear();
      start = i + 1;
      is_recognizing_crlf_ = bytes[i] == '\r';
      is_recognizing_bom_ = false;
    }
  }
  if (is_stopped_) {
    return;
  }
  line_.append(bytes.substr(start));
}

void EventSourceParser::ParseLine() {
  if (line_.empty()) {
    last_event_id_ = id_;
    // An empty line dispatches the event.
    if (!data_.empty()) {
      const std::u16string data =
          FromUtf8(std::string_view(data_).substr(0, data_.size() - 1));
      client_->OnMessageEvent(event_type_.empty() ? kMessage : event_type_,
                              data, last_event_id_);
      data_.clear();
    }
    event_type_.clear();
    return;
  }
  const std::string_view line = line_;
  size_t field_name_end = line.find(':');
  size_t field_value_start;
  if (field_name_end == std::string_view::npos) {
    field_name_end = line.size();
    field_value_start = field_name_end;
  } else {
    field_value_start = field_name_end + 1;
    if (field_value_start < line.size() && line[field_value_start] == ' ') {
      ++field_value_start;
    }
  }
  const std::u16string field_name = FromUtf8(line.substr(0, field_name_end));
  const std::string_view field_value = line.substr(field_value_start);
  if (field_name == u"event") {
    event_type_ = FromUtf8(field_value);
    return;
  }
  if (field_name == u"data") {
    data_.append(field_value);
    data_.push_back('\n');
    return;
  }
  if (field_name == u"id") {
    if (field_value.find('\0') == std::string_view::npos) {
      id_ = FromUtf8(field_value);
    }
    return;
  }
  if (field_name == u"retry") {
    if (field_value.empty()) {
      client_->OnReconnectionTimeSet(EventSource::kDefaultReconnectDelay);
    } else if (std::ranges::all_of(field_value, IsAsciiDigit)) {
      // WTF's StringToUint64() with strict options: digits alone, and nothing
      // past what 64 bits hold.
      uint64_t reconnection_time = 0;
      if (base::StringToUint64(field_value, &reconnection_time)) {
        client_->OnReconnectionTimeSet(reconnection_time);
      }
    }
    return;
  }
  // A field of another name is ignored.
}

std::u16string EventSourceParser::FromUtf8(std::string_view bytes) {
  bool saw_error = false;
  return codec_->Decode(base::as_byte_span(bytes), FlushBehavior::kDataEof,
                        /*stop_on_error=*/false, saw_error);
}

}  // namespace mitto
