const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const test = require('node:test');
const vm = require('node:vm');

const html = fs.readFileSync(path.join(__dirname, '..', 'html.h'), 'utf8');
const script = html.match(/<script>([\s\S]*?)<\/script>/)[1];
const requestCode = script.slice(0, script.indexOf('    const fileUpload'));
const dashboard = [{ elements: [{ type: 'refresh' }] }];
const response = (data = dashboard, status = 200) => ({
  ok: status >= 200 && status < 300,
  status,
  json: async () => data,
});

test('the full embedded dashboard script parses', () => {
  assert.doesNotThrow(() => new vm.Script(script));
});

function harness(fetch) {
  let nextTimer = 0;
  const timers = new Map();
  const rendered = [];
  const context = vm.createContext({
    AbortController,
    window: { location: { hostname: 'ess.local' } },
    document: { querySelectorAll: () => [] },
    console: { log() {} },
    fetch,
    render: (groups) => rendered.push(groups),
    setTimeout: (callback, delay) => {
      const id = ++nextTimer;
      timers.set(id, { callback, delay });
      return id;
    },
    clearTimeout: (id) => timers.delete(id),
  });
  vm.runInContext(requestCode + `
    const createPage = async (groups) => render(groups);
    globalThis.api = {
      fetchPage, scheduleRefresh, escapeHtml,
      setPage: (page) => { path = ['', page]; },
      setInterval: (value) => { _updateInterval = value; },
      setPaused: (value) => { _refreshPaused = value; }
    };
  `, context);
  context.api.setPage('app');
  return {
    api: context.api,
    rendered,
    delays: () => [...timers.values()].map((timer) => timer.delay),
    async fire(delay) {
      const entry = [...timers.entries()].find(([, timer]) => timer.delay === delay);
      assert.ok(entry, `Expected a timer with delay ${delay}`);
      timers.delete(entry[0]);
      entry[1].callback();
      await new Promise((resolve) => setImmediate(resolve));
    },
  };
}

test('dashboard resumes refreshing after a network failure', async () => {
  let attempts = 0;
  const h = harness(async (url, options) => {
    assert.equal(url, '/app');
    assert.equal(options.method, 'POST');
    assert.ok(options.signal);
    if (++attempts === 1) throw new TypeError('Failed to fetch');
    return response();
  });
  await h.api.fetchPage('app', '{}', false);
  assert.deepEqual(h.delays(), [2000]);
  await h.fire(2000);
  assert.equal(attempts, 2);
  assert.deepEqual(h.delays(), [2000]);
});

test('initial dashboard failure retries by creating the page', async () => {
  let attempts = 0;
  const h = harness(async () => {
    if (++attempts === 1) throw new Error('offline');
    return response([]);
  });
  await h.api.fetchPage('app', '{}');
  await h.fire(2000);
  assert.equal(h.rendered.length, 1);
});

test('failed configuration writes are never retried', async () => {
  const h = harness(async () => { throw new Error('connection lost'); });
  h.api.setPage('config');
  await h.api.fetchPage('config', '{"update":"update"}');
  assert.deepEqual(h.delays(), []);
});

test('configuration validation errors still render their alert', async () => {
  const h = harness(async () => response([{ elements: [] }], 400));
  h.api.setPage('config');
  await h.api.fetchPage('config', '{"api_key":null}');
  assert.equal(h.rendered.length, 1);
  assert.deepEqual(h.delays(), []);
});

for (const setting of ['disabled', 'paused']) {
  test(`refresh remains stopped when ${setting}`, async () => {
    const h = harness(async () => { throw new Error('offline'); });
    if (setting === 'disabled') h.api.setInterval(0);
    else h.api.setPaused(true);
    await h.api.fetchPage('app', '{}', false);
    assert.deepEqual(h.delays(), []);
  });
}

test('late dashboard responses do not replace another page', async () => {
  let finish;
  const h = harness(() => new Promise((resolve) => { finish = resolve; }));
  const pending = h.api.fetchPage('app', '{}');
  h.api.setPage('config');
  finish(response());
  await pending;
  assert.equal(h.rendered.length, 0);
  assert.deepEqual(h.delays(), []);
});

test('a hung request is aborted and retried', async () => {
  let aborted = false;
  const h = harness((url, { signal }) => new Promise((resolve, reject) => {
    signal.addEventListener('abort', () => {
      aborted = true;
      reject(new Error('aborted'));
    });
  }));
  const pending = h.api.fetchPage('app', '{}', false);
  await h.fire(10000);
  await pending;
  assert.equal(aborted, true);
  assert.deepEqual(h.delays(), [2000]);
});

test('HTTP errors trigger dashboard recovery', async () => {
  const h = harness(async () => response([], 503));
  await h.api.fetchPage('app', '{}', false);
  assert.deepEqual(h.delays(), [2000]);
});

test('scheduling refresh twice leaves only one timer', () => {
  const h = harness(async () => response());
  h.api.scheduleRefresh();
  h.api.scheduleRefresh();
  assert.deepEqual(h.delays(), [2000]);
  h.api.setInterval(0);
  h.api.scheduleRefresh();
  assert.deepEqual(h.delays(), []);
});

test('SSID and password text cannot create HTML attributes or elements', () => {
  const h = harness(async () => response());
  assert.equal(h.api.escapeHtml('" onfocus="alert(1)\'><script>&'),
    '&quot; onfocus=&quot;alert(1)&#39;&gt;&lt;script&gt;&amp;');
});
