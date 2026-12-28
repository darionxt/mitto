// Copyright 2013 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright 2011-2014 Software Freedom Conservancy
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.
//
// What the runner asks of a window for a test that drives the browser through testdriver.js: the next message of the
// test, where the elements that it names are, and the focus before it types. A Page and Chrome run the same script, so
// they press the same places. driving.py calls it with one of the names at its end and that one's arguments.
//
// What it finds is ported from ChromeDriver, whose references to elements are the selectors here that testdriver-extra.js
// writes for them. An answer with `error` is one of WebDriver's errors, and one with `elsewhere` says that no window that
// this one reaches has the context that the test names.

// Upstream: chrome/test/chromedriver/element_commands.cc
// Upstream: chrome/test/chromedriver/element_util.cc
// Upstream: chrome/test/chromedriver/js/focus.js
// Upstream: chrome/test/chromedriver/js/get_element_location.js
// Upstream: chrome/test/chromedriver/js/get_element_region.js
// Upstream: third_party/selenium-atoms/atoms.cc
(name, args) => {
  class Refusal extends Error {}
  const refuse = (error) => {
    throw new Refusal(error);
  };

  // The windows inside a window whose origin this one may read.
  const inner = function* (outer) {
    for (let index = 0; index < outer.length; index++) {
      try {
        outer[index].document;
      } catch {
        continue;
      }
      yield outer[index];
      yield* inner(outer[index]);
    }
  };

  // The window of a context, which wptrunner finds by the ID that testdriver-extra.js gave it, or null.
  const windowOf = (context) => {
    if (context == null || window.__wptrunner_id === context) return window;
    return [...inner(window)].find((found) => found.__wptrunner_id === context) ?? null;
  };

  // The element that the selectors name: the first in the document, and each next one in the shadow tree of the one
  // before.
  const elementOf = (view, selectors) => {
    let element = null;
    let tree = view.document;
    for (const selector of selectors) {
      element = tree?.querySelector(selector);
      if (!element) refuse('no such element');
      tree = element.shadowRoot;
    }
    return element;
  };

  const firstWithSize = (rects) => [...rects].find(({ width, height }) => width > 0 && height > 0) ?? rects[0];

  // getInViewPoint()
  const visiblePart = (view, element) => {
    const rect = firstWithSize(element.getClientRects());
    if (!rect) return null;
    const left = Math.max(0, rect.left);
    const top = Math.max(0, rect.top);
    const right = Math.min(view.innerWidth, rect.right);
    const bottom = Math.min(view.innerHeight, rect.bottom);
    return { left, top, x: 0.5 * (left + right), y: 0.5 * (top + bottom) };
  };

  const isInView = (view, element) => {
    const part = visiblePart(view, element);
    if (!part || part.x <= 0 || part.y <= 0 || part.x >= view.innerWidth || part.y >= view.innerHeight) return false;
    for (let shown = element; shown; shown = shown.getRootNode().host) {
      if (!shown.getRootNode().elementsFromPoint(part.x, part.y).includes(shown)) return false;
    }
    return true;
  };

  // getElementLocation()
  const locationOf = (view, element) => {
    if (element.getRootNode({ composed: true }) !== view.document) refuse('stale element reference');
    if (!isInView(view, element)) {
      element.scrollIntoView({ behavior: 'instant', block: 'end', inline: 'nearest' });
    }
    return visiblePart(view, element) ?? refuse('element not interactable');
  };

  // How far a frame's contents are from the corner of the viewport that the frame is in: where its box starts, and
  // GetElementBorder(). ChromeDriver takes whole pixels of each. For a pointer's move, it takes the corner of what shows of
  // the box, and so misses the element in a frame that starts outside of the viewport. This does not.
  const contentsOf = (view, frame) => {
    locationOf(view, frame);
    const { left, top } = firstWithSize(frame.getClientRects());
    const style = view.getComputedStyle(frame);
    const whole = (length) => Number.parseInt(length, 10) || 0;
    return {
      x: Math.trunc(left) + whole(style.borderLeftWidth) + whole(style.paddingLeft),
      y: Math.trunc(top) + whole(style.borderTopWidth) + whole(style.paddingTop),
    };
  };

  // A place in the viewport of a view as one in that of the outermost window that this one may read, with how many
  // frames that was from the view.
  const fromOutermost = (view, x, y) => {
    let place = { x: Math.trunc(x), y: Math.trunc(y), frames: 0 };
    for (let at = view; at.frameElement; at = at.parent) {
      const contents = contentsOf(at.parent, at.frameElement);
      place = { x: place.x + contents.x, y: place.y + contents.y, frames: place.frames + 1 };
    }
    return place;
  };

  // getElementRegion(), and GetElementClickableLocation() without its scrolling, as testdriver.js has scrolled the element
  // into view.
  const clickedPlace = (view, element) => {
    const box = element.getBoundingClientRect();
    const rect = firstWithSize(element.getClientRects()) ?? box;
    const { width, height, scale } = view.visualViewport;
    const right = width * scale;
    const bottom = height * scale;
    const isOutside =
      Math.round(rect.right) <= 0 ||
      Math.round(rect.left) >= Math.round(right) ||
      Math.round(rect.top) >= Math.round(bottom) ||
      Math.round(rect.bottom) <= 0;
    const part = isOutside
      ? rect
      : {
          left: Math.max(0, rect.left),
          top: Math.max(0, rect.top),
          right: Math.min(right, rect.right),
          bottom: Math.min(bottom, rect.bottom),
        };
    const across = Math.trunc(part.right - part.left);
    const down = Math.trunc(part.bottom - part.top);
    if (across === 0 || down === 0) refuse('element not interactable');
    return fromOutermost(
      view,
      Math.trunc(box.left + Math.trunc(part.left - box.left)) + Math.trunc(across / 2),
      Math.trunc(box.top + Math.trunc(part.top - box.top)) + Math.trunc(down / 2),
    );
  };

  // What Element Click does to an option, which no mouse clicks: Selenium's CLICK atom makes the focus, the selection and
  // the events. In a select that takes several, the option has the events, and in any other, the select has those of the
  // release alone.
  const choose = (view, option) => {
    const select = option.closest('select') ?? refuse('unknown error');
    const fire = (target, type) =>
      target.dispatchEvent(new view.MouseEvent(type, { bubbles: true, cancelable: true, view }));
    const target = select.multiple ? option : select;
    if (select.multiple) for (const type of ['mouseover', 'mousemove']) fire(option, type);
    const { activeElement } = view.document;
    if (activeElement !== select) {
      if (activeElement !== view.document.body) activeElement?.blur();
      select.focus();
    }
    const isEnabled = !option.matches(':disabled') && !select.matches(':disabled');
    if (isEnabled && (select.multiple || !option.selected)) {
      option.selected = !option.selected;
      select.dispatchEvent(new view.Event('change', { bubbles: true }));
    }
    fire(target, 'mouseup');
    if (isEnabled) fire(target, 'click');
  };

  // GetActiveElement(), which does not look into shadow trees.
  const isActive = (view, element) => (view.document.activeElement || view.document.body) === element;

  // focus()
  const focus = (view, element) => {
    const { document } = view;
    const before = document.activeElement;
    if (element !== before && before) before.blur();
    element.focus();
    const hasFocus = () => {
      let active = document.activeElement;
      if (element === active || element.contains(active)) return true;
      while ((active = active?.shadowRoot?.activeElement)) if (element === active) return true;
      return false;
    };
    // An element that nothing can scroll into view may fail to take the focus.
    if (!element.contains(document.activeElement)) element.focus({ preventScroll: true });
    if (!hasFocus()) refuse('element not interactable');
  };

  // SendKeysToElement() and FocusToElement(), up to the keys.
  const focusForKeys = (view, element, isText) => {
    const wasFocused = view.document.hasFocus() && isActive(view, element);
    if (!wasFocused || !isText) {
      const { display, visibility } = view.getComputedStyle(element);
      if (!wasFocused && (display === 'none' || visibility !== 'visible')) refuse('element not interactable');
      if (element.matches(':disabled')) refuse('element not interactable');
      if (!isActive(view, element)) focus(view, element);
    }
    if (isText && !wasFocused) element.setSelectionRange(element.value.length, element.value.length);
  };

  const TEXT_TYPES = ['text', 'search', 'tel', 'url', 'password'];

  // ExecuteSendKeysToElement(), up to the keys. It says what is left to do: to type them, or to give a file input their
  // files.
  const prepareForKeys = (view, element, keys) => {
    const isInput = element.localName === 'input';
    const type = (element.getAttribute('type') ?? element.type ?? '').toLowerCase();
    if (isInput && type === 'file') {
      const files = keys.split('\n').filter((path) => path);
      if (files.length === 0 || (files.length > 1 && !element.multiple)) refuse('invalid argument');
      return { files, held: hold([element])[0] };
    }
    if (isInput && type === 'color') {
      element.value = keys;
      return {};
    }
    const isText = (isInput && TEXT_TYPES.includes(type)) || element.localName === 'textarea';
    let target = element;
    if (element.isContentEditable) {
      let host = element;
      while (host.parentElement?.isContentEditable) host = host.parentElement;
      if (!isActive(view, isText ? element : host)) {
        const range = view.document.createRange();
        range.selectNodeContents(element);
        range.collapse();
        const selection = view.getSelection();
        selection.removeAllRanges();
        selection.addRange(range);
      }
      if (!isText) target = host;
    }
    focusForKeys(view, target, isText);
    return { types: true };
  };

  // The elements that the origins of the running sequence are, which wptrunner looks up before it, and not as each is
  // needed, when the test may have moved or removed them.
  const hold = (elements) => {
    window.__mittoHeldElements ??
      Object.defineProperty(window, '__mittoHeldElements', { value: [], configurable: true });
    return elements.map((element) => window.__mittoHeldElements.push(element) - 1);
  };

  const inContext = (context, answer) => {
    const view = windowOf(context);
    return view ? answer(view) : { elsewhere: true };
  };

  const answers = {
    // The next message of the test, or null.
    take() {
      const message = window.__wptrunner_message_queue?.shift();
      if (message?.type !== 'action') return null;
      const { id, action, params } = message;
      if (!['click', 'send_keys', 'action_sequence'].includes(action)) return { id, action, params: {} };
      for (const event of (params.actions ?? []).flatMap((source) => source.actions ?? [])) {
        const { origin } = event;
        // The origin of a wheel's turn comes as the element itself, which wptrunner gets a reference to.
        if (origin && typeof origin === 'object' && !origin.selectors) event.origin = { held: hold([origin])[0] };
      }
      return { id, action, params };
    },

    hold: ({ context, origins }) =>
      inContext(context, (view) => ({ held: hold(origins.map((selectors) => elementOf(view, selectors))) })),

    // GetElementLocationInViewCenter()
    place({ held }) {
      const element = window.__mittoHeldElements[held];
      const view = element.ownerDocument.defaultView ?? refuse('stale element reference');
      const { x, y } = locationOf(view, element);
      return fromOutermost(view, x, y);
    },

    // ExecuteClickElement(), up to the click, if it takes one.
    click: ({ context, selectors }) =>
      inContext(context, (view) => {
        const element = elementOf(view, selectors);
        if (element.localName === 'option') {
          choose(view, element);
          return {};
        }
        if (element.localName === 'input' && element.type === 'file') refuse('invalid argument');
        return clickedPlace(view, element);
      }),

    keys: ({ context, selectors, keys }) =>
      inContext(context, (view) => prepareForKeys(view, elementOf(view, selectors), keys)),

    // WindowViewportSize()
    viewport: () => ({ width: Math.floor(window.innerWidth), height: Math.floor(window.innerHeight) }),

    contents: (frame) => contentsOf(window, frame),

    reply({ id, status, message }) {
      delete window.__mittoHeldElements;
      window.postMessage({ cmd_id: id, type: 'testdriver-complete', status, message }, '*');
      return {};
    },
  };

  try {
    return answers[name](args);
  } catch (error) {
    if (error instanceof Refusal) return { error: error.message };
    throw error;
  }
}
