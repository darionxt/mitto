// The script of the frames of tests/frames_cross_origin_cases.js, which answers its parent's messages: to 'probe', what
// it reaches of its parent's window, of another origin, after a call of the parent's own postMessage(); to 'echo', the
// message and its origin. It answers with its own postMessage() on its parent's window, which reaches any parent.
const answer = (data) => postMessage.call(parent, data, '*');
const show = (value) => {
  if (value === undefined) return 'undefined';
  if (value === null || ['boolean', 'number', 'string'].includes(typeof value)) return value;
  if (value === parent) return 'parent';
  if (typeof value === 'function') return `function ${value.name}/${value.length}`;
  return 'object';
};
const attempt = (run) => {
  try {
    return show(run());
  } catch (error) {
    const kind = error instanceof DOMException ? 'DOMException' : error instanceof Error ? error.constructor.name
      : 'foreign';
    return `threw ${kind} ${error.name} ${error.code ?? ''}: ${error.message}`;
  }
};
addEventListener('message', (event) => {
  if (event.data === 'echo') {
    answer(['echo', event.origin]);
    return;
  }
  if (event.data !== 'probe') return;
  const direct = attempt(() => parent.postMessage('direct', '*'));
  answer({
    direct,
    document: attempt(() => parent.document),
    name: attempt(() => parent.name),
    location: attempt(() => parent.location.href),
    length: attempt(() => parent.length),
    'top is parent': attempt(() => parent.top === top),
    'frames is parent': attempt(() => parent.frames === parent),
    'parent of parent': attempt(() => parent.parent),
    postMessage: attempt(() => parent.postMessage),
    'own postMessage': attempt(() => parent.postMessage === postMessage),
    ownKeys: attempt(() => Reflect.ownKeys(parent).map(String).join(',')),
    'name =': attempt(() => { parent.name = 'x'; }),
    getPrototypeOf: attempt(() => Object.getPrototypeOf(parent)),
  });
});
