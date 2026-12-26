// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/editing/commands/document_exec_command.cc
// Upstream: third_party/blink/renderer/core/editing/commands/editing_commands_utilities.cc

#include <string>
#include <string_view>

#include "base/auto_reset.h"
#include "base/strings/strcat.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/idl_conversions.h"
#include "mitto/dom/document.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/editor_command.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event_queue_scope.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/html_element_factory.h"
#include "mitto/dom/trusted_types_util.h"
#include "mitto/dom/window.h"
#include "mitto/page_messages.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"

namespace mitto {
namespace {

// Whether a document of this type has commands, or else it throws.
bool CheckType(const Document& document,
               std::string_view method,
               bindings::ExceptionState& exception_state) {
  if (document.IsHTMLDocument() ||
      document.ContentType() == u"application/xhtml+xml") {
    return true;
  }
  exception_state.ThrowDOMException(
      "InvalidStateError",
      base::StrCat({method, " is only supported on HTML documents."}));
  return false;
}

// Edits work in a body of an html element.
void TidyUpHTMLStructure(Document& document) {
  // IsEditable() needs up-to-date ComputedStyle.
  document.UpdateStyleAndLayoutTree();
  Element* const current_root = document.DocumentElement();
  const bool needs_valid_structure =
      IsEditable(document) || (current_root && IsEditable(*current_root));
  if (!needs_valid_structure ||
      (current_root && IsHTMLElementNamed(*current_root, u"html"))) {
    return;
  }
  // We ensure only "the root is <html>."
  // documentElement as rootEditableElement is problematic.  So we move
  // non-<html> root elements under <body>, and the <body> works as
  // rootEditableElement.
  if (Window* const window = document.DefaultView()) {
    window->AddConsoleMessage(
        ConsoleLevel::kWarning,
        "document.execCommand() doesn't work with an invalid HTML structure. "
        "It is corrected automatically.");
  }

  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::TryCatch try_catch(isolate);
  bindings::ExceptionState exception_state(isolate);
  Element* const root = CreateHTMLElement(document, u"html");
  if (current_root && IsHTMLElementNamed(*current_root, u"head")) {
    root->AppendChild(current_root, exception_state);
  }
  Element* const body =
      current_root && (IsHTMLElementNamed(*current_root, u"body") ||
                       IsHTMLElementNamed(*current_root, u"frameset"))
          ? current_root
          : CreateHTMLElement(document, u"body");
  if (document.DocumentElement() && body != document.DocumentElement()) {
    body->AppendChild(document.DocumentElement(), exception_state);
  }
  root->AppendChild(body, exception_state);
  document.AppendChild(root, exception_state);
}

}  // namespace

bool Document::ExecCommand(const std::u16string& command_name,
                           bool show_ui,
                           const bindings::TrustedString& value,
                           bindings::ExceptionState& exception_state) {
  if (!CheckType(*this, "execCommand", exception_state)) {
    return false;
  }

  // We don't allow recursive |execCommand()| to protect against attack code.
  // Recursive call of |execCommand()| could be happened by moving iframe
  // with script triggered by insertion, e.g. <iframe src="javascript:...">
  // <iframe onload="...">. This usage is valid as of the specification
  // although, it isn't common use case, rather it is used as attack code.
  if (is_running_exec_command_) {
    if (window_) {
      window_->AddConsoleMessage(
          ConsoleLevel::kWarning,
          "We don't execute document.execCommand() this time, because it is "
          "called recursively.");
    }
    return false;
  }
  const base::AutoReset<bool> execute_scope(&is_running_exec_command_, true);

  // Postpone synchronous events, which can execute scripts and change
  // DOM tree against implementation assumption.
  const EventQueueScope event_queue_scope;
  TidyUpHTMLStructure(*this);
  const EditorCommand command(*this, command_name);
  std::u16string compliant;
  const std::u16string& checked_value =
      command.IsValueInterpretedAsHTML()
          ? TrustedTypesCheckForHTML(value, TrustedTypesContextOf(*this),
                                     "Document", "execCommand", compliant,
                                     exception_state)
          : value.value;
  return !exception_state.HadException() && command.Execute(checked_value);
}

bool Document::QueryCommandEnabled(const std::u16string& command_name,
                                   bindings::ExceptionState& exception_state) {
  return CheckType(*this, "queryCommandEnabled", exception_state) &&
         EditorCommand(*this, command_name).IsEnabled();
}

bool Document::QueryCommandIndeterm(const std::u16string& command_name,
                                    bindings::ExceptionState& exception_state) {
  return CheckType(*this, "queryCommandIndeterm", exception_state) &&
         EditorCommand(*this, command_name).GetState() ==
             EditingTriState::kMixed;
}

bool Document::QueryCommandState(const std::u16string& command_name,
                                 bindings::ExceptionState& exception_state) {
  return CheckType(*this, "queryCommandState", exception_state) &&
         EditorCommand(*this, command_name).GetState() ==
             EditingTriState::kTrue;
}

bool Document::QueryCommandSupported(
    const std::u16string& command_name,
    bindings::ExceptionState& exception_state) {
  return CheckType(*this, "queryCommandSupported", exception_state) &&
         EditorCommand(*this, command_name).IsSupported();
}

std::u16string Document::QueryCommandValue(
    const std::u16string& command_name,
    bindings::ExceptionState& exception_state) {
  return CheckType(*this, "queryCommandValue", exception_state)
             ? EditorCommand(*this, command_name).GetValue()
             : std::u16string();
}

}  // namespace mitto
