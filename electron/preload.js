'use strict';

const { contextBridge, ipcRenderer } = require('electron');

contextBridge.exposeInMainWorld('api', {
  getState: () => ipcRenderer.invoke('state:get'),
  onState: (callback) => {
    ipcRenderer.on('state', (event, state) => callback(state));
  },
  showMenu: () => ipcRenderer.send('menu:popup'),
  resize: (size) => ipcRenderer.send('win:resize', size),
  dragBy: (delta) => ipcRenderer.send('win:drag-by', delta),
  dragEnd: () => ipcRenderer.send('win:drag-end')
});
