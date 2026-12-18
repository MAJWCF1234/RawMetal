// The interface study, baked. MJ's HTML study (.build/interface-study/Interface, served on 127.0.0.1:8765) is the
// target look; rather than re-deriving its CSS (blend modes, masks, worn steel) in C++, headless Chrome draws each
// static part on its own and we keep the pixels. The engine then sets the live parts (names, numbers, items) on top
// at the study's own coordinates, 1600 x 900.
//
// Run:  NODE_PATH=<dir with playwright-core>/node_modules node tools/ui/bake_study.js
// Out:  src/assets/library/ui/<name>.png (gitignored with the rest of the library) and src/renderer/UiBakes.inc,
//       the table of where each sits. Rerun when the study changes; ids in assets.rc stay put.
const { chromium } = require('playwright-core');
const fs = require('fs'), path = require('path');
const root = path.resolve(__dirname, '..', '..');
const out = path.join(root, 'src', 'assets', 'library', 'ui');
fs.mkdirSync(out, { recursive: true });

// Order is the resource order: name i is RCDATA 7229+i. Only ever append.
const NAMES = [
  't_base', 't_fx', 't_row0_n', 't_row0_s', 't_row1_n', 't_row1_s', 't_row2_n', 't_row2_s', 't_row3_n', 't_row3_s', 't_row4_n', 't_row4_s', 't_row5_n', 't_row5_s',
  'h_pin', 'h_disc', 'h_ring', 'h_cross', 'h_eye', 'k_key', 'k_proj',
  'p_base', 'p_mount', 'p_mount_s', 'p_badge0', 'p_badge1', 'p_badge2', 'p_badge3',
  'p_cargo11', 'p_cargo11_s', 'p_cargo22', 'p_cargo22_s', 'p_cargo52', 'p_cargo52_s', 'p_solid',
  't_feed', 'p_weight', 't_shade',
  'u_wear', 's_logo', 's_plate', 's_choice_s', 's_slot_s', 's_empty', 's_dialog', 's_solid_s', 's_solid_n', 's_chat', 's_field',
  'g_tabbar', 'g_tab_c', 'g_tab_s', 'g_opt_s', 'g_trk0', 'g_trk1', 'g_trkS0', 'g_trkS1', 'a_prev', 'c_term', 'c_paper', 'c_board',
  't_title', 't_wire', 't_cam',
];
const placed = {};

(async () => {
  const b = await chromium.launch({ channel: 'chrome', headless: true });
  const p = await b.newPage({ viewport: { width: 1600, height: 900 } });
  await p.goto('http://127.0.0.1:8765/index.html'); await p.waitForTimeout(1200);
  const jump = async id => { await p.evaluate(i => { try { act('jump-' + i) } catch (e) { } }, id); await p.waitForTimeout(1000); };
  // Only `show` (and its subtree) paints; anything tagged bk-hide does not; no page backdrop.
  const shot = async (name, show, hide, crop, keepText = [], pad = 8) => {
    const box = await p.evaluate(({ show, hide, keepText }) => {
      document.querySelectorAll('.bk-hide,.bk-ink').forEach(e => e.classList.remove('bk-hide', 'bk-ink'));
      let st = document.getElementById('bk-style'); if (!st) { st = document.createElement('style'); st.id = 'bk-style'; document.head.appendChild(st); }
      // The hide rules out-rank any show selector (five classes beat what the show list uses); text that is not kept goes
      // clear rather than hidden, so the box it sits on still paints.
      const H = '.bk-hide.bk-hide.bk-hide.bk-hide.bk-hide';
      st.textContent = `html,body{background:transparent!important} body *{visibility:hidden!important} ${show.map(s => `${s},${s} *`).join(',')}{visibility:visible!important} ${H},${H} *{visibility:hidden!important} .bk-ink.bk-ink.bk-ink.bk-ink.bk-ink{color:transparent!important;text-shadow:none!important;-webkit-text-fill-color:transparent!important}`;
      for (const s of hide) for (const e of document.querySelectorAll(s)) e.classList.add('bk-hide');
      if (keepText) for (const s of show) for (const root of document.querySelectorAll(s)) for (const e of [root, ...root.querySelectorAll('*')]) {
        let own = ''; for (const n of e.childNodes) if (n.nodeType === 3) own += n.textContent; own = own.replace(/\s+/g, ' ').trim();
        if (own && !keepText.includes(own)) { e.classList.add('bk-ink'); }
      }
      let x0 = 1e9, y0 = 1e9, x1 = -1e9, y1 = -1e9;
      for (const s of show) for (const e of document.querySelectorAll(s)) { const r = e.getBoundingClientRect(); x0 = Math.min(x0, r.left); y0 = Math.min(y0, r.top); x1 = Math.max(x1, r.right); y1 = Math.max(y1, r.bottom); }
      return { x0, y0, x1, y1 };
    }, { show, hide, keepText });
    await p.waitForTimeout(60);
    const c = crop || { x: Math.max(0, Math.floor(box.x0) - pad), y: Math.max(0, Math.floor(box.y0) - pad), w: 0, h: 0 };
    if (!crop) { c.w = Math.min(1600, Math.ceil(box.x1) + pad) - c.x; c.h = Math.min(900, Math.ceil(box.y1) + pad) - c.y; }
    await p.screenshot({ path: path.join(out, name + '.png'), clip: { x: c.x, y: c.y, width: c.w, height: c.h }, omitBackground: true });
    placed[name] = c; console.log(name, c.x, c.y, c.w, c.h);
  };
  const css = async text => p.evaluate(t => { let st = document.getElementById('bk-css'); if (!st) { st = document.createElement('style'); st.id = 'bk-css'; document.head.appendChild(st); } st.textContent = t; }, text);
  const still = 'body *,body *:before,body *:after{animation:none!important;transition:none!important}';

  // ---- Title. The footer says what the game's keys are; no theme switch, no index, no sound or window icons.
  await jump('main');
  await p.evaluate(() => {
    const f = document.querySelector('footer'); const keys = f.querySelectorAll(':scope > span, :scope > button.keylink');
    const want = [['ARROWS', 'Navigate'], ['ENTER', 'Select'], ['ESC', 'Back']];
    keys.forEach((k, i) => { if (i >= want.length) { k.remove(); return; } const kb = k.querySelector('kbd'); kb.textContent = want[i][0]; for (const n of [...k.childNodes]) if (n.nodeType === 3) n.textContent = ' ' + want[i][1]; });
  });
  await css(still);
  await shot('t_shade', ['#shade'], [], { x: 0, y: 0, w: 1600, h: 900 }, null);
  // The title comes apart so each piece can move as the study's does: the wordmark strikes in and tears with
  // the rows, the wire tears with them, the camera card rolls when the feed changes. The emitter is a model
  // now (tools/ui/bake_emitter.py) and the light is drawn live, so neither is baked.
  const words = ['DepthWorks', 'Security desk 2', 'Night shift / Direct line', 'Lab 4', 'you still on shift?', 'HX-4 / PROJ 01', 'CCTV', 'Navigate', 'Select', 'Back', 'ARROWS', 'ENTER', 'ESC'];
  await shot('t_base', ['header.head', 'footer'], ['footer .tools'], { x: 0, y: 0, w: 1600, h: 900 }, words);
  await shot('t_title', ['.titleblock'], ['.titleblock .incoming i'], null, words, 30);
  await shot('t_wire', ['.nav .holoWire'], [], null, words, 12);
  await shot('t_cam', ['.camera'], ['.camera .row'], null, words, 12);
  await p.evaluate(() => document.querySelectorAll('.camera .row .lit').forEach(e => e.classList.remove('lit')));
  await shot('t_feed', ['.camera .row'], [], null, [], 4);
  await css('');
  await p.waitForTimeout(400);
  await shot('t_fx', ['#air'], [], { x: 0, y: 0, w: 1, h: 1 }, null);   // drawn live now; kept so the ids stay put
  await css(still);
  for (let r = 0; r < 6; ++r) for (const sel of [false, true]) {
    await p.evaluate(({ r, sel }) => { const rows = document.querySelectorAll('.nav .choice'); rows.forEach((e, i) => e.classList.toggle('sel', sel && i === r)); }, { r, sel });
    await p.evaluate(r => { document.querySelectorAll('.nav .choice').forEach((e, i) => e.setAttribute('data-bk', i === r ? 'on' : '')); }, r);
    await shot(`t_row${r}_${sel ? 's' : 'n'}`, ['.nav .choice[data-bk="on"]'], [], null, null, 14);
  }

  // ---- HUD pieces.
  await jump('hud'); await css(still);
  await shot('h_pin', ['.sceneNotice .locPin'], [], null, null, 4);
  await shot('h_disc', ['.radarpost .instrument'], ['.radarpost .instrument svg'], null, null, 4);
  await shot('h_ring', ['.radarpost .instrument'], [], null, null, 4);
  await shot('h_cross', ['.wrist .vTop > svg:first-child'], [], null, null, 2);
  await shot('h_eye', ['.wrist .sensor > svg'], [], null, null, 2);
  await p.evaluate(() => { const k = document.querySelector('.beltkeys kbd'); k.textContent = 'MMMM'; k.setAttribute('data-bk', 'key'); });
  await shot('k_key', ['kbd[data-bk="key"]'], [], null, [], 3);
  await shot('k_proj', ['.prompt.projected kbd'], [], null, [], 3);

  // ---- The pack. Its footer, like the title's, names the game's own keys.
  await jump('pack'); await p.evaluate(() => document.querySelector('.locker').classList.add('stable')); await css(still);
  await p.evaluate(() => {
    const f = document.querySelector('.lockerfoot'); const keys = f.querySelectorAll('.keylink');
    const want = [['ESC', 'Back'], ['E', 'Use / draw'], ['DRAG', 'Move']];
    keys.forEach((k, i) => { if (i >= want.length) { k.remove(); return; } const kb = k.querySelector('kbd'); kb.textContent = want[i][0]; for (const n of [...k.childNodes]) if (n.nodeType === 3) n.textContent = ' ' + want[i][1]; });
    const hint = [...document.querySelectorAll('.carry span')].find(s => /Drag items/.test(s.textContent)); if (hint) hint.textContent = 'Drag to arrange. Double click to use.';
  });
  await shot('p_base', ['.locker'], ['.badgepic', '.mount', '.cargo', '.idtag aside', '.idtag .bars', '.carry .fill', '.inspection img', '.statline', '.solid', '.textbtn', '.lockerfoot > span'],
    null, ['Inventory', 'Close', 'I', 'Backpack', 'Drag to arrange. Double click to use.', 'Back', 'Use / draw', 'Move', 'ESC', 'E', 'DRAG'], 14);
  const mounts = await p.$$('.mount');
  await p.evaluate(() => document.querySelectorAll('.mount').forEach((m, i) => m.setAttribute('data-bk', 'm' + i)));
  await shot('p_mount', ['.mount[data-bk="m1"]'], ['.mount img'], null, [], 8);
  await shot('p_mount_s', ['.mount[data-bk="m0"]'], ['.mount img'], null, [], 8);
  const who = ['portrait', 'limitator', 'leon', 'kit'];   // Claire's badge is the study's own render of her (media/portrait.png), not the select picture
  for (let i = 0; i < 4; ++i) {
    await p.evaluate(n => { const img = document.querySelector('.badgepic img'); img.src = 'media/' + n + '.png'; }, who[i]); await p.waitForTimeout(300);
    await shot('p_badge' + i, ['.badgepic'], [], null, null, 10);
  }
  // Cargo boxes at the sizes the game uses (1x1, 2x2, 5x2 cells of 62), plain and chosen.
  await p.evaluate(() => {
    const c = [...document.querySelectorAll('.cargo')]; const by = (w, h) => c.find(e => { const r = e.getBoundingClientRect(); return Math.abs(r.width - w) < 8 && Math.abs(r.height - h) < 8; });
    const a = by(58, 58), b2 = by(121, 121) || by(119, 120), e5 = by(304, 121); if (a) a.setAttribute('data-bk', 'c11'); if (b2) b2.setAttribute('data-bk', 'c22'); if (e5) e5.setAttribute('data-bk', 'c52');
  });
  for (const k of ['11', '22', '52']) for (const sel of [false, true]) {
    await p.evaluate(({ k, sel }) => { const e = document.querySelector(`.cargo[data-bk="c${k}"]`); e.classList.toggle('chosen', sel); }, { k, sel });
    await shot(`p_cargo${k}${sel ? '_s' : ''}`, [`.cargo[data-bk="c${k}"]`], [`.cargo[data-bk="c${k}"] img`, `.cargo[data-bk="c${k}"] small`], null, null, 4);
  }
  await shot('p_solid', ['.solid'], [], null, [], 6);
  await shot('p_weight', ['.rackbar .row > svg'], [], null, null, 2);

  // ---- The plate pages. The paper wear first: the study's mask over plain white, one tile of it.
  await jump('pause'); await css(still);
  await p.evaluate(() => { const d = document.createElement('div'); d.id = 'bkwear'; d.style.cssText = 'position:fixed;left:0;top:0;width:267px;height:159px;background:#fff;mask-image:var(--paperwear);-webkit-mask-image:var(--paperwear);mask-size:267px 159px;mask-mode:luminance;z-index:99999'; document.body.appendChild(d); });
  await shot('u_wear', ['#bkwear'], [], { x: 0, y: 0, w: 267, h: 159 }, null);
  await p.evaluate(() => document.getElementById('bkwear').remove());
  await shot('s_logo', ['header.head .brand img'], [], null, null, 2);
  await shot('s_plate', ['.plate'], ['.plate > *'], null, null, 12);
  await shot('s_choice_s', ['.nav .choice.sel'], [], null, [], 8);
  await jump('save'); await css(still);
  await shot('s_slot_s', ['.strip.slot.sel'], ['.strip.slot.sel img'], null, [], 8);
  await shot('s_empty', ['.slot:not(.sel) .empty'], [], null, ['+'], 4);
  await jump('quit'); await css(still);
  await shot('s_dialog', ['.dialog'], ['.dialog > *'], null, null, 24);
  await shot('s_solid_s', ['.dialog .solid.sel'], [], null, [], 8);
  await shot('s_solid_n', ['.dialog .solid:not(.sel)'], [], null, [], 8);
  await jump('console'); await css(still);
  await shot('s_chat', ['.chat'], ['.chat > *'], null, null, 12);
  await p.evaluate(() => { const i = document.querySelector('.chat input'); i.placeholder = ''; i.value = ''; });
  await shot('s_field', ['.chat input'], [], null, [], 2);

  // ---- Settings: the tab bar, a current tab, a lit tab, a lit row, and a slider's track empty and full, lit and not.
  await jump('settings'); await css(still);
  await shot('g_tabbar', ['.tabbar'], ['.tabbar > *'], null, null, 4);
  await shot('g_tab_c', ['.tabbar button.current'], [], null, [], 6);
  await p.evaluate(() => { const b = document.querySelectorAll('.tabbar button')[1]; b.classList.add('sel'); b.setAttribute('data-bk', 'ts'); });
  await shot('g_tab_s', ['.tabbar button[data-bk="ts"]'], [], null, [], 6);
  await shot('g_opt_s', ['.opt.sel'], ['.opt.sel input', '.opt.sel .v'], null, [], 8);
  const track = async (sel, v, name) => { await p.evaluate(({ sel, v }) => { const i = document.querySelector(sel); i.value = v; i.dispatchEvent(new Event('input', { bubbles: true })); i.setAttribute('data-bk', 'trk'); }, { sel, v }); await p.waitForTimeout(80); await shot(name, ['input[data-bk="trk"]'], [], null, null, 2); await p.evaluate(() => document.querySelector('input[data-bk="trk"]').removeAttribute('data-bk')); };
  await track('.opt:not(.sel) input', 0, 'g_trk0'); await track('.opt:not(.sel) input', 100, 'g_trk1');
  await track('.opt.sel input', 0, 'g_trkS0'); await track('.opt.sel input', 100, 'g_trkS1');

  // ---- The archive's picture, its words left for the game to write.
  await jump('archive'); await css(still);
  await shot('a_prev', ['.archive'], [], null, [], 0);

  // ---- In play: the terminal's empty CRT, the note card held square, the scoreboard's slab.
  await jump('terminal'); await css(still);
  await shot('c_term', ['article.terminal'], [], null, [], 30);
  await jump('paper'); await css(still); await p.evaluate(() => { const e = document.querySelector('.paper'); e.style.transform = 'none'; e.style.rotate = 'none'; });
  await shot('c_paper', ['.paper'], [], null, [], 30);
  await jump('scores'); await css(still);
  await shot('c_board', ['.matchTable'], ['.matchTable *'], null, [], 8);
  await b.close();

  let inc = '// Baked by tools/ui/bake_study.js from the interface study. Do not edit; rerun the bake.\n// name, resource, where it sits in the study (x, y, width, height of the picture)\n';
  NAMES.forEach((n, i) => { const c = placed[n] || { x: 0, y: 0, w: 0, h: 0 }; inc += `UI_BAKE(${n},${7229 + i},${c.x},${c.y},${c.w},${c.h})\n`; });
  fs.writeFileSync(path.join(root, 'src', 'renderer', 'UiBakes.inc'), inc);
  console.log('wrote', NAMES.length, 'bakes');
})();
