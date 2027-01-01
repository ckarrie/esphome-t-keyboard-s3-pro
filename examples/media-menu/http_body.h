// Reads an HTTP response without capture_response: that one allocates a buffer of max_response_buffer_size and
// copies it into a second string. Here the body grows into one string only; with CONFIG_SPIRAM_USE_MALLOC strings
// above 4 kB land in the PSRAM, so large answers (Sonos favourites, topology) leave the internal RAM alone.
#pragma once

#include <algorithm>
#include <string>

#include "esphome/components/http_request/http_request.h"
#include "esphome/core/application.h"
#include "esphome/core/hal.h"

namespace http_body {

// false: read error or timeout; the body is then incomplete
inline bool read(esphome::http_request::HttpContainer *container, std::string &body, size_t max_size,
                 uint32_t timeout_ms = 5000) {
  using esphome::http_request::HttpReadLoopResult;
  body.clear();
  if (container->content_length > 0)
    body.reserve(std::min<size_t>(container->content_length, max_size));
  char chunk[1024];
  uint32_t last_data = esphome::millis();
  while (body.size() < max_size) {
    const int read = container->read(reinterpret_cast<uint8_t *>(chunk),
                                     std::min<size_t>(sizeof(chunk), max_size - body.size()));
    const auto result =
        esphome::http_request::http_read_loop_result(read, last_data, timeout_ms, container->is_read_complete());
    if (result == HttpReadLoopResult::COMPLETE)
      return true;
    if (result == HttpReadLoopResult::RETRY)
      continue;
    if (result != HttpReadLoopResult::DATA)
      return false;
    body.append(chunk, read);
    esphome::App.feed_wdt();
  }
  return true;
}

}  // namespace http_body
