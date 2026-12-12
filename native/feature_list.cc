#include "mitto/feature_list.h"

#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/check.h"
#include "base/feature_list.h"
#include "base/metrics/field_trial.h"
#include "base/metrics/field_trial_params.h"
#include "base/no_destructor.h"
#include "base/strings/string_util.h"
#include "net/base/features.h"
#include "net/http/structured_headers.h"

namespace mitto {

namespace {

// A study of the variations seed that every installation of each Persona's
// Chrome draws the same group of, with that group's parameters and the
// features it turns on, as chrome.txt beside the Baselines shows. Chrome's
// variations make a field trial of it, and a feature reads its parameters
// from that trial, so a feature that has parameters is turned on this way.
struct SeedLaunch {
  std::string_view study;
  std::string_view group;
  base::FieldTrialParams params;
  std::vector<const base::Feature*> features;
};

}  // namespace

void InitFeatureList() {
  // These are the features' own name fields, and not strings, because //base
  // ignores a name it does not know. A feature that upstream renames or removes
  // stops the build instead of quietly going back to its default.
  // tests/parity/test_net_features.py compares this file with the features in
  // chrome.txt beside the Baselines. See docs/baselines.md.
  const std::vector<std::string_view> enable_features = {
      // The features in //net that the Chrome behind the Baselines has on, as
      // chrome.txt beside them shows, with no parameters. A source build has
      // StructuredHeadersInRust off. The Engine Release has the others on,
      // where an older Chrome Release got them from the seed. No Parity Check
      // can see these, because they are about what a server sends back, what
      // the HTTP cache does with it and when QUIC drops its cached server
      // configurations.
      // ConfigureQuicHints is one more that chrome.txt has on. It is stated
      // per Session instead, by the function of that name.
      net::structured_headers::kStructuredHeadersInRust.name,
      net::features::kHttpCacheZstdCompression.name,
      net::features::kHttpCacheZstdDecompression.name,
      net::features::kIgnoreQuicCryptoConfigMemoryPressure.name,

      // The features that decide what the ClientHello holds. Each one defaults
      // to this state in //net. No study in the variations seed behind the
      // Baselines names any of them, so they are not field trials today. They
      // are stated so that a new default in //net cannot change what mitto
      // sends without a Parity Check failing.
      net::features::kAlpsForHttp2.name,
      net::features::kUseNewAlpsCodepointHttp2.name,
      net::features::kTlsGreaseSigalgs.name,
      net::features::kTLSTrustAnchorIDs.name,
      net::features::kNonMtcTrustAnchorIDs.name,

      // The same for QUIC's handshake. QuicSessionPool adds this feature's
      // parameter quic_options, whose default is the ORIG in
      // google_connection_options. A study changes that parameter for about 3%
      // of Chrome installations. See docs/baselines.md.
      net::features::kTryQuicByDefault.name,
  };
  const std::vector<std::string_view> disable_features = {
      // More that decide what the ClientHello holds, in the same way.
      net::features::kVerifyMTCs.name,
      net::features::kAddTLSServerHandshakePadding.name,
      net::features::kIgnoreIpMatching.name,

      // No Parity Check can see this one, because early data needs a resumed
      // connection, and Baselines hold fresh ones. docs/capture.md has what
      // real Chrome does.
      net::features::kEnableTLS13EarlyData.name,
  };
  const std::vector<SeedLaunch> launches = {
      // How a connection over TCP finds its addresses and races IPv6 against
      // IPv4. A connection that TLS goes over starts on the addresses of a
      // stale answer in the host cache while it asks DNS again, racing them
      // against the new answer. The IPv4 attempt starts 100 ms after the IPv6
      // one instead of 300 ms, or 1.1 times the server's round trip time where
      // //net has one, held between 50 ms and 1.5 s. The answers to each DNS
      // query go to the connection as they come.
      {
          .study = "OptimisticDnsForTcp",
          .group = "OptimisticDns_AdjustIPv6_100ms_IPv6RTT_1_1",
          .params =
              {
                  {"IPv6FallbackMax", "1500ms"},
                  {"IPv6FallbackMin", "50ms"},
                  {"IPv6FallbackRTTMultiplier", "1.1"},
                  {"fallback_time", "100ms"},
                  {"use_stale_connectors", "true"},
              },
          .features =
              {
                  &net::features::kAdjustIPv6FallbackTime,
                  &net::features::kEnableIntermediateDnsResults,
                  &net::features::kIPv6FallbackBasedOnRTT,
                  &net::features::kOptimisticDnsForTcp,
              },
      },
  };

  // A field trial needs a FieldTrialList for as long as the process.
  static base::NoDestructor<base::FieldTrialList> field_trial_list;
  auto feature_list = std::make_unique<base::FeatureList>();
  feature_list->InitFromCommandLine(base::JoinString(enable_features, ","),
                                    base::JoinString(disable_features, ","));
  for (const SeedLaunch& launch : launches) {
    // The parameters go first, as they can only be given to a field trial
    // whose group nothing has read yet.
    CHECK(base::AssociateFieldTrialParams(
        std::string(launch.study), std::string(launch.group), launch.params));
    base::FieldTrial* trial =
        base::FieldTrialList::CreateFieldTrial(launch.study, launch.group);
    CHECK(trial);
    for (const base::Feature* feature : launch.features) {
      feature_list->RegisterFieldTrialOverride(
          feature->name, base::FeatureList::OVERRIDE_ENABLE_FEATURE, trial);
    }
  }
  base::FeatureList::SetInstance(std::move(feature_list));
  // A feature reads its parameters through its field trial, so each feature of
  // a launch has to be on with the launch's parameters.
  for (const SeedLaunch& launch : launches) {
    for (const base::Feature* feature : launch.features) {
      base::FieldTrialParams params;
      CHECK(base::GetFieldTrialParamsByFeature(*feature, &params))
          << feature->name;
      CHECK(params == launch.params) << feature->name;
    }
  }
}

}  // namespace mitto
