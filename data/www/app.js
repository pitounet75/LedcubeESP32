// Interface web du cube LED : n'utilise que l'API HTTP/websocket du firmware.
'use strict';
const $ = s => document.querySelector(s);
const $$ = s => [...document.querySelectorAll(s)];
const el = (tag, attrs = {}, ...kids) => {
  const e = document.createElement(tag);
  for (const [k, v] of Object.entries(attrs)) {
    if (k === 'on') for (const [ev, fn] of Object.entries(v)) e.addEventListener(ev, fn);
    else if (k in e && typeof v !== 'string') e[k] = v;
    else e.setAttribute(k, v);
  }
  for (const k of kids) e.append(k);
  return e;
};
const LANE_COLORS = ['#ff0000', '#00ff00', '#0000ff', '#ffff00', '#00ffff', '#ff00ff', '#ffffff', '#ff8000'];

async function api(path, opts = {}) {
  const r = await fetch(path, opts);
  const text = await r.text();
  let body;
  try { body = JSON.parse(text); } catch { body = text; }
  if (!r.ok) throw new Error((body && body.error) || text || r.statusText);
  return body;
}
const post = (path, obj) => api(path, {method: 'POST', body: JSON.stringify(obj), headers: {'Content-Type': 'application/json'}});
const debounce = (fn, ms) => { let t; return (...a) => { clearTimeout(t); t = setTimeout(() => fn(...a), ms); }; };
function toast(msg, isErr) {
  const b = $('#error');
  b.textContent = msg;
  b.classList.toggle('hidden', !msg);
  b.style.background = isErr === false ? '#1d3a26' : '';
  if (isErr === false) setTimeout(() => { if (b.textContent === msg) b.classList.add('hidden'); }, 2500);
}
const ok = msg => toast(msg, false);
const fail = e => toast(e.message || String(e), true);

let config = null;
let anims = {current: '', list: [], params: [], values: {}};
let lastStatus = {};

// ---------------- onglets
$$('#tabs button').forEach(b => b.addEventListener('click', () => {
  $$('#tabs button').forEach(x => x.classList.toggle('on', x === b));
  $$('main > section').forEach(s => s.classList.toggle('hidden', s.id !== 'tab-' + b.dataset.tab));
  const loaders = {files: loadFiles, lua: loadLuaList, system: loadInfo, settings: loadWifi, playlist: renderPlaylist};
  if (loaders[b.dataset.tab]) loaders[b.dataset.tab]();
}));

// ---------------- formulaires génériques (lisent/écrivent config par chemin « a.b »)
function getPath(o, p) { return p.split('.').reduce((a, k) => (a == null ? a : a[k]), o); }
function setPath(o, p, v) { const ks = p.split('.'); const last = ks.pop(); ks.reduce((a, k) => (a[k] ??= {}), o)[last] = v; }
function field(container, label, path, kind, opts = {}) {
  const v = getPath(config, path);
  let input;
  if (kind === 'bool') input = el('input', {type: 'checkbox', checked: !!v});
  else if (kind === 'select') input = el('select', {}, ...opts.choices.map(c => el('option', {value: c, selected: c === v}, opts.labels?.[c] ?? c)));
  else input = el('input', {type: kind === 'text' ? 'text' : 'number', value: v ?? '', step: opts.step ?? 'any', min: opts.min ?? '', max: opts.max ?? ''});
  input.dataset.path = path;
  input.dataset.kind = kind;
  container.append(el('label', {}, el('span', {}, label), input));
  return input;
}
function collect(container, target = {}) {
  container.querySelectorAll('[data-path]').forEach(i => {
    const k = i.dataset.kind;
    const v = k === 'bool' ? i.checked : (k === 'text' || k === 'select') ? i.value : Number(i.value);
    setPath(target, i.dataset.path, v);
  });
  return target;
}
async function saveConfig(partial, msg) {
  try {
    config = await post('/api/config', partial);
    ok(msg || 'Enregistré');
  } catch (e) { fail(e); }
}

// ---------------- animations
async function loadAnims() {
  try { anims = await api('/api/animations'); } catch (e) { return fail(e); }
  renderAnimList();
  renderParams();
}
function renderAnimList() {
  const box = $('#anim-list');
  box.innerHTML = '';
  const groups = {native: 'Intégrées', lua: 'Scripts Lua', frames: 'Frames enregistrées'};
  for (const [kind, title] of Object.entries(groups)) {
    const items = anims.list.filter(a => a.kind === kind);
    if (!items.length) continue;
    box.append(el('div', {class: 'group'}, el('h3', {}, title),
      ...items.map(a => el('button', {class: a.id === anims.current ? 'cur' : '', on: {click: () => selectAnim(a.id)}}, a.id.replace(/^(lua|frames)\//, '')))));
  }
  $('#anim-current').textContent = anims.current;
}
async function selectAnim(id, params) {
  try {
    await post('/api/animation', params ? {id, params} : {id});
    setTimeout(loadAnims, 250);
  } catch (e) { fail(e); }
}
const sendParam = debounce((name, value) => post('/api/params', {[name]: value}).catch(fail), 80);
function hex(n) { return '#' + Math.round(n).toString(16).padStart(6, '0'); }
function renderParams() {
  const box = $('#anim-params');
  box.innerHTML = '';
  if (!anims.params.length) { box.append(el('p', {class: 'hint'}, 'Aucun paramètre.')); return; }
  for (const p of anims.params) {
    const v = anims.values[p.name] ?? p.def;
    const out = el('span', {}, '');
    let input;
    if (p.type === 'bool') {
      input = el('input', {type: 'checkbox', checked: v > 0.5, on: {change: () => sendParam(p.name, input.checked ? 1 : 0)}});
    } else if (p.type === 'color') {
      input = el('input', {type: 'color', value: hex(v), on: {input: () => sendParam(p.name, parseInt(input.value.slice(1), 16))}});
    } else if (p.type === 'choice') {
      input = el('select', {on: {change: () => sendParam(p.name, Number(input.value))}},
        ...p.choices.map((c, i) => el('option', {value: i, selected: i === Math.round(v)}, c)));
    } else {
      const step = p.type === 'int' ? 1 : (p.max - p.min) / 200;
      input = el('input', {type: 'range', min: p.min, max: p.max, step, value: v,
        on: {input: () => { out.textContent = Number(input.value).toFixed(p.type === 'int' ? 0 : 2); sendParam(p.name, Number(input.value)); }}});
      out.textContent = Number(v).toFixed(p.type === 'int' ? 0 : 2);
    }
    box.append(el('div', {class: 'param'}, el('div', {class: 'name'}, el('span', {}, p.name), out), input));
  }
}
$('#quick-bright').addEventListener('input', debounce(e => saveConfig({led: {brightness: Number(e.target.value)}}, 'Luminosité enregistrée'), 400));

// ---------------- état temps réel (websocket, sinon polling)
let ws = null, wsOk = false, polling = null, previewTimer = null;
function onStatus(s) {
  lastStatus = s;
  $('#st-conn').classList.add('ok');
  $('#st-anim').textContent = s.anim + (s.playlist ? ' (playlist)' : '');
  $('#st-fps').textContent = s.fps + ' fps';
  $('#st-ma').textContent = (s.mA / 1000).toFixed(1) + ' A';
  if (s.error) toast(s.error, true);
  else if ($('#error').style.background === '') $('#error').classList.add('hidden');
  if (s.anim !== anims.current) loadAnims();
  updateSensors(s);
}
function connect() {
  try { ws = new WebSocket(`ws://${location.host}/ws`); } catch { return startPolling(); }
  ws.binaryType = 'arraybuffer';
  ws.onopen = () => { wsOk = true; stopPolling(); ws.send(JSON.stringify({preview: $('#preview-on').checked})); };
  ws.onmessage = e => {
    if (typeof e.data === 'string') onStatus(JSON.parse(e.data));
    else Preview.update(new Uint8Array(e.data));
  };
  ws.onclose = () => {
    wsOk = false;
    $('#st-conn').classList.remove('ok');
    startPolling();
    setTimeout(connect, 3000);
  };
}
function startPolling() {
  if (polling) return;
  polling = setInterval(() => api('/api/status').then(onStatus).catch(() => $('#st-conn').classList.remove('ok')), 600);
  setPreviewPolling();
}
function stopPolling() {
  clearInterval(polling); polling = null;
  clearInterval(previewTimer); previewTimer = null;
}
function setPreviewPolling() {
  clearInterval(previewTimer); previewTimer = null;
  if (!wsOk && $('#preview-on').checked)
    previewTimer = setInterval(() => fetch('/api/preview').then(r => r.arrayBuffer()).then(b => Preview.update(new Uint8Array(b))).catch(() => {}), 150);
}
$('#preview-on').addEventListener('change', e => {
  if (wsOk) ws.send(JSON.stringify({preview: e.target.checked}));
  setPreviewPolling();
});

// ---------------- capteurs
function updateSensors(s) {
  $('#level > div').style.width = Math.round((s.level || 0) * 100) + '%';
  $('#mic-state').textContent = s.mic ? 'micro OK' : 'micro absent';
  $('#imu-state').textContent = s.imu ? 'MPU6050 OK' : 'IMU absent';
  $('#beat').classList.toggle('on', !!s.beat);
  const c = $('#bands'), g = c.getContext('2d');
  g.clearRect(0, 0, c.width, c.height);
  (s.bands || []).forEach((v, i) => {
    const w = c.width / 16, hgt = v * c.height;
    g.fillStyle = `hsl(${140 - i * 8},80%,55%)`;
    g.fillRect(i * w + 1, c.height - hgt, w - 2, hgt);
  });
  if (s.g) {
    $('#g-vec').textContent = s.g.map(v => v.toFixed(2)).join(' / ');
    const gc = $('#gravity'), gg = gc.getContext('2d'), cx = gc.width / 2, cy = gc.height / 2;
    gg.clearRect(0, 0, gc.width, gc.height);
    gg.strokeStyle = '#444'; gg.strokeRect(20, 20, gc.width - 40, gc.height - 40);
    gg.strokeStyle = '#4fa3ff'; gg.lineWidth = 3; gg.beginPath();
    gg.moveTo(cx, cy); gg.lineTo(cx + s.g[0] * 70, cy - s.g[1] * 70); gg.stroke();
    gg.fillStyle = s.g[2] < 0 ? '#4cd07d' : '#ff5d5d';
    gg.beginPath(); gg.arc(cx, cy, 6, 0, 6.3); gg.fill();
  }
  $('#shakes').textContent = s.shake ?? 0;
  $('#temp').textContent = s.temp ?? '—';
}
function renderSensorForms() {
  const a = $('#audio-form'), m = $('#imu-form');
  a.innerHTML = ''; m.innerHTML = '';
  field(a, 'Gain', 'audio.gain', 'number', {min: 0.1, max: 20, step: 0.1});
  field(a, 'Gain automatique', 'audio.agc', 'bool');
  field(a, 'Sensibilité du beat (1 = très sensible)', 'audio.beatSensitivity', 'number', {min: 1, max: 3, step: 0.05});
  field(a, 'Lissage', 'audio.smoothing', 'number', {min: 0, max: 0.95, step: 0.05});
  field(m, 'Orientation du capteur (axisMap)', 'imu.axisMap', 'text');
  field(m, 'Seuil de secousse (g)', 'imu.shakeThreshold', 'number', {min: 0.5, max: 4, step: 0.1});
  field(m, 'Action sur secousse', 'imu.shakeAction', 'select', {choices: ['none', 'next', 'random', 'burst'],
    labels: {none: 'rien', next: 'animation suivante', random: 'animation au hasard', burst: 'flash'}});
}
$('#sensors-save').addEventListener('click', () => {
  const c = collect($('#imu-form'), collect($('#audio-form')));
  if (!/^([+-][xyz]){3}$/.test(c.imu.axisMap)) return fail(new Error('axisMap : format « +x+y+z » attendu'));
  saveConfig(c, 'Réglages capteurs enregistrés');
});

// ---------------- mapping
function renderMapping() {
  const box = $('#boards');
  box.innerHTML = '';
  config.mapping.boards.forEach((b, i) => {
    const card = el('div', {class: 'board form'}, el('h3', {}, 'Carte ' + (i + 1)));
    field(card, 'Quadrant', `mapping.boards.${i}.quad`, 'select', {choices: ['RL', 'RR', 'FL', 'FR'],
      labels: {RL: 'arrière gauche', RR: 'arrière droite', FL: 'avant gauche', FR: 'avant droite'}});
    const rot = field(card, 'Rotation', `mapping.boards.${i}.rot`, 'select', {choices: ['0', '90', '180', '270']});
    rot.value = String(b.rot);
    rot.dataset.kind = 'selectnum';
    field(card, 'A+B chaînées (R2, 250 LEDs)', `mapping.boards.${i}.chain`, 'bool');
    field(card, 'Sortie A', `mapping.boards.${i}.outA`, 'number', {min: 0, max: 7, step: 1});
    field(card, 'Sortie B (si non chaînée)', `mapping.boards.${i}.outB`, 'number', {min: 0, max: 7, step: 1});
    field(card, 'Miroir', `mapping.boards.${i}.mirror`, 'bool');
    box.append(card);
  });
  const g = $('#map-global');
  g.innerHTML = '';
  field(g, 'Les brins impairs commencent en bas', 'mapping.strandStartsBottom', 'bool');
  field(g, 'Inverser X', 'mapping.flipX', 'bool');
  field(g, 'Inverser Y', 'mapping.flipY', 'bool');
  field(g, 'Inverser Z', 'mapping.flipZ', 'bool');
  const rz = field(g, 'Rotation globale', 'mapping.rotateZ', 'select', {choices: ['0', '90', '180', '270']});
  rz.value = String(config.mapping.rotateZ);
  rz.dataset.kind = 'selectnum';
  $('#lane-legend').innerHTML = '';
  LANE_COLORS.forEach((c, i) => $('#lane-legend').append(el('span', {}, el('i', {style: 'background:' + c}), 'sortie ' + i)));
  $('#raw-lane').innerHTML = '';
  for (let i = 0; i < 8; i++) $('#raw-lane').append(el('option', {value: i}, String(i)));
}
$('#map-save').addEventListener('click', () => {
  const c = {mapping: JSON.parse(JSON.stringify(config.mapping))};
  $$('#tab-mapping [data-path]').forEach(i => {
    const k = i.dataset.kind;
    setPath(c, i.dataset.path, k === 'bool' ? i.checked : k === 'select' ? i.value : Number(i.value));
  });
  saveConfig(c, 'Mapping enregistré');
});
$$('[data-test]').forEach(b => b.addEventListener('click', () => {
  post('/api/test', {lane: -1}).catch(() => {});
  selectAnim('test', {mode: Number(b.dataset.test)});
}));
let rawAuto = null;
const rawSend = () => post('/api/test', {lane: Number($('#raw-lane').value), index: Number($('#raw-index').value)}).catch(fail);
const rawStep = d => { const i = $('#raw-index'); i.value = Math.max(0, Math.min(249, Number(i.value) + d)); rawSend(); };
$('#raw-minus').addEventListener('click', () => rawStep(-1));
$('#raw-plus').addEventListener('click', () => rawStep(1));
$('#raw-index').addEventListener('change', rawSend);
$('#raw-lane').addEventListener('change', rawSend);
$('#raw-auto').addEventListener('click', () => {
  clearInterval(rawAuto);
  rawAuto = setInterval(() => { const i = $('#raw-index'); i.value = (Number(i.value) + 1) % 250; rawSend(); }, 300);
});
$('#raw-stop').addEventListener('click', () => { clearInterval(rawAuto); rawAuto = null; post('/api/test', {lane: -1}).catch(fail); });

// ---------------- playlist
function renderPlaylist() {
  if (!config) return;
  $('#pl-enabled').checked = config.playlist.enabled;
  $('#pl-shuffle').checked = config.playlist.shuffle;
  const tb = $('#pl-table tbody');
  tb.innerHTML = '';
  config.playlist.items.forEach(it => addPlaylistRow(it));
}
function addPlaylistRow(it = {id: anims.current || 'plasma', seconds: 30, params: {}}) {
  const ids = anims.list.map(a => a.id);
  if (!ids.includes(it.id)) ids.push(it.id);
  const sel = el('select', {}, ...ids.map(id => el('option', {value: id, selected: id === it.id}, id)));
  const sec = el('input', {type: 'number', min: 1, value: it.seconds});
  const prm = el('input', {type: 'text', value: Object.keys(it.params || {}).length ? JSON.stringify(it.params) : ''});
  const row = el('tr', {}, el('td', {}, sel), el('td', {}, sec), el('td', {}, prm), el('td', {},
    el('button', {title: 'copier les paramètres de l\'animation en cours', on: {click: () => { sel.value = anims.current; prm.value = JSON.stringify(anims.values); }}}, '⧉'),
    el('button', {on: {click: () => row.previousElementSibling && row.parentNode.insertBefore(row, row.previousElementSibling)}}, '↑'),
    el('button', {on: {click: () => row.remove()}}, '✕')));
  row.read = () => ({id: sel.value, seconds: Number(sec.value) || 30, params: prm.value.trim() ? JSON.parse(prm.value) : {}});
  $('#pl-table tbody').append(row);
}
$('#pl-add').addEventListener('click', () => addPlaylistRow());
$('#pl-save').addEventListener('click', () => {
  let items;
  try { items = [...$('#pl-table tbody').children].map(r => r.read()); } catch { return fail(new Error('Paramètres : JSON invalide')); }
  saveConfig({playlist: {enabled: $('#pl-enabled').checked, shuffle: $('#pl-shuffle').checked, items}}, 'Playlist enregistrée');
});

// ---------------- Lua
async function loadLuaList() {
  try {
    const r = await api('/api/files/scripts');
    const s = $('#lua-files');
    s.innerHTML = '<option value="">— charger un script —</option>';
    r.files.forEach(f => s.append(el('option', {value: f.name}, f.name)));
  } catch (e) { fail(e); }
}
$('#lua-files').addEventListener('change', async e => {
  if (!e.target.value) return;
  try { $('#lua-src').value = await (await fetch('/api/files/scripts/' + e.target.value)).text(); } catch (err) { fail(err); }
});
$('#lua-src').addEventListener('keydown', e => {
  if (e.key !== 'Tab') return;
  e.preventDefault();
  const t = e.target, s = t.selectionStart;
  t.setRangeText('  ', s, t.selectionEnd, 'end');
});
$('#lua-run').addEventListener('click', async () => {
  const out = $('#lua-out');
  try {
    const r = await api('/api/lua/run', {method: 'POST', body: $('#lua-src').value});
    out.className = 'out ' + (r.ok ? 'ok' : 'err');
    out.textContent = r.ok ? 'Script lancé.' : r.error;
    if (r.ok) setTimeout(loadAnims, 300);
  } catch (e) { out.className = 'out err'; out.textContent = e.message; }
});
$('#lua-save').addEventListener('click', async () => {
  let name = prompt('Nom du script (lettres, chiffres, - et _) :', ($('#lua-files').value || 'mon_script.lua').replace(/\.lua$/, ''));
  if (!name) return;
  name = name.replace(/\.lua$/, '') + '.lua';
  try {
    await api('/api/files/scripts/' + name, {method: 'PUT', body: $('#lua-src').value});
    ok('Script enregistré : lua/' + name.replace(/\.lua$/, ''));
    loadLuaList();
    setTimeout(loadAnims, 300);
  } catch (e) { fail(e); }
});

// ---------------- fichiers
async function loadFiles() {
  const box = $('#files');
  box.innerHTML = '';
  const titles = {scripts: 'Scripts Lua (.lua)', frames: 'Animations enregistrées (.cube)', www: 'Interface web (remplace celle du firmware)'};
  for (const dir of ['scripts', 'frames', 'www']) {
    let r;
    try { r = await api('/api/files/' + dir); } catch (e) { fail(e); continue; }
    $('#fs-usage > div').style.width = Math.round((1 - r.free / r.total) * 100) + '%';
    $('#fs-usage').title = `${Math.round(r.free / 1024)} Ko libres sur ${Math.round(r.total / 1024)} Ko`;
    const input = el('input', {type: 'file', multiple: true});
    const tbl = el('table', {}, ...r.files.map(f => el('tr', {},
      el('td', {}, el('a', {href: `/api/files/${dir}/${f.name}`, download: f.name}, f.name)),
      el('td', {}, Math.ceil(f.size / 1024) + ' Ko'),
      el('td', {}, el('button', {on: {click: async () => {
        if (!confirm('Supprimer ' + f.name + ' ?')) return;
        try { await api(`/api/files/${dir}/${f.name}`, {method: 'DELETE'}); loadFiles(); loadAnims(); } catch (e) { fail(e); }
      }}}, 'Supprimer')))));
    box.append(el('div', {class: 'filedir'}, el('h3', {}, titles[dir]), tbl, input,
      el('button', {on: {click: async () => {
        for (const f of input.files) {
          try { await api(`/api/files/${dir}/${f.name}`, {method: 'PUT', body: f}); } catch (e) { fail(new Error(f.name + ' : ' + e.message)); return; }
        }
        ok('Envoyé'); loadFiles(); setTimeout(loadAnims, 300);
      }}}, 'Envoyer')));
  }
}

// ---------------- réglages
function renderSettings() {
  const f = $('#led-form');
  f.innerHTML = '';
  field(f, 'Luminosité (0-255)', 'led.brightness', 'number', {min: 0, max: 255, step: 1});
  field(f, 'Courant maximum (A)', 'led.maxCurrentA', 'number', {min: 1, max: 60, step: 0.5});
  field(f, 'Images par seconde', 'led.fps', 'number', {min: 10, max: 120, step: 1});
  field(f, 'Ordre des couleurs', 'led.colorOrder', 'select', {choices: ['GRB', 'RGB', 'BRG', 'RBG', 'GBR', 'BGR']});
  field(f, 'Gamma', 'led.gamma', 'number', {min: 1, max: 3, step: 0.1});
  field(f, 'Inverser les octets par paires (I2S)', 'led.swapPairs', 'bool');
  field(f, 'Animation au démarrage', 'startup', 'select', {choices: anims.list.map(a => a.id).concat(anims.list.some(a => a.id === config.startup) ? [] : [config.startup])});
  field(f, 'Nom réseau (mDNS)', 'hostname', 'text');
  $('#quick-bright').value = config.led.brightness;
}
$('#settings-save').addEventListener('click', () => saveConfig(collect($('#led-form')), 'Réglages enregistrés (broches et nom : au prochain redémarrage)'));
async function loadWifi() {
  try {
    const w = await api('/api/wifi');
    $('#wifi-status').textContent = w.connected ? `Connecté à « ${w.ssid} » — ${w.ip} (${w.rssi} dBm)` :
      (w.ap ? `Point d'accès « ${w.apSsid} » actif (192.168.4.1)` : 'Non connecté');
  } catch (e) { fail(e); }
}
$('#wifi-form').addEventListener('submit', async e => {
  e.preventDefault();
  const fd = new FormData(e.target);
  if (!confirm('Enregistrer ce réseau et redémarrer le cube ?')) return;
  try { await post('/api/wifi', {ssid: fd.get('ssid'), pass: fd.get('pass')}); ok('Redémarrage… reconnectez-vous sur le réseau choisi.'); } catch (err) { fail(err); }
});

// ---------------- système
async function loadInfo() {
  try {
    const i = await api('/api/info');
    const rows = [['Version', i.version], ['Compilé le', i.build], ['ESP-IDF', i.idf], ['Flash', (i.flashSize / 1048576) + ' Mo'],
      ['Mémoire libre', Math.round(i.freeHeap / 1024) + ' Ko (min ' + Math.round(i.minFreeHeap / 1024) + ' Ko)'],
      ['Fichiers', Math.round(i.fsUsed / 1024) + ' / ' + Math.round(i.fsTotal / 1024) + ' Ko'],
      ['IMU', i.imu], ['Micro', i.mic], ['Démarrages', i.bootCount], ['Dernier redémarrage', i.resetReason]];
    $('#info').innerHTML = '';
    rows.forEach(([k, v]) => $('#info').append(el('tr', {}, el('th', {}, k), el('td', {}, String(v)))));
  } catch (e) { fail(e); }
}
$('#ota-send').addEventListener('click', () => {
  const f = $('#ota-file').files[0];
  if (!f) return;
  const x = new XMLHttpRequest();
  x.open('POST', '/api/ota');
  x.upload.onprogress = e => { $('#ota-progress > div').style.width = Math.round(e.loaded / e.total * 100) + '%'; };
  x.onload = () => {
    if (x.status === 200) ok('Firmware envoyé, redémarrage…');
    else { try { fail(new Error(JSON.parse(x.responseText).error)); } catch { fail(new Error(x.responseText)); } }
  };
  x.onerror = () => fail(new Error('Envoi interrompu'));
  x.send(f);
});
$('#cfg-download').addEventListener('click', async () => {
  const blob = new Blob([JSON.stringify(await api('/api/config'), null, 2)], {type: 'application/json'});
  el('a', {href: URL.createObjectURL(blob), download: 'cube-config.json'}).click();
});
$('#cfg-restore').addEventListener('change', async e => {
  const f = e.target.files[0];
  if (!f) return;
  try { config = await api('/api/config', {method: 'POST', body: await f.text()}); ok('Configuration restaurée'); renderAll(); } catch (err) { fail(err); }
});
$('#reboot').addEventListener('click', () => confirm('Redémarrer le cube ?') && post('/api/reboot', {}).then(() => ok('Redémarrage…')).catch(fail));

// ---------------- démarrage
function renderAll() { renderSensorForms(); renderMapping(); renderSettings(); renderPlaylist(); }
(async () => {
  Preview.init($('#preview'));
  try { config = await api('/api/config'); } catch (e) { fail(e); return; }
  await loadAnims();
  renderAll();
  connect();
})();
