// What refused reads cost a frame whose URL is a mebibyte long, against one whose URL is short: each frame reads its
// parent's document 2,000 times, catching each SecurityError, and the page then reads the frame's alike; the times in
// milliseconds. Each refusal builds the message that a console would show, of the frames' URLs, which Chrome holds
// parsed: a data: URL that holds a long document, also sandboxed, and a sandboxed frame's URL of the page's origin with
// a long fragment, of which a sandbox's message gives the origin. The page is at /app/page?PORT, as for
// tests/frames_cross_origin_cases.js, whose server answers /echo?QUERY with QUERY, decoded.
(async () => {
  const READS = 2000;
  const LONG = 'x'.repeat(1 << 20);
  const frameScript = `<script>
const start = performance.now();
for (let i = 0; i < ${READS}; i++) {
  try {
    parent.document;
  } catch {
  }
}
parent.postMessage(performance.now() - start, '*');
</script>`;
  const KINDS = {
    short: (element) => { element.src = 'data:text/html,' + encodeURIComponent(frameScript); },
    long: (element) => { element.src = 'data:text/html,' + encodeURIComponent(`${frameScript}<!--${LONG}-->`); },
    sandboxed: (element) => {
      element.sandbox = 'allow-scripts';
      element.src = `/echo?${encodeURIComponent(frameScript)}#${LONG}`;
    },
    'sandboxed data': (element) => {
      element.sandbox = 'allow-scripts';
      element.src = 'data:text/html,' + encodeURIComponent(`${frameScript}<!--${LONG}-->`);
    },
  };
  const record = {};
  for (const [kind, configure] of Object.entries(KINDS)) {
    const element = document.createElement('iframe');
    configure(element);
    const posted = new Promise((resolve) => addEventListener('message', resolve, {once: true}));
    document.body.appendChild(element);
    const frame = (await posted).data;
    const start = performance.now();
    for (let i = 0; i < READS; i++) {
      try {
        element.contentWindow.document;
      } catch {
      }
    }
    record[kind] = {frame, page: performance.now() - start};
    element.remove();
  }
  return record;
})()
