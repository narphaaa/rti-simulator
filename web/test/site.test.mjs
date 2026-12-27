// opens the real site in a real browser and uses it.

import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import { createServer } from 'node:http';
import { extname, join, normalize } from 'node:path';
import { after, before, describe, test } from 'node:test';
import { fileURLToPath } from 'node:url';

import { chromium } from 'playwright';

const ROOT = fileURLToPath(new URL('../../viewer', import.meta.url));
const PACKAGES = fileURLToPath(new URL('../node_modules', import.meta.url));

// the site loads three.js from public CDNs. the tests answer those requests
// with the same files from npm, so they can't fail because a CDN is having a
// bad day. a URL that isn't in the npm package is reported as missing.
const CDN = [
  ['https://cdn.jsdelivr.net/npm/three@0.188.0/', 'three'],
  ['https://cdn.jsdelivr.net/npm/three@0.128.0/', 'three-r128'],
  ['https://cdnjs.cloudflare.com/ajax/libs/three.js/r128/', 'three-r128/build'],
];

async function answerExternal(route) {
  const url = route.request().url();
  const headers = { 'access-control-allow-origin': '*' };
  // the pages have fallback fonts
  if (url.startsWith('https://fonts.googleapis.com/')) {
    return route.fulfill({ headers, contentType: 'text/css', body: '' });
  }
  const [prefix, folder] = CDN.find(([start]) => url.startsWith(start)) ?? [];
  try {
    const body = await readFile(join(PACKAGES, folder, url.slice(prefix.length)));
    return await route.fulfill({ headers, contentType: 'text/javascript', body });
  } catch {
    return route.fulfill({ headers, status: 404, body: '' });
  }
}
const TYPES = {
  '.html': 'text/html', '.css': 'text/css', '.js': 'text/javascript', '.mjs': 'text/javascript',
  '.wasm': 'application/wasm', '.svg': 'image/svg+xml',
};

let server;
let browser;
let base;

before(async () => {
  server = createServer(async (request, response) => {
    const path = normalize(decodeURIComponent(new URL(request.url, 'http://x').pathname));
    try {
      const body = await readFile(join(ROOT, path.endsWith('/') ? `${path}index.html` : path));
      response.writeHead(200, { 'content-type': TYPES[extname(path) || '.html'] ?? 'application/octet-stream' });
      response.end(body);
    } catch {
      response.writeHead(404).end();
    }
  });
  await new Promise((resolve) => { server.listen(0, '127.0.0.1', resolve); });
  base = `http://127.0.0.1:${server.address().port}`;
  // software rendering, so this works on machines with no graphics card
  browser = await chromium.launch({ args: ['--use-angle=swiftshader', '--enable-unsafe-swiftshader'] });
});

after(async () => {
  await browser?.close();
  server?.close();
});

// open a page and collect anything that goes wrong on it
async function open(path, options = {}) {
  const page = await browser.newPage({ viewport: { width: 1280, height: 900 }, ...options });
  await page.route((url) => url.hostname !== '127.0.0.1', answerExternal);
  const problems = [];
  page.on('pageerror', (error) => problems.push(String(error)));
  page.on('console', (message) => { if (message.type() === 'error') problems.push(message.text()); });
  page.on('response', (r) => { if (r.status() >= 400) problems.push(`${r.status()} ${r.url()}`); });
  await page.goto(base + path);
  return { page, problems };
}

async function openDemo(options) {
  const { page, problems } = await open('/demo.html', { reducedMotion: 'reduce', ...options });
  await page.waitForSelector('#demo[data-ready]', { state: 'attached', timeout: 20000 });
  const read = (name) => page.locator(`[data-demo="${name}"]`).textContent();
  return { page, problems, read };
}

async function openWalk(options) {
  const { page, problems } = await open('/real.html', { reducedMotion: 'reduce', ...options });
  await page.waitForSelector('#walk[data-ready]', { state: 'attached', timeout: 20000 });
  const find = (name) => page.locator(`[data-walk="${name}"]`);
  return { page, problems, find, read: (name) => find(name).textContent() };
}

// what docs/real-walks.csv says, the way the page writes it
async function published(walk, method) {
  const csv = await readFile(new URL('../../docs/real-walks.csv', import.meta.url), 'utf8');
  const row = csv.split(/\r?\n/).find((line) => line.startsWith(`${walk},${method},`)).split(',');
  return { median: `${row[3]}m`, within: `${row[5]}%` };
}

describe('the site', { concurrency: 3 }, () => {
  test('the real house page agrees with the published results', async () => {
    const { page, problems, find, read } = await openWalk();
    const agrees = async (walk, method) => {
      const { median, within } = await published(walk, method);
      await page.waitForFunction((m) => document.querySelector('[data-walk="median"]').textContent === m, median);
      assert.equal(await read('within'), within);
    };
    assert.equal(await read('links'), '45');
    assert.equal(await read('error'), 'nobody in');
    await agrees('2', 'tracked');
    await find('tracker').uncheck();
    await agrees('2', 'image-only');
    await find('walk').selectOption('1');
    await agrees('1', 'image-only');
    await find('tracker').check();
    await agrees('1', 'tracked');
    assert.deepEqual(problems, []);
    await page.close();
  });

  test('the real house recording can be played and scrubbed', async () => {
    const { page, problems, find, read } = await openWalk();
    assert.equal(await read('play'), 'play'); // reduced motion starts paused
    await find('time').fill('120');
    assert.equal(await read('clock'), '2:00');
    assert.match(await read('error'), /^\d\.\d\dm$/);
    const paused = await find('stage').locator('canvas').screenshot();

    await find('speed').selectOption('20');
    await find('play').click();
    assert.equal(await read('play'), 'pause');
    await page.waitForFunction(() => Number(document.querySelector('[data-walk="time"]').value) > 125);
    await find('play').click();
    const stopped = await find('time').inputValue();
    assert.ok(!paused.equals(await find('stage').locator('canvas').screenshot()), 'nothing moved');
    assert.equal(await find('time').inputValue(), stopped, 'it kept playing');

    // reaching the end starts again
    await find('time').fill(await find('time').getAttribute('max'));
    await find('play').click();
    await page.waitForFunction(() => Number(document.querySelector('[data-walk="time"]').value) < 100);
    assert.deepEqual(problems, []);
    await page.close();
  });

  test('a recording that fails to load says so', async () => {
    const page = await browser.newPage();
    await page.route((url) => url.hostname !== '127.0.0.1', answerExternal);
    await page.route('**/basement_listenx_out_2.txt', (route) => route.fulfill({ status: 500 }));
    await page.goto(`${base}/real.html`);
    await page.getByText("the recording couldn't be played").waitFor();
    await page.close();
  });

  test('the demo starts and finds both people', async () => {
    const { page, problems, read } = await openDemo();
    assert.equal(await read('found'), '2 of 2');
    assert.equal(await read('links'), '276');
    assert.match(await read('error'), /^\d+cm$/);
    assert.deepEqual(problems, []);
    await page.close();
  });

  test('people can be added, removed and moved from the keyboard', async () => {
    const { page, problems, read } = await openDemo();
    await page.getByRole('button', { name: 'remove a person' }).click();
    assert.equal(await read('found'), '1 of 1');
    await page.getByRole('button', { name: 'remove a person' }).click();
    assert.equal(await read('found'), 'empty room');
    assert.ok(await page.getByRole('button', { name: 'remove a person' }).isDisabled());
    await page.getByRole('button', { name: 'add a person' }).click();

    await page.locator('[data-demo="noise"]').fill('0');
    await page.locator('[data-demo="stage"]').focus();
    const before = await page.locator('[data-demo="stage"] canvas').screenshot();
    for (let i = 0; i < 8; i++) await page.keyboard.press('ArrowRight');
    await page.waitForTimeout(200);
    assert.equal(await read('found'), '1 of 1');
    assert.ok(!before.equals(await page.locator('[data-demo="stage"] canvas').screenshot()), 'nothing moved');
    assert.deepEqual(problems, []);
    await page.close();
  });

  test('people can be dragged', async () => {
    const { page, problems, read } = await openDemo();
    await page.locator('[data-demo="noise"]').fill('0');
    const canvas = page.locator('[data-demo="stage"] canvas');
    const box = await canvas.boundingBox();

    // the cursor turns into a hand over a person, so sweep until it does
    let grabbed = null;
    for (let fx = 0.25; fx < 0.75 && !grabbed; fx += 0.02) {
      await page.mouse.move(box.x + box.width * fx, box.y + box.height * 0.5);
      if (await canvas.evaluate((c) => c.style.cursor) === 'grab') grabbed = fx;
    }
    assert.ok(grabbed, 'nobody to grab');
    const before = await canvas.screenshot();
    await page.mouse.down();
    await page.mouse.move(box.x + box.width * grabbed + 40, box.y + box.height * 0.5 + 15, { steps: 5 });
    await page.mouse.up();
    await page.waitForTimeout(200);
    assert.ok(!before.equals(await canvas.screenshot()), 'nothing moved');
    assert.match(await read('found'), /of 2$/);

    assert.deepEqual(problems, []);
    await page.close();
  });

  test('every layout and method runs', async () => {
    const { page, problems, read } = await openDemo();
    for (const [layout, links] of [['0', '28'], ['1', '120'], ['2', '276']]) {
      await page.locator('[data-demo="layout"]').selectOption(layout);
      assert.equal(await read('links'), links);
      for (const method of ['0', '1', '2', '3']) {
        await page.locator('[data-demo="method"]').selectOption(method);
        assert.match(await read('found'), /^\d of 2$/);
      }
    }
    assert.deepEqual(problems, []);
    await page.close();
  });

  test('nothing overflows on a phone', async () => {
    for (const path of ['/', '/demo.html', '/real.html']) {
      const { page, problems } = await open(path, { viewport: { width: 360, height: 740 } });
      if (path !== '/') await page.waitForSelector('body[data-ready]', { state: 'attached', timeout: 20000 });
      assert.ok(await page.evaluate(() => document.documentElement.scrollWidth <= innerWidth), path);
      assert.deepEqual(problems, []);
      await page.close();
    }
  });

  test('every page linked from the landing page draws something', async () => {
    const { page: home, problems: homeProblems } = await open('/');
    const cards = await home.locator('.card').evaluateAll((all) => all.map((a) => a.getAttribute('href')));
    const demos = await home.locator('a[href="demo.html"]').count();
    assert.deepEqual(homeProblems, []);
    await home.close();
    assert.equal(cards.length, 5);
    assert.ok(demos > 0, 'nothing links to the demo');
    for (const link of [...cards, 'demo.html']) {
      const { page, problems } = await open(`/${link}`);
      await page.waitForSelector('canvas');
      await page.waitForTimeout(300);
      const shot = await page.locator('canvas').screenshot();
      assert.ok(shot.length > 15000, `${link} looks blank`);
      assert.ok(await page.getByRole('link', { name: '← all views' }).isVisible());
      assert.deepEqual(problems, []);
      await page.close();
    }
  });
});
