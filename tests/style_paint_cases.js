// What getComputedStyle() gives for the properties that paint a box and for
// those of generated content. Each case is a property with the values that an
// element is given in turn.
(() => {
  const VALUES = {
    'background-image': [
      'image-set(-webkit-cross-fade(url(https://a.test/a.png), none, calc(2)) 1x)',
      'image-set(-webkit-cross-fade(url(https://a.test/a.png), none, 50%) 1x)',
      'none', 'url(https://a.test/a.png)', 'url("https://a.test/a b.png"), none', 'url(#a)',
      'linear-gradient(red, blue)', 'linear-gradient(45deg, currentcolor 10%, 2em, blue calc(10px + 5%))',
      'linear-gradient(to left top, red, 30%, lime 2cm 50%)', 'repeating-linear-gradient(to right, red 0, blue 1em)',
      'radial-gradient(circle at 10px 2em, red, blue)', 'radial-gradient(closest-side ellipse, red, blue)',
      'radial-gradient(2em 20%, red, blue)', 'conic-gradient(from 0.25turn at left 2em top, red, blue 90deg)',
      'linear-gradient(in oklch longer hue, red, blue)', '-webkit-linear-gradient(left, red, blue)',
      '-webkit-gradient(linear, left top, right bottom, from(red), to(blue))',
      'image-set("https://a.test/a.png" 1x, "https://a.test/b.png" 2dppx)',
      'image-set(url(https://a.test/a.png) 96dpi type("image/png"))',
      'cross-fade(url(https://a.test/a.png), url(https://a.test/b.png), 50%)',
      '-webkit-cross-fade(url(https://a.test/a.png), linear-gradient(red, 2em, blue), 0.3)',
      '-webkit-cross-fade(url(https://a.test/a.png), none, calc(10% + 5%))',
      '-webkit-cross-fade(url(https://a.test/a.png), none, calc(2))',
    ],
    'background-position': [
      'left', 'center 2em', 'right 10px bottom 1em', '10% 20px, top right', 'calc(1em + 10%) 0', 'bottom',
      'min(12.5%, 25%) calc(10% + 5%)', 'right min(1%, 2%) bottom 3px',
    ],
    'background-position-x': ['right', 'right 2em', '10px, 20%, left', 'min(12.5%, 25%)', 'right min(1%, 2%)'],
    'background-position-y': ['max(-12.5%, 25%)', 'calc(10% + min(1%, 2%))'],
    'background-size': ['cover', 'contain, auto', '2em', '10% auto', 'auto 2em, 3px 4px'],
    'background-repeat': ['repeat-x', 'repeat-y', 'no-repeat', 'space round', 'round, repeat no-repeat'],
    'background-attachment': ['fixed', 'local, scroll'],
    'background-origin': ['content-box', 'border-box, padding-box'],
    'background-clip': ['text', 'content-box', 'border-area', 'border-area text', 'padding-box, text'],
    'background-blend-mode': ['multiply', 'color-dodge, normal'],
    background: [
      'none', 'red', 'url(https://a.test/a.png) no-repeat center / cover, lime', 'border-box content-box blue',
      'fixed linear-gradient(red, blue) 10px 1em / 2em auto padding-box', 'text red', 'border-box red',
      'min(12.5%, 25%) 0 red', 'right min(12.5%, 25%) top 1px red',
    ],
    'border-image-source': ['linear-gradient(red, blue)', 'url(https://a.test/a.png)'],
    'border-image-slice': ['10', '10% 20', '1 2 3 fill', 'fill 1 2 3 4'],
    'border-image-width': ['2em', 'auto 1 10% 3px', '2'],
    'border-image-outset': ['1em', '1 2px', '0 0 0 1px'],
    'border-image-repeat': ['round', 'space stretch', 'repeat repeat'],
    'border-image': ['none', 'url(https://a.test/a.png) 10 / 2em / 1px round', 'linear-gradient(red, blue) 1'],
    '-webkit-mask-box-image': ['none', 'url(https://a.test/a.png) 10 fill / 2em stretch round'],
    'mask-image': ['url(https://a.test/a.svg#b)', 'linear-gradient(red, 2em, blue), none'],
    'mask-mode': ['alpha', 'luminance, match-source'],
    'mask-composite': ['subtract', 'intersect, exclude'],
    'mask-clip': ['no-clip', 'fill-box, text', 'view-box'],
    'mask-origin': ['stroke-box', 'content-box'],
    'mask-type': ['alpha'],
    'mask-position': ['left', '1em 2em, right'],
    mask: [
      'none', 'url(https://a.test/a.png) 1em 2em / 3em no-repeat', 'linear-gradient(red, blue) content-box',
      'linear-gradient(red, blue) add, url(https://a.test/a.png) exclude alpha no-clip',
    ],
    '-webkit-box-reflect': ['below', 'left 2em', 'above 10% linear-gradient(red, blue)'],
    filter: [
      'none', 'blur(1em)', 'blur()', 'brightness(50%) contrast(2)', 'drop-shadow(1em 2px)',
      'drop-shadow(red 1em 2px 3px)', 'hue-rotate(0.5turn) invert(0.25)', 'url(#a) opacity(30%)',
      'grayscale(200%) sepia() saturate(1.5)',
    ],
    'backdrop-filter': ['blur(1em) grayscale()'],
    'clip-path': [
      'none', 'url(#a)', 'url(https://a.test/a.svg#b)', 'circle()', 'circle(1em at 2em)', 'circle(closest-corner at right 1em top)',
      'ellipse(1em 10% at left) content-box', 'inset(1em 2% round 3px 1em / 4px)', 'polygon(evenodd, 0 0, 1em 2em, 10% 50%)',
      'polygon(nonzero, 0 0, 1em calc(1em + 5%))', 'path("M0 0h10")', 'path(evenodd, "m1 2 3 4z")', 'margin-box',
      'border-box circle(5px)', 'rect(1em auto 2em 0)', 'xywh(1em 2em 3em 4em round 5px)',
      'shape(from 1em 2em, line to 3em 4%, hline by 1em, close)', 'polygon(round 0, 0 0, 1em 2em)',
      'polygon(round calc(1em - 20px), 0 0, 1em 2em)', 'polygon(round calc(1em - 19px), 0 0, 1em 2em)',
    ],
    'shape-outside': ['none', 'circle(1em)', 'content-box', 'inset(1em) padding-box', 'linear-gradient(red, blue)'],
    'shape-margin': ['1em', '10%'],
    'border-shape': [
      'none', 'circle(1em)', 'circle(1em) border-box inset(2px)', 'circle(1em) circle(1em)',
      'circle(1em) circle(1em) border-box',
    ],
    transform: [
      'none', 'translate(1em, 2px)', 'matrix(1, 2, 3, 4, 5, 6)', 'rotate(90deg)', 'scale(2) translateX(10px)',
      'translate3d(1px, 2px, 3px)', 'rotate3d(1, 1, 0, 45deg)', 'perspective(100px) translateZ(10px)', 'skew(10deg, 20deg)',
      'perspective(none)', 'matrix3d(1,0,0,0,0,1,0,0,0,0,1,0,1,2,3,1)', 'scale(0)', 'rotate(1turn) scale3d(1, 2, 3)',
    ],
    translate: ['none', '1em', '1em 10%', '0 0 2em', '10px 0', '1px 2px 0'],
    rotate: [
      'none', '90deg', 'x 1turn', '1 2 3 10deg', '0 0 1 5rad', 'y 0deg', '0 0 calc(2) 45deg', 'calc(3) 0 0 45deg',
      '0 calc(-2) 0 45deg', 'calc(0) 0 0 45deg',
    ],
    scale: ['none', '2', '2 3', '1 1 4', '50%', '2 2 1'],
    'transform-origin': ['1px 2em', '3px 4px 1em'],
    'transform-box': ['content-box', 'fill-box', 'view-box'],
    'transform-style': ['preserve-3d'],
    'perspective-origin': ['1px 2em'],
    perspective: ['none', '2em', '0'],
    'backface-visibility': ['hidden'],
    'offset-path': ['none', 'path("M 0 0 L 10 10")', 'ray(45deg)', 'ray(45deg closest-corner contain at 1em 2em)', 'circle(1em)', 'url(#a)', 'border-box'],
    'offset-distance': ['1em', '10%'],
    'offset-rotate': ['auto', 'reverse', '45deg', 'auto 1turn'],
    'offset-anchor': ['auto', 'left 1em', '10% 20%'],
    'offset-position': ['normal', 'auto', 'right 1em'],
    offset: ['none', 'path("M 0 0 L 10 10") 1em 45deg', 'auto ray(1deg) 2px / 3px 4px', 'left top'],
    content: [
      'normal', 'none', '"a"', '"a" "b\\"c"', 'counter(a)', 'counter(a, lower-roman) counters(b, ".")',
      'counters(b, ".", upper-alpha) "x" / "alt"', 'open-quote no-close-quote', 'attr(title)', 'attr(none) "a"',
      'url(https://a.test/a.png)', 'url(https://a.test/a.png) / "a"', 'linear-gradient(red, blue)',
    ],
    'list-style-image': ['none', 'url(https://a.test/a.png)', 'linear-gradient(red, 2em, blue)'],
    'list-style': ['none', 'square inside', 'url(https://a.test/a.png) circle', '"-" outside'],
    'counter-increment': ['none', 'a', 'a 2 b', 'a a 3', 'a calc(1.6)'],
    'counter-reset': ['none', 'a', 'a 2 b -1', 'a calc(1.6)'],
    'counter-set': ['none', 'a', 'a 7 list-item'],
    cursor: [
      'auto', 'pointer', 'url(https://a.test/a.png), wait', 'url(https://a.test/a.png) 3 4, url(https://a.test/b.cur), -webkit-grab',
      'zoom-in', '-webkit-zoom-out', '-webkit-grabbing',
    ],
    'object-position': ['left 1em', '10px bottom', 'right 1em top 10%'],
    'object-view-box': ['none', 'inset(1em 10%)', 'xywh(1em 2em 3em 4em)'],
    fill: ['none', 'red', 'currentcolor', 'url(#a)', 'url(https://a.test/a.svg#b) blue', 'context-fill', 'url(#a) none'],
    stroke: ['none', 'context-stroke', 'rgb(1 2 3 / 50%)', 'url(#a) currentcolor'],
    'stroke-dasharray': ['none', '1em 2', '10% 3px, 4'],
    'stroke-dashoffset': ['1em', '2'],
    'stroke-width': ['2', '1em', '10%'],
    'paint-order': ['normal', 'stroke', 'markers fill'],
    marker: ['none', 'url(#a)', 'url(https://a.test/a.svg#b)'],
    'marker-start': ['url(#a)'],
    d: [
      'none', 'path("m1 2h3v4z")',
      'path("m1 2h3v4l1 1zm1 1c1 1 2 2 3 3s1 1 2 2q1 1 2 2t1 1a5 6 7 1 0 1 1L1 2")',
    ],
    'font-palette': ['normal', 'light', 'dark', '--a', 'palette-mix(in srgb, light, dark)',
      'palette-mix(in lch longer hue, --a 20%, --b)', 'palette-mix(in srgb, light 10%, light 20%)',
      'palette-mix(in srgb, light, light)', 'palette-mix(in oklab, normal 30%, dark 80%)'],
    'font-variant-alternates': [
      'normal', 'historical-forms', 'swash(a) stylistic(b)', 'styleset(a, b) historical-forms', 'character-variant(a) annotation(b) ornaments(c)',
    ],
    'font-variant': ['swash(a) small-caps'],
    'dynamic-range-limit': ['standard', 'constrained', 'dynamic-range-limit-mix(standard 10%, no-limit 30%)',
      'dynamic-range-limit-mix(standard 1%, standard 2%)'],
  };

  const record = {};
  const host = document.createElement('div');
  host.style.cssText = 'color: rgb(1, 2, 3); font-size: 20px';
  document.body.append(host);
  for (const [property, values] of Object.entries(VALUES)) {
    record[property] = values.map(value => {
      const element = document.createElement('div');
      element.title = 'the title';
      host.append(element);
      element.style.setProperty(property, value);
      const result = getComputedStyle(element).getPropertyValue(property);
      element.remove();
      return `${value} => ${result}`;
    });
  }

  const styleOf = (html, properties) => {
    host.innerHTML = html;
    const style = getComputedStyle(host.querySelector('#e'));
    const result = properties.map(property => `${property}: ${style.getPropertyValue(property)}`).join('; ');
    host.textContent = '';
    return result;
  };
  const LAYERS = [
    'background-image', 'background-position', 'background-size', 'background-repeat', 'background-attachment',
    'background-origin', 'background-clip', 'background-blend-mode',
  ];
  record['layers, which the images count'] = [
    'background-position: 1px, 2px, 3px; background-image: none, none',
    'background-image: none, none, none; background-position: 1px 2px, 3px 4px; background-repeat: round',
    'background-image: none, none; background-size: 1px, 2px, 3px; background-clip: text, content-box, border-box',
    'background-attachment: local, fixed; background-blend-mode: screen',
  ].map(style => `${style} => ${styleOf(`<p id=e style="${style}">`, LAYERS)}`);
  record['layers that come from the parent'] = [
    'background: inherit', 'background-image: none, none, none; background-position: inherit',
    'background: red; background-image: inherit',
  ].map(style => `${style} => ${styleOf(
      `<p style="background: url(https://a.test/a.png) 1px 2px round, linear-gradient(red, blue) 3px text"><b id=e style="${style}">`,
      LAYERS)}`);
  record['attributes that stand for a value'] = [
    ['<table background=" https://a.test/a.png "><td id=e>', ['background-image']],
    ['<table id=e background=" https://a.test/a.png "><td>', ['background-image']],
    ['<table><tr id=e background=https://a.test/a.png><td>', ['background-image']],
    ['<table><td id=e background=https://a.test/a.png>', ['background-image']],
    ['<table><td id=e background=" ">', ['background-image']],
    ['<div id=e background=https://a.test/a.png>', ['background-image']],
  ].map(([html, properties]) => `${html} => ${styleOf(html, properties)}`);
  record['attributes of SVG'] = [
    ['<svg><g id=e transform="translate(1) rotate(90 1 2)"/>', ['transform']],
    ['<svg><rect id=e transform="rotate(45)"/>', ['transform']],
    ['<svg><rect id=e transform="scale(2) skewX(10), skewY(20) matrix(1 2 3 4 5 6)"/>', ['transform']],
    ['<svg><rect id=e transform="scale(2) bad"/>', ['transform']],
    ['<svg><rect id=e transform="scale(2)" style="transform: none"/>', ['transform']],
    ['<svg id=e transform="scale(2)"/>', ['transform']],
    ['<svg><marker id=e transform="scale(2)"/>', ['transform']],
    ['<svg><linearGradient id=e gradientTransform="scale(2)"/>', ['transform']],
    ['<svg><pattern id=e patternTransform="scale(2)"/>', ['transform']],
    ['<svg><pattern id=e gradientTransform="scale(2)"/>', ['transform']],
    ['<svg><path id=e d="M1 2L3 4z"/>', ['d']],
    ['<svg><path id=e d="M1 2L3 4Lx"/>', ['d']],
    ['<svg><path id=e d="x"/>', ['d']],
    ['<svg><rect id=e d="M1 2"/>', ['d']],
    ['<svg><rect id=e fill="url(#a) red" stroke=blue stroke-width=3 clip-path="url(#c)"/>',
      ['fill', 'stroke', 'stroke-width', 'clip-path']],
    ['<svg fill=red style="color: lime"><g fill=currentcolor style="color: blue"><rect id=e style="color: red"/>', ['fill']],
  ].map(([html, properties]) => `${html} => ${styleOf(html, properties)}`);
  record['transforms where no box is'] = [
    'display: none', 'display: contents', 'display: inline',
  ].map(style => `${style} => ${styleOf(
      `<p id=e style="${style}; transform: scale(2); translate: 1em 2px">`, ['transform', 'translate'])}`);

  const sheet = document.createElement('style');
  sheet.textContent = `
    #p::before { content: "a" counter(b) attr(title); counter-increment: b 2 }
    #p::after { content: none }
    #p::marker { content: "-"; color: red }
    #q::before { display: block }`;
  document.head.append(sheet);
  // How a URL is to be fetched is not a part of a reference to an element.
  host.innerHTML = '<p id=e>';
  record['modifiers of URLs'] = [
    'clip-path', 'marker-start', 'filter', 'fill', 'offset-path', 'mask-image', 'background-image', 'list-style-image',
  ].map(property => {
    const element = document.getElementById('e');
    element.style.cssText = `${property}: url("#a" cross-origin(anonymous))`;
    return `${property}: ${getComputedStyle(element).getPropertyValue(property)}`;
  });
  record['layers that repeat a position'] = [
    'none, none', 'none, none, none', 'none, none, none, none, none',
  ].map(images => styleOf(
      `<p id=e style="background-image: ${images}; background-position: right 10px bottom 20px, 1px 2px;
          mask-image: ${images}; mask-position: right 10px bottom 20px">`,
      ['background', 'background-position', 'background-position-x', 'mask', 'mask-position']));
  record['layers that repeat one of the positions'] = [
    'background-position-x: right 10px; background-position-y: 1px, bottom 3px',
    'background-position-x: right 10px, left 2px',
  ].map(positions => styleOf(
      `<p id=e style="background-image: none, none, none, none; ${positions}">`,
      ['background-position', 'background-position-x', 'background-position-y']));
  record['filters of the root'] = ['backdrop-filter', 'filter'].flatMap(
      property => [document.documentElement, document.body].map(element => {
        element.style.setProperty(property, 'blur(4px)');
        const value = getComputedStyle(element).getPropertyValue(property);
        element.removeAttribute('style');
        return value;
      }));
  // Where an element goes to another document, only the images that are values of their own or items of a list get
  // its base.
  const base = document.head.appendChild(document.createElement('base'));
  base.href = 'https://b.test/b/';
  const other = document.implementation.createHTMLDocument('');
  other.head.appendChild(other.createElement('base')).href = 'https://a.test/a/';
  const IMAGES = `background-image: url(i.png), image-set(url(s.png) 1x); list-style-image: url(l.png);
      cursor: url(c.png), auto; filter: url(f.svg#a); mask-image: linear-gradient(red, blue), url(m.png);
      content: url(n.png) / 'a'; clip-path: url(k.svg#a); border-image-source: url(#b); --u: url(v.png);
      marker-start: url(r.svg#a)`;
  const imagesOf = element => {
    host.replaceChildren(element);
    const style = getComputedStyle(element);
    return [
      'background-image', 'list-style-image', 'cursor', 'filter', 'mask-image', 'content', 'clip-path',
      'border-image-source', '--u', 'marker-start',
    ].map(property => `${property}: ${style.getPropertyValue(property)}`);
  };
  const elementOf = (from, style) => {
    const element = from.body.appendChild(from.createElement('p'));
    style(element);
    return element;
  };
  const written = elementOf(other, element => { element.style.cssText = IMAGES; });
  record['images of an adopted element'] = imagesOf(written);
  const parsed = elementOf(other, element => element.setAttribute('style', IMAGES));
  const copy = other.body.appendChild(parsed.cloneNode());
  record['images of an adopted element with an attribute'] = imagesOf(parsed);
  base.href = 'https://a.test/a/';
  record['images of a copy that shares its declarations'] = imagesOf(copy);
  base.href = 'https://c.test/c/';
  record['images of an element that stays'] = imagesOf(copy);
  other.body.append(copy);
  // Chrome may still have a style for its declarations, with the old URLs of what refers to an element.
  record['images of an element that comes back'] = imagesOf(copy).slice(0, 2);
  base.remove();

  // Only a pseudo-element with a box has a matrix, and only some elements have a place for such a box.
  sheet.textContent += `
    .b::before { content: ""; transform: scale(2) }
    .n::before { transform: scale(2) }
    .b::backdrop { transform: scale(2) }
    .f::before { content: ""; min-width: auto }`;
  const hasMatrix = (element, pseudo = '::before') => {
    element.classList.add('b');
    host.replaceChildren(element);
    return getComputedStyle(element, pseudo).transform !== 'none';
  };
  record['elements whose pseudo-elements have boxes'] = [
    'a', 'audio', 'br', 'button', 'canvas', 'details', 'dialog', 'div', 'embed', 'fieldset', 'hr', 'iframe', 'img',
    'li', 'meter', 'noscript', 'object', 'option', 'progress', 'select', 'span', 'style', 'table', 'textarea', 'video',
    'wbr', 'x-a',
  ].filter(tag => hasMatrix(document.createElement(tag)));
  record['inputs whose pseudo-elements have boxes'] = [
    'button', 'checkbox', 'color', 'date', 'datetime-local', 'email', 'file', 'hidden', 'image', 'month', 'number',
    'password', 'radio', 'range', 'reset', 'search', 'submit', 'tel', 'text', 'time', 'url', 'week',
  ].filter(type => hasMatrix(Object.assign(document.createElement('input'), {type})));
  record['boxes of pseudo-elements'] = [
    '<p class=n id=e>', '<p class=b id=e style="display: contents">', '<p class=b id=e style="display: none">',
    '<p hidden><b class=b id=e>', '<select class=b id=e multiple>', '<svg class=b id=e>', '<svg><g class=b id=e>',
    '<svg><foreignObject class=b id=e>', '<math><mi class=b id=e>', '<math><mrow class=b id=e>',
    '<p class=f id=e style="display: flex">',
  ].map(html => {
    host.innerHTML = html;
    const style = getComputedStyle(document.getElementById('e'), '::before');
    return `${html} => ${style.transform} / ${style.minWidth}`;
  });
  sheet.textContent += `
    .p::picker-icon { transform: scale(2); display: block }
    option::checkmark { content: ""; transform: scale(2); display: block }`;
  record['boxes of the pseudo-elements of selects'] = [
    '<select class="b p" id=e>', '<select class="b p" id=e multiple>', '<select id=e><option id=o>a',
    '<select id=e size=2><option id=o>a', '<p class="b p" id=e>',
  ].flatMap(html => ['', 'appearance: base-select', 'appearance: none'].map(css => {
    host.innerHTML = html;
    const element = document.getElementById('e');
    element.style.cssText = css;
    const values = ['::before', '::picker-icon'].map(pseudo => getComputedStyle(element, pseudo).transform);
    const option = document.getElementById('o');
    return `${html} ${css} => ${values}${option ? ` / ${getComputedStyle(option, '::checkmark').transform}` : ''}`;
  }));
  record['boxes of ::backdrop without other boxes in the element'] = [
    'canvas', 'img', 'input', 'select', 'textarea',
  ].filter(tag => {
    const element = document.createElement(tag);
    element.popover = 'manual';
    const isClosed = !hasMatrix(element, '::backdrop');
    element.showPopover();
    return isClosed && getComputedStyle(element, '::backdrop').transform !== 'none';
  });
  const dialog = document.createElement('dialog');
  record['boxes of ::backdrop'] = [hasMatrix(dialog, '::backdrop')];
  for (const method of ['show', 'close', 'showModal', 'close']) {
    dialog[method]();
    record['boxes of ::backdrop'].push(getComputedStyle(dialog, '::backdrop').transform);
  }

  host.innerHTML = '<li id=p title=t>a<li id=q>b';
  record['content of pseudo-elements'] = [
    ['p', '::before'], ['p', '::after'], ['p', '::marker'], ['q', '::before'], ['q', '::marker'], ['q', ''],
  ].map(([id, pseudo]) => {
    const style = getComputedStyle(document.getElementById(id), pseudo);
    return `#${id}${pseudo}: ${style.content} / ${style.counterIncrement} / ${style.display}`;
  });
  record['the border image of a control'] = [
    '<input type=checkbox id=e style="border-image: linear-gradient(red, blue) 10% / 3px">',
    '<input type=radio id=e style="border-image-source: linear-gradient(red, blue)">',
    '<input type=checkbox id=e style="appearance: none; border-image-source: linear-gradient(red, blue)">',
  ].map(html => `${html} => ${styleOf(html, ['border-image-source', 'border-image-slice', 'border-image-width'])}`);
  record['a pseudo-element of an element that an image takes the place of'] = [
    '<div id=e style="content: url(https://a.test/a.png)">',
    `<div id=e style="content: url(https://a.test/a.png) / 'alt'">`,
    `<div id=e style="content: url(https://a.test/a.png) 'text'">`,
    '<div id=e style="content: linear-gradient(red, blue)">',
    '<div id=e>',
  ].map(html => {
    host.innerHTML = `<style>#e::before { content: ''; transform: scale(2); display: block }</style>${html}`;
    const result = getComputedStyle(host.querySelector('#e'), '::before').transform;
    host.textContent = '';
    return `${html} => ${result}`;
  });
  record['the language of quote marks'] = [
    '<div lang=de><q id=e lang=fr>a</q></div>', '<q id=e lang=fr>a</q>',
    '<div lang=de><blockquote id=e lang=fr>a</blockquote></div>',
  ].map(html => {
    host.innerHTML = html;
    const e = host.querySelector('#e');
    const result = ['', '::before', '::after'].map(pseudo => getComputedStyle(e, pseudo).webkitLocale).join(' ');
    host.textContent = '';
    return `${html} => ${result}`;
  });
  record['a shape that an element inherits at another zoom'] = [['zoom: 1', 'zoom: 2'], ['zoom: 2', 'zoom: 0.5']]
    .map(([parentZoom, zoom]) => {
      host.innerHTML = `<div style="${parentZoom}; shape-outside: circle(10px at 4px 50%); clip-path: inset(2px round 6px)">` +
        `<div id=e style="${zoom}; shape-outside: inherit; clip-path: inherit"></div></div>`;
      const style = getComputedStyle(host.querySelector('#e'));
      const result = `${style.shapeOutside} / ${style.clipPath}`;
      host.textContent = '';
      return `${parentZoom} > ${zoom} => ${result}`;
    });
  // How far from its box's edge text starts beside a float whose shape leaves 20px of an 80px box, or 50px where
  // Chrome lays the inherited shape out at the float's own zoom.
  record['text beside a float that inherits its shape at another zoom'] = [
    ['', 'width: 80px; height: 80px; shape-outside: inset(0 60px 0 0)'],
    ['', 'zoom: 2; width: 40px; height: 40px; shape-outside: inset(0 30px 0 0)'],
    ['shape-outside: inset(0 30px 0 0)', 'zoom: 2; width: 40px; height: 40px; shape-outside: inherit'],
    ['zoom: 2; shape-outside: inset(0 30px 0 0)', 'zoom: 0.5; width: 80px; height: 80px; shape-outside: inherit'],
  ].map(([parent, float]) => {
    host.innerHTML = `<div id=b style="display: flow-root; width: 300px; font: 10px/10px monospace; ${parent}">` +
      `<div style="float: left; ${float}"></div><span id=e>x</span></div>`;
    let result;
    try {
      result = host.querySelector('#e').getBoundingClientRect().left -
        host.querySelector('#b').getBoundingClientRect().left;
    } catch (error) {
      result = String(error);
    }
    host.textContent = '';
    return `${parent || 'none'} > ${float} => ${result}`;
  });
  host.remove();
  sheet.remove();
  return JSON.stringify(record);
})()
