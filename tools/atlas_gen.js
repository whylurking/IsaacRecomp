#!/usr/bin/env node
// The Atlas inside the game (rt/atlas/) reads the same data as tools/atlas.html: its drawings, item lists, presets,
// sections... This takes them out of the page into rt/atlas/atlas_data.inc (JSON in a C++ raw string), so a change
// made in atlas.html reaches the game with: node tools/atlas_gen.js (tools/embed_mods.py runs it too).
// Also the help boxes and static texts the game shows (HTML, read by rt/atlas's small HTML reader).
'use strict';
const fs = require('fs'), path = require('path'), vm = require('vm');
const root = path.dirname(__dirname);
const html = fs.readFileSync(path.join(root, 'tools', 'atlas.html'), 'utf8');

// a statement "const NAME = ...;" starting at i: its text up to the ';' at depth 0 (strings and comments skipped)
function statementAt(src, i) {
  let d = 0, q = null;
  for (let j = i; j < src.length; j++) {
    const c = src[j];
    if (q) { if (c === '\\') j++; else if (c === q) q = null; continue; }
    if (c === '/' && src[j + 1] === '/') { j = src.indexOf('\n', j); continue; }
    if (c === '/' && src[j + 1] === '*') { j = src.indexOf('*/', j) + 1; continue; }
    if (c === '"' || c === "'" || c === '`') q = c;
    else if ('([{'.indexOf(c) >= 0) d++;
    else if (')]}'.indexOf(c) >= 0) d--;
    else if (c === ';' && d === 0) return src.slice(i, j + 1);
  }
  throw new Error('no end at ' + i);
}
function range(startMark) {   // a module's code: from "MODULES.x = (() => {" to the next "MODULES." or the end
  const a = html.indexOf(startMark); if (a < 0) throw new Error('missing ' + startMark);
  const b = html.indexOf('\n  MODULES.', a + 10); return html.slice(a, b < 0 ? html.length : b);
}
function grab(src, names, ctx) {   // evaluates "const NAME = ..." for each name (in this order), in ctx
  const out = {};
  for (const n of names) {
    if (Object.prototype.hasOwnProperty.call(ctx, n)) { out[n] = ctx[n]; continue; }   // ("const A = 1, B = 2;": set with A)
    const m = new RegExp('\\bconst ' + n + ' = ').exec(src);
    if (!m) throw new Error('missing const ' + n);
    const st = statementAt(src, m.index).replace(/^const /, 'var ');
    vm.runInContext(st, ctx);
    out[n] = ctx[n];
  }
  return out;
}
const mainStart = html.indexOf('/* ===================== drawings');
const ctx = vm.createContext({ console });
const data = {};
data.global = grab(html.slice(html.indexOf('const ITEMS = ') - 10), ['ITEMS', 'TRINKETS', 'S', 'ICON', 'SECTIONS'], ctx);
delete data.global.S;
{   // (statements that add to ITEMS after it: "ITEMS.push(...)")
  const from = html.indexOf('const ITEMS = '), re = /\n\s*ITEMS\.push\(/g; re.lastIndex = from;
  for (let m; (m = re.exec(html));) { const i = html.indexOf('ITEMS.push(', m.index); vm.runInContext(statementAt(html, i), ctx); }
  data.global.ITEMS = ctx.ITEMS;
}
const mod = (key, mark, names) => {   // (each section in a context of its own, with the page's shared lists)
  const c = vm.createContext({ console, ITEMS: ctx.ITEMS, TRINKETS: ctx.TRINKETS, S: ctx.S, ICON: ctx.ICON });
  data[key] = grab(range(mark), names, c);
};
mod('mods', 'MODULES.mods = ', ['CATS', 'CAT_NAMES', 'IN_ATLAS', 'MOD_ICON', 'PRESETS']);
mod('challenges', 'MODULES.challenges = ', ['CL_ITEMS', 'MAX', 'MAXNAME', 'GOALS', 'CHARS', 'STATS']);
mod('runs', 'MODULES.runs = ', ['GAME', 'FLOOR', 'FLOOR2', 'CHARS']);
mod('genesis', 'MODULES.genesis = ', ['EN', 'TRK', 'TAROT', 'PLAY', 'PICK', 'ROOMS', 'FLOORS', 'CMDS', 'GROUPS', 'EX', 'OPTS', 'GN']);
mod('saves', 'MODULES.saves = ', ['GAMES', 'SECRETS', 'KINDS', 'BOSSES', 'SINS', 'FLOORS', 'STATS', 'SETTINGS', 'CHARS', 'FACE', 'MOD_UNL']);
// static HTML: each section's help box, and the panes written in the page (not built by the code)
data.html = {};
const sec = id => { const a = html.indexOf('<section class="panel" id="p-' + id + '"'); const b = html.indexOf('\n</section>', a); return html.slice(a, b); };
for (const id of ['mods', 'challenges', 'runs', 'genesis', 'saves']) {
  const s = sec(id), h = s.indexOf('<div class="helpbox"');
  if (h >= 0) { let d = 0, j = h; const re = /<\/?div\b/g; re.lastIndex = h;
    for (let m; (m = re.exec(s));) { d += m[0] === '<div' ? 1 : -1; if (d === 0) { j = s.indexOf('>', m.index) + 1; break; } }
    data.html[id + '.help'] = s.slice(s.indexOf('>', h) + 1, j - 6).trim(); }
}
// the GenesisConsole pages' written parts (the game draws the rest from the lists above)
{
  const g = sec('genesis');
  // an element's inner HTML, from the index of its "<tag"
  const inner = (s, at) => { const tag = s.slice(at + 1).match(/^\w+/)[0], re = new RegExp('<(/?)' + tag + '\\b', 'g'); re.lastIndex = at; let d = 0;
    for (let m; (m = re.exec(s));) { d += m[1] ? -1 : 1; if (d === 0) return s.slice(s.indexOf('>', at) + 1, m.index); } return ''; };
  const all = (s, start) => { const o = []; let i = 0; while ((i = s.indexOf(start, i)) >= 0) { o.push(inner(s, i)); i += start.length; } return o; };
  const pane = k => inner(g, g.indexOf('<div data-pane="' + k + '"'));
  const ns = inner(g, g.indexOf('<div class="notsaved">'));
  data.html['genesis.notsaved'] = inner(ns, ns.indexOf('<span>'));
  const con = pane('console');
  data.html['genesis.how'] = all(con, '<div class="card how">').map(h => ({ icon: (h.match(/data-icon="(\w+)"/) || [])[1], title: inner(h, h.indexOf('<h4>')), body: h.slice(h.indexOf('</h4>') + 5) }));
  data.html['genesis.tip'] = inner(con, con.indexOf('<p class="tip">'));
  data.html['genesis.cmdnote'] = inner(pane('commands'), pane('commands').indexOf('<p class="small muted">'));
  const lk = pane('lookup'); data.html['genesis.lknote'] = inner(lk, lk.indexOf('<p class="small muted"'));
  const w = pane('world'); data.html['genesis.world'] = all(w, '<p class="small muted"');
  const st = pane('settings');
  data.html['genesis.fixed'] = inner(st, st.indexOf('<p>')).replace(/<button[^>]*>([^<]*)<\/button>/g, '<code>$1</code>');
  data.html['genesis.fixedcards'] = all(st, '<div class="card">').map(h => ({ title: inner(h, h.indexOf('<b>')), body: inner(h, h.indexOf('<p')) }));
  data.html['genesis.know'] = inner(st, st.indexOf('<ul class="small">'));
}
const json = JSON.stringify(data);
let out = '// Generated by tools/atlas_gen.js from tools/atlas.html: do not edit (run: node tools/atlas_gen.js)\n';
// (raw strings are cut in pieces: compilers limit one literal's length)
const parts = []; for (let i = 0; i < json.length; i += 16000) parts.push(json.slice(i, i + 16000));
out += 'static const char* const kAtlasDataParts[] = {\n' + parts.map(p => 'R"__ATLAS__(' + p + ')__ATLAS__"').join(',\n') + '\n};\n';
const dest = path.join(root, 'rt', 'atlas', 'atlas_data.inc');
if (!fs.existsSync(dest) || fs.readFileSync(dest, 'utf8') !== out) { fs.writeFileSync(dest, out); console.log('atlas_data.inc: ' + json.length + ' bytes'); }
