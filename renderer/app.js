'use strict';

/* ============================================================
   渲染层：项目信息面板
   数据全部通过 window.api 与主进程交互，本地无持久化逻辑
   ============================================================ */

const $ = (id) => document.getElementById(id);

const els = {
  app: $('app'),
  panel: $('panel'),
  mini: $('mini'),
  miniName: $('miniName'),
  miniCount: $('miniCount'),
  miniTime: $('miniTime'),
  miniExpand: $('miniExpand'),
  titlebar: $('titlebar'),
  clock: $('clock'),
  btnMenu: $('btnMenu'),
  btnCollapse: $('btnCollapse'),
  search: $('search'),
  scopeBtn: $('scopeBtn'),
  projectList: $('projectList'),
  projectName: $('projectName'),
  count: $('count'),
  items: $('items'),
  composer: $('composer'),
  btnAdd: $('btnAdd'),
  btnNewProject: $('btnNewProject'),
  btnExportProject: $('btnExportProject'),
  btnExportAll: $('btnExportAll'),
  status: $('status'),
  toast: $('toast')
};

let store = { projects: [], activeProjectId: null };
let appState = { theme: 'dark', opacity: 0.82, collapsed: false };
let searchText = '';
let searchScope = 'project';
let editingId = null;
let pendingClick = null;
let toastTimer = null;
let statusTimer = null;
let lastClock = '';

// ------------------------------------------------------------------ 工具
function uid(prefix) {
  return prefix + Date.now().toString(36) + Math.random().toString(36).slice(2, 7);
}

function detectKind(text) {
  const t = text.trim();
  if (!t) {
    return 'plain';
  }
  // 启动参数、长选项优先判断，避免值里的链接盖过它
  if (t.startsWith('-D') || t.startsWith('--')) {
    return 'param';
  }
  // 常见的「原型：http://…」混合行也算链接
  if (/https?:\/\//i.test(t) || /^www\./i.test(t)) {
    return 'url';
  }
  if (/^(\d{1,3}\.){3}\d{1,3}(:\d{1,5})?$/.test(t)) {
    return 'ip';
  }
  if (t.startsWith('/') || /^[A-Za-z]:[\\/]/.test(t) || t.startsWith('~/')) {
    return 'path';
  }
  if (/^\d+$/.test(t)) {
    return 'number';
  }
  if (!t.includes('://') && !/\s/.test(t) && /^[\w.\-@]+\/[\w.\-@#!$%^&*]+$/.test(t)) {
    return 'account';
  }
  return 'plain';
}

function activeProject() {
  return store.projects.find((p) => p.id === store.activeProjectId) || null;
}

function findItem(id) {
  for (const project of store.projects) {
    const item = project.items.find((it) => it.id === id);
    if (item) {
      return { project: project, item: item };
    }
  }
  return null;
}

function persist() {
  window.api.storeSave(store);
  setStatus('已保存');
}

function setStatus(text) {
  if (!text) {
    const project = activeProject();
    els.status.textContent = project ? project.items.length + ' 条' : '就绪';
    return;
  }
  els.status.textContent = text;
  if (statusTimer) {
    clearTimeout(statusTimer);
  }
  statusTimer = setTimeout(() => {
    const project = activeProject();
    els.status.textContent = project ? project.items.length + ' 条' : '就绪';
  }, 1600);
}

function toast(text) {
  els.toast.textContent = text;
  els.toast.classList.add('show');
  if (toastTimer) {
    clearTimeout(toastTimer);
  }
  toastTimer = setTimeout(() => els.toast.classList.remove('show'), 1300);
}

function textWithHit(text, keyword) {
  const frag = document.createDocumentFragment();
  if (!keyword) {
    frag.appendChild(document.createTextNode(text));
    return frag;
  }
  const lower = text.toLowerCase();
  let index = 0;
  while (index < text.length) {
    const pos = lower.indexOf(keyword, index);
    if (pos < 0) {
      frag.appendChild(document.createTextNode(text.slice(index)));
      break;
    }
    if (pos > index) {
      frag.appendChild(document.createTextNode(text.slice(index, pos)));
    }
    const mark = document.createElement('span');
    mark.className = 'hit';
    mark.textContent = text.slice(pos, pos + keyword.length);
    frag.appendChild(mark);
    index = pos + keyword.length;
  }
  return frag;
}

// ------------------------------------------------------------------ 渲染
function renderProjects() {
  const frag = document.createDocumentFragment();
  for (const project of store.projects) {
    const row = document.createElement('div');
    row.className = 'project' + (project.id === store.activeProjectId ? ' active' : '');
    row.dataset.id = project.id;

    const dot = document.createElement('span');
    dot.className = 'p-dot';

    const name = document.createElement('span');
    name.className = 'p-name';
    name.textContent = project.name;

    const count = document.createElement('span');
    count.className = 'p-count';
    count.textContent = String(project.items.length);

    row.append(dot, name, count);
    frag.appendChild(row);
  }
  els.projectList.replaceChildren(frag);
}

function renderItems() {
  const keyword = searchText.trim().toLowerCase();
  const rows = [];

  if (searchScope === 'all') {
    for (const project of store.projects) {
      for (const item of project.items) {
        if (!keyword || item.text.toLowerCase().includes(keyword)) {
          rows.push({ item: item, project: project, showProject: true });
        }
      }
    }
  } else {
    const project = activeProject();
    if (project) {
      for (const item of project.items) {
        if (!keyword || item.text.toLowerCase().includes(keyword)) {
          rows.push({ item: item, project: project, showProject: false });
        }
      }
    }
  }

  rows.sort((a, b) => (b.item.pinned ? 1 : 0) - (a.item.pinned ? 1 : 0));

  if (!rows.length) {
    const empty = document.createElement('div');
    empty.className = 'empty';
    if (keyword) {
      empty.textContent = '没有匹配「' + searchText.trim() + '」的条目';
    } else {
      empty.textContent = '还没有条目。\n在下方粘贴或输入，回车添加。';
      empty.style.whiteSpace = 'pre-line';
    }
    els.items.replaceChildren(empty);
    updateCounts();
    return;
  }

  const frag = document.createDocumentFragment();
  for (const row of rows) {
    const kind = detectKind(row.item.text);
    const el = document.createElement('div');
    el.className = 'item k-' + kind + (row.item.pinned ? ' pinned' : '');
    el.dataset.id = row.item.id;
    el.title = row.item.text;

    const dot = document.createElement('span');
    dot.className = 'i-dot';

    const text = document.createElement('span');
    text.className = 'i-text';
    if (row.showProject) {
      const tag = document.createElement('span');
      tag.className = 'i-tag';
      tag.textContent = row.project.name;
      text.appendChild(tag);
    }
    text.appendChild(textWithHit(row.item.text, keyword));

    el.append(dot, text);
    frag.appendChild(el);
  }
  els.items.replaceChildren(frag);
  updateCounts();
}

function updateCounts() {
  const project = activeProject();
  const total = project ? project.items.length : 0;
  els.count.textContent = total + ' 条';
  els.projectName.value = project ? project.name : '';
  els.miniName.textContent = project ? project.name : '未选择项目';
  els.miniCount.textContent = String(total);
  if (searchScope === 'all' && searchText.trim()) {
    els.count.textContent = els.items.querySelectorAll('.item').length + ' / ' + total + ' 条';
  }
}

function renderAll() {
  renderProjects();
  renderItems();
  setStatus('');
}

// ------------------------------------------------------------------ 操作
function selectProject(id) {
  if (store.activeProjectId === id) {
    return;
  }
  store.activeProjectId = id;
  searchText = '';
  els.search.value = '';
  persist();
  renderAll();
  els.items.scrollTop = 0;
}

function addProject() {
  const index = store.projects.length + 1;
  const project = {
    id: uid('p_'),
    name: '新项目 ' + index,
    items: [],
    updatedAt: Date.now()
  };
  store.projects.push(project);
  store.activeProjectId = project.id;
  persist();
  renderAll();
  els.projectName.focus();
  els.projectName.select();
}

async function deleteProject(id) {
  if (store.projects.length <= 1) {
    toast('至少保留一个项目');
    return;
  }
  const project = store.projects.find((p) => p.id === id);
  if (!project) {
    return;
  }
  const ok = await window.api.confirm({
    message: '删除项目「' + project.name + '」？',
    detail: '将同时删除其中 ' + project.items.length + ' 条信息，不可撤销。建议先导出备份。',
    confirmLabel: '删除'
  });
  if (!ok) {
    return;
  }
  store.projects = store.projects.filter((p) => p.id !== id);
  if (store.activeProjectId === id) {
    store.activeProjectId = store.projects[0].id;
  }
  persist();
  renderAll();
  toast('已删除项目');
}

function renameActiveProject(name) {
  const project = activeProject();
  if (!project) {
    return;
  }
  const trimmed = name.trim();
  if (!trimmed || trimmed === project.name) {
    els.projectName.value = project.name;
    return;
  }
  project.name = trimmed;
  persist();
  renderProjects();
  els.miniName.textContent = trimmed;
}

function addLines(raw) {
  const project = activeProject();
  if (!project) {
    return;
  }
  const lines = raw.split(/\r?\n/).map((s) => s.trim()).filter(Boolean);
  if (!lines.length) {
    return;
  }
  for (const line of lines) {
    project.items.push({ id: uid('i_'), text: line, pinned: false });
  }
  project.updatedAt = Date.now();
  persist();
  renderAll();
  els.items.scrollTop = els.items.scrollHeight;
  toast('已添加 ' + lines.length + ' 条');
}

function copyItem(id) {
  const found = findItem(id);
  if (!found) {
    return;
  }
  window.api.copy(found.item.text);
  toast('已复制');
  const row = els.items.querySelector('.item[data-id="' + id + '"]');
  if (row) {
    row.classList.add('copied');
    setTimeout(() => row.classList.remove('copied'), 420);
  }
}

function removeItem(id) {
  const found = findItem(id);
  if (!found) {
    return;
  }
  found.project.items = found.project.items.filter((it) => it.id !== id);
  persist();
  renderAll();
  toast('已删除');
}

function startEdit(id) {
  const found = findItem(id);
  if (!found) {
    return;
  }
  const row = els.items.querySelector('.item[data-id="' + id + '"]');
  if (!row) {
    return;
  }
  const textEl = row.querySelector('.i-text');
  if (!textEl) {
    return;
  }

  editingId = id;
  row.style.cursor = 'text';

  const editor = document.createElement('textarea');
  editor.className = 'i-edit';
  editor.value = found.item.text;
  editor.rows = 2;
  textEl.replaceWith(editor);
  editor.focus();
  editor.select();

  const finish = (save) => {
    if (editingId !== id) {
      return;
    }
    editingId = null;
    if (save) {
      const value = editor.value.trim();
      if (value && value !== found.item.text) {
        found.item.text = value;
        found.project.updatedAt = Date.now();
        persist();
      }
    }
    renderAll();
  };

  editor.addEventListener('keydown', (event) => {
    if (event.key === 'Enter' && !event.shiftKey) {
      event.preventDefault();
      finish(true);
    } else if (event.key === 'Escape') {
      event.preventDefault();
      finish(false);
    }
  });
  editor.addEventListener('blur', () => finish(true));
  editor.addEventListener('click', (event) => event.stopPropagation());
  editor.addEventListener('pointerdown', (event) => event.stopPropagation());
}

async function doExport(scope) {
  const path = scope === 'all'
    ? await window.api.exportAll()
    : await window.api.exportProject(store.activeProjectId);
  if (path) {
    toast('已导出到 ' + path.split(/[\\/]/).pop());
  }
}

// ------------------------------------------------------------------ 拖动
function makeDraggable(el, onTap) {
  let start = null;
  let moved = false;

  el.addEventListener('pointerdown', (event) => {
    if (event.button !== 0) {
      return;
    }
    if (event.target.closest('button, input, textarea')) {
      return;
    }
    start = { x: event.screenX, y: event.screenY };
    moved = false;
    try {
      el.setPointerCapture(event.pointerId);
    } catch (err) {
      // 忽略不支持捕获的环境
    }
  });

  el.addEventListener('pointermove', (event) => {
    if (!start) {
      return;
    }
    const dx = event.screenX - start.x;
    const dy = event.screenY - start.y;
    if (Math.abs(dx) > 3 || Math.abs(dy) > 3) {
      moved = true;
    }
    if (dx !== 0 || dy !== 0) {
      window.api.dragBy({ dx: dx, dy: dy });
      start.x = event.screenX;
      start.y = event.screenY;
    }
  });

  const end = (event) => {
    if (!start) {
      return;
    }
    start = null;
    try {
      el.releasePointerCapture(event.pointerId);
    } catch (err) {
      // 忽略
    }
    window.api.dragEnd();
    if (!moved && onTap) {
      onTap(event);
    }
  };

  el.addEventListener('pointerup', end);
  el.addEventListener('pointercancel', end);
}

// ------------------------------------------------------------------ 状态
function applyState(state) {
  if (!state) {
    return;
  }
  appState = Object.assign({}, appState, state);
  document.documentElement.dataset.theme = appState.theme === 'light' ? 'light' : 'dark';
  document.documentElement.style.setProperty('--alpha', String(appState.opacity));

  const collapsed = !!appState.collapsed;
  els.panel.hidden = collapsed;
  els.mini.hidden = !collapsed;
  if (collapsed) {
    updateCounts();
  }
}

// ------------------------------------------------------------------ 时钟
function tickClock() {
  const now = new Date();
  const pad = (n) => String(n).padStart(2, '0');
  const hhmmss = pad(now.getHours()) + ':' + pad(now.getMinutes()) + ':' + pad(now.getSeconds());
  if (hhmmss === lastClock) {
    return;
  }
  lastClock = hhmmss;
  els.clock.textContent = hhmmss;
  els.miniTime.textContent = hhmmss.slice(0, 5);
}

// ------------------------------------------------------------------ 绑定
function bindEvents() {
  makeDraggable(els.titlebar, null);
  makeDraggable(els.mini, () => window.api.setCollapsed(false));

  els.btnMenu.addEventListener('click', () => window.api.showMenu());
  els.btnCollapse.addEventListener('click', () => window.api.setCollapsed(true));
  els.miniExpand.addEventListener('click', () => window.api.setCollapsed(false));

  els.projectList.addEventListener('click', (event) => {
    const row = event.target.closest('.project');
    if (row) {
      selectProject(row.dataset.id);
    }
  });

  els.projectList.addEventListener('contextmenu', (event) => {
    event.preventDefault();
    const row = event.target.closest('.project');
    if (row) {
      deleteProject(row.dataset.id);
    }
  });

  els.btnNewProject.addEventListener('click', () => addProject());

  els.projectName.addEventListener('blur', () => renameActiveProject(els.projectName.value));
  els.projectName.addEventListener('keydown', (event) => {
    if (event.key === 'Enter') {
      event.preventDefault();
      els.projectName.blur();
    } else if (event.key === 'Escape') {
      const project = activeProject();
      els.projectName.value = project ? project.name : '';
      els.projectName.blur();
    }
  });

  els.search.addEventListener('input', () => {
    searchText = els.search.value;
    renderItems();
  });

  els.search.addEventListener('keydown', (event) => {
    if (event.key === 'Escape') {
      els.search.value = '';
      searchText = '';
      renderItems();
      els.search.blur();
    }
  });

  els.scopeBtn.addEventListener('click', () => {
    searchScope = searchScope === 'project' ? 'all' : 'project';
    els.scopeBtn.dataset.scope = searchScope;
    els.scopeBtn.textContent = searchScope === 'all' ? '全部项目' : '当前项目';
    renderItems();
  });

  els.items.addEventListener('click', (event) => {
    const row = event.target.closest('.item');
    if (!row || editingId) {
      return;
    }
    const id = row.dataset.id;
    if (pendingClick) {
      clearTimeout(pendingClick);
    }
    pendingClick = setTimeout(() => {
      pendingClick = null;
      copyItem(id);
    }, 210);
  });

  els.items.addEventListener('dblclick', (event) => {
    const row = event.target.closest('.item');
    if (!row) {
      return;
    }
    if (pendingClick) {
      clearTimeout(pendingClick);
      pendingClick = null;
    }
    startEdit(row.dataset.id);
  });

  els.items.addEventListener('contextmenu', async (event) => {
    event.preventDefault();
    const row = event.target.closest('.item');
    if (!row) {
      return;
    }
    const found = findItem(row.dataset.id);
    if (!found) {
      return;
    }
    const action = await window.api.itemMenu({ item: found.item });
    if (action === 'copied') {
      toast('已复制');
    } else if (action === 'opened') {
      toast('已在浏览器打开');
    } else if (action === 'edit') {
      startEdit(found.item.id);
    } else if (action === 'pin') {
      found.item.pinned = !found.item.pinned;
      persist();
      renderItems();
    } else if (action === 'delete') {
      removeItem(found.item.id);
    }
  });

  els.composer.addEventListener('input', () => {
    els.composer.style.height = 'auto';
    els.composer.style.height = Math.min(88, els.composer.scrollHeight) + 'px';
  });

  els.composer.addEventListener('keydown', (event) => {
    if (event.key === 'Enter' && !event.shiftKey && !event.isComposing) {
      event.preventDefault();
      commitComposer();
    }
  });

  els.btnAdd.addEventListener('click', () => commitComposer());

  els.btnExportProject.addEventListener('click', () => doExport('project'));
  els.btnExportAll.addEventListener('click', () => doExport('all'));

  window.addEventListener('keydown', (event) => {
    if ((event.ctrlKey || event.metaKey) && event.key.toLowerCase() === 'f') {
      event.preventDefault();
      els.search.focus();
      els.search.select();
    }
  });
}

function commitComposer() {
  const raw = els.composer.value;
  if (!raw.trim()) {
    return;
  }
  addLines(raw);
  els.composer.value = '';
  els.composer.style.height = '30px';
  els.composer.focus();
}

// ------------------------------------------------------------------ 启动
async function init() {
  store = await window.api.storeGet();
  const state = await window.api.getState();
  applyState(state);
  window.api.onState(applyState);

  bindEvents();
  renderAll();
  tickClock();
  setInterval(tickClock, 500);
  els.composer.focus();
}

init();
