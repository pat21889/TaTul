// TaTul Dashboard: อ่านค่า ESP32 (MPU6050, KY-002, KY-004) จาก NETPIE 2020 Shadow ผ่าน REST และสั่ง LED
// ห่อทั้งไฟล์ไว้ใน IIFE เพื่อไม่ให้มีตัวแปร global (เช่น history ที่จะชนกับ window.history)
(() => {
  'use strict';

  const API_BASE = 'https://api.netpie.io/v2/device';
  const MAX_POINTS = 60;
  const MOCK_POLL_MS = 1000;
  const LED_REFRESH_DELAY_MS = 800;
  const FETCH_TIMEOUT_MS = 8000;
  const STRIP_LEN = 30; // จำนวนช่องในแถบประวัติการสั่น/การกด
  const ACCEL_RANGE = 12; // m/s² ที่ขอบแถบ (ประมาณ 1.2 g)
  const GYRO_RANGE = 250; // °/s ที่ขอบแถบ (ช่วงวัดเริ่มต้นของ MPU6050)
  const TILT_RANGE = 45; // องศาที่ขอบวงวัดความเอียง
  const LEVEL_RADIUS = 80; // รัศมีวงนอกใน SVG (หน่วยเดียวกับ viewBox)
  const RAD_TO_DEG = 180 / Math.PI;

  const DEFAULTS = {
    clientId: '',
    token: '',
    boardAlias: 'esp32',
    ledTopic: 'led',
    pollMs: 2000,
    staleAfterSec: 30,
    mock: false,
  };

  // window.NETPIE_CONFIG มาจาก config.js (ถ้าไม่มีไฟล์ก็จะเป็น undefined และใช้ค่า default)
  const cfg = Object.assign({}, DEFAULTS, window.NETPIE_CONFIG);

  // ค่าว่าง หรือยังเป็นข้อความตัวอย่างจาก config.example.js (YOUR_...)
  const isPlaceholder = (v) => typeof v !== 'string' || v.trim() === '' || v.startsWith('YOUR_');
  const MOCK = cfg.mock === true || isPlaceholder(cfg.clientId) || isPlaceholder(cfg.token);

  // ---------- แหล่งข้อมูล: MOCK ----------

  let mockLed = false;

  function mockShadow() {
    const t = Date.now() / 1000;
    const noise = (amp) => (Math.random() - 0.5) * amp;
    const G = 9.81;
    // จำลองบอร์ดที่ถูกเอียงไปมาช้า ๆ (มุมเป็น rad)
    const roll = 0.5 * Math.sin(t / 9);
    const pitch = 0.35 * Math.sin(t / 13);
    return {
      data: {
        ax: -G * Math.sin(pitch) + noise(0.1),
        ay: G * Math.cos(pitch) * Math.sin(roll) + noise(0.1),
        az: G * Math.cos(pitch) * Math.cos(roll) + noise(0.1),
        gx: 3.2 * Math.cos(t / 9) + noise(0.6),
        gy: 1.5 * Math.cos(t / 13) + noise(0.6),
        gz: noise(0.6),
        vib: Math.random() < 0.15,
        btn: Math.random() < 0.08,
        led: mockLed,
      },
      modified: Date.now(),
    };
  }

  // ---------- แหล่งข้อมูล: NETPIE REST ----------

  async function netpieFetch(path, options = {}) {
    const ctrl = new AbortController();
    const timer = setTimeout(() => ctrl.abort(), FETCH_TIMEOUT_MS);
    try {
      const res = await fetch(API_BASE + path, {
        ...options,
        headers: {
          Authorization: `Device ${cfg.clientId}:${cfg.token}`,
          ...options.headers,
        },
        signal: ctrl.signal,
      });
      if (!res.ok) throw new Error(`NETPIE ตอบกลับ HTTP ${res.status} ที่ ${path}`);
      return res;
    } finally {
      clearTimeout(timer);
    }
  }

  // ---------- API ที่ส่วนอื่นเรียกใช้ (ไม่ต้องรู้ว่าเป็น MOCK หรือ NETPIE) ----------

  // คืนค่า { data: { ax, ay, az, gx, gy, gz, vib, btn, led }, modified: timestamp (ms) }
  async function getSensor() {
    if (MOCK) return mockShadow();
    const res = await netpieFetch('/shadow/data?alias=' + encodeURIComponent(cfg.boardAlias));
    const json = await res.json();
    return { data: json.data || {}, modified: json.modified };
  }

  async function setLed(on) {
    if (MOCK) {
      mockLed = on;
      return;
    }
    await netpieFetch('/message?topic=' + encodeURIComponent(cfg.ledTopic), {
      method: 'PUT',
      headers: { 'Content-Type': 'text/plain' },
      body: on ? 'on' : 'off',
    });
  }

  // ---------- DOM ----------

  const $ = (id) => document.getElementById(id);
  const axisView = (id) => ({ value: $(id), fill: $(id + '-bar') });
  const el = {
    connDot: $('conn-dot'),
    connText: $('conn-text'),
    accel: ['ax', 'ay', 'az'].map(axisView),
    gyro: ['gx', 'gy', 'gz'].map(axisView),
    vib: { card: $('vib-card'), value: $('vib'), last: $('vib-last'), strip: $('vib-strip') },
    btn: { card: $('btn-card'), value: $('btn'), last: $('btn-last'), strip: $('btn-strip') },
    tiltDot: $('tilt-dot'),
    roll: $('roll'),
    pitch: $('pitch'),
    ledCard: $('led-card'),
    ledTopic: $('led-topic'),
    ledOn: $('led-on'),
    ledOff: $('led-off'),
    ledState: $('led-state'),
    ledMsg: $('led-msg'),
    mode: $('mode'),
    device: $('device'),
    updated: $('updated'),
    updatedAgo: $('updated-ago'),
    chart: $('chart'),
    tip: $('chart-tip'),
    tipTime: $('tip-time'),
    tipVals: [$('tip-x'), $('tip-y'), $('tip-z')],
    tableView: $('table-view'),
    table: $('chart-table'),
  };

  // state: 'online' (เขียว) | 'mock' (ส้ม) | 'offline' (แดง)
  function setStatus(state, text) {
    el.connDot.className = 'dot ' + state;
    el.connText.textContent = text;
  }

  // แปลงค่าจาก shadow เป็นตัวเลข ถ้าไม่มีหรือไม่ใช่ตัวเลขคืน null (แสดงเป็น "-")
  function toNumber(v) {
    const n = typeof v === 'string' ? parseFloat(v) : v;
    return typeof n === 'number' && Number.isFinite(n) ? n : null;
  }

  function fmt(n, digits) {
    return n === null ? '-' : n.toFixed(digits);
  }

  // ค่า true/false จาก shadow (led, vib, btn) ถ้าไม่มีหรืออ่านไม่ได้คืน null
  function toBool(v) {
    if (v === true || v === 1 || v === 'on') return true;
    if (v === false || v === 0 || v === 'off') return false;
    return null;
  }

  const timeText = (ms) => new Date(ms).toLocaleTimeString('th-TH');

  // ---------- MPU6050: ตัวเลข + แถบจากศูนย์กลาง ----------

  function renderAxes(views, values, digits, range) {
    values.forEach((v, i) => {
      views[i].value.textContent = fmt(v, digits);
      // ครึ่งความกว้างแถบ = ค่า range, ค่าที่เกินจะหยุดที่ขอบ
      const half = v === null ? 0 : (Math.max(-1, Math.min(1, v / range)) * 50);
      views[i].fill.style.left = (half < 0 ? 50 + half : 50) + '%';
      views[i].fill.style.width = Math.abs(half) + '%';
    });
  }

  // ---------- ความเอียง (คำนวณจากความเร่ง ใช้ได้ตอนบอร์ดไม่ได้ถูกเขย่า) ----------

  function renderTilt([ax, ay, az]) {
    if (ax === null || ay === null || az === null) {
      el.roll.textContent = '-';
      el.pitch.textContent = '-';
      el.tiltDot.classList.add('missing');
      return;
    }
    const roll = Math.atan2(ay, az) * RAD_TO_DEG;
    const pitch = Math.atan2(-ax, Math.hypot(ay, az)) * RAD_TO_DEG;
    el.roll.textContent = roll.toFixed(1) + '°';
    el.pitch.textContent = pitch.toFixed(1) + '°';
    const toPos = (deg) => (Math.max(-TILT_RANGE, Math.min(TILT_RANGE, deg)) / TILT_RANGE) * LEVEL_RADIUS;
    el.tiltDot.style.transform = `translate(${toPos(roll)}px, ${-toPos(pitch)}px)`;
    el.tiltDot.classList.remove('missing');
  }

  // ---------- KY-002 / KY-004 ----------

  function makeStrip(container) {
    for (let i = 0; i < STRIP_LEN; i++) container.appendChild(document.createElement('span'));
    return { cells: Array.from(container.children), values: [] };
  }

  const strips = { vib: makeStrip(el.vib.strip), btn: makeStrip(el.btn.strip) };

  function pushStrip(strip, active) {
    strip.values.push(active === true);
    if (strip.values.length > STRIP_LEN) strip.values.shift();
    const offset = STRIP_LEN - strip.values.length;
    strip.cells.forEach((cell, i) => {
      cell.classList.toggle('seen', i >= offset);
      cell.classList.toggle('on', i >= offset && strip.values[i - offset]);
    });
  }

  // แสดงสถานะ, เติมแถบ 30 รอบล่าสุด และจำเวลาล่าสุดที่บอร์ดรายงานว่าเกิดเหตุการณ์
  function renderEvent(view, strip, active, onText, offText, isNew, modified) {
    view.value.textContent = active === null ? '-' : active ? onText : offText;
    view.card.classList.toggle('active', active === true);
    if (!isNew) return;
    pushStrip(strip, active);
    if (active && modified) view.last.textContent = timeText(modified);
  }

  // ---------- กราฟความเร่ง (canvas) ----------

  const accelPoints = []; // แต่ละจุดคือ { t: เวลา (ms), v: [ax, ay, az] }
  let hoverIdx = null; // จุดที่ชี้เมาส์/เลือกด้วยคีย์บอร์ดอยู่
  let geom = null; // ตำแหน่งที่วาดล่าสุด ใช้หาจุดที่ใกล้เมาส์

  const ctx = el.chart.getContext('2d');
  const rootStyle = getComputedStyle(document.documentElement);
  const cssVar = (name) => rootStyle.getPropertyValue(name).trim();
  const SERIES = [
    { name: 'X', color: cssVar('--series-1') },
    { name: 'Y', color: cssVar('--series-2') },
    { name: 'Z', color: cssVar('--series-3') },
  ];
  const INK = { grid: cssVar('--hairline'), axis: cssVar('--axis'), text: cssVar('--ink-2'), surface: cssVar('--surface') };
  const FONT = getComputedStyle(document.body).fontFamily;

  // ขนาดช่องกริดแบบเลขกลม ๆ: 1, 2, 2.5, 5 × 10^n
  function niceStep(raw) {
    const p = Math.pow(10, Math.floor(Math.log10(raw)));
    const f = raw / p;
    return (f <= 1 ? 1 : f <= 2 ? 2 : f <= 2.5 ? 2.5 : f <= 5 ? 5 : 10) * p;
  }

  // เส้นกริด 3 เส้นที่เป็นเลขกลมและครอบข้อมูลทั้งหมด
  function niceTicks(min, max) {
    if (max - min < 1) {
      const mid = (max + min) / 2;
      min = mid - 0.5;
      max = mid + 0.5;
    }
    let step = niceStep((max - min) / 2);
    let lo = Math.floor(min / step) * step;
    while (lo + 2 * step < max) {
      step = niceStep(step * 1.01);
      lo = Math.floor(min / step) * step;
    }
    return [lo, lo + step, lo + 2 * step];
  }

  const tickText = (v) => String(Math.abs(v) < 1e-9 ? 0 : +v.toFixed(2));

  function dot(x, y, color) {
    ctx.fillStyle = INK.surface;
    ctx.beginPath();
    ctx.arc(x, y, 6, 0, Math.PI * 2);
    ctx.fill();
    ctx.fillStyle = color;
    ctx.beginPath();
    ctx.arc(x, y, 4, 0, Math.PI * 2);
    ctx.fill();
  }

  function drawChart() {
    const canvas = el.chart;
    const dpr = window.devicePixelRatio || 1;
    const w = canvas.clientWidth;
    const h = canvas.clientHeight;
    const pw = Math.round(w * dpr);
    const ph = Math.round(h * dpr);
    if (canvas.width !== pw || canvas.height !== ph) {
      canvas.width = pw;
      canvas.height = ph;
    }
    ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
    ctx.clearRect(0, 0, w, h);

    if (accelPoints.length === 0) {
      geom = null;
      ctx.font = `13px ${FONT}`;
      ctx.fillStyle = INK.text;
      ctx.textAlign = 'center';
      ctx.textBaseline = 'middle';
      ctx.fillText('ยังไม่มีข้อมูล', w / 2, h / 2);
      return;
    }

    const pad = { top: 10, right: 30, bottom: 10, left: 40 };
    const plotW = w - pad.left - pad.right;
    const plotH = h - pad.top - pad.bottom;
    const all = accelPoints.flatMap((p) => p.v);
    const ticks = niceTicks(Math.min(...all), Math.max(...all));
    const lo = ticks[0];
    const hi = ticks[2];
    const yOf = (v) => pad.top + ((hi - v) / (hi - lo)) * plotH;
    // จุดล่าสุดอยู่ขอบขวาเสมอ ข้อมูลเก่าเลื่อนไปทางซ้าย
    const offset = MAX_POINTS - accelPoints.length;
    const xOf = (i) => pad.left + ((offset + i) / (MAX_POINTS - 1)) * plotW;
    geom = { pad, plotW, offset, xOf, w };

    // เส้นกริด 3 เส้นพร้อมตัวเลข (เส้นที่ค่า 0 เข้มกว่าเล็กน้อย)
    ctx.lineWidth = 1;
    ctx.font = `12px ${FONT}`;
    ctx.textAlign = 'right';
    ctx.textBaseline = 'middle';
    ctx.fillStyle = INK.text;
    ticks.forEach((v) => {
      const y = Math.round(yOf(v)) + 0.5;
      ctx.strokeStyle = Math.abs(v) < 1e-9 ? INK.axis : INK.grid;
      ctx.beginPath();
      ctx.moveTo(pad.left, y);
      ctx.lineTo(w - pad.right, y);
      ctx.stroke();
      ctx.fillText(tickText(v), pad.left - 8, y);
    });

    // เส้นตั้งตรงจุดที่ชี้อยู่
    if (hoverIdx !== null) {
      const x = Math.round(xOf(hoverIdx)) + 0.5;
      ctx.strokeStyle = INK.axis;
      ctx.beginPath();
      ctx.moveTo(x, pad.top);
      ctx.lineTo(x, h - pad.bottom);
      ctx.stroke();
    }

    // เส้น X / Y / Z
    ctx.lineWidth = 2;
    ctx.lineJoin = 'round';
    ctx.lineCap = 'round';
    SERIES.forEach((s, k) => {
      ctx.strokeStyle = s.color;
      ctx.beginPath();
      accelPoints.forEach((p, i) => {
        if (i === 0) ctx.moveTo(xOf(i), yOf(p.v[k]));
        else ctx.lineTo(xOf(i), yOf(p.v[k]));
      });
      ctx.stroke();
    });

    // จุดปลายเส้น + ชื่อแกนต่อท้าย (ข้ามชื่อที่จะซ้อนกัน เพราะมีคำอธิบายสีอยู่แล้ว)
    const last = accelPoints.length - 1;
    const ends = SERIES.map((s, k) => ({ s, y: yOf(accelPoints[last].v[k]) }));
    ends.forEach((e) => dot(xOf(last), e.y, e.s.color));
    ctx.font = `600 12px ${FONT}`;
    ctx.textAlign = 'left';
    ctx.fillStyle = INK.text;
    ends.forEach((e, k) => {
      const clash = ends.some((o, j) => j !== k && Math.abs(o.y - e.y) < 14);
      if (!clash) ctx.fillText(e.s.name, xOf(last) + 10, e.y);
    });

    if (hoverIdx !== null) {
      SERIES.forEach((s, k) => dot(xOf(hoverIdx), yOf(accelPoints[hoverIdx].v[k]), s.color));
      showTip();
    }
  }

  function showTip() {
    const p = accelPoints[hoverIdx];
    el.tipTime.textContent = timeText(p.t);
    p.v.forEach((v, k) => { el.tipVals[k].textContent = v.toFixed(2); });
    el.tip.hidden = false;
    const x = geom.xOf(hoverIdx);
    const tw = el.tip.offsetWidth;
    const left = x + 14 + tw > geom.w ? x - 14 - tw : x + 14;
    el.tip.style.transform = `translate(${left}px, 8px)`;
  }

  function setHover(i) {
    if (i === hoverIdx) return;
    hoverIdx = i;
    if (i === null) el.tip.hidden = true;
    drawChart();
  }

  function indexAt(clientX) {
    if (!geom) return null;
    const rect = el.chart.getBoundingClientRect();
    const slot = Math.round(((clientX - rect.left - geom.pad.left) / geom.plotW) * (MAX_POINTS - 1));
    return Math.max(0, Math.min(accelPoints.length - 1, slot - geom.offset));
  }

  el.chart.addEventListener('pointermove', (e) => setHover(indexAt(e.clientX)));
  el.chart.addEventListener('pointerdown', (e) => setHover(indexAt(e.clientX)));
  el.chart.addEventListener('pointerleave', () => setHover(null));
  el.chart.addEventListener('blur', () => setHover(null));
  el.chart.addEventListener('keydown', (e) => {
    const last = accelPoints.length - 1;
    if (last < 0) return;
    const cur = hoverIdx === null ? last + 1 : hoverIdx;
    if (e.key === 'ArrowLeft') setHover(Math.max(0, cur - 1));
    else if (e.key === 'ArrowRight') setHover(Math.min(last, cur + 1));
    else if (e.key === 'Escape') setHover(null);
    else return;
    e.preventDefault();
  });

  function pushPoint(t, v) {
    accelPoints.push({ t, v });
    if (accelPoints.length > MAX_POINTS) {
      accelPoints.shift();
      // ให้ tooltip ยังชี้จุดเดิมที่เลื่อนไปทางซ้าย
      if (hoverIdx !== null) {
        hoverIdx = hoverIdx > 0 ? hoverIdx - 1 : null;
        if (hoverIdx === null) el.tip.hidden = true;
      }
    }
    drawChart();
    renderTable();
  }

  // ตารางแทนกราฟ (ใหม่สุดอยู่บน) สร้างเฉพาะตอนเปิดดู
  function renderTable() {
    if (!el.tableView.open) return;
    const rows = accelPoints.slice().reverse().map((p) => {
      const tr = document.createElement('tr');
      [timeText(p.t), ...p.v.map((v) => v.toFixed(2))].forEach((text) => {
        const td = document.createElement('td');
        td.textContent = text;
        tr.appendChild(td);
      });
      return tr;
    });
    el.table.replaceChildren(...rows);
  }

  el.tableView.addEventListener('toggle', renderTable);

  // ---------- refresh ----------

  let lastModified = null;
  let requestSeq = 0;
  let appliedSeq = 0;

  function renderAgo() {
    if (!Number.isFinite(lastModified)) {
      el.updatedAgo.textContent = '';
      return;
    }
    const s = Math.max(0, Math.round((Date.now() - lastModified) / 1000));
    if (s < 3) el.updatedAgo.textContent = 'เมื่อสักครู่';
    else if (s < 60) el.updatedAgo.textContent = `${s} วินาทีที่แล้ว`;
    else if (s < 3600) el.updatedAgo.textContent = `${Math.floor(s / 60)} นาทีที่แล้ว`;
    else el.updatedAgo.textContent = `${Math.floor(s / 3600)} ชั่วโมงที่แล้ว`;
  }

  function render({ data, modified }) {
    const accel = ['ax', 'ay', 'az'].map((k) => toNumber(data[k]));
    const gyro = ['gx', 'gy', 'gz'].map((k) => toNumber(data[k]));
    renderAxes(el.accel, accel, 2, ACCEL_RANGE);
    renderAxes(el.gyro, gyro, 1, GYRO_RANGE);
    renderTilt(accel);

    // shadow มีการอัปเดตใหม่ตั้งแต่รอบก่อนหรือไม่
    const isNew = modified !== lastModified;
    lastModified = modified;

    renderEvent(el.vib, strips.vib, toBool(data.vib), 'สั่น!', 'ปกติ', isNew, modified);
    renderEvent(el.btn, strips.btn, toBool(data.btn), 'กด', 'ไม่ได้กด', isNew, modified);

    const led = toBool(data.led);
    el.ledState.textContent = 'สถานะ: ' + (led === null ? '-' : led ? 'ON' : 'OFF');
    el.ledCard.classList.toggle('on', led === true);

    el.updated.textContent = modified ? new Date(modified).toLocaleString('th-TH') : '-';
    renderAgo();

    // เพิ่มจุดในกราฟเฉพาะตอนที่ shadow มีการอัปเดตใหม่
    if (isNew && accel.every((v) => v !== null)) {
      pushPoint(Number.isFinite(modified) ? modified : Date.now(), accel);
    }

    if (MOCK) {
      setStatus('mock', 'โหมดจำลอง (MOCK)');
    } else if (!modified || Date.now() - modified > cfg.staleAfterSec * 1000) {
      setStatus('offline', 'บอร์ดไม่ได้ส่งข้อมูลมาสักพัก');
    } else {
      setStatus('online', 'ออนไลน์ (NETPIE)');
    }
  }

  async function refresh() {
    // กันผลลัพธ์เก่ามาทับผลลัพธ์ใหม่ เมื่อ refresh จากการกดปุ่มซ้อนกับรอบ polling
    const seq = ++requestSeq;
    try {
      const shadow = await getSensor();
      if (seq < appliedSeq) return;
      appliedSeq = seq;
      render(shadow);
    } catch (err) {
      if (seq < appliedSeq) return;
      appliedSeq = seq;
      console.error('เชื่อมต่อ NETPIE ไม่ได้:', err);
      setStatus('offline', 'เชื่อมต่อ NETPIE ไม่ได้');
    }
  }

  // ---------- ปุ่ม LED ----------

  function setLedButtonsDisabled(disabled) {
    el.ledOn.disabled = disabled;
    el.ledOff.disabled = disabled;
  }

  async function onLedClick(on) {
    setLedButtonsDisabled(true);
    el.ledMsg.classList.remove('error');
    el.ledMsg.textContent = 'กำลังส่ง...';
    try {
      await setLed(on);
    } catch (err) {
      console.error('ส่งคำสั่ง LED ไม่สำเร็จ:', err);
      el.ledMsg.classList.add('error');
      el.ledMsg.textContent = 'ส่งคำสั่งไม่สำเร็จ';
      setLedButtonsDisabled(false);
      return;
    }
    // รอให้บอร์ดรับคำสั่งและอัปเดต shadow ก่อน แล้วค่อยอ่านสถานะ LED จริงจาก shadow
    setTimeout(async () => {
      await refresh();
      el.ledMsg.textContent = '';
      setLedButtonsDisabled(false);
    }, LED_REFRESH_DELAY_MS);
  }

  // ---------- เริ่มทำงาน ----------

  el.mode.textContent = MOCK ? 'MOCK' : 'NETPIE';
  el.mode.classList.add(MOCK ? 'mock' : 'netpie');
  el.device.textContent = cfg.boardAlias;
  el.ledTopic.textContent = '@msg/' + cfg.ledTopic;
  if (MOCK) {
    setStatus('mock', 'โหมดจำลอง (MOCK)');
    console.info('TaTul: ใช้โหมด MOCK (mock: true หรือยังไม่ได้ตั้ง clientId/token ใน config.js)');
  }

  el.ledOn.addEventListener('click', () => onLedClick(true));
  el.ledOff.addEventListener('click', () => onLedClick(false));
  window.addEventListener('resize', drawChart);
  drawChart();
  setInterval(renderAgo, 1000);

  const pollMs = MOCK ? MOCK_POLL_MS : cfg.pollMs;
  (async function poll() {
    await refresh();
    setTimeout(poll, pollMs);
  })();
})();
