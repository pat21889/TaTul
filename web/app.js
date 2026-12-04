// TaTul Dashboard: อ่านค่า ESP32 จาก NETPIE 2020 Shadow ผ่าน REST และสั่ง LED
// ห่อทั้งไฟล์ไว้ใน IIFE เพื่อไม่ให้มีตัวแปร global (เช่น history ที่จะชนกับ window.history)
(() => {
  'use strict';

  const API_BASE = 'https://api.netpie.io/v2/device';
  const MAX_POINTS = 60;
  const MOCK_POLL_MS = 1000;
  const LED_REFRESH_DELAY_MS = 800;
  const FETCH_TIMEOUT_MS = 8000;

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
    const light = 2000 + 1200 * Math.sin(t / 12) + noise(150);
    return {
      data: {
        temp: 28 + 2 * Math.sin(t / 20) + noise(0.4),
        hum: 60 + 8 * Math.sin(t / 35) + noise(1.5),
        light: Math.round(Math.min(4095, Math.max(0, light))),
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

  // คืนค่า { data: { temp, hum, light, led }, modified: timestamp (ms) }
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
  const el = {
    connDot: $('conn-dot'),
    connText: $('conn-text'),
    temp: $('temp'),
    hum: $('hum'),
    light: $('light'),
    ledOn: $('led-on'),
    ledOff: $('led-off'),
    ledState: $('led-state'),
    ledMsg: $('led-msg'),
    mode: $('mode'),
    device: $('device'),
    updated: $('updated'),
    chart: $('chart'),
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

  function toLed(v) {
    if (v === true || v === 1 || v === 'on') return true;
    if (v === false || v === 0 || v === 'off') return false;
    return null;
  }

  // ---------- กราฟ (canvas) ----------

  const tempPoints = [];
  const ctx = el.chart.getContext('2d');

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
    ctx.font = '12px system-ui, sans-serif';

    if (tempPoints.length === 0) {
      ctx.fillStyle = '#9aa5b1';
      ctx.textAlign = 'center';
      ctx.textBaseline = 'middle';
      ctx.fillText('ยังไม่มีข้อมูล', w / 2, h / 2);
      return;
    }

    const pad = { top: 10, right: 10, bottom: 10, left: 44 };
    const plotW = w - pad.left - pad.right;
    const plotH = h - pad.top - pad.bottom;

    let min = Math.min(...tempPoints);
    let max = Math.max(...tempPoints);
    if (max - min < 1) {
      const mid = (max + min) / 2;
      min = mid - 0.5;
      max = mid + 0.5;
    }
    const margin = (max - min) * 0.1;
    min -= margin;
    max += margin;

    const yOf = (v) => pad.top + ((max - v) / (max - min)) * plotH;
    // จุดล่าสุดอยู่ขอบขวาเสมอ ข้อมูลเก่าเลื่อนไปทางซ้าย
    const offset = MAX_POINTS - tempPoints.length;
    const xOf = (i) => pad.left + ((offset + i) / (MAX_POINTS - 1)) * plotW;

    // เส้นกริด 3 เส้น (บน / กลาง / ล่าง) พร้อมตัวเลข
    ctx.lineWidth = 1;
    ctx.strokeStyle = '#e4e7eb';
    ctx.fillStyle = '#7b8794';
    ctx.textAlign = 'right';
    ctx.textBaseline = 'middle';
    [max, (max + min) / 2, min].forEach((v) => {
      const y = Math.round(yOf(v)) + 0.5;
      ctx.beginPath();
      ctx.moveTo(pad.left, y);
      ctx.lineTo(w - pad.right, y);
      ctx.stroke();
      ctx.fillText(v.toFixed(1), pad.left - 8, y);
    });

    // เส้นอุณหภูมิ
    ctx.lineWidth = 2;
    ctx.lineJoin = 'round';
    ctx.strokeStyle = '#e8590c';
    ctx.beginPath();
    tempPoints.forEach((v, i) => {
      if (i === 0) ctx.moveTo(xOf(i), yOf(v));
      else ctx.lineTo(xOf(i), yOf(v));
    });
    ctx.stroke();

    // จุดล่าสุด
    const last = tempPoints.length - 1;
    ctx.fillStyle = '#e8590c';
    ctx.beginPath();
    ctx.arc(xOf(last), yOf(tempPoints[last]), 3.5, 0, Math.PI * 2);
    ctx.fill();
  }

  // ---------- refresh ----------

  let lastModified = null;
  let requestSeq = 0;
  let appliedSeq = 0;

  function render({ data, modified }) {
    const temp = toNumber(data.temp);
    el.temp.textContent = fmt(temp, 1);
    el.hum.textContent = fmt(toNumber(data.hum), 1);
    el.light.textContent = fmt(toNumber(data.light), 0);

    const led = toLed(data.led);
    el.ledState.textContent = 'สถานะ: ' + (led === null ? '-' : led ? 'ON' : 'OFF');
    el.ledState.classList.toggle('on', led === true);

    el.updated.textContent = modified ? new Date(modified).toLocaleString('th-TH') : '-';

    // เพิ่มจุดในกราฟเฉพาะตอนที่ shadow มีการอัปเดตใหม่
    if (modified !== lastModified) {
      lastModified = modified;
      if (temp !== null) {
        tempPoints.push(temp);
        if (tempPoints.length > MAX_POINTS) tempPoints.shift();
        drawChart();
      }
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
  if (MOCK) {
    setStatus('mock', 'โหมดจำลอง (MOCK)');
    console.info('TaTul: ใช้โหมด MOCK (mock: true หรือยังไม่ได้ตั้ง clientId/token ใน config.js)');
  }

  el.ledOn.addEventListener('click', () => onLedClick(true));
  el.ledOff.addEventListener('click', () => onLedClick(false));
  window.addEventListener('resize', drawChart);
  drawChart();

  const pollMs = MOCK ? MOCK_POLL_MS : cfg.pollMs;
  (async function poll() {
    await refresh();
    setTimeout(poll, pollMs);
  })();
})();
