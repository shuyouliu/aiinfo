'use strict';

const {
  app, BrowserWindow, ipcMain, Menu, Tray, nativeImage,
  screen, clipboard, shell, dialog
} = require('electron');
const path = require('path');
const fs = require('fs');

// 免安装（portable）运行时，把数据放到 exe 同目录，方便整个文件夹拷走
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
  theme: 'dark',
  opacity: 0.92,
  x: null,
  y: null,
  autoStart: false,
  collapsed: false
};

const OPACITIES = [0.35, 0.5, 0.65, 0.8, 0.9, 1];

// 宽度按最长的一行启动参数（-Dspring.cloud.nacos...≈56 字符）留够，避免整条折行
const SIZE_EXPANDED = { width: 540, height: 660 };
const SIZE_COLLAPSED = { width: 300, height: 60 };

const STORE_VERSION = 2;

// 首次运行的示例内容，全部为占位值，不涉及任何真实环境
// 用空行分段：一段 = 一组会一起用到的信息
const SEED_TEXT = [
  '原型：http://10.0.0.10:8080/doc.html',
  '需求文档：http://10.0.0.10:8080/device.pdf',
  '',
  '/opt/app/deploy',
  '',
  '10.0.0.10',
  'http://10.0.0.10:8080/login  demo/demo123',
  '',
  '-Dspring.cloud.nacos.discovery.service=demo-local',
  '-Dxxl-job.enable=false',
  '-Dspring.kafka.consumer.group-id=testdemo-local',
  '',
  'v1.0.0.0',
  '',
  'http://10.0.0.10:8081  demo/demo123',
  'https://devops.example.com/',
  '',
  '10.0.0.10  3306  demo_user  1.0.0',
  'mysql 10.0.0.10'
].join('\n');

let config = Object.assign({}, DEFAULTS);
let store = null;
let win = null;
let tray = null;
let quitting = false;
let configTimer = null;
let storeTimer = null;
let shownOnce = false;

function uid(prefix) {
  return prefix + Date.now().toString(36) + Math.random().toString(36).slice(2, 7);
}

// ------------------------------------------------------------------ 配置
function configPath() {
  return path.join(app.getPath('userData'), 'config.json');
}

function readJson(filePath) {
  // 用户可能用记事本手改过文件（会带 BOM），先剥掉再解析
  const raw = fs.readFileSync(filePath, 'utf8').replace(/^\uFEFF/, '');
  return JSON.parse(raw);
}

function loadConfig() {
  try {
    const parsed = readJson(configPath());
    config = Object.assign({}, DEFAULTS, parsed);
  } catch (err) {
    config = Object.assign({}, DEFAULTS);
  }
  if (typeof config.opacity !== 'number' || !isFinite(config.opacity)) {
    config.opacity = DEFAULTS.opacity;
  }
  config.opacity = Math.min(1, Math.max(0.2, config.opacity));
}

function saveConfig() {
  if (configTimer) {
    clearTimeout(configTimer);
  }
  configTimer = setTimeout(() => {
    try {
      fs.mkdirSync(path.dirname(configPath()), { recursive: true });
      fs.writeFileSync(configPath(), JSON.stringify(config, null, 2), 'utf8');
    } catch (err) {
      // 配置写入失败不影响运行
    }
  }, 250);
}

// ------------------------------------------------------------------ 项目数据
function storePath() {
  return path.join(app.getPath('userData'), 'projects.json');
}

function seedStore() {
  return {
    version: STORE_VERSION,
    activeProjectId: null,
    projects: [
      {
        id: uid('p_'),
        name: '设备管理平台',
        text: SEED_TEXT,
        updatedAt: Date.now()
      }
    ]
  };
}

// 仅用于老数据迁移时判断"是不是同一类信息"，据此补空行分段
function itemKind(raw) {
  const t = String(raw || '').trim();
  if (!t) {
    return 'blank';
  }
  if (t.startsWith('-D') || t.startsWith('--')) {
    return 'param';
  }
  if (/https?:\/\//i.test(t) || /^www\./i.test(t)) {
    return 'link';
  }
  if (t.startsWith('/') || /^[A-Za-z]:[\\/]/.test(t) || t.startsWith('~/')) {
    return 'path';
  }
  return 'other';
}

// v1（一行一条的数组）→ v2（整块文本），在类型跳变处插入空行还原分段
function migrateItems(items) {
  const lines = [];
  let prevKind = null;
  for (const item of items) {
    const text = typeof item === 'string' ? item : (item && typeof item.text === 'string' ? item.text : '');
    if (!text.trim()) {
      continue;
    }
    const kind = itemKind(text);
    if (prevKind !== null && kind !== prevKind && lines[lines.length - 1] !== '') {
      lines.push('');
    }
    lines.push(text);
    prevKind = kind;
  }
  return lines.join('\n');
}

function normalizeStore(raw) {
  const result = { version: STORE_VERSION, activeProjectId: null, projects: [] };
  if (!raw || !Array.isArray(raw.projects)) {
    return result;
  }
  for (const project of raw.projects) {
    if (!project || typeof project.name !== 'string') {
      continue;
    }
    let text = '';
    if (typeof project.text === 'string') {
      text = project.text;
    } else if (Array.isArray(project.items)) {
      text = migrateItems(project.items);
    }
    result.projects.push({
      id: typeof project.id === 'string' ? project.id : uid('p_'),
      name: project.name,
      text: text,
      updatedAt: typeof project.updatedAt === 'number' ? project.updatedAt : Date.now()
    });
  }
  if (typeof raw.activeProjectId === 'string') {
    result.activeProjectId = raw.activeProjectId;
  }
  return result;
}

function loadStore() {
  try {
    const parsed = readJson(storePath());
    store = normalizeStore(parsed);
  } catch (err) {
    store = seedStore();
  }
  if (!store.projects.length) {
    store.projects.push({
      id: uid('p_'),
      name: '新项目',
      text: '',
      updatedAt: Date.now()
    });
  }
  if (!store.activeProjectId || !store.projects.some((p) => p.id === store.activeProjectId)) {
    store.activeProjectId = store.projects[0].id;
  }
  saveStoreNow();
}

function saveStoreNow() {
  try {
    fs.mkdirSync(path.dirname(storePath()), { recursive: true });
    fs.writeFileSync(storePath(), JSON.stringify(store, null, 2), 'utf8');
  } catch (err) {
    // 写入失败时保留内存数据，下次再试
  }
}

function saveStore() {
  if (storeTimer) {
    clearTimeout(storeTimer);
  }
  storeTimer = setTimeout(() => {
    storeTimer = null;
    saveStoreNow();
  }, 300);
}

function publicStore() {
  return {
    version: store.version,
    activeProjectId: store.activeProjectId,
    projects: store.projects
  };
}

// ------------------------------------------------------------------ 导出
function stamp() {
  const d = new Date();
  const pad = (n) => String(n).padStart(2, '0');
  return d.getFullYear() + '-' + pad(d.getMonth() + 1) + '-' + pad(d.getDate()) +
    ' ' + pad(d.getHours()) + ':' + pad(d.getMinutes()) + ':' + pad(d.getSeconds());
}

function projectToText(project) {
  const lines = [];
  lines.push('# ' + project.name);
  lines.push('# 导出于 ' + stamp());
  lines.push('#' + '-'.repeat(58));
  lines.push('');
  lines.push(project.text);
  return lines.join('\r\n');
}

function allToText() {
  const lines = [];
  lines.push('# FloatClock 项目信息备份');
  lines.push('# 导出时间：' + stamp());
  lines.push('# 项目数：' + store.projects.length);
  lines.push('');
  for (const project of store.projects) {
    lines.push('='.repeat(60));
    lines.push('# ' + project.name);
    lines.push('='.repeat(60));
    lines.push('');
    lines.push(project.text);
    lines.push('');
  }
  return lines.join('\r\n');
}

function safeFileName(name) {
  return String(name).replace(/[\\/:*?"<>|]/g, '_').slice(0, 60) || 'project';
}

async function exportText(defaultName, content) {
  const result = await dialog.showSaveDialog(win, {
    title: '导出为 txt',
    defaultPath: path.join(app.getPath('documents'), defaultName),
    filters: [{ name: '文本文件', extensions: ['txt'] }]
  });
  if (result.canceled || !result.filePath) {
    return null;
  }
  fs.writeFileSync(result.filePath, content, 'utf8');
  return result.filePath;
}

// ------------------------------------------------------------------ 窗口辅助
function isPositionVisible(x, y, w, h) {
  const displays = screen.getAllDisplays();
  for (const d of displays) {
    const a = d.workArea;
    const overlapX = Math.min(x + Math.min(w, 80), a.x + a.width) - Math.max(x, a.x);
    const overlapY = Math.min(y + Math.min(h, 40), a.y + a.height) - Math.max(y, a.y);
    if (overlapX >= 40 && overlapY >= 30) {
      return true;
    }
  }
  return false;
}

function defaultPosition(size) {
  const area = screen.getPrimaryDisplay().workArea;
  return {
    x: Math.round(area.x + area.width - size.width - 40),
    y: Math.round(area.y + 40)
  };
}

// 保证窗口完整落在某个显示器的工作区内
function clampToArea(x, y, w, h) {
  const area = screen.getDisplayNearestPoint({ x: x, y: y }).workArea;
  const maxX = Math.max(area.x, area.x + area.width - w);
  const maxY = Math.max(area.y, area.y + area.height - h);
  return {
    x: Math.round(Math.min(Math.max(x, area.x), maxX)),
    y: Math.round(Math.min(Math.max(y, area.y), maxY))
  };
}

function initialPosition() {
  const size = config.collapsed ? SIZE_COLLAPSED : SIZE_EXPANDED;
  if (typeof config.x === 'number' && typeof config.y === 'number' &&
      isPositionVisible(config.x, config.y, size.width, size.height)) {
    return clampToArea(Math.round(config.x), Math.round(config.y), size.width, size.height);
  }
  return defaultPosition(size);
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
      app.setLoginItemSettings({ openAtLogin: !!config.autoStart, path: exePath, args: [] });
    }
  } catch (err) {
    // 忽略：部分环境禁止写登录项
  }
}

function broadcastState() {
  if (win && !win.isDestroyed()) {
    win.webContents.send('state', {
      theme: config.theme,
      opacity: config.opacity,
      alwaysOnTop: config.alwaysOnTop,
      clickThrough: config.clickThrough,
      collapsed: config.collapsed
    });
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
  broadcastState();
  saveConfig();
}

function applyCollapsed(collapsed) {
  config.collapsed = !!collapsed;
  if (win && !win.isDestroyed()) {
    const size = collapsed ? SIZE_COLLAPSED : SIZE_EXPANDED;
    const b = win.getBounds();
    const pos = clampToArea(b.x, b.y, size.width, size.height);
    win.setBounds({
      x: pos.x,
      y: pos.y,
      width: size.width,
      height: size.height
    });
    config.x = pos.x;
    config.y = pos.y;
    broadcastState();
    saveConfig();
  }
}

function moveToDefault() {
  if (!win) {
    return;
  }
  const size = win.getBounds();
  const pos = defaultPosition(size);
  win.setBounds({ x: pos.x, y: pos.y, width: size.width, height: size.height });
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

function revealWindow() {
  if (!win || win.isDestroyed()) {
    return;
  }
  shownOnce = true;
  win.showInactive();
  applyClickThrough();
}

// ------------------------------------------------------------------ 菜单
function activeProject() {
  return store.projects.find((p) => p.id === store.activeProjectId) || store.projects[0] || null;
}

function buildMenu() {
  const project = activeProject();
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
    {
      label: '折叠为小条',
      type: 'checkbox',
      checked: !!config.collapsed,
      click: (item) => applyCollapsed(item.checked)
    },
    { type: 'separator' },
    {
      label: '配色',
      submenu: [
        { label: '深色', type: 'radio', checked: config.theme === 'dark', click: () => setConfig({ theme: 'dark' }) },
        { label: '浅色', type: 'radio', checked: config.theme === 'light', click: () => setConfig({ theme: 'light' }) }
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
    { type: 'separator' },
    {
      label: '导出当前项目为 txt',
      enabled: !!project,
      click: async () => {
        if (!project) {
          return;
        }
        await exportText(safeFileName(project.name) + '.txt', projectToText(project));
      }
    },
    {
      label: '导出全部项目',
      click: async () => {
        await exportText('floatclock-' + stamp().replace(/[: ]/g, '-') + '.txt', allToText());
      }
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

async function showEditorMenu(payload) {
  const info = payload || {};
  const selected = typeof info.selected === 'string' ? info.selected : '';
  const line = typeof info.line === 'string' ? info.line : '';
  const paragraph = typeof info.paragraph === 'string' ? info.paragraph : '';
  const link = typeof info.link === 'string' ? info.link : '';

  return new Promise((resolve) => {
    let settled = false;
    const done = (value) => {
      if (!settled) {
        settled = true;
        resolve(value);
      }
    };
    const copy = (text) => {
      if (text) {
        clipboard.writeText(text);
        console.log('[clipboard] ' + text.slice(0, 60).replace(/\r?\n/g, ' '));
      }
      done('copied');
    };

    const menu = Menu.buildFromTemplate([
      { label: '复制选中', enabled: !!selected, click: () => copy(selected) },
      { label: '复制本行', enabled: !!line.trim(), click: () => copy(line) },
      { label: '复制本段', enabled: !!paragraph.trim(), click: () => copy(paragraph) },
      { type: 'separator' },
      {
        label: '打开链接',
        enabled: !!link,
        click: () => {
          if (link) {
            shell.openExternal(link);
          }
          done('opened');
        }
      },
      { label: '选中整行', enabled: !!line, click: () => done('selectLine') },
      { label: '选中整段', enabled: !!paragraph, click: () => done('selectParagraph') },
      { type: 'separator' },
      { label: '全选', click: () => done('selectAll') }
    ]);
    menu.popup({
      window: win || undefined,
      callback: () => done(null)
    });
  });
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
  tray.setToolTip('FloatClock 项目信息');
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
  const size = config.collapsed ? SIZE_COLLAPSED : SIZE_EXPANDED;

  win = new BrowserWindow({
    width: size.width,
    height: size.height,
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
    title: 'FloatClock',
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

  // 渲染层报错转发到临时文件，便于无 DevTools 时排查（需 FLOATCLOCK_DEBUG=1）
  win.webContents.on('console-message', (details) => {
    if (process.env.FLOATCLOCK_DEBUG && details) {
      try {
        fs.appendFileSync(path.join(app.getPath('temp'), 'floatclock-renderer.log'),
          '[' + details.level + '] ' + details.message + ' (' + details.sourceId + ':' + details.lineNumber + ')\n');
      } catch (err) {
        // 忽略
      }
    }
  });

  // Ctrl+Shift+I 打开开发者工具，排查界面问题用
  win.webContents.on('before-input-event', (event, input) => {
    if (input.control && input.shift && String(input.key).toLowerCase() === 'i') {
      win.webContents.toggleDevTools();
    }
  });

  win.once('ready-to-show', () => {
    applyAlwaysOnTop();
    applyClickThrough();
    setTimeout(() => {
      if (!shownOnce && win && !win.isDestroyed()) {
        revealWindow();
      }
    }, 300);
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

function setupIpc() {
  ipcMain.handle('state:get', () => ({
    theme: config.theme,
    opacity: config.opacity,
    alwaysOnTop: config.alwaysOnTop,
    clickThrough: config.clickThrough,
    collapsed: config.collapsed
  }));

  ipcMain.handle('store:get', () => {
    if (!store) {
      loadStore();
    }
    return publicStore();
  });

  ipcMain.on('store:save', (event, incoming) => {
    if (!incoming || !Array.isArray(incoming.projects)) {
      return;
    }
    store = normalizeStore(incoming);
    if (!store.projects.length) {
      return;
    }
    if (!store.activeProjectId || !store.projects.some((p) => p.id === store.activeProjectId)) {
      store.activeProjectId = store.projects[0].id;
    }
    saveStore();
  });

  ipcMain.on('clipboard:copy', (event, text) => {
    if (typeof text === 'string' && text.length) {
      clipboard.writeText(text);
      console.log('[clipboard] ' + text.slice(0, 60).replace(/\r?\n/g, ' '));
    }
  });

  ipcMain.handle('clipboard:read', () => clipboard.readText());

  ipcMain.on('shell:open', (event, url) => {
    if (typeof url === 'string' && /^https?:\/\//i.test(url)) {
      shell.openExternal(url);
    }
  });

  ipcMain.handle('export:project', async (event, projectId) => {
    const project = store.projects.find((p) => p.id === projectId);
    if (!project) {
      return null;
    }
    return exportText(safeFileName(project.name) + '.txt', projectToText(project));
  });

  ipcMain.handle('export:all', async () => {
    return exportText('floatclock-' + stamp().replace(/[: ]/g, '-') + '.txt', allToText());
  });

  ipcMain.handle('editor:menu', async (event, payload) => showEditorMenu(payload));

  ipcMain.handle('dialog:confirm', async (event, options) => {
    const opts = options || {};
    const result = await dialog.showMessageBox(win, {
      type: 'question',
      buttons: ['取消', opts.confirmLabel || '确定'],
      defaultId: 0,
      cancelId: 0,
      noLink: true,
      message: opts.message || '确认操作？',
      detail: opts.detail || ''
    });
    return result.response === 1;
  });

  ipcMain.on('win:collapse', (event, collapsed) => applyCollapsed(collapsed));

  ipcMain.on('menu:popup', () => popupMenu());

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
    if (store) {
      saveStoreNow();
    }
  });

  app.whenReady().then(() => {
    loadConfig();
    loadStore();
    setupIpc();
    createWindow();
    createTray();
    applyAutoStart();
  });
}
