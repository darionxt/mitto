// Copyright (C) 2004, 2007, 2008, 2011, 2012 Apple Inc. All rights reserved.
// Copyright (C) 2012 Research In Motion Limited. All rights reserved.
// Copyright (C) 2008, 2009, 2011 Google Inc. All rights reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE INC. ``AS IS'' AND ANY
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

#include "mitto/dom/pending_script.h"

#include <utility>

#include "base/check.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/render_blocking_resource_manager.h"
#include "mitto/dom/script_element_base.h"
#include "mitto/dom/window.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-object.h"

namespace mitto {

// Upstream: third_party/blink/renderer/platform/weborigin/kurl.cc
std::string ElidedUrl(const GURL& url) {
  const std::string& spec = url.possibly_invalid_spec();
  if (spec.size() <= 1024) {
    return spec;
  }
  return base::StrCat(
      {spec.substr(0, 511), "...", spec.substr(spec.size() - 510)});
}

std::string HeaderBytesToUtf8(std::string_view bytes) {
  std::u16string characters;
  characters.reserve(bytes.size());
  for (const char byte : bytes) {
    characters.push_back(static_cast<unsigned char>(byte));
  }
  return base::UTF16ToUTF8(characters);
}

PendingScript::PendingScript(ScriptElementBase& element)
    : element_(&element.AsElement()),
      original_element_document_(&element.AsElement().GetDocument()),
      original_window_(element.AsElement().GetDocument().DefaultView()) {}

PendingScript::~PendingScript() = default;

void PendingScript::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(element_);
  visitor->Trace(original_element_document_);
  visitor->Trace(original_window_);
}

void PendingScript::WatchForLoad(base::OnceClosure on_ready) {
  DCHECK(!IsWatchingForLoad());
  on_ready_ = std::move(on_ready);
  if (IsReady()) {
    std::move(on_ready_).Run();
  }
}

bool PendingScript::IsEligibleForLowPriorityAsyncScriptExecution() const {
  return false;
}

void PendingScript::PendingScriptFinished() {
  if (IsWatchingForLoad()) {
    std::move(on_ready_).Run();
  }
}

void PendingScript::ExecuteScriptBlock() {
  Element* const element = element_.Get();
  const bool is_external = IsExternal();
  const bool is_module = IsModule();
  Window* const original_window = original_window_.Get();
  Document* const original_document = original_element_document_.Get();
  Dispose();
  if (!element) {
    return;
  }
  // A script that has moved to another context or document does not run, nor
  // one in a document that no frame shows.
  Document& document = element->GetDocument();
  Window* const window = document.DefaultView();
  if (!window || !window->HasContext() || window != original_window ||
      &document != original_document) {
    return;
  }
  // Step 2 of execute the script element: a script that is null fires
  // error.
  if (!HasScript()) {
    ToScriptElement(*element)->DispatchErrorEvent();
    return;
  }
  {
    // Step 3: a script from a file, or a module script, cannot write into
    // its document unless the document was opened for it: the HTML
    // Standard's ignore-destructive-writes counter.
    const IgnoreDestructiveWriteCountIncrementer ignore_destructive_writes(
        is_external || is_module ? &document : nullptr);
    // Step 4: a classic script is the current script while it runs, and a
    // module script leaves none.
    Element* const current_script = is_module ? nullptr : element;
    document.PushCurrentScript(current_script);
    {
      // In the context of the document's window, which the script enters, as
      // V8ScriptRunner has it, whichever window's function inserted the
      // element.
      v8::Isolate* const isolate = v8::Isolate::GetCurrent();
      const v8::HandleScope handle_scope(isolate);
      v8::Local<v8::Context> context;
      if (window->ToV8(isolate)->GetCreationContext(isolate).ToLocal(
              &context)) {
        const v8::Context::Scope context_scope(context);
        RunScript();
      }
    }
    document.PopCurrentScript(current_script);
  }
  // Step 6.
  if (is_external) {
    ToScriptElement(*element)->DispatchLoadEvent();
  }
}

void PendingScript::Dispose() {
  StopWatchingForLoad();
  DisposeInternal();
  // Rendering is no longer blocked on the element, as Blink's Dispose()
  // unblocks it, which running the script does first.
  if (Element* const element = element_.Get()) {
    if (RenderBlockingResourceManager* const manager =
            element->GetDocument().GetRenderBlockingResourceManager()) {
      manager->RemovePendingScript(*element);
    }
  }
  element_ = nullptr;
}

}  // namespace mitto
