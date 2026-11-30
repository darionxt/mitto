// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

// The transform of a frame's XML document by its xml-stylesheet processing
// instruction of XSLT, as Blink's DocumentXSLT runs it: the parser stops at
// the first such processing instruction before the root element and keeps the
// source as it comes (transform_source.h), the processing instruction loads
// its sheet, and once the document has finished parsing and the sheet has
// loaded, whichever is later, the sheet transforms the source and the frame
// commits the result as a new document in place of this one, at its URL, in a
// new window of its origin, with Chrome's warning of the deprecation in its
// console. A transform that fails leaves the document as it is. A document
// that is itself a result transforms no more.
//
// Upstream: third_party/blink/renderer/core/xml/document_xslt.h
// Upstream: third_party/blink/renderer/core/xml/document_xslt.cc

#ifndef MITTO_DOM_DOCUMENT_XSLT_H_
#define MITTO_DOM_DOCUMENT_XSLT_H_

namespace mitto {

class Document;
class ProcessingInstruction;

class DocumentXslt {
 public:
  DocumentXslt() = delete;

  // ProcessingInstructionInsertedIntoDocument(): a processing instruction of
  // an XSLT sheet of a frame's document listens for its DOMContentLoaded.
  static void ProcessingInstructionInsertedIntoDocument(
      Document& document,
      ProcessingInstruction& pi);
  // ProcessingInstructionRemovedFromDocument(): it listens no more.
  static void ProcessingInstructionRemovedFromDocument(
      Document& document,
      ProcessingInstruction& pi);
  // SheetLoaded(): `pi`'s sheet has loaded, or failed: the document's first
  // such sheet transforms it if it has finished parsing.
  static void SheetLoaded(Document& document, ProcessingInstruction& pi);
  // DOMContentLoadedListener::Invoke(), as the document's DOMContentLoaded
  // starts: its first such sheet transforms it if it has loaded.
  static void DidFinishParsing(Document& document);

 private:
  // FindXSLStyleSheet(): the first processing instruction of an XSLT sheet
  // among the document's children.
  static ProcessingInstruction* FindXslStyleSheet(Document& document);
  // ApplyXSLTransform().
  static void ApplyXslTransform(Document& document, ProcessingInstruction& pi);
};

}  // namespace mitto

#endif  // MITTO_DOM_DOCUMENT_XSLT_H_
