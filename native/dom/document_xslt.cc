// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/document_xslt.h"

#include <optional>
#include <string>
#include <utility>

#include "mitto/dom/document.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/processing_instruction.h"
#include "mitto/dom/window.h"
#include "mitto/dom/xslt_processor.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {

// static
void DocumentXslt::ProcessingInstructionInsertedIntoDocument(
    Document& document,
    ProcessingInstruction& pi) {
  if (!pi.IsXSL() || !document.DefaultView()) {
    return;
  }
  pi.SetListensForXslt(true);
}

// static
void DocumentXslt::ProcessingInstructionRemovedFromDocument(
    Document& document,
    ProcessingInstruction& pi) {
  pi.SetListensForXslt(false);
}

// static
void DocumentXslt::SheetLoaded(Document& document, ProcessingInstruction& pi) {
  if (document.GetParsingState() != Document::ParsingState::kParsing &&
      !pi.IsLoading() && !document.IsXsltResult() &&
      FindXslStyleSheet(document) == &pi) {
    ApplyXslTransform(document, pi);
  }
}

// static
void DocumentXslt::DidFinishParsing(Document& document) {
  // Each processing instruction that listens checks that it is the first,
  // which transforms the document only once.
  if (document.IsXsltResult()) {
    return;
  }
  ProcessingInstruction* const pi = FindXslStyleSheet(document);
  if (!pi || !pi->ListensForXslt() || pi->IsLoading()) {
    return;
  }
  ApplyXslTransform(document, *pi);
}

// static
ProcessingInstruction* DocumentXslt::FindXslStyleSheet(Document& document) {
  for (Node* node = document.FirstChild(); node; node = node->NextSibling()) {
    if (node->GetNodeType() == Node::kProcessingInstructionNode) {
      auto* const pi = static_cast<ProcessingInstruction*>(node);
      if (pi->IsXSL()) {
        return pi;
      }
    }
  }
  return nullptr;
}

// static
void DocumentXslt::ApplyXslTransform(Document& document,
                                     ProcessingInstruction& pi) {
  Window* const window = document.DefaultView();
  Frame* const frame = window ? window->GetFrame() : nullptr;
  if (!frame) {
    return;
  }
  // XSLTProcessor::Create() with the processing instruction's feature, whose
  // warning of the deprecation is the constructor's.
  const cppgc::Persistent<XSLTProcessor> processor =
      XSLTProcessor::CreateForProcessingInstruction(document);
  processor->SetXSLStyleSheet(pi.XslSheet());
  std::u16string mime_type;
  std::u16string result;
  std::optional<std::u16string> encoding;
  if (!processor->TransformToString(document, mime_type, result, encoding)) {
    return;
  }
  // CreateDocumentFromSource() with a frame: text/plain is parsed as XHTML,
  // with the text in a <pre>.
  if (mime_type == u"text/plain") {
    mime_type = u"application/xhtml+xml";
    result = TextAsXhtmlDocument(std::move(result));
  }
  frame->CommitXsltResult(std::move(result), mime_type, encoding);
}

}  // namespace mitto
