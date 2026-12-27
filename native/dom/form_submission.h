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

// A form's submission, as Blink's FormSubmission makes it: the method,
// action, target, encoding type and accept-charset of the form, which its
// submit button overrides; the entry list in the encoding that accept-charset
// or the document names, which a GET submission puts in the action's query;
// a dialog's result; and the window that it navigates, with the navigation
// that a task runs once the form has planned it (html_form_element.h).
//
// A POST submission's body goes with its navigation through the Session,
// multipart, urlencoded or text/plain, with its Content-Type. Chrome's browser
// checks the navigation to a URL that is not javascript: against the
// document's CSP form-action, which the Page checks where the Session would
// start it (frame_loader.cc), and its redirects too, which a Page lets go, a
// Known Gap of #503.
//
// Upstream: third_party/blink/renderer/core/loader/form_submission.h
// Upstream: third_party/blink/renderer/core/loader/form_submission.cc

#ifndef MITTO_DOM_FORM_SUBMISSION_H_
#define MITTO_DOM_FORM_SUBMISSION_H_

#include <optional>
#include <string>
#include <string_view>

#include "mitto/content_security_policy.h"
#include "mitto/dom/frame_loader.h"
#include "mitto/dom/navigation_policy.h"
#include "url/gurl.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Element;
class Event;
class HTMLFormElement;
class Window;

class FormSubmission final : public cppgc::GarbageCollected<FormSubmission> {
 public:
  enum class SubmitMethod { kGet, kPost, kDialog };

  // What the form's content attributes say of its submission, as Blink's
  // Attributes keeps them, which the submit button's override.
  struct Attributes {
    SubmitMethod method = SubmitMethod::kGet;
    // The action without its leading and trailing HTML spaces.
    std::u16string action;
    std::u16string target;
    std::u16string encoding_type = u"application/x-www-form-urlencoded";
    std::u16string accept_charset;

    // The form's.
    static Attributes Of(const HTMLFormElement& form);
    void ParseAction(std::u16string_view value);
    void UpdateEncodingType(std::u16string_view type);
    void UpdateMethodType(std::u16string_view type);
    bool IsMultiPartForm() const {
      return encoding_type == u"multipart/form-data";
    }
  };

  // Blink's Create(): the submission of `form` by `submitter`, a submit
  // button or null, for `event`, if any. Its entry list's formdata event runs
  // listeners.
  static FormSubmission* Create(HTMLFormElement& form,
                                const Event* event,
                                Element* submitter);

  // A dialog submission's, which closes the dialog with `result`, which
  // leaves its returnValue for none.
  explicit FormSubmission(std::optional<std::u16string> result);
  FormSubmission(SubmitMethod method,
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
                 std::string post_content_type);
  ~FormSubmission();

  void Trace(cppgc::Visitor* visitor) const;

  SubmitMethod Method() const { return method_; }
  const GURL& Action() const { return action_; }
  const std::optional<std::u16string>& Result() const { return result_; }
  // The current window of the frame that it navigates, or null for none.
  Window* TargetWindow() const { return target_window_.Get(); }

  // Blink's Navigate(): the navigation of the target's frame, unless that
  // window has lost its frame since. One whose activating click asked for a
  // new tab or window goes there, which the form's own frame then asks for, if
  // the user's activation lets one open (navigation_policy.h).
  void Navigate();

 private:
  SubmitMethod method_ = SubmitMethod::kDialog;
  GURL action_;
  std::optional<std::u16string> result_;
  cppgc::Member<Element> source_element_;
  cppgc::WeakMember<Window> target_window_;
  FrameLoadType load_type_ = FrameLoadType::kStandard;
  cppgc::WeakMember<Window> origin_window_;
  NavigationPolicy navigation_policy_ = NavigationPolicy::kCurrentTab;
  // Whether the form's frame had transient user activation as it was
  // submitted, and whether an event of the user's submitted it.
  bool user_gesture_ = false;
  bool from_trusted_event_ = false;
  // Where the submission began, which the browser's form-action check names.
  network::SourceLocation source_location_;
  // A POST's body and its Content-Type, which go with its navigation.
  std::optional<std::string> post_body_;
  std::string post_content_type_;
};

}  // namespace mitto

#endif  // MITTO_DOM_FORM_SUBMISSION_H_
