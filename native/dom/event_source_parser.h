// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The HTML Standard's event stream parser, as Blink's EventSourceParser: the
// bytes of an EventSource's response, in UTF-8, cut into lines at CR, LF or
// CRLF after an optional byte order mark, whose fields make its events, the
// last event ID and the reconnection time.
//
// Upstream:
// third_party/blink/renderer/modules/eventsource/event_source_parser.h
// Upstream:
// third_party/blink/renderer/modules/eventsource/event_source_parser.cc

#ifndef MITTO_DOM_EVENT_SOURCE_PARSER_H_
#define MITTO_DOM_EVENT_SOURCE_PARSER_H_

#include <stdint.h>

#include <memory>
#include <string>
#include <string_view>

#include "base/memory/raw_ref.h"

namespace mitto {

class TextCodec;

class EventSourceParser final {
 public:
  // What hears of what the stream says.
  class Client {
   public:
    // An event of `type`, "message" unless the stream named another, with
    // `data` and the last event ID that the stream had said by its end.
    virtual void OnMessageEvent(const std::u16string& type,
                                const std::u16string& data,
                                const std::u16string& last_event_id) = 0;
    // The time to wait before reconnecting, in milliseconds.
    virtual void OnReconnectionTimeSet(uint64_t reconnection_time) = 0;

   protected:
    virtual ~Client() = default;
  };

  // A parser of a new response, which starts from the last event ID of the
  // response before it, if any.
  EventSourceParser(const std::u16string& last_event_id, Client& client);
  EventSourceParser(const EventSourceParser&) = delete;
  EventSourceParser& operator=(const EventSourceParser&) = delete;
  ~EventSourceParser();

  // The next bytes of the stream.
  void AddBytes(std::string_view bytes);
  // The "last event ID string": what the stream's id field said by the end of
  // the last event that it dispatched.
  const std::u16string& LastEventId() const { return last_event_id_; }
  // Stops parsing, as the client may within OnMessageEvent().
  void Stop() { is_stopped_ = true; }

 private:
  void ParseLine();
  std::u16string FromUtf8(std::string_view bytes);

  // What has come of the line that has not ended yet.
  std::string line_;
  // The event type and data buffers.
  std::u16string event_type_;
  std::string data_;
  // The "last event ID buffer", which a connection that goes in the middle of
  // an event drops.
  std::u16string id_;
  std::u16string last_event_id_;

  const raw_ref<Client> client_;
  std::unique_ptr<TextCodec> codec_;

  bool is_recognizing_crlf_ = false;
  bool is_recognizing_bom_ = true;
  bool is_stopped_ = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_EVENT_SOURCE_PARSER_H_
