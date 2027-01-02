// What navigator.mediaCapabilities.decodingInfo() answers to a key system in places that the permissions policy lets
// use encrypted media and in places that it does not. tests/test_page_media_capabilities.py runs it in a Page, and
// Chrome ran it for tests/data/media_capabilities_cases.json. The promise gives the answers of the document and of a
// sandboxed iframe, whose origin is another: of each its own, its worker's and that of a worker of its worker. The
// workers are of data: URLs, whose origin is another as well.
(async () => {
  const ask = `navigator.mediaCapabilities.decodingInfo({
    type: 'file',
    video: {contentType: 'video/webm; codecs="vp8"', width: 1280, height: 720, bitrate: 1e6, framerate: 30},
    keySystemConfiguration: {keySystem: 'org.example.none'},
  }).then(({supported}) => String(supported), String)`;
  const inWorker = (expression) => `new Promise((resolve, reject) => {
    const source = ${JSON.stringify(`${expression}.then(postMessage)`)};
    self.worker = new Worker('data:text/javascript,' + encodeURIComponent(source));
    worker.onmessage = ({data}) => resolve(data);
    worker.onerror = ({message}) => reject(new Error(message));
  })`;
  const all = `Promise.all([${ask}, ${inWorker(ask)}, ${inWorker(inWorker(ask))}]).catch(String)`;

  const sandboxed = new Promise((resolve) => {
    addEventListener('message', ({data}) => resolve(data), {once: true});
  });
  const iframe = document.createElement('iframe');
  iframe.sandbox = 'allow-scripts';
  iframe.srcdoc = `<script>${all}.then((answers) => parent.postMessage(answers, '*'))<\/script>`;
  document.documentElement.append(iframe);
  return {document: await (0, eval)(all), sandboxed: await sandboxed};
})()
