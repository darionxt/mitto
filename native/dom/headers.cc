// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/headers.h"

#include <algorithm>
#include <variant>

#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/bindings/v8_headers.h"
#include "mitto/header_rules.h"
#include "v8/include/cppgc/member.h"

namespace mitto {
namespace {

constexpr std::string_view kInvalidName = "Invalid name";
constexpr std::string_view kInvalidValue = "Invalid value";
constexpr std::string_view kImmutable = "Headers are immutable";

}  // namespace

class Headers::IterationSource final : public bindings::PairIterationSource {
 public:
  explicit IterationSource(Headers* headers) : headers_(headers) {}

  void Trace(cppgc::Visitor* visitor) const override {
    bindings::PairIterationSource::Trace(visitor);
    visitor->Trace(headers_);
  }

 protected:
  bool FetchNextItem(v8::Isolate* isolate,
                     bindings::PairIterationKind kind,
                     v8::Local<v8::Value>* key,
                     v8::Local<v8::Value>* value) override {
    // Blink's Headers resets each iterator's list when its own changes.
    if (!lines_ || changes_ != headers_->changes_) {
      lines_ = headers_->SortAndCombine();
      changes_ = headers_->changes_;
    }
    if (current_ >= lines_->size()) {
      return false;
    }
    const auto& [name, line_value] = (*lines_)[current_++];
    if (kind != bindings::PairIterationKind::kValue) {
      *key = bindings::ToV8ByteString(isolate, name);
    }
    if (kind != bindings::PairIterationKind::kKey) {
      *value = bindings::ToV8ByteString(isolate, line_value);
    }
    return true;
  }

 private:
  const cppgc::Member<Headers> headers_;
  std::optional<std::vector<std::pair<std::string, std::string>>> lines_;
  uint64_t changes_ = 0;
  size_t current_ = 0;
};

// static
Headers* Headers::Create(
    const std::optional<
        bindings::ByteStringSequenceSequenceOrByteStringByteStringRecord>& init,
    bindings::ExceptionState& exception_state) {
  Headers* const headers = Create(Guard::kNone);
  if (init) {
    headers->FillWith(*init, exception_state);
  }
  return headers;
}

// static
Headers* Headers::Create(Guard guard) {
  return bindings::MakeGarbageCollected<Headers>(guard);
}

Headers* Headers::Clone() const {
  Headers* const headers = Create(guard_);
  headers->list_ = list_;
  return headers;
}

Headers::Headers(Guard guard) : guard_(guard) {}

Headers::~Headers() = default;

const bindings::WrapperTypeInfo* Headers::GetWrapperTypeInfo() const {
  return &bindings::V8Headers::kWrapperTypeInfo;
}

void Headers::FillWith(
    const bindings::ByteStringSequenceSequenceOrByteStringByteStringRecord&
        init,
    bindings::ExceptionState& exception_state) {
  if (const auto* pairs =
          std::get_if<std::vector<std::vector<std::string>>>(&init)) {
    for (const std::vector<std::string>& pair : *pairs) {
      if (pair.size() != 2) {
        exception_state.ThrowTypeError(kInvalidValue);
        return;
      }
      Append(pair[0], pair[1], exception_state);
      if (exception_state.HadException()) {
        return;
      }
    }
    return;
  }
  for (const auto& [name, value] :
       std::get<std::vector<std::pair<std::string, std::string>>>(init)) {
    Append(name, value, exception_state);
    if (exception_state.HadException()) {
      return;
    }
  }
}

void Headers::Append(const std::string& name,
                     const std::string& value,
                     bindings::ExceptionState& exception_state) {
  const std::string_view normalized = NormalizeHeaderValue(value);
  if (!IsHttpToken(name)) {
    exception_state.ThrowTypeError(kInvalidName);
    return;
  }
  if (!IsValidHeaderValue(normalized)) {
    exception_state.ThrowTypeError(kInvalidValue);
    return;
  }
  if (guard_ == Guard::kImmutable) {
    exception_state.ThrowTypeError(kImmutable);
    return;
  }
  if (guard_ == Guard::kRequest && IsForbiddenRequestHeader(name, value)) {
    return;
  }
  // A request of mode no-cors takes a line only if the value that its name
  // then has passes.
  if (guard_ == Guard::kRequestNoCors) {
    const std::optional<std::string> current = GetValue(name);
    if (!IsNoCorsSafelistedHeader(
            name, current ? base::StrCat({*current, ", ", normalized})
                          : std::string(normalized))) {
      return;
    }
  }
  if (guard_ == Guard::kResponse && IsForbiddenResponseHeaderName(name)) {
    return;
  }
  AppendLine(name, std::string(normalized));
  RemovePrivilegedNoCorsLines();
}

void Headers::Remove(const std::string& name,
                     bindings::ExceptionState& exception_state) {
  if (!IsHttpToken(name)) {
    exception_state.ThrowTypeError(kInvalidName);
    return;
  }
  if (guard_ == Guard::kImmutable) {
    exception_state.ThrowTypeError(kImmutable);
    return;
  }
  if (guard_ == Guard::kRequest && IsForbiddenRequestHeader(name, "")) {
    return;
  }
  if (guard_ == Guard::kRequestNoCors && !IsNoCorsSafelistedHeaderName(name) &&
      !IsPrivilegedNoCorsHeaderName(name)) {
    return;
  }
  if (guard_ == Guard::kResponse && IsForbiddenResponseHeaderName(name)) {
    return;
  }
  if (!std::erase_if(list_, [&name](const auto& line) {
        return base::EqualsCaseInsensitiveASCII(line.first, name);
      })) {
    return;
  }
  DidChangeList();
  RemovePrivilegedNoCorsLines();
}

std::optional<std::string> Headers::Get(
    const std::string& name,
    bindings::ExceptionState& exception_state) {
  if (!IsHttpToken(name)) {
    exception_state.ThrowTypeError(kInvalidName);
    return std::nullopt;
  }
  return GetValue(name);
}

std::vector<std::string> Headers::GetSetCookie() const {
  std::vector<std::string> values;
  for (const auto& [name, value] : list_) {
    if (base::EqualsCaseInsensitiveASCII(name, "set-cookie")) {
      values.push_back(value);
    }
  }
  return values;
}

bool Headers::Has(const std::string& name,
                  bindings::ExceptionState& exception_state) {
  if (!IsHttpToken(name)) {
    exception_state.ThrowTypeError(kInvalidName);
    return false;
  }
  return GetValue(name).has_value();
}

void Headers::Set(const std::string& name,
                  const std::string& value,
                  bindings::ExceptionState& exception_state) {
  const std::string_view normalized = NormalizeHeaderValue(value);
  if (!IsHttpToken(name)) {
    exception_state.ThrowTypeError(kInvalidName);
    return;
  }
  if (!IsValidHeaderValue(normalized)) {
    exception_state.ThrowTypeError(kInvalidValue);
    return;
  }
  if (guard_ == Guard::kImmutable) {
    exception_state.ThrowTypeError(kImmutable);
    return;
  }
  if (guard_ == Guard::kRequest && IsForbiddenRequestHeader(name, value)) {
    return;
  }
  if (guard_ == Guard::kRequestNoCors &&
      !IsNoCorsSafelistedHeader(name, normalized)) {
    return;
  }
  if (guard_ == Guard::kResponse && IsForbiddenResponseHeaderName(name)) {
    return;
  }
  // The Fetch Standard's set: the first line of the name takes the value, and
  // the others go.
  bool found = false;
  std::erase_if(list_, [&](std::pair<std::string, std::string>& line) {
    if (!base::EqualsCaseInsensitiveASCII(line.first, name)) {
      return false;
    }
    if (found) {
      return true;
    }
    found = true;
    line.second = std::string(normalized);
    return false;
  });
  if (!found) {
    list_.emplace_back(name, std::string(normalized));
  }
  DidChangeList();
  RemovePrivilegedNoCorsLines();
}

void Headers::RemovePrivilegedNoCorsLines() {
  if (guard_ != Guard::kRequestNoCors) {
    return;
  }
  std::erase_if(list_, [](const auto& line) {
    return IsPrivilegedNoCorsHeaderName(line.first);
  });
}

bindings::PairIterationSource* Headers::CreateIterationSource() {
  return bindings::MakeGarbageCollected<IterationSource>(this);
}

void Headers::AppendLine(std::string name, std::string value) {
  // A name that the list has keeps the spelling of its first line.
  for (const auto& line : list_) {
    if (base::EqualsCaseInsensitiveASCII(line.first, name)) {
      name = line.first;
      break;
    }
  }
  list_.emplace_back(std::move(name), std::move(value));
  DidChangeList();
}

std::optional<std::string> Headers::GetValue(std::string_view name) const {
  std::optional<std::string> combined;
  for (const auto& [line_name, value] : list_) {
    if (!base::EqualsCaseInsensitiveASCII(line_name, name)) {
      continue;
    }
    if (combined) {
      base::StrAppend(&*combined, {", ", value});
    } else {
      combined = value;
    }
  }
  return combined;
}

std::vector<std::pair<std::string, std::string>> Headers::SortAndCombine()
    const {
  // Blink's FetchHeaderList::SortAndCombine() over its list sorted by name:
  // the values of each name in their order, joined, but Set-Cookie's, each a
  // line of its own, in one pass over the lines in a stable order of names.
  std::vector<std::pair<std::string, const std::string*>> sorted;
  sorted.reserve(list_.size());
  for (const auto& [name, value] : list_) {
    sorted.emplace_back(base::ToLowerASCII(name), &value);
  }
  std::ranges::stable_sort(sorted, {},
                           &std::pair<std::string, const std::string*>::first);
  std::vector<std::pair<std::string, std::string>> lines;
  for (size_t i = 0; i < sorted.size();) {
    const std::string& name = sorted[i].first;
    if (name == "set-cookie") {
      lines.emplace_back(name, *sorted[i].second);
      ++i;
      continue;
    }
    std::string combined = *sorted[i].second;
    for (++i; i < sorted.size() && sorted[i].first == name; ++i) {
      base::StrAppend(&combined, {", ", *sorted[i].second});
    }
    lines.emplace_back(name, std::move(combined));
  }
  return lines;
}

std::string Headers::ToLines() const {
  std::string lines;
  for (const auto& [name, value] : list_) {
    base::StrAppend(&lines, {name, ": ", value, "\n"});
  }
  return lines;
}

}  // namespace mitto
