#include "mitto/session_settings.h"

#include <stddef.h>
#include <stdint.h>

#include <memory>
#include <utility>

#include "base/json/json_reader.h"
#include "base/strings/escape.h"
#include "base/strings/strcat.h"
#include "base/strings/string_split.h"
#include "base/time/time.h"
#include "base/values.h"
#include "mitto/mitto.h"
#include "net/base/hash_value.h"
#include "net/base/host_mapping_rules.h"
#include "net/base/host_port_pair.h"
#include "net/base/ip_address.h"
#include "net/base/proxy_chain.h"
#include "net/base/proxy_server.h"
#include "net/base/url_util.h"
#include "net/cert/x509_util.h"
#include "net/http/http_util.h"
#include "net/proxy_resolution/proxy_list.h"
#include "third_party/boringssl/src/pki/pem.h"
#include "url/gurl.h"
#include "url/url_constants.h"

namespace mitto {
namespace {

constexpr std::string_view kVersionKey = "version";
constexpr std::string_view kIgnoreCertificateErrorsSPKIListKey =
    "ignore_certificate_errors_spki_list";
constexpr std::string_view kAdditionalTrustAnchorsKey =
    "additional_trust_anchors";
constexpr std::string_view kPemBlockTypes[] = {"CERTIFICATE"};
constexpr std::string_view kAcceptLanguageKey = "accept_language";
constexpr std::string_view kUserAgentKey = "user_agent";
constexpr std::string_view kProxyKey = "proxy";
constexpr std::string_view kSocks5Scheme = "socks5";
constexpr std::string_view kOriginsToForceQuicOnKey =
    "origins_to_force_quic_on";
constexpr std::string_view kEveryOrigin = "*";
constexpr std::string_view kDnsNameserverKey = "dns_nameserver";
constexpr std::string_view kHostResolverRulesKey = "host_resolver_rules";
constexpr std::string_view kAcceptCHViaALPSKey = "accept_ch_via_alps";
constexpr std::string_view kAddressSpaceOverridesKey =
    "address_space_overrides";
constexpr std::string_view kRefusedConnectsKey = "refused_connects";
constexpr std::string_view kFailedCachePutsKey = "failed_cache_puts";
constexpr std::string_view kHttpCacheKey = "http_cache";
constexpr std::string_view kMemoryCache = "memory";
constexpr std::string_view kStorageKey = "storage";
constexpr std::string_view kWindowsFontsKey = "windows_fonts";
constexpr std::string_view kNetworkQualityKey = "network_quality";
constexpr std::string_view kHttpRttMsKey = "http_rtt_ms";
constexpr std::string_view kDownstreamThroughputKbpsKey =
    "downstream_throughput_kbps";
constexpr std::string_view kBrowserSaltKey = "browser_salt";
constexpr std::string_view kRendererSaltKeyKey = "renderer_salt_key";
constexpr size_t kNetworkQualityKeyCount = 4;

// The browser process draws its salt with RandIntInclusive(1, 21).
constexpr int kMaxBrowserSalt = 21;

std::optional<SPKIHashSet> ReadSPKIHashes(const base::Value& value) {
  if (!value.is_list()) {
    return std::nullopt;
  }
  SPKIHashSet hashes;
  for (const base::Value& entry : value.GetList()) {
    if (!entry.is_string()) {
      return std::nullopt;
    }
    const std::optional<net::HashValue> hash = net::HashValue::FromString(
        base::StrCat({"sha256/", entry.GetString()}));
    if (!hash) {
      return std::nullopt;
    }
    hashes.insert(hash->sha256hashvalue());
  }
  return hashes;
}

// Reads each entry as the text of a PEM file. An entry with no certificate is
// refused, and so is a certificate that //net cannot parse, where Chrome's own
// reading of its additional certificates drops it. Either way the caller's
// server would just fail later, with nothing to say why.
std::optional<bssl::ParsedCertificateList> ReadTrustAnchors(
    const base::Value& value) {
  if (!value.is_list()) {
    return std::nullopt;
  }
  bssl::ParsedCertificateList anchors;
  for (const base::Value& entry : value.GetList()) {
    if (!entry.is_string()) {
      return std::nullopt;
    }
    bssl::PEMTokenizer pem(entry.GetString(), kPemBlockTypes);
    if (!pem.GetNext()) {
      return std::nullopt;
    }
    do {
      std::shared_ptr<const bssl::ParsedCertificate> anchor =
          net::x509_util::CreateParsedCertificate(
              net::x509_util::CreateCryptoBuffer(pem.data()),
              /*errors=*/nullptr);
      if (!anchor) {
        return std::nullopt;
      }
      anchors.push_back(std::move(anchor));
    } while (pem.GetNext());
  }
  return anchors;
}

// Reads the origins the way Chrome reads --origin-to-force-quic-on in
// network_session_configurator::ParseCommandLineAndFieldTrials(), except that
// an entry that names no valid origin is refused. Chrome would keep it, and
// //net would then accept unknown roots for every host.
bool ReadOriginsToForceQuicOn(const base::Value& value,
                              SessionSettings& settings) {
  if (!value.is_list()) {
    return false;
  }
  for (const base::Value& entry : value.GetList()) {
    if (!entry.is_string()) {
      return false;
    }
    if (entry.GetString() == kEveryOrigin) {
      settings.force_quic_everywhere = true;
      continue;
    }
    const net::HostPortPair host_port =
        net::HostPortPair::FromString(entry.GetString());
    url::SchemeHostPort origin(url::kHttpsScheme, host_port.host(),
                               host_port.port());
    if (!origin.IsValid()) {
      return false;
    }
    settings.origins_to_force_quic_on.insert(std::move(origin));
  }
  return true;
}

// Reads "<address>:<port>", an IPv6 address in brackets.
std::optional<net::IPEndPoint> ReadEndPoint(std::string_view text) {
  const net::HostPortPair host_port = net::HostPortPair::FromString(text);
  const std::optional<net::IPAddress> address =
      net::IPAddress::FromIPLiteral(host_port.host());
  // Nothing listens on port 0, which is also what an entry without a valid port
  // comes to.
  if (!address || host_port.port() == 0) {
    return std::nullopt;
  }
  return net::IPEndPoint(*address, host_port.port());
}

// Reads the rules the way net::HostMappingRules::SetRulesFromString() does,
// except that a rule it cannot parse is refused. It would log that and go on
// without the rule, so the name would reach the real resolver.
bool ReadHostResolverRules(const base::Value& value,
                           SessionSettings& settings) {
  if (!value.is_string()) {
    return false;
  }
  net::HostMappingRules rules;
  if (!value.GetString().empty()) {
    for (std::string_view rule :
         base::SplitStringPiece(value.GetString(), ",", base::TRIM_WHITESPACE,
                                base::SPLIT_WANT_ALL)) {
      if (!rules.AddRuleFromString(rule)) {
        return false;
      }
    }
  }
  settings.host_resolver_rules = value.GetString();
  return true;
}

bool ReadAcceptCHViaALPS(const base::Value& value, SessionSettings& settings) {
  if (!value.is_dict()) {
    return false;
  }
  for (const auto [origin, frame] : value.GetDict()) {
    const GURL url(origin);
    if (!url.is_valid() || !frame.is_string()) {
      return false;
    }
    settings.accept_ch_via_alps[url::Origin::Create(url)] = frame.GetString();
  }
  return true;
}

// Reads what Chrome's --ip-address-space-overrides takes for an endpoint, whose
// ParseIPAddressSpace() knows these three spaces.
bool ReadAddressSpaceOverrides(const base::Value& value,
                               SessionSettings& settings) {
  if (!value.is_dict()) {
    return false;
  }
  for (const auto [endpoint, space] : value.GetDict()) {
    const std::optional<net::IPEndPoint> read = ReadEndPoint(endpoint);
    if (!read || !space.is_string()) {
      return false;
    }
    if (space.GetString() == "public") {
      settings.address_space_overrides[*read] =
          network::IPAddressSpace::kPublic;
    } else if (space.GetString() == "local") {
      settings.address_space_overrides[*read] = network::IPAddressSpace::kLocal;
    } else if (space.GetString() == "loopback") {
      settings.address_space_overrides[*read] =
          network::IPAddressSpace::kLoopback;
    } else {
      return false;
    }
  }
  return true;
}

// Reads each URL as a cache keys its entries, without its fragment. A put
// takes only a URL of HTTP or HTTPS, so any other names nothing and is refused.
bool ReadFailedCachePuts(const base::Value& value, SessionSettings& settings) {
  if (!value.is_list()) {
    return false;
  }
  for (const base::Value& entry : value.GetList()) {
    if (!entry.is_string()) {
      return false;
    }
    const GURL url(entry.GetString());
    if (!url.is_valid() || !url.SchemeIsHTTPOrHTTPS()) {
      return false;
    }
    settings.failed_cache_puts.insert(url.GetWithoutRef().spec());
  }
  return true;
}

std::optional<net::ProxyServer::Scheme> ReadProxyScheme(const GURL& url) {
  if (url.SchemeIs(url::kHttpScheme)) {
    return net::ProxyServer::SCHEME_HTTP;
  }
  if (url.SchemeIs(url::kHttpsScheme)) {
    return net::ProxyServer::SCHEME_HTTPS;
  }
  if (url.SchemeIs(kSocks5Scheme)) {
    return net::ProxyServer::SCHEME_SOCKS5;
  }
  return std::nullopt;
}

// Reads the proxy as the one entry of Chrome's --proxy-server, which comes to
// the same rules, except that a URL may also hold what to answer the proxy
// with. //net has no use for anything else in a URL, so that is a mistake here,
// and so is any scheme but those named. Credentials too long for SOCKS5 are
// refused, because RFC 1929 has one byte for each length.
bool ReadProxy(const base::Value& value, SessionSettings& settings) {
  if (!value.is_string()) {
    return false;
  }
  const GURL url(value.GetString());
  if (!url.is_valid() || !url.has_host() || url.IntPort() == 0 ||
      url.has_query() || url.has_ref() ||
      (url.has_path() && url.GetPath() != "/")) {
    return false;
  }
  const std::optional<net::ProxyServer::Scheme> scheme = ReadProxyScheme(url);
  if (!scheme) {
    return false;
  }
  const net::ProxyServer server = net::ProxyServer::FromSchemeHostAndPort(
      *scheme, url.GetHost(), url.GetPort());
  if (!server.is_valid()) {
    return false;
  }
  if (url.has_username() || url.has_password()) {
    if (*scheme == net::ProxyServer::SCHEME_SOCKS5) {
      // RFC 1929 sends bytes, so each escape stands for its own byte. What HTTP
      // uses keeps an escape that is not valid UTF-8 as text.
      Socks5Credentials credentials{
          base::UnescapeBinaryURLComponent(url.GetUsername()),
          base::UnescapeBinaryURLComponent(url.GetPassword())};
      if (credentials.username.size() > kMaxSocks5CredentialSize ||
          credentials.password.size() > kMaxSocks5CredentialSize) {
        return false;
      }
      settings.socks5_credentials = std::move(credentials);
    } else {
      std::u16string username;
      std::u16string password;
      net::GetIdentityFromURL(url, &username, &password);
      settings.proxy_credentials.emplace(username, password);
    }
  }
  net::ProxyConfig::ProxyRules& rules = settings.proxy_config.proxy_rules();
  rules.type = net::ProxyConfig::ProxyRules::Type::PROXY_LIST;
  rules.single_proxies.SetSingleProxyChain(net::ProxyChain(server));
  return true;
}

// Reads the estimate and the salts, all of which it needs. An estimate below 0,
// which Chrome's estimator takes for none, or a salt that Chrome cannot draw is
// refused.
std::optional<NetworkQuality> ReadNetworkQuality(const base::Value& value) {
  if (!value.is_dict() || value.GetDict().size() != kNetworkQualityKeyCount) {
    return std::nullopt;
  }
  const base::DictValue& dict = value.GetDict();
  const std::optional<int> http_rtt_ms = dict.FindInt(kHttpRttMsKey);
  const std::optional<int> downstream_throughput_kbps =
      dict.FindInt(kDownstreamThroughputKbpsKey);
  const std::optional<int> browser_salt = dict.FindInt(kBrowserSaltKey);
  const std::string* const renderer_salt_key =
      dict.FindString(kRendererSaltKeyKey);
  if (!http_rtt_ms || *http_rtt_ms < 0 || !downstream_throughput_kbps ||
      *downstream_throughput_kbps < 0 || !browser_salt || *browser_salt < 1 ||
      *browser_salt > kMaxBrowserSalt || !renderer_salt_key) {
    return std::nullopt;
  }
  NetworkQuality quality;
  quality.http_rtt = base::Milliseconds(*http_rtt_ms);
  quality.downstream_throughput_kbps = *downstream_throughput_kbps;
  quality.browser_salt = static_cast<uint8_t>(*browser_salt);
  quality.renderer_salt_key = *renderer_salt_key;
  return quality;
}

// Only an absolute path can be a directory, so "memory" never names one. A NUL
// would cut the path short, because that is where base::FilePath stops.
bool ReadHttpCache(const base::Value& value, SessionSettings& settings) {
  if (!value.is_string()) {
    return false;
  }
  const std::string& cache = value.GetString();
  if (cache == kMemoryCache) {
    settings.http_cache_in_memory = true;
    return true;
  }
  const base::FilePath directory = base::FilePath::FromUTF8Unsafe(cache);
  if (cache.find('\0') != std::string::npos || !directory.IsAbsolute()) {
    return false;
  }
  settings.http_cache_directory = directory;
  return true;
}

std::optional<base::FilePath> ReadDirectory(const base::Value& value) {
  if (!value.is_string()) {
    return std::nullopt;
  }
  const std::string& path = value.GetString();
  base::FilePath directory = base::FilePath::FromUTF8Unsafe(path);
  if (path.find('\0') != std::string::npos || !directory.IsAbsolute()) {
    return std::nullopt;
  }
  return directory;
}

}  // namespace

SessionSettings::SessionSettings() = default;
SessionSettings::SessionSettings(SessionSettings&&) = default;
SessionSettings& SessionSettings::operator=(SessionSettings&&) = default;
SessionSettings::~SessionSettings() = default;

std::optional<SessionSettings> ParseSessionSettings(std::string_view json) {
  const std::optional<base::DictValue> dict =
      base::JSONReader::ReadDict(json, base::JSON_PARSE_RFC);
  if (!dict || dict->FindInt(kVersionKey) != MITTO_SETTINGS_VERSION) {
    return std::nullopt;
  }

  SessionSettings settings;
  for (const auto [key, value] : *dict) {
    if (key == kVersionKey) {
      continue;
    }
    if (key == kAdditionalTrustAnchorsKey) {
      std::optional<bssl::ParsedCertificateList> anchors =
          ReadTrustAnchors(value);
      if (!anchors) {
        return std::nullopt;
      }
      settings.additional_trust_anchors = std::move(*anchors);
      continue;
    }
    if (key == kAcceptLanguageKey) {
      // //net CHECKs the value of each header it adds.
      if (!value.is_string() ||
          !net::HttpUtil::IsValidHeaderValue(value.GetString())) {
        return std::nullopt;
      }
      settings.accept_language = value.GetString();
      continue;
    }
    if (key == kUserAgentKey) {
      // The same goes for this one.
      if (!value.is_string() ||
          !net::HttpUtil::IsValidHeaderValue(value.GetString())) {
        return std::nullopt;
      }
      settings.user_agent = value.GetString();
      continue;
    }
    if (key == kProxyKey) {
      if (!ReadProxy(value, settings)) {
        return std::nullopt;
      }
      continue;
    }
    if (key == kOriginsToForceQuicOnKey) {
      if (!ReadOriginsToForceQuicOn(value, settings)) {
        return std::nullopt;
      }
      continue;
    }
    if (key == kDnsNameserverKey) {
      if (value.is_string()) {
        settings.dns_nameserver = ReadEndPoint(value.GetString());
      }
      if (!settings.dns_nameserver) {
        return std::nullopt;
      }
      continue;
    }
    if (key == kHostResolverRulesKey) {
      if (!ReadHostResolverRules(value, settings)) {
        return std::nullopt;
      }
      continue;
    }
    if (key == kAcceptCHViaALPSKey) {
      if (!ReadAcceptCHViaALPS(value, settings)) {
        return std::nullopt;
      }
      continue;
    }
    if (key == kAddressSpaceOverridesKey) {
      if (!ReadAddressSpaceOverrides(value, settings)) {
        return std::nullopt;
      }
      continue;
    }
    if (key == kRefusedConnectsKey) {
      if (!value.is_int() || value.GetInt() < 0) {
        return std::nullopt;
      }
      settings.refused_connects = value.GetInt();
      continue;
    }
    if (key == kFailedCachePutsKey) {
      if (!ReadFailedCachePuts(value, settings)) {
        return std::nullopt;
      }
      continue;
    }
    if (key == kHttpCacheKey) {
      if (!ReadHttpCache(value, settings)) {
        return std::nullopt;
      }
      continue;
    }
    if (key == kStorageKey) {
      settings.storage_directory = ReadDirectory(value);
      if (!settings.storage_directory) {
        return std::nullopt;
      }
      continue;
    }
    if (key == kWindowsFontsKey) {
      settings.windows_fonts_directory = ReadDirectory(value);
      if (!settings.windows_fonts_directory) {
        return std::nullopt;
      }
      continue;
    }
    if (key == kNetworkQualityKey) {
      settings.network_quality = ReadNetworkQuality(value);
      if (!settings.network_quality) {
        return std::nullopt;
      }
      continue;
    }
    if (key != kIgnoreCertificateErrorsSPKIListKey) {
      return std::nullopt;
    }
    std::optional<SPKIHashSet> hashes = ReadSPKIHashes(value);
    if (!hashes) {
      return std::nullopt;
    }
    settings.ignore_certificate_errors_spki_list = std::move(*hashes);
  }
  return settings;
}

}  // namespace mitto
