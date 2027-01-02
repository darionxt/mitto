// Asks what a call could carry, for the canvas format that WebGPU prefers, and for WebXR's sessions, in a page of a
// secure context and in frames of it. tests/test_page_machine_values.py runs it in a Page, and
// tests/data/machine_values_cases.json has what it gave in Chrome.
(async () => {
  const attempt = (ask) => { try { return ask(); } catch (error) { return String(error); } };
  const settled = (promise) => promise.then((value) => value, String);
  const kinds = ['audio', 'video', 'AUDIO', ' video', '', 'application', null, undefined];
  const capabilities = Object.fromEntries([RTCRtpSender, RTCRtpReceiver].map((type) => [type.name, {
    of: kinds.map((kind) => attempt(() => type.getCapabilities(kind))),
    none: attempt(() => type.getCapabilities()),
    isNew: type.getCapabilities('audio') !== type.getCapabilities('audio'),
    isPlain: Object.getPrototypeOf(type.getCapabilities('audio')) === Object.prototype,
    isFrozen: Object.isFrozen(type.getCapabilities('audio').codecs),
  }]));

  const modes = ['inline', 'immersive-vr', 'immersive-ar', 'INLINE', undefined];
  const sessions = (xr) => Promise.all(modes.map((mode) => settled(xr.isSessionSupported(mode))));
  const frameWith = async (allow) => {
    const frame = document.createElement('iframe');
    frame.allow = allow;
    frame.srcdoc = 'frame';
    const loaded = new Promise((resolve) => { frame.onload = resolve; });
    document.documentElement.append(frame);
    await loaded;
    return frame;
  };
  const withheld = await frameWith("xr-spatial-tracking 'none'");
  const gone = await frameWith('');
  const {navigator: goneNavigator, RTCRtpSender: GoneSender} = gone.contentWindow;
  const {gpu: goneGpu, xr: goneXr} = goneNavigator;
  gone.remove();
  // The getter of one window called for the navigator of another is what makes that one's XRSystem.
  const borrowed = await frameWith("xr-spatial-tracking 'none'");
  const {get: xrOf} = Object.getOwnPropertyDescriptor(Navigator.prototype, 'xr');
  const borrowedXr = xrOf.call(borrowed.contentWindow.navigator);

  const order = [];
  const both = [navigator.xr.isSessionSupported('immersive-vr').then(() => order.push('immersive-vr')),
                navigator.xr.isSessionSupported('inline').then(() => order.push('inline'))];
  await null;
  await null;
  order.push('two microtasks');
  await Promise.all(both);

  const source = 'postMessage([navigator.gpu.getPreferredCanvasFormat(), typeof XRSystem, typeof RTCRtpSender])';
  const worker = new Worker(URL.createObjectURL(new Blob([source])));
  const inWorker = await new Promise((resolve) => { worker.onmessage = ({data}) => resolve(data); });
  worker.terminate();
  return {
    capabilities,
    canvasFormat: navigator.gpu.getPreferredCanvasFormat(),
    sessions: await sessions(navigator.xr),
    order,
    inWorker,
    withheld: await sessions(withheld.contentWindow.navigator.xr),
    borrowed: [borrowedXr === borrowed.contentWindow.navigator.xr, borrowedXr instanceof borrowed.contentWindow.XRSystem,
               ...await sessions(borrowedXr)],
    gone: [await settled(goneXr.isSessionSupported('inline')), goneNavigator.xr, goneGpu.getPreferredCanvasFormat(),
           attempt(() => GoneSender.getCapabilities('audio'))],
  };
})()
