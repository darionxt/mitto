#include "mitto/page/origin_agent_cluster.h"

#include "base/strings/strcat.h"
#include "base/strings/string_util.h"

namespace mitto {

namespace {

// absl::Base64Unescape(): base64 whose ASCII whitespace goes, whose padding
// of "=" or ".", none or as much as its data's length leaves, ends it, and
// whose data leaves no single character over.
bool IsLenientBase64(std::string_view input) {
  size_t data = 0;
  size_t padding = 0;
  for (const char c : input) {
    if (c == ' ' || c == '\t' || c == '\n' || c == '\v' || c == '\f' ||
        c == '\r') {
      continue;
    }
    if (c == '=' || c == '.') {
      ++padding;
      continue;
    }
    if (padding || !(base::IsAsciiAlphaNumeric(c) || c == '+' || c == '/')) {
      return false;
    }
    ++data;
  }
  if (data % 4 == 1) {
    return false;
  }
  return padding == 0 || padding == (4 - data % 4) % 4;
}

// quiche's StructuredHeaderParser of RFC 8941, for an Item, which keeps
// nothing of what it reads but whether its bare item is a Boolean, and which,
// as lenient as net::structured_headers::ParseItem() has it: a Decimal may end
// in its point, and a Byte Sequence that RFC 8941's base64 refuses may be one
// that absl's takes once padded.
class ItemParser {
 public:
  // [SH15] 4.2 Step 2: leading SP characters go.
  explicit ItemParser(std::string_view input) : input_(input) { SkipSpaces(); }

  // ReadItem() and FinishParsing(): the Boolean of an Item that is one, or
  // nothing for an Item of another type; false where `input` is no Item.
  bool ReadItem(std::optional<bool>& boolean) {
    if (!ReadBareItem(&boolean) || !ReadParameters()) {
      return false;
    }
    // [SH15] 4.2 Steps 6 and 7: trailing SP characters go, and nothing may
    // be left.
    SkipSpaces();
    return input_.empty();
  }

 private:
  bool ConsumeChar(char expected) {
    if (input_.empty() || input_.front() != expected) {
      return false;
    }
    input_.remove_prefix(1);
    return true;
  }

  void SkipSpaces() {
    while (!input_.empty() && input_.front() == ' ') {
      input_.remove_prefix(1);
    }
  }

  // Takes the leading characters that `allowed` holds.
  void TakeWhile(bool (*allowed)(char)) {
    size_t length = 0;
    while (length < input_.size() && allowed(input_[length])) {
      ++length;
    }
    input_.remove_prefix(length);
  }

  // [SH15] 4.2.3.1. `boolean`, where given, takes a Boolean's value.
  bool ReadBareItem(std::optional<bool>* boolean) {
    if (input_.empty()) {
      return false;
    }
    const char first = input_.front();
    if (first == '"') {
      return ReadString();
    }
    if (first == '*') {
      return ReadToken();
    }
    if (first == ':') {
      return ReadByteSequence();
    }
    if (first == '?') {
      return ReadBoolean(boolean);
    }
    if (first == '-' || base::IsAsciiDigit(first)) {
      return ReadNumber();
    }
    if (base::IsAsciiAlpha(first)) {
      return ReadToken();
    }
    return false;
  }

  // [SH15] 4.2.3.2.
  bool ReadParameters() {
    while (ConsumeChar(';')) {
      SkipSpaces();
      if (!ReadKey()) {
        return false;
      }
      if (ConsumeChar('=') && !ReadBareItem(nullptr)) {
        return false;
      }
    }
    return true;
  }

  // [SH15] 4.2.3.3: a lowercase letter or "*", then lowercase letters,
  // digits, "_", "-", "." and "*".
  bool ReadKey() {
    if (input_.empty() ||
        (!base::IsAsciiLower(input_.front()) && input_.front() != '*')) {
      return false;
    }
    TakeWhile([](char c) {
      return base::IsAsciiLower(c) || base::IsAsciiDigit(c) || c == '_' ||
             c == '-' || c == '.' || c == '*';
    });
    return true;
  }

  // [SH15] 4.2.4.
  bool ReadNumber() {
    ConsumeChar('-');
    bool is_decimal = false;
    size_t decimal_position = 0;
    size_t i = 0;
    for (; i < input_.size(); ++i) {
      if (i > 0 && input_[i] == '.' && !is_decimal) {
        is_decimal = true;
        decimal_position = i;
        continue;
      }
      if (!base::IsAsciiDigit(input_[i])) {
        break;
      }
    }
    if (i == 0) {
      return false;
    }
    if (!is_decimal) {
      // Step 7.5: an Integer has at most 15 digits.
      if (i > 15) {
        return false;
      }
    } else {
      // Steps 9.2 and 9.4: at most 12 digits before the ".", at most three
      // after it, and none counts, as the lenient parser lets it.
      if (decimal_position > 12 || i - decimal_position > 4) {
        return false;
      }
    }
    input_.remove_prefix(i);
    return true;
  }

  // [SH15] 4.2.5: printable ASCII between quotes, where a backslash escapes
  // only a quote or a backslash.
  bool ReadString() {
    if (!ConsumeChar('"')) {
      return false;
    }
    while (!ConsumeChar('"')) {
      size_t i = 0;
      for (; i < input_.size(); ++i) {
        if (input_[i] < 0x20 || input_[i] > 0x7E) {
          return false;
        }
        if (input_[i] == '"' || input_[i] == '\\') {
          break;
        }
      }
      if (i == input_.size()) {
        return false;
      }
      input_.remove_prefix(i);
      if (ConsumeChar('\\')) {
        if (input_.empty() ||
            (input_.front() != '"' && input_.front() != '\\')) {
          return false;
        }
        input_.remove_prefix(1);
      }
    }
    return true;
  }

  // [SH15] 4.2.6: a letter or "*", then tchar, ":" and "/".
  bool ReadToken() {
    if (input_.empty() ||
        (!base::IsAsciiAlpha(input_.front()) && input_.front() != '*')) {
      return false;
    }
    TakeWhile([](char c) {
      return base::IsAsciiAlphaNumeric(c) ||
             std::string_view("!#$%&'*+-.^_`|~:/").find(c) !=
                 std::string_view::npos;
    });
    return true;
  }

  // [SH15] 4.2.7: base64 between colons, which LenientBase64Decode() pads
  // to a whole number of quanta, as it takes all that StrictBase64Decode()
  // does.
  bool ReadByteSequence() {
    if (!ConsumeChar(':')) {
      return false;
    }
    const size_t length = input_.find(':');
    if (length == std::string_view::npos) {
      return false;
    }
    std::string base64(input_.substr(0, length));
    base64.resize((base64.size() + 3) / 4 * 4, '=');
    if (!IsLenientBase64(base64)) {
      return false;
    }
    input_.remove_prefix(length + 1);
    return true;
  }

  // [SH15] 4.2.8.
  bool ReadBoolean(std::optional<bool>* boolean) {
    if (!ConsumeChar('?')) {
      return false;
    }
    bool value;
    if (ConsumeChar('1')) {
      value = true;
    } else if (ConsumeChar('0')) {
      value = false;
    } else {
      return false;
    }
    if (boolean) {
      *boolean = value;
    }
    return true;
  }

  std::string_view input_;
};

}  // namespace

OriginAgentClusterValue ParseOriginAgentCluster(std::string_view header_value) {
  std::optional<bool> boolean;
  if (!ItemParser(header_value).ReadItem(boolean) || !boolean) {
    return OriginAgentClusterValue::kAbsent;
  }
  return *boolean ? OriginAgentClusterValue::kTrue
                  : OriginAgentClusterValue::kFalse;
}

OriginAgentClusters::OriginAgentClusters() = default;

OriginAgentClusters::~OriginAgentClusters() = default;

namespace {

// What a response asks for: an origin-keyed agent cluster, in a process of its
// own, as IsProcessIsolationForOriginAgentClusterEnabled() has it, a site-keyed
// one, or the default isolation, CreateForDefaultIsolation(): origin-keyed, as
// kOriginAgentClusterDefaultEnabled has it, in its site's process, as
// kOriginKeyedProcessesByDefault has it.
OriginAgentClusterIsolation Asked(OriginAgentClusterValue requested) {
  switch (requested) {
    case OriginAgentClusterValue::kTrue:
      return {.origin_keyed = true, .origin_keyed_process = true};
    case OriginAgentClusterValue::kFalse:
      return {};
    case OriginAgentClusterValue::kAbsent:
      return {.origin_keyed = true};
  }
}

}  // namespace

bool OriginAgentClusters::RecordRequest(const url::Origin& origin) {
  if (!requested_.insert(origin).second) {
    return false;
  }
  for (const auto& [browsing_instance, origins] : committed_) {
    if (origins.contains(origin)) {
      RegisterDefault(browsing_instance, origin);
    }
  }
  return true;
}

void OriginAgentClusters::RegisterResponse(uint64_t browsing_instance,
                                           const url::Origin& origin,
                                           OriginAgentClusterValue requested) {
  if (requested != OriginAgentClusterValue::kAbsent) {
    isolations_.try_emplace({browsing_instance, origin}, Asked(requested));
  } else if (requested_.contains(origin)) {
    RegisterDefault(browsing_instance, origin);
  }
}

void OriginAgentClusters::RegisterDefault(uint64_t browsing_instance,
                                          const url::Origin& origin) {
  isolations_.try_emplace({browsing_instance, origin},
                          Asked(OriginAgentClusterValue::kAbsent));
}

OriginAgentClusterIsolation OriginAgentClusters::Determine(
    uint64_t browsing_instance,
    const url::Origin& origin,
    OriginAgentClusterValue requested) const {
  const auto found = isolations_.find({browsing_instance, origin});
  return found != isolations_.end() ? found->second : Asked(requested);
}

void OriginAgentClusters::NoteCommitted(uint64_t browsing_instance,
                                        const url::Origin& origin) {
  committed_[browsing_instance].insert(origin);
}

void OriginAgentClusters::KeepOnly(const std::set<uint64_t>& live) {
  std::erase_if(committed_, [&live](const auto& entry) {
    return !live.contains(entry.first);
  });
  std::erase_if(isolations_, [&live](const auto& entry) {
    return !live.contains(entry.first.first);
  });
}

std::optional<std::string> OriginAgentClusterWarning(
    const GURL& url,
    OriginAgentClusterValue requested,
    bool origin_keyed) {
  const std::string origin = url::Origin::Create(url).Serialize();
  if (requested == OriginAgentClusterValue::kTrue && !origin_keyed) {
    return base::StrCat(
        {"The page requested an origin-keyed agent cluster using the "
         "Origin-Agent-Cluster header, but could not be origin-keyed since the "
         "origin '",
         origin,
         "' had previously been placed in a site-keyed agent cluster. Update "
         "your headers to uniformly request origin-keying for all pages on the "
         "origin."});
  }
  if (requested == OriginAgentClusterValue::kFalse && origin_keyed) {
    return base::StrCat(
        {"The page did not request an origin-keyed agent cluster, but was put "
         "in one anyway because the origin '",
         origin,
         "' had previously been placed in an origin-keyed agent cluster. "
         "Update your headers to uniformly request origin-keying for all pages "
         "on the origin."});
  }
  return std::nullopt;
}

}  // namespace mitto
