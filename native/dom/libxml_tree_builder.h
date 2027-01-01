// Copyright (C) 2000 Peter Kelly (pmk@post.com)
// Copyright (C) 2005, 2006, 2008, 2014 Apple Inc. All rights reserved.
// Copyright (C) 2006 Alexey Proskuryakov (ap@webkit.org)
// Copyright (C) 2007 Samuel Weinig (sam@webkit.org)
// Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2008 Holger Hans Peter Freyther
// Copyright (C) 2008 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2005, 2006, 2007 Apple Inc. All rights reserved.
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.
//
// Builds a document's tree, or a fragment's, from XML on libxml2, as Blink's
// XMLDocumentParser drives it: the parser of a navigation's XML, and of
// DOMParser's and SVG documents where XMLRustForNonXslt is off, as every
// Persona's variations seed has it. libxml2's errors are Blink's, from its
// own messages, and leave the parse going until libxml2 stops reading; the
// block of the errors goes in once the input has ended.
//
// libxml2 reads each piece as it comes and calls back what it read. The
// builder keeps those calls in order and plays them back as the parser pumps
// it, as Blink keeps them while a script holds the parser back
// (PendingCallbacks), so a script element whose end tag libxml2 read stops
// the playback until it has run.
//
// External entities and DTDs are never loaded (XMLNoExternalEntities), and
// libxml2 opens no file: its input callbacks give nothing but what an XSLT
// parse, whose XmlDocumentParserScope names a document, loads through that
// document's window, as Blink's OpenFunc() does.
//
// Upstream: third_party/blink/renderer/core/xml/parser/xml_document_parser.cc
// Upstream: third_party/blink/renderer/core/xml/parser/xml_document_parser.h

#ifndef MITTO_DOM_LIBXML_TREE_BUILDER_H_
#define MITTO_DOM_LIBXML_TREE_BUILDER_H_

#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "base/containers/circular_deque.h"
#include "base/memory/raw_ptr.h"
#include "mitto/dom/markup_position.h"
#include "mitto/dom/node.h"
#include "mitto/dom/xml_dom_builder.h"
#include "v8/include/cppgc/macros.h"

typedef struct _xmlDoc xmlDoc;
typedef struct _xmlParserCtxt xmlParserCtxt;

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class DocumentFragment;
class Element;
class HtmlTreeBuilderReferences;

class LibxmlTreeBuilder final : public XmlReader {
 public:
  // For the document that `references` holds, which has no children. With
  // `scripts_already_started`, as for a document of DOMParser or of no
  // window, the script elements it makes never run.
  LibxmlTreeBuilder(HtmlTreeBuilderReferences& references,
                    bool scripts_already_started);
  LibxmlTreeBuilder(const LibxmlTreeBuilder&) = delete;
  LibxmlTreeBuilder& operator=(const LibxmlTreeBuilder&) = delete;
  ~LibxmlTreeBuilder() override;

  // libxml2 reads `text`, which may be any piece of the input.
  void Append(std::u16string_view text) override;
  // The input has ended: libxml2 reads its end, as Blink's DoEnd() tells it.
  void Finish() override;
  bool HasSeenEndOfFile() const override;
  bool SawError() const override;

  // Plays back what libxml2 read. Returns the script element whose end tag it
  // reached, which the parser processes before it calls this again, or null
  // once nothing waits.
  Element* Pump() override;

  // XMLDocumentParser::end()'s part of the tree, once the parser has taken
  // all of the input.
  void End() override;

  // Where libxml2 was when it read what plays back now, zero-based.
  MarkupPosition TextPosition() const override;
  bool SawFirstElement() const override;
  bool SawXslTransform() const override;
  void Detach() override;

  // XMLDocumentParser::ParseDocumentFragment(): `source` as the children of
  // `fragment`, whose context is `context_element`, which may be null.
  // Returns whether the markup is well formed enough, as Blink's
  // AppendFragmentSource() judges it, unless an attribute threw, which the
  // caller then throws.
  static bool ParseFragment(std::u16string_view source,
                            DocumentFragment& fragment,
                            Element* context_element,
                            HtmlTreeBuilderReferences& references);

  // What libxml2's callbacks give, which the builder keeps.
  struct Event;
  void Enqueue(std::unique_ptr<Event> event);
  bool is_xhtml_document() const { return is_xhtml_document_; }
  void set_is_xhtml_document() { is_xhtml_document_ = true; }
  // Where libxml2 is now, zero-based.
  MarkupPosition ContextPosition() const;

 private:
  // For a fragment.
  LibxmlTreeBuilder(HtmlTreeBuilderReferences& references,
                    DocumentFragment& fragment,
                    Element* context_element);
  void InitializeParserContext(const std::string* fragment_source);
  void Play(Event& event);

  XmlDomBuilder builder_;
  raw_ptr<xmlParserCtxt> context_ = nullptr;
  base::circular_deque<std::unique_ptr<Event>> events_;
  MarkupPosition position_;
  CPPGC_PLUGIN_IGNORE("The references of |builder_| hold it.")
  raw_ptr<Element> ended_script_ = nullptr;
  bool finished_ = false;
  bool is_xhtml_document_ = false;
};

// XMLDocumentParser::EnsureLibXMLInitialized(): libxml2 initialized once, with
// input and output callbacks that open nothing.
void EnsureLibxmlInitialized();

// The name of the encoding that a std::u16string's bytes are in, as libxml2
// names it: UTF-16 of the host's byte order.
const char* Utf16EncodingName();

// Blink's XmlDocPtrForString(): `source` read whole by libxml2 into a tree of
// its own, as XSLT reads it, at `url`, with its errors going nowhere, and the
// external entities and DTD that it names asked for by `document`'s window, or
// by none for a null one. Null for an empty source or one that does not parse.
// The caller frees it.
xmlDoc* XmlDocPtrForString(Document* document,
                           std::u16string_view source,
                           const std::string& url);

// Blink's CreateFragmentForInnerOuterHTML() for a document that is not HTML:
// the nodes that `markup` makes as XML in `context`'s document, with no
// parent, or none after throwing what an attribute threw or Blink's
// SyntaxError for markup that is not well formed.
NodeVector ParseXmlFragment(Element& context,
                            std::u16string_view markup,
                            bindings::ExceptionState& exception_state);

}  // namespace mitto

#endif  // MITTO_DOM_LIBXML_TREE_BUILDER_H_
