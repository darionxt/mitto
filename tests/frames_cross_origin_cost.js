// What refused reads cost a frame whose data: URL holds a document of a mebibyte, against one whose data: URL is
// short: each frame reads its parent's document 2,000 times, catching each SecurityError, and the page then reads the
// frame's alike; the times in milliseconds. Each refusal builds the message that a console would show, of the frames'
// URLs, which Chrome holds parsed. The page is at /app/page?PORT, as for tests/frames_cross_origin_cases.js.
(async () => {
  const READS = 2000;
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
  const record = {};
  for (const [kind, padding] of [['short', 0], ['long', 1 << 20]]) {
    const element = document.createElement('iframe');
    element.src = 'data:text/html,' + encodeURIComponent(`${frameScript}<!--${'x'.repeat(padding)}-->`);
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
