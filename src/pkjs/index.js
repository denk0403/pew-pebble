var Clay = require('@rebble/clay');

new Clay([
  { type: 'heading', defaultValue: 'Pew' },
  {
    type: 'section',
    items: [
      { type: 'heading', defaultValue: 'Wrist flicks' },
      {
        type: 'slider',
        messageKey: 'Sensitivity',
        label: 'Sensitivity',
        min: 0,
        max: 100,
        step: 1,
        defaultValue: 50,
        description: 'Slide left for broader flicks or right for lighter ones.'
      }
    ]
  },
  {
    type: 'section',
    items: [
      { type: 'heading', defaultValue: 'Shot feedback' },
      {
        type: 'toggle',
        messageKey: 'SoundEnabled',
        label: 'Sound effects',
        defaultValue: true
      },
      {
        type: 'toggle',
        messageKey: 'VibrationEnabled',
        label: 'Vibration',
        defaultValue: true
      }
    ]
  },
  { type: 'submit', defaultValue: 'Save' }
]);

// Clay sends changes on Save. Replay saved choices on startup in case
// the watch was disconnected or Pew was closed when the user saved.
Pebble.addEventListener('ready', function() {
  var saved = localStorage.getItem('clay-settings');
  if (saved) {
    Pebble.sendAppMessage(Clay.prepareSettingsForAppMessage(JSON.parse(saved)));
  }
});
