// When navigator.mediaCapabilities.decodingInfo() answers a question for a key system, and what it writes to the
// console. tests/test_page_media_capabilities.py runs it in a Page, and Chrome ran it for
// tests/data/media_capabilities_cases.json. For each iframe the promise gives the questions of some rounds that are
// settled once some microtasks have run, where the others wait for a task, and all of them in the order of settling.
(async () => {
  const sound = {contentType: 'audio/webm; codecs="opus"'};
  const video = {contentType: 'video/webm; codecs="vp8"', width: 1280, height: 720, bitrate: 1e6, framerate: 30};
  const ofKeySystem = (streams, keySystem = 'org.example.none', more = {}) => ({type: 'file', ...streams, keySystemConfiguration: {keySystem, ...more}});
  const rounds = {
    asked: {'a sound': ofKeySystem({audio: sound}), 'a video': ofKeySystem({video}), 'no name': ofKeySystem({video}, '')},
    refused: {'no name': ofKeySystem({video}, ''), 'an unknown codec': ofKeySystem({audio: {contentType: 'audio/webm; codecs="none"'}}), 'no key system': {type: 'file', video}},
  };

  const open = async () => {
    const iframe = document.createElement('iframe');
    iframe.srcdoc = '<title>t</title>';
    const loaded = new Promise((resolve) => iframe.addEventListener('load', resolve, {once: true}));
    document.documentElement.append(iframe);
    await loaded;
    return iframe.contentWindow.navigator.mediaCapabilities;
  };
  const run = async (mediaCapabilities, questions) => {
    const settled = [];
    const all = Object.entries(questions).map(([name, question]) => {
      const settle = () => { settled.push(name); };
      return mediaCapabilities.decodingInfo(question).then(settle, settle);
    });
    for (let i = 0; i < 50; i++) await null;
    const atOnce = [...settled];
    await Promise.all(all);
    return {atOnce, settled};
  };
  const inFrame = async (...names) => {
    const mediaCapabilities = await open();
    const answers = [];
    for (const name of names) answers.push([name, await run(mediaCapabilities, rounds[name])]);
    return answers;
  };
  const frames = [await inFrame('asked', 'asked'), await inFrame('refused', 'asked', 'asked')];

  const widevine = (streams, more) => ofKeySystem(streams, 'com.widevine.alpha', more);
  for (const question of [
    widevine({video}), widevine({video}, {video: {}}), widevine({video, audio: sound}, {video: {robustness: ''}, audio: {robustness: 'SW_SECURE_CRYPTO'}}),
    widevine({video: {...video, contentType: 'video/webm; codecs="vp8.0"'}}),
    // These have a robustness, no video, or another name.
    widevine({video}, {video: {robustness: 'SW_SECURE_CRYPTO'}}), widevine({audio: sound}),
    ofKeySystem({video}, 'com.widevine.alpha.experiment'), ofKeySystem({video}, 'COM.WIDEVINE.ALPHA'),
  ]) await navigator.mediaCapabilities.decodingInfo(question);
  return frames;
})()
