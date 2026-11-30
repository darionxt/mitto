// Copyright 2026 The Chromium Authors
// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/html/parser/fragment_parser.cc
// Upstream: third_party/blink/renderer/core/sanitizer/sanitizer_api.cc

#include "mitto/dom/fragment_parser.h"

#include <utility>
#include <variant>

#include "base/check.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_names.h"
#include "mitto/dom/html_tree_builder.h"
#include "mitto/dom/sanitizer_builtins.h"
#include "mitto/dom/trusted_html_parser_options.h"

namespace mitto {

namespace {

// Blink's SanitizerFromOptions(): the configuration that the options name, or
// the built-in default of `mode`.
std::optional<SanitizerConfiguration> ConfigurationFromOptions(
    const HtmlSettingOptions& options,
    SanitizerConfiguration::Mode mode,
    bindings::ExceptionState& exception_state) {
  if (options.vetted_sanitizer) {
    return *options.vetted_sanitizer;
  }
  if (!options.sanitizer_init) {
    return Sanitizer::ConfigurationFrom(nullptr, mode, exception_state);
  }
  const bindings::SanitizerOrSanitizerConfigOrSanitizerPresets& init =
      *options.sanitizer_init;
  if (Sanitizer* const* const sanitizer = std::get_if<Sanitizer*>(&init)) {
    return (*sanitizer)->configuration();
  }
  if (const auto* const config =
          std::get_if<bindings::SanitizerConfig>(&init)) {
    return Sanitizer::ConfigurationFrom(config, mode, exception_state);
  }
  // The only preset, "default", which the bindings checked.
  return SanitizerBuiltins::DefaultSafe();
}

// Blink's SanitizerAPI::AllowMutatingRootElement(): in safe mode, not a
// script element of HTML or SVG.
bool AllowMutatingRootElement(SanitizerConfiguration::Mode mode,
                              const Element& context) {
  if (mode == SanitizerConfiguration::Mode::kUnsafe) {
    return true;
  }
  return !(context.LocalName() == u"script" &&
           (context.NamespaceURI() == html_names::kXhtmlNamespace ||
            context.NamespaceURI() == html_names::kSvgNamespace));
}

}  // namespace

HtmlSettingOptions::HtmlSettingOptions() = default;

HtmlSettingOptions::HtmlSettingOptions(const bindings::SetHTMLOptions& options)
    : sanitizer_init(options.sanitizer) {}

HtmlSettingOptions::HtmlSettingOptions(
    const bindings::SetHTMLUnsafeOptions& options)
    : run_scripts(options.run_scripts), sanitizer_init(options.sanitizer) {}

HtmlSettingOptions::HtmlSettingOptions(
    const bindings::ParseHTMLUnsafeOptions& options)
    : sanitizer_init(options.sanitizer) {}

HtmlSettingOptions::HtmlSettingOptions(const TrustedHTMLParserOptions& options)
    : run_scripts(options.RunScripts()),
      vetted_sanitizer(options.EffectiveSanitizer()
                           ? &*options.EffectiveSanitizer()
                           : nullptr) {}

HtmlSettingOptions::HtmlSettingOptions(const HtmlSettingOptions&) = default;
HtmlSettingOptions& HtmlSettingOptions::operator=(const HtmlSettingOptions&) =
    default;
HtmlSettingOptions::~HtmlSettingOptions() = default;

std::optional<StreamingSanitizer> CreateStreamingSanitizer(
    SanitizerConfiguration::Mode mode,
    const HtmlSettingOptions& options,
    bindings::ExceptionState& exception_state) {
  if (mode == SanitizerConfiguration::Mode::kUnsafe &&
      !options.WillSanitize()) {
    return std::nullopt;
  }
  std::optional<SanitizerConfiguration> configuration =
      ConfigurationFromOptions(options, mode, exception_state);
  if (!configuration) {
    return std::nullopt;
  }
  return StreamingSanitizer::Create(*std::move(configuration), mode);
}

std::optional<NodeVector> ParseFragmentForHTMLMethod(
    Element& context,
    std::u16string_view markup,
    SanitizerConfiguration::Mode mode,
    const HtmlSettingOptions& options,
    bindings::ExceptionState& exception_state) {
  return ParseFragmentForHTMLMethod(context, context.CustomElementRegistry(),
                                    markup, mode, options, exception_state);
}

std::optional<NodeVector> ParseFragmentForHTMLMethod(
    Element& context,
    CustomElementRegistry* registry,
    std::u16string_view markup,
    SanitizerConfiguration::Mode mode,
    const HtmlSettingOptions& options,
    bindings::ExceptionState& exception_state) {
  std::optional<StreamingSanitizer> sanitizer =
      CreateStreamingSanitizer(mode, options, exception_state);
  if (exception_state.HadException()) {
    return std::nullopt;
  }
  if (sanitizer && !AllowMutatingRootElement(mode, context)) {
    return std::nullopt;
  }
  // FragmentParserConfig::ForContainer(): HTML in any document, with
  // declarative shadow roots; runScripts leaves the scripts neither the
  // parser's nor already started, as kAllowScriptingContentAndDoNotMark-
  // AlreadyStarted does.
  HtmlParserOptions parser_options = FragmentParserOptions(context);
  parser_options.include_shadow_roots = true;
  parser_options.sanitizer = sanitizer ? &*sanitizer : nullptr;
  // A parse that sanitizes is inert, of no registry, as Blink's
  // ForceInertTemplate::kForce leaves it.
  parser_options.fragment_registry = sanitizer ? nullptr : registry;
  return ParseHtmlFragment(context, markup, parser_options,
                           options.run_scripts
                               ? FragmentScripts::kRunnable
                               : FragmentScripts::kAlreadyStarted);
}

}  // namespace mitto
