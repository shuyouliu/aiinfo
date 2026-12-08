'use strict';

const { contextBridge, ipcRenderer } = require('electron');

contextBridge.exposeInMainWorld('api', {
  // 窗口外观状态
  getState: () => ipcRenderer.invoke('state:get'),
  onState: (callback) => {
    ipcRenderer.on('state', (event, state) => callback(state));
  },

  // 项目数据
  storeGet: () => ipcRenderer.invoke('store:get'),
  storeSave: (store) => ipcRenderer.send('store:save', store),

  // 剪贴板
  copy: (text) => ipcRenderer.send('clipboard:copy', text),
  readClipboard: () => ipcRenderer.invoke('clipboard:read'),

  // 外部链接
  openUrl: (url) => ipcRenderer.send('shell:open', url),

  // 导出
  exportProject: (projectId) => ipcRenderer.invoke('export:project', projectId),
  exportAll: () => ipcRenderer.invoke('export:all'),

  // 菜单
  showMenu: () => ipcRenderer.send('menu:popup'),
  editorMenu: (payload) => ipcRenderer.invoke('editor:menu', payload),

  // 对话框
  confirm: (options) => ipcRenderer.invoke('dialog:confirm', options),

  // 折叠
  setCollapsed: (collapsed) => ipcRenderer.send('win:collapse', collapsed),

  // 窗口拖动
  dragBy: (delta) => ipcRenderer.send('win:drag-by', delta),
  dragEnd: () => ipcRenderer.send('win:drag-end')
});
