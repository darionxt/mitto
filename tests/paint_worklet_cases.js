// What a paint worklet's global scope has and what registerPaint() does there, for
// tests/test_page_paint_worklet.py. Chrome ran the same in a module that CSS.paintWorklet.addModule() loaded, which
// said each to its console.
(() => {
'use strict';  // As a module's code is.
const said = [];
const say = (...values) => said.push(values);
const attempt = (name, run) => {
  try { say(name, 'fine', String(run())); } catch (e) { say(name, e.name, e.message, e instanceof Error, e.constructor.name); }
};
const builtins = new Set(['Object','Function','Array','Number','parseFloat','parseInt','Infinity','NaN','undefined',
  'Boolean','String','Symbol','Date','Promise','RegExp','Error','AggregateError','EvalError','RangeError','ReferenceError',
  'SyntaxError','TypeError','URIError','globalThis','JSON','Math','Intl','ArrayBuffer','Atomics','Uint8Array','Int8Array',
  'Uint16Array','Int16Array','Uint32Array','Int32Array','Float32Array','Float64Array','Uint8ClampedArray','BigUint64Array',
  'BigInt64Array','DataView','Map','BigInt','Set','WeakMap','WeakSet','WeakRef','Proxy','Reflect','FinalizationRegistry',
  'decodeURI','decodeURIComponent','encodeURI','encodeURIComponent','escape','unescape','eval','isFinite','isNaN']);
const names = Object.getOwnPropertyNames(globalThis);
say('names', names.filter((n) => !builtins.has(n)));
say('missing', [...builtins].filter((n) => !names.includes(n)));
say('chain', (() => { const chain = []; for (let o = globalThis; o; o = Object.getPrototypeOf(o))
  chain.push([Object.prototype.toString.call(o), o.constructor?.name, Object.getOwnPropertyNames(o).slice(0, 5)]); return chain; })());
say('string', String(globalThis), typeof self, typeof window, typeof globalThis.registerPaint, registerPaint.length, registerPaint.name);
say('ratio', devicePixelRatio, typeof Object.getOwnPropertyDescriptor(globalThis, 'devicePixelRatio')?.set);
say('own', ['registerPaint', 'devicePixelRatio'].map((n) => [n, Object.hasOwn(globalThis, n),
  Object.hasOwn(PaintWorkletGlobalScope.prototype, n)]));
attempt('constructor', () => new PaintWorkletGlobalScope());
attempt('eval', () => eval('1 + 1'));
attempt('Function', () => new Function('return 1')());
attempt('Date', () => typeof Date.now());
attempt('random', () => typeof Math.random());
attempt('set ratio', () => { devicePixelRatio = 7; return devicePixelRatio === 7; });
attempt('buffer', () => new SharedArrayBuffer(1).byteLength);
class Paint { paint() {} }
const having = (statics) => Object.assign(class { paint() {} }, statics);
attempt('none', () => registerPaint());
attempt('one', () => registerPaint('a1'));
attempt('null', () => registerPaint('a2', null));
attempt('object', () => registerPaint('a3', {}));
attempt('empty', () => registerPaint('', Paint));
attempt('empty and no function', () => registerPaint('', 1));
attempt('fine', () => registerPaint('b1', Paint));
attempt('twice', () => registerPaint('b1', Paint));
attempt('same class', () => registerPaint('b2', Paint));
attempt('number', () => registerPaint(1, class { paint() {} }));
attempt('symbol', () => registerPaint(Symbol('s'), Paint));
attempt('arrow', () => registerPaint('c1', () => {}));
attempt('method', () => registerPaint('c2', { m() {} }.m));
attempt('bound', () => registerPaint('c3', Paint.bind(null)));
attempt('function', () => registerPaint('c4', function () {}));
attempt('no paint', () => registerPaint('c5', class {}));
attempt('paint number', () => { class X {} X.prototype.paint = 1; registerPaint('c6', X); });
attempt('paint undefined', () => { class X {} X.prototype.paint = undefined; registerPaint('c7', X); });
attempt('prototype null', () => { function X() {} X.prototype = null; registerPaint('c8', X); });
attempt('prototype number', () => { function X() {} X.prototype = 1; registerPaint('c9', X); });
attempt('prototype function', () => { function X() {} X.prototype = Object.assign(() => {}, {paint() {}}); registerPaint('c10', X); });
attempt('static paint', () => registerPaint('c11', class { static paint() {} }));
for (const [name, value] of Object.entries({
  undefined: undefined, null: null, number: 1, string: 'color', empty: [], names: ['color', '--x', 'colour', 'all'],
  numbers: [1, 2], symbols: [Symbol('s')], object: {}, set: new Set(['color']), dashes: ['--'], aliases: ['-webkit-mask', 'word-wrap'],
  nested: [['color']], nulls: [null],
})) attempt('inputProperties ' + name, () => registerPaint('d-' + name, having({ inputProperties: value })));
for (const [name, value] of Object.entries({
  undefined: undefined, null: null, number: 1, string: '*', empty: [], one: ['<length>'], many: ['*', '<color>#', 'a | b'],
  bad: ['<nothing>'], blank: [''], numbers: [1],
})) attempt('inputArguments ' + name, () => registerPaint('e-' + name, having({ inputArguments: value })));
for (const [name, value] of Object.entries({
  undefined: undefined, null: null, number: 1, string: 'x', empty: {}, opaque: { alpha: false }, truthy: { alpha: 'x' }, array: [],
})) attempt('contextOptions ' + name, () => registerPaint('f-' + name, having({ contextOptions: value })));
for (const key of ['inputProperties', 'inputArguments', 'contextOptions'])
  attempt('throwing ' + key, () => { const X = class { paint() {} };
    Object.defineProperty(X, key, { get() { throw new RangeError('mine ' + key); } }); registerPaint('h-' + key, X); });
attempt('name after error', () => registerPaint('c5', Paint));
attempt('name of a duplicate, no constructor', () => registerPaint('b1', () => {}));
return JSON.stringify(said);
})()
