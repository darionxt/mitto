// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: services/network/public/cpp/content_security_policy/csp_source_list.cc

#include "mitto/csp_source_list.h"

#include <algorithm>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <vector>

#include "base/containers/flat_set.h"
#include "mitto/csp_source.h"
#include "url/third_party/mozilla/url_parse.h"
#include "url/url_constants.h"

namespace mitto::network {

namespace {

bool AllowFromSources(const GURL& url,
                      const std::vector<CSPSource>& sources,
                      const CSPSource& self_source,
                      bool has_followed_redirect) {
  return std::ranges::any_of(sources, [&](const CSPSource& source) {
    return CheckCSPSource(source, url, self_source,
                          CSPSourceContext::kContentSecurityPolicy,
                          has_followed_redirect);
  });
}

// Removes from `a` what `b` does not hold.
void IntersectNonces(base::flat_set<std::string>& a,
                     const base::flat_set<std::string>& b) {
  base::EraseIf(a, [&b](const std::string& s) { return !b.contains(s); });
}

// Removes from `a` what `b` does not hold.
void IntersectHashes(base::flat_set<IntegrityMetadata>& a,
                     const base::flat_set<IntegrityMetadata>& b) {
  base::EraseIf(a, [&b](const IntegrityMetadata& h) { return !b.contains(h); });
}

bool IsScriptDirective(CSPDirectiveName directive) {
  return directive == CSPDirectiveName::kScriptSrc ||
         directive == CSPDirectiveName::kScriptSrcV2 ||
         directive == CSPDirectiveName::kScriptSrcAttr ||
         directive == CSPDirectiveName::kScriptSrcElem ||
         directive == CSPDirectiveName::kDefaultSrc;
}

bool IsStyleDirective(CSPDirectiveName directive) {
  return directive == CSPDirectiveName::kStyleSrc ||
         directive == CSPDirectiveName::kStyleSrcAttr ||
         directive == CSPDirectiveName::kStyleSrcElem ||
         directive == CSPDirectiveName::kDefaultSrc;
}

bool AllowAllInline(CSPDirectiveName directive, const CSPSourceList& source) {
  return source.allow_inline && source.hashes.empty() &&
         source.nonces.empty() &&
         (!IsScriptDirective(directive) || !source.allow_dynamic);
}

void AddSourceSchemesToSet(base::flat_set<std::string>& set,
                           const CSPSource& source) {
  set.emplace(source.scheme);
  if (source.scheme == url::kHttpScheme) {
    set.emplace(url::kHttpsScheme);
  } else if (source.scheme == url::kWsScheme) {
    set.emplace(url::kWssScheme);
  }
}

base::flat_set<std::string> IntersectSchemesOnly(
    const std::vector<CSPSource>& list_a,
    const std::vector<CSPSource>& list_b) {
  base::flat_set<std::string> schemes_a;
  for (const CSPSource& source_a : list_a) {
    if (CSPSourceIsSchemeOnly(source_a)) {
      AddSourceSchemesToSet(schemes_a, source_a);
    }
  }

  base::flat_set<std::string> intersection;
  for (const CSPSource& source_b : list_b) {
    if (CSPSourceIsSchemeOnly(source_b)) {
      if (schemes_a.contains(source_b.scheme)) {
        AddSourceSchemesToSet(intersection, source_b);
      } else if (source_b.scheme == url::kHttpScheme &&
                 schemes_a.contains(url::kHttpsScheme)) {
        intersection.emplace(url::kHttpsScheme);
      } else if (source_b.scheme == url::kWsScheme &&
                 schemes_a.contains(url::kWssScheme)) {
        intersection.emplace(url::kWssScheme);
      }
    }
  }

  return intersection;
}

using SourceKey =
    std::tuple<std::string, std::string, int, std::string, bool, bool>;

SourceKey KeyOf(const CSPSource& source) {
  return {source.scheme,
          source.host,
          source.port,
          source.path,
          source.is_host_wildcard,
          source.is_port_wildcard};
}

// Each source of `sources` once, in its first place.
std::vector<CSPSource> UniqueSources(const std::vector<CSPSource>& sources) {
  std::set<SourceKey> seen;
  std::vector<CSPSource> unique;
  for (const CSPSource& source : sources) {
    if (seen.insert(KeyOf(source)).second) {
      unique.push_back(source);
    }
  }
  return unique;
}

// The list's sources with `self`'s scheme where they have none, and *, and
// 'self' but for an opaque origin, as sources.
std::vector<CSPSource> ExpandSchemeStarAndSelf(const CSPSourceList& source_list,
                                               const CSPSource* self) {
  std::vector<CSPSource> result;
  for (const CSPSource& item : source_list.sources) {
    CSPSource new_item = item;
    if (new_item.scheme.empty() && self && !self->scheme.empty()) {
      new_item.scheme = self->scheme;
    }
    result.push_back(std::move(new_item));
  }

  if (source_list.allow_star) {
    result.emplace_back(url::kFtpScheme, "", url::PORT_UNSPECIFIED, "", false,
                        false);
    result.emplace_back(url::kWsScheme, "", url::PORT_UNSPECIFIED, "", false,
                        false);
    result.emplace_back(url::kHttpScheme, "", url::PORT_UNSPECIFIED, "", false,
                        false);
    if (self && !self->scheme.empty()) {
      result.emplace_back(self->scheme, "", url::PORT_UNSPECIFIED, "", false,
                          false);
    }
  }

  if (source_list.allow_self && self && !self->scheme.empty() &&
      !self->host.empty()) {
    result.push_back(*self);
  }
  return result;
}

std::vector<CSPSource> IntersectSources(
    const CSPSourceList& source_list_a,
    const std::vector<CSPSource>& source_list_b,
    const CSPSource* self) {
  const base::flat_set<std::string> schemes =
      IntersectSchemesOnly(source_list_a.sources, source_list_b);

  std::vector<CSPSource> normalized;

  // The schemes, but a secure one beside its insecure one.
  for (const std::string& scheme : schemes) {
    if ((scheme != url::kHttpsScheme || !schemes.contains(url::kHttpScheme)) &&
        (scheme != url::kWssScheme || !schemes.contains(url::kWsScheme))) {
      normalized.emplace_back(scheme, "", url::PORT_UNSPECIFIED, "", false,
                              false);
    }
  }

  // Each source once and each intersection once, where upstream takes each
  // pair and keeps what each makes: the next policy's intersection would
  // otherwise take each copy again, so that a few policies of overlapping
  // sources would make a list too long to hold, and repeated sources would
  // make many pairs of one. The subsumption that follows is the same.
  std::set<SourceKey> seen;
  const std::vector<CSPSource> sources_b = UniqueSources(source_list_b);
  for (const CSPSource& source_a :
       UniqueSources(ExpandSchemeStarAndSelf(source_list_a, self))) {
    if (schemes.contains(source_a.scheme)) {
      continue;
    }

    for (const CSPSource& source_b : sources_b) {
      // A host source that its scheme's source subsumes adds nothing.
      if (schemes.contains(source_b.scheme)) {
        continue;
      }
      if (std::optional<CSPSource> local_match =
              CSPSourcesIntersect(source_a, source_b);
          local_match && seen.insert(KeyOf(*local_match)).second) {
        normalized.push_back(std::move(*local_match));
      }
    }
  }
  return normalized;
}

bool UrlSourceListSubsumes(const std::vector<CSPSource>& source_list_a,
                           const std::vector<CSPSource>& source_list_b) {
  // No sources stand for 'none'.
  if (source_list_a.empty() || source_list_b.empty()) {
    return source_list_b.empty();
  }

  // One of `source_list_a` subsumes each of `source_list_b`.
  return std::ranges::all_of(source_list_b, [&](const CSPSource& source_b) {
    return std::ranges::any_of(source_list_a, [&](const CSPSource& source_a) {
      return CSPSourceSubsumes(source_a, source_b);
    });
  });
}

}  // namespace

CSPCheckResult CheckCSPSourceList(const CSPSourceList& source_list,
                                  const GURL& url,
                                  const CSPSource& self_source,
                                  bool has_followed_redirect) {
  // * matches the network schemes and the scheme of the protected resource.
  // Others, custom ones too, have to be listed.
  // https://w3c.github.io/webappsec-csp/#match-url-to-source-expression
  if (source_list.allow_star) {
    if (url.SchemeIsHTTPOrHTTPS()) {
      return CSPCheckResult::Allowed();
    }
    if (!self_source.scheme.empty() && url.SchemeIs(self_source.scheme)) {
      return CSPCheckResult::Allowed();
    }
  }

  if (source_list.allow_self &&
      CheckCSPSource(self_source, url, self_source,
                     CSPSourceContext::kContentSecurityPolicy,
                     has_followed_redirect)) {
    return CSPCheckResult::Allowed();
  }

  if (AllowFromSources(url, source_list.sources, self_source,
                       has_followed_redirect)) {
    return CSPCheckResult::Allowed();
  }

  if (source_list.allow_star) {
    if (url.SchemeIsWSOrWSS()) {
      return CSPCheckResult::AllowedOnlyIfWildcardMatchesWs();
    }
    if (url.SchemeIs("ftp")) {
      return CSPCheckResult::Blocked();
    }
  }

  return CSPCheckResult::Blocked();
}

bool CSPSourceListSubsumes(
    const CSPSourceList& source_list_a,
    const std::vector<const CSPSourceList*>& source_list_b,
    CSPDirectiveName directive,
    const CSPSource* origin_b) {
  if (source_list_b.empty()) {
    return false;
  }

  auto it = source_list_b.begin();
  bool allow_inline_b = (*it)->allow_inline;
  bool allow_eval_b = (*it)->allow_eval;
  bool allow_dynamic_b = (*it)->allow_dynamic;
  bool allow_unsafe_hashes_b = (*it)->allow_unsafe_hashes;
  bool is_hash_or_nonce_present_b =
      !(*it)->nonces.empty() || !(*it)->hashes.empty();
  base::flat_set<std::string> nonces_b((*it)->nonces);
  base::flat_set<IntegrityMetadata> hashes_b((*it)->hashes);

  std::vector<CSPSource> normalized_sources_b =
      ExpandSchemeStarAndSelf(**it, origin_b);

  ++it;
  for (; it != source_list_b.end(); ++it) {
    // 'unsafe-inline' counts for nothing beside hashes, nonces or
    // 'strict-dynamic'.
    allow_inline_b = allow_inline_b && (*it)->allow_inline;
    allow_eval_b = allow_eval_b && (*it)->allow_eval;
    allow_dynamic_b = allow_dynamic_b && (*it)->allow_dynamic;
    allow_unsafe_hashes_b = allow_unsafe_hashes_b && (*it)->allow_unsafe_hashes;
    is_hash_or_nonce_present_b =
        is_hash_or_nonce_present_b &&
        (!(*it)->nonces.empty() || !(*it)->hashes.empty());
    IntersectNonces(nonces_b, base::flat_set<std::string>((*it)->nonces));
    IntersectHashes(hashes_b, base::flat_set<IntegrityMetadata>((*it)->hashes));
    normalized_sources_b =
        IntersectSources(**it, normalized_sources_b, origin_b);
  }

  // A nonce that `source_list_b` asks for asks `source_list_a` for one, which
  // need not be the same.
  if (!nonces_b.empty() && source_list_a.nonces.empty()) {
    return false;
  }

  // `source_list_a` holds each hash that `source_list_b` asks for.
  if (!hashes_b.empty()) {
    const base::flat_set<IntegrityMetadata> hashes_a(source_list_a.hashes);
    for (const IntegrityMetadata& hash : hashes_b) {
      if (!hashes_a.contains(hash)) {
        return false;
      }
    }
  }

  if (IsScriptDirective(directive) || IsStyleDirective(directive)) {
    if (!source_list_a.allow_eval && allow_eval_b) {
      return false;
    }
    if (!source_list_a.allow_unsafe_hashes && allow_unsafe_hashes_b) {
      return false;
    }

    const bool allow_all_inline_b =
        allow_inline_b && !is_hash_or_nonce_present_b &&
        (!IsScriptDirective(directive) || !allow_dynamic_b);
    if (!AllowAllInline(directive, source_list_a) && allow_all_inline_b) {
      return false;
    }
  }

  if (IsScriptDirective(directive) &&
      (source_list_a.allow_dynamic || allow_dynamic_b)) {
    // Then `source_list_b` has 'strict-dynamic' if `source_list_a` has not.
    if (!source_list_a.allow_dynamic) {
      return false;
    }
    // 'strict-dynamic' ignores the sources, so `source_list_b` subsumes only
    // with it or with no sources.
    return allow_dynamic_b || normalized_sources_b.empty();
  }

  // The embedder's 'self' stands for the embedded document's origin.
  return UrlSourceListSubsumes(ExpandSchemeStarAndSelf(source_list_a, origin_b),
                               normalized_sources_b);
}

std::string ToString(const CSPSourceList& source_list) {
  const bool is_none = !source_list.allow_self && !source_list.allow_star &&
                       source_list.sources.empty();
  if (is_none) {
    return "'none'";
  }
  if (source_list.allow_star) {
    return "*";
  }

  std::string text;
  if (source_list.allow_self) {
    text = "'self'";
  }
  for (const CSPSource& source : source_list.sources) {
    if (!text.empty()) {
      text += " ";
    }
    text += ToString(source);
  }
  return text;
}

}  // namespace mitto::network
