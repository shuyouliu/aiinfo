'use strict';

/* ============================================================
   渲染层：记事本式项目信息面板
   编辑区用 CodeMirror 6（bundle 见 vendor/codemirror.bundle.js）
   数据全部交由主进程落盘，这里只维护内存态
   ============================================================ */

// bundle 由 tools/cm-entry.js 经 esbuild 打成 IIFE，全局名 CM6（不能叫 CM，会和这里的常量重名）
const CM = window.CM6;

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
  searchCount: $('searchCount'),
  scopeBtn: $('scopeBtn'),
  projectList: $('projectList'),
  projectName: $('projectName'),
  count: $('count'),
  editorWrap: $('editorWrap'),
  btnNewProject: $('btnNewProject'),
  btnCopyAll: $('btnCopyAll'),
  btnExportProject: $('btnExportProject'),
  btnExportAll: $('btnExportAll'),
  status: $('status'),
  toast: $('toast')
};

let store = { projects: [], activeProjectId: null };
let appState = { theme: 'dark', opacity: 0.92, collapsed: false };
let view = null;

let searchText = '';
let searchScope = 'project';
let searchMatches = [];
let searchIndex = -1;

let saveTimer = null;
let toastTimer = null;
let statusTimer = null;
let lastClock = '';
let suppressChange = false;

// ------------------------------------------------------------------ 工具
function uid(prefix) {
  return prefix + Date.now().toString(36) + Math.random().toString(36).slice(2, 7);
}

function activeProject() {
  return store.projects.find((p) => p.id === store.activeProjectId) || null;
}

function currentText() {
  const project = activeProject();
  return project ? project.text || '' : '';
}

function toast(text) {
  els.toast.textContent = text;
  els.toast.classList.add('show');
  if (toastTimer) {
    clearTimeout(toastTimer);
  }
  toastTimer = setTimeout(() => els.toast.classList.remove('show'), 1300);
}

function setStatus(text) {
  if (text) {
    els.status.textContent = text;
    if (statusTimer) {
      clearTimeout(statusTimer);
    }
    statusTimer = setTimeout(() => {
      statusTimer = null;
      updateHead();
    }, 1600);
    return;
  }
  updateHead();
}

function copyText(text, message) {
  if (!text) {
    return;
  }
  window.api.copy(text);
  toast(message || '已复制');
}

// ------------------------------------------------------------------ 着色
// 链接 / 启动参数 / 路径 / 账号密码，四类淡色区分，不喧宾夺主
function buildColorDecorations(state, ranges) {
  const items = [];
  const doc = state.doc;

  const push = (from, to, cls) => {
    if (to > from) {
      items.push({ from: from, to: to, cls: cls });
    }
  };

  for (const range of ranges) {
    const firstLine = doc.lineAt(range.from).number;
    const lastLine = doc.lineAt(range.to).number;
    for (let number = firstLine; number <= lastLine; number++) {
      const line = doc.line(number);
      const text = line.text;
      if (!text) {
        continue;
      }
      const base = line.from;

      const linkRe = /https?:\/\/[^\s"'<>，。、）)】\]]+/gi;
      let match;
      while ((match = linkRe.exec(text)) !== null) {
        push(base + match.index, base + match.index + match[0].length, 't-link');
      }

      if (/^\s*--?[A-Za-z]/.test(text)) {
        const start = text.length - text.trimStart().length;
        push(base + start, base + text.trimEnd().length, 't-param');
      }

      const pathRe = /(?:^|\s)(\/[^\s]+|[A-Za-z]:\\[^\s]+)/g;
      while ((match = pathRe.exec(text)) !== null) {
        const offset = match.index + (match[0].length - match[1].length);
        push(base + offset, base + offset + match[1].length, 't-path');
      }

      const accountRe = /[\w.\-]{2,}\/[\w.\-@#$%^&*!]{2,}/g;
      while ((match = accountRe.exec(text)) !== null) {
        if (match[0].includes('://')) {
          continue;
        }
        push(base + match.index, base + match.index + match[0].length, 't-acct');
      }
    }
  }

  items.sort((a, b) => a.from - b.from || a.to - b.to);

  const builder = new CM.RangeSetBuilder();
  let lastTo = -1;
  for (const item of items) {
    if (item.from < lastTo) {
      continue;
    }
    builder.add(item.from, item.to, CM.Decoration.mark({ class: item.cls }));
    lastTo = item.to;
  }
  return builder.finish();
}

const colorPlugin = CM.ViewPlugin.fromClass(class {
  constructor(editorView) {
    this.decorations = buildColorDecorations(editorView.state, editorView.visibleRanges);
  }

  update(update) {
    if (update.docChanged || update.viewportChanged) {
      this.decorations = buildColorDecorations(update.view.state, update.view.visibleRanges);
    }
  }
}, {
  decorations: (plugin) => plugin.decorations
});

// ------------------------------------------------------------------ 查找高亮
const setSearchEffect = CM.StateEffect.define();

const searchField = CM.StateField.define({
  create() {
    return CM.Decoration.none;
  },
  update(decorations, tr) {
    decorations = decorations.map(tr.changes);
    for (const effect of tr.effects) {
      if (effect.is(setSearchEffect)) {
        decorations = effect.value;
      }
    }
    return decorations;
  },
  provide: (field) => CM.EditorView.decorations.from(field)
});

function searchDecorations(matches, current) {
  const builder = new CM.RangeSetBuilder();
  for (let i = 0; i < matches.length; i++) {
    const match = matches[i];
    builder.add(match.from, match.to, CM.Decoration.mark({
      class: i === current ? 'cm-hit cm-hit-current' : 'cm-hit'
    }));
  }
  return builder.finish();
}

function matchCountOf(text, needle) {
  if (!text || !needle) {
    return 0;
  }
  const lower = text.toLowerCase();
  let count = 0;
  let position = 0;
  while (position <= lower.length) {
    const index = lower.indexOf(needle, position);
    if (index < 0) {
      break;
    }
    count++;
    position = index + Math.max(1, needle.length);
  }
  return count;
}

function collectMatches(query) {
  const doc = view.state.doc.toString();
  const lower = doc.toLowerCase();
  const needle = query.toLowerCase();
  const matches = [];
  if (!needle) {
    return matches;
  }
  let position = 0;
  while (position <= lower.length) {
    const index = lower.indexOf(needle, position);
    if (index < 0) {
      break;
    }
    matches.push({ from: index, to: index + query.length });
    position = index + Math.max(1, query.length);
  }
  return matches;
}

function runSearch() {
  if (!view) {
    return;
  }
  const query = searchText.trim();
  searchMatches = query ? collectMatches(query) : [];
  searchIndex = -1;
  view.dispatch({ effects: setSearchEffect.of(searchDecorations(searchMatches, searchIndex)) });
  updateSearchCount();
  if (searchScope === 'all') {
    renderProjects();
  }
}

function gotoMatch(index) {
  if (!view || !searchMatches.length) {
    return;
  }
  const count = searchMatches.length;
  const real = ((index % count) + count) % count;
  searchIndex = real;
  const match = searchMatches[real];
  view.dispatch({
    selection: { anchor: match.from, head: match.to },
    effects: [
      setSearchEffect.of(searchDecorations(searchMatches, real)),
      CM.EditorView.scrollIntoView(match.from, { y: 'center' })
    ]
  });
  updateSearchCount();
}

function stepMatch(direction) {
  if (!searchMatches.length) {
    runSearch();
    return;
  }
  gotoMatch(searchIndex < 0 ? 0 : searchIndex + direction);
}

function updateSearchCount() {
  if (!searchText.trim()) {
    els.searchCount.hidden = true;
    els.searchCount.textContent = '';
    return;
  }
  els.searchCount.hidden = false;
  if (!searchMatches.length) {
    els.searchCount.textContent = '0';
    return;
  }
  // 还没翻到具体某一条时只报总数，翻过之后显示「第几条/总数」
  els.searchCount.textContent = searchIndex >= 0
    ? (searchIndex + 1) + '/' + searchMatches.length
    : searchMatches.length + ' 处';
}

function clearSearch(focusEditor) {
  searchText = '';
  els.search.value = '';
  searchMatches = [];
  searchIndex = -1;
  if (view) {
    view.dispatch({ effects: setSearchEffect.of(CM.Decoration.none) });
  }
  updateSearchCount();
  if (searchScope === 'all') {
    renderProjects();
  }
  if (focusEditor && view) {
    view.focus();
  }
}

// ------------------------------------------------------------------ 编辑器
function buildEditorState(doc) {
  return CM.EditorState.create({
    doc: doc,
    extensions: [
      CM.lineNumbers({
        domEventHandlers: {
          mousedown(editorView, block) {
            const line = editorView.state.doc.lineAt(block.from);
            copyText(line.text, '已复制第 ' + line.number + ' 行');
            return true;
          }
        }
      }),
      CM.highlightActiveLineGutter(),
      CM.highlightActiveLine(),
      CM.highlightSpecialChars(),
      CM.drawSelection(),
      CM.history(),
      CM.EditorView.lineWrapping,
      // 内容全是命令、路径、地址，拼写检查只会碍事
      CM.EditorView.contentAttributes.of({
        spellcheck: 'false',
        autocorrect: 'off',
        autocapitalize: 'off'
      }),
      CM.placeholder('粘贴项目信息，用空行把「会一起用的一组」分开'),
      CM.keymap.of([
        {
          key: 'Mod-f',
          run() {
            els.search.focus();
            els.search.select();
            return true;
          }
        },
        {
          key: 'Mod-Shift-c',
          run(editorView) {
            const selection = editorView.state.selection.main;
            if (selection.empty) {
              return false;
            }
            copyText(editorView.state.sliceDoc(selection.from, selection.to));
            return true;
          }
        },
        ...CM.defaultKeymap,
        ...CM.historyKeymap
      ]),
      colorPlugin,
      searchField,
      CM.EditorView.updateListener.of((update) => {
        if (update.docChanged) {
          onDocChanged(update.state.doc.toString());
        }
        if (update.docChanged || update.selectionSet) {
          updateHead();
        }
      }),
      CM.EditorView.domEventHandlers({
        dblclick: handleDoubleClick,
        contextmenu: handleContextMenu
      })
    ]
  });
}

function setEditorDoc(text) {
  if (!view) {
    return;
  }
  suppressChange = true;
  view.setState(buildEditorState(text));
  suppressChange = false;
  searchMatches = [];
  searchIndex = -1;
  view.scrollDOM.scrollTop = 0;
  // 切项目后保留查找词，命中结果在新内容里重新算
  if (searchText.trim()) {
    runSearch();
    if (searchMatches.length) {
      gotoMatch(0);
    }
  } else {
    updateSearchCount();
  }
}

function onDocChanged(text) {
  if (suppressChange) {
    return;
  }
  const project = activeProject();
  if (!project) {
    return;
  }
  project.text = text;
  project.updatedAt = Date.now();
  setStatus('编辑中…');
  if (saveTimer) {
    clearTimeout(saveTimer);
  }
  saveTimer = setTimeout(() => {
    saveTimer = null;
    window.api.storeSave(store);
    setStatus('已保存');
  }, 250);
}

function flushSave() {
  if (saveTimer) {
    clearTimeout(saveTimer);
    saveTimer = null;
  }
  window.api.storeSave(store);
}

// 双击：让 a/b 这种账号密码整对选中，路径整段选中
function handleDoubleClick(event) {
  if (!view) {
    return false;
  }
  const position = view.posAtCoords({ x: event.clientX, y: event.clientY });
  if (position == null) {
    return false;
  }
  const line = view.state.doc.lineAt(position);
  const text = line.text;
  const offset = position - line.from;

  let start = offset;
  let end = offset;
  while (start > 0 && !/\s/.test(text[start - 1])) {
    start--;
  }
  while (end < text.length && !/\s/.test(text[end])) {
    end++;
  }
  const fragment = text.slice(start, end);

  // 链接和启动参数保持浏览器默认的选词行为
  if (fragment.includes('://') || !fragment.includes('/')) {
    return false;
  }

  view.dispatch({
    selection: { anchor: line.from + start, head: line.from + end }
  });
  return true;
}

function paragraphAt(position) {
  const doc = view.state.doc;
  const line = doc.lineAt(position);
  if (!line.text.trim()) {
    return null;
  }
  let first = line.number;
  let last = line.number;
  while (first > 1 && doc.line(first - 1).text.trim() !== '') {
    first--;
  }
  while (last < doc.lines && doc.line(last + 1).text.trim() !== '') {
    last++;
  }
  return {
    from: doc.line(first).from,
    to: doc.line(last).to,
    text: doc.sliceString(doc.line(first).from, doc.line(last).to)
  };
}

function handleContextMenu(event) {
  event.preventDefault();
  if (!view) {
    return true;
  }

  const doc = view.state.doc;
  const selection = view.state.selection.main;
  const selected = selection.empty ? '' : doc.sliceString(selection.from, selection.to);
  const position = view.posAtCoords({ x: event.clientX, y: event.clientY });

  let lineText = '';
  let paragraph = null;
  let link = '';

  if (position != null) {
    const line = doc.lineAt(position);
    lineText = line.text;
    paragraph = paragraphAt(position);
    const match = lineText.match(/https?:\/\/[^\s"'<>，。、）)】\]]+/i);
    if (match) {
      link = match[0];
    }
  }
  if (!link && selected) {
    const match = selected.match(/https?:\/\/[^\s"'<>，。、）)】\]]+/i);
    if (match) {
      link = match[0];
    }
  }

  window.api.editorMenu({
    selected: selected,
    line: lineText,
    paragraph: paragraph ? paragraph.text : '',
    link: link
  }).then((action) => {
    if (!action) {
      view.focus();
      return;
    }
    if (action === 'copied') {
      toast('已复制');
    } else if (action === 'opened') {
      toast('已在浏览器打开');
    } else if (action === 'selectAll') {
      view.dispatch({ selection: { anchor: 0, head: doc.length } });
      view.focus();
    } else if (action === 'selectLine' && position != null) {
      const line = doc.lineAt(position);
      view.dispatch({ selection: { anchor: line.from, head: line.to } });
      view.focus();
    } else if (action === 'selectParagraph' && paragraph) {
      view.dispatch({ selection: { anchor: paragraph.from, head: paragraph.to } });
      view.focus();
    } else {
      view.focus();
    }
  });

  return true;
}

// ------------------------------------------------------------------ 渲染
function renderProjects() {
  const needle = searchScope === 'all' ? searchText.trim().toLowerCase() : '';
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
    if (needle) {
      const hits = matchCountOf(project.text, needle);
      row.classList.add(hits ? 'has-hit' : 'no-hit');
      count.textContent = String(hits);
      count.title = hits + ' 处命中';
    } else {
      const lines = lineCountOf(project.text);
      count.textContent = String(lines);
      count.title = lines + ' 行';
    }

    row.append(dot, name, count);
    frag.appendChild(row);
  }
  els.projectList.replaceChildren(frag);
}

function lineCountOf(text) {
  if (!text) {
    return 0;
  }
  return text.split('\n').filter((line) => line.trim() !== '').length;
}

function updateHead() {
  const project = activeProject();
  const lines = view ? view.state.doc.lines : 0;
  if (document.activeElement !== els.projectName) {
    els.projectName.value = project ? project.name : '';
  }
  els.count.textContent = lines + ' 行';
  els.miniName.textContent = project ? project.name : '未选择项目';
  els.miniCount.textContent = view ? String(view.state.doc.lines) : '0';
  if (!statusTimer) {
    els.status.textContent = lines + ' 行 · 已保存';
  }
}

// ------------------------------------------------------------------ 项目操作
function selectProject(id) {
  if (store.activeProjectId === id) {
    return;
  }
  flushSave();
  store.activeProjectId = id;
  window.api.storeSave(store);
  renderProjects();
  setEditorDoc(currentText());
  updateHead();
  if (view) {
    view.focus();
  }
}

function addProject() {
  flushSave();
  const index = store.projects.length + 1;
  const project = {
    id: uid('p_'),
    name: '新项目 ' + index,
    text: '',
    updatedAt: Date.now()
  };
  store.projects.push(project);
  store.activeProjectId = project.id;
  window.api.storeSave(store);
  renderProjects();
  setEditorDoc('');
  updateHead();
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
    detail: '将同时删除其中 ' + lineCountOf(project.text) + ' 行内容，不可撤销。建议先导出备份。',
    confirmLabel: '删除'
  });
  if (!ok) {
    return;
  }
  store.projects = store.projects.filter((p) => p.id !== id);
  if (store.activeProjectId === id) {
    store.activeProjectId = store.projects[0].id;
  }
  window.api.storeSave(store);
  renderProjects();
  setEditorDoc(currentText());
  updateHead();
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
  window.api.storeSave(store);
  renderProjects();
  els.miniName.textContent = trimmed;
}

// ------------------------------------------------------------------ 导出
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

// ------------------------------------------------------------------ 外观状态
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
    updateHead();
  } else if (view) {
    view.requestMeasure();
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

// ------------------------------------------------------------------ 事件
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
    runSearch();
  });

  els.search.addEventListener('keydown', (event) => {
    if (event.key === 'Enter') {
      event.preventDefault();
      stepMatch(event.shiftKey ? -1 : 1);
    } else if (event.key === 'Escape') {
      event.preventDefault();
      clearSearch(true);
    }
  });

  els.scopeBtn.addEventListener('click', () => {
    searchScope = searchScope === 'project' ? 'all' : 'project';
    els.scopeBtn.dataset.scope = searchScope;
    els.scopeBtn.textContent = searchScope === 'all' ? '全部项目' : '本项目';
    runSearch();
    if (searchScope === 'project') {
      renderProjects();
    }
    toast(searchScope === 'all' ? '范围：全部项目，左栏显示命中数' : '范围：当前项目');
  });

  els.btnCopyAll.addEventListener('click', () => {
    const text = currentText();
    if (!text.trim()) {
      toast('当前项目还是空的');
      return;
    }
    copyText(text, '已复制整个项目');
  });

  els.btnExportProject.addEventListener('click', () => doExport('project'));
  els.btnExportAll.addEventListener('click', () => doExport('all'));

  window.addEventListener('keydown', (event) => {
    if ((event.ctrlKey || event.metaKey) && event.key.toLowerCase() === 'f') {
      event.preventDefault();
      els.search.focus();
      els.search.select();
    }
  });

  window.addEventListener('beforeunload', () => flushSave());
}

// ------------------------------------------------------------------ 启动
async function init() {
  store = await window.api.storeGet();
  const state = await window.api.getState();
  applyState(state);
  window.api.onState(applyState);

  view = new CM.EditorView({
    state: buildEditorState(currentText()),
    parent: els.editorWrap
  });

  bindEvents();
  renderProjects();
  updateHead();
  tickClock();
  setInterval(tickClock, 500);
  view.focus();
}

init();
