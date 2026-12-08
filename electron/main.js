'use strict';

const { app, BrowserWindow, ipcMain, Menu, Tray, nativeImage, screen } = require('electron');
const path = require('path');
const fs = require('fs');

// 免安装（portable）运行时，把配置放到 exe 同目录，方便整个文件夹拷走
if (process.env.PORTABLE_EXECUTABLE_DIR) {
  try {
    app.setPath('userData', path.join(process.env.PORTABLE_EXECUTABLE_DIR, 'FloatClock-data'));
  } catch (err) {
    // 目录不可写时仍使用默认的 AppData 路径
  }
}

const DEFAULTS = {
  alwaysOnTop: true,
  clickThrough: false,
  showSeconds: true,
  showDate: true,
  theme: 'dark',
  opacity: 0.68,
  scale: 1,
  x: null,
  y: null,
  autoStart: false
};

const SCALES = [
  { label: '小', value: 0.74 },
  { label: '中', value: 1 },
  { label: '大', value: 1.35 },
  { label: '超大', value: 1.8 }
];

const OPACITIES = [0.25, 0.4, 0.55, 0.7, 0.85, 1];

const DEFAULT_W = 400;
const DEFAULT_H = 160;

let config = Object.assign({}, DEFAULTS);
let win = null;
let tray = null;
let quitting = false;
let saveTimer = null;
let shownOnce = false;

function configPath() {
  return path.join(app.getPath('userData'), 'config.json');
}

function loadConfig() {
  try {
    const parsed = JSON.parse(fs.readFileSync(configPath(), 'utf8'));
    config = Object.assign({}, DEFAULTS, parsed);
  } catch (err) {
    config = Object.assign({}, DEFAULTS);
  }
  if (typeof config.opacity !== 'number' || !isFinite(config.opacity)) {
    config.opacity = DEFAULTS.opacity;
  }
  config.opacity = Math.min(1, Math.max(0.15, config.opacity));
}

function saveConfig() {
  if (saveTimer) {
    clearTimeout(saveTimer);
  }
  saveTimer = setTimeout(() => {
    try {
      fs.mkdirSync(path.dirname(configPath()), { recursive: true });
      fs.writeFileSync(configPath(), JSON.stringify(config, null, 2), 'utf8');
    } catch (err) {
      // 配置写入失败不影响运行
    }
  }, 250);
}

function publicState() {
  return {
    showSeconds: config.showSeconds,
    showDate: config.showDate,
    theme: config.theme,
    opacity: config.opacity,
    scale: config.scale
  };
}

function broadcast() {
  if (win && !win.isDestroyed()) {
    win.webContents.send('state', publicState());
  }
}

function isPositionVisible(x, y) {
  const displays = screen.getAllDisplays();
  for (const d of displays) {
    const a = d.workArea;
    const overlapX = Math.min(x + 80, a.x + a.width) - Math.max(x, a.x);
    const overlapY = Math.min(y + 40, a.y + a.height) - Math.max(y, a.y);
    if (overlapX >= 40 && overlapY >= 30) {
      return true;
    }
  }
  return false;
}

function defaultPosition() {
  const area = screen.getPrimaryDisplay().workArea;
  return {
    x: Math.round(area.x + area.width - DEFAULT_W - 40),
    y: Math.round(area.y + 40)
  };
}

function initialPosition() {
  if (typeof config.x === 'number' && typeof config.y === 'number' && isPositionVisible(config.x, config.y)) {
    return { x: Math.round(config.x), y: Math.round(config.y) };
  }
  return defaultPosition();
}

function applyAlwaysOnTop() {
  if (!win) {
    return;
  }
  win.setAlwaysOnTop(!!config.alwaysOnTop, 'screen-saver');
}

function applyClickThrough() {
  if (!win) {
    return;
  }
  win.setIgnoreMouseEvents(!!config.clickThrough, { forward: true });
}

function applyAutoStart() {
  try {
    if (app.isPackaged) {
      const exePath = process.env.PORTABLE_EXECUTABLE_FILE || process.execPath;
      app.setLoginItemSettings({
        openAtLogin: !!config.autoStart,
        path: exePath,
        args: []
      });
    }
  } catch (err) {
    // 忽略：部分环境禁止写登录项
  }
}

function setConfig(patch) {
  config = Object.assign({}, config, patch);

  if (Object.prototype.hasOwnProperty.call(patch, 'alwaysOnTop')) {
    applyAlwaysOnTop();
  }
  if (Object.prototype.hasOwnProperty.call(patch, 'clickThrough')) {
    applyClickThrough();
  }
  if (Object.prototype.hasOwnProperty.call(patch, 'autoStart')) {
    applyAutoStart();
  }

  broadcast();
  saveConfig();
}

function moveToDefault() {
  if (!win) {
    return;
  }
  const pos = defaultPosition();
  win.setBounds({ x: pos.x, y: pos.y, width: win.getBounds().width, height: win.getBounds().height });
  config.x = pos.x;
  config.y = pos.y;
  saveConfig();
}

function rememberPosition() {
  if (!win || win.isDestroyed()) {
    return;
  }
  const b = win.getBounds();
  config.x = b.x;
  config.y = b.y;
  saveConfig();
}

function buildMenu() {
  return Menu.buildFromTemplate([
    {
      label: '始终置顶',
      type: 'checkbox',
      checked: !!config.alwaysOnTop,
      click: (item) => setConfig({ alwaysOnTop: item.checked })
    },
    {
      label: '鼠标穿透（不挡点击）',
      type: 'checkbox',
      checked: !!config.clickThrough,
      click: (item) => setConfig({ clickThrough: item.checked })
    },
    { type: 'separator' },
    {
      label: '显示秒',
      type: 'checkbox',
      checked: !!config.showSeconds,
      click: (item) => setConfig({ showSeconds: item.checked })
    },
    {
      label: '显示日期',
      type: 'checkbox',
      checked: !!config.showDate,
      click: (item) => setConfig({ showDate: item.checked })
    },
    {
      label: '配色',
      submenu: [
        {
          label: '深色',
          type: 'radio',
          checked: config.theme === 'dark',
          click: () => setConfig({ theme: 'dark' })
        },
        {
          label: '浅色',
          type: 'radio',
          checked: config.theme === 'light',
          click: () => setConfig({ theme: 'light' })
        }
      ]
    },
    {
      label: '不透明度',
      submenu: OPACITIES.map((value) => ({
        label: Math.round(value * 100) + '%',
        type: 'radio',
        checked: Math.abs(config.opacity - value) < 0.01,
        click: () => setConfig({ opacity: value })
      }))
    },
    {
      label: '字号',
      submenu: SCALES.map((item) => ({
        label: item.label,
        type: 'radio',
        checked: Math.abs(config.scale - item.value) < 0.001,
        click: () => setConfig({ scale: item.value })
      }))
    },
    { type: 'separator' },
    { label: '回到右上角', click: () => moveToDefault() },
    {
      label: '开机自动启动',
      type: 'checkbox',
      checked: !!config.autoStart,
      click: (item) => setConfig({ autoStart: item.checked })
    },
    { type: 'separator' },
    {
      label: '退出',
      click: () => {
        quitting = true;
        app.quit();
      }
    }
  ]);
}

function popupMenu() {
  const menu = buildMenu();
  menu.popup({ window: win || undefined });
}

function createTray() {
  const iconPath = path.join(__dirname, '..', 'assets', 'tray.png');
  let image = nativeImage.createFromPath(iconPath);
  if (image.isEmpty()) {
    image = nativeImage.createEmpty();
  } else {
    image = image.resize({ width: 16, height: 16, quality: 'best' });
  }

  tray = new Tray(image);
  tray.setToolTip('悬浮时钟');
  tray.on('click', () => popupMenu());
  tray.on('right-click', () => popupMenu());
  tray.on('double-click', () => {
    if (win) {
      win.showInactive();
    }
  });
}

function createWindow() {
  const pos = initialPosition();

  win = new BrowserWindow({
    width: DEFAULT_W,
    height: DEFAULT_H,
    x: pos.x,
    y: pos.y,
    frame: false,
    transparent: true,
    backgroundColor: '#00000000',
    hasShadow: false,
    resizable: false,
    maximizable: false,
    minimizable: false,
    fullscreenable: false,
    skipTaskbar: true,
    show: false,
    title: '悬浮时钟',
    alwaysOnTop: !!config.alwaysOnTop,
    webPreferences: {
      preload: path.join(__dirname, 'preload.js'),
      contextIsolation: true,
      nodeIntegration: false,
      sandbox: false,
      spellcheck: false,
      backgroundThrottling: false
    }
  });

  win.loadFile(path.join(__dirname, '..', 'renderer', 'index.html'));

  win.webContents.on('did-fail-load', () => {
    if (win && !win.isDestroyed()) {
      win.reload();
    }
  });

  win.once('ready-to-show', () => {
    applyAlwaysOnTop();
    applyClickThrough();
    setTimeout(() => {
      if (!shownOnce && win && !win.isDestroyed()) {
        revealWindow();
      }
    }, 600);
  });

  setTimeout(() => {
    if (!shownOnce && win && !win.isDestroyed()) {
      revealWindow();
    }
  }, 2000);

  win.on('moved', () => rememberPosition());

  win.on('close', (event) => {
    if (!quitting) {
      event.preventDefault();
      win.hide();
    }
  });

  win.on('closed', () => {
    win = null;
  });
}

function revealWindow() {
  if (!win || win.isDestroyed()) {
    return;
  }
  shownOnce = true;
  applyClickThrough();
  win.showInactive();
}

function setupIpc() {
  ipcMain.handle('state:get', () => publicState());

  ipcMain.on('menu:popup', () => popupMenu());

  ipcMain.on('win:resize', (event, size) => {
    if (!win || win.isDestroyed() || !size) {
      return;
    }
    const width = Math.max(160, Math.min(1600, Math.round(size.w)));
    const height = Math.max(80, Math.min(900, Math.round(size.h)));
    const bounds = win.getBounds();
    if (bounds.width === width && bounds.height === height) {
      return;
    }
    const centerX = bounds.x + bounds.width / 2;
    const centerY = bounds.y + bounds.height / 2;
    win.setBounds({
      x: Math.round(centerX - width / 2),
      y: Math.round(centerY - height / 2),
      width: width,
      height: height
    });

    if (!shownOnce) {
      revealWindow();
    }
  });

  ipcMain.on('win:drag-by', (event, delta) => {
    if (!win || win.isDestroyed() || !delta) {
      return;
    }
    const bounds = win.getBounds();
    const dx = Math.round(delta.dx) || 0;
    const dy = Math.round(delta.dy) || 0;
    if (dx === 0 && dy === 0) {
      return;
    }
    win.setBounds({
      x: bounds.x + dx,
      y: bounds.y + dy,
      width: bounds.width,
      height: bounds.height
    });
  });

  ipcMain.on('win:drag-end', () => rememberPosition());
}

const gotLock = app.requestSingleInstanceLock();
if (!gotLock) {
  app.quit();
} else {
  app.on('second-instance', () => {
    if (win && !win.isDestroyed()) {
      revealWindow();
    }
  });

  app.on('window-all-closed', () => {
    // 常驻托盘，不随窗口关闭退出
  });

  app.on('before-quit', () => {
    quitting = true;
    rememberPosition();
  });

  app.whenReady().then(() => {
    loadConfig();
    setupIpc();
    createWindow();
    createTray();
    applyAutoStart();
  });
}
