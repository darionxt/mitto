// What navigator.mediaCapabilities answers across frames: when a page calls the methods of its own MediaCapabilities on
// the object of an iframe whose permissions policy has no encrypted media, when it calls the iframe's methods on its
// own object, and both once the iframe is gone. tests/test_page_media_capabilities.py runs it in a Page, and Chrome ran
// it for tests/data/media_capabilities_cases.json. An answer is a digit each for supported, smooth and powerEfficient,
// with the realms of the promise and of its object, or the error, or "pending".
(async () => {
  const sound = {contentType: 'audio/webm; codecs="opus"'};
  const video = (contentType) => ({contentType, width: 1280, height: 720, bitrate: 1e6, framerate: 30});
  const vp8 = video('video/webm; codecs="vp8"');
  const keySystemConfiguration = {keySystem: 'org.example.none'};
  const unreadable = {contentType: 'audio/webm; codecs="none"'};
  const questions = {
    'sound': ['decodingInfo', {type: 'file', audio: sound}],
    'unreadable sound': ['decodingInfo', {type: 'file', audio: unreadable}],
    'video': ['decodingInfo', {type: 'file', video: vp8}],
    'encrypted sound': ['decodingInfo', {type: 'file', audio: sound, keySystemConfiguration}],
    'encrypted unreadable sound': ['decodingInfo', {type: 'file', audio: unreadable, keySystemConfiguration}],
    'encrypted video': ['decodingInfo', {type: 'file', video: vp8, keySystemConfiguration}],
    'received sound': ['decodingInfo', {type: 'webrtc', audio: {contentType: 'audio/opus'}}],
    'received unknown sound': ['decodingInfo', {type: 'webrtc', audio: {contentType: 'audio/none'}}],
    'received video': ['decodingInfo', {type: 'webrtc', video: video('video/VP8')}],
    'sent sound': ['encodingInfo', {type: 'webrtc', audio: {contentType: 'audio/opus'}}],
    'sent video': ['encodingInfo', {type: 'webrtc', video: video('video/VP8')}],
  };

  const iframe = document.createElement('iframe');
  iframe.allow = "encrypted-media 'none'";
  iframe.srcdoc = '<title>t</title>';
  const loaded = new Promise((resolve) => iframe.addEventListener('load', resolve, {once: true}));
  document.documentElement.append(iframe);
  await loaded;
  const ours = {Promise, Object, methods: MediaCapabilities.prototype, receiver: navigator.mediaCapabilities};
  const {contentWindow: other} = iframe;
  const theirs = {Promise: other.Promise, Object: other.Object, methods: other.MediaCapabilities.prototype, receiver: other.navigator.mediaCapabilities};

  const realm = (value, name) => [['ours', ours], ['theirs', theirs]].find(([, {[name]: {prototype}}]) => Object.getPrototypeOf(value) === prototype)?.[0];
  const ask = ({methods}, {receiver}) => Object.entries(questions).map(([asked, [name, question]]) => {
    const promise = methods[name].call(receiver, question);
    const row = ['pending'];
    const settled = promise.then((info) => {
      const digits = [info.supported, info.smooth, info.powerEfficient].map(Number).join('');
      row.splice(0, 1, digits, realm(promise, 'Promise'), realm(info, 'Object'));
    }, (error) => row.splice(0, 1, String(error)));
    return {asked, row, settled};
  });
  const rows = (answers) => Object.fromEntries(answers.map(({asked, row}) => [asked, row]));
  const settle = async (answers) => {
    await Promise.all(answers.map(({settled}) => settled));
    return rows(answers);
  };

  const inFrame = {borrowed: await settle(ask(ours, theirs)), lent: await settle(ask(theirs, ours))};
  iframe.remove();
  const removed = {borrowed: ask(ours, theirs), own: ask(theirs, theirs), lent: ask(theirs, ours)};
  // Asked later and answered, so that none of those before it is still on its way.
  await settle(ask(ours, ours));
  await new Promise((resolve) => setTimeout(resolve, 100));
  return {inFrame, removed: Object.fromEntries(Object.entries(removed).map(([name, answers]) => [name, rows(answers)]))};
})()
