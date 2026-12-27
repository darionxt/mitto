// Copyright (C) 2010 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright (C) 2006, 2008, 2010 Apple Inc. All rights reserved.
// Copyright (C) 2010 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Upstream: third_party/blink/renderer/core/html/forms/search_input_type.cc
// Upstream: third_party/blink/renderer/core/html/forms/text_control_inner_elements.cc

#include "mitto/dom/search_input_type.h"

#include <algorithm>
#include <string>

#include "base/functional/bind.h"
#include "base/time/time.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event.h"
#include "mitto/dom/event_loop.h"
#include "mitto/dom/html_div_element.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/keyboard_event.h"
#include "mitto/dom/shadow_element_utils.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/window_tasks.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {

SearchInputType::SearchInputType(HTMLInputElement& element)
    : BaseTextInputType(Type::kSearch, element) {}

void SearchInputType::HandleKeydownEvent(KeyboardEvent& event) {
  if (!GetElement().IsDisabledOrReadOnly() && event.Key() == u"Escape" &&
      !GetElement().InnerEditorValue().empty()) {
    GetElement().SetValueForUser(std::u16string());
    GetElement().OnSearch();
    event.SetDefaultHandled();
    return;
  }
  BaseTextInputType::HandleKeydownEvent(event);
}

void SearchInputType::StartSearchEventTimer() {
  const uint64_t timer = ++search_event_timer_;
  WindowTasks* const tasks = GetElement().GetDocument().GetTasks();
  if (!tasks) {
    return;
  }
  const size_t length = GetElement().InnerEditorValue().length();
  if (!length) {
    tasks->PostTask(
        TaskType::kUserInteraction,
        base::BindOnce(&HTMLInputElement::OnSearch,
                       cppgc::Persistent<HTMLInputElement>(&GetElement())));
    return;
  }

  // After typing the first key, we wait 500ms.
  // After the second key, 400ms, then 300, then 200 from then on.
  const int step = static_cast<int>(std::min<size_t>(length, 4)) - 1;
  tasks->PostDelayedTask(
      TaskType::kUserInteraction,
      base::BindOnce(
          [](const cppgc::Persistent<SearchInputType>& type, uint64_t timer) {
            if (type->search_event_timer_ == timer) {
              type->GetElement().OnSearch();
            }
          },
          cppgc::Persistent<SearchInputType>(this), timer),
      base::Milliseconds(500 - 100 * step));
}

void SearchInputType::DispatchSearchEvent() {
  ++search_event_timer_;
  bindings::EventInit init;
  init.bubbles = true;
  const cppgc::Persistent<Event> event(Event::Create(u"search", init));
  event->SetTrusted(true);
  GetElement().DispatchEvent(event.Get());
}

void SearchInputType::DidSetValueByUserEdit() {
  UpdateCancelButtonVisibility();

  // If the incremental attribute is set, then dispatch the search event
  if (GetElement().FindAttribute(u"incremental")) {
    StartSearchEventTimer();
  }
  BaseTextInputType::DidSetValueByUserEdit();
}

bool SearchInputType::NeedsContainer() const {
  return true;
}

void SearchInputType::CreateShadowSubtree(ShadowRoot& root) {
  BaseTextInputType::CreateShadowSubtree(root);
  // SearchFieldCancelButtonElement. What a press of it does comes with input
  // (roadmap, M9).
  HTMLDivElement* const cancel_button =
      HTMLDivElement::Create(GetElement().GetDocument());
  cancel_button->SetShadowPseudoId(u"-webkit-search-cancel-button");
  cancel_button->SetAttributeWithoutValidation(u"id", kIdSearchClearButton);
  // It is after the box of the inner editor, before the arrow of a list.
  Element& container = *root.GetElementById(kIdTextFieldContainer);
  if (Node* const next =
          root.GetElementById(kIdEditingViewPort)->NextSibling()) {
    container.ParserInsertBefore(cancel_button, *next);
  } else {
    container.ParserAppendChild(cancel_button);
  }
}

void SearchInputType::UpdateView() {
  BaseTextInputType::UpdateView();
  UpdateCancelButtonVisibility();
}

void SearchInputType::UpdateCancelButtonVisibility() {
  const ShadowRoot* const root = GetElement().UserAgentShadowRoot();
  Element* const button =
      root ? root->GetElementById(kIdSearchClearButton) : nullptr;
  if (button) {
    button->SetInlineStyleProperties(GetElement().Value().empty()
                                         ? u"opacity: 0; pointer-events: none"
                                         : u"");
  }
}

}  // namespace mitto
