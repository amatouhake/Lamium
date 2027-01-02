// Lamium mockup kit. Load after lamium-data.js (generated from src/), then draw with Lamium.*.
// Every color, size, row and string comes from that file: a mockup never retypes them.
// Drawing mirrors src/client/ui/Widgets.cpp, ListViewWidgets.cpp and SettingsTableView.cpp in GUI units.
// How to make a mockup with it: docs/demos/README.md "Making a mockup".
(function () {
  'use strict';
  const D = window.LAMIUM_DATA;
  const errors = [];
  const L = (window.Lamium = { data: D, lang: 1, errors });

  // ---- Errors are shown on the page, never only in the console ----
  function report(message) {
    errors.push(message);
    let box = document.getElementById('lk-errors');
    if (!box && document.body) {
      box = document.createElement('div');
      box.id = 'lk-errors';
      box.className = 'lk-errors';
      document.body.prepend(box);
    }
    if (box) box.textContent = 'このモックアップでエラー:\n' + errors.join('\n');
  }
  L.report = report;
  // The browser's ResizeObserver note is not the mockup's fault.
  window.addEventListener('error', (e) => /ResizeObserver loop/.test(e.message) || report(`${e.message} (${(e.filename || '').split('/').pop()}:${e.lineno})`));
  window.addEventListener('unhandledrejection', (e) => report('Promise: ' + (e.reason && e.reason.message || e.reason)));
  if (!D) { report('lamium-data.js が読み込まれていません（kit.js より前に読み込む）'); return; }

  // ---- Language and strings ----
  const codes = D.locales; // en, ja, zh_CN, zh_TW
  L.setLang = (code) => { const i = codes.indexOf(code); if (i >= 0) L.lang = i; };
  L.langCode = () => codes[L.lang];
  L.pick = (value) => (Array.isArray(value) ? value[L.lang] ?? value[0] : value ?? '');
  // A real string by its key in src/client/ui/Translations*.h; {} (and {:.1f}-style) fill from args in order.
  L.t = (key, ...args) => {
    const entry = D.strings[key];
    if (!entry) { report(`文字列キーがありません: ${key}`); return key; }
    let i = 0;
    return L.pick(entry).replace(/\{[^}]*\}/g, (m) => (i < args.length ? String(args[i++]) : m));
  };
  L.has = (key) => key in D.strings;

  // ---- Colors (palette tokens only) ----
  const pal = D.palette.lamium, van = D.palette.vanilla;
  function hexOf(name) {
    const v = name.startsWith('vanilla.') ? van[name.slice(8)] : name.startsWith('map.') ? (D.palette.map || {})[name.slice(4)] : pal[name];
    if (!v) { report(`色トークンがありません: ${name}`); return '#ff00ff'; }
    return v;
  }
  L.color = (name, alpha = 1) => {
    const h = hexOf(name);
    if (alpha >= 1) return h;
    const n = parseInt(h.slice(1), 16);
    return `rgba(${n >> 16},${(n >> 8) & 255},${n & 255},${alpha})`;
  };
  (function tokens() {
    const root = document.documentElement.style;
    for (const [k, v] of Object.entries(pal)) root.setProperty('--lm-' + k, v);
    for (const [k, v] of Object.entries(van)) root.setProperty('--lmv-' + k, v);
  })();
  const S = D.sizes, W = S.widgets, T = S.settings;
  L.sizes = S;

  // ---- Text measure (the game font is approximated by the stage font) ----
  const canvas = document.createElement('canvas').getContext('2d');
  L.textWidth = (text) => {
    canvas.font = '8px ' + getComputedStyle(document.documentElement).getPropertyValue('--game-font');
    return Math.ceil(canvas.measureText(String(text)).width);
  };

  // Lines of at most `width` units, at most `max` (TextFit.h wrapLabel): a break after a space, or beside a
  // character that is not Latin.
  L.wrap = (text, width, max = 3) => {
    const lines = [];
    let rest = String(text);
    while (rest && lines.length < max) {
      if (L.textWidth(rest) <= width || lines.length + 1 === max) { lines.push(rest); break; }
      let fits = 0, at = 0;
      for (let i = 1; i <= rest.length && L.textWidth(rest.slice(0, i)) <= width; i++) {
        fits = i;
        if (rest[i - 1] === ' ' || /[^\x00-\x7f]/.test(rest[i - 1]) || (rest[i] && /[^\x00-\x7f]/.test(rest[i]))) at = i;
      }
      const end = at || fits || 1;
      lines.push(rest.slice(0, end).trimEnd());
      rest = rest.slice(end).trimStart();
    }
    return lines;
  };

  // ---- Primitives: each adds an absolutely placed element to `p` (a stage or a group) ----
  function box(p, x, y, w, h) {
    const e = document.createElement('div');
    Object.assign(e.style, { left: x + 'px', top: y + 'px', width: Math.max(0, w) + 'px', height: Math.max(0, h) + 'px' });
    p.append(e);
    return e;
  }
  L.box = box;
  L.fill = (p, x, y, w, h, color, alpha = 1) => { const e = box(p, x, y, w, h); e.style.background = L.color(color, alpha); return e; };
  L.frame = (p, x, y, w, h, color, alpha = 1) => {
    const e = box(p, x, y, w, h);
    e.style.boxShadow = `inset 0 0 0 1px ${L.color(color, alpha)}`;
    return e;
  };
  // A group: children are placed relative to (x, y); use for a panel that moves as one.
  L.group = (p, x = 0, y = 0) => box(p, x, y, 0, 0);
  L.label = (p, x, y, w, text, { color = 'text', align = 'left', shadow = true, alpha = 1 } = {}) => {
    const e = box(p, x, y, w, 9);
    e.className = 'lk-t' + (shadow ? '' : ' flat') + (align === 'right' ? ' r' : align === 'center' ? ' c' : '');
    e.style.color = L.color(color, alpha);
    e.textContent = text;
    e.title = text;
    return e;
  };
  L.panel = (p, x, y, w, h, { floating = false, frame = false } = {}) => {
    const e = L.fill(p, x, y, w, h, 'panel', floating ? S.opacity.floating : S.opacity.screen);
    if (frame) L.frame(p, x, y, w, h, 'white', .14);
    return e;
  };
  L.rule = (p, x, y, w, alpha = .14) => L.fill(p, x, y, w, 1, 'white', alpha);
  L.switch = (p, x, y, on) => {
    const w = W.switchWidth, h = W.switchHeight, knob = h - 2, kx = on ? x + w - 1 - knob : x + 1;
    L.fill(p, x, y, w, h, on ? 'accentDeep' : 'off');
    L.frame(p, x, y, w, h, on ? 'accent' : 'controlEdge');
    L.fill(p, kx, y + 1, knob, knob, on ? 'knobOn' : 'knobOff');
    L.fill(p, kx, y + 1 + knob - 2, knob, 2, on ? 'gripOn' : 'gripOff');
  };
  L.slider = (p, x, y, w, fraction) => {
    const kw = W.sliderKnobWidth, kh = W.sliderKnobHeight, th = W.sliderTrackHeight;
    const f = Math.min(1, Math.max(0, fraction || 0)), kx = x + (w - kw) * f, ty = y + (kh - th) / 2, split = kx + kw / 2;
    L.fill(p, x, ty, split - x, th, 'accentDeep');
    L.fill(p, split, ty, x + w - split, th, 'off');
    L.frame(p, x, ty, w, th, 'controlEdge');
    L.fill(p, x + 1, ty, split - x - 1, 1, 'accent');
    L.fill(p, kx, y, kw, kh, 'knobOn');
    L.fill(p, kx, y + kh - 2, kw, 2, 'gripOff');
    L.frame(p, kx, y, kw, kh, 'controlEdge');
  };
  L.arrow = (p, x, y, left, color = 'dim') => {
    for (let i = 0; i < 3; i++) L.fill(p, left ? x + i : x + 2 - i, y + 2 - i, 1, 1 + 2 * i, color);
  };
  L.chevron = (p, x, y, expanded, color = 'dim') => {
    for (let i = 0; i < 3; i++) {
      if (expanded) L.fill(p, x + i, y + 1 + i, 5 - 2 * i, 1, color);
      else L.fill(p, x + 1 + i, y + i, 1, 5 - 2 * i, color);
    }
  };
  // `- value +` for numbers, `< value >` for choices; warn draws it in the warning color.
  L.stepper = (p, x, y, w, h, text, { numeric = false, warn = false, low = true, high = true, cell = T.arrowWidth } = {}) => {
    const ty = y + (h - 10) / 2 + 1;
    for (const side of [0, 1]) {
      const cx = side ? x + w - cell : x, enabled = side ? high : low;
      L.fill(p, cx, y, cell, h, 'keyFill');
      const mark = enabled ? 'dim' : 'faint';
      if (numeric) L.label(p, cx, ty, cell, side ? '+' : '-', { color: mark, align: 'center' });
      else L.arrow(p, cx + Math.floor((cell - 3) / 2), y + Math.floor((h - 5) / 2), side === 0, mark);
    }
    L.frame(p, x, y, w, h, warn ? 'warning' : 'keyEdge');
    L.label(p, x + cell + 1, ty, w - 2 * cell - 2, text, { color: warn ? 'warning' : 'text', align: 'center' });
  };
  // Buttons: plain, primary (main action, or on/selected), danger (plain until pointed at), armed (danger after one press).
  L.button = (p, x, y, w, h, text, { kind = 'plain', disabled = false, hovered = false } = {}) => {
    const look = disabled ? ['keyFill', 'keyEdge', 'faint']
      : kind === 'primary' ? ['accentDeep', 'accent', 'text']
      : kind === 'armed' ? ['danger', 'dangerEdge', 'text']
      : kind === 'danger' && hovered ? ['keyFill', 'dangerEdge', 'dangerText']
      : ['keyFill', 'keyEdge', 'text'];
    L.fill(p, x, y, w, h, look[0]);
    if (hovered && !disabled) L.fill(p, x, y, w, h, 'white', .1);
    L.frame(p, x, y, w, h, look[1]);
    L.label(p, x, y + (h - 9) / 2 + 1, w, text, { color: look[2], align: 'center' });
  };
  // ---- On the game's grey window (the onWindow branches of Widgets.cpp / ListViewWidgets.cpp, DESIGN "Controls") ----
  // `edge` stands in for vanilla.controlEdge only where a mockup compares edge colors.
  L.gameWindow = (p, x, y, w, h) => { // VanillaFrame.h window()
    const r = (rx, ry, rw, rh, c) => L.fill(p, x + rx, y + ry, rw, rh, c);
    const F = 'vanilla.window', Li = 'vanilla.windowLight', Dk = 'vanilla.windowShadow', E = 'vanilla.windowEdge';
    r(3, 3, w - 6, h - 6, F); r(w - 3, 2, 1, 1, F);
    r(3, 1, w - 6, 1, Li); r(2, 2, w - 5, 1, Li); r(1, 3, 2, h - 6, Li); r(3, 3, 1, 1, Li);
    r(w - 3, 3, 2, h - 5, Dk); r(2, h - 3, w - 5, 1, Dk); r(3, h - 2, w - 5, 1, Dk); r(w - 4, h - 4, 1, 1, Dk);
    r(3, 0, w - 6, 1, E); r(3, h - 1, w - 5, 1, E); r(0, 3, 1, h - 6, E); r(w - 1, 3, 1, h - 5, E);
    r(2, 1, 1, 1, E); r(1, 2, 1, 1, E); r(w - 3, 1, 1, 1, E); r(w - 2, 2, 1, 1, E);
    r(1, h - 3, 1, 1, E); r(2, h - 2, 1, 1, E); r(w - 2, h - 2, 1, 1, E);
  };
  L.raisedBox = (p, x, y, w, h, face, light, shadow, edge = 'vanilla.controlEdge') => { // Widgets.cpp raisedBox
    const e = .5;
    L.fill(p, x, y, w, h, face);
    L.fill(p, x + 1, y + 1, w - 2, e, light);
    L.fill(p, x + 1, y + 1 + e, e, h - 2 - e, light);
    L.fill(p, x + 1, y + h - 1 - e, w - 2, e, shadow);
    L.fill(p, x + w - 1 - e, y + 1, e, h - 2 - e, shadow);
    L.frame(p, x, y, w, h, edge);
  };
  L.sunkFace = (p, x, y, w, h) => { // Widgets.cpp sunkFace, top and bottom
    L.fill(p, x, y, w, h, 'vanilla.windowSunk');
    L.fill(p, x, y, 1, h, 'vanilla.buttonShadow');
    L.fill(p, x + w - 1, y, 1, h, 'vanilla.windowLight');
    L.fill(p, x, y, w, 1, 'vanilla.buttonShadow');
    L.fill(p, x + 1, y + h - 1, w - 1, 1, 'vanilla.windowLight');
  };
  // A label centred in a box as L.button places it (ListViewWidgets.cpp centered()).
  const centeredTop = (y, h) => y + (h - 9) / 2 + 1;
  L.windowButton = (p, x, y, w, h, text, { hovered = false, edge } = {}) => { // drawButton, plain, enabled
    L.raisedBox(p, x, y, w, h, 'vanilla.window', 'vanilla.windowLight', 'vanilla.buttonShadow', edge);
    if (hovered) L.fill(p, x + 1, y + 1, w - 2, h - 2, 'white', .3);
    L.label(p, x, centeredTop(y, h), w, text, { color: 'vanilla.windowInk', align: 'center', shadow: false });
  };
  // `shadow: false` only where a mockup compares the text's shadow.
  L.panelButton = (p, x, y, w, h, text, { hovered = false, shadow = true } = {}) => { // drawButton off the window: box() + centered()
    L.fill(p, x, y, w, h, 'keyFill');
    if (hovered) L.fill(p, x, y, w, h, 'white', .1);
    L.frame(p, x, y, w, h, 'keyEdge');
    L.label(p, x, centeredTop(y, h), w, text, { color: 'text', align: 'center', shadow });
  };
  L.rowButtonWidth = (text) => L.textWidth(text) + 8;
  L.windowRowButton = (p, x, y, w, text, opts = {}) => L.windowButton(p, x, y, w, 11, text, opts); // drawRowButton on the window
  L.windowSwitch = (p, x, y, on, { edge = 'vanilla.controlEdge' } = {}) => { // toggleSwitch on the window
    const w = W.switchWidth, h = W.switchHeight, knob = h - 2, kx = on ? x + w - 1 - knob : x + 1;
    L.fill(p, x, y, w, h, on ? 'accentDeep' : 'vanilla.switchTrack');
    L.frame(p, x, y, w, h, edge);
    L.fill(p, kx, y + 1, knob, knob, on ? 'knobOn' : 'knobOff');
    L.fill(p, kx, y + 1 + knob - 2, knob, 2, on ? 'gripOn' : 'gripOff');
  };
  L.windowField = (p, x, y, w, h, text) => { // drawWindowFieldBox, its count right-aligned as a field's text
    L.sunkFace(p, x, y, w, h);
    L.label(p, x + 2, centeredTop(y, h), w - 5, text, { color: 'vanilla.windowInk', align: 'right', shadow: false });
  };
  L.panelField = (p, x, y, w, h, text) => { // drawFieldBox, not editing
    L.fill(p, x, y, w, h, 'shade', .45);
    L.frame(p, x, y, w, h, 'keyEdge');
    L.label(p, x + 2, centeredTop(y, h), w - 5, text, { align: 'right' });
  };
  // drawPictureButton on the window, 11 units: Place (an arrow onto a line) or Make (a grid turning into one thing).
  L.windowPictureButton = (p, x, y, picture, { hovered = false, edge } = {}) => {
    const size = 11;
    L.raisedBox(p, x, y, size, size, 'vanilla.window', 'vanilla.windowLight', 'vanilla.buttonShadow', edge);
    if (hovered) L.fill(p, x + 1, y + 1, size - 2, size - 2, 'white', .3);
    const q = (px, py, w, h) => L.fill(p, x + px, y + py, w, h, 'vanilla.windowInk');
    if (picture === 'place') { q(5, 2, 1, 4); q(3, 5, 5, 1); q(4, 6, 3, 1); q(5, 7, 1, 1); q(2, 8, 7, 1); }
    else { q(1, 3, 2, 2); q(4, 3, 2, 2); q(1, 6, 2, 2); q(4, 6, 2, 2); q(7, 4, 1, 1); q(8, 5, 1, 1); q(7, 6, 1, 1); q(9, 3, 1, 5); }
  };
  L.windowProgress = (p, x, y, w, h, fraction) => { // progressBar on the window
    L.fill(p, x, y, w, h, 'vanilla.slot');
    if (fraction > 0) L.fill(p, x, y, w * fraction, h, 'accentDeep');
    L.fill(p, x, y, w, .5, 'vanilla.slotDark');
  };
  // drawRemoveButton: the plain button with a 5 by 5 cross on whole units, on the window or off it.
  L.removeButton = (p, x, y, w, h, { window = true, hovered = false, edge } = {}) => {
    if (window) L.windowButton(p, x, y, w, h, '', { hovered, edge });
    else L.panelButton(p, x, y, w, h, '', { hovered });
    const ink = window ? 'vanilla.windowInk' : 'text', ox = x + Math.floor((w - 5) / 2), oy = y + Math.floor((h - 5) / 2);
    for (let i = 0; i < 5; i++) { L.fill(p, ox + i, oy + i, 1, 1, ink); if (i !== 2) L.fill(p, ox + 4 - i, oy + i, 1, 1, ink); }
  };
  // Looks src no longer draws, for decided mockups that show what was there before.
  L.retired = {
    // drawRowButton on the window until 2026-11-26: flat, sunk, edged and lettered in the edge's color.
    flatRowButton: (p, x, y, w, text, { edge = 'vanilla.slotDark' } = {}) => {
      L.fill(p, x, y, w, 11, 'vanilla.windowSunk');
      L.frame(p, x, y, w, 11, edge);
      L.label(p, x, centeredTop(y, 11), w, text, { color: edge, align: 'center', shadow: false });
    },
  };
  L.badge = (p, x, y, text, color = 'experimental') => {
    const w = L.textWidth(text) + 5;
    L.frame(p, x, y + 2, w, W.capHeight, color);
    L.label(p, x + 3, y + 3, w - 3, text, { color });
    return w;
  };
  L.field = (p, x, y, w, h, { text = '', placeholder = '', focused = false } = {}) => {
    L.fill(p, x, y, w, h, 'shade', .45);
    L.frame(p, x, y, w, h, focused ? 'accent' : 'keyEdge');
    if (text) L.label(p, x + 4, y + 2, w - 8, text + (focused ? '_' : ''));
    else if (placeholder) L.label(p, x + 4, y + 2, w - 8, placeholder, { color: 'faint' });
  };
  L.scrollbar = (p, x, top, track, thumbTop, thumb, hot = false) => {
    L.fill(p, x, top, 2, track, 'white', .08);
    L.fill(p, x, thumbTop, 2, thumb, hot ? 'dim' : 'keyEdge');
  };
  // A tip on Lamium's own screens: the floating panel, a keyEdge edge (warning when it warns), 4 units of padding.
  L.tip = (p, x, y, lines, { warn = false, width } = {}) => {
    lines = [].concat(lines);
    const pad = W.tipPad, w = width ?? Math.max(...lines.map(L.textWidth)) + 2 * pad, h = lines.length * 10 + 2 * pad - 1;
    L.fill(p, x, y, w, h, 'panel', S.opacity.floating);
    L.frame(p, x, y, w, h, warn ? 'warning' : 'keyEdge');
    lines.forEach((line, i) => L.label(p, x + pad, y + pad + i * 10, w - 2 * pad, line));
    return { w, h };
  };
  // One of several on a dark panel: names over a one-unit rule, the chosen one on a faint accent face over an accent bar.
  L.tabs = (p, x, y, w, names, chosen) => {
    let cx = x;
    names.forEach((name, i) => {
      const tw = L.textWidth(name) + 2 * W.tabPad;
      if (i === chosen) { L.fill(p, cx, y, tw, W.tabHeight, 'accent', .16); L.fill(p, cx, y + W.tabHeight - 1, tw, 1, 'accent'); }
      L.label(p, cx, y + 2, tw, name, { color: i === chosen ? 'text' : 'dim', align: 'center' });
      cx += tw;
    });
    L.rule(p, x, y + W.tabHeight, w);
  };
  L.rowBackground = (p, x, y, w, h, selected, hovered) => {
    if (selected) { L.fill(p, x, y, w, h, 'accent', .16); L.frame(p, x, y, w, h, 'accent', .9); }
    else if (hovered) L.fill(p, x, y, w, h, 'white', .07);
  };
  // A row under a row (`under`, L-475) has its own guide one step in; the feature's passes it (`passes`).
  L.guide = (p, x, y, last, under, passes) => {
    if (under) { if (passes) L.fill(p, x, y, 1, T.rowHeight, 'white', .18); x += T.childIndent; }
    L.fill(p, x, y, 1, last ? T.rowHeight / 2 + 1 : T.rowHeight, 'white', .18);
    L.fill(p, x + 1, y + T.rowHeight / 2, 5, 1, 'white', .18);
  };

  // ---- Keys ----
  const keyNames = { 8: 'BACKSPACE', 9: 'TAB', 13: 'ENTER', 16: 'SHIFT', 17: 'CTRL', 18: 'ALT', 27: 'ESC', 32: 'SPACE',
    33: 'PAGE UP', 34: 'PAGE DOWN', 35: 'END', 36: 'HOME', 37: 'LEFT', 38: 'UP', 39: 'RIGHT', 40: 'DOWN', 45: 'INSERT', 46: 'DELETE' };
  // The key column's names for a chord from lamium-data.js ({device, code} tokens). Keyboard names
  // approximate the game's own (it names keys at run time); mouse and wheel use Lamium's strings.
  L.keyNames = (chord) => (chord || []).map(({ device, code, text }) => {
    if (text) return L.pick(text);
    if (device === 'mouse') return code <= 3 ? L.t(['mouse.left', 'mouse.right', 'mouse.middle'][code - 1]) : L.t('mouseButton', code);
    if (device === 'wheel') return L.t(code > 0 ? 'wheelUp' : 'wheelDown');
    if ((code >= 0x30 && code <= 0x39) || (code >= 0x41 && code <= 0x5a)) return String.fromCharCode(code);
    if (code >= 0x70 && code <= 0x87) return 'F' + (code - 0x6f);
    return keyNames[code] || '#' + code;
  });
  // Key caps; tone: plain, filled (same chord elsewhere), outline (overlap or a game click), fixed (not a binding).
  L.keycaps = (p, x, y, width, keys, { tone = 'plain' } = {}) => {
    const fixed = tone === 'fixed', filled = tone === 'filled';
    const edge = fixed ? 'faint' : tone === 'plain' ? 'keyEdge' : 'warning';
    const ink = fixed ? 'faint' : tone === 'outline' ? 'warning' : filled ? 'panel' : 'text';
    let used = 0;
    keys.forEach((key, i) => {
      if (i) { if (used + 6 > width) return; L.label(p, x + used, y + 1, 6, '+', { color: 'faint', align: 'center' }); used += 6; }
      const cw = Math.min(L.textWidth(key) + 6, width - used);
      if (cw < 8) return;
      if (!fixed) L.fill(p, x + used, y, cw, W.capHeight, filled ? 'warning' : 'keyFill');
      L.frame(p, x + used, y, cw, W.capHeight, edge);
      if (!fixed) L.fill(p, x + used + 1, y + W.capHeight - 2, cw - 2, 1, 'shade', filled ? .25 : .5);
      L.label(p, x + used + 3, y + 1, cw - 5, key, { color: ink, shadow: !filled });
      used += cw;
    });
    return used;
  };

  // ---- World map top bar: WorldMap.cpp drawBars (rowHeight 15, buttonHeight 11) ----
  // opts: {dims: [{text, selected, player, chevron}], afterTabs: [{text, chevron, kind, gap}], terrain: text or null,
  //        switches: [names], info, center, list}
  // A dim's chevron is drawn inside its tab (room for it is added); afterTabs are buttons right after the tabs.
  // Returns {dimX: [x...], dimW: [w...], afterX: [x...], afterW: [w...], top, oneRow}. Layer switch symbols are plain spots.
  // opts.settings: a button before the close cross (a proposal, L-487).
  // opts.measure: draw nothing, return {namedFits, iconFits} (the switches fit in one row with names, as icons).
  L.worldMapTab = (p, x, y, w, h, text, selected) => { // Widgets.cpp drawTab with a height
    if (selected) { L.fill(p, x, y, w, h, 'accent', .18); L.fill(p, x, y + h - 1, w, 1, 'accent'); }
    L.label(p, x, y + (h - W.tabHeight) / 2 + 2, w, text, { color: selected ? 'text' : 'dim', align: 'center' });
  };
  L.worldMapBar = (p, width, opts = {}) => {
    const rowH = 15, bh = 11, wOf = (t) => L.textWidth(t) + 8;
    const dims = opts.dims || [];
    const dimTexts = dims.map((d) => (d.player ? '* ' : '') + d.text);
    const tabW = (i) => wOf(dimTexts[i]) + (dims[i].chevron ? 9 : 0);
    const after = opts.afterTabs || [];
    const afterW = after.map((b) => (b.text ? wOf(b.text) : 5) + (b.chevron ? (b.text ? 9 : 8) : 0));
    const afterGap = (i) => after[i].gap ?? 2;
    const dimsW = 8 + dims.reduce((a, d, i) => a + tabW(i), 0) + afterW.reduce((a, w, i) => a + w + afterGap(i), 0);
    const center = opts.center ?? L.t('worldMap.center'), list = opts.list ?? L.t('worldMap.list');
    const closeW = 13, settingsW = opts.settings ? wOf(opts.settings) + 3 : 0;
    const rightW = wOf(center) + 3 + wOf(list) + 3 + settingsW + closeW + 3;
    const terrainW = opts.terrain ? wOf(opts.terrain) : 0;
    const switches = opts.switches || [L.t('nav.waypoints'), L.t('nav.schematics'), L.t('nav.shapes')];
    const info = opts.info ?? L.t('worldMap.info');
    let namedW = 1;
    switches.forEach((t) => { namedW += 12 + wOf(t) - 1; });
    const infoNamedW = 12 + wOf(info) + 7, brandW = L.textWidth('Lamium') + 6, iconW = 15, infoIconW = iconW + 7;
    namedW += 3 + infoNamedW;
    const iconsW = 1 + 3 * (iconW - 1) + 3 + infoIconW;
    const fits = (w) => 4 + brandW + dimsW + terrainW + 8 + w + 8 + rightW + 4 <= width;
    const namedFits = fits(namedW), iconFits = fits(iconsW);
    if (opts.measure) return { namedFits, iconFits };
    let compact = !namedFits;
    const oneRow = namedFits || iconFits;
    let switchesW = namedFits ? namedW : iconsW;
    if (!oneRow) { compact = 4 + namedW > width; switchesW = compact ? iconsW : namedW; }
    const top = oneRow ? rowH : 2 * rowH;
    L.fill(p, 0, 0, width, top, 'panel', S.opacity.floating);
    L.fill(p, 0, top - 1, width, 1, 'white', .14);
    let x = 4, y = 2;
    L.label(p, x, y + 2, brandW, 'Lamium');
    x += brandW;
    const dimX = [], dimW = [];
    dimTexts.forEach((t, i) => { dimX.push(x); dimW.push(tabW(i)); x += tabW(i); });
    dims.forEach((d, i) => {
      if (!d.chevron) { L.worldMapTab(p, dimX[i], y, dimW[i], bh, dimTexts[i], !!d.selected); return; }
      L.worldMapTab(p, dimX[i], y, dimW[i] - 9, bh, dimTexts[i], false);
      if (d.selected) { L.fill(p, dimX[i], y, dimW[i], bh, 'accent', .18); L.fill(p, dimX[i], y + bh - 1, dimW[i], 1, 'accent'); }
      L.chevron(p, dimX[i] + dimW[i] - 11, y + 3, true, d.selected ? 'text' : 'dim');
    });
    const afterX = [];
    after.forEach((b, i) => {
      x += afterGap(i);
      afterX.push(x);
      const w = afterW[i];
      L.button(p, x, y, w, bh, '', { kind: b.kind || 'plain' });
      if (b.text) L.label(p, x, y + 2, w - (b.chevron ? 9 : 0), b.text, { align: 'center' });
      if (b.chevron) L.chevron(p, x + w - (b.text ? 9 : 7), y + 3, true, 'text');
      x += w;
    });
    x += 8;
    if (opts.terrain) { L.button(p, x, y, terrainW, bh, opts.terrain); x += terrainW; }
    let right = width - 4 - closeW;
    L.button(p, right, 2, closeW, bh, '×');
    if (opts.settings) { right -= settingsW; L.button(p, right, 2, settingsW - 3, bh, opts.settings); }
    right -= 3 + wOf(list); L.button(p, right, 2, wOf(list), bh, list);
    right -= 3 + wOf(center); L.button(p, right, 2, wOf(center), bh, center);
    if (oneRow) { x = right - 8 - switchesW; y = 2; } else { x = 4; y = rowH + 2; }
    switches.forEach((t) => {
      const bw = compact ? iconW : 12 + wOf(t);
      L.button(p, x, y, bw, bh, '', { kind: 'primary' });
      L.fill(p, x + 4, y + 4, 3, 3, 'text');
      if (!compact) L.label(p, x + 12, y + 2, bw - 12, t, { align: 'center' });
      x += bw - 1;
    });
    const ibx = x + 4, ibw = compact ? infoIconW : infoNamedW;
    L.button(p, ibx, y, ibw, bh, '');
    L.fill(p, ibx + 4, y + 4, 3, 3, 'text');
    if (!compact) L.label(p, ibx + 12, y + 2, ibw - 19, info, { align: 'center' });
    L.chevron(p, ibx + ibw - 8, y + 3, true, 'text');
    return { dimX, dimW, afterX, afterW, top, oneRow, compact, info: { x: ibx, y, w: ibw, h: bh } };
  };
  // ---- World map right-click menu: WorldMap.cpp drawMenu (item height 11, pad 4, head at 0.75) ----
  // worldMapMenu(p, x, y, {head, items: [{text, danger, armed, hover} | {rule: true, line}]}) -> {width, height}.
  // A danger item (Delete) is red while armed and red text under the pointer. {rule: true} is the line
  // before a group (L-460), the same line as under the head; the rows meet it, as they meet the frame.
  // line: false leaves the 1-unit gap without the line (a proposal only).
  L.worldMapMenu = (p, x, y, { head = '', items = [] } = {}) => {
    const itemH = 11, pad = 4, ruleH = 1;
    let width = L.textWidth(head) * .75 + 2 * pad, inner = 0;
    for (const it of items) {
      if (it.rule) { inner += ruleH; continue; }
      width = Math.max(width, L.textWidth(it.text) + 2 * pad);
      inner += itemH;
    }
    width = Math.ceil(width);
    const height = 10 + inner + 1;
    L.fill(p, x, y, width, height, 'panel', S.opacity.floating);
    L.frame(p, x, y, width, height, 'white', .14);
    L.labelScaled(p, x + pad, y + 2, width - 2 * pad, head, .75, { color: 'faint' });
    L.fill(p, x + 1, y + 9, width - 2, 1, 'white', .14);
    let iy = y + 10;
    for (const it of items) {
      if (it.rule) { if (it.line !== false) L.fill(p, x + 1, iy, width - 2, 1, 'white', .14); iy += ruleH; continue; }
      if (it.danger && it.armed) L.fill(p, x + 1, iy, width - 2, itemH, 'danger');
      else if (it.hover) L.fill(p, x + 1, iy, width - 2, itemH, 'white', .07);
      L.label(p, x + pad, iy + 1, width - 2 * pad, it.text, { color: it.danger && it.hover && !it.armed ? 'dangerText' : 'text' });
      iy += itemH;
    }
    return { width, height };
  };
  // ---- World map body (WorldMap.cpp): the map area, the bottom bar, the notice box ----
  // worldMapTerrain(p, x, y, w, h, {cx, cz, scale, explored(wx, wz), marks}) -> {toScreen(wx, wz), toWorld(sx, sy)}
  //   Placeholder terrain (the minimap's field and colors); where `explored` says no, mapGround: the world map
  //   where nothing is recorded. scale: GUI units per block (1/256 to 16 on the real map). `look(wx, wz)`: 'faint'
  //   or 'pack' (another resource pack's tone), proposals of L-508. `transparent`:
  //   unexplored left see-through over a checker (a saved PNG's empty pixels shown as an image viewer would).
  L.worldMapTerrain = (p, x, y, w, h, o = {}) => {
    const cx = o.cx ?? 0, cz = o.cz ?? 0, scale = o.scale ?? 1, res = 2, spread = Math.max(1, 1 / (scale * 4)); // far out, wider features
    const field2 = (fx, fz) => field(fx / spread, fz / spread);
    const canvas = document.createElement('canvas');
    canvas.width = Math.max(1, Math.round(w * res)); canvas.height = Math.max(1, Math.round(h * res));
    Object.assign(canvas.style, { position: 'absolute', left: x + 'px', top: y + 'px', width: w + 'px', height: h + 'px', imageRendering: 'pixelated' });
    p.append(canvas);
    const g = canvas.getContext('2d'), img = g.createImageData(canvas.width, canvas.height);
    const ground = rgbOf('mapGround'), grass = rgbOf('map.waypoint3'), water = rgbOf('map.waypoint6'), light = rgbOf('faint'), dark = rgbOf('off');
    const toWorld = (sx, sy) => ({ x: cx + (sx - x - w / 2) / scale, z: cz + (sy - y - h / 2) / scale });
    for (let j = 0; j < canvas.height; j++) for (let i = 0; i < canvas.width; i++) {
      const wx = cx + ((i + .5) / res - w / 2) / scale, wz = cz + ((j + .5) / res - h / 2) / scale;
      let c;
      if (o.explored && !o.explored(wx, wz)) {
        c = o.transparent ? ((Math.floor(i / (4 * res)) + Math.floor(j / (4 * res))) % 2 ? light : dark) : ground;
      } else {
        const hgt = field2(wx, wz), shade = (field2(wx - spread, wz - spread) - hgt) * 6;
        const look = o.look?.(wx, wz), pack = look === 'pack';
        const base = pack ? (hgt < -.55 ? water.map((v, k) => v * .7 + light[k] * .2) : grass.map((v, k) => v * (.3 + hgt * .1) + light[k] * .3))
          : hgt < -.55 ? water.map((v, k) => v * .45 + ground[k] * .55) : grass.map((v, k) => v * (.38 + hgt * .12) + ground[k] * (.62 - hgt * .12));
        c = base.map((v) => Math.max(0, Math.min(255, v * (1 - shade))));
        if (look === 'faint') c = c.map((v, k) => v * .5 + ground[k] * .5);
      }
      const o4 = (j * canvas.width + i) * 4;
      img.data[o4] = c[0]; img.data[o4 + 1] = c[1]; img.data[o4 + 2] = c[2]; img.data[o4 + 3] = 255;
    }
    g.putImageData(img, 0, 0);
    return { toScreen: (wx, wz) => ({ x: x + w / 2 + (wx - cx) * scale, y: y + h / 2 + (wz - cz) * scale }), toWorld };
  };
  // drawBars' bottom bar (bottomHeight 13): the place under the pointer on the left, the hint at 0.75 before
  // the Record switch, the scale bar (WorldMapView.h scaleBarBlocks, at least 30 units) on the right.
  L.worldMapBottom = (p, width, height, { where = '', hint = L.t('worldMap.hint'), scale = 1, recording = true, settings = null, share = null } = {}) => {
    const top = height - 13, textY = top + 1 + (L.langCode() === 'ja' ? 0 : 1);
    L.fill(p, 0, top, width, 13, 'panel', S.opacity.floating);
    L.fill(p, 0, top, width, 1, 'white', .14);
    const blocks = [1, 2, 5, 10, 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000, 50000].find((b) => b * scale >= 30) ?? 50000;
    const scaleText = L.t('worldMap.blocks', blocks), barW = blocks * scale, textW = L.textWidth(scaleText), barX = width - 4 - textW - 4 - barW;
    L.fill(p, barX, top + 8, barW, 1, 'white'); L.fill(p, barX, top + 5, 1, 4, 'white'); L.fill(p, barX + barW - 1, top + 5, 1, 4, 'white');
    L.label(p, width - 4 - textW, textY, textW + 2, scaleText, { color: 'dim' });
    const recordText = L.t('worldMap.recording'), recordTextW = L.textWidth(recordText), recordW = recordTextW + 4 + W.switchWidth, 
      settingsW = settings ? L.textWidth(settings) + 8 : 0, recordX = barX - 10 - recordW - (settings ? settingsW + 5 : 0);
    if (settings) { // a proposal, L-487: a link behind a thin line, no button box
      L.fill(p, barX - 10 - settingsW, top + 4, 1, 6, 'white', .3);
      L.label(p, barX - 10 - settingsW + 5, textY, settingsW, settings, { color: 'accent' });
    }
    L.label(p, recordX, textY, recordTextW + 2, recordText, { color: recording ? 'dim' : 'warning' });
    L.switch(p, recordX + recordTextW + 4, top + 1 + (12 - W.switchHeight) / 2, recording);
    let leftX = recordX;
    if (share) { // a proposal, L-508: {text, on, press} left of Record
      const tw = L.textWidth(share.text), w = tw + 4 + W.switchWidth;
      leftX = recordX - 10 - w;
      L.label(p, leftX, textY, tw + 2, share.text, { color: 'dim' });
      L.switch(p, leftX + tw + 4, top + 1 + (12 - W.switchHeight) / 2, share.on);
      if (share.press) L.hot(p, leftX, top, w, 13, share.press);
    }
    const whereW = where ? L.textWidth(where) : 0;
    L.label(p, 4, textY, Math.max(1, Math.min(whereW + 2, leftX - 12)), where, { color: 'dim' });
    const hintW = L.textWidth(hint) * .75;
    if (leftX - 10 - hintW >= 4 + whereW + 10) L.labelScaled(p, leftX - 10 - hintW, top + 3, hintW + 2, hint, .75, { color: 'faint', shadow: false });
    return { leftX, top };
  };
  // worldMapAsk(p, right, bottom, {lines, check: {text, on, press}, buttons: [{text, kind, press}]}): a floating
  // plate above the bottom bar's switches that asks once (a proposal, L-508).
  L.worldMapAsk = (p, right, bottom, { lines = [], check = null, buttons = [] } = {}) => {
    const pad = 6, bw = buttons.map((b) => L.textWidth(b.text) + 10), checkW = check ? L.textWidth(check.text) + 8 + W.switchWidth : 0;
    const w = Math.max(...lines.map(L.textWidth), checkW, bw.reduce((a, v) => a + v + 3, -3)) + 2 * pad;
    const h = 2 * pad + lines.length * 11 + (check ? 16 : 0) + 15, x = Math.max(3, right - w), y = bottom - h;
    L.fill(p, x, y, w, h, 'panel', S.opacity.floating);
    L.frame(p, x, y, w, h, 'keyEdge');
    lines.forEach((t, i) => L.label(p, x + pad, y + pad + i * 11, w - 2 * pad, t, { color: i ? 'dim' : 'text' }));
    let cy = y + pad + lines.length * 11;
    if (check) {
      L.label(p, x + pad, cy + 3, w - 2 * pad - W.switchWidth - 4, check.text);
      L.switch(p, x + w - pad - W.switchWidth, cy + 2, check.on);
      if (check.press) L.hot(p, x + pad, cy, w - 2 * pad, 14, check.press);
      cy += 16;
    }
    let bx = x + pad;
    buttons.forEach((b, i) => {
      L.button(p, bx, cy + 3, bw[i], 12, b.text, { kind: b.kind || 'plain' });
      if (b.press) L.hot(p, bx, cy + 3, bw[i], 12, b.press);
      bx += bw[i] + 3;
    });
    return { x, y, w, h };
  };
  // worldMapInfo(p, bar, {link}): WorldMap.cpp drawInfoPanel under the Information button of the bar
  // worldMapBar returned. link: a last row to the settings (a proposal, L-487).
  // extra: rows above them (a proposal, L-508), {text, on, press}.
  L.worldMapInfo = (p, bar, { link = null, extra = [] } = {}) => {
    const w = 160, rowH = 16, rows = [...extra, ...['feature.slimeChunks', 'feature.radar'].map((key) => ({ text: L.t(key), on: false }))], linkH = link ? rowH + 1 : 0, h = rows.length * rowH + 2 + linkH;
    const x = Math.min(Math.max(bar.info.x, 3), p.size.width - 3 - w), y = bar.info.y + bar.info.h + 1 > bar.top + 1 ? bar.info.y + bar.info.h + 1 : bar.top + 1;
    L.fill(p, x, y, w, h, 'panel', S.opacity.floating);
    L.frame(p, x, y, w, h, 'keyEdge');
    rows.forEach((row, i) => {
      const ry = y + 1 + i * rowH;
      L.fill(p, x + 5, ry + rowH / 2 - 1, 3, 3, 'text');
      L.label(p, x + 17, ry + 4, w - 60, row.text);
      L.switch(p, x + w - 5 - W.switchWidth, ry + (rowH - W.switchHeight) / 2, row.on);
      if (row.press) L.hot(p, x, ry, w, rowH, row.press);
    });
    if (link) {
      L.rule(p, x + 1, y + 1 + rows.length * rowH, w - 2);
      L.label(p, x + 17, y + 2 + rows.length * rowH + 4, w - 22, link, { color: 'accent' });
    }
    return { x, y, w, h };
  };
  // ListViewWidgets.cpp drawNotice: a 12-unit box centred on centerX; over the world at the screen opacity.
  L.notice = (p, centerX, y, maxWidth, text, { warns = false, overWorld = true } = {}) => {
    const w = Math.min(maxWidth, L.textWidth(text) + 12), x = centerX - w / 2;
    L.fill(p, x, y, w, 12, 'panel', overWorld ? S.opacity.screen : S.opacity.floating);
    L.frame(p, x, y, w, 12, warns ? 'warning' : 'keyEdge');
    L.label(p, x, y + 1 + (L.langCode() === 'ja' ? 0 : 1) - 1, w, text, { color: warns ? 'warning' : 'text', align: 'center' });
  };
  // Proposal (L-462): an area being chosen on the world map - an accent frame over a faint accent face, its
  // size on a floating plate under it, above it near the map's `bottom`, inside its corner when neither fits
  // under the map's `top` or with `inside`; while chosen, Save and Cancel there.
  L.worldMapArea = (p, x0, y0, x1, y1, { lines = [], buttons = null, top = -Infinity, bottom = Infinity, inside = false } = {}) => {
    const x = Math.min(x0, x1), y = Math.min(y0, y1), w = Math.abs(x1 - x0), h = Math.abs(y1 - y0);
    L.fill(p, x, y, w, h, 'accent', .12);
    L.frame(p, x, y, w, h, 'accent');
    const pad = W.tipPad, bw = buttons ? buttons.map((b) => L.textWidth(b.text) + 8) : [];
    const pw = Math.max(...lines.map(L.textWidth), bw.reduce((a, v) => a + v + 3, -3)) + 2 * pad;
    const ph = lines.length * 10 + 2 * pad - 1 + (buttons ? 14 : 0);
    if (!inside && y + h + 3 + ph > bottom && y - 3 - ph < top) inside = true;
    const px = inside ? x + 3 : x, py = inside ? y + 3 : y + h + 3 + ph > bottom ? y - 3 - ph : y + h + 3;
    L.fill(p, px, py, pw, ph, 'panel', S.opacity.floating);
    L.frame(p, px, py, pw, ph, 'keyEdge');
    lines.forEach((t, i) => L.label(p, px + pad, py + pad + i * 10, pw - 2 * pad, t));
    if (buttons) {
      let bx = px + pad;
      buttons.forEach((b, i) => { L.button(p, bx, py + pad + lines.length * 10 + 2, bw[i], 11, b.text, { kind: b.kind || 'plain', hovered: b.hovered }); bx += bw[i] + 3; });
    }
    return { x: px, y: py, w: pw, h: ph };
  };
  // ---- HUD layout editor: HudEditor.cpp drawToolbar and the selected element's name tag ----
  // hudToolbar(p, element, {scale, open}) -> its box; element: {x, y, w, h} on a stage of p.size. open: its
  // Settings popover is showing (hudSettings). Placed by HudEditorLayout.h toolbarSpot.
  L.hudToolbar = (p, element, { scale = 100, open = false } = {}) =>
    hudBar(p, element, [{ text: L.t('hudEditor.snap'), drop: true }, { scale: true }, { text: L.t('hudEditor.settings'), drop: true, open }], scale);
  const hudBar = (p, element, items, scale) => {
    const barH = 15, itemH = 11, pad = 2, gap = 3, W0 = p.size.width, H0 = p.size.height;
    items.push({ divider: true, w: 1 }, { text: L.t('resetShort') });
    for (const i of items) if (i.scale) i.w = L.textWidth('150%') + 24;
    for (const i of items) i.w ??= L.textWidth(i.text) + (i.drop ? 17 : 8);
    const w = 2 * pad + items.reduce((a, i) => a + i.w, 0) + gap * (items.length - 1);
    const below = element.y + element.h + 5 + barH <= H0;
    const x0 = Math.min(Math.max(element.x, 2), Math.max(2, W0 - w - 2));
    const y0 = Math.min(Math.max(below ? element.y + element.h + 5 : element.y - 5 - barH, 2), Math.max(2, H0 - barH - 2));
    L.fill(p, x0, y0, w, barH, 'panel', S.opacity.screen);
    L.frame(p, x0, y0, w, barH, 'white', .14);
    let x = x0 + pad;
    const y = y0 + 2;
    for (const i of items) {
      if (i.divider) L.fill(p, x, y0 + 3, 1, barH - 6, 'white', .14);
      else if (i.scale) L.stepper(p, x, y, i.w, itemH, scale + '%', { numeric: true, cell: 10 });
      else {
        L.button(p, x, y, i.w, itemH, i.drop ? '' : i.text);
        if (i.drop) {
          if (i.open) L.button(p, x, y, i.w, itemH, '', { kind: 'primary' });
          L.label(p, x, y + 2, i.w - 9, i.text, { align: 'center' }); L.chevron(p, x + i.w - 9, y + 3, true, 'text');
        }
      }
      x += i.w + gap;
    }
    return { x: x0, y: y0, w, h: barH, below };
  };
  // hudSettings(p, bar, keepClear, rows, {link}): the Settings popover of the toolbar hudToolbar returned:
  // HudSettings.h settingsPlace and layoutSettings, ListViewWidgets.cpp drawSettingsPopover. keepClear: boxes it
  // should not cover (the element, its tag). rows: [{head}] for a heading, else {name, on} for a switch ({line:
  // true}: with the Info lines' arrows) or {name, value, numeric} for a stepper; dim: the row it hangs from is off.
  L.hudSettings = (p, bar, keepClear, rows, { link = L.t('hudEditor.moreSettings') } = {}) => {
    const rowH = 12, cell = 10, W0 = p.size.width, H0 = p.size.height, count = rows.length;
    const stepperW = Math.min(108, Math.max(64, ...rows.filter((r) => r.value !== undefined).map((r) => L.textWidth(r.value) + 2 * cell + 4)));
    const control = (r) => (r.value !== undefined ? stepperW : W.switchWidth + (r.line ? 28 : 0));
    const w = Math.min(212, W0 - 4, Math.max(168, ...rows.filter((r) => !r.head).map((r) => Math.ceil(5 + L.textWidth(r.name) + 3 + control(r) + 4 + 4))));
    const height = (n) => n * rowH + 2 + rowH + (count ? 1 : 0), hits = (a, b) => a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
    const places = [], x = Math.min(Math.max(bar.x, 2), Math.max(2, W0 - w - 2)), under = bar.y + bar.h + 2;
    const offer = (px, room, top) => { const n = Math.min(count, Math.max(0, Math.floor((room - height(0)) / rowH))), h = height(n); const at = { x: px, y: top(h), w, h, n }; const holds = room >= height(0), clear = !keepClear.some((b) => hits(at, b)); at.rank = (holds && clear && n >= Math.min(count, 4) ? 2000 : 0) + (holds ? 1000 : 0) + n; places.push(at); };
    offer(x, H0 - under - 2, () => under);
    for (const px of [bar.x - 2 - w, bar.x + bar.w + 2]) if (px >= 2 && px + w <= W0 - 2) offer(px, H0 - 4, (h) => Math.min(Math.max(bar.y, 2), Math.max(2, H0 - h - 2)));
    offer(x, bar.y - 4, (h) => bar.y - 2 - h);
    const b = places.reduce((best, at) => (best.rank >= at.rank ? best : at));
    L.fill(p, b.x, b.y, b.w, b.h, 'panel', S.opacity.screen);
    L.frame(p, b.x, b.y, b.w, b.h, 'keyEdge');
    const scroll = b.n < count, right = b.x + b.w - 4 - (scroll ? 4 : 0);
    rows.slice(0, b.n).forEach((r, i) => {
      const y = b.y + 1 + i * rowH;
      if (r.head) { L.label(p, b.x + 5, y + 2, b.w - 10, r.head, { color: 'faint' }); return; }
      const cx = right - control(r);
      L.label(p, b.x + 5, y + 2, cx - b.x - 8, r.name, { color: r.dim ? 'faint' : 'text' });
      if (r.value !== undefined) { L.stepper(p, cx, y + 1, stepperW, 10, r.value, { numeric: !!r.numeric, cell }); return; }
      const sx = right - W.switchWidth;
      L.switch(p, sx, y + (rowH - W.switchHeight) / 2, r.on);
      if (r.line) for (const up of [true, false]) {
        const ax = sx - (up ? 24 : 13), color = (up ? rows[i - 1]?.line : rows[i + 1]?.line) ? 'dim' : 'off';
        for (let k = 0; k < 3; k++) L.fill(p, ax + 2 - k, y + 4 + (up ? k : 2 - k), 1 + 2 * k, 1, color);
      }
    });
    if (scroll && b.n) L.scrollbar(p, b.x + b.w - 4, b.y + 1, b.n * rowH, b.y + 1, Math.max(6, b.n * rowH * b.n / count));
    if (count) L.rule(p, b.x + 1, b.y + b.h - 1 - rowH - 1, b.w - 2);
    L.label(p, b.x + 5, b.y + b.h - 1 - rowH + 2, b.w - 10, link, { color: 'accent' });
    return b;
  };
  // Until 2027-01-02 (L-523) the toolbar had "Look" and "Contents" in place of "Settings". look / contents:
  // whether the element had that popover; settings: a button before the divider (a proposal, L-487).
  const was = { look: ['Look', '見た目', '外观', '外觀'], contents: ['Contents', '内容', '内容', '內容'] };
  L.retired.hudToolbar = (p, element, { scale = 100, look = false, contents = false, settings = null, open = false } = {}) => {
    const items = [{ text: L.t('hudEditor.snap'), drop: true }, { scale: true }];
    if (look) items.push({ text: L.pick(was.look), drop: true });
    if (contents) items.push({ text: L.pick(was.contents), drop: true, open });
    if (settings) items.push({ text: settings });
    return hudBar(p, element, items, scale);
  };
  // Its Contents popover. rows: [{name, on}]. link: a last row to the settings, kept in place while the rows scroll.
  L.retired.hudContents = (p, bar, rows, { reorder = false, link = null } = {}) => {
    const w = 136, rowH = 12, W0 = p.size.width, H0 = p.size.height, linkH = link ? rowH + (rows.length ? 1 : 0) : 0;
    const want = rows.length * rowH + 2 + linkH, roomBelow = Math.max(0, H0 - (bar.y + bar.h + 2) - 2), roomAbove = Math.max(0, bar.y - 4);
    const under = bar.below ? roomBelow >= want || roomBelow >= roomAbove : !(roomAbove >= want || roomAbove >= roomBelow);
    const visible = Math.min(rows.length, Math.floor((Math.min(want, under ? roomBelow : roomAbove) - 2 - linkH) / rowH));
    const h = visible * rowH + 2 + linkH, x = Math.min(Math.max(bar.x, 2), W0 - w - 2), y = under ? bar.y + bar.h + 2 : bar.y - 2 - h;
    L.fill(p, x, y, w, h, 'panel', S.opacity.screen);
    L.frame(p, x, y, w, h, 'keyEdge');
    const scroll = visible < rows.length, right = x + w - 4 - (scroll ? 4 : 0);
    rows.slice(0, visible).forEach((row, i) => {
      const ry = y + 1 + i * rowH, sx = right - W.switchWidth;
      L.switch(p, sx, ry + (rowH - W.switchHeight) / 2, row.on);
      L.label(p, x + 5, ry + 2, (reorder ? sx - 28 : sx) - x - 8, row.name);
      if (reorder) for (const up of [true, false]) {
        const ax = sx - (up ? 24 : 13), color = (up ? i > 0 : i + 1 < rows.length) ? 'dim' : 'off';
        for (let k = 0; k < 3; k++) L.fill(p, ax + 2 - k, ry + 4 + (up ? k : 2 - k), 1 + 2 * k, 1, color);
      }
    });
    if (scroll) L.scrollbar(p, x + w - 4, y + 1, visible * rowH, y + 1, Math.max(6, visible * rowH * visible / rows.length));
    if (link) {
      if (rows.length) L.rule(p, x + 1, y + h - 1 - rowH - 1, w - 2);
      L.label(p, x + 5, y + h - 1 - rowH + 2, w - 10, link, { color: 'accent' });
    }
    return { x, y, w, h };
  };
  // hudTag(p, element, name, {shown, settings}): the selected element's frame and its tag above or below it,
  // with the show switch on the side away from the anchor (nameTag, splitTag). settings: a button joined
  // beyond the switch, behind a thin line on the same tag (a proposal, L-487).
  L.hudTag = (p, element, name, { shown = null, settings = null } = {}) => {
    const right = element.x + element.w / 2 > p.size.width * .6, h = 11, y = element.y - h - 2 >= 0 ? element.y - h - 2 : element.y + element.h + 2;
    L.frame(p, element.x - 1, element.y - 1, element.w + 2, element.h + 2, 'accent', .9);
    const parts = [{ name, w: L.textWidth(name) + 6 }];
    if (shown !== null) parts.push({ toggle: true, w: W.switchWidth + 4 });
    if (settings) parts.push({ settings, w: L.textWidth(settings) + 9 });
    const total = parts.reduce((a, i) => a + i.w, 0);
    let x = right ? element.x + element.w + 1 - total : element.x - 1;
    if (right) parts.reverse();
    for (const i of parts) {
      if (i.settings) {
        L.fill(p, x, y, i.w, h, 'accent');
        L.fill(p, right ? x + i.w - 1 : x, y + 2, 1, h - 4, 'panel', .5);
        L.label(p, right ? x : x + 1, y + 2, i.w - 1, i.settings, { color: 'panel', align: 'center', shadow: false });
      } else {
        L.fill(p, x, y, i.w, h, 'accent');
        if (i.toggle) L.switch(p, x + 2, y + (h - W.switchHeight) / 2, shown);
        else L.label(p, x + 3, y + 2, i.w - 3, i.name, { color: 'panel', shadow: false });
      }
      x += i.w;
    }
  };
  // ---- Stage: a GUI-unit canvas scaled to its column ----
  // stage(container, {width, height, world}) -> the element to draw on (1 px = 1 GUI unit).
  L.stage = (container, { width = 640, height = 380, world = true } = {}) => {
    const outer = document.createElement('div');
    outer.className = 'lk-stage-outer';
    const stage = document.createElement('div');
    stage.className = 'lk-stage';
    Object.assign(stage.style, { width: width + 'px', height: height + 'px' });
    // world: true, or 'bright' for a sunlit field (what text over the world must survive).
    if (world) { const w = document.createElement('div'); w.className = 'lk-world' + (world === 'bright' ? ' bright' : ''); stage.append(w); }
    outer.append(stage);
    container.append(outer);
    const fit = () => {
      const scale = Math.max(.25, outer.clientWidth / width);
      stage.style.transform = `scale(${scale})`;
      outer.style.height = Math.ceil(height * scale) + 'px';
    };
    new ResizeObserver(fit).observe(outer);
    fit();
    stage.size = { width, height };
    return stage;
  };

  // ---- Schematic radial menu: SettingsScreen.cpp renderSchematicMenu over RadialLayout.h ----
  // Categories, items and default keys come from MenuModel.h (lamium-data.js schematicMenu); the
  // sizes below mirror renderSchematicMenu at full scale (the Small option off, the ring centered).
  const RM = D.schematicMenu;
  L.menu = RM;
  L.radialLayout = (screenW, screenH, count, s) => {
    const diagonal = Math.SQRT2 / 2, gap = RM.gap;
    const a = s.centerWidth / 2 + s.itemWidth / 2 + gap, b = s.centerHeight / 2 + s.itemHeight / 2 + gap;
    const rx = Math.max((s.itemWidth + gap) / diagonal, a * 1.25);
    const ry = Math.max((s.itemHeight + gap) / diagonal, b / Math.sqrt(1 - (a / rx) * (a / rx)));
    const halfW = rx + s.itemWidth / 2 + gap, halfH = ry + s.itemHeight / 2 + gap;
    const cx = Math.max(halfW, screenW / 2), cy = Math.max(halfH, screenH / 2);
    const angle = (i) => (i * 2 * Math.PI) / count - Math.PI / 2;
    const itemX = (i) => cx + Math.cos(angle(i)) * rx, itemY = (i) => cy + Math.sin(angle(i)) * ry;
    // RadialLayout::cardX: a card under item i, centered; on a side item pushed outward only as far as
    // needed to keep `gap` from the center panel when level with it; kept on screen.
    const cardX = (i, cardWidth, cardTop, cardHeight) => {
      const ix = itemX(i);
      let x = ix - cardWidth / 2;
      const level = cardTop < cy + s.centerHeight / 2 + gap && cardTop + cardHeight > cy - s.centerHeight / 2 - gap;
      if (level && ix > cx + 1) x = Math.max(x, cx + s.centerWidth / 2 + gap);
      else if (level && ix < cx - 1) x = Math.min(x, cx - s.centerWidth / 2 - gap - cardWidth);
      return Math.round(Math.min(Math.max(x, 4), Math.max(4, screenW - cardWidth - 4)));
    };
    // RadialLayout::cardReachesCenter: a card pushed back by the screen edge onto the center panel.
    const cardReachesCenter = (x, cardWidth, cardTop, cardHeight) => {
      const level = cardTop < cy + s.centerHeight / 2 + gap && cardTop + cardHeight > cy - s.centerHeight / 2 - gap;
      return level && x < cx + s.centerWidth / 2 + gap && x + cardWidth > cx - s.centerWidth / 2 - gap;
    };
    return { cx, cy, rx, ry, count, itemX, itemY, cardX, cardReachesCenter };
  };
  // The bound keys of an item as the menu names them, one name per key, from the default bindings or
  // `chords` ({action id: chord}, a player's own); [] when unbound. menuKeys joins them ("A / B").
  L.menuKeyParts = (item, bound = true, chords = {}) => {
    if (!bound || !item.keys.length) return [];
    return item.keys.map((k) => chords[k.action] || k.default).filter((c) => c.length).map((c) => L.keyNames(c).join(' + '));
  };
  L.menuKeys = (item, bound = true, chords = {}) => L.menuKeyParts(item, bound, chords).join(' / ');
  // schematicMenu(stage, {category, hover, values, bound, chords, lines(defaultLines, hovered), centerLines, extraHints,
  //   keyCard, overRing})
  //   category: an index into L.menu.categories, or -1 for the category list; values: {label key: text};
  //   extraHints: more center lines the center's width must hold (string keys or Lamium.text arrays);
  //   lines() may replace the center's lines; centerLines is the line count the center is sized for (5 today);
  //   keyCard: false leaves out the card under the hovered item; overRing(hovered, keysText) draws a line
  //   above the ring ({text, color, card} or null; today only the Repeat pointer is there).
  //   Returns the layout and the item boxes, for what a proposal draws beside them.
  L.schematicMenu = (stage, opts = {}) => {
    const { width, height } = stage.size;
    const category = opts.category ?? -1, list = category < 0, bound = opts.bound !== false;
    const inset = L.lang === 1 ? 0 : 1, w = (text) => L.textWidth(text);
    const targets = ['schematic.target.placement', 'schematic.target.corner1', 'schematic.target.corner2', 'schematic.target.area', 'schematic.target.none'];
    const hints = ['schematic.menu.hintList', 'schematic.menu.hintClose', 'schematic.menu.hintStep', 'schematic.menu.hintStepClick',
      'schematic.menu.hintRun', 'schematic.menu.hintKeys', 'schematic.menu.hintBack', ...(opts.extraHints || [])];
    let widest = 72, centerWide = 100;
    for (const c of RM.categories) {
      widest = Math.max(widest, w(L.t(c.label)) + 16);
      centerWide = Math.max(centerWide, w(L.t(c.label)) + 16);
      for (const item of c.items) widest = Math.max(widest, w(L.t(item.label)) + 16);
    }
    for (const key of hints) centerWide = Math.max(centerWide, w(Array.isArray(key) ? L.pick(key) : L.t(key)) + 16);
    for (const key of targets) centerWide = Math.max(centerWide, w(L.t('schematic.menu.target', L.t(key))) + 16);
    const line = 11, title = 16, capacity = opts.centerLines ?? 5;
    const sizes = { itemWidth: widest, itemHeight: RM.itemHeight, centerWidth: centerWide, centerHeight: title + 3 + capacity * line + 3 };
    const items = list ? RM.categories : RM.categories[category].items;
    const l = L.radialLayout(width, height, items.length, sizes);
    L.fill(stage, 0, 0, width, height, 'shade', .12); // menuBackground 1 (light), the default
    const boxes = [];
    let hovered = null;
    items.forEach((item, i) => {
      const name = L.t(item.label), value = list ? '' : (opts.values || {})[item.label] || '';
      if (!list && i === opts.hover) hovered = item;
      const h = value ? sizes.itemHeight : 16;
      const x = Math.round(l.itemX(i) - widest / 2), y = Math.round(l.itemY(i) - h / 2);
      boxes.push({ x, y, w: widest, h });
      L.panel(stage, x, y, widest, h, { frame: true });
      L.rowBackground(stage, x, y, widest, h, i === opts.hover, false);
      L.label(stage, x + 4, y + 3 + inset, widest - 8, name, { align: 'center' });
      if (value) L.label(stage, x + 4, y + 14 + inset, widest - 8, value, { color: 'dim', align: 'center' });
    });
    let lines = [];
    if (!list && category === RM.moveCategory)
      lines.push({ text: L.t('schematic.menu.target', L.t(targets[0])), color: 'accent' });
    const hint = (key) => lines.push({ text: L.t(key), color: 'faint' });
    if (list) { hint('schematic.menu.hintList'); hint('schematic.menu.hintClose'); }
    else {
      if (hovered && hovered.stepper) { hint('schematic.menu.hintStep'); hint('schematic.menu.hintStepClick'); }
      else if (hovered) hint('schematic.menu.hintRun');
      if (hovered && hovered.keys.length) hint('schematic.menu.hintKeys');
      hint('schematic.menu.hintBack');
    }
    if (opts.lines) lines = opts.lines(lines, hovered);
    const cw = sizes.centerWidth, ch = sizes.centerHeight, cx = Math.round(l.cx - cw / 2), cy = Math.round(l.cy - ch / 2);
    L.panel(stage, cx, cy, cw, ch, { frame: true });
    L.label(stage, cx + 4, cy + 4 + inset, cw - 8, L.t(list ? 'schematic.menu.title' : RM.categories[category].label), { align: 'center' });
    L.rule(stage, cx + 1, cy + title, cw - 2);
    lines.forEach((ln, i) => L.label(stage, cx + 4, cy + title + 3 + i * line + inset, cw - 8, ln.text, { color: ln.color, align: 'center' }));
    // Under the hovered item, on a card: its keys, or Unbound (L-423), without "Keys:".
    const keysText = hovered ? L.menuKeys(hovered, bound, opts.chords) : '';
    const card = hovered && hovered.keys.length ? keysText || L.t('unbound') : '';
    if (card && opts.keyCard !== false) {
      // Too wide to keep off the center panel: each key on its own line.
      const parts = L.menuKeyParts(hovered, bound, opts.chords), b = boxes[opts.hover], ty = b.y + b.h + 3;
      const fit = (shown) => {
        const tw = Math.min(Math.max(...shown.map(w)) + 10, width - 8), th = line * shown.length + 2;
        return { shown, tw, th, tx: l.cardX(opts.hover, tw, ty, th) };
      };
      let c = fit([card]);
      if (parts.length > 1 && (l.cardReachesCenter(c.tx, c.tw, ty, c.th) || w(card) + 10 > width - 8)) c = fit(parts);
      L.panel(stage, c.tx, ty, c.tw, c.th);
      c.shown.forEach((text, i) => L.label(stage, c.tx + 5, ty + 1 + inset + i * line, c.tw - 10, text, { align: 'center' }));
    }
    const over = opts.overRing ? opts.overRing(hovered, keysText) : null;
    if (over && over.text) {
      const tw = Math.min(w(over.text) + 10, width - 8), th = line + 2;
      const tx = Math.round(Math.min(Math.max(l.cx - tw / 2, 4), width - tw - 4));
      const ty = Math.round(l.cy - l.ry - sizes.itemHeight / 2 - 4) - th;
      if (over.card) L.panel(stage, tx, ty, tw, th);
      L.label(stage, tx + 5, ty + 1 + inset, tw - 10, over.text, { color: over.color || 'dim', align: 'center' });
    }
    return { layout: l, boxes, sizes, hovered, keysText, center: { x: cx, y: cy, w: cw, h: ch } };
  };

  // ---- World scene: blocks and schematic ghosts, untextured ----
  // Not the game's drawing (no textures may be copied): flat isometric cubes in
  // tokens, enough to show where a ghost, its outline and a mark sit.
  // scene(p, {x, y, unit, cells}) draws `cells` and returns at(x, y, z) -> the
  // screen point of a cell's centre. A cell: {x, y, z, kind: 'block' | 'ghost',
  // shade ('dim' ... a token, blocks), size (ghosts, 0.5-1), outline (token),
  // lineWidth, fillAlpha, face: {side: 'top'|'left'|'right', color}}.
  L.scene = (p, { x = 320, y = 190, unit = 34, cells = [] } = {}) => {
    const ns = 'http://www.w3.org/2000/svg';
    const svg = document.createElementNS(ns, 'svg');
    const { width, height } = p.size || { width: 640, height: 380 };
    svg.setAttribute('width', width); svg.setAttribute('height', height);
    Object.assign(svg.style, { position: 'absolute', left: 0, top: 0 });
    p.append(svg);
    const pt = (cx, cy, cz) => [x + (cx - cz) * unit, y + (cx + cz) * unit / 2 - cy * unit];
    const poly = (points, fill, stroke, strokeWidth) => {
      const e = document.createElementNS(ns, 'polygon');
      e.setAttribute('points', points.map((q) => q.join(',')).join(' '));
      e.setAttribute('fill', fill);
      if (stroke) { e.setAttribute('stroke', stroke); e.setAttribute('stroke-width', strokeWidth); e.setAttribute('stroke-linejoin', 'round'); }
      svg.append(e);
    };
    const sorted = [...cells].sort((a, b) => (a.x + a.z) - (b.x + b.z) || a.y - b.y || a.x - b.x);
    for (const c of sorted) {
      const s = c.kind === 'ghost' ? (c.size ?? 1) : 1, o = (1 - s) / 2;
      const lo = [c.x + o, c.y + o, c.z + o], hi = [c.x + o + s, c.y + o + s, c.z + o + s];
      const top = [pt(lo[0], hi[1], lo[2]), pt(hi[0], hi[1], lo[2]), pt(hi[0], hi[1], hi[2]), pt(lo[0], hi[1], hi[2])];
      const left = [pt(lo[0], hi[1], hi[2]), pt(hi[0], hi[1], hi[2]), pt(hi[0], lo[1], hi[2]), pt(lo[0], lo[1], hi[2])];
      const right = [pt(hi[0], hi[1], lo[2]), pt(hi[0], hi[1], hi[2]), pt(hi[0], lo[1], hi[2]), pt(hi[0], lo[1], lo[2])];
      const faces = { top, left, right };
      if (c.kind === 'block') {
        const base = c.shade || 'dim';
        poly(top, L.color(base), L.color('shade', .35), .6);
        poly(left, L.color(base, .78), L.color('shade', .35), .6);
        poly(right, L.color(base, .6), L.color('shade', .35), .6);
        poly(left, L.color('shade', .22)); poly(right, L.color('shade', .38));
      } else {
        const a = c.fillAlpha ?? .3, tint = c.tint || 'ghost';
        poly(top, L.color(tint, a)); poly(left, L.color(tint, a * .8)); poly(right, L.color(tint, a * .65));
        const line = c.outline || 'ghost', w = c.lineWidth ?? 1;
        if (w > 0) for (const f of [top, left, right]) poly(f, 'none', L.color(line), w);
      }
      if (c.face) poly(faces[c.face.side], L.color(c.face.color, c.face.alpha ?? .55), L.color(c.face.color), 1);
    }
    return (cx, cy, cz) => pt(cx + .5, cy + .5, cz + .5);
  };
  // The game's crosshair at (x, y): a small plus in white.
  L.crosshair = (p, x, y) => {
    L.fill(p, x - 7, y - 1, 14, 2, 'white', .95);
    L.fill(p, x - 1, y - 7, 2, 14, 'white', .95);
  };

  // ---- Rows ----
  // Copies of the real rows for a category ('section.view' ... or 'nav.hotkeys'), every feature open.
  L.rows = (nav) => {
    const list = D.rows[nav];
    if (!list) { report(`行の一覧がありません: ${nav}`); return []; }
    return list.map((r) => ({ ...r }));
  };
  const indexOf = (rows, id) => {
    const i = rows.findIndex((r) => r.id === id);
    if (i < 0) report(`行がありません: ${id}`);
    return i;
  };
  // Helpers for a proposal: add, change or remove rows by id, marking what changed.
  L.rows.find = (rows, id) => rows[indexOf(rows, id)];
  L.rows.insertAfter = (rows, id, ...added) => {
    let i = indexOf(rows, id);
    if (i < 0) return rows;
    if (rows[i].kind === 'feature') while (rows[i + 1] && rows[i + 1].child) i++; // after its children
    rows.splice(i + 1, 0, ...added.map((r) => ({ changed: true, ...r })));
    return rows;
  };
  L.rows.change = (rows, id, patch) => { const r = L.rows.find(rows, id); if (r) Object.assign(r, patch, { changed: true }); return rows; };
  L.rows.remove = (rows, id) => {
    const i = indexOf(rows, id);
    if (i < 0) return rows;
    let n = 1;
    if (rows[i].kind === 'feature') while (rows[i + n] && rows[i + n].child) n++;
    rows.splice(i, n);
    return rows;
  };
  // A text for a new row: one string for every language, or [en, ja, zh_CN, zh_TW].
  L.text = (value) => (Array.isArray(value) ? value : [value, value, value, value]);

  // The settings screen's sidebar (drawTableSidebar): the categories, then the pinned views.
  function sidebar(g, nav, footerTop) {
    const navTop = T.headerHeight, navBottom = footerTop, items = D.navigation;
    L.fill(g, T.sidebarWidth - 1, navTop, 1, navBottom - navTop, 'white', .14);
    const step = Math.min(T.navItemHeight, Math.floor((navBottom - navTop - 12) / items.length)); // SettingsTable::fit navStep
    const pinnedFrom = items.length - T.pinnedItems;
    items.forEach((item, i) => {
      const pinned = i >= pinnedFrom;
      const y = pinned ? navBottom - 4 - (T.pinnedItems - (i - pinnedFrom)) * step : navTop + 4 + i * step;
      if (i === pinnedFrom) L.rule(g, 7, y - 4, T.sidebarWidth - 14);
      const active = item.key === nav;
      if (active) { L.fill(g, 1, y, T.sidebarWidth - 2, step, 'accent', .16); L.fill(g, 1, y, 2, step, 'accent'); }
      L.label(g, 8, y + 3, T.sidebarWidth - 14, L.t(item.key), { color: active ? 'text' : 'dim' });
    });
  }

  // ---- The settings screen, as SettingsTableView draws it ----
  // settings(stage, {nav, rows, open, selected, first, footer, hint, x, y}) -> {rowY(id), left, top, table}
  //   nav: the sidebar item ('section.view' ... 'nav.hotkeys'); rows: from L.rows(nav), edited by a proposal;
  //   open: ids of open features (default: the selected one); selected: a row id; footer: the description shown.
  L.settings = (stage, opts = {}) => {
    const nav = opts.nav || 'section.view';
    const all = opts.rows || L.rows(nav);
    const hotkeys = nav === 'nav.hotkeys';
    const open = new Set(opts.open || (opts.selected ? [opts.selected] : []));
    const rows = [];
    let parentOpen = true;
    for (const r of all) {
      if (r.kind === 'feature') { parentOpen = hotkeys || open.has(r.id); rows.push({ ...r, expanded: parentOpen && !hotkeys }); }
      else if (r.child) { if (parentOpen) rows.push(r); }
      else rows.push(r);
    }
    const left = opts.x ?? Math.round((stage.size.width - T.width) / 2), top = opts.y ?? Math.round((stage.size.height - T.height) / 2);
    const g = L.group(stage, left, top);
    const w = T.width, h = T.height;
    const footerTop = h - T.footerHeight, rowsTop = T.headerHeight + T.theadHeight;
    const visible = Math.max(0, Math.floor((footerTop - rowsTop - 2) / T.rowHeight));
    const scroll = rows.length > visible, shift = scroll ? 4 : 0; // rowBarGutter
    const first = Math.max(0, Math.min(opts.first || 0, rows.length - visible));
    const keyX = T.keyX - shift, stateX = T.stateX - shift, stepperX = T.stepperX - shift, sliderX = T.sliderX - shift;
    const tableLeft = T.sidebarWidth, tableWidth = w - T.sidebarWidth, rowWidth = tableWidth - shift - 2;

    L.panel(g, 0, 0, w, h, { frame: true });
    // Header
    L.label(g, T.pad, 6, 80, 'Lamium');
    L.label(g, T.pad + L.textWidth('Lamium') + 4, 6, 60, opts.version || '0.8.0', { color: 'faint' });
    L.field(g, T.searchX, 4, T.searchWidth, 12, { placeholder: L.t('searchPlaceholder') + '  Ctrl+F', text: opts.query || '' });
    L.button(g, T.closeX, 4, T.closeWidth, 12, L.t('closeButton'));
    L.rule(g, 0, T.headerHeight - 1, w);
    sidebar(g, nav, footerTop);
    // Column heads
    const theadY = T.headerHeight + 2;
    if (hotkeys) L.label(g, T.nameX, theadY, keyX - T.nameX - T.gap, L.t('column.action'), { color: 'faint' });
    else {
      L.label(g, T.nameX, theadY, stateX - T.nameX - T.gap, L.t('column.feature'), { color: 'faint' });
      L.label(g, stateX - 6, theadY, T.stateWidth + 12, L.t('column.state'), { color: 'faint', align: 'center' });
    }
    L.label(g, keyX, theadY, T.keyWidth, L.t('column.key'), { color: 'faint' });
    const resetX = (hotkeys ? keyX - T.gap - 64 : stateX - 6) - T.gap - T.headActionWidth;
    L.button(g, resetX, T.headerHeight, T.headActionWidth, 11, L.t(hotkeys ? 'reset.keys' : 'reset.section'), { kind: 'danger' });
    L.rule(g, tableLeft, rowsTop - 1, tableWidth);
    // Rows
    const rowY = {};
    let selectedRow = null;
    for (let i = first; i < Math.min(rows.length, first + visible); i++) {
      const r = rows[i], y = rowsTop + (i - first) * T.rowHeight, x0 = tableLeft + 1;
      if (r.id) rowY[r.id] = y + top;
      if (r.kind === 'group') {
        L.label(g, T.nameX, y + 4, tableWidth - 2 * T.pad, L.pick(r.name), { color: 'accent' });
        L.fill(g, x0, y + T.rowHeight - 1, rowWidth, 1, 'accent', .3);
        continue;
      }
      if (i % 2) L.fill(g, x0, y, rowWidth, T.rowHeight, 'white', .025);
      if (r.kind === 'feature' && r.expanded) L.fill(g, x0, y, rowWidth, T.rowHeight, 'white', .05);
      const selected = opts.selected && r.id === opts.selected;
      if (selected) selectedRow = r;
      L.rowBackground(g, x0, y, rowWidth, T.rowHeight, selected, false);
      if (r.changed) L.fill(g, x0 - 1, y, 2, T.rowHeight, 'info'); // what the proposal changed, for the review only
      const dimmed = opts.paused && r.kind === 'option';
      const row = dimmed ? L.group(g) : g;
      if (dimmed) row.style.opacity = .45;
      const keys = r.keys ? L.keyNames(r.keys) : null;
      const keyCell = () => {
        if (!r.keys) return;
        if (keys.length) L.keycaps(row, keyX, y + 2, T.keyWidth, keys, { tone: r.keyTone || 'plain' });
        else L.label(row, keyX, y + 3, T.keyWidth, L.t('unbound'), { color: 'faint' });
      };
      if (r.kind === 'feature') {
        const nameX = hotkeys ? T.nameX : T.nameX + 9;
        if (r.children && !hotkeys) L.chevron(row, T.nameX, y + 5, r.expanded);
        const right = r.open ? stateX - T.gap - 14 : stateX - T.gap;
        const name = L.pick(r.name);
        L.label(row, nameX, y + 3, Math.min(L.textWidth(name) + 2, right - nameX), name);
        let cursor = nameX + Math.min(right - nameX, L.textWidth(name)) + 5;
        if (r.children && !hotkeys) { L.label(row, cursor, y + 3, 20, String(r.children), { color: 'faint' }); cursor += L.textWidth(String(r.children)) + 5; }
        if (r.experimental && cursor + 8 < right) cursor += L.badge(row, cursor, y, L.t('experimental')) + 5;
        if (r.serverSide && cursor + 8 < right) cursor += L.badge(row, cursor, y, L.t('serverSide.badge'), 'dim') + 5;
        // A proposal's own mark: {text, color}.
        if (r.badge && cursor + 8 < right) L.badge(row, cursor, y, L.pick(r.badge.text), r.badge.color);
        if (!hotkeys && r.control && r.control.type === 'switch') L.switch(row, stateX + (T.stateWidth - W.switchWidth) / 2, y + (T.rowHeight - W.switchHeight) / 2, r.control.on);
        keyCell();
        if (r.open && !hotkeys) L.button(row, stateX - (38 - T.stateWidth), y + 2, 38, W.capHeight, L.t('open'));
        continue;
      }
      L.guide(row, T.nameX + 3, y, r.last, r.under, r.passes);
      const childX = T.nameX + T.childIndent * (r.under ? 2 : 1);
      const name = L.pick(r.name), nameColor = 'dim';
      const c = r.control;
      if (r.kind === 'option' && c && !hotkeys) {
        if (c.type === 'switch') {
          L.label(row, childX, y + 3, stateX - T.gap - childX, name, { color: nameColor });
          if (r.serverSide) L.badge(row, childX + L.textWidth(name) + 5, y, L.t('serverSide.badge'), 'dim');
          L.switch(row, stateX + (T.stateWidth - W.switchWidth) / 2, y + (T.rowHeight - W.switchHeight) / 2, c.on);
        } else if (c.type === 'slider') {
          // The value takes what the row's widest text needs, out of the track (SettingsTable::sliderValueFor).
          const control = T.sliderWidth + 4 + T.sliderValueWidth;
          const widest = Math.max(L.textWidth(L.pick(c.value)), ...(c.wide || []).map((t) => L.textWidth(L.pick(t)))) + 2;
          const vw = Math.min(Math.max(widest, T.sliderValueWidth), Math.max(T.sliderValueWidth, control - 4 - T.sliderTrackMin));
          L.label(row, childX, y + 3, sliderX - T.gap - childX, name, { color: nameColor });
          L.slider(row, sliderX, y + 2, control - vw - 4, c.position);
          L.label(row, sliderX + control - vw, y + 3, vw, L.pick(c.value), { align: 'right' });
        } else {
          L.label(row, childX, y + 3, stepperX - T.gap - childX, name, { color: nameColor });
          L.stepper(row, stepperX, y + 1, T.stepperWidth, T.rowHeight - 2, L.pick(c.value), { warn: c.warn });
        }
      } else if (r.kind === 'link') {
        const link = L.pick(r.link), right = keyX + T.keyWidth, lx = Math.max(stateX, Math.min(keyX, right - L.textWidth(link)));
        L.label(row, childX, y + 3, lx - T.gap - childX, name, { color: nameColor });
        L.label(row, lx, y + 3, right - lx, link, { color: 'accent' });
      } else {
        const end = r.open ? stateX - T.gap - 14 : (r.keys || r.kind === 'fixed' ? keyX : stateX) - T.gap;
        L.label(row, childX, y + 3, end - childX, name, { color: nameColor });
        if (r.open) L.button(row, stateX - (38 - T.stateWidth), y + 2, 38, W.capHeight, L.t('open'));
      }
      keyCell();
    }
    if (scroll) {
      const track = visible * T.rowHeight, thumb = Math.max(8, track * visible / rows.length);
      L.scrollbar(g, tableLeft + tableWidth - 3, rowsTop, track, rowsTop + (track - thumb) * first / Math.max(1, rows.length - visible), thumb);
    }
    // Footer: two description lines, then how to operate it.
    L.rule(g, 0, footerTop, w);
    const help = opts.footer ?? (selectedRow && selectedRow.help ? L.pick(selectedRow.help) : '');
    String(help).split('\n').slice(0, T.descriptionLines).forEach((line, i) =>
      L.label(g, T.pad, footerTop + 3 + i * T.descriptionLineHeight, w - 2 * T.pad - T.gap, line, { color: opts.footerWarn ? 'warning' : 'text' }));
    L.label(g, T.pad, footerTop + 30, w - 2 * T.pad, opts.hint ?? L.t('tableHint'), { color: 'faint' });
    return {
      group: g, left, top, first, rowY: (id) => rowY[id], rowsTop: top + rowsTop, keyX: left + keyX, stateX: left + stateX,
      // The row under a stage position, for a mockup that reacts to clicks; null outside the rows.
      rowAt(x, y) {
        if (x < left + tableLeft || x >= left + w) return null;
        const i = Math.floor((y - top - rowsTop) / T.rowHeight);
        return i >= 0 && i < visible ? rows[first + i] || null : null;
      },
    };
  };
  // ---- The schematic screen's Files tab, undocked in the settings panel ----
  // ShapesLayout::fit (undocked) with SchematicsView's drawSchematicTabs / Headings / Rows (Files),
  // drawFileDetail and drawSchematicFooter; the header and sidebar as the settings screen draws them
  // around a tool view (no search field). The 3D preview is the kit's untextured scene.
  // schematicFiles(stage, {files, selected, facts, preview, columns, detail, footer, hint}) -> geometry
  //   files: [{folder} | {name, size: [x, y, z], blocks}]; selected: index into files;
  //   facts: {entities, path}; preview: scene cells; columns: extra list columns left of the size,
  //   [{heading, width, value(file) -> {text, color}}] (a proposal); detail(g, geo): draws below the
  //   facts instead of the preview (a proposal; geo.previewTop/previewBottom bound today's preview).
  const SL = { rowHeight: 14, toolbarHeight: 16, theadHeight: 12, headerHeight: 20, pad: 6, previewSize: 60, actionsHeight: 16,
    closeWidth: 58, dockWidth: 62, keysWidth: 58, drawAllWidth: 92, actionWidth: 56, deleteWidth: 96 };
  L.shapesLayout = SL;
  L.schematicTab = (p, x, y, w, text, selected) => { // Widgets.cpp drawTab
    if (selected) { L.fill(p, x, y, w, W.tabHeight, 'accent', .18); L.fill(p, x, y + W.tabHeight - 1, w, 1, 'accent'); }
    L.label(p, x, y + 2, w, text, { color: selected ? 'text' : 'dim', align: 'center' });
  };
  // An item icon's place in a list: the game draws the item there (no textures in the kit).
  L.iconSpot = (p, x, y, size = 12) => { L.fill(p, x + 1, y + 1, size - 2, size - 2, 'shade', .5); L.frame(p, x + 1, y + 1, size - 2, size - 2, 'keyEdge'); };
  // ---- Status effects HUD: InfoHud.cpp drawStatusEffects at 100 % (z = tz = 1), card background ----
  // effects: [{ name, level, time, harmful, warn, icon }]; icon true draws the place of the game's
  // effect icon (no textures in the kit), false leaves it empty as the game does for an effect
  // without one, or a function (p, x, y, size, effect) draws a proposal's stand-in.
  // content: 'names' | 'noNames' | 'icons'; dim: the flash at its dim end (half opacity).
  L.statusEffects = (p, x, y, effects, { content = 'names', background = 'card', dim = false, skip = null } = {}) => {
    const iconsOnly = content === 'icons';
    const shown = skip ? effects.filter((e) => !skip(e)) : effects;
    const card = background === 'card', band = background === 'line';
    const padX = card ? 5 : band ? 1 : 0, padY = card ? 3 : 0;
    const icon = 16, gap = 4, timeGap = 8, levelGap = 6, rowH = iconsOnly ? 18 : Math.max(18, 11);
    const rows = shown.map((e) => ({
      e,
      name: L.pick(!iconsOnly && content === 'names' ? e.name : e.nameFallback ? e.nameFallback(content) : ''),
      level: iconsOnly ? (e.textFallback ? e.level : '') : e.level,
      time: iconsOnly ? (e.textFallback ? e.time : '') : e.time,
    }));
    const nameW = Math.max(0, ...rows.map((r) => (r.name ? L.textWidth(r.name) : 0)));
    const levelW = Math.max(0, ...rows.map((r) => (r.level ? L.textWidth(r.level) : 0)));
    const timeW = Math.max(0, ...rows.map((r) => (r.time ? L.textWidth(r.time) : 0)));
    const nameX = icon + gap, levelX = nameX + (nameW > 0 ? nameW + levelGap : 0);
    const timeX = levelX + (levelW > 0 ? levelW + timeGap : 0);
    const anyText = nameW + levelW + timeW > 0;
    const rowW = iconsOnly && !anyText ? icon : timeX + timeW;
    const boxW = rowW + 2 * padX, boxH = shown.length * rowH + 2 * padY;
    const g = L.group(p, x, y);
    // Background opacity's default, read from its settings row.
    const opacity = Object.values(D.rows).flat().find((r) => r.id === 'interface.hudBackgroundOpacity')?.control?.position ?? .6;
    if (card) { // Widgets.cpp card: corners stepped by one unit
      L.fill(g, 1, 0, boxW - 2, 1, 'panel', opacity);
      L.fill(g, 0, 1, boxW, boxH - 2, 'panel', opacity);
      L.fill(g, 1, boxH - 1, boxW - 2, 1, 'panel', opacity);
    }
    rows.forEach((r, i) => {
      const ry = padY + i * rowH, ty = ry + (rowH - 10) / 2, rx = padX;
      if (band) L.fill(g, rx - 1, ry, rowW + 2, rowH, 'panel', opacity);
      const iy = Math.round(ry + (rowH - icon) / 2);
      const flash = iconsOnly && r.e.warn && dim;
      const spot = L.group(g, rx, iy);
      if (flash) spot.style.opacity = .5;
      if (r.e.icon === true) L.iconSpot(spot, 0, 0, icon);
      else if (typeof r.e.icon === 'function') r.e.icon(spot, 0, 0, icon, r.e);
      if (r.name) L.label(g, rx + nameX, ty, nameW, r.name, { color: r.e.harmful ? 'vanilla.heart' : 'text' });
      if (r.level) L.label(g, rx + levelX, ty, levelW, r.level, { align: 'right' });
      if (r.time) L.label(g, rx + timeX, ty, timeW, r.time, { color: r.e.warn ? 'warning' : 'text', align: 'right' });
    });
    return { x, y, w: boxW, h: boxH };
  };
  // The panel, header, sidebar and tab strip around a tab of the schematic screen.
  const schematicShell = (stage, opts, active) => {
    const left = Math.round((stage.size.width - T.width) / 2), top = Math.round((stage.size.height - T.height) / 2);
    const g = L.group(stage, left, top);
    const w = T.width, h = T.height, footerTop = h - T.footerHeight;
    L.panel(g, 0, 0, w, h, { frame: true });
    // Header: no search field while a tool view is open.
    L.label(g, T.pad, 6, 80, 'Lamium');
    L.label(g, T.pad + L.textWidth('Lamium') + 4, 6, 60, opts.version || '0.9.0', { color: 'faint' });
    L.button(g, T.closeX, 4, T.closeWidth, 12, L.t('closeButton'));
    L.rule(g, 0, T.headerHeight - 1, w);
    sidebar(g, 'nav.schematics', footerTop);
    // ShapesLayout::fit, undocked.
    const tableLeft = T.sidebarWidth, tableWidth = w - T.sidebarWidth;
    const detailWidth = Math.min(280, Math.max(190, tableWidth * .5));
    const l = { listLeft: tableLeft, listWidth: tableWidth - detailWidth, detailLeft: tableLeft + tableWidth - detailWidth, detailWidth };
    const bodyTop = T.headerHeight, bodyBottom = footerTop;
    l.closeX = w - SL.pad - SL.closeWidth; l.dockX = l.closeX - 4 - SL.dockWidth; l.keysX = l.dockX - 4 - SL.keysWidth;
    l.drawAllX = l.keysX - 4 - SL.drawAllWidth; l.drawAllY = 4;
    l.toolbarTop = bodyTop; l.theadTop = bodyTop + SL.toolbarHeight; l.rowsTop = l.theadTop + SL.theadHeight;
    l.actionsY = bodyBottom - SL.actionsHeight - 2;
    l.nameY = bodyTop + 4; l.previewY = l.nameY + SL.rowHeight + 4;
    // drawToolHeader
    L.label(g, l.drawAllX, l.drawAllY + 2, SL.drawAllWidth - W.switchWidth - 4, L.t('feature.schematic'), { color: 'dim', align: 'right' });
    L.switch(g, l.drawAllX + SL.drawAllWidth - W.switchWidth, l.drawAllY + 2, opts.showAll ?? true);
    L.label(g, l.keysX, 6, SL.keysWidth, L.t('shape.keys'), { color: 'accent', align: 'center' });
    L.fill(g, l.keysX + 6, 15, SL.keysWidth - 12, 1, 'accent', .5);
    L.button(g, l.dockX, 4, SL.dockWidth, 12, L.t('shape.dock'));
    // drawSchematicTabs
    const tabNames = ['schematic.tab.files', 'schematic.tab.placements', 'schematic.tab.verify', 'schematic.tab.materials'];
    const tabW = (l.listWidth - 2 * SL.pad) / tabNames.length;
    tabNames.forEach((key, i) => L.schematicTab(g, l.listLeft + SL.pad + i * tabW, l.toolbarTop + 2, tabW, L.t(key), i === active));
    L.fill(g, l.listLeft + SL.pad, l.toolbarTop + 2 + W.tabHeight, tabW * tabNames.length, 1, 'white', .22);
    L.fill(g, l.listLeft, l.theadTop - 1, l.listWidth, 1, 'white', .14);
    return { g, left, top, w, h, l, footerTop };
  };
  L.schematicFiles = (stage, opts = {}) => {
    const files = opts.files || [];
    const { g, left, top, w, h, l, footerTop } = schematicShell(stage, opts, 0), visible = Math.max(0, Math.floor((footerTop - l.rowsTop - 2) / SL.rowHeight));
    // Columns: schematics_rows::listPlaces, a proposal's columns left of the size.
    const scroll = files.length > visible;
    const listRight = l.listLeft + l.listWidth - (scroll ? 4 : 0), colLeft = l.listLeft + SL.pad;
    const blocksW = 40, blocksX = listRight - SL.pad - blocksW;
    const extra = opts.columns || [];
    let cursor = blocksX;
    const extraX = extra.map((c) => (cursor -= 4 + c.width));
    const sizeW = 54, sizeX = cursor - 4 - sizeW, showSize = sizeX - colLeft >= 80;
    const nameEnd = (showSize ? sizeX : cursor) - 4;
    L.label(g, colLeft, l.theadTop + 2, nameEnd - colLeft, L.t('shape.columnName'), { color: 'faint' });
    if (showSize) L.label(g, sizeX, l.theadTop + 2, sizeW, L.t('schematic.column.size'), { color: 'faint', align: 'right' });
    extra.forEach((c, i) => L.label(g, extraX[i], l.theadTop + 2, c.width, L.pick(c.heading), { color: 'faint', align: 'right' }));
    L.label(g, blocksX, l.theadTop + 2, blocksW, L.t('schematic.column.blockCount'), { color: 'faint', align: 'right' });
    if (extra.length) L.fill(g, extraX[extra.length - 1] - 2, l.theadTop, 2, SL.theadHeight, 'info'); // what the proposal added
    L.fill(g, l.listLeft, l.rowsTop - 1, l.listWidth, 1, 'white', .14);
    const indent = files.length && files[0].folder !== undefined ? 6 : 0;
    for (let i = 0; i < Math.min(files.length, visible); i++) {
      const f = files[i], y = l.rowsTop + i * SL.rowHeight, rowWidth = l.listWidth - (scroll ? 4 : 0) - 2;
      if (i % 2) L.fill(g, l.listLeft + 1, y, rowWidth, SL.rowHeight, 'white', .025);
      if (f.folder !== undefined) { L.label(g, colLeft, y + 3, l.listWidth - 2 * SL.pad, '/' + f.folder, { color: 'faint' }); continue; }
      L.rowBackground(g, l.listLeft + 1, y, rowWidth, SL.rowHeight, i === opts.selected, false);
      L.label(g, colLeft + indent, y + 3, nameEnd - colLeft - indent, f.name);
      if (showSize) L.label(g, sizeX, y + 3, sizeW, f.size.join('x'), { color: 'dim', align: 'right' });
      extra.forEach((c, k) => { const v = c.value(f); L.label(g, extraX[k], y + 3, c.width, v.text, { color: v.color || 'dim', align: 'right' }); });
      L.label(g, blocksX, y + 3, blocksW, String(f.blocks), { color: 'dim', align: 'right' });
    }
    L.fill(g, l.detailLeft - 1, l.toolbarTop, 1, footerTop - l.toolbarTop, 'white', .14);
    // drawFileDetail
    const dx = l.detailLeft + SL.pad, dw = l.detailWidth - 2 * SL.pad;
    const f = files[opts.selected];
    const geo = { left, top, l, dx, dw, previewTop: l.previewY + 48, previewBottom: l.actionsY - 6, footerTop };
    if (f && f.name) {
      L.label(g, dx, l.nameY + 2, dw, f.name);
      const facts = opts.facts || {};
      L.label(g, dx, l.previewY, dw, L.t('schematic.size', ...f.size), { color: 'dim' });
      L.label(g, dx, l.previewY + 11, dw, L.t('schematic.blocks', f.blocks), { color: 'dim' });
      L.label(g, dx, l.previewY + 22, dw, L.t('schematic.entities', facts.entities ?? 0), { color: 'dim' });
      L.label(g, dx, l.previewY + 33, dw, facts.path || f.name + '.mcstructure', { color: 'faint' });
      if (opts.detail) opts.detail(g, geo);
      else {
        // drawFileDetail (L-422): the file's materials as slots under the preview, three rows at most where the
        // preview keeps 24 units, a column given up for the bar when they scroll.
        const lines = opts.materials || [];
        const top = geo.previewTop, slot = 18, pitch = 20; // two apart: three-character counts run past a slot
        let bottom = geo.previewBottom, cols = Math.max(1, Math.floor((dw + pitch - slot) / pitch)), total = Math.ceil(lines.length / cols);
        if (total > 3) { cols = Math.max(1, Math.floor((dw - 4 + pitch - slot) / pitch)); total = Math.ceil(lines.length / cols); }
        const rows = Math.min(3, total, Math.floor((bottom - top - 24 - 16) / pitch));
        if (lines.length && rows >= 1) {
          const gridTop = l.actionsY - 4 - rows * pitch;
          bottom = gridTop - 16;
          L.fileMaterialSlots(g, geo, lines, gridTop, rows, cols, opts.hoveredSlot);
        }
        L.schematicPreview(g, dx, top, dw, bottom - top, opts.preview || [], opts.previewUnit);
      }
      L.button(g, l.detailLeft + SL.pad, l.actionsY + 2, Math.min(96, Math.max(40, l.detailWidth - 2 * SL.pad - SL.deleteWidth - 4)), 12,
        L.t('schematic.place'), { kind: 'primary' });
    }
    L.fill(g, l.detailLeft, l.actionsY - 2, l.detailWidth, 1, 'white', .14);
    L.button(g, l.detailLeft + l.detailWidth - SL.pad - SL.deleteWidth, l.actionsY + 2, SL.deleteWidth, 12, L.t('schematic.openFolder'));
    // drawSchematicFooter, undocked: two description lines, then how to operate it.
    L.rule(g, 0, footerTop, w);
    const text = opts.footer ?? (f && f.name ? L.t('schematic.fileHint', f.name) : L.t('schematic.fileSelectHint'));
    String(text).split('\n').slice(0, 2).forEach((line, i) => L.label(g, T.pad, footerTop + 3 + i * 12, w - 2 * T.pad, line));
    L.label(g, T.pad, footerTop + 30, w - 2 * T.pad, opts.hint ?? L.t('schematic.screenHint'), { color: 'faint' });
    return geo;
  };
  // The Placed tab: drawSchematicRows (Placements), drawPlacementDetail and the footer.
  // schematicPlacements(stage, {groups, selected, fieldFirst, press, ...}): groups as in waypointsScreen, one without
  //   a heading today; items: [{name, x, y, z, rotation, mirror, visible, mode, cut, layers, extras, entities, size,
  //   blocks, entityCount, file, dist, progress}]. Proposals (L-506): `shared` marks and `receiving` (0-1, instead of
  //   the progress); action, remove, aside, detail as in waypointsScreen; lockRow(m): {text, on, press}, a switch row
  //   above X that dims the rows moving it; notes(m): lines under the progress.
  L.schematicPlacements = (stage, o = {}) => {
    const press = o.press || {}, { g, w, l, footerTop } = schematicShell(stage, o, 1), rowH = SL.rowHeight, own = 26;
    const c = { markX: l.listLeft + SL.pad, nameX: l.listLeft + SL.pad + 14, shownX: l.listLeft + l.listWidth - SL.pad - W.switchWidth - 2 };
    c.ownX = c.shownX - 4 - own; c.distanceX = c.ownX - 4 - 48;
    const nameEnd = c.distanceX - 4, shownText = L.t('shape.columnShown'), shownW = Math.max(W.switchWidth + 12, L.textWidth(shownText));
    const shownHead = Math.min(c.shownX + W.switchWidth / 2 - shownW / 2, l.listLeft + l.listWidth - 2 - shownW), limit = shownHead - 4;
    const head = (x, hw, text, align = 'left') => L.label(g, x, l.theadTop + 2, hw, text, { color: 'faint', align });
    head(c.nameX, nameEnd - c.nameX, L.t('shape.columnName'));
    const rightHead = (end, text) => { const e = Math.min(end, limit), tw = L.textWidth(text); head(e - tw, tw + 1, text); return e - tw; };
    rightHead(Math.min(c.distanceX + 48, rightHead(c.ownX + own, L.t('schematic.column.progress')) - 4), L.t('waypoint.columnDistance'));
    head(shownHead, shownW, shownText, 'center');
    L.fill(g, l.listLeft, l.rowsTop - 1, l.listWidth, 1, 'white', .14);
    let line = 0;
    for (const k of o.groups || []) {
      if (k.heading) {
        const y = l.rowsTop + line++ * rowH, off = k.on === false;
        L.fill(g, l.listLeft + 1, y + rowH - 1, l.listWidth - 2, 1, 'white', .14);
        L.chevron(g, c.markX + 1, y + 5, k.open, off ? 'faint' : 'dim');
        L.label(g, c.markX + 10, y + 3, 180, k.heading, { color: off ? 'faint' : 'text' });
        L.label(g, c.markX + 14 + L.textWidth(k.heading), y + 3, 30, String(k.count), { color: 'faint' });
        L.hot(g, l.listLeft + 1, y, c.shownX - l.listLeft - 3, rowH, k.press);
        if (k.on !== undefined) { L.switch(g, c.shownX, y + (rowH - W.switchHeight) / 2, k.on); L.hot(g, c.shownX - 2, y, W.switchWidth + 6, rowH, k.toggle); }
        if (!k.open) continue;
      }
      const step = k.heading ? 4 : 0;
      for (const m of k.items) {
        const y = l.rowsTop + line * rowH, faint = k.on === false || !!k.aside;
        if (line++ % 2) L.fill(g, l.listLeft + 1, y, l.listWidth - 2, rowH, 'white', .025);
        L.rowBackground(g, l.listLeft + 1, y, l.listWidth - 2, rowH, m === o.selected, false);
        if (m === o.selected && !k.aside) L.fill(g, l.listLeft + 1, y, 2, rowH, 'accent');
        L.areaGlyph(g, c.markX + 1 + step, y + rowH / 2, { kind: 'schematic', shared: m.shared }, m.visible && !faint ? 1 : .4);
        L.label(g, c.nameX + step, y + 3, nameEnd - c.nameX - step, L.pick(m.name), { color: faint ? 'faint' : 'text' });
        if (k.aside) {
          L.label(g, c.distanceX - 20, y + 3, l.listLeft + l.listWidth - SL.pad - 2 - c.distanceX + 20, k.aside(m), { color: 'faint', align: 'right' });
          L.hot(g, l.listLeft + 1, y, l.listWidth - 2, rowH, press.row && (() => press.row(m)));
          continue;
        }
        L.label(g, c.distanceX, y + 3, 48, L.t('waypoint.meters', m.dist), { color: 'dim', align: 'right' });
        const part = m.receiving ?? m.progress;
        L.label(g, c.ownX, y + 1, own, m.receiving !== undefined ? '-' : Math.floor(part * 100) + '%', { align: 'right' });
        L.fill(g, c.ownX, y + 11, own, 1, 'white', .12);
        L.fill(g, c.ownX, y + 11, own * part, 1, m.receiving !== undefined ? 'warning' : 'accent');
        L.switch(g, c.shownX, y + (rowH - W.switchHeight) / 2, m.visible);
        L.hot(g, l.listLeft + 1, y, c.shownX - l.listLeft - 3, rowH, press.row && (() => press.row(m)));
        L.hot(g, c.shownX - 2, y, W.switchWidth + 6, rowH, press.shown && (() => press.shown(m)));
      }
    }
    if (!line) L.wrap(L.t('schematic.noPlacements'), l.listWidth - 2 * SL.pad, 4).forEach((t, i) => L.label(g, c.markX, l.rowsTop + 3 + i * 10, l.listWidth - 12, t, { color: 'faint' }));
    L.fill(g, l.detailLeft - 1, l.toolbarTop, 1, footerTop - l.toolbarTop, 'white', .14);
    // The pane.
    const dx = l.detailLeft + SL.pad, dw = l.detailWidth - 2 * SL.pad, stepW = Math.min(118, dw - 70), stepX = l.detailLeft + l.detailWidth - SL.pad - stepW;
    const fieldsTop = l.previewY + SL.previewSize + 4, visible = Math.floor((l.actionsY - 2 - fieldsTop) / rowH), deleteX = l.detailLeft + l.detailWidth - SL.pad - SL.deleteWidth;
    const m = o.selected, geo = { l, dx, dw, stepX, stepW, deleteX, actionsY: l.actionsY };
    geo.head = (q, lines) => {
      L.label(g, dx, l.nameY + 2, dw, L.pick(q.name));
      [[L.t('schematic.size', ...q.size), 'dim'], [L.t('schematic.blocks', q.blocks), 'dim'], [L.t('schematic.entities', q.entityCount ?? 0), 'dim'], [q.file, 'faint'], ...lines]
        .forEach(([t, color], i) => L.label(g, dx, l.previewY + i * 11, dw, t, { color }));
    };
    L.fill(g, l.detailLeft, l.actionsY - 2, l.detailWidth, 1, 'white', .14);
    if (!m) L.wrap(L.t('schematic.selectHint'), dw, 4).forEach((t, i) => L.label(g, dx, l.toolbarTop + 6 + i * 10, dw, t, { color: 'faint' }));
    else if (o.detail) o.detail(g, geo);
    else {
      const notes = (o.notes ? o.notes(m) : []).map((t) => [t, 'faint']);
      geo.head(m, m.receiving !== undefined ? notes : [[L.t('schematic.progress', Math.floor((m.progress ?? 0) * 100)), 'dim'], ...notes]);
      const lock = o.lockRow && o.lockRow(m), all = m.mode === 'all';
      const rows = [...(lock ? [['lock']] : []), ['X', m.x, 'x'], ['Y', m.y, 'y'], ['Z', m.z, 'z'],
        [L.t('schematic.rotation'), m.rotation * 90 + '°', 'rotation'], [L.t('schematic.mirror'), L.t('schematic.mirror.' + m.mirror), 'mirror'], [L.t('schematic.moveHere'), null, 'move'],
        [L.t('schematic.shown'), null, 'visible'], [L.t('schematic.layerAxis'), 'Y', 'axis'], [L.t('schematic.layerMode'), L.t('schematic.mode.' + m.mode), 'mode'],
        [L.t('schematic.layer'), L.t('schematic.layerValue', m.cut, m.size[1]), 'cut'], [L.t('schematic.keep'), L.t('schematic.keep.low'), 'keep'], [L.t('schematic.matchLayer'), null, 'match'],
        [L.t('schematic.extras'), L.t('schematic.extras.' + (m.extras ? 'show' : 'ignore')), 'extras'], [L.t('schematic.showEntities'), null, 'entities']];
      const moving = ['x', 'y', 'z', 'rotation', 'mirror', 'move'], max = Math.max(0, rows.length - visible), first = Math.min(max, o.fieldFirst || 0);
      rows.slice(first, first + visible).forEach(([name, value, id], i) => {
        const y = fieldsTop + i * rowH, mid = y + (rowH - W.switchHeight) / 2, sw = stepX + stepW - W.switchWidth;
        if (name === 'lock') {
          L.label(g, dx, y + 3, sw - dx - 4, lock.text, { color: 'dim' });
          L.switch(g, sw, mid, lock.on);
          L.hot(g, dx, y, dw, rowH, lock.press);
          return;
        }
        const held = lock && lock.on && moving.includes(id), p = held ? L.group(g) : g, change = held || !press.field ? null : (d) => () => press.field(m, id, d);
        if (held) p.style.opacity = .45;
        L.label(p, dx, y + 3, (['visible', 'entities'].includes(id) ? sw : stepX) - dx - 4, name, { color: 'dim' });
        if (id === 'visible' || id === 'entities') { L.switch(p, sw, mid, m[id]); L.hot(g, dx, y, dw, rowH, change && change(1)); return; }
        if (id === 'move' || id === 'match') { L.button(p, stepX, y + 1, stepW, rowH - 2, L.t(id === 'move' ? 'schematic.moveHere' : 'schematic.matchLayerButton')); L.hot(g, stepX, y + 1, stepW, rowH - 2, id === 'move' && change ? change(1) : null); return; }
        L.stepper(p, stepX, y + 1, stepW, rowH - 2, String(value), { numeric: ['x', 'y', 'z', 'cut'].includes(id) });
        if (change) { L.hot(g, stepX, y + 1, stepW / 2, rowH - 2, change(-1)); L.hot(g, stepX + stepW / 2, y + 1, stepW / 2, rowH - 2, change(1)); }
      });
      if (max) {
        const track = visible * rowH, thumb = Math.max(8, track * visible / rows.length);
        L.scrollbar(g, l.detailLeft + l.detailWidth - 3, fieldsTop, track, fieldsTop + (track - thumb) * first / max, thumb);
        g.addEventListener('wheel', (e) => { if (!press.scroll) return; e.preventDefault(); press.scroll(Math.max(0, Math.min(max, first + Math.sign(e.deltaY)))); }, { passive: false });
      }
      const act = o.action && o.action(m), gone = o.remove ? o.remove(m) : { text: L.t('shape.delete') };
      if (act) {
        L.button(g, dx, l.actionsY + 2, 96, 12, act.text, { disabled: act.disabled });
        if (!act.disabled) L.hot(g, dx, l.actionsY + 2, 96, 12, act.press);
      }
      L.button(g, deleteX, l.actionsY + 2, SL.deleteWidth, 12, gone.text, { kind: gone.armed ? 'armed' : 'danger' });
      L.hot(g, deleteX, l.actionsY + 2, SL.deleteWidth, 12, gone.press);
    }
    L.rule(g, 0, footerTop, w);
    const text = o.footer ?? (m ? L.t('schematic.placedHint', L.pick(m.name)) : L.t('schematic.selectHint'));
    L.wrap(text, w - 2 * T.pad, 2).forEach((t, i) => L.label(g, T.pad, footerTop + 3 + i * 12, w - 2 * T.pad, t));
    L.label(g, T.pad, footerTop + 30, w - 2 * T.pad, L.t('schematic.screenHint'), { color: 'faint' });
  };
  // The Files tab's preview box with the kit's untextured scene centred in it, and the hint in its corner
  // while it turns (drawPreviewLabel).
  L.schematicPreview = (p, x, y, w, h, cells, unit) => {
    if (h < 24) return;
    L.fill(p, x, y, w, h, 'shade', .25);
    L.frame(p, x, y, w, h, 'white', .1);
    const clip = L.box(p, x + 1, y + 1, w - 2, h - 2);
    clip.style.overflow = 'hidden';
    clip.size = { width: w - 2, height: h - 2 };
    const u = unit ?? Math.max(4, Math.min(12, (h - 2) / 9));
    L.scene(clip, { x: (w - 2) / 2, y: (h - 2) / 2 - u, unit: u, cells });
    L.label(p, x + 4, y + 3, w - 8, L.t('schematic.previewHint'), { color: 'faint' });
  };
  // drawFileMaterials (L-422): the kinds, then each item's slot with its count (slotCountText), most needed first;
  // `hovered`: a slot index under the pointer, with its tip (name and amount).
  L.fileMaterialSlots = (p, geo, lines, gridTop, rows, cols, hovered) => {
    const { dx, dw } = geo, slot = 20, total = Math.ceil(lines.length / cols); // the pitch: 18-unit slots two apart
    L.label(p, dx, gridTop - 12, dw, L.t('schematic.materials.kinds', lines.length));
    const shown = Math.min(lines.length, rows * cols);
    for (let i = 0; i < shown; i++) {
      const x = dx + (i % cols) * slot, y = gridTop + Math.floor(i / cols) * slot;
      L.slot(p, x, y, i === hovered);
      L.iconSpot(p, x + 1, y + 1, 16);
      L.slotCount(p, x, y, L.slotCountText(lines[i].needed));
    }
    if (total > rows) {
      const track = rows * slot, thumb = Math.max(8, track * rows / total);
      L.scrollbar(p, dx + dw - 3, gridTop, track, gridTop, thumb);
    }
    if (hovered !== undefined && lines[hovered]) {
      const m = lines[hovered];
      L.tip(p, dx + 10, gridTop - 30, [L.pick(m.name) + ': ' + L.amountText(m.needed)]);
    }
  };
  // The list cc23a32d built before the slots (L-422), kept for the mockup's record: kinds and short kinds,
  // then needed and carried.
  L.fileMaterialList = (p, geo, lines, y, bottom) => {
    const { dx, dw, l } = geo;
    const short = lines.filter((m) => m.carried < m.needed).length;
    L.label(p, dx, y, dw / 2, L.t('schematic.materials.kinds', lines.length));
    L.label(p, dx + dw / 2, y, dw / 2, L.t('schematic.materials.short', short), { color: short ? 'warning' : 'accent', align: 'right' });
    const top = y + 12, rows = Math.floor((bottom - top - SL.theadHeight) / SL.rowHeight);
    L.materialRows(p, l.detailLeft, top, l.detailWidth, lines, { rows });
  };
  // ---- Target card: InfoHud.cpp drawTargetCard at 100 % (z = tz = 1), its default place, card and shadow ----
  // targetCard(p, {name, id, icon(p, x, y), rows: [{label, value}], body: {w, h, draw(p, x, y)}}) -> {x, y, w, h}.
  // Plain rows only (no meters or schematic rows). body: a proposal's block under the rows.
  L.targetCard = (p, { name = '', id = '', icon = null, rows = [], body = null } = {}) => {
    const padX = 5, padY = 4, lineH = 11, rowH = 12, iconSize = icon ? 16 : 0, iconGap = icon ? 5 : 0, valueCap = 120;
    const labelW = Math.max(0, ...rows.map((r) => L.textWidth(r.label)));
    const valueW = Math.max(0, ...rows.map((r) => Math.min(L.textWidth(r.value), valueCap)));
    const textH = (id ? 2 : 1) * lineH, headerH = Math.max(iconSize, textH);
    const headerW = iconSize + iconGap + Math.max(L.textWidth(name), id ? L.textWidth(id) : 0);
    const inner = Math.max(headerW, rows.length ? labelW + 6 + valueW : 0, body ? body.w : 0);
    const w = inner + 2 * padX, h = headerH + (rows.length || body ? 3 : 0) + rows.length * rowH + (body ? body.h : 0) + 2 * padY;
    const x = (p.size.width - w) / 2, y = 4; // HudElement.h: TopCenter, hudInset
    const g = L.group(p, x, y);
    const opacity = Object.values(D.rows).flat().find((r) => r.id === 'interface.hudBackgroundOpacity')?.control?.position ?? .6;
    L.fill(g, 1, 0, w - 2, 1, 'panel', opacity);
    L.fill(g, 0, 1, w, h - 2, 'panel', opacity);
    L.fill(g, 1, h - 1, w - 2, 1, 'panel', opacity);
    if (icon) icon(g, padX, padY + (headerH - iconSize) / 2);
    const tx = padX + iconSize + iconGap, ty = padY + (headerH - textH) / 2;
    L.label(g, tx, ty, inner - tx + padX + 2, name, { shadow: false });
    if (id) L.label(g, tx, ty + lineH, inner - tx + padX + 2, id, { color: 'faint', shadow: false });
    let ry = padY + headerH + 3;
    for (const r of rows) {
      L.label(g, padX, ry, labelW + 2, r.label, { color: 'faint', shadow: false });
      L.label(g, padX + labelW + 6, ry, inner - labelW - 4, r.value, { shadow: false });
      ry += rowH;
    }
    if (body) body.draw(g, padX, ry);
    return { x, y, w, h };
  };
  // InfoHud.cpp drawInventoryGrid's cells (slotSize 20, look D: a faint frame around the whole cell).
  // stacks: by slot, holes are empty: [{icon(p, x, y), count}]. frames false: icons alone, as drawTargetCard draws a
  // container's contents by kind.
  L.hudSlots = (p, x, y, columns, count, stacks, { frames = true } = {}) => {
    for (let i = 0; i < count; i++) {
      const cx = x + (i % columns) * 20, cy = y + Math.floor(i / columns) * 20;
      if (frames) L.frame(p, cx, cy, 20, 20, 'text', .18);
      const s = stacks[i];
      if (!s) continue;
      s.icon(p, cx + 2, cy + 2);
      if (s.count > 1) L.slotCount(p, cx + 1, cy + 1, String(s.count));
    }
  };
  // Widgets.cpp slot: an item's 18-unit slot on a Lamium panel, its 16x16 icon area filled.
  L.slot = (p, x, y, hovered = false) => {
    L.fill(p, x + 1, y + 1, 16, 16, 'keyFill', .9);
    if (hovered) L.fill(p, x + 1, y + 1, 16, 16, 'white', .14);
  };
  // Widgets.cpp slotCount: right-aligned a unit in and up; four characters drawn smaller (at most 3/4, within 16).
  L.slotCount = (p, x, y, text) => {
    const whole = L.textWidth(text), size = text.length > 3 && whole > 0 ? Math.min(.75, 16 / whole) : 1;
    const w = Math.ceil(whole * size);
    const e = L.label(p, x + 17 - w, y + 8 + 8 * (1 - size), w + 1, text);
    if (size < 1) e.style.fontSize = (8 * size) + 'px';
    return e;
  };
  // recipes/CountText.h slotCountText: as it is to 999, then "2k", "749k", "1.2M", "12M", "++".
  L.slotCountText = (n) => (n < 1000 ? String(n) : n < 1e6 ? Math.floor(n / 1000) + 'k'
    : n < 1e7 ? Math.floor(n / 1e6) + '.' + (Math.floor(n / 1e5) % 10) + 'M' : n < 1e9 ? Math.floor(n / 1e6) + 'M' : '++');

  // The game's slot on its grey window, 18 units with the 16-unit icon one unit in (a sketch of vanilla's texture).
  L.gameSlot = (p, x, y) => {
    L.fill(p, x, y, 18, 18, 'vanilla.slot');
    L.fill(p, x, y, 18, 1, 'vanilla.slotDark'); L.fill(p, x, y, 1, 18, 'vanilla.slotDark');
    L.fill(p, x + 1, y + 17, 17, 1, 'vanilla.slotLight'); L.fill(p, x + 17, y + 1, 1, 17, 'vanilla.slotLight');
  };
  // render/DurabilityBar geometry on an icon at (x, y): a 13 x 2 strip, the fill in its top row, 12 whole units.
  L.durabilityBar = (p, x, y, ratio) => {
    L.fill(p, x + 2, y + 13, 13, 2, 'shade');
    const e = L.fill(p, x + 2, y + 13, Math.min(12, Math.floor(12 * ratio + .5)), 1, 'accent');
    e.style.background = `hsl(${120 * ratio} 100% 50%)`; // durabilityColor: hue = ratio / 3
  };
  // SlotItem.h corner(): a shulker box's only item, half the icon, in its bottom-right corner. `lift`: a proposal's.
  L.slotCorner = (p, x, y, icon8, lift = 0) => icon8(p, x + 8, y + 8 - lift);

  // ---- Container previews and the game's item tooltip (inspection/, VanillaFrame.h) ----
  // VanillaFrame.h tooltip(): the opaque dark fill and the purple line one unit in (Widgets.cpp gameTooltipBox).
  L.gameTooltip = (p, x, y, w, h) => {
    const r = (rx, ry, rw, rh, c) => L.fill(p, x + rx, y + ry, rw, rh, c);
    const F = 'vanilla.tooltipFill', B = 'vanilla.tooltipLine';
    r(2, 0, w - 5, 1, F); r(1, 1, w - 3, 1, F); r(0, 2, w - 1, 1, F); r(0, 3, w, h - 6, F);
    r(1, h - 3, w - 1, 1, F); r(2, h - 2, w - 3, 1, F); r(3, h - 1, w - 5, 1, F);
    r(2, 1, w - 5, 1, B); r(w - 4, 2, 2, 1, B); r(w - 3, 3, 2, 1, B); r(w - 2, 4, 1, h - 6, B);
    r(1, 2, 1, h - 5, B); r(2, h - 4, 1, 1, B); r(2, h - 3, 2, 1, B); r(3, h - 2, w - 5, 1, B);
  };
  // BundleContents.h BundleGrid::forFilled: square-ish, 3 to 8 columns, columns grow before rows.
  L.bundleGrid = (filled) => {
    for (let c = 3; c <= 8; c++) if (filled <= c * c) return { columns: c, rows: Math.max(1, Math.ceil(filled / c)) };
    return { columns: 8, rows: Math.ceil(filled / 8) };
  };
  // PreviewLayout.h + PreviewRenderer.cpp: 18-unit cells, 4 units of padding, the game's tooltip box (L-448,
  // 2026-12-08), a 16x16 face per slot in the game's bundle cell color (the grey look had a 0.23 grey face). Placed above-right of the pointer,
  // then right above the bundle's tooltip box when there is one (clearOf, attach, 2 units apart).
  // containerPreview(p, pointer {x, y}, columns, rows, stacks [{icon(p, x, y), count}], tooltipBox {x, y}) -> frame
  L.previewLayout = (pointer, columns, rows, tooltipBox) => {
    const w = columns * 18 + 8, h = rows * 18 + 8, x = pointer.x + 8;
    const y = tooltipBox ? tooltipBox.y - 2 - h : pointer.y - 8 - h;
    return { x, y, w, h, cell: (i) => ({ x: x + 4 + (i % columns) * 18, y: y + 4 + Math.floor(i / columns) * 18 }) };
  };
  // look: 'tooltip' (today), or 'grey' (until 2026-12-08: a 92 % dark grey with the tooltip's line).
  L.containerPreview = (p, pointer, columns, rows, stacks, tooltipBox, { look = 'tooltip' } = {}) => {
    const l = L.previewLayout(pointer, columns, rows, tooltipBox);
    if (look === 'tooltip') L.gameTooltip(p, l.x, l.y, l.w, l.h);
    else L.fill(p, l.x, l.y, l.w, l.h, 'panel', .92);
    for (let i = 0; i < columns * rows; i++) { const c = l.cell(i); L.fill(p, c.x + 1, c.y + 1, 16, 16, look === 'tooltip' ? 'vanilla.bundleCell' : 'vanilla.slotDark'); }
    if (look !== 'tooltip') L.frame(p, l.x, l.y, l.w, l.h, 'vanilla.tooltipLine');
    stacks.forEach((s, i) => {
      const c = l.cell(i);
      s.icon(p, c.x + 1, c.y + 1);
      if (s.count > 1) L.slotCount(p, c.x, c.y, String(s.count));
    });
    return l;
  };
  // A sketch of the game's bundle tooltip (the UI panel bundle_cursor_tooltip), not Lamium's drawing: at the
  // pointer + (10, 10), 90 units wide; from L-448 Known: up to 12 stacks all shown, more as 10 shown, a "+n"
  // cell and an empty one in 3 rows of 4 (showAll: every stack, L-448 way 3), the most recently added first,
  // the wheel's choice framed (selected < 0: none). Its fill and cells (vanilla.bundleCell behind a stack,
  // none when empty) are as seen 2026-12-08; its name line and fullness bar are not drawn here.
  L.gameBundleTooltip = (p, pointer, stacks, selected, { showAll = false } = {}) => {
    const cols = 4, all = showAll || stacks.length <= 12, shown = all ? stacks.length : 10;
    const cells = all ? stacks.length : 12, rows = Math.max(1, Math.ceil(cells / cols));
    const x = pointer.x + 10, y = pointer.y + 10, w = 90, h = rows * 18 + 10, gx = x + (w - cols * 18) / 2;
    L.gameTooltip(p, x, y, w, h);
    for (let i = 0; i < cells; i++) {
      const cx = gx + (i % cols) * 18, cy = y + 5 + Math.floor(i / cols) * 18;
      if (i < shown) {
        L.fill(p, cx + 1, cy + 1, 16, 16, 'vanilla.bundleCell');
        stacks[i].icon(p, cx + 1, cy + 1);
        if (stacks[i].count > 1) L.slotCount(p, cx, cy, String(stacks[i].count));
        if (i === selected) L.frame(p, cx, cy, 18, 18, 'white');
      } else if (i === shown && !all) L.label(p, cx, cy + 5, 18, '+' + (stacks.length - shown), { align: 'center' });
    }
    return { x, y, w, h };
  };
  // ListViewWidgets.cpp amountText: chests of 27 stacks, stacks, items.
  L.amountText = (n, stack = 64) => {
    const chest = 27 * stack, chests = Math.floor(n / chest), stacks = Math.floor((n % chest) / stack), items = n % stack, parts = [];
    if (chests) parts.push(L.t(chests === 1 ? 'amount.chest' : 'amount.chests', chests));
    if (stacks) parts.push(L.t(stacks === 1 ? 'amount.stack' : 'amount.stacks', stacks));
    if (items || !parts.length) parts.push(String(items));
    return parts.join(' + ');
  };
  // The Materials tab's rows (drawSchematicRows, Materials) in a given box: an icon, the name, then counts
  // right-aligned; carried green when enough, yellow when short. columns: [{key, width, value(line)}],
  // left to right; `carried` (the last) gets the color.
  L.materialRows = (p, x, y, w, lines, { columns, heading = true, rows } = {}) => {
    const numW = 34, right = x + w - SL.pad;
    const cols = columns || [{ key: 'schematic.column.needed', value: (m) => m.needed }, { key: 'schematic.column.carried', value: (m) => m.carried, carried: true }];
    const xs = cols.map((c, i) => right - (cols.length - i) * numW - (cols.length - 1 - i) * 2);
    let cy = y;
    if (heading) {
      L.label(p, x + SL.pad + 14, cy + 2, xs[0] - x - SL.pad - 16, L.t('schematic.column.material'), { color: 'faint' });
      cols.forEach((c, i) => L.label(p, xs[i], cy + 2, numW, L.t(c.key), { color: 'faint', align: 'right' }));
      cy += SL.theadHeight;
      L.fill(p, x, cy - 1, w, 1, 'white', .14);
    }
    const shown = Math.min(lines.length, rows ?? lines.length);
    for (let i = 0; i < shown; i++) {
      const m = lines[i], ry = cy + i * SL.rowHeight;
      if (i % 2) L.fill(p, x + 1, ry, w - 2, SL.rowHeight, 'white', .025);
      L.iconSpot(p, x + SL.pad, ry + 1);
      L.label(p, x + SL.pad + 14, ry + 3, xs[0] - x - SL.pad - 16, L.pick(m.name));
      cols.forEach((c, k) => {
        const v = c.value(m), color = c.carried ? (v >= m.needed ? 'accent' : 'warning') : 'dim';
        L.label(p, xs[k], ry + 3, numW, String(v), { color, align: 'right' });
      });
    }
    if (lines.length > shown && shown > 0) {
      const track = shown * SL.rowHeight, thumb = Math.max(8, track * shown / lines.length);
      L.scrollbar(p, x + w - 3, cy, track, cy, thumb);
    }
    return cy + shown * SL.rowHeight;
  };
  // A stage position (GUI units) from a pointer event on the page.
  // ---- Enchantment order: the choosing panel left of the anvil (EnchantLayout.h fitPanel, EnchantChooser.cpp draw,
  // EnchantOrderGame.cpp paintChooser). The planner page draws the same column. Icons are placeholders (no game art):
  // `icon` is a short text drawn in the spot.
  //   opts: {kinds: [icon], kind, itemIcon, itemLine, cells: [{icon, chosen}] after the kinds (hand, slot... in order),
  //          places: item cell places kept (hand + slot at the anvil), rows: [{name, state: on|off|blocked|fixed (on the item), levelText, reason, curse}],
  //          wanted, books, hasLast, selected, status, itemWarn: the item line in the warning color}
  const EL = { titleHeight: 12, barHeight: 14, cell: 20, cellGap: 2, buttonHeight: 11, stepWidth: 11, levelWidth: 22, statusHeight: 41 };
  L.enchantLayout = EL;
  // `icon`: a short text in a placeholder spot, or a function (p, x, y, size) drawing the demo's own picture.
  const enchantIcon = (p, x, y, size, icon) => {
    if (typeof icon === 'function') { icon(p, x, y, size); return; }
    L.iconSpot(p, x, y, size);
    if (icon) L.label(p, x, y + (size - 9) / 2 + 1, size, icon, { color: 'dim', align: 'center', shadow: false });
  };
  L.enchantChooser = (p, x, y, w, h, opts = {}) => {
    const pad = T.pad, kinds = opts.kinds || [], cells = opts.cells || [], rows = opts.rows || [];
    const footerTop = y + h - EL.statusHeight;
    L.panel(p, x, y, w, h);
    L.frame(p, x, y, w, h, 'white', .14);
    const columns = Math.max(1, Math.floor((w - 2 * pad + EL.cellGap) / (EL.cell + EL.cellGap)));
    const places = Math.max(cells.length, opts.places ?? cells.length);
    const kindRows = Math.ceil((kinds.length + places) / columns);
    const itemY = y + 1, kindsTop = itemY + EL.barHeight + 1;
    const cellX = (i) => x + pad + (i % columns) * (EL.cell + EL.cellGap), cellY = (i) => kindsTop + Math.floor(i / columns) * (EL.cell + EL.cellGap);
    enchantIcon(p, x + pad, itemY + 2, 10, opts.itemIcon);
    L.label(p, x + pad + 14, itemY + 3, w - 2 * pad - 14, opts.itemLine || '', { color: opts.itemWarn ? 'warning' : 'text' });
    kinds.forEach((icon, i) => {
      const chosen = i === opts.kind;
      L.fill(p, cellX(i), cellY(i), EL.cell, EL.cell, chosen ? 'accent' : 'shade', chosen ? .16 : .3);
      L.frame(p, cellX(i), cellY(i), EL.cell, EL.cell, chosen ? 'accent' : 'keyEdge', chosen ? 1 : .6);
      enchantIcon(p, cellX(i) + 2, cellY(i) + 2, 16, icon);
    });
    // Item cells: a lighter fill and frame than the kinds; chosen in the accent.
    cells.forEach((c, n) => {
      const i = kinds.length + n;
      if (!c) return;
      L.fill(p, cellX(i), cellY(i), EL.cell, EL.cell, c.chosen ? 'accent' : 'white', c.chosen ? .16 : .08);
      L.frame(p, cellX(i), cellY(i), EL.cell, EL.cell, c.chosen ? 'accent' : 'dim');
      enchantIcon(p, cellX(i) + 2, cellY(i) + 2, 16, c.icon);
    });
    const setsY = kindsTop + kindRows * (EL.cell + EL.cellGap) + 1;
    const room = w - 2 * pad - 6, wide = Math.floor(room * .38), narrow = room - 2 * wide;
    L.button(p, x + pad, setsY, wide, EL.buttonHeight, L.t('enchantOrder.setAll'));
    L.button(p, x + pad + wide + 3, setsY, wide, EL.buttonHeight, L.t('enchantOrder.setLast'), { disabled: !opts.hasLast });
    const wanted = rows.filter((r) => r.state === 'on').length;
    L.button(p, x + pad + 2 * (wide + 3), setsY, narrow, EL.buttonHeight, L.t('enchantOrder.setClear'), { disabled: wanted === 0 });
    const titleY = setsY + EL.buttonHeight + 3, rowsTop = titleY + EL.titleHeight;
    L.label(p, x + pad, titleY + 2, w - 2 * pad, L.t('enchantOrder.wanted', wanted, opts.books ?? 9), { color: 'faint' });
    const visible = Math.max(0, Math.floor((footerTop - rowsTop - 2) / SL.rowHeight + .01));
    const contentWidth = w - (rows.length > visible ? 4 : 0);
    const switchX = x + contentWidth - pad - W.switchWidth, plusX = switchX - 6 - EL.stepWidth, levelX = plusX - EL.levelWidth, minusX = levelX - EL.stepWidth;
    rows.slice(0, visible).forEach((row, i) => {
      const ry = rowsTop + i * SL.rowHeight, nameLeft = x + pad, right = switchX + W.switchWidth;
      L.rowBackground(p, x + 1, ry, contentWidth - 2, SL.rowHeight, i === opts.selected, false);
      const nameColor = row.state === 'blocked' ? 'faint' : row.curse ? 'vanilla.curse' : 'text';
      if (row.state === 'blocked') {
        const why = L.t('enchantOrder.conflict', row.reason), ww = Math.min(L.textWidth(why) + 2, (right - nameLeft) * .55);
        L.label(p, right - ww, ry + 3, ww, why, { color: 'faint', align: 'right' });
        L.label(p, nameLeft, ry + 3, right - ww - 3 - nameLeft, row.name, { color: nameColor });
        return;
      }
      if (row.state === 'fixed') {
        // On the item: the switch stays on, dimmed, and the level is plain text (a level at its highest).
        L.switch(p, switchX, ry + 3, true);
        L.fill(p, switchX, ry + 3, W.switchWidth, W.switchHeight, 'panel', .55);
        if (row.levelText) L.label(p, levelX, ry + 3, EL.levelWidth, row.levelText, { color: 'dim', align: 'center' });
        L.label(p, nameLeft, ry + 3, (row.levelText ? minusX : switchX) - 4 - nameLeft, row.name, { color: row.curse ? 'vanilla.curse' : 'dim' });
        return;
      }
      L.switch(p, switchX, ry + 3, row.state === 'on');
      let nameRight = switchX - 4;
      if (row.levelText) {
        if (row.state === 'on') L.stepper(p, minusX, ry + 1, 2 * EL.stepWidth + EL.levelWidth, 12, row.levelText, { numeric: true, cell: EL.stepWidth });
        else L.label(p, levelX, ry + 3, EL.levelWidth, row.levelText, { color: 'faint', align: 'center' });
        nameRight = minusX - 4;
      }
      L.label(p, nameLeft, ry + 3, nameRight - nameLeft, row.name, { color: nameColor });
    });
    L.fill(p, x, footerTop, w, 1, 'white', .14);
    String(opts.status || '').split('\n').slice(0, 3).forEach((line, i) =>
      L.label(p, x + pad, footerTop + 3 + i * 12, w - 2 * pad, line, { color: opts.statusWarn ? 'warning' : 'text' }));
  };
  L.pointer = (stage, event) => {
    const rect = stage.getBoundingClientRect(), scale = rect.width / stage.size.width;
    return { x: (event.clientX - rect.left) / scale, y: (event.clientY - rect.top) / scale };
  };

  // ---- Minimap: Minimap.cpp drawMinimap, MinimapLayout.h, MapImage.h, MapRadar.h, Waypoints.h (north up) ----
  // Terrain is placeholder art and player heads are placeholder faces: no game art in the repository.
  // minimap(p, x, y, o) -> {mapX, mapY, side}
  //   o.side: the map's side in GUI units (screen height x .2 at 100 %); o.screenHeight (for enlarging);
  //   o.blocks (128), o.round, o.compass (true), o.textScale (1), o.enlarged, o.angle (player heading, 0 = up);
  //   o.players: [{name, x, z, skin: 'map.waypointN', distant}], o.waypoints: [{x, z, color: 0-11, temporary}];
  //   o.names (player names, today always on), o.nameScale (x textScale, today .75).
  //   Proposal options (L-453, players beyond the map on its edge): o.edge: null (today: left out) |
  //   'same' | 'pointer' (smaller head and a triangle outward) | 'ring'; o.edgeWaypoints: the pointer on
  //   edge waypoints too; o.edgeText: 'none' | 'name' | 'nameDistance' | 'enlarged'.
  //   o.guiScale: screen pixels per GUI unit (4); heads snap to whole screen pixels per texel (MapFaces.h
  //   faceTexelPixels). Proposal options (players harder to see than waypoints): o.headScale (1),
  //   o.headFrame: a token for a one-texel frame outside the black outline; o.headOutline: a token for the
  //   outline itself; o.enlargedNames: in-range names and distance while enlarged; o.terrain: 'bright'.
  //   Proposal options (head look round 2): o.namePlace: 'right' (today) | 'below' (centered under every
  //   mark, above where the map ends below, a name that would overlap one already placed left out: players
  //   nearest first, then waypoints); o.waypointNames: name and distance of waypoints ({name} on each) while
  //   enlarged; o.distantLook: 'alpha' (today, 70 %) | 'grey' (opaque, the frame or black rim grey) |
  //   'muted' (opaque, the light blue of the frame, rim or dot's middle toned: o.distantTone 'dark' toward
  //   the shade, 'grey' toward the faint grey);
  //   o.faces: false draws every player as a dot (a player without o.players[].skin is one anyway).
  //   Proposal option (head look round 3): o.headRim draws player heads on their own canvas at screen
  //   pixels (o.guiScale per GUI unit), as the game does: 'frame' (black texel outline and a light-blue
  //   texel frame, built in 2b732ffa) | 'none' | 'black1' (a one-pixel black rim) | 'blue1' (a one-pixel
  //   light-blue rim). Distant players' light blue is the muted one.
  const rgbOf = (name) => { const n = parseInt(hexOf(name).slice(1), 16); return [n >> 16, (n >> 8) & 255, n & 255]; };
  L.labelScaled = (p, x, y, w, text, scale, opts = {}) => { // ui::labelScaled
    const e = L.label(p, x, y, w / scale, text, opts);
    Object.assign(e.style, { transformOrigin: '0 0', transform: `scale(${scale})`, overflow: 'visible', textOverflow: 'clip' });
    return e;
  };
  const dotScale = (blocks) => Math.min(1, Math.max(.5, Math.sqrt(128 / blocks)));
  // A smooth placeholder field: water, lowland, hills.
  const field = (x, z) => Math.sin(x * .021 + Math.sin(z * .013) * 2) * .6 + Math.sin(z * .017 - x * .007) * .5 + Math.sin((x + z) * .05) * .15;
  L.minimap = (p, x, y, o = {}) => {
    const textScale = o.textScale ?? 1, base = o.side, enlarged = !!o.enlarged, zoomBlocks = o.blocks ?? 128;
    const side = enlarged ? Math.max(base, Math.min(base * 2, Math.round((o.screenHeight || base * 5) * .85))) : base;
    const n = enlarged ? 512 : 256, blocks = zoomBlocks * (enlarged ? 2 : 1), half = n / 2;
    const marker = n / 216 * base / side, unit = marker * dotScale(zoomBlocks), round = !!o.round;
    const compass = o.compass !== false, margin = compass ? 5 * textScale : 0, nameScale = (o.nameScale ?? .75) * textScale;
    const mapX = x + margin, mapY = y + margin, toGui = side / n, cx = o.centerX ?? 0, cz = o.centerZ ?? 0;
    const canvas = document.createElement('canvas');
    canvas.width = canvas.height = n;
    Object.assign(canvas.style, { position: 'absolute', left: mapX + 'px', top: mapY + 'px', width: side + 'px', height: side + 'px' });
    p.append(canvas);
    const g = canvas.getContext('2d');
    const inShape = (px, py, inset = 0) => (round ? Math.hypot(px - half, py - half) <= half - inset : px >= inset && py >= inset && px <= n - inset && py <= n - inset);
    // Terrain (placeholder): the minimap's ground colors are the world's, here two map colors over the ground token.
    const img = g.createImageData(n, n), ground = rgbOf('mapGround'), grass = rgbOf('map.waypoint3'), water = rgbOf('map.waypoint6'),
      sand = rgbOf('map.waypoint2'), stone = rgbOf('map.waypoint10');
    for (let j = 0; j < n; j++) for (let i = 0; i < n; i++) {
      if (!inShape(i + .5, j + .5)) continue;
      const wx = cx + (i + .5 - half) / n * blocks, wz = cz + (j + .5 - half) / n * blocks;
      const h = field(wx, wz), shade = (field(wx - 1, wz - 1) - h) * 6;
      const land = o.terrain === 'bright' ? (h + Math.sin(wx * .09 + wz * .05) * .25 > .15 ? sand : stone) : null;
      const c = h < -.55 ? water.map((v, k) => v * .45 + ground[k] * .55)
        : land ? land.map((v, k) => v * .8 + ground[k] * .2)
        : grass.map((v, k) => v * (.38 + h * .12) + ground[k] * (.62 - h * .12));
      const o4 = (j * n + i) * 4;
      for (let k = 0; k < 3; k++) img.data[o4 + k] = Math.max(0, Math.min(255, c[k] * (1 - shade)));
      img.data[o4 + 3] = 255;
    }
    g.putImageData(img, 0, 0);
    const toMap = (wx, wz) => ({ x: (wx - cx) / blocks * n + half, y: (wz - cz) / blocks * n + half });
    // Waypoints.h mapMarker: inside, or pulled onto the edge `inset` pixels in, in its direction.
    const edgeAt = (wx, wz, inset) => {
      const q = toMap(wx, wz), dx = q.x - half, dy = q.y - half, reach = half - inset;
      const m = round ? Math.hypot(dx, dy) : Math.max(Math.abs(dx), Math.abs(dy));
      if (m <= reach) return { x: q.x, y: q.y, inside: true, dx, dy };
      return { x: half + dx / m * reach, y: half + dy / m * reach, inside: false, dx, dy };
    };
    const ink = L.color('shade');
    const pointer = (at, size, color) => { // proposal: a triangle between the mark and the frame, pointing out
      const d = Math.hypot(at.dx, at.dy) || 1, ux = at.dx / d, uy = at.dy / d, tip = size * .95, back = size * .5, w = size * .42;
      const bx = at.x + ux * back, by = at.y + uy * back, tx = at.x + ux * tip, ty = at.y + uy * tip;
      g.beginPath(); g.moveTo(tx, ty); g.lineTo(bx - uy * w, by + ux * w); g.lineTo(bx + uy * w, by - ux * w); g.closePath();
      g.fillStyle = L.color(color); g.lineWidth = 1.5 * marker; g.strokeStyle = ink; g.stroke(); g.fill();
    };
    const pointed = (o.edge === 'pointer'), wayPlaced = [];
    for (const w of o.waypoints || []) {
      const extra = pointed && o.edgeWaypoints ? 5 * marker : 0;
      const at = edgeAt(w.x, w.z, 6 * marker + extra), r = 6 * marker, color = 'map.waypoint' + Math.max(0, Math.min(11, w.color));
      if (!at.inside && extra) pointer(at, r + extra, color);
      const diamond = (radius, fill) => { g.beginPath(); g.moveTo(at.x, at.y - radius); g.lineTo(at.x + radius, at.y); g.lineTo(at.x, at.y + radius); g.lineTo(at.x - radius, at.y); g.closePath(); g.fillStyle = fill; g.fill(); };
      if (w.shared && o.sharedLook) { // proposal, L-502: as waypointMark's `shared`
        const u = r / 3.5, ink2 = L.color(color), own = { x: at.x, y: at.y };
        g.fillStyle = ink2;
        if (o.sharedLook === 'line') g.fillRect(at.x - 3 * u, at.y + 4.5 * u, 6 * u, .75 * u);
        if (o.sharedLook === 'halo') { g.globalAlpha = .38; diamond(6.5 * u, ink2); }
        if (L.sharedFades[o.sharedLook]) { // rings from the black edge outwards, here in fine steps
          const steps = L.sharedFades[o.sharedLook], fine = 4, n = steps.length * fine;
          let under = 0;
          for (let i = n - 1; i >= 0; i--) {
            const at2 = (i + .5) / fine - .5, k = Math.max(0, Math.floor(at2)), f = Math.max(0, at2 - k);
            const want = steps[k] + ((steps[k + 1] ?? 0) - steps[k]) * f;
            g.globalAlpha = Math.max(0, (want - under) / (1 - under)); under = want;
            diamond((3.5 + (i + 1) / fine) * u, ink2);
          }
        }
        if (o.sharedLook === 'big') { g.globalAlpha = .45; at.x += 3 * u; at.y -= 2 * u; diamond(5.5 * u, ink2); at.x = own.x; at.y = own.y; }
        if (o.sharedLook === 'ring') {
          g.beginPath(); g.moveTo(at.x, at.y - 5.5 * u); g.lineTo(at.x + 5.5 * u, at.y); g.lineTo(at.x, at.y + 5.5 * u); g.lineTo(at.x - 5.5 * u, at.y); g.closePath();
          g.lineWidth = .9 * u; g.strokeStyle = ink2; g.stroke();
        }
        g.globalAlpha = 1;
      }
      diamond(r, ink); diamond(r * .72, L.color(color));
      if (w.temporary) diamond(r * .36, ink);
      wayPlaced.push({ ...w, at, dist: Math.hypot(w.x - cx, w.z - cz) });
    }
    // The player's arrow (MapImage.h arrowShape), black outline 1.5 mockup pixels.
    const shape = [[0, -9], [6.5, 7], [0, 3.5], [-6.5, 7]], a = o.angle || 0, c0 = Math.cos(a), s0 = Math.sin(a);
    g.beginPath();
    shape.forEach(([px, py], i) => { const X = half + (px * c0 - py * s0) * marker, Y = half + (px * s0 + py * c0) * marker; i ? g.lineTo(X, Y) : g.moveTo(X, Y); });
    g.closePath(); g.lineWidth = 1.5 * marker; g.strokeStyle = ink; g.stroke(); g.fillStyle = L.color('white'); g.fill();
    // drawFrame: a faint light line outside a dark one.
    const fw = Math.max(1, n / Math.max(16, side));
    const ring = (inset, color, alpha) => {
      g.lineWidth = fw; g.strokeStyle = L.color(color, alpha);
      if (round) { g.beginPath(); g.arc(half, half, half - inset - fw / 2, 0, Math.PI * 2); g.stroke(); }
      else g.strokeRect(inset + fw / 2, inset + fw / 2, n - 2 * inset - fw, n - 2 * inset - fw);
    };
    ring(0, 'white', .35); ring(fw, 'shade', .9);
    // Player heads: 8 mockup pixels shrinking with range, a one-texel black outline (MapFaces.h faceOutline).
    const guiScale = o.guiScale || 4, target = 8 * dotScale(zoomBlocks) * base / 216 * (o.headScale || 1) * guiScale;
    const texelPx = Math.max(1, Math.round(target / 8)), head = 8 * texelPx / guiScale / toGui, faceMargin = 6 * unit;
    const face = (hx, hy, size, skin, alpha, ringColor, frameColor = o.headFrame, rimColor = null) => {
      const t = size / 8, x0 = hx - size / 2, y0 = hy - size / 2;
      g.globalAlpha = alpha;
      if (ringColor) { g.fillStyle = L.color(ringColor); g.fillRect(x0 - 2.2 * t, y0 - 2.2 * t, size + 4.4 * t, size + 4.4 * t); }
      if (frameColor) { g.fillStyle = paint(frameColor); g.fillRect(x0 - 2 * t, y0 - 2 * t, size + 4 * t, size + 4 * t); }
      g.fillStyle = rimColor ? paint(rimColor) : o.headOutline ? L.color(o.headOutline) : L.color('shade', .9); g.fillRect(x0 - t, y0 - t, size + 2 * t, size + 2 * t);
      g.fillStyle = L.color(skin); g.fillRect(x0, y0, size, size);
      g.fillStyle = L.color('shade', .75); g.fillRect(x0, y0, size, 2 * t); g.fillRect(x0, y0 + 2 * t, t, t); g.fillRect(x0 + 7 * t, y0 + 2 * t, t, t);
      g.fillStyle = L.color('white'); g.fillRect(x0 + t, y0 + 4 * t, t, t); g.fillRect(x0 + 6 * t, y0 + 4 * t, t, t);
      g.fillStyle = L.color('panel'); g.fillRect(x0 + 2 * t, y0 + 4 * t, t, t); g.fillRect(x0 + 5 * t, y0 + 4 * t, t, t);
      g.fillStyle = L.color('shade', .35); g.fillRect(x0 + 3 * t, y0 + 6 * t, 2 * t, t);
      g.globalAlpha = 1;
    };
    // MapRadar.h drawDot: radius 3, ring 2 (mockup pixels x dot scale).
    const grey = o.distantLook === 'grey', muted = o.distantLook === 'muted', asDot = (d) => o.faces === false || !d.skin;
    const fade = (d) => (d.distant && !grey && !muted ? .7 : 1);
    // Proposal colors between two tokens (the muted light blue, tried in L-453 and dropped).
    const mix = (a, b, t) => { const u = rgbOf(a), v = rgbOf(b); return `rgb(${u.map((c, k) => Math.round(c * (1 - t) + v[k] * t)).join(',')})`; };
    const mutedBlue = o.distantTone === 'dark' ? mix('map.radarPlayer', 'shade', .4) : mix('map.radarPlayer', 'faint', .6);
    const paint = (c) => (String(c).startsWith('rgb') ? c : L.color(c));
    const dot = (d) => {
      g.globalAlpha = fade(d);
      g.beginPath(); g.arc(d.at.x + .5, d.at.y + .5, 5 * unit, 0, Math.PI * 2); g.fillStyle = d.distant && grey ? L.color('faint') : ink; g.fill();
      g.beginPath(); g.arc(d.at.x + .5, d.at.y + .5, 3 * unit, 0, Math.PI * 2); g.fillStyle = d.distant && muted ? mutedBlue : L.color('map.radarPlayer'); g.fill();
      g.globalAlpha = 1;
    };
    // Heads at screen pixels (o.headRim): face texels and rims are whole pixels, placed on the pixel grid.
    const R = Math.round(side * (o.guiScale || 4)), k = R / n, pixelHeads = [];
    const rimPx = (texel) => ({ frame: 2 * texel, none: 0, black1: 1, blue1: 1 })[o.headRim] ?? texel;
    const mark = (d, ringColor = null) => {
      if (asDot(d)) return dot(d);
      if (o.headRim) { pixelHeads.push(d); return; }
      const toned = d.distant && (grey || muted) ? (grey ? 'faint' : mutedBlue) : null;
      face(d.at.x, d.at.y, d.size, d.skin, fade(d), ringColor, toned && o.headFrame ? toned : o.headFrame, toned && !o.headFrame ? toned : null);
    };
    // Screen-pixel heads keep their whole size (and a mockup pixel) off the frame, as Minimap.cpp's playerMargin.
    const headMargin = o.headRim ? Math.max(faceMargin, (4 * texelPx + rimPx(texelPx)) / k + unit) : faceMargin;
    const placed = [];
    for (const pl of o.players || []) {
      const dist = Math.hypot(pl.x - cx, pl.z - cz), q = toMap(pl.x, pl.z);
      const inside = inShape(q.x, q.y, headMargin) && q.x >= headMargin && q.y >= headMargin && q.x <= n - headMargin && q.y <= n - headMargin;
      if (inside) { placed.push({ ...pl, at: { x: Math.round(q.x), y: Math.round(q.y) }, dist, edge: false, size: head }); continue; }
      if (!o.edge) continue; // today: a player beyond the map is not drawn
      const size = o.edge === 'pointer' ? head * .75 : head, inset = headMargin + (o.edge === 'pointer' ? head * .5 : o.edge === 'ring' ? head * .25 : 0);
      placed.push({ ...pl, at: edgeAt(pl.x, pl.z, inset), dist, edge: true, size });
    }
    // In range as today (nearer first, so the farther is drawn over); edge heads nearest on top.
    const inRange = placed.filter((d) => !d.edge).sort((u, v) => u.dist - v.dist);
    const onEdge = placed.filter((d) => d.edge).sort((u, v) => v.dist - u.dist);
    for (const d of onEdge) {
      if (o.edge === 'pointer') { g.globalAlpha = d.distant ? .7 : 1; pointer(d.at, d.size, 'map.radarPlayer'); g.globalAlpha = 1; }
      mark(d, o.edge === 'ring' ? 'map.radarPlayer' : null);
    }
    for (const d of inRange) mark(d);
    // Names beside their heads, flipped left near the right edge (or centered below); edge ones inward.
    // The gap from the mark's center is Minimap.cpp's 6 x headScale mockup pixels, one texel more with a frame.
    const right = mapX + side, unitGui = unit * toGui, lh = 9 * nameScale;
    const besideMark = (at, gap, lines) => {
      const gx = mapX + (at.x + .5) * toGui, gy = mapY + (at.y + .5) * toGui;
      lines.forEach((l, i) => {
        const w = L.textWidth(l.text) * nameScale;
        let lx, ly;
        if (o.namePlace === 'below') { lx = gx - w / 2; ly = gy + gap + i * lh; }
        else { lx = gx + gap + Math.max(...lines.map((m) => L.textWidth(m.text) * nameScale)) <= right ? gx + gap : gx - gap - w; ly = gy - lines.length * lh / 2 + i * lh; }
        lx = Math.max(mapX + 1, Math.min(right - w - 1, lx));
        L.labelScaled(p, lx, ly, w + 2, l.text, nameScale, { color: l.color });
      });
    };
    const headGap = (d) => (asDot(d) ? 6 * unitGui : o.headRim ? (4 * texelPx + rimPx(texelPx)) / (o.guiScale || 4) + unitGui
      : (6 * (d.size / head) * (o.headScale || 1) + (o.headFrame ? 1 : 0)) * unitGui);
    if (pixelHeads.length) {
      const hc = document.createElement('canvas');
      hc.width = hc.height = R;
      Object.assign(hc.style, { position: 'absolute', left: mapX + 'px', top: mapY + 'px', width: side + 'px', height: side + 'px', imageRendering: 'pixelated' });
      p.append(hc);
      const h = hc.getContext('2d'), t = texelPx, F = 8 * t;
      const box = (x, y, w, hh, c) => { h.fillStyle = c; h.fillRect(x, y, w, hh); };
      for (const d of pixelHeads) {
        const x0 = Math.round((d.at.x + .5) * k - F / 2), y0 = Math.round((d.at.y + .5) * k - F / 2);
        const blue = d.distant ? mutedBlue : L.color('map.radarPlayer');
        if (o.headRim === 'frame') { box(x0 - 2 * t, y0 - 2 * t, F + 4 * t, F + 4 * t, blue); box(x0 - t, y0 - t, F + 2 * t, F + 2 * t, ink); }
        if (o.headRim === 'black1') box(x0 - 1, y0 - 1, F + 2, F + 2, ink);
        if (o.headRim === 'blue1') box(x0 - 1, y0 - 1, F + 2, F + 2, blue);
        box(x0, y0, F, F, L.color(d.skin));
        box(x0, y0, F, 2 * t, L.color('shade', .75)); box(x0, y0 + 2 * t, t, t, L.color('shade', .75)); box(x0 + 7 * t, y0 + 2 * t, t, t, L.color('shade', .75));
        box(x0 + t, y0 + 4 * t, t, t, L.color('white')); box(x0 + 6 * t, y0 + 4 * t, t, t, L.color('white'));
        box(x0 + 2 * t, y0 + 4 * t, t, t, L.color('panel')); box(x0 + 5 * t, y0 + 4 * t, t, t, L.color('panel'));
        box(x0 + 3 * t, y0 + 6 * t, 2 * t, t, L.color('shade', .35));
      }
    }
    const nameColor = (d) => (d.distant ? 'dim' : 'text');
    const below = o.namePlace === 'below', taken = [];
    const underMark = (at, gap, lines) => {
      const gx = mapX + (at.x + .5) * toGui, gy = mapY + (at.y + .5) * toGui;
      const widths = lines.map((l) => L.textWidth(l.text) * nameScale), wide = Math.max(...widths), h = lines.length * lh;
      const top = gy + gap + h <= mapY + side - 1 ? gy + gap : gy - gap - h;
      const left = Math.max(mapX + 1, Math.min(right - wide - 1, gx - wide / 2));
      const box = { x: left, y: top, w: wide, h };
      if (taken.some((t) => box.x < t.x + t.w && t.x < box.x + box.w && box.y < t.y + t.h && t.y < box.y + box.h)) return;
      taken.push(box);
      lines.forEach((l, i) => L.labelScaled(p, left + (wide - widths[i]) / 2, top + i * lh, widths[i] + 2, l.text, nameScale, { color: l.color }));
    };
    if (below) {
      const meters = (dist) => ({ text: L.t('waypoint.meters', Math.round(dist)), color: 'dim' });
      for (const d of placed.slice().sort((u, v) => u.dist - v.dist)) {
        if (!d.name) continue;
        if (enlarged && o.enlargedNames) underMark(d.at, headGap(d), [{ text: d.name, color: nameColor(d) }, meters(d.dist)]);
        else if (!d.edge && o.names !== false) underMark(d.at, headGap(d), [{ text: d.name, color: nameColor(d) }]);
      }
      if (enlarged && o.waypointNames) for (const w of wayPlaced.slice().sort((u, v) => u.dist - v.dist))
        if (w.name) underMark(w.at, 8 * unitGui, [{ text: w.name, color: 'text' }, meters(w.dist)]);
    }
    if (!below) for (const d of inRange) {
      if (!d.name) continue;
      if (enlarged && o.enlargedNames) {
        besideMark(d.at, headGap(d), [{ text: d.name, color: nameColor(d) }, { text: L.t('waypoint.meters', Math.round(d.dist)), color: 'dim' }]);
        continue;
      }
      if (o.names === false) continue;
      besideMark(d.at, headGap(d), [{ text: d.name, color: nameColor(d) }]);
    }
    if (!below && enlarged && o.waypointNames) for (const w of wayPlaced) {
      if (!w.name) continue;
      const lines = [{ text: w.name, color: 'text' }, { text: L.t('waypoint.meters', Math.round(w.dist)), color: 'dim' }];
      if (w.at.inside) besideMark(w.at, 8 * unitGui, lines);
      else edgeLabel({ at: w.at, size: 12 * marker }, lines);
    }
    const mode = o.edgeText || 'none';
    if (!below) for (const d of onEdge.slice().reverse()) {
      const lines = [];
      const showName = mode === 'enlarged' ? enlarged : (mode === 'name' || mode === 'nameDistance') && o.names !== false;
      const showDistance = mode === 'enlarged' ? enlarged : mode === 'nameDistance';
      if (showName && d.name) lines.push({ text: d.name, color: nameColor(d) });
      if (showDistance) lines.push({ text: L.t('waypoint.meters', Math.round(d.dist)), color: 'dim' });
      if (!lines.length) continue;
      edgeLabel(d, lines);
    }
    function edgeLabel(d, lines) {
      const gx = mapX + d.at.x * toGui, gy = mapY + d.at.y * toGui, gap = d.size * toGui / 2 + 2;
      const wide = Math.max(...lines.map((l) => L.textWidth(l.text) * nameScale));
      const sideways = Math.abs(d.at.dx) >= Math.abs(d.at.dy);
      let lx = sideways ? (d.at.dx > 0 ? gx - gap - wide : gx + gap) : gx - wide / 2;
      let ly = sideways ? gy - lines.length * lh / 2 : (d.at.dy > 0 ? gy - gap - lines.length * lh : gy + gap);
      lx = Math.max(mapX + 1, Math.min(right - wide - 1, lx));
      lines.forEach((l, i) => L.labelScaled(p, sideways && d.at.dx > 0 ? lx + wide - L.textWidth(l.text) * nameScale : sideways ? lx : gx - L.textWidth(l.text) * nameScale / 2,
        ly + i * lh, L.textWidth(l.text) * nameScale + 2, l.text, nameScale, { color: l.color }));
    }
    if (compass) {
      const cw = 20 * textScale;
      [['N', half, 0], ['E', n, half], ['S', half, n], ['W', 0, half]].forEach(([letter, px, py]) =>
        L.labelScaled(p, mapX + px * toGui - cw / 2, mapY + py * toGui - 4.5 * textScale, cw, letter, textScale, { align: 'center' }));
    }
    return { mapX, mapY, side };
  };

  // ---- Radar marks at screen pixels: MapFaces.h (faceTexelPixels, writeFace's outline), RadarFaces.cpp ----
  // Placeholder faces (no game art in the repository): rows of texels, a letter per color token, '.' clear.
  const markInk = { g: 'map.waypoint3', G: 'map.waypoint4', p: 'map.waypoint9', P: 'map.waypoint0', w: 'white', W: 'map.waypoint10',
    s: 'map.waypoint11', k: 'shade', n: 'panel', b: 'map.waypoint6', B: 'map.waypoint5', y: 'map.waypoint2', o: 'map.waypoint1', v: 'map.waypoint8' };
  const markFaces = {
    green: ['gggggggg', 'gGggggGg', 'gkkggkkg', 'gkkggkkg', 'gggkkggg', 'ggkkkkgg', 'ggkkkkgg', 'ggkggkgg'],
    pink: ['pppppppp', 'pppppppp', 'wkppppkw', 'pppppppp', 'ppPPPPpp', 'ppPkkPpp', 'ppPPPPpp', 'pppppppp'],
    pale: ['WWWWWWWW', 'WWWWWWWW', 'WssWWssW', 'WkkWWkkW', 'WWWssWWW', 'WWkWWkWW', 'WWkkkkWW', 'WWWWWWWW'],
    small: ['ssssss', 'swssws', 'skssks', 'ssssss', 'sskkss', 'ssssss'],
    fish: ['..oooooo..', '.oyyyyyyo.', 'oykyyyyyoo', '.oyyyyyyo.', '..oooooo..'],
    tall: ['vvvvvvvv', 'vvvvvvvv', 'vwkvvkwv', 'vvvvvvvv', 'vvvnnvvv', 'vvvnnvvv', 'vvnnnnvv', 'vvvvvvvv', 'vvvvvvvv', 'vvvvvvvv'],
    player: ['kkkkkkkk', 'kkkkkkkk', 'kooooook', 'oooooooo', 'owboobwo', 'oooPPooo', 'ooPPPPoo', 'oooooooo'],
  };
  // The size today's rule gives an 8-texel face, in screen pixels (Minimap.cpp unitGui, MapFaces.h faceTexelPixels).
  L.radarMarkPixels = (side, guiScale, blocks = 128) => 8 * Math.max(1, Math.round(8 * dotScale(blocks) * side / 216 * guiScale / 8));
  // radarMarks(p, x, y, o): a strip of placeholder ground with mob faces and a player head, on a canvas of
  //   o.guiScale screen pixels per GUI unit.
  //   o.width, o.height (GUI units); o.facePx: screen pixels across an 8-texel face (a player head is twice it);
  //   o.scaling: 'texel' (today: whole pixels per texel) | 'nearest' (any size, texels uneven) | 'smooth' (any
  //   size, texels averaged by the area they cover); o.outline: 'texel' (today: one texel around mobs, one pixel
  //   around a player head) | pixels; o.outlineColor: a token ('shade') | 'kind' (hostile, passive, player);
  //   o.shadow: a pixel of shade below and right; o.terrain: 'bright'.
  L.radarMarks = (p, x, y, o = {}) => {
    const S = o.guiScale || 4, W = Math.round(o.width * S), H = Math.round(o.height * S);
    const canvas = document.createElement('canvas');
    canvas.width = W; canvas.height = H;
    Object.assign(canvas.style, { position: 'absolute', left: x + 'px', top: y + 'px', width: o.width + 'px', height: o.height + 'px', imageRendering: 'pixelated' });
    p.append(canvas);
    const g = canvas.getContext('2d');
    // Ground: one block is a whole number of screen pixels.
    const blockPx = Math.max(1, Math.round(S * 72 / 128)), img = g.createImageData(W, H);
    const ground = rgbOf('mapGround'), grass = rgbOf('map.waypoint3'), water = rgbOf('map.waypoint6'), sand = rgbOf('map.waypoint2'), stone = rgbOf('map.waypoint10');
    for (let j = 0; j < H; j++) for (let i = 0; i < W; i++) {
      const wx = Math.floor(i / blockPx) * 1.6 + 40, wz = Math.floor(j / blockPx) * 1.6 - 25;
      const h = field(wx, wz), shade = (field(wx - 1, wz - 1) - h) * 6;
      const land = o.terrain === 'bright' ? (h + Math.sin(wx * .09 + wz * .05) * .25 > .15 ? sand : stone) : null;
      const c = h < -.35 ? water.map((v, k) => v * .45 + ground[k] * .55)
        : land ? land.map((v, k) => v * .8 + ground[k] * .2) : grass.map((v, k) => v * (.38 + h * .12) + ground[k] * (.62 - h * .12));
      const at = (j * W + i) * 4;
      for (let k = 0; k < 3; k++) img.data[at + k] = Math.max(0, Math.min(255, c[k] * (1 - shade)));
      img.data[at + 3] = 255;
    }
    g.putImageData(img, 0, 0);
    // A mark baked at screen pixels: the face scaled, then its outline and shadow added pixel by pixel.
    const bake = (rows, eight, rim, rimColor) => {
      const tw = rows[0].length, th = rows.length, k = eight / 8;
      const w = o.scaling === 'texel' ? tw * Math.round(k) : Math.max(1, Math.round(tw * k)), h = o.scaling === 'texel' ? th * Math.round(k) : Math.max(1, Math.round(th * k));
      const texel = (tx, ty) => { const ch = rows[ty][tx]; return ch === '.' ? null : rgbOf(markInk[ch]); };
      const pad = rim + (o.shadow ? 1 : 0), bw = w + 2 * pad, bh = h + 2 * pad, out = g.createImageData(bw, bh), solid = new Uint8Array(bw * bh);
      const put = (px, py, c, a) => { const at = (py * bw + px) * 4; out.data[at] = c[0]; out.data[at + 1] = c[1]; out.data[at + 2] = c[2]; out.data[at + 3] = a; };
      for (let py = 0; py < h; py++) for (let px = 0; px < w; px++) {
        let c = null;
        if (o.scaling === 'smooth') {
          // The texels under this pixel, weighted by the area each covers.
          const x0 = px * tw / w, x1 = (px + 1) * tw / w, y0 = py * th / h, y1 = (py + 1) * th / h;
          let r = 0, gg = 0, b = 0, cover = 0, all = 0;
          for (let ty = Math.floor(y0); ty < Math.ceil(y1); ty++) for (let tx = Math.floor(x0); tx < Math.ceil(x1); tx++) {
            const area = (Math.min(x1, tx + 1) - Math.max(x0, tx)) * (Math.min(y1, ty + 1) - Math.max(y0, ty)), t = texel(tx, ty);
            all += area;
            if (t) { r += t[0] * area; gg += t[1] * area; b += t[2] * area; cover += area; }
          }
          if (cover >= all / 2) c = [r / cover, gg / cover, b / cover];
        } else c = texel(Math.min(tw - 1, Math.floor((px + .5) * tw / w)), Math.min(th - 1, Math.floor((py + .5) * th / h)));
        if (c) { put(px + pad, py + pad, c, 255); solid[(py + pad) * bw + px + pad] = 1; }
      }
      const near = (px, py, reach) => {
        for (let dy = -reach; dy <= reach; dy++) for (let dx = -reach; dx <= reach; dx++) {
          const qx = px + dx, qy = py + dy;
          if (qx >= 0 && qy >= 0 && qx < bw && qy < bh && solid[qy * bw + qx]) return true;
        }
        return false;
      };
      const ink = rgbOf('shade'), edge = rgbOf(rimColor), rimmed = new Uint8Array(bw * bh);
      for (let py = 0; py < bh; py++) for (let px = 0; px < bw; px++)
        if (!solid[py * bw + px] && rim && near(px, py, rim)) { put(px, py, edge, 230); rimmed[py * bw + px] = 1; }
      if (o.shadow) for (let py = 1; py < bh; py++) for (let px = 1; px < bw; px++) {
        const here = py * bw + px, from = (py - 1) * bw + px - 1;
        if (!solid[here] && !rimmed[here] && (solid[from] || rimmed[from])) put(px, py, ink, 140);
      }
      const sprite = document.createElement('canvas');
      sprite.width = bw; sprite.height = bh;
      sprite.getContext('2d').putImageData(out, 0, 0);
      return { sprite, w: bw, h: bh };
    };
    const eight = o.facePx || 8, kinds = { hostile: 'map.radarHostile', passive: 'map.radarPassive', player: 'map.radarPlayer' };
    // Where the marks sit, in GUI units from the strip's corner: apart, over water, and crowded.
    const marks = [['green', 'hostile', 12, 12], ['pink', 'passive', 30, 11.3], ['pale', 'hostile', 48, 12.7], ['small', 'passive', 64, 11], ['fish', 'passive', 80, 12.3],
      ['tall', 'passive', 98, 12], ['player', 'player', 120, 13],
      ['fish', 'passive', 16, 36], ['fish', 'passive', 19.7, 38.3], ['fish', 'passive', 23.3, 35.3], ['fish', 'passive', 21, 41],
      ['green', 'hostile', 46, 37], ['green', 'hostile', 49.7, 39.3], ['pale', 'hostile', 52.3, 35.7],
      ['pink', 'passive', 76, 38], ['small', 'passive', 79.3, 40], ['pink', 'passive', 82.7, 36.3], ['player', 'player', 108, 38], ['pink', 'passive', 116, 41.3]];
    for (const [face, kind, gx, gy] of marks) {
      const player = kind === 'player', size = player ? eight * 2 : eight;
      const rim = o.outline === 'texel' ? (player ? 1 : Math.max(1, Math.round(size / 8))) : (o.outline || 0);
      const m = bake(markFaces[face], size, rim, o.outlineColor === 'kind' ? kinds[kind] : (o.outlineColor || 'shade'));
      g.drawImage(m.sprite, Math.round(gx * S - m.w / 2), Math.round(gy * S - m.h / 2));
    }
    return { pixels: eight };
  };

  // ---- Names on the maps: WorldMap.cpp smallLabel and drawMarkers, Minimap.cpp's names, MinimapLayout.h placeLabels ----
  // mapNames(p, x, y, o): a patch of one map at o.guiScale screen pixels per GUI unit, with player heads baked
  //   at screen pixels (MapFaces.h markPixels: 16 px at 1080p, a one-pixel ring), waypoint diamonds and names.
  //   o.map: 'world' (names where smallLabel puts them: no clamping, none left out) | 'minimap' (the patch is
  //   the minimap's lower right corner, o.side GUI units a side; names placed by placeLabels) | 'marker' (the
  //   world view with WaypointMarkers.cpp's marks: the distance under each, the name over it for a mark near
  //   o.crosshair {x, y});
  //   o.width, o.height (GUI units); o.screenPx: the screen's height in pixels; o.terrain: 'bright';
  //   o.marks: [{kind: 'player' | 'waypoint', x, y (GUI units in the patch), name, distant, color, meters}];
  //   o.names: the Player names switch (minimap); o.enlarged: the enlarge key held (minimap: name and distance
  //   for players and waypoints).
  //   o.look: today's when absent. Proposal options: plate (opacity of the dark plate, 0 for none), shadow,
  //   outline (the name drawn in shade a text pixel away on every side, under itself), playerColor (a token
  //   for players' names on both maps), avoid (world map: leave out a name that would overlap one before it),
  //   second (a name with a distance: 'box' two lines on one plate | 'lines' a plate a line | 'inline' one
  //   line), worldDistance (the world map: 'hover' a distance under the name of marks with hovered: true |
  //   'all'), marker: false (the world view keeps today's look).
  L.mapNames = (p, x, y, o = {}) => {
    const S = o.guiScale || 3, W = Math.round(o.width * S), H = Math.round(o.height * S);
    const kind = o.map || 'world', world = kind === 'world', inWorld = kind === 'marker';
    const today = { plate: world ? .5 : 0, shadow: true, outline: false, playerColor: null, avoid: kind === 'minimap', second: 'box', worldDistance: 'none' };
    const look = inWorld && o.look && o.look.marker === false ? today : { ...today, ...(o.look || {}) };
    if (inWorld) { const sky = box(p, x, y, o.width, o.height); sky.className = 'lk-world' + (o.terrain === 'bright' ? ' bright' : ''); }
    const canvas = document.createElement('canvas');
    canvas.width = W; canvas.height = H;
    Object.assign(canvas.style, { position: 'absolute', left: x + 'px', top: y + 'px', width: o.width + 'px', height: o.height + 'px', imageRendering: 'pixelated' });
    p.append(canvas);
    const g = canvas.getContext('2d'), img = g.createImageData(W, H);
    // Ground (placeholder): three screen pixels a block, the minimap's default at 1080p.
    const ground = rgbOf('mapGround'), grass = rgbOf('map.waypoint3'), water = rgbOf('map.waypoint6'), sand = rgbOf('map.waypoint2'), stone = rgbOf('map.waypoint10');
    for (let j = 0; j < H && !inWorld; j++) for (let i = 0; i < W; i++) {
      const wx = Math.floor(i / 3) * 1.3 + (world ? 40 : 150), wz = Math.floor(j / 3) * 1.3 - (world ? 25 : 90);
      const h = field(wx, wz), shade = (field(wx - 1, wz - 1) - h) * 6;
      const land = o.terrain === 'bright' ? (h + Math.sin(wx * .09 + wz * .05) * .25 > .15 ? sand : stone) : null;
      const c = h < -.55 ? water.map((v, k) => v * .45 + ground[k] * .55)
        : land ? land.map((v, k) => v * .8 + ground[k] * .2) : grass.map((v, k) => v * (.38 + h * .12) + ground[k] * (.62 - h * .12));
      const at = (j * W + i) * 4;
      for (let k = 0; k < 3; k++) img.data[at + k] = Math.max(0, Math.min(255, c[k] * (1 - shade)));
      img.data[at + 3] = 255;
    }
    if (!inWorld) g.putImageData(img, 0, 0);
    const side = o.side || 96, mapX = x + o.width - side, mapY = y + o.height - side, marks = o.marks || [];
    const markPx = Math.max(1, Math.round(16 * (o.screenPx || 1080) / 1080)), reach = (markPx / 2 + 1) / S;
    const waypointColor = (m) => L.color('map.waypoint' + Math.max(0, Math.min(11, m.color ?? 6)));
    const rect = (gx, gy, w, h, color) => { g.fillStyle = color; g.fillRect(Math.round(gx * S), Math.round(gy * S), Math.round(w * S), Math.round(h * S)); };
    const diamonds = () => {
      for (const m of marks) if (m.kind === 'waypoint') {
        if (world || inWorld) { // diamond(): rows of whole GUI units, 9 across on the world map and 7 in the world, shade under the color
          const rows = (size) => { const half = Math.floor(size / 2); return Array.from({ length: 2 * half + 1 }, (_, i) => half - Math.abs(i - half)); };
          for (const [size, color] of [[world ? 9 : 7, L.color('shade', .85)], [world ? 7 : 5, waypointColor(m)]])
            rows(size).forEach((r, i, all) => rect(m.x - r - .5, m.y - all.length / 2 + i, 2 * r + 1, 1, color));
        } else { // Minimap.cpp: drawn into the map image, six mockup pixels to a corner
          const r = 6 * side / 216 * S, cx = m.x * S, cy = m.y * S;
          for (const [k, color] of [[1, L.color('shade')], [.72, waypointColor(m)]]) {
            g.beginPath(); g.moveTo(cx, cy - r * k); g.lineTo(cx + r * k, cy); g.lineTo(cx, cy + r * k); g.lineTo(cx - r * k, cy); g.closePath();
            g.fillStyle = color; g.fill();
          }
        }
      }
    };
    const heads = () => {
      const rows = markFaces.player, t = markPx / 8;
      for (const m of marks) if (m.kind === 'player') {
        const x0 = Math.round(m.x * S - markPx / 2), y0 = Math.round(m.y * S - markPx / 2);
        g.globalAlpha = m.distant ? .7 : 1;
        g.fillStyle = L.color('shade', .9); g.fillRect(x0 - 1, y0 - 1, markPx + 2, markPx + 2);
        for (let py = 0; py < markPx; py++) for (let px = 0; px < markPx; px++) {
          g.fillStyle = L.color(markInk[rows[Math.min(7, Math.floor((py + .5) / t))][Math.min(7, Math.floor((px + .5) / t))]]);
          g.fillRect(x0 + px, y0 + py, 1, 1);
        }
        g.globalAlpha = 1;
      }
    };
    // The world map draws the radar under the waypoints; the minimap's waypoints are in its image, under the radar.
    if (world) { heads(); diamonds(); } else { diamonds(); heads(); }
    if (kind === 'minimap') { // drawFrame: a faint light line outside a dark one, here the right and bottom sides
      rect(o.width - 1, 0, 1, o.height, L.color('white', .35)); rect(0, o.height - 1, o.width, 1, L.color('white', .35));
      rect(o.width - 2, 0, 1, o.height - 1, L.color('shade', .9)); rect(0, o.height - 2, o.width - 1, 1, L.color('shade', .9));
    }
    const scale = .75, lineH = 10 * scale, widthOf = (text) => L.textWidth(text) * scale, between = 4 * scale;
    const around = [[-1, 0], [1, 0], [0, -1], [0, 1], [-1, -1], [1, -1], [-1, 1], [1, 1]].map(([dx, dy]) => `${dx}px ${dy}px 0 ${L.color('shade')}`).join(', ');
    // A label's lines as rows of pieces: a name with its distance is two rows, or one with look.second 'inline'.
    const rowsOf = (lines) => (look.second === 'inline' && lines.length > 1 ? [lines] : lines.map((l) => [l]));
    const rowWidth = (row) => row.reduce((a, l) => a + widthOf(l.text), 0) + (row.length - 1) * between;
    const wideOf = (rows) => Math.max(...rows.map(rowWidth));
    const draw = (left, top, wide, rows, pitch = lineH) => {
      const plate = (px, py, w, h) => L.fill(p, Math.round(px) - 2, py - 1, Math.round(w) + 4, h + 2, 'shade', look.plate);
      if (look.plate && look.second !== 'lines') plate(left, top, wide, (rows.length - 1) * pitch + lineH);
      rows.forEach((row, i) => {
        let at = left + (wide - rowWidth(row)) / 2;
        if (look.plate && look.second === 'lines') plate(at, top + i * pitch, rowWidth(row), lineH);
        for (const l of row) {
          const w = widthOf(l.text), e = L.labelScaled(p, at, top + i * pitch, w + 2, l.text, scale, { color: l.color, shadow: look.shadow });
          if (look.outline) e.style.textShadow = around;
          at += w + between;
        }
      });
    };
    const meters = (m) => ({ text: L.t('waypoint.meters', m.meters ?? 0), color: 'dim' });
    const taken = [], free = (b) => !taken.some((t) => b.x < t.x + t.w && t.x < b.x + b.w && b.y < t.y + t.h && t.y < b.y + b.h);
    if (inWorld) {
      // WaypointMarkers.cpp draw: far ones first; the name only near the crosshair (20 by 30 GUI units),
      // the distance always, written "{} m" in every language, lines 8 apart.
      const cross = o.crosshair || { x: o.width / 2, y: o.height / 2 };
      L.crosshair(p, x + cross.x, y + cross.y);
      for (const m of marks.filter((m) => m.kind === 'waypoint').sort((u, v) => (v.meters ?? 0) - (u.meters ?? 0))) {
        const lines = [{ text: (m.meters ?? 0) + ' m', color: 'dim' }];
        if (m.name && Math.abs(m.x - cross.x) < 20 && Math.abs(m.y - cross.y) < 30) lines.unshift({ text: m.name, color: 'text' });
        const rows = rowsOf(lines), wide = wideOf(rows);
        draw(x + m.x - wide / 2, y + m.y + 5, wide, rows, 8);
      }
      return { markPx };
    }
    if (world) {
      // Players' names right after the radar's marks, then the waypoints' (drawNames).
      for (const m of [...marks.filter((m) => m.kind === 'player'), ...marks.filter((m) => m.kind === 'waypoint')]) {
        if (!m.name) continue;
        const player = m.kind === 'player', lines = [{ text: m.name, color: player ? (m.distant ? 'dim' : look.playerColor || 'info') : 'text' }];
        if (look.worldDistance === 'all' || (look.worldDistance === 'hover' && m.hovered)) lines.push(meters(m));
        const rows = rowsOf(lines), w = wideOf(rows), top = y + m.y + (player ? reach + 1 : 6), left = x + m.x - w / 2;
        const b = { x: left, y: top, w, h: rows.length * lineH };
        if (look.avoid && !free(b)) continue;
        taken.push(b);
        draw(left, top, w, rows);
      }
      return { markPx };
    }
    const byDistance = (u, v) => (u.meters ?? 0) - (v.meters ?? 0), asks = [];
    for (const m of marks.filter((m) => m.kind === 'player').sort(byDistance)) {
      if (!m.name || (!o.enlarged && o.names === false)) continue;
      const lines = [{ text: m.name, color: m.distant ? 'dim' : look.playerColor || 'text' }];
      if (o.enlarged) lines.push(meters(m));
      asks.push({ x: x + m.x, y: y + m.y, gap: reach + 2 * side / 216, rows: rowsOf(lines) });
    }
    if (o.enlarged) for (const m of marks.filter((m) => m.kind === 'waypoint').sort(byDistance))
      if (m.name) asks.push({ x: x + m.x, y: y + m.y, gap: 8 * side / 216, rows: rowsOf([{ text: m.name, color: 'text' }, meters(m)]) });
    for (const a of asks) { // placeLabels: under the mark, above where it does not fit, inside the map, none overlapping
      const wide = wideOf(a.rows), h = a.rows.length * lineH;
      const top = a.y + a.gap + h <= mapY + side - 1 ? a.y + a.gap : a.y - a.gap - h;
      const left = Math.min(Math.max(a.x - wide / 2, mapX + 1), Math.max(mapX + 1, mapX + side - wide - 1));
      const b = { x: left, y: top, w: wide, h };
      if (look.avoid && !free(b)) continue;
      taken.push(b);
      draw(left, top, wide, a.rows);
    }
    return { markPx };
  };

  // ---- The minimap's frame: MapImage.h drawFrame and insideShape, Minimap.cpp's stretch and compass letters ----
  // minimapFrame(p, x, y, o): the minimap, o.side GUI units a side at o.guiScale screen pixels per GUI unit:
  //   placeholder terrain in the 256-texel image (o.terrain: 'bright' | 'dark' for unexplored ground), the
  //   player's arrow, the image stretched to the map's size (o.smooth: blended, else each texel a block of
  //   pixels; which the game does is not known), compass letters on the edge (o.compass false for none).
  //   o.round: the round map. o.lines absent: today's frame, in the image (white 35 % over the terrain, then
  //   near black 90 %, each 256 / side texels). Proposal: o.lines [{color, alpha, px}], outermost first, drawn
  //   over the stretched image at whole screen pixels.
  L.minimapFrame = (p, x, y, o = {}) => {
    const side = o.side || 96, S = o.guiScale || 3, n = 256, half = n / 2, round = !!o.round, blocks = o.blocks || 96;
    const inside = (px, py, inset = 0) => { // insideShape
      if (!round) return px >= inset && py >= inset && px < n - inset && py < n - inset;
      const r = n / 2 - inset, dx = px + .5 - n / 2, dy = py + .5 - n / 2;
      return dx * dx + dy * dy <= r * r;
    };
    const image = document.createElement('canvas');
    image.width = image.height = n;
    Object.assign(image.style, { position: 'absolute', left: x + 'px', top: y + 'px', width: side + 'px', height: side + 'px', imageRendering: o.smooth ? 'auto' : 'pixelated' });
    p.append(image);
    const g = image.getContext('2d'), img = g.createImageData(n, n), width = Math.max(1, n / Math.max(16, side));
    const ground = rgbOf('mapGround'), grass = rgbOf('map.waypoint3'), water = rgbOf('map.waypoint6'), sand = rgbOf('map.waypoint2'), stone = rgbOf('map.waypoint10');
    const over = (c, r, gg, b, a) => [c[0] * (1 - a) + r * a, c[1] * (1 - a) + gg * a, c[2] * (1 - a) + b * a];
    for (let j = 0; j < n; j++) for (let i = 0; i < n; i++) {
      if (!inside(i, j)) continue;
      const wx = (i + .5 - half) / n * blocks * 2.2 + 30, wz = (j + .5 - half) / n * blocks * 2.2 - 40;
      const h = field(wx, wz), shade = (field(wx - 1, wz - 1) - h) * 6;
      const land = o.terrain === 'bright' ? (h + Math.sin(wx * .09 + wz * .05) * .25 > .15 ? sand : stone) : null;
      let c = o.terrain === 'dark' ? ground : (h < -.55 ? water.map((v, k) => v * .45 + ground[k] * .55)
        : land ? land.map((v, k) => v * .8 + ground[k] * .2) : grass.map((v, k) => v * (.38 + h * .12) + ground[k] * (.62 - h * .12))).map((v) => v * (1 - shade));
      if (!o.lines) { // drawFrame
        if (!inside(i, j, width)) c = over(c, 255, 255, 255, .35);
        else if (!inside(i, j, 2 * width)) c = over(c, 20, 20, 20, .9);
      }
      const at = (j * n + i) * 4;
      for (let k = 0; k < 3; k++) img.data[at + k] = Math.max(0, Math.min(255, c[k]));
      img.data[at + 3] = 255;
    }
    g.putImageData(img, 0, 0);
    // The player's arrow (MapImage.h arrowShape), in the image as the frame is.
    const marker = n / 216, shape = [[0, -9], [6.5, 7], [0, 3.5], [-6.5, 7]], a = o.angle ?? .5, c0 = Math.cos(a), s0 = Math.sin(a);
    g.beginPath();
    shape.forEach(([px, py], i) => { const X = half + (px * c0 - py * s0) * marker, Y = half + (px * s0 + py * c0) * marker; i ? g.lineTo(X, Y) : g.moveTo(X, Y); });
    g.closePath(); g.lineWidth = 1.5 * marker; g.strokeStyle = L.color('shade'); g.stroke(); g.fillStyle = L.color('white'); g.fill();
    if (o.lines) {
      const R = Math.round(side * S), top = document.createElement('canvas');
      top.width = top.height = R;
      Object.assign(top.style, { position: 'absolute', left: x + 'px', top: y + 'px', width: side + 'px', height: side + 'px', imageRendering: 'pixelated' });
      p.append(top);
      const t = top.getContext('2d');
      let inset = 0;
      for (const line of o.lines) {
        const px = Math.max(1, Math.round(line.px));
        t.fillStyle = L.color(line.color, line.alpha ?? 1);
        if (!round) {
          t.fillRect(inset, inset, R - 2 * inset, px); t.fillRect(inset, R - inset - px, R - 2 * inset, px);
          t.fillRect(inset, inset + px, px, R - 2 * inset - 2 * px); t.fillRect(R - inset - px, inset + px, px, R - 2 * inset - 2 * px);
        } else for (let j = 0; j < R; j++) for (let i = 0; i < R; i++) {
          const d = Math.hypot(i + .5 - R / 2, j + .5 - R / 2);
          if (d <= R / 2 - inset && d > R / 2 - inset - px) t.fillRect(i, j, 1, 1);
        }
        inset += px;
      }
    }
    if (o.compass !== false) [['N', .5, 0], ['E', 1, .5], ['S', .5, 1], ['W', 0, .5]].forEach(([letter, fx, fy]) =>
      L.labelScaled(p, x + fx * side - 10, y + fy * side - 4.5, 20, letter, 1, { align: 'center' }));
    return { side };
  };

  // ---- The panel layout editor over an item screen: BandLayout.h (regionsAround, place, backdropAlpha), BandPages.cpp
  //      ground, BandEditorDraw.cpp draw, HudEditorLayout.h dashedFrame. The game's slots and the panels' contents
  //      (item cells, headings, tabs) are left out: a panel is its ground and, while arranging, its outline. ----
  // dashedFrame(p, x, y, w, h, color, alpha): one-unit dashes, 3 on and 2 off, along the four edges.
  L.dashedFrame = (p, x, y, w, h, color, alpha = 1, on = 3, off = 2) => {
    const c = L.color(color, alpha);
    const edge = (ex, ey, ew, eh, across) => {
      const e = box(p, ex, ey, ew, eh);
      e.style.background = `repeating-linear-gradient(${across ? '90deg' : '180deg'}, ${c} 0 ${on}px, transparent ${on}px ${on + off}px)`;
    };
    edge(x, y, w, 1, true); edge(x, y + h - 1, w, 1, true); edge(x, y, 1, h, false); edge(x + w - 1, y, 1, h, false);
  };
  // bandEditor(stage, {window, windowHeight, backdrop, editing, look, onSlide}) -> {panel, window, placed, track}
  //   window: the game window's width (the inventory's 176; 326 with its recipe book open, RecipeView.h
  //   planWindowWidth); backdrop: the panels' background opacity in percent; editing: false draws the item
  //   screen without the editor. The editor's own panel holds the panels' background opacity, its name over
  //   the slider (BandEditor.h ownPanel, L-470), and its hint and the tray's line wrap where the window is
  //   narrow (L-478); onSlide(percent) makes its track clickable. For the record
  //   of that choice: look: false (the editor before it), {name, layout: 'line'} (the one-line proposal).
  //   out: pages taken out of the layout (the tray's chips), off: pages whose feature is off (no panel; named
  //   on a line under the tray with a button to the settings, BandEditor.h offPages, L-479); dragging: a page
  //   being carried over the tray. before: {hint, tray, pageOff}, the words of the panel before L-479, draws
  //   that one for the record: the off pages as dimmed chips in the tray, no line under it.
  //   groupGap: how much further apart the own panel's four groups stand than the lines within one
  //   (BandEditor.h groupGap, 4; 0 draws the panel before L-479's gaps, for the record).
  //   read: a change to the own panel that was shown and not taken (L-479), each field one change: {rules:
  //   lines above the opacity and the buttons, emptyLine: the tray without chips is its line only, align:
  //   'left' for the title and the hint, ink: the token of the hint and the tray's line instead of faint}.
  //   textScale: how much wider the game's font is than the stage's for this language (Japanese about 1.2,
  //   by a game screenshot of 2026-12-10), for where the panel's lines wrap and how wide its chips are.
  L.bandEditor = (stage, o = {}) => {
    const SW = stage.size.width, SH = stage.size.height;
    const ww = o.window || 176, wh = o.windowHeight || 166, backdrop = Math.min(100, Math.max(0, o.backdrop ?? 50));
    const editing = o.editing ?? true;
    const g = L.group(stage);
    const win = { x: Math.floor((SW - ww) / 2), y: Math.floor((SH - wh) / 2), w: ww, h: wh };
    // The centre keeps the recipe view's two columns free (RecipeViewLayout::width 236), so the panels never move.
    const viewLeft = (SW - 236) / 2, coverLeft = Math.min(win.x, viewLeft), right = Math.max(win.x + ww, viewLeft + 236);
    const gap = 4, lowest = SH - 30; // RecipeView.h hintY - 1 (330 of 360, as tests/RecipeIndexTests.cpp has it)
    const regions = {
      left: { x: 0, y: 0, w: Math.max(0, coverLeft - gap), h: SH },
      right: { x: right + gap, y: 0, w: Math.max(0, SW - right - gap), h: SH },
      top: { x: coverLeft, y: 0, w: right - coverLeft, h: Math.max(0, win.y - 2) },
      bottom: { x: coverLeft, y: win.y + wh + 2, w: right - coverLeft, h: Math.max(0, lowest - win.y - wh - 2) },
    };
    // BandLayout.h defaultLayout: favorites over the plan on the left, the item list on the right. A page taken
    // out or whose feature is off has no panel, and its share goes to the others of its region (place()).
    const PAGES = ['items', 'favorites', 'plan'], outPages = o.out || [], off = o.off || [];
    const placed = [];
    for (const [name, pages] of [['left', ['favorites', 'plan']], ['right', ['items']]]) {
      const shown = pages.filter((page) => !outPages.includes(page) && !off.includes(page)), r = regions[name];
      const each = Math.floor(r.h / (shown.length || 1));
      shown.forEach((page, i) => placed.push({ page, region: name, first: i === 0,
        box: { ...r, y: r.y + i * each, h: i + 1 === shown.length ? r.h - i * each : each } }));
    }
    L.gameWindow(g, win.x, win.y, win.w, win.h);
    for (const { box: b, first } of placed) { // BandPages.cpp ground
      L.fill(g, b.x, b.y, b.w, b.h, 'panel', backdrop / 100);
      if (!first) L.fill(g, b.x + 3, b.y, b.w - 6, 1, 'white', .2 * Math.min(1, backdrop / 100 * 2));
    }
    const out = { window: win, placed, regions, panel: null, track: null };
    if (!editing) return out;
    L.fill(g, win.x, win.y, win.w, win.h, 'shade', .45);
    for (const name of ['left', 'right', 'top', 'bottom']) { // a region no panel shows in, which can take one
      const r = regions[name], across = name === 'top' || name === 'bottom';
      if (placed.some((q) => q.region === name)) continue;
      if (across ? r.w < 2 * 18 + 4 || r.h < 14 + 18 + 3 : r.h < 14 + 18 + 3 || r.w < 18 + 4) continue;
      L.dashedFrame(g, r.x + 1, r.y + 1, r.w - 2, r.h - 2, 'white', .3);
      L.label(g, r.x, r.y + r.h / 2 - 4, r.w, L.t('band.empty'), { color: 'faint', align: 'center' });
    }
    for (const { page, box: b } of placed) {
      if (page !== o.dragging) { L.dashedFrame(g, b.x, b.y, b.w, b.h, 'white', .55); continue; }
      L.frame(g, b.x, b.y, b.w, b.h, 'accent');
      L.frame(g, b.x + 1, b.y + 1, b.w - 2, b.h - 2, 'accent');
    }
    placed.forEach((q, i) => { // the line between two panels of a region, which sizes them
      const next = placed[i + 1];
      if (!o.dragging && next && next.region === q.region) L.fill(g, q.box.x + 2, next.box.y - 1, q.box.w - 4, 3, 'white', .35);
    });
    // The editor's own panel over the game's window.
    const look = o.look === false ? null : o.look || {}, stacked = look && look.layout !== 'line', extra = look ? (stacked ? 24 : 14) : 0;
    const pattern = L.t('band.backdrop'), ownName = pattern.slice(0, pattern.lastIndexOf(': ', pattern.indexOf('{')));
    const w = Math.min(win.w - 8, 230), x = win.x + (win.w - w) / 2;
    // Today's editor wraps its two lines; the records of the looks before it keep them on one, cut as they were.
    const old = o.before || null, today = !!look && stacked && !look.name, tidy = today && !old, pageName = (page) => L.t('band.page.' + page);
    const offName = (page) => L.pick(old.pageOff).replace('{}', pageName(page));
    const textScale = o.textScale || 1;
    // The tray's chips: the pages taken out, which a drag puts back. Before L-479 the placed pages that are off
    // stood there too, dimmed, and a page that is off was named so.
    const chips = PAGES.filter((page) => outPages.includes(page))
      .map((page) => ({ text: off.includes(page) && old ? offName(page) : pageName(page), fixed: false }));
    if (old)
      for (const page of PAGES) if (off.includes(page) && !outPages.includes(page)) chips.push({ text: offName(page), fixed: true });
    let chipRows = 1, at = 0;
    for (const chip of chips) { // chipRows: a chip that does not fit beside the last starts the next row
      chip.w = Math.ceil(L.textWidth(chip.text) * textScale) + 10;
      if (at > 0 && at + chip.w > w - 16) { at = 0; chipRows++; }
      chip.x = at; chip.row = chipRows - 1; at += chip.w + 3;
    }
    const hintText = old ? L.pick(old.hint) : L.t('band.hint');
    const trayText = old ? L.pick(old.tray) : L.t(o.dragging ? 'band.trayDrop' : 'band.tray');
    const wraps = today;
    const hint = wraps ? L.wrap(hintText, (w - 6) / textScale) : [hintText], trayLine = wraps ? L.wrap(trayText, (w - 16) / textScale) : [trayText];
    // The line that names the pages that are off, its button at the right end (ownPanel's `off`).
    const linkText = L.t('band.offSettings'), linkW = L.textWidth(linkText) + 10;
    const offText = tidy && off.length ? L.wrap(L.t('band.off', off.map(pageName).join(L.t('band.offJoin'))), (w - 10 - linkW - 4) / textScale, 2) : [];
    const offLine = offText.length ? 14 + (offText.length - 1) * 10 : 0;
    const hintMore = (hint.length - 1) * 10, trayMore = (trayLine.length - 1) * 10, chipMore = (chipRows - 1) * 13;
    // The gaps between the groups are today's panel's; the records of the looks before it have none. `read`
    // holds a change that was not taken; without one every number below is the built panel's.
    const read = o.read || {}, apart = tidy ? o.groupGap ?? 4 : 0, ruled = read.rules ? 3 : 0, ink = read.ink || 'faint';
    const trayShort = read.emptyLine && !chips.length ? 13 : 0;
    const lookDown = apart - trayShort + apart + ruled, buttonsDown = lookDown + apart + ruled;
    const more = hintMore + trayMore + chipMore + offLine, h = 74 + extra + more + buttonsDown;
    const y = Math.max(win.y + 2, Math.min(win.y + Math.min(30, win.h / 4), win.y + win.h - h - 2));
    const trayY = y + 25 + hintMore + apart, trayH = 26 + trayMore + chipMore - trayShort;
    L.panel(g, x, y, w, h, { floating: true, frame: true });
    const headAlign = read.align === 'left' ? 'left' : 'center', headX = read.align === 'left' ? x + 5 : x;
    L.label(g, headX, y + 4, read.align === 'left' ? w - 10 : w, L.t('band.layoutLink'), { align: headAlign });
    hint.forEach((line, i) => L.label(g, read.align === 'left' ? x + 5 : x + 3, y + 14 + i * 10, read.align === 'left' ? w - 10 : w - 6, line, { color: ink, align: headAlign }));
    L.frame(g, x + 5, trayY, w - 10, trayH, o.dragging ? 'warning' : 'white', o.dragging ? 1 : .2);
    trayLine.forEach((line, i) => L.label(g, x + 8, trayY + 2 + i * 10, w - 16, line, { color: ink }));
    for (const chip of chips) L.button(g, x + 8 + chip.x, trayY + 13 + trayMore + chip.row * 13, chip.w, 11, chip.text, { disabled: chip.fixed });
    if (offLine) {
      const oy = trayY + trayH + 3;
      offText.forEach((line, i) => L.label(g, x + 5, oy + 2 + i * 10, w - 10 - linkW - 4, line, { color: 'dim' }));
      L.button(g, x + w - 5 - linkW, oy, linkW, 12, linkText);
    }
    if (o.dragging) { // what is dragged follows the pointer, here over the tray
      const text = pageName(o.dragging), tw = L.textWidth(text) + 8, px = x + w / 2 - 24, py = trayY + 4;
      L.fill(g, px + 6, py + 6, tw, 11, 'accentDeep', .95);
      L.label(g, px + 10, py + 7, tw - 8, text);
    }
    if (look) { // a settings row's slider with its value (SettingsTable::sliderValueFor), in the panel's width
      const name = look.name ? L.pick(look.name) : ownName, value = backdrop + '%', vw = L.textWidth('100%') + 2, inner = w - 10, ly = y + 55 + more + lookDown;
      if (ruled) L.rule(g, x + 5, ly - 3, w - 10);
      const nameW = stacked ? inner : Math.min(L.textWidth(name) + 1, inner - 4 - T.sliderTrackMin - 4 - vw);
      const sx = stacked ? x + 5 : x + 5 + nameW + 4, sy = stacked ? ly + 11 : ly, sw = x + w - 5 - vw - 4 - sx;
      L.label(g, x + 5, ly + 1, nameW, name);
      L.slider(g, sx, sy, sw, backdrop / 100);
      L.label(g, x + w - 5 - vw, sy + 1, vw, value, { align: 'right' });
      out.track = { x: sx, y: sy, w: sw, nameFits: L.textWidth(name) <= nameW };
      if (o.onSlide) {
        const hot = box(g, sx, sy, sw, W.sliderKnobHeight);
        hot.className = 'lk-hot';
        hot.addEventListener('click', (event) => {
          const at = (L.pointer(stage, event).x - sx - W.sliderKnobWidth / 2) / (sw - W.sliderKnobWidth);
          o.onSlide(Math.min(100, Math.max(0, Math.round(at * 20) * 5)));
        });
      }
    }
    const reset = L.t('hudEditor.resetAll'), done = L.t('hudEditor.done');
    const resetW = Math.max(L.textWidth(reset), L.textWidth(L.t('confirm.resetLayout'))) + 10, doneW = L.textWidth(done) + 10;
    const bx = x + (w - resetW - 4 - doneW) / 2, by = y + 57 + extra + more + buttonsDown;
    if (ruled) L.rule(g, x + 5, by - 4, w - 10);
    L.button(g, bx, by, resetW, 12, reset, { kind: 'danger' });
    L.button(g, bx + resetW + 4, by, doneW, 12, done, { kind: 'primary' });
    out.panel = { x, y, w, h, wrapped: hint.length > 1 || trayLine.length > 1 };
    return out;
  };
  // ---- Waypoints: WaypointDiamondDraw.h, WaypointsView.cpp, WaypointPromptLayout.h, WorldMap.cpp drawPanel ----
  // A press area over what is drawn (a mockup that can be tried); nothing without `press`.
  L.hot = (p, x, y, w, h, press) => {
    if (!press) return;
    const e = box(p, x, y, w, h);
    e.className = 'lk-hot';
    e.setAttribute('role', 'button');
    e.addEventListener('click', (event) => { event.stopPropagation(); press(); });
  };
  // waypointMark(p, cx, cy, w, {size, edged, alpha, shared}): the diamond (hollow: temporary) or a death's cross.
  //   shared (a proposal, L-502), for a w.shared mark, today's mark and: 'line' a thin line under it | 'halo' a larger
  //   faint one behind it, same middle | 'ring' a thin outline around it with a gap | 'big' a larger faint one behind it,
  //   up and to the right | absent: nothing more. All in the mark's color.
  //   'fade', 'fadeShort', 'fadeWide': rings one unit wide around the mark's own outline (a cross too), strong beside the
  //   black edge and weaker outwards; such a mark always has the edge, or the rings would run into it.
  L.sharedFades = { fade: [.7, .4, .18], fadeShort: [.75, .35], fadeWide: [.8, .55, .32, .14] };
  L.waypointMark = (p, cx, cy, w, { size = 7, edged = true, alpha = 1, shared = null } = {}) => {
    const color = 'map.waypoint' + w.color, look = w.shared ? shared : null, fades = L.sharedFades[look];
    if (fades) edged = true;
    const colored = edged ? size - 2 : size;
    const rows = (x, n, c, a) => {
      const half = Math.floor(n / 2);
      for (let r = -half; r <= half; r++) { const k = half - Math.abs(r); L.fill(p, x - k - .5, cy - .5 + r, 2 * k + 1, 1, c, a); }
    };
    const cross = (x, n, c, a) => { for (let i = -2; i <= 2; i++) for (const s of [1, -1]) L.fill(p, x + i - n / 2, cy + s * i - n / 2, n, n, c, a); };
    if (look === 'line') L.fill(p, cx - size / 2 + .5, cy + Math.floor(size / 2) + (edged ? 1.5 : 2), size - 1, .75, color, alpha);
    if (fades) {
      const cells = new Set(), reach = Math.floor(size / 2), key = (x, y) => x + ',' + y;
      if (w.death) for (let i = -2; i <= 2; i++) for (const k of [1, -1]) for (let x = -1; x <= 1; x++) for (let y = -1; y <= 1; y++) cells.add(key(i + x, k * i + y));
      else for (let y = -reach; y <= reach; y++) for (let x = Math.abs(y) - reach; x <= reach - Math.abs(y); x++) cells.add(key(x, y));
      let front = [...cells];
      for (const a of fades) {
        const next = [];
        for (const at of front) {
          const [x, y] = at.split(',').map(Number);
          for (const [dx, dy] of [[1, 0], [-1, 0], [0, 1], [0, -1]]) {
            const to = key(x + dx, y + dy);
            if (cells.has(to)) continue;
            cells.add(to); next.push(to);
            L.fill(p, cx + x + dx - .5, cy + y + dy - .5, 1, 1, color, a * alpha);
          }
        }
        front = next;
      }
    }
    if (look === 'halo') rows(cx, size + 6, color, .38 * alpha);
    if (look === 'big') { const x = cx + 3, y = cy; cy -= 2; rows(x, size + 4, color, .45 * alpha); cy = y; }
    if (look === 'ring') {
      const half = Math.floor(size / 2) + 2;
      for (let d = -half; d <= half; d++) for (const side of d === -half || d === half ? [0] : [-1, 1])
        L.fill(p, cx + side * (half - Math.abs(d)) - .5, cy + d - .5, 1, 1, color, alpha);
    }
    if (w.death) { if (edged) cross(cx, 3, 'shade', .85 * alpha); cross(cx, 1, color, alpha); return; }
    if (edged) rows(cx, size, 'shade', .85 * alpha);
    rows(cx, colored, color, alpha);
    if (w.temporary) rows(cx, Math.max(1, Math.floor(colored / 2)) | 1, 'shade', .85 * alpha);
  };
  // drawFootprintGlyph and shapeIcon: a placement's and a shape's symbol in a list.
  // area.shared (a proposal, L-506): the shared waypoints' fading glow around it, two rings in a list.
  const areaGlow = (p, x, y, w, h, color, fades, alpha) =>
    fades.forEach((a, i) => L.frame(p, x - i - 1, y - i - 1, w + 2 * i + 2, h + 2 * i + 2, color, a * alpha));
  L.areaGlyph = (p, x, cy, area, alpha = 1) => {
    const color = area.kind === 'schematic' ? 'map.waypoint5' : 'shapeYellow';
    if (area.shared) {
      areaGlow(p, x - 1, cy - 4, 9, 8, color, [.6, .25], alpha);
      L.frame(p, x - 1, cy - 4, 9, 8, 'shade', .85 * alpha);
    }
    if (area.kind === 'schematic') {
      L.fill(p, x, cy - 3, 7, 6, color, .16 * alpha);
      for (const dx of [-1, 6]) for (const dy of [-4, 2]) L.fill(p, x + dx, cy + dy, 2, 2, color, alpha);
    }
    L.frame(p, x, cy - 3, 7, 6, color, alpha);
  };
  const waypointDistance = (w, at) => Math.round(Math.hypot(w.x - at.x, w.y - at.y, w.z - at.z));
  // waypointsScreen(stage, {list, selected, at, dimension, dimensionName(d), press...}): the undocked Waypoints screen.
  //   list: [{name, color, x, y, z, dimension, visible, temporary, death}] in list order; selected: one of them.
  //   Proposals (L-502): look, marks' `shared`; filter: {text, step(d)}, a stepper right of "+ Add here"; groups instead
  //   of list: [{heading, count, open, press, on, toggle, items, aside(m)}], rows under the headings of the world
  //   map's All list (chevron, name, count), with a switch where `on` is given; headStyle 'section': as the settings
  //   table's group headings (accent text over a line), 'white': the same in white; shareRow(m): {text, on, disabled, press},
  //   a switch row under Show; switches: [{text, on, toggle}] right of "+ Add here"; aside: no switch, a faint text;
  //   notes(w): lines under the distance; hides: field ids left out; action(w): {text, disabled, press}, a button left
  //   of Delete (where Shapes has Duplicate); remove(w): {text, armed, press}; detail(g, geo): draws the pane instead.
  L.waypointsScreen = (stage, o = {}) => {
    const list = o.list || [], at = o.at || { x: 0, y: 64, z: 0 }, here = o.dimension ?? 0, press = o.press || {};
    const g = L.group(stage, Math.round((stage.size.width - T.width) / 2), Math.round((stage.size.height - T.height) / 2));
    const w = T.width, h = T.height, footerTop = h - T.footerHeight, pad = SL.pad;
    L.panel(g, 0, 0, w, h, { frame: true });
    L.label(g, T.pad, 6, 80, 'Lamium');
    L.button(g, T.closeX, 4, T.closeWidth, 12, L.t('closeButton'));
    L.rule(g, 0, T.headerHeight - 1, w);
    sidebar(g, 'nav.waypoints', footerTop);
    const tableLeft = T.sidebarWidth, tableWidth = w - tableLeft, detailWidth = Math.min(280, Math.max(190, tableWidth * .5));
    const listLeft = tableLeft, listWidth = tableWidth - detailWidth, detailLeft = listLeft + listWidth, bodyTop = T.headerHeight;
    const closeX = w - pad - SL.closeWidth, dockX = closeX - 4 - SL.dockWidth, keysX = dockX - 4 - SL.keysWidth, drawAllX = keysX - 4 - SL.drawAllWidth;
    L.label(g, drawAllX, 6, SL.drawAllWidth - W.switchWidth - 4, L.t('feature.waypoints'), { color: 'dim', align: 'right' });
    L.switch(g, drawAllX + SL.drawAllWidth - W.switchWidth, 6, true);
    L.label(g, keysX, 6, SL.keysWidth, L.t('shape.keys'), { color: 'accent', align: 'center' });
    L.fill(g, keysX + 6, 15, SL.keysWidth - 12, 1, 'accent', .5);
    L.button(g, dockX, 4, SL.dockWidth, 12, L.t('shape.dock'));
    // List pane.
    const newWidth = 86, theadTop = bodyTop + SL.toolbarHeight, rowsTop = theadTop + SL.theadHeight;
    L.button(g, listLeft + pad, bodyTop + 2, newWidth, 12, L.t('waypoint.addHere'), { kind: 'primary' });
    L.hot(g, listLeft + pad, bodyTop + 2, newWidth, 12, press.add);
    if (o.switches) {
      let sx = listLeft + listWidth - pad;
      for (const t of o.switches.slice().reverse()) {
        const tw = L.textWidth(t.text);
        sx -= W.switchWidth;
        L.switch(g, sx, bodyTop + 4, t.on);
        L.label(g, sx - 4 - tw, bodyTop + 4, tw + 1, t.text, { color: 'dim' });
        L.hot(g, sx - 6 - tw, bodyTop + 2, tw + 8 + W.switchWidth, 12, t.toggle);
        sx -= tw + 12;
      }
    }
    if (o.filter) {
      const fx = listLeft + listWidth - pad - 96;
      L.stepper(g, fx, bodyTop + 2, 96, 12, o.filter.text);
      L.hot(g, fx, bodyTop + 2, 48, 12, () => o.filter.step(-1));
      L.hot(g, fx + 48, bodyTop + 2, 48, 12, () => o.filter.step(1));
    }
    L.fill(g, listLeft, theadTop - 1, listWidth, 1, 'white', .14);
    // ListColumns.h listColumns with drawListHeadings.
    const c = { markX: listLeft + pad, nameX: listLeft + pad + 14, shownX: listLeft + listWidth - pad - W.switchWidth - 2 };
    let end = c.shownX - 4;
    c.distanceX = end - 48; end = c.distanceX - 4;
    const shownText = L.t('shape.columnShown'), shownW = Math.max(W.switchWidth + 12, L.textWidth(shownText));
    const shownHead = Math.min(c.shownX + W.switchWidth / 2 - shownW / 2, listLeft + listWidth - 2 - shownW), limit = shownHead - 4;
    L.label(g, c.nameX, theadTop + 2, end - c.nameX, L.t('shape.columnName'), { color: 'faint' });
    L.label(g, c.distanceX, theadTop + 2, Math.min(48, limit - c.distanceX), L.t('waypoint.columnDistance'), { color: 'faint', align: 'right' });
    L.label(g, shownHead, theadTop + 2, shownW, shownText, { color: 'faint', align: 'center' });
    L.fill(g, listLeft, rowsTop - 1, listWidth, 1, 'white', .14);
    const rowH = SL.rowHeight, away = (m) => (m.dimension !== here ? o.dimensionName(m.dimension) : L.t('waypoint.meters', waypointDistance(m, at)));
    const groups = o.groups || [{ items: list, open: true }];
    if (!groups.some((k) => k.heading || k.items.length)) L.label(g, listLeft + pad, rowsTop + 3, listWidth - 2 * pad, L.t('waypoint.empty'), { color: 'faint' });
    let line = 0;
    for (const k of groups) {
      if (k.heading) {
        const y = rowsTop + line++ * rowH, off = k.on === false, white = o.headStyle === 'white', section = o.headStyle === 'section';
        if (section || white) L.fill(g, listLeft + 1, y + rowH - 1, listWidth - 2, 1, white ? 'white' : 'accent', white ? .14 : .3);
        else L.fill(g, listLeft + 1, y, listWidth - 2, rowH, 'white', .05);
        L.chevron(g, c.markX + 1, y + 5, k.open, off ? 'faint' : 'dim');
        L.label(g, c.markX + 10, y + 3, 180, k.heading, { color: off ? 'faint' : section ? 'accent' : 'text' });
        L.label(g, c.markX + 14 + L.textWidth(k.heading), y + 3, 30, String(k.count), { color: 'faint' });
        L.hot(g, listLeft + 1, y, c.shownX - listLeft - 3, rowH, k.press);
        if (k.on !== undefined && !o.switches) {
          L.switch(g, c.shownX, y + (rowH - W.switchHeight) / 2, k.on);
          L.hot(g, c.shownX - 2, y, W.switchWidth + 6, rowH, k.toggle);
        }
        if (!k.open) continue;
      }
      const step = k.heading ? 4 : 0; // the world map's allRowIndent
      for (const m of k.items) {
        const y = rowsTop + line * rowH, near = m.dimension === here, dim = k.on === false || !!k.aside;
        if (line++ % 2) L.fill(g, listLeft + 1, y, listWidth - 2, rowH, 'white', .025);
        L.rowBackground(g, listLeft + 1, y, listWidth - 2, rowH, m === o.selected, false);
        L.waypointMark(g, c.markX + 4 + step, y + rowH / 2, m, { edged: false, alpha: m.visible && near && !dim ? 1 : .35, shared: o.look });
        L.label(g, c.nameX + step, y + 3, end - c.nameX - step, L.pick(m.name), { color: near && !dim ? 'text' : 'faint' });
        if (k.aside) {
          L.label(g, c.distanceX - 30, y + 3, listLeft + listWidth - pad - 2 - c.distanceX + 30, k.aside(m), { color: 'faint', align: 'right' });
          L.hot(g, listLeft + 1, y, listWidth - 2, rowH, press.row && (() => press.row(m)));
          continue;
        }
        L.label(g, c.distanceX, y + 3, 48, away(m), { color: 'dim', align: 'right' });
        L.switch(g, c.shownX, y + (rowH - W.switchHeight) / 2, m.visible);
        L.hot(g, listLeft + 1, y, c.shownX - listLeft - 3, rowH, press.row && (() => press.row(m)));
        L.hot(g, c.shownX - 2, y, W.switchWidth + 6, rowH, press.shown && (() => press.shown(m)));
      }
    }
    L.fill(g, detailLeft - 1, bodyTop, 1, footerTop - bodyTop, 'white', .14);
    // Editor pane.
    const dx = detailLeft + pad, dw = detailWidth - 2 * pad, nameY = bodyTop + 4, previewY = nameY + rowH + 4, size = SL.previewSize;
    const fieldsTop = previewY + size + 4, actionsY = footerTop - SL.actionsHeight - 2, stepW = Math.min(118, detailWidth - 2 * pad - 70), stepX = detailLeft + detailWidth - pad - stepW;
    const deleteX = detailLeft + detailWidth - pad - SL.deleteWidth, m = o.selected;
    const head = (mark, lines, name = L.pick(mark.name)) => {
      L.field(g, dx, nameY, dw, rowH - 1);
      L.waypointMark(g, dx + 7, nameY + 6.5, mark, { edged: false, shared: o.look });
      L.label(g, dx + 17, nameY + 2, dw - 20, name);
      L.fill(g, dx, previewY, size, size, 'shade', .35);
      L.frame(g, dx, previewY, size, size, 'white', .14);
      const big = box(g, dx + size / 2, previewY + size / 2, 0, 0); // the row's mark, about four times as large
      big.style.transform = 'scale(3.6)';
      L.waypointMark(big, 0, 0, mark, { edged: true, shared: o.look });
      const ix = dx + size + 8, iw = dw - size - 8;
      L.label(g, ix, previewY + 1, iw, `${mark.x}, ${mark.y}, ${mark.z}`);
      L.label(g, ix, previewY + 12, iw, o.dimensionName(mark.dimension), { color: 'dim' });
      if (mark.dimension === here) L.label(g, ix, previewY + 23, iw, L.t('waypoint.distance', waypointDistance(mark, at)), { color: 'dim' });
      lines.forEach((t, i) => L.label(g, ix, previewY + 36 + i * 11, iw, t.text ?? t, { color: t.color || 'faint' }));
    };
    const geo = { dx, dw, fieldsTop, actionsY, deleteX, stepX, stepW, rowH, head };
    if (o.detail) o.detail(g, geo);
    else if (!m) L.wrap(L.t('waypoint.selectHint'), dw, 3).forEach((t, i) => L.label(g, dx, bodyTop + 6 + i * 10, dw, t, { color: 'faint' }));
    else {
      head(m, o.notes ? o.notes(m) : m.temporary ? L.wrap(L.t('waypoint.temporaryNote'), dw - size - 8, 2) : []);
      const shareRow = o.shareRow && o.shareRow(m);
      const rows = ['x', 'y', 'z', 'move', 'shown', ...(shareRow ? ['share'] : []), 'temporary', 'color'].filter((id) => !(o.hides || []).includes(id));
      rows.forEach((id, i) => {
        const y = fieldsTop + i * rowH, name = { move: 'waypoint.moveHere', shown: 'waypoint.shown', temporary: 'waypoint.temporary', color: 'waypoint.color' }[id];
        L.label(g, dx, y + 3, stepX - dx - 4, id === 'share' ? shareRow.text : name ? L.t(name) : id.toUpperCase(), { color: id === 'share' && shareRow.disabled ? 'faint' : 'dim' });
        if (id === 'share') {
          const faded = shareRow.disabled ? L.group(g) : g;
          if (shareRow.disabled) faded.style.opacity = .45;
          L.switch(faded, stepX + stepW - W.switchWidth, y + (rowH - W.switchHeight) / 2, shareRow.on);
          if (!shareRow.disabled) L.hot(g, dx, y, dw, rowH, shareRow.press);
          return;
        }
        if (id === 'move') L.button(g, stepX, y + 1, stepW, rowH - 2, L.t(name));
        else if (id === 'shown' || id === 'temporary') {
          L.switch(g, stepX + stepW - W.switchWidth, y + (rowH - W.switchHeight) / 2, id === 'shown' ? m.visible : !!m.temporary);
          L.hot(g, dx, y, dw, rowH, press[id] && (() => press[id](m)));
        } else if (id === 'color') {
          const sw = Math.min(11, Math.max(6, (stepW - 22) / 12)), top = y + (rowH - sw) / 2;
          for (let k = 0; k < 12; k++) {
            const sx = stepX + k * (sw + 2);
            if (k === m.color) L.frame(g, sx - 2, top - 2, sw + 4, sw + 4, 'white');
            L.fill(g, sx, top, sw, sw, 'map.waypoint' + k);
            L.frame(g, sx, top, sw, sw, 'shade', .6);
            L.hot(g, sx - 1, y, sw + 2, rowH, press.color && (() => press.color(m, k)));
          }
        } else L.stepper(g, stepX, y + 1, stepW, rowH - 2, String(m[id]), { numeric: true });
      });
      const action = o.action && o.action(m);
      if (action) {
        const aw = Math.min(detailWidth - 2 * pad - SL.deleteWidth - 4, Math.max(SL.actionWidth, L.textWidth(action.text) + 12));
        L.button(g, dx, actionsY + 2, aw, 12, action.text, { disabled: action.disabled });
        if (!action.disabled) L.hot(g, dx, actionsY + 2, aw, 12, action.press);
      }
      const gone = o.remove ? o.remove(m) : { text: L.t('shape.delete') };
      L.button(g, deleteX, actionsY + 2, SL.deleteWidth, 12, gone.text, { kind: gone.armed ? 'armed' : 'danger' });
      L.hot(g, deleteX, actionsY + 2, SL.deleteWidth, 12, gone.press);
    }
    L.fill(g, detailLeft, actionsY - 2, detailWidth, 1, 'white', .14);
    L.rule(g, 0, footerTop, w);
    const text = o.footer ?? (!m ? L.t('waypoint.selectHint') : `${L.pick(m.name)}: ` + L.t(m.dimension !== here ? 'waypoint.elsewhere' : m.visible ? 'waypoint.shownState' : 'waypoint.hiddenState'));
    L.wrap(text, w - 2 * T.pad, 2).forEach((t, i) => L.label(g, T.pad, footerTop + 3 + i * 12, w - 2 * T.pad, t));
    L.label(g, T.pad, footerTop + 30, w - 2 * T.pad, L.t('waypoint.screenHint'), { color: 'faint' });
    return geo;
  };
  // ---- Shapes: ShapeEditor.h, ShapesLayout.h, ShapesView.cpp drawShapesBody ----
  // ShapeEditor.h typeGlyphs, 5 x 5 in `types` order: circle, cylinder, sphere, box, cone, frustum, pyramid, ellipsoid,
  // dome, plane. shared (a proposal, L-507): the shared waypoints' black edge and fading glow around its outline.
  const shapeGlyphs = ['.###.#...##...##...#.###.', '.###.######...##...#.###.', '.###.#...#######...#.###.', '######...##...##...######', '..#...#.#..#.#.#...######',
    '.###..#.#.#...##...######', '..#...###..###.##########', '......###.#...#.###......', '...........###.##########', '######.#.#######.#.######'];
  const shapeColors = ['shapeCyan', 'shapeYellow', 'shapePink', 'shapeWhite'], shapeNames = ['circle', 'cylinder', 'sphere', 'box', 'cone', 'frustum', 'pyramid', 'ellipsoid', 'dome', 'plane'];
  L.shapeGlyph = (p, x, y, m, { alpha = 1, fades = [.6, .25] } = {}) => { // drawTypeIcon, 10 x 10
    const color = shapeColors[m.color], glyph = shapeGlyphs[m.type], on = (u, v) => u >= 0 && v >= 0 && u < 5 && v < 5 && glyph[v * 5 + u] === '#';
    if (m.shared) {
      // Rings one unit wide outside the glyph; what it encloses stays empty.
      const reach = fades.length + 1, from = -reach - 1, to = 10 + reach, key = (a, b) => a + ',' + b, solid = (a, b) => on(Math.floor(a / 2), Math.floor(b / 2));
      const outside = new Set([key(from, from)]), walk = [[from, from]], sides = [[1, 0], [-1, 0], [0, 1], [0, -1]];
      for (let at = walk.pop(); at; at = walk.pop()) for (const [dx, dy] of sides) {
        const a = at[0] + dx, b = at[1] + dy;
        if (a < from || b < from || a > to || b > to || solid(a, b) || outside.has(key(a, b))) continue;
        outside.add(key(a, b)); walk.push([a, b]);
      }
      let front = [];
      for (let b = 0; b < 10; b++) for (let a = 0; a < 10; a++) if (solid(a, b)) front.push([a, b]);
      [null, ...fades].forEach((fade) => {
        const ring = [];
        for (const [a, b] of front) for (const [dx, dy] of sides) if (outside.delete(key(a + dx, b + dy))) ring.push([a + dx, b + dy]);
        for (const [a, b] of ring) L.fill(p, x + a, y + b, 1, 1, fade === null ? 'shade' : color, (fade ?? .85) * alpha);
        front = ring;
      });
    }
    for (let v = 0; v < 5; v++) for (let u = 0; u < 5; u++) if (on(u, v)) L.fill(p, x + u * 2, y + v * 2, 2, 2, color, alpha);
  };
  // One layer from above (ShapeEditor.h preview): rings for round shapes, whole squares for a box, a plane's lattice.
  const shapeCells = (m) => {
    const cells = [], r = Math.ceil(m.radius || 0), disk = (x, z) => x * x + z * z <= m.radius * m.radius;
    if (m.type === 9) { for (let x = 0; x < m.width; x++) for (let z = 0; z < m.depth; z++) if (!(x % m.spacing) || !(z % m.spacing)) cells.push([x, z]); return cells; }
    for (let x = -r; x <= r; x++) for (let z = -r; z <= r; z++)
      if (m.type === 3 || (disk(x, z) && !(disk(x + 1, z) && disk(x - 1, z) && disk(x, z + 1) && disk(x, z - 1)))) cells.push([x, z]);
    return cells;
  };
  // shapesScreen(stage, {groups, selected, fieldFirst, press, width, height}): the undocked Shapes screen. width, height:
  //   the panel's, for a smaller GUI (SettingsTable::fit: 440 to 640 wide). groups as in schematicPlacements, one
  //   without a heading today; items: [{name, type (0-9), color (0-3), x, y, z, radius, height | width, depth, spacing,
  //   lines, follow, visible, dist}]. press: row, shown, field(m, id, d), scroll. Without `actions`: Duplicate and Delete.
  //   Proposals (L-507): `shared` marks; actions(m): {rows: [[{text, w, right, kind, disabled, press}]]}, rows of
  //   buttons, the last at the bottom; note(m): instead of the preview's hint; held(m): field ids shown faint; detail.
  L.shapesScreen = (stage, o = {}) => {
    const w = o.width || T.width, h = o.height || T.height, footerTop = h - T.footerHeight, pad = SL.pad, rowH = SL.rowHeight, press = o.press || {};
    const g = L.group(stage, Math.round((stage.size.width - w) / 2), Math.round((stage.size.height - h) / 2));
    L.panel(g, 0, 0, w, h, { frame: true });
    L.label(g, T.pad, 6, 80, 'Lamium');
    const closeX = w - pad - SL.closeWidth, dockX = closeX - 4 - SL.dockWidth, keysX = dockX - 4 - SL.keysWidth, drawAllX = keysX - 4 - SL.drawAllWidth;
    L.button(g, closeX, 4, SL.closeWidth, 12, L.t('closeButton'));
    L.rule(g, 0, T.headerHeight - 1, w);
    sidebar(g, 'nav.shapes', footerTop);
    L.label(g, drawAllX, 6, SL.drawAllWidth - W.switchWidth - 4, L.t('shape.drawAll'), { color: 'dim', align: 'right' });
    L.switch(g, drawAllX + SL.drawAllWidth - W.switchWidth, 6, true);
    L.label(g, keysX, 6, SL.keysWidth, L.t('shape.keys'), { color: 'accent', align: 'center' });
    L.fill(g, keysX + 6, 15, SL.keysWidth - 12, 1, 'accent', .5);
    L.button(g, dockX, 4, SL.dockWidth, 12, L.t('shape.dock'));
    const tableWidth = w - T.sidebarWidth, detailWidth = Math.min(280, Math.max(190, tableWidth * .5)), listLeft = T.sidebarWidth, listWidth = tableWidth - detailWidth;
    const detailLeft = listLeft + listWidth, bodyTop = T.headerHeight, theadTop = bodyTop + SL.toolbarHeight, rowsTop = theadTop + SL.theadHeight;
    // List pane.
    L.button(g, listLeft + pad, bodyTop + 2, 86, 12, L.t('shape.new'), { kind: 'primary' });
    L.fill(g, listLeft, theadTop - 1, listWidth, 1, 'white', .14);
    const lines = (o.groups || []).reduce((n, k) => n + (k.heading ? 1 : 0) + (k.open ? k.items.length : 0), 0), listVisible = Math.floor((footerTop - rowsTop - 2) / rowH);
    const listMax = Math.max(0, lines - listVisible), listFirst = Math.min(listMax, o.listFirst || 0), span = listWidth - (listMax ? 5 : 0);
    const c = { markX: listLeft + pad, nameX: listLeft + pad + 14, shownX: listLeft + span - pad - W.switchWidth - 2 };
    const far = c.shownX - 4 - 52 - c.nameX < 48 ? 0 : 48; // ListColumns.h: no distance where the name would get too short
    c.distanceX = far ? c.shownX - 4 - far : c.shownX;
    const nameEnd = c.distanceX - 4, shownText = L.t('shape.columnShown'), shownW = Math.max(W.switchWidth + 12, L.textWidth(shownText));
    const shownHead = Math.min(c.shownX + W.switchWidth / 2 - shownW / 2, listLeft + span - 2 - shownW);
    L.label(g, c.nameX, theadTop + 2, nameEnd - c.nameX, L.t('shape.columnName'), { color: 'faint' });
    L.label(g, c.distanceX, theadTop + 2, Math.min(far, shownHead - 4 - c.distanceX), far ? L.t('waypoint.columnDistance') : '', { color: 'faint', align: 'right' });
    L.label(g, shownHead, theadTop + 2, shownW, shownText, { color: 'faint', align: 'center' });
    L.fill(g, listLeft, rowsTop - 1, listWidth, 1, 'white', .14);
    let line = -listFirst;
    const visible = () => line >= 0 && line < listVisible;
    for (const k of o.groups || []) {
      if (k.heading) {
        const y = rowsTop + line * rowH, off = k.on === false;
        if (visible()) {
          L.fill(g, listLeft + 1, y + rowH - 1, span - 2, 1, 'white', .14);
          L.chevron(g, c.markX + 1, y + 5, k.open, off ? 'faint' : 'dim');
          L.label(g, c.markX + 10, y + 3, 180, k.heading, { color: off ? 'faint' : 'text' });
          L.label(g, c.markX + 14 + L.textWidth(k.heading), y + 3, 30, String(k.count), { color: 'faint' });
          L.hot(g, listLeft + 1, y, c.shownX - listLeft - 3, rowH, k.press);
          if (k.on !== undefined) { L.switch(g, c.shownX, y + (rowH - W.switchHeight) / 2, k.on); L.hot(g, c.shownX - 2, y, W.switchWidth + 6, rowH, k.toggle); }
        }
        line++;
        if (!k.open) continue;
      }
      const step = k.heading ? 4 : 0;
      for (const m of k.items) {
        const y = rowsTop + line * rowH, faint = k.on === false || !!k.aside, asideEnd = listLeft + span - pad - 2, asideX = asideEnd - (k.aside ? Math.min(76, L.textWidth(k.aside(m)) + 1) : 0);
        if (!visible()) { line++; continue; }
        if (line++ % 2) L.fill(g, listLeft + 1, y, span - 2, rowH, 'white', .025);
        L.rowBackground(g, listLeft + 1, y, span - 2, rowH, m === o.selected, false);
        L.shapeGlyph(g, c.markX + step, y + 2, m, { alpha: m.visible && !faint ? 1 : .4 });
        L.label(g, c.nameX + step, y + 3, (k.aside ? asideX - 4 : nameEnd) - c.nameX - step, L.pick(m.name), { color: faint ? 'faint' : 'text' });
        if (k.aside) {
          L.label(g, asideX, y + 3, asideEnd - asideX, k.aside(m), { color: 'faint', align: 'right' });
          L.hot(g, listLeft + 1, y, span - 2, rowH, press.row && (() => press.row(m)));
          continue;
        }
        L.label(g, c.distanceX, y + 3, far, !far ? '' : m.follow ? '-' : L.t('waypoint.meters', m.dist), { color: 'dim', align: 'right' });
        L.switch(g, c.shownX, y + (rowH - W.switchHeight) / 2, m.visible);
        L.hot(g, listLeft + 1, y, c.shownX - listLeft - 3, rowH, press.row && (() => press.row(m)));
        L.hot(g, c.shownX - 2, y, W.switchWidth + 6, rowH, press.shown && (() => press.shown(m)));
      }
    }
    if (!lines) L.wrap(L.t('shape.empty'), listWidth - 2 * pad, 3).forEach((t, i) => L.label(g, listLeft + pad, rowsTop + 3 + i * 10, listWidth - 2 * pad, t, { color: 'faint' }));
    if (listMax) {
      const track = listVisible * rowH, thumb = Math.max(8, track * listVisible / lines);
      L.scrollbar(g, listLeft + listWidth - 3, rowsTop, track, rowsTop + (track - thumb) * listFirst / listMax, thumb);
    }
    L.fill(g, detailLeft - 1, bodyTop, 1, footerTop - bodyTop, 'white', .14);
    // Editor pane.
    const m = o.selected, dx = detailLeft + pad, dw = detailWidth - 2 * pad, nameY = bodyTop + 4, previewY = nameY + rowH + 4, size = SL.previewSize;
    const buttons = (m && o.actions && o.actions(m, dw)) || { rows: [[{ text: L.t('shape.duplicateShort'), w: SL.actionWidth }, { text: L.t('shape.delete'), w: SL.deleteWidth, right: true, kind: 'danger' }]] };
    const actionsY = footerTop - SL.actionsHeight - 2 - (buttons.rows.length - 1) * 14, fieldsTop = previewY + size + 4, fit = Math.max(0, Math.floor((actionsY - 2 - fieldsTop) / rowH));
    const stepW = Math.min(118, dw - 70), stepX = detailLeft + detailWidth - pad - stepW, swX = stepX + stepW - W.switchWidth;
    let fieldMax = 0;
    if (!m) L.wrap(L.t(lines ? 'shape.selectHint' : 'shape.empty'), dw, 3).forEach((t, i) => L.label(g, dx, bodyTop + 6 + i * 10, dw, t, { color: 'faint' }));
    else {
      L.field(g, dx, nameY, dw, rowH - 1);
      L.shapeGlyph(g, dx + 3, nameY + 1.5, m, { fades: [] });
      L.label(g, dx + 17, nameY + 2, dw - 20, L.pick(m.name));
      L.fill(g, dx, previewY, size, size, 'shade', .35);
      L.frame(g, dx, previewY, size, size, 'white', .14);
      const cells = shapeCells(m), us = cells.map((q) => q[0]), vs = cells.map((q) => q[1]), u0 = Math.min(...us), v0 = Math.min(...vs), spanU = Math.max(...us) - u0 + 1, spanV = Math.max(...vs) - v0 + 1;
      const s = Math.min((size - 4) / spanU, (size - 4) / spanV), ox = dx + (size - spanU * s) / 2 - u0 * s, oy = previewY + (size - spanV * s) / 2 - v0 * s;
      for (const [u, v] of cells) L.fill(g, ox + u * s, oy + v * s, Math.max(1, s), Math.max(1, s), shapeColors[m.color], .9);
      L.fill(g, ox, oy, Math.max(1, s), Math.max(1, s), 'accent');
      const ix = dx + size + 8, iw = dw - size - 8;
      L.label(g, ix, previewY + 1, iw, L.t(`shape.${shapeNames[m.type]}Name`));
      L.label(g, ix, previewY + 12, iw, L.t('shape.cellCount', cells.length), { color: 'dim' });
      L.label(g, ix, previewY + 22, iw, L.t('shape.distance', m.dist), { color: 'dim' });
      if (m.height > 1) L.stepper(g, ix, previewY + 31, 64, rowH - 2, L.t('shape.layer', '+0'), { numeric: true });
      const note = o.note && o.note(m);
      L.label(g, ix, previewY + 45, iw, note || L.wrap(L.t('shape.previewHint'), iw, 1)[0], { color: 'faint' });
      if (o.detail) o.detail(g, { dx, dw, fieldsTop, stepX, stepW });
      else {
        const blocks = (n) => L.t('shape.blocks', n), group = (key) => [null, L.t('shape.group.' + key)], field = (id, key, value) => [id, L.t('shape.field.' + key), value];
        const rows = [group('shape'), ...(m.type === 9
          ? [field('width', 'width', blocks(m.width)), field('depth', 'depth', blocks(m.depth)), field('spacing', 'spacing', blocks(m.spacing)), field('orientation', 'orientation', L.t('shape.plane.xz'))]
          : [field('radius', 'radius', blocks(m.radius)), ...([1, 3].includes(m.type) ? [field('height', 'height', blocks(m.height))] : []), field('snap', 'snap', L.t('shape.blockCenter')), field('axis', 'axis', 'Y')]),
        group('position'), ['x', 'X', m.x], ['y', 'Y', m.y], ['z', 'Z', m.z], field('reference', 'reference', L.t('shape.ref.standing')), field('move', 'moveHere'), field('follow', 'follow'),
        group('display'), field('visible', 'visible'), field('style', 'style', L.t('shape.style.' + (m.lines ? 'line' : 'face'))), field('color', 'color')];
        const held = (o.held && o.held(m)) || [], numeric = ['width', 'depth', 'spacing', 'radius', 'height', 'x', 'y', 'z'];
        fieldMax = Math.max(0, rows.length - fit);
        const first = Math.min(fieldMax, o.fieldFirst || 0);
        rows.slice(first, first + fit).forEach(([id, name, value], i) => {
          const y = fieldsTop + i * rowH, off = held.includes(id), change = press.field && !off ? (d) => () => press.field(m, id, d) : null;
          if (!id) { L.label(g, dx, y + 4, dw, name, { color: 'faint' }); return; }
          const p = off ? L.group(g) : g, sw = id === 'visible' || id === 'follow';
          if (off) p.style.opacity = .45;
          L.label(p, dx, y + 3, (sw ? swX : stepX) - dx - 4, name, { color: 'dim' });
          if (sw) { L.switch(p, swX, y + (rowH - W.switchHeight) / 2, !!m[id]); L.hot(g, dx, y, dw, rowH, change && change(1)); }
          else if (id === 'move') { L.button(p, stepX, y + 1, stepW, rowH - 2, name); L.hot(g, stepX, y + 1, stepW, rowH - 2, change && change(1)); }
          else if (id === 'color') {
            const sq = Math.min(11, Math.max(6, (stepW - 6) / 4)), top = y + (rowH - sq) / 2;
            shapeColors.forEach((color, k) => {
              const sx = stepX + k * (sq + 2);
              if (k === m.color) L.frame(p, sx - 2, top - 2, sq + 4, sq + 4, 'white');
              L.fill(p, sx, top, sq, sq, color);
              L.frame(p, sx, top, sq, sq, 'shade', .6);
              L.hot(g, sx - 1, y, sq + 2, rowH, press.field && (() => press.field(m, 'color', k - m.color)));
            });
          } else {
            L.stepper(p, stepX, y + 1, stepW, rowH - 2, id === 'x' || id === 'y' || id === 'z' ? value.toFixed(m.type === 9 ? 0 : 3) : String(value), { numeric: numeric.includes(id) });
            if (change) { L.hot(g, stepX, y + 1, stepW / 2, rowH - 2, change(-1)); L.hot(g, stepX + stepW / 2, y + 1, stepW / 2, rowH - 2, change(1)); }
          }
        });
      }
      L.fill(g, detailLeft, actionsY - 2, detailWidth, 1, 'white', .14);
      buttons.rows.forEach((row, r) => {
        let x = dx;
        for (const b of row) {
          const bx = b.right ? detailLeft + detailWidth - pad - b.w : x;
          L.button(g, bx, actionsY + 2 + r * 14, b.w, 12, b.text, { kind: b.kind, disabled: b.disabled });
          if (!b.disabled) L.hot(g, bx, actionsY + 2 + r * 14, b.w, 12, b.press);
          x += b.w + 4;
        }
      });
    }
    g.addEventListener('wheel', (e) => {
      if (!press.scroll) return;
      const over = e.clientX - g.getBoundingClientRect().left, unit = stage.getBoundingClientRect().width / stage.size.width, list = over < detailLeft * unit;
      const [from, max] = list ? [listFirst, listMax] : [Math.min(fieldMax, o.fieldFirst || 0), fieldMax];
      if (!max) return;
      e.preventDefault();
      press.scroll(list ? 'list' : 'field', Math.max(0, Math.min(max, from + Math.sign(e.deltaY))));
    }, { passive: false });
    L.rule(g, 0, footerTop, w);
    const text = o.footer ?? (m ? `${L.pick(m.name)}: ` + L.t(m.visible ? 'shape.shownState' : 'shape.hiddenState') : L.t(lines ? 'shape.selectHint' : 'shape.empty'));
    L.wrap(text, w - 2 * T.pad, 2).forEach((t, i) => L.label(g, T.pad, footerTop + 3 + i * 12, w - 2 * T.pad, t));
    L.label(g, T.pad, footerTop + 30, w - 2 * T.pad, L.t('shape.hint'), { color: 'faint' });
  };
  // waypointPrompt(stage, {name, where, color, temporary}): the add prompt (SettingsScreen.cpp renderPrompt).
  //   share (a proposal, L-502): {text, on, press}, a switch row under Temporary's; noTemporary: that row is faint.
  L.waypointPrompt = (stage, o = {}) => {
    const w = 214, extra = o.share ? 13 : 0, h = 111 + extra, pad = 7, inner = w - 2 * pad, press = o.press || {};
    const left = Math.round((stage.size.width - w) / 2), top = Math.round((stage.size.height - h) / 2), g = L.group(stage, left, top);
    L.panel(g, 0, 0, w, h, { frame: true });
    L.label(g, pad, pad, inner, L.t('waypoint.add'));
    L.label(g, pad, pad + 12, inner, o.where, { color: 'dim' });
    L.field(g, pad, pad + 25, inner, 14, { text: o.name, focused: true });
    for (let i = 0; i < 12; i++) {
      const sx = pad + i * 15, sy = pad + 43;
      if (i === o.color) L.frame(g, sx - 2, sy - 2, 15, 15, 'white');
      L.fill(g, sx, sy, 11, 11, 'map.waypoint' + i);
      L.frame(g, sx, sy, 11, 11, 'shade', .6);
      L.hot(g, sx - 2, sy - 1, 15, 13, press.color && (() => press.color(i)));
    }
    const ty = pad + 58;
    L.label(g, pad, ty + 2, inner - W.switchWidth - 4, L.t('waypoint.temporary'), { color: o.noTemporary ? 'faint' : 'dim' });
    const faded = o.noTemporary ? L.group(g) : g;
    if (o.noTemporary) faded.style.opacity = .45;
    L.switch(faded, w - pad - W.switchWidth, ty + 2, !o.noTemporary && !!o.temporary);
    if (!o.noTemporary) L.hot(g, pad, ty, inner, 13, press.temporary);
    if (o.share) {
      const row = o.share.disabled ? L.group(g) : g;
      if (o.share.disabled) row.style.opacity = .45;
      L.label(row, pad, ty + 15, inner - W.switchWidth - 4, o.share.text, { color: 'dim' });
      L.switch(row, w - pad - W.switchWidth, ty + 15, o.share.on);
      if (!o.share.disabled) L.hot(g, pad, ty + 13, inner, 13, o.share.press);
    }
    const by = pad + 74 + extra, cancelX = w - pad - 74, addX = cancelX - 78;
    L.button(g, addX, by, 74, 13, L.t('waypoint.addButton'), { kind: 'primary' });
    L.button(g, cancelX, by, 74, 13, L.t('waypoint.cancelButton'));
    L.hot(g, addX, by, 74, 13, press.add);
    L.hot(g, cancelX, by, 74, 13, press.cancel);
    L.label(g, pad, by + 17, inner, o.hint ?? L.t('waypoint.hint'), { color: 'faint' });
    return { x: left, y: top, w, h };
  };
  // worldMapWaypoints(stage, {list, selected, at, scale, top}): the marks with their names (drawMarkers, names on)
  // and the side panel listing waypoints (drawPanel). areas: [{kind: 'schematic' | 'shape', name, x0, z0, x1, z1,
  // visible}], drawn on the map; title: the list's name when not Waypoints. groups as in waypointsScreen, under All's
  // headings (their items marks or areas); scroll: {first, step(d)}. Proposals: look, filter (a stepper row over the
  // list), info(w), wide(w): {text, disabled, press} under Move to feet, hides, remove(w); marks: what the map draws; faint(m): a
  // row of something hidden with its side.
  L.worldMapWaypoints = (stage, o = {}) => {
    const W0 = stage.size.width, H0 = stage.size.height, top = o.top, bottom = H0 - 13, w = Math.min(160, Math.max(124, W0 * .3)), x0 = W0 - w;
    const at = o.at, press = o.press || {}, list = o.list, scale = o.scale ?? .5;
    const g = L.group(stage), groups = o.groups || [{ items: list, open: true }];
    const farOf = (m) => (m.kind ? Math.round(Math.hypot((m.x0 + m.x1) / 2 - at.x, (m.z0 + m.z1) / 2 - at.z)) : waypointDistance(m, at));
    const nameUnder = (sx, y, m) => {
      const name = L.pick(m.name) + (m.visible ? '' : ' ' + L.t('worldMap.hidden')), nw = L.textWidth(name) * .75;
      L.fill(g, Math.round(sx - nw / 2) - 2, y - 1, Math.round(nw) + 4, 9.5, 'shade', S.opacity.plate);
      L.labelScaled(g, sx - nw / 2, y, nw + 2, name, .75, { color: m.visible ? 'text' : 'faint' });
    };
    const X = (v) => Math.round((W0 - w) / 2 + (v - at.x) * scale), Z = (v) => Math.round((top + bottom) / 2 + (v - at.z) * scale);
    for (const a of o.areas || []) { // drawAreas
      const ax = X(a.x0), az = Z(a.z0), aw = X(a.x1) - ax, ah = Z(a.z1) - az, color = a.kind === 'schematic' ? 'map.waypoint5' : 'shapeYellow';
      const alpha = a.visible ? 1 : .35, line = a === o.selected ? 'white' : color;
      if (a.kind === 'schematic') L.fill(g, ax, az, aw, ah, color, .16 * alpha);
      if (a.shared) areaGlow(g, ax - 1, az - 1, aw + 2, ah + 2, color, L.sharedFades.fade, alpha);
      L.frame(g, ax - 1, az - 1, aw + 2, ah + 2, 'shade', .6 * alpha);
      L.frame(g, ax, az, aw, ah, line, alpha);
      if (a.kind === 'schematic') for (const px of [ax - 1, ax + aw - 1]) for (const pz of [az - 1, az + ah - 1]) L.fill(g, px, pz, 2, 2, line, alpha);
      nameUnder(ax + aw / 2, az + ah + 3, a);
    }
    for (const m of o.marks || list) {
      const sx = X(m.x), sy = Z(m.z), alpha = m.visible ? 1 : .35;
      if (m === o.selected) {
        if (m.death) L.frame(g, sx - 5, sy - 5, 10, 10, 'white');
        else for (let r = -6; r <= 6; r++) L.fill(g, sx - (6 - Math.abs(r)) - .5, sy + r - .5, 2 * (6 - Math.abs(r)) + 1, 1, 'white');
      }
      L.waypointMark(g, sx, sy, m, { size: 9, alpha, shared: o.look });
      nameUnder(sx, sy + (m.shared && o.look ? { line: 9, halo: 10, ring: 9, big: 8, fade: 10, fadeShort: 9, fadeWide: 11 }[o.look] : 8), m);
    }
    // The panel.
    L.fill(g, x0, top, w, bottom - top, 'panel', S.opacity.floating);
    L.fill(g, x0, top, 1, bottom - top, 'white', .14);
    const pad = 4, rowH = 11, inner = w - 2 * pad, x = x0 + pad, title = o.title ?? L.t('nav.waypoints'), count = String(o.count ?? list.length);
    let y = top + 2;
    const headW = Math.min(L.textWidth(title) + 4 + L.textWidth(count) + 14, inner - 30);
    L.button(g, x - 2, y, headW, 11, '');
    L.label(g, x, y + 2, headW - 12, title);
    L.label(g, x + L.textWidth(title) + 4, y + 2, 20, count, { color: 'faint' });
    for (let i = 0; i < 3; i++) L.fill(g, x - 2 + headW - 9 + i, y + 4 + i, 5 - 2 * i, 1, 'text');
    let bx = x0 + w - pad - 11;
    L.button(g, bx, y, 11, 11, '>');
    const plusW = L.textWidth('+') + 8;
    bx -= 3 + plusW;
    L.button(g, bx, y, plusW, 11, '+', { kind: 'primary' });
    L.hot(g, bx, y, plusW, 11, press.add);
    y += 14;
    L.fill(g, x0 + 1, y, w - 1, 1, 'white', .14);
    y += 1;
    if (o.filter) {
      L.label(g, x, y + 3, inner - 88, o.filter.label, { color: 'dim' });
      const fx = x0 + w - pad - 84;
      L.stepper(g, fx, y + 1, 84, 11, o.filter.text, { cell: 10 });
      L.hot(g, fx, y + 1, 42, 11, () => o.filter.step(-1));
      L.hot(g, fx + 42, y + 1, 42, 11, () => o.filter.step(1));
      y += 14;
    }
    const open = L.t('worldMap.openWaypoints'), confirm = L.t('confirm.delete');
    const dangerW = (text) => Math.max(L.textWidth(text), L.textWidth(confirm)) + 8;
    const gone = (m) => (o.remove ? o.remove(m) : { text: L.t('worldMap.delete') });
    const widest = Math.max(...(list.length ? list : [{}]).filter((m) => !m.kind).map((m) => dangerW(gone(m).text)), 0);
    const twoRows = L.textWidth(open) + 8 > inner - widest - 3;
    const details = 14 + 9 + 36 + 13 + 13 + 12 + 12 + 12 + (twoRows ? 26 : 13); // Teleport's row is kept free
    const room = Math.max(3 * rowH, Math.floor((bottom - y - 6 - details) / rowH) * rowH), gap = 3;
    const lines = [];
    for (const k of groups) { if (k.heading) lines.push({ k }); if (!k.heading || k.open) for (const m of k.items) lines.push({ k, m }); }
    if (!lines.length) L.label(g, x, y + 2, inner, L.t('worldMap.noWaypoints'), { color: 'faint' });
    // listWindow: whole lines from `first`, a gap before every heading but the top one, the kind's heading pinned on top.
    const windowFrom = (first) => {
      const out = [];
      let used = 0;
      if (lines[first] && lines[first].m && lines[first].k.heading) { out.push({ line: { k: lines[first].k }, top: 0 }); used = rowH; }
      for (let i = first; i < lines.length; i++) {
        const before = !lines[i].m && out.length ? gap : 0;
        if (used + before + rowH > room) return { out, end: false };
        out.push({ line: lines[i], top: used + before });
        used += before + rowH;
      }
      return { out, end: true };
    };
    let last = 0;
    while (last < lines.length && !windowFrom(last).end) last++;
    const first = Math.min(last, Math.max(0, o.scroll ? o.scroll.first : 0)), over = last > 0, rowW = w - (over ? 4 : 0);
    if (o.scroll) g.addEventListener('wheel', (e) => { e.preventDefault(); o.scroll.step(Math.max(0, Math.min(last, first + (e.deltaY > 0 ? 3 : -3)))); }, { passive: false });
    for (const { line: { k, m }, top: dy } of windowFrom(first).out) {
      const ry = y + dy, switchX = x0 + rowW - pad - W.switchWidth, off = k.on === false;
      if (!m) { // drawHeading
        L.chevron(g, x + 1, ry + 3, k.open, off ? 'faint' : 'dim');
        L.label(g, x + 10, ry + 2, switchX - x - 24, k.heading, { color: off ? 'faint' : 'text' });
        L.label(g, x + 14 + L.textWidth(k.heading), ry + 2, 20, String(k.count), { color: 'faint' });
        L.hot(g, x0 + 1, ry, switchX - x0 - 3, rowH, k.press);
        if (k.on !== undefined) { L.switch(g, switchX, ry + 1, k.on); L.hot(g, switchX - 1, ry, W.switchWidth + 2, rowH, k.toggle); }
        continue;
      }
      const rowX = x + (k.heading ? 4 : 0), far = k.aside ? k.aside(m) : L.t('waypoint.meters', farOf(m)), farW = L.textWidth(far) * .75;
      const shown = m.visible && !off && !k.aside && !(o.faint && o.faint(m)), farX = k.aside ? x0 + rowW - pad - farW : switchX - 3 - farW;
      L.rowBackground(g, x0 + 1, ry, rowW - 1, rowH, m === o.selected, false);
      if (m.kind) L.areaGlyph(g, rowX + 1, ry + rowH / 2, m, shown ? 1 : .4);
      else L.waypointMark(g, rowX + 4, ry + rowH / 2, m, { alpha: shown ? 1 : .4, shared: o.look });
      const nameX = rowX + (o.look && o.look !== 'line' && groups.some((q) => q.items.some((i) => i.shared)) ? 13 : 11);
      L.label(g, nameX, ry + 2, farX - 4 - nameX, L.pick(m.name), { color: shown ? 'text' : 'faint' });
      L.labelScaled(g, farX, ry + 3, farW + 2, far, .75, { color: 'dim' });
      L.hot(g, x0 + 1, ry, switchX - x0 - 3, rowH, press.row && (() => press.row(m)));
      if (k.aside) continue;
      L.switch(g, switchX, ry + 1, m.visible);
      L.hot(g, switchX - 1, ry, W.switchWidth + 2, rowH, press.shown && (() => press.shown(m)));
    }
    if (over) {
      const thumb = Math.max(6, room * (lines.length - last) / lines.length);
      L.scrollbar(g, x0 + w - 3, y, room, y + (room - thumb) * first / last, thumb);
    }
    y += room + 2;
    L.fill(g, x0 + 1, y, w - 1, 1, 'white', .14);
    y += 4;
    const m = o.selected;
    if (!m) { L.labelScaled(g, x, y, inner, L.t('worldMap.selectHint'), .75, { color: 'faint' }); return; }
    L.field(g, x, y, inner, 12, { text: L.pick(m.name) });
    y += 14;
    if (m.kind) { // a placement or a shape
      L.labelScaled(g, x, y, inner, `X ${m.x0}..${m.x1 - 1}  Z ${m.z0}..${m.z1 - 1}`, .75, { color: 'dim' });
      L.labelScaled(g, x, y + 9, inner, L.t('worldMap.areaSize', m.x1 - m.x0, m.z1 - m.z0), .75, { color: 'dim' });
      L.label(g, x, y + 22, inner - 24, L.t('waypoint.shown'), { color: 'dim' });
      L.switch(g, x0 + w - pad - W.switchWidth, y + 21, m.visible);
      L.hot(g, x, y + 20, inner, rowH, press.shown && (() => press.shown(m)));
      const text = L.t(m.kind === 'schematic' ? 'worldMap.openPlaced' : 'worldMap.openShapes'), tw = L.textWidth(text) + 8, dw = dangerW(L.t('worldMap.delete'));
      const two = tw > inner - dw - 3;
      L.button(g, x, y + 34, tw, 11, text);
      L.button(g, two ? x : x + tw + 3, y + (two ? 47 : 34), dw, 11, L.t('worldMap.delete'), { kind: 'danger' });
      return;
    }
    if (o.detail) { o.detail(g, x, y, inner); return; }
    L.labelScaled(g, x, y, inner, `${m.x}, ${m.y}, ${m.z}` + (o.info ? o.info(m) : ''), .75, { color: 'dim' });
    y += 9;
    for (const axis of ['x', 'y', 'z']) {
      L.label(g, x, y + 2, 12, axis.toUpperCase(), { color: 'dim' });
      L.stepper(g, x0 + w - pad - 70, y, 70, 11, String(m[axis]), { numeric: true, cell: 10 });
      y += 12;
    }
    L.button(g, x, y, inner, 11, L.t('waypoint.moveHere'));
    y += 13;
    const wide = o.wide && o.wide(m);
    if (wide) {
      L.button(g, x, y, inner, 11, wide.text, { disabled: wide.disabled });
      if (!wide.disabled) L.hot(g, x, y, inner, 11, wide.press);
      y += 13;
    }
    const shareRow = o.shareRow && o.shareRow(m);
    for (const id of ['shown', ...(shareRow ? ['share'] : []), 'temporary']) {
      if ((o.hides || []).includes(id)) continue;
      if (id === 'share') {
        const faded = shareRow.disabled ? L.group(g) : g;
        if (shareRow.disabled) faded.style.opacity = .45;
        L.label(faded, x, y + 2, inner - 24, shareRow.text, { color: 'dim' });
        L.switch(faded, x0 + w - pad - W.switchWidth, y + 1, shareRow.on);
        if (!shareRow.disabled) L.hot(g, x, y, inner, rowH, shareRow.press);
        y += 12;
        continue;
      }
      L.label(g, x, y + 2, inner - 24, L.t('waypoint.' + id), { color: 'dim' });
      L.switch(g, x0 + w - pad - W.switchWidth, y + 1, id === 'shown' ? m.visible : !!m.temporary);
      L.hot(g, x, y, inner, rowH, press[id] && (() => press[id](m)));
      y += 12;
    }
    for (let i = 0; i < 12; i++) {
      const sx = x + i * 9;
      if (i === m.color) L.frame(g, sx - 1, y - 1, 9, 9, 'white');
      L.fill(g, sx, y, 7, 7, 'map.waypoint' + i);
      L.hot(g, sx - 1, y - 1, 9, 9, press.color && (() => press.color(m, i)));
    }
    y += 12;
    const remove = gone(m), dw = Math.min(inner, dangerW(remove.text)), openW = L.textWidth(open) + 8;
    L.button(g, x, y, Math.min(openW, twoRows ? inner : inner - dw - 3), 11, open);
    const rx = twoRows ? x : x + Math.min(openW, inner - dw - 3) + 3, ry = twoRows ? y + 13 : y;
    L.button(g, rx, ry, dw, 11, remove.text, { kind: remove.armed ? 'armed' : 'danger' });
    L.hot(g, rx, ry, dw, 11, remove.press);
  };

  // ---- The page around the stages ----
  L.page = {};
  // A row of choices for the reader (案, 言語, 状態). onChange(value) redraws.
  L.page.choice = (container, label, options, value, onChange) => {
    const g = document.createElement('div');
    g.className = 'lk-cgroup';
    g.innerHTML = `<span></span><div class="lk-seg" role="group"></div>`;
    g.firstChild.textContent = label;
    const seg = g.lastChild;
    seg.setAttribute('aria-label', label);
    for (const [v, text] of options) {
      const b = document.createElement('button');
      b.type = 'button';
      b.textContent = text;
      b.setAttribute('aria-pressed', String(v === value));
      b.addEventListener('click', () => {
        seg.querySelectorAll('button').forEach((x) => x.setAttribute('aria-pressed', 'false'));
        b.setAttribute('aria-pressed', 'true');
        onChange(v);
      });
      seg.append(b);
    }
    container.append(g);
    return g;
  };
  L.page.languages = (container, onChange) =>
    L.page.choice(container, 'Language', codes.map((c, i) => [c, ['English', '日本語', '简体中文', '繁體中文'][i]]), L.langCode(), (c) => { L.setLang(c); onChange(); });
  // compare(container, cases): today first, then each proposal, side by side; each case draws on its own stage.
  //   case: {kind: 'today' | 'proposal', title, note, width, height, world, draw(stage)}
  L.page.compare = (container, cases) => {
    container.replaceChildren();
    container.classList.add('lk-compare');
    if (!cases.length || cases[0].kind !== 'today') report('比較は「今」(kind: today) から始める');
    for (const c of cases) {
      const section = document.createElement('section');
      section.className = 'lk-case ' + (c.kind || 'proposal');
      const head = document.createElement('header');
      head.innerHTML = '<span class="lk-tag"></span><h2></h2>';
      head.firstChild.textContent = c.kind === 'today' ? '今' : '案';
      head.lastChild.textContent = c.title || '';
      section.append(head);
      const stage = L.stage(section, { width: c.width || 640, height: c.height || 380, world: c.world ?? true });
      try { c.draw(stage); } catch (e) { report(`${c.title || c.kind}: ${e.message}`); }
      if (c.note) { const n = document.createElement('p'); n.className = 'lk-note'; n.textContent = c.note; section.append(n); }
      container.append(section);
    }
  };
  // Draw once the game font has loaded, so measured widths match what is drawn.
  L.ready = (fn) => (document.fonts ? document.fonts.ready : Promise.resolve()).then(() => {
    try { fn(); } catch (e) { report(e.message); }
  });
})();
