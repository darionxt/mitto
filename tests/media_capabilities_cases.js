// What navigator.mediaCapabilities does with configurations that few pages write: wrong ones, odd types, key systems
// that no browser has. tests/test_page_media_capabilities.py runs it in a Page, and Chrome ran it for
// tests/data/media_capabilities_cases.json. The promise gives what a window and a worker of it saw: of each question
// the answer, a digit each for supported, smooth and powerEfficient, or the error, and which answers came at once.
(async () => {
  const ask = async () => {
    const video = (contentType, more) => ({contentType, width: 1280, height: 720, bitrate: 1e6, framerate: 30, ...more});
    const vp8 = video('video/webm; codecs="vp8"');
    const opus = {contentType: 'audio/webm; codecs="opus"'};
    const without = (member) => { const {[member]: _, ...rest} = vp8; return rest; };
    const keySystem = (more) => ({type: 'file', video: vp8, keySystemConfiguration: {keySystem: 'org.example.none', ...more}});
    const shared = (type) => [
      [], [{}], [{type}], [{type: 'bogus', video: vp8}], [{video: vp8}], [{type, video: {}}], [{type, audio: {}}],
      ...['contentType', 'width', 'height', 'bitrate', 'framerate'].map((member) => [{type, video: without(member)}]),
      ...[0, -1, '30', '24000/1001', 'NaN', 1e-9, 1e9].map((framerate) => [{type, video: {...vp8, framerate}}]),
      ...[[0, 0], [-1, 720], [2 ** 31, 720], [2 ** 32, 2 ** 32], ['x', 720]].map(([width, height]) => [{type, video: {...vp8, width, height}}]),
      ...['bogus', 'smpteSt2086'].map((hdrMetadataType) => [{type, video: {...vp8, hdrMetadataType}}]),
      [{type, video: {...vp8, colorGamut: 'bogus'}}], [{type, video: {...vp8, transferFunction: 'bogus'}}],
      [{type, video: {...vp8, scalabilityMode: 'L1T1'}}], [{type, video: {...vp8, spatialScalability: false}}],
    ];
    const file = [
      ...['', 'bogus', 'video', 'video/', 'video/webm', 'video/webm;', 'VIDEO/WebM; CODECS="vp8"', ' video/webm; codecs="vp8"', 'video/webm; codecs="VP8"',
        'video/webm; codecs="vp8"; a=b', 'video/webm; a=b', 'video/webm; codecs=vp8', 'video/webm; codecs="vp8, opus"', 'video/webm; codecs="opus"',
        'video/webm; codecs=" vp8 "', 'video/webm; codecs="vp9"', 'video/webm; codecs="bogus"', 'video/mp4; codecs="avc1"', 'video/mp4; codecs="avc1.42E0FF"',
        'video/mp4; codecs="avc1.66.30"', 'video/mp4; codecs="hev1"', 'video/mp4; codecs="\u00e9\u4e2d"', 'video/mp2t; codecs="avc1.42E01E"',
        'video/matroska; codecs="avc1.42E01E"', 'video/ogg; codecs="vp8"', 'application/ogg; codecs="vp8"', 'application/mp4; codecs="avc1.42E01E"',
        'application/x-mpegurl; codecs="avc1.42E01E"', 'audio/webm; codecs="vp8"', 'audio/mp4; codecs="avc1.42E01E"', 'image/webm; codecs="vp8"',
      ].map((contentType) => ({video: {...vp8, contentType}})),
      ...['', 'audio/', 'audio/webm', 'audio/mpeg', 'audio/mpeg; codecs="mp3"', 'audio/flac', 'audio/aac', 'audio/wav', 'audio/wav; codecs="1"', 'audio/ogg; codecs="vorbis"',
        'AUDIO/WEBM; codecs="opus"', 'audio/webm; codecs="opus"; a=b', 'audio/webm; codecs="vp8"', 'audio/mp4; codecs="mp4a.40"', 'audio/mp4; codecs="mp4a.40.02"',
        'audio/mp4; codecs="bogus"', 'application/ogg; codecs="opus"', 'video/webm; codecs="opus"', 'application/webm; codecs="opus"',
      ].map((contentType) => ({audio: {contentType}})),
      {video: vp8, audio: opus}, {video: vp8, audio: {contentType: 'audio/webm; codecs="bogus"'}}, {video: {...vp8, contentType: 'video/webm; codecs="bogus"'}, audio: opus},
      {video: {...vp8, framerate: 0}, audio: {contentType: ''}},
    ];
    const webrtc = [
      ...['', 'bogus', 'video/', 'video/vp8', 'VIDEO/VP8', 'application/VP8', 'video/VP8; a=b', 'video/VP9; PROFILE-ID=1', 'video/VP9; profile-id=3', 'video/VP9; profile-id=4',
        'video/VP9; profile-id="2"', 'video/VP9; profile-id=02', 'video/VP9; profile-id=+2', 'video/AV1X', 'video/AV1; profile=2', 'video/H264; profile-level-id=42E01F',
        'video/H264; profile-level-id=42e0ff', 'video/H264; profile-level-id=0', 'video/H264; packetization-mode=2', 'video/H264; packetization-mode=01', 'video/H265; tier-flag=1',
        'video/H265; level-id=94',
      ].map((contentType) => ({video: {...vp8, contentType}})),
      ...['video/VP8', 'video/VP9', 'video/AV1', 'video/H264'].map((contentType) => ({video: {...vp8, contentType, spatialScalability: true}})),
      ...['audio/OPUS', 'audio/opus; a=b', 'audio/', 'video/opus', 'application/opus'].map((contentType) => ({audio: {contentType}})),
      {video: video('video/VP8'), audio: {contentType: 'audio/opus'}}, {video: video('video/VP8'), audio: {contentType: 'audio/bogus'}},
      ...[0.1, 999, 1001].map((framerate) => ({video: video('video/VP8', {framerate})})),
      ...[[0, 720], [38400, 2160], [38400, 2161], [65536, 65536], [65536, 32768]].map(([width, height]) => ({video: video('video/VP8', {width, height})})),
      ...['', 'l1t1', 'L2T1h', 'L2T2_KEY_SHIFT', 'L4T1'].map((scalabilityMode) => ({video: video('video/VP9', {scalabilityMode})})),
      // Chrome 157 takes these, where web-platform-tests want an error.
      ...[{colorGamut: 'srgb'}, {transferFunction: 'srgb'}, {hdrMetadataType: 'smpteSt2086', colorGamut: 'rec2020', transferFunction: 'pq'}].map((more) => ({video: video('video/VP9', more)})),
    ].map((configuration) => [{type: 'webrtc', ...configuration}]);
    const keySystems = [
      keySystem(), keySystem({keySystem: ''}), {type: 'file', video: vp8, keySystemConfiguration: {}}, {...keySystem(), type: 'webrtc'}, keySystem({audio: {}}),
      {...keySystem({video: {}}), video: undefined, audio: opus}, keySystem({video: {robustness: 'x'}}), keySystem({distinctiveIdentifier: 'bogus'}),
      {...keySystem(), video: {...vp8, contentType: 'video/webm; codecs="bogus"'}}, {...keySystem({keySystem: ''}), video: {...vp8, contentType: 'video/webm; codecs="bogus"'}},
    ].map((configuration) => [configuration]);
    const questions = {
      decodingInfo: [
        ...shared('file'), ...file.flatMap((configuration) => [[{type: 'file', ...configuration}], [{type: 'media-source', ...configuration}]]), ...webrtc, ...keySystems,
      ],
      encodingInfo: [...shared('webrtc'), [{type: 'record', video: vp8}], [{type: 'record'}], [{type: 'file', video: vp8}], ...webrtc],
    };

    const {mediaCapabilities} = navigator;
    const answers = {};
    for (const [method, calls] of Object.entries(questions)) {
      answers[method] = [];
      for (const call of calls) {
        const answer = await mediaCapabilities[method](...call).then(
          ({supported, smooth, powerEfficient}) => [supported, smooth, powerEfficient].map(Number).join(''), String);
        answers[method].push([JSON.stringify(call), answer]);
      }
    }
    // A worker's answer for a key system is an error.
    const shapes = await Promise.all([
      mediaCapabilities.decodingInfo({type: 'file', video: vp8}), mediaCapabilities.decodingInfo(keySystem()),
      mediaCapabilities.encodingInfo({type: 'webrtc', video: video('video/VP8')}),
    ].map((promise) => promise.then((info) => [JSON.stringify(info), Object.getPrototypeOf(info) === Object.prototype], String)));

    // Which of these have settled once some microtasks have run: the others wait for a task.
    const atOnce = [];
    const calls = {
      'a file': ['decodingInfo', {type: 'file', video: vp8}],
      'a sound': ['decodingInfo', {type: 'file', audio: opus}],
      'an unknown codec': ['decodingInfo', {type: 'file', video: {...vp8, contentType: 'video/webm; codecs="bogus"'}}],
      'an error': ['decodingInfo', {type: 'file'}],
      'a key system': ['decodingInfo', keySystem()],
      'a call': ['decodingInfo', {type: 'webrtc', video: video('video/VP8')}],
      'a call of no size': ['decodingInfo', {type: 'webrtc', video: video('video/VP8', {width: 0})}],
      'a call\'s sound': ['decodingInfo', {type: 'webrtc', audio: {contentType: 'audio/opus'}}],
      'a call to send': ['encodingInfo', {type: 'webrtc', video: video('video/VP8')}],
      'a call to send of an unknown codec': ['encodingInfo', {type: 'webrtc', video: video('video/bogus')}],
    };
    const all = Object.entries(calls).map(([name, [method, configuration]]) => {
      const settled = () => { atOnce.push(name); };
      return mediaCapabilities[method](configuration).then(settled, settled);
    });
    for (let i = 0; i < 50; i++) await null;
    const settledAtOnce = [...atOnce].sort();
    await Promise.all(all);
    return {...answers, shapes, atOnce: settledAtOnce};
  };

  const worker = new Worker(URL.createObjectURL(new Blob([`(${ask})().then(postMessage, (error) => setTimeout(() => { throw error; }))`])));
  const ofWorker = new Promise((resolve, reject) => {
    worker.onmessage = ({data}) => resolve(data);
    worker.onerror = ({message}) => reject(new Error(message));
  });
  return {page: await ask(), worker: await ofWorker};
})()
