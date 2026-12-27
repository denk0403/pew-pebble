// Run after pebble build. Exercise Clay and Pew together using the packaged JS.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');
const manifest = require('../build/appinfo.json');
const bundle = fs.readFileSync(__dirname + '/../build/pebble-js-app.js', 'utf8');
const storage = new Map();
const messages = [];

function launch() {
  const events = {};
  vm.runInNewContext(bundle, {
    localStorage: {
      getItem: key => storage.get(key) || null,
      setItem: (key, value) => storage.set(key, value)
    },
    Pebble: {
      addEventListener: (name, fn) => { events[name] = fn; },
      getAccountToken: () => '',
      getWatchToken: () => '',
      openURL: url => {
        assert.ok(url.startsWith('data:text/html'));
        const page = decodeURIComponent(url);
        for (const label of ['Sound effects', 'Vibration', 'Save']) {
          assert.ok(page.includes(label));
        }
      },
      sendAppMessage: data => messages.push({ ...data })
    }
  });
  events.ready();
  return events;
}

assert.ok(manifest.capabilities.includes('configurable'));
let app = launch();
assert.equal(messages.length, 0);
for (const sound of [false, true]) {
  for (const vibration of [true, false]) {
    app.showConfiguration();
    const response = JSON.stringify({
      SoundEnabled: { value: sound },
      VibrationEnabled: { value: vibration }
    });
    const expected = {
      [manifest.messageKeys.SoundEnabled]: Number(sound),
      [manifest.messageKeys.VibrationEnabled]: Number(vibration)
    };
    app.webviewclosed({ response: encodeURIComponent(response) });
    assert.deepEqual(messages.pop(), expected);
    app.showConfiguration();
    app.webviewclosed({ response: '' });
    assert.equal(messages.length, 0);
    app = launch();
    assert.deepEqual(messages.pop(), expected);
  }
}
console.log('Phone settings tests passed');
