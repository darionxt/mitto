/*
 * Copyright (C) 2010 Google Inc. All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are
 * met:
 *
 *     * Redistributions of source code must retain the above copyright
 * notice, this list of conditions and the following disclaimer.
 *     * Redistributions in binary form must reproduce the above
 * copyright notice, this list of conditions and the following disclaimer
 * in the documentation and/or other materials provided with the
 * distribution.
 *     * Neither the name of Google Inc. nor the names of its
 * contributors may be used to endorse or promote products derived from
 * this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
 * "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
 * LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
 * A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
 * OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
 * SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
 * LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
 * DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
 * THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
 * OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

#include "mitto/dom/form_submission.h"

#include <string>
#include <string_view>
#include <utility>

#include "base/containers/span.h"
#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/content_security_policy.h"
#include "mitto/dom/create_window.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event.h"
#include "mitto/dom/form_control_attributes.h"
#include "mitto/dom/form_data.h"
#include "mitto/dom/form_data_encoder.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/frame_navigation.h"
#include "mitto/dom/html_anchor_element.h"
#include "mitto/dom/html_form_control_element.h"
#include "mitto/dom/html_form_element.h"
#include "mitto/dom/html_parser_idioms.h"
#include "mitto/dom/window.h"
#include "mitto/encoding/text_codec.h"
#include "mitto/encoding/text_encoding_registry.h"
#include "mitto/is_potentially_trustworthy.h"
#include "url/url_constants.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

namespace {

// Document::BaseTarget(): the target of the first base element that has one,
// in tree order.
const std::u16string* BaseTarget(const Document& document) {
  for (const Node* node = document.FirstChild(); node;
       node = node->NextInTree(&document)) {
    if (!node->IsElementNode()) {
      continue;
    }
    const auto* const element = static_cast<const Element*>(node);
    if (element->HasHTMLTagName(u"base")) {
      if (const std::u16string* target = element->FindAttribute(u"target")) {
        return target;
      }
    }
  }
  return nullptr;
}

// FrameLoadRequest::CleanNavigationTarget(): a target that may hold markup
// left open is a new window's.
std::u16string CleanNavigationTarget(std::u16string target) {
  if (target.find_first_of(u"\n\r\t") != std::u16string::npos &&
      target.find(u'<') != std::u16string::npos) {
    return u"_blank";
  }
  return target;
}

}  // namespace

// static
FormSubmission::Attributes FormSubmission::Attributes::Of(
    const HTMLFormElement& form) {
  Attributes attributes;
  if (const std::u16string* const action = form.FindAttribute(u"action")) {
    attributes.ParseAction(*action);
  }
  if (const std::u16string* const target = form.FindAttribute(u"target")) {
    attributes.target = *target;
  }
  if (const std::u16string* const method = form.FindAttribute(u"method")) {
    attributes.UpdateMethodType(*method);
  }
  if (const std::u16string* const type = form.FindAttribute(u"enctype")) {
    attributes.UpdateEncodingType(*type);
  }
  if (const std::u16string* const charset =
          form.FindAttribute(u"accept-charset")) {
    attributes.accept_charset = *charset;
  }
  return attributes;
}

void FormSubmission::Attributes::ParseAction(std::u16string_view value) {
  action = std::u16string(StripHTMLSpaces(value));
}

void FormSubmission::Attributes::UpdateEncodingType(std::u16string_view type) {
  encoding_type = std::u16string(ParseFormEncodingType(type));
}

void FormSubmission::Attributes::UpdateMethodType(std::u16string_view type) {
  const std::u16string_view parsed = ParseFormMethod(type);
  method = parsed == u"post"     ? SubmitMethod::kPost
           : parsed == u"dialog" ? SubmitMethod::kDialog
                                 : SubmitMethod::kGet;
}

FormSubmission::FormSubmission(std::optional<std::u16string> result)
    : method_(SubmitMethod::kDialog), result_(std::move(result)) {}

FormSubmission::FormSubmission(SubmitMethod method,
                               GURL action,
                               Element* source_element,
                               Window* target_window,
                               FrameLoadType load_type,
                               Window* origin_window,
                               NavigationPolicy navigation_policy,
                               bool user_gesture,
                               bool from_trusted_event,
                               network::SourceLocation source_location,
                               std::optional<std::string> post_body,
                               std::string post_content_type)
    : method_(method),
      action_(std::move(action)),
      source_element_(source_element),
      target_window_(target_window),
      load_type_(load_type),
      origin_window_(origin_window),
      navigation_policy_(navigation_policy),
      user_gesture_(user_gesture),
      from_trusted_event_(from_trusted_event),
      source_location_(std::move(source_location)),
      post_body_(std::move(post_body)),
      post_content_type_(std::move(post_content_type)) {}

FormSubmission::~FormSubmission() = default;

// static
FormSubmission* FormSubmission::Create(HTMLFormElement& form,
                                       const Event* event,
                                       Element* submitter) {
  Attributes copied_attributes = Attributes::Of(form);

  // The submit button's override of the form's attributes.
  HTMLFormControlElement* submit_button = nullptr;
  if (submitter && submitter->IsHTMLElement() &&
      static_cast<HTMLElement*>(submitter)->IsFormControlElement()) {
    submit_button = static_cast<HTMLFormControlElement*>(submitter);
  }
  if (submit_button) {
    if (const std::u16string* const value =
            submit_button->FindAttribute(u"formaction")) {
      copied_attributes.ParseAction(*value);
    }
    if (const std::u16string* const value =
            submit_button->FindAttribute(u"formenctype")) {
      copied_attributes.UpdateEncodingType(*value);
    }
    if (const std::u16string* const value =
            submit_button->FindAttribute(u"formmethod")) {
      copied_attributes.UpdateMethodType(*value);
    }
    if (const std::u16string* const value =
            submit_button->FindAttribute(u"formtarget")) {
      copied_attributes.target = *value;
    }
  }

  if (copied_attributes.method == SubmitMethod::kDialog) {
    return bindings::MakeGarbageCollected<FormSubmission>(
        submit_button ? submit_button->ResultForDialogSubmit()
                      : std::optional<std::u16string>(std::u16string()));
  }

  Document& document = form.GetDocument();
  Window* const window = document.DefaultView();
  if (!window) {
    return nullptr;
  }
  GURL action_url =
      document.CompleteUrl(copied_attributes.action.empty()
                               ? std::u16string_view(document.UrlForBinding())
                               : std::u16string_view(copied_attributes.action));
  // The window's upgrade-insecure-requests makes an insecure http: action
  // https:, whose port, if it gives one other than 80, stays.
  if ((window->InsecureRequestPolicy() & kUpgradeInsecureRequests) &&
      action_url.SchemeIs(url::kHttpScheme) &&
      !network::IsUrlPotentiallyTrustworthy(action_url)) {
    GURL::Replacements upgrade;
    upgrade.SetSchemeStr(url::kHttpsScheme);
    if (action_url.IntPort() == 80) {
      upgrade.SetPortStr("443");
    }
    action_url = action_url.ReplaceComponents(upgrade);
  }

  const bool is_mailto_form = action_url.SchemeIs(url::kMailToScheme);
  bool is_multi_part_form = false;
  std::u16string encoding_type = copied_attributes.encoding_type;
  if (copied_attributes.method == SubmitMethod::kPost) {
    is_multi_part_form = copied_attributes.IsMultiPartForm();
    if (is_multi_part_form && is_mailto_form) {
      encoding_type = u"application/x-www-form-urlencoded";
      is_multi_part_form = false;
    }
  }
  const std::string named_encoding =
      is_mailto_form
          ? std::string(kUtf8EncodingName)
          : form_data_encoder::EncodingFromAcceptCharset(
                copied_attributes.accept_charset, document.Encoding());
  // EncodingForFormSubmission(): UTF-8 for UTF-16.
  const std::string data_encoding(ClosestByteBasedEquivalent(named_encoding));
  FormData* const dom_form_data =
      form.ConstructEntryList(submit_button, data_encoding);
  if (!dom_form_data) {
    return nullptr;
  }
  // Its formdata listeners may have moved the form into another document,
  // whose window then submits it and whose frame looks for the target, as
  // Blink reads form->GetDocument() again.
  Window* const origin_window = form.GetDocument().DefaultView();
  if (!origin_window) {
    return nullptr;
  }
  // The form's own method as its formdata listeners left it, which decides
  // how the entries are written, as Blink's Create() reads the form's
  // attributes_, which ParseAttribute() keeps, after the entry list, while
  // the submission's method is the one that it copied before.
  const SubmitMethod form_method = Attributes::Of(form).method;

  // A POST submission's body, as Blink's Create() makes it: a multipart one
  // with its boundary, or the entries written as the form's own method and
  // enctype say, and its Content-Type. A mailto: action's would go in its URL
  // (AppendMailtoPostFormDataToURL()), where a Page navigates no more than to
  // any other URL that is not HTTP, HTTPS or blob:.
  std::optional<std::string> post_body;
  std::string post_content_type;
  if (copied_attributes.method == SubmitMethod::kPost) {
    if (is_multi_part_form) {
      FormData::MultipartBody body = dom_form_data->EncodeMultiPartFormData();
      post_content_type = base::StrCat(
          {base::UTF16ToUTF8(encoding_type), "; boundary=", body.boundary});
      post_body = std::move(body.bytes);
    } else {
      post_body = dom_form_data->EncodeFormData(
          form_method != SubmitMethod::kGet && encoding_type == u"text/plain"
              ? form_data_encoder::EncodingType::kTextPlain
              : form_data_encoder::EncodingType::kFormUrlEncoded);
      post_content_type = base::UTF16ToUTF8(encoding_type);
    }
  }

  // A GET submission's entries are its action's query, as the form's own
  // method decides how they are written, as Blink's does.
  if (copied_attributes.method != SubmitMethod::kPost &&
      !action_url.SchemeIs(url::kJavaScriptScheme)) {
    const std::string query = dom_form_data->EncodeFormData(
        form_method != SubmitMethod::kGet && encoding_type == u"text/plain"
            ? form_data_encoder::EncodingType::kTextPlain
            : form_data_encoder::EncodingType::kFormUrlEncoded);
    // EncodedFormData::FlattenToString(): the bytes as Latin-1, which
    // KURL::SetQuery() writes in UTF-8, without tabs and line breaks, which a
    // text/plain body has, and without a leading question mark.
    bool saw_error = false;
    const std::u16string flattened =
        NewTextCodec(kWindows1252EncodingName)
            ->Decode(base::as_byte_span(query), FlushBehavior::kDataEof,
                     /*stop_on_error=*/false, saw_error);
    std::u16string cleaned;
    for (const char16_t c : flattened) {
      if (c != u'\t' && c != u'\n' && c != u'\r') {
        cleaned += c;
      }
    }
    std::u16string_view query_without_mark(cleaned);
    if (query_without_mark.starts_with(u'?')) {
      query_without_mark.remove_prefix(1);
    }
    const std::string query_utf8 = base::UTF16ToUTF8(query_without_mark);
    GURL::Replacements replacements;
    replacements.SetQueryStr(query_utf8);
    action_url = action_url.ReplaceComponents(replacements);
  }

  // The activating event's policy, of the click under a DOMActivate, where a
  // script's event leaves the policy to a sandbox that withholds pop-ups.
  const bool untrusted_event = event && !event->IsTrusted();
  const bool trusted_event = event && event->IsTrusted();
  if (event && event->UnderlyingEvent()) {
    event = event->UnderlyingEvent();
  }
  const NavigationPolicy navigation_policy =
      NavigationPolicyForFrame(NavigationPolicyFromEvent(event, *origin_window),
                               untrusted_event, *origin_window);

  FrameLoadRequest frame_request;
  frame_request.url = action_url;
  frame_request.reason = copied_attributes.method == SubmitMethod::kPost
                             ? ClientNavigationReason::kFormSubmissionPost
                             : ClientNavigationReason::kFormSubmissionGet;
  frame_request.source_element = submit_button
                                     ? static_cast<Element*>(submit_button)
                                     : static_cast<Element*>(&form);
  frame_request.origin_window = origin_window;
  // Before a new window uses it up.
  frame_request.user_gesture = HasUserGesture(*origin_window);
  frame_request.from_trusted_event = trusted_event;
  // GetEffectiveTarget(): the target, else, or for an empty one, the
  // document's base target.
  std::u16string target_or_base_target;
  if (!copied_attributes.target.empty()) {
    target_or_base_target = copied_attributes.target;
  } else if (const std::u16string* const base = BaseTarget(document)) {
    target_or_base_target = *base;
  }
  target_or_base_target =
      CleanNavigationTarget(std::move(target_or_base_target));
  // The form's rel, as a link's. Its noreferrer holds for a new window alone:
  // for a frame that is there, Navigate() makes a new FrameLoadRequest from
  // the ResourceRequest that Create() kept, with the referrer that the
  // document's policy makes, so Chrome 157 sends Referer and Origin.
  const WindowFeatures features =
      RelWindowFeatures(form, target_or_base_target);

  // FindOrCreateFrameForNavigation(): a policy of another tab or window lets
  // the user's action override any target, and the form's own frame asks for
  // it. Otherwise any name of no frame, _blank among them, opens a new
  // window, which Chrome's pop-up blocker refuses without the user's
  // activation, unless the Session allows pop-ups, and then nothing
  // navigates. The Page program's own window has no frame, and names itself
  // alone.
  Window* target_window = origin_window;
  if (navigation_policy == NavigationPolicy::kCurrentTab) {
    if (Frame* const frame = origin_window->GetFrame()) {
      const FrameForNavigation found = FindOrCreateFrameForNavigation(
          *frame, target_or_base_target, action_url, features,
          WindowContainerType::kNormal);
      target_window = found.frame ? found.frame->DomWindow() : nullptr;
      // WebContentsImpl::CreateNewWindow(): a new window with no opener,
      // which the form's renderer cannot reach, Chrome's browser loads at
      // once, with the form's method and body and the referrer of the request
      // that found it, but no place in a script, as LoadURLWithParams() has
      // none, before the form's frame checks its sandbox, and the submission
      // has no frame to navigate.
      if (found.new_window && !found.frame->Opener()) {
        FrameLoadRequest load = frame_request;
        load.post_body = post_body;
        load.post_content_type = post_content_type;
        if (features.noreferrer) {
          load.referrer_policy = FetchReferrerPolicy::kNoReferrer;
        }
        LoadWindowWithNoOpener(*target_window, load);
        target_window = nullptr;
      }
    } else if (!target_or_base_target.empty() &&
               !base::EqualsCaseInsensitiveASCII(target_or_base_target,
                                                 u"_self") &&
               !base::EqualsCaseInsensitiveASCII(target_or_base_target,
                                                 u"_top") &&
               !base::EqualsCaseInsensitiveASCII(target_or_base_target,
                                                 u"_parent")) {
      target_window = nullptr;
    }
  }

  // Apply replacement now, before any async steps, as the result may change.
  FrameLoadType load_type = FrameLoadType::kStandard;
  if (target_window && NavigationShouldReplaceCurrentHistoryEntry(
                           *target_window, frame_request)) {
    load_type = FrameLoadType::kReplaceCurrentItem;
  }

  return bindings::MakeGarbageCollected<FormSubmission>(
      copied_attributes.method, std::move(action_url),
      frame_request.source_element, target_window, load_type, origin_window,
      navigation_policy, frame_request.user_gesture, trusted_event,
      ContentSecurityPolicy::CaptureSourceLocation(*origin_window),
      std::move(post_body), std::move(post_content_type));
}

void FormSubmission::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(source_element_);
  visitor->Trace(target_window_);
  visitor->Trace(origin_window_);
}

void FormSubmission::Navigate() {
  Window* const target_window = target_window_.Get();
  Window* const origin_window = origin_window_.Get();
  if (!target_window || !origin_window || target_window->LostFrame()) {
    return;
  }
  FrameLoadRequest frame_request;
  frame_request.url = action_;
  frame_request.reason = method_ == SubmitMethod::kPost
                             ? ClientNavigationReason::kFormSubmissionPost
                             : ClientNavigationReason::kFormSubmissionGet;
  frame_request.source_element = source_element_.Get();
  frame_request.origin_window = origin_window;
  frame_request.source_location = source_location_;
  frame_request.user_gesture = user_gesture_;
  frame_request.from_trusted_event = from_trusted_event_;
  frame_request.navigation_policy = navigation_policy_;
  frame_request.post_body = post_body_;
  frame_request.post_content_type = post_content_type_;
  mitto::Navigate(*target_window, frame_request, load_type_);
}

}  // namespace mitto
