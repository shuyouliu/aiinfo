'use strict';

const SHADOW_MARGIN = 48;
const WEEK = ['星期日', '星期一', '星期二', '星期三', '星期四', '星期五', '星期六'];

const cardEl = document.getElementById('card');
const timeEl = document.getElementById('time');
const dateEl = document.getElementById('date');

let state = {
  showSeconds: true,
  showDate: true,
  theme: 'dark',
  opacity: 0.68,
  scale: 1
};

let lastKey = '';
let lastSize = '';
let dragSession = null;

function pad(value) {
  return value < 10 ? '0' + value : String(value);
}

function tick(force) {
  const now = new Date();
  const hh = pad(now.getHours());
  const mm = pad(now.getMinutes());
  const ss = pad(now.getSeconds());

  const timeText = state.showSeconds ? hh + ':' + mm + ':' + ss : hh + ':' + mm;
  const dateText =
    now.getFullYear() +
    '-' +
    pad(now.getMonth() + 1) +
    '-' +
    pad(now.getDate()) +
    ' ' +
    WEEK[now.getDay()];

  const key = timeText + '|' + dateText + '|' + state.showDate;
  if (!force && key === lastKey) {
    return;
  }
  lastKey = key;

  if (timeEl.textContent !== timeText) {
    timeEl.textContent = timeText;
  }
  if (dateEl.textContent !== dateText) {
    dateEl.textContent = dateText;
  }
}

function reportSize() {
  const rect = cardEl.getBoundingClientRect();
  const size = {
    w: Math.ceil(rect.width) + SHADOW_MARGIN,
    h: Math.ceil(rect.height) + SHADOW_MARGIN
  };
  const key = size.w + 'x' + size.h;
  if (key === lastSize) {
    return;
  }
  lastSize = key;
  window.api.resize(size);
}

function applyState(next) {
  state = Object.assign({}, state, next);

  const root = document.documentElement;
  root.style.setProperty('--alpha', String(state.opacity));
  root.style.setProperty('--scale', String(state.scale));
  root.setAttribute('data-theme', state.theme === 'light' ? 'light' : 'dark');

  dateEl.hidden = !state.showDate;

  tick(true);
  requestAnimationFrame(reportSize);
}

window.api.getState().then(applyState);
window.api.onState(applyState);

setInterval(() => tick(false), 200);

window.addEventListener('resize', () => requestAnimationFrame(reportSize));

if (document.fonts && document.fonts.ready) {
  document.fonts.ready.then(() => {
    lastSize = '';
    reportSize();
  });
}

window.addEventListener('contextmenu', (event) => {
  event.preventDefault();
  window.api.showMenu();
});

cardEl.addEventListener('pointerdown', (event) => {
  if (event.button !== 0) {
    return;
  }
  dragSession = { x: event.screenX, y: event.screenY };
  cardEl.classList.add('dragging');
  try {
    cardEl.setPointerCapture(event.pointerId);
  } catch (err) {
    // 忽略不支持捕获的环境
  }
});

cardEl.addEventListener('pointermove', (event) => {
  if (!dragSession) {
    return;
  }
  const dx = event.screenX - dragSession.x;
  const dy = event.screenY - dragSession.y;
  if (dx === 0 && dy === 0) {
    return;
  }
  dragSession.x = event.screenX;
  dragSession.y = event.screenY;
  window.api.dragBy({ dx: dx, dy: dy });
});

function endDrag(event) {
  if (!dragSession) {
    return;
  }
  dragSession = null;
  cardEl.classList.remove('dragging');
  try {
    cardEl.releasePointerCapture(event.pointerId);
  } catch (err) {
    // 忽略
  }
  window.api.dragEnd();
}

cardEl.addEventListener('pointerup', endDrag);
cardEl.addEventListener('pointercancel', endDrag);
window.addEventListener('blur', () => {
  if (dragSession) {
    dragSession = null;
    cardEl.classList.remove('dragging');
    window.api.dragEnd();
  }
});
