// Copyright (C) 2013 Apple Inc. All rights reserved.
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
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Web Speech API's SpeechSynthesis, window.speechSynthesis, and the voices that
// it lists: those of an English Windows and the ones that Chrome brings, as
// the browser sends them to a page. Speaking is a Known Gap.
//
// Upstream: third_party/blink/renderer/modules/speech/speech_synthesis.cc
// Upstream: third_party/blink/renderer/modules/speech/speech_synthesis_voice.h
// Upstream: content/browser/speech/speech_synthesis_impl.cc
// Upstream: chrome/browser/resources/network_speech_synthesis/mv3/manifest.json

#ifndef MITTO_DOM_SPEECH_SYNTHESIS_H_
#define MITTO_DOM_SPEECH_SYNTHESIS_H_

#include <string>

#include "base/memory/raw_ref.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/event_target.h"
#include "mitto/dom/heap_vector.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Window;
struct Voice;

class SpeechSynthesisVoice final : public bindings::ScriptWrappable {
 public:
  explicit SpeechSynthesisVoice(const Voice& voice);
  ~SpeechSynthesisVoice() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface. Every voice of Windows and of Chrome has its
  // name for its URI.
  std::u16string VoiceURI() const;
  std::u16string Name() const;
  std::u16string Lang() const;
  bool LocalService() const;
  bool IsDefault() const;

 private:
  // One of the constants in speech_synthesis.cc.
  const raw_ref<const Voice> voice_;
};

class SpeechSynthesis final : public EventTarget {
 public:
  // Asks for the voices at once, as the first look at window.speechSynthesis
  // has Blink connect to the browser.
  explicit SpeechSynthesis(Window* window);
  ~SpeechSynthesis() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The voices, none until a task of its own has brought them.
  HeapValueVector<cppgc::Member<SpeechSynthesisVoice>> GetVoices() const;

 private:
  // OnSetVoiceList(): takes the list that the browser sends and fires
  // voiceschanged. The first page of a whole browser gets Chrome's voices first
  // and all of them some milliseconds later, as Chrome loads those of Windows
  // for it, which is a Known Gap.
  void OnSetVoiceList();

  HeapVector<SpeechSynthesisVoice> voices_;
};

}  // namespace mitto

#endif  // MITTO_DOM_SPEECH_SYNTHESIS_H_
