const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const test = require('node:test');
const vm = require('node:vm');

const html = fs.readFileSync(path.join(__dirname, '..', 'html.h'), 'utf8');
const script = html.match(/<script>([\s\S]*?)<\/script>/)[1];
const prefix = script.slice(0, script.indexOf('    const fileUpload'));
const render = script.slice(script.indexOf('    const createPage'),
  script.indexOf("    window.addEventListener('load'"));

function harness(confirm = () => false, fetch = async () => { throw new Error('offline'); }) {
  const nodes = new Map();
  let requests = 0;
  function element(id) {
    const node = {
      style: {}, value: '', disabled: false, events: {},
      addEventListener(event, callback) { this.events[event] = callback; },
    };
    Object.defineProperty(node, 'innerHTML', {
      get() { return this.markup || ''; },
      set(markup) {
        this.markup = markup;
        if (id !== 'main-content') return;
        nodes.clear();
        nodes.set(id, this);
        for (const match of markup.matchAll(/id="([^"]+)"/g))
          nodes.set(match[1], element(match[1]));
        for (const match of markup.matchAll(/<input\b[^>]*id="([^"]+)"[^>]*value="([^"]*)"[^>]*>/g))
          nodes.get(match[1]).value = match[2];
      },
    });
    return node;
  }
  nodes.set('main-content', element('main-content'));
  const context = vm.createContext({
    window: { location: { hostname: '192.168.2.180' } },
    document: { getElementById: (id) => nodes.get(id), querySelectorAll: () => [] },
    console: { log() {} }, AbortController, setTimeout, clearTimeout, confirm,
    fetch: (...args) => { ++requests; return fetch(...args); },
  });
  vm.runInContext(prefix + render + '\npath=["", "config"]; globalThis.render=createPage;', context);
  return { nodes, render: context.render, requests: () => requests };
}

test('collapsing and reopening sections preserves edits and selected files', async () => {
  const h = harness();
  await h.render([{ label: 'Settings', name: 'group', value: 1, elements: [
    { type: 'text', label: 'Setting', name: 'setting', value: 'saved' },
    { type: 'file', label: 'File', name: 'file', value: '' },
  ] }]);
  const input = h.nodes.get('_setting');
  const file = h.nodes.get('_file');
  input.value = 'unsaved';
  file.files = [{ name: 'firmware.bin' }];
  await h.nodes.get('_group_button').events.click({});
  assert.equal(h.nodes.get('_group_content').style.display, 'none');
  assert.equal(h.nodes.get('_group').value, 0);
  await h.nodes.get('_group_button').events.click({});
  assert.equal(h.nodes.get('_group_content').style.display, 'grid');
  assert.equal(h.nodes.get('_setting'), input);
  assert.equal(input.value, 'unsaved');
  assert.equal(h.nodes.get('_file'), file);
  assert.equal(file.files[0].name, 'firmware.bin');
});

test('cancelling reboot leaves the button enabled and sends no request', async () => {
  const h = harness();
  await h.render([{ label: 'Command', name: 'command', value: 1, elements: [
    { type: 'button', label: 'Reboot', name: 'reboot', value: 'reboot', confirm: 'Reboot?' },
  ] }]);
  const button = h.nodes.get('_reboot');
  await button.events.click({ preventDefault() {} });
  assert.equal(button.disabled, false);
  assert.equal(h.requests(), 0);
});

test('a failed command request re-enables its button without replaying it', async () => {
  const h = harness(() => true);
  await h.render([{ label: 'Command', name: 'command', value: 1, elements: [
    { type: 'button', label: 'Update', name: 'update', value: 'update' },
  ] }]);
  const button = h.nodes.get('_update');
  await button.events.click({ preventDefault() {} });
  assert.equal(button.disabled, false);
  assert.equal(h.requests(), 1);
});
