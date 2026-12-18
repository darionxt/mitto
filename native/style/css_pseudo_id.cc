// Copyright (C) 1999-2003 Lars Knoll (knoll@kde.org)
//               1999 Waldo Bastian (bastian@kde.org)
//               2001 Andreas Schlapbach (schlpbch@iam.unibe.ch)
//               2001-2003 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2002, 2006, 2007, 2008, 2009, 2010 Apple Inc. All rights
// reserved.
// Copyright (C) 2008 David Smith (catfish.man@gmail.com)
// Copyright (C) 2010 Google Inc. All rights reserved.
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
// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/style/css_pseudo_id.h"

namespace mitto {

PseudoId PseudoIdOfSelector(CssPseudoType type) {
  switch (type) {
    case CssPseudoType::kFirstLine:
      return kPseudoIdFirstLine;
    case CssPseudoType::kFirstLetter:
      return kPseudoIdFirstLetter;
    case CssPseudoType::kSelection:
      return kPseudoIdSelection;
    case CssPseudoType::kCheckMark:
      return kPseudoIdCheckMark;
    case CssPseudoType::kBefore:
      return kPseudoIdBefore;
    case CssPseudoType::kAfter:
      return kPseudoIdAfter;
    case CssPseudoType::kExpandIcon:
      return kPseudoIdExpandIcon;
    case CssPseudoType::kPickerIcon:
      return kPseudoIdPickerIcon;
    case CssPseudoType::kInterestButton:
      return kPseudoIdInterestButton;
    case CssPseudoType::kMarker:
      return kPseudoIdMarker;
    case CssPseudoType::kBackdrop:
      return kPseudoIdBackdrop;
    case CssPseudoType::kScrollbar:
      return kPseudoIdScrollbar;
    case CssPseudoType::kScrollMarker:
      return kPseudoIdScrollMarker;
    case CssPseudoType::kScrollMarkerGroup:
      return kPseudoIdScrollMarkerGroup;
    case CssPseudoType::kScrollButton:
      return kPseudoIdScrollButton;
    case CssPseudoType::kColumn:
      return kPseudoIdColumn;
    case CssPseudoType::kScrollbarButton:
      return kPseudoIdScrollbarButton;
    case CssPseudoType::kScrollbarCorner:
      return kPseudoIdScrollbarCorner;
    case CssPseudoType::kScrollbarThumb:
      return kPseudoIdScrollbarThumb;
    case CssPseudoType::kScrollbarTrack:
      return kPseudoIdScrollbarTrack;
    case CssPseudoType::kScrollbarTrackPiece:
      return kPseudoIdScrollbarTrackPiece;
    case CssPseudoType::kResizer:
      return kPseudoIdResizer;
    case CssPseudoType::kSearchText:
      return kPseudoIdSearchText;
    case CssPseudoType::kTargetText:
      return kPseudoIdTargetText;
    case CssPseudoType::kHighlight:
      return kPseudoIdHighlight;
    case CssPseudoType::kSpellingError:
      return kPseudoIdSpellingError;
    case CssPseudoType::kGrammarError:
      return kPseudoIdGrammarError;
    case CssPseudoType::kPlaceholder:
      return kPseudoIdPlaceholder;
    case CssPseudoType::kFileSelectorButton:
      return kPseudoIdFileSelectorButton;
    case CssPseudoType::kDetailsContent:
      return kPseudoIdDetailsContent;
    case CssPseudoType::kPermissionIcon:
      return kPseudoIdPermissionIcon;
    case CssPseudoType::kPicker:
      return kPseudoIdPickerSelect;
    case CssPseudoType::kSelectListbox:
      return kPseudoIdSelectListbox;
    case CssPseudoType::kViewTransition:
      return kPseudoIdViewTransition;
    case CssPseudoType::kViewTransitionGroup:
      return kPseudoIdViewTransitionGroup;
    case CssPseudoType::kViewTransitionGroupChildren:
      return kPseudoIdViewTransitionGroupChildren;
    case CssPseudoType::kViewTransitionImagePair:
      return kPseudoIdViewTransitionImagePair;
    case CssPseudoType::kViewTransitionOld:
      return kPseudoIdViewTransitionOld;
    case CssPseudoType::kViewTransitionNew:
      return kPseudoIdViewTransitionNew;
    case CssPseudoType::kOverscrollAreaParent:
      return kPseudoIdOverscrollAreaParent;
    case CssPseudoType::kOverscrollBackdrop:
      return kPseudoIdOverscrollBackdrop;
    case CssPseudoType::kSkeleton:
      return kPseudoIdSkeleton;
    default:
      return kPseudoIdNone;
  }
}

std::u16string_view ShadowPseudoIdOfSelector(
    const CssSimpleSelector& selector) {
  switch (selector.pseudo_type) {
    case CssPseudoType::kPlaceholder:
      return u"-webkit-input-placeholder";
    case CssPseudoType::kFileSelectorButton:
      return u"-webkit-file-upload-button";
    case CssPseudoType::kDetailsContent:
      return u"details-content";
    case CssPseudoType::kPermissionIcon:
      return u"permission-icon";
    case CssPseudoType::kPicker:
      return selector.arguments.front() == u"select" ? u"picker(select)" : u"";
    case CssPseudoType::kSelectListbox:
      return u"select-listbox";
    case CssPseudoType::kWebKitCustomElement:
    case CssPseudoType::kBlinkInternalElement:
      return selector.name;
    default:
      return {};
  }
}

}  // namespace mitto
