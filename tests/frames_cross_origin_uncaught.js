// Reads of another origin's window that no script catches, whose SecurityErrors a console reports: each frame of
// /uncaught reads its parent's document, of another origin, and its name in an async function, whose promise rejects
// with no handler, the page then reads the frame's alike, and last with a function of a removed frame. The page is at
// /app/page?PORT, as for tests/frames_cross_origin_cases.js, with frames of another site, of another origin of its site,
// of its own URL but sandboxed, and of a data: URL; /uncaught.js is the frames' script.
(async () => {
  const settle = (milliseconds) => new Promise((resolve) => setTimeout(resolve, milliseconds));
  const KINDS = [
    [`http://localhost:${location.port}/uncaught`, null],
    [`http://127.0.0.1:${location.search.slice(1)}/uncaught`, null],
    ['/uncaught', 'allow-scripts'],
    [`data:text/html,<script src="${location.origin}/uncaught.js"></script>`, null],
  ];
  for (const [src, sandbox] of KINDS) {
    const element = document.createElement('iframe');
    if (sandbox) element.sandbox = sandbox;
    element.src = src;
    document.body.appendChild(element);
    await new Promise((resolve) => element.addEventListener('load', resolve, {once: true}));
    await settle(300);
    setTimeout(() => { element.contentWindow.document; });
    setTimeout(async () => { element.contentWindow.name; });
    await settle(300);
  }
  // A function kept from a removed frame of the page's origin, which reads each frame's document: Blink's "restricted"
  // frame, for one in its process.
  const holder = document.createElement('iframe');
  holder.src = '/blank';
  document.body.appendChild(holder);
  await new Promise((resolve) => holder.addEventListener('load', resolve, {once: true}));
  const read = holder.contentWindow.Function('w', 'w.document;');
  holder.remove();
  for (const element of document.querySelectorAll('iframe')) setTimeout(() => { read(element.contentWindow); });
  await settle(300);
  return 'done';
})()
