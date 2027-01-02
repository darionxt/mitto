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

#include "mitto/dom/speech_synthesis.h"

#include "base/functional/bind.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/v8_speech_synthesis.h"
#include "mitto/bindings/v8_speech_synthesis_voice.h"
#include "mitto/dom/event.h"
#include "mitto/dom/window.h"
#include "mitto/dom/window_task.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {

struct Voice {
  const char16_t* name;
  const char16_t* lang;
};

namespace {

// The voices of an English Windows, and after them those of the speech engine
// that Chrome brings, in its manifest's order. Chrome 159 on GitHub's Windows
// Server 2022, Windows Server 2025 and Windows 11 listed them so on 2027-01-02.
constexpr Voice kVoices[] = {
    {u"Microsoft David - English (United States)", u"en-US"},
    {u"Microsoft Mark - English (United States)", u"en-US"},
    {u"Microsoft Zira - English (United States)", u"en-US"},
    {u"Google Deutsch", u"de-DE"},
    {u"Google US English", u"en-US"},
    {u"Google UK English Female", u"en-GB"},
    {u"Google UK English Male", u"en-GB"},
    {u"Google español", u"es-ES"},
    {u"Google español de Estados Unidos", u"es-US"},
    {u"Google français", u"fr-FR"},
    {u"Google हिन्दी", u"hi-IN"},
    {u"Google Bahasa Indonesia", u"id-ID"},
    {u"Google italiano", u"it-IT"},
    {u"Google 日本語", u"ja-JP"},
    {u"Google 한국의", u"ko-KR"},
    {u"Google Nederlands", u"nl-NL"},
    {u"Google polski", u"pl-PL"},
    {u"Google português do Brasil", u"pt-BR"},
    {u"Google русский", u"ru-RU"},
    {u"Google 普通话（中国大陆）", u"zh-CN"},
    {u"Google 粤語（香港）", u"zh-HK"},
    {u"Google 國語（臺灣）", u"zh-TW"},
};
constexpr size_t kWindowsVoices = 3;

}  // namespace

SpeechSynthesisVoice::SpeechSynthesisVoice(const Voice& voice)
    : voice_(voice) {}

SpeechSynthesisVoice::~SpeechSynthesisVoice() = default;

const bindings::WrapperTypeInfo* SpeechSynthesisVoice::GetWrapperTypeInfo()
    const {
  return &bindings::V8SpeechSynthesisVoice::kWrapperTypeInfo;
}

std::u16string SpeechSynthesisVoice::VoiceURI() const {
  return voice_->name;
}

std::u16string SpeechSynthesisVoice::Name() const {
  return voice_->name;
}

std::u16string SpeechSynthesisVoice::Lang() const {
  return voice_->lang;
}

bool SpeechSynthesisVoice::LocalService() const {
  return &*voice_ < &kVoices[kWindowsVoices];
}

bool SpeechSynthesisVoice::IsDefault() const {
  return &*voice_ == &kVoices[0];
}

SpeechSynthesis::SpeechSynthesis(Window* window) {
  // A window without a frame has no browser to ask.
  if (!window->HasContext()) {
    return;
  }
  PostWindowTask(window, TaskType::kMiscPlatformAPI,
                 base::BindOnce(&SpeechSynthesis::OnSetVoiceList,
                                cppgc::Persistent<SpeechSynthesis>(this)));
}

SpeechSynthesis::~SpeechSynthesis() = default;

const bindings::WrapperTypeInfo* SpeechSynthesis::GetWrapperTypeInfo() const {
  return &bindings::V8SpeechSynthesis::kWrapperTypeInfo;
}

void SpeechSynthesis::Trace(cppgc::Visitor* visitor) const {
  EventTarget::Trace(visitor);
  visitor->Trace(voices_);
}

HeapValueVector<cppgc::Member<SpeechSynthesisVoice>>
SpeechSynthesis::GetVoices() const {
  return voices_.ToVector();
}

void SpeechSynthesis::OnSetVoiceList() {
  for (const Voice& voice : kVoices) {
    voices_.push_back(
        bindings::MakeGarbageCollected<SpeechSynthesisVoice>(voice));
  }
  Event* const event = Event::Create(u"voiceschanged", bindings::EventInit());
  event->SetTrusted(true);
  DispatchEvent(event);
}

}  // namespace mitto
