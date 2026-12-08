// CodeMirror 6 打包入口：只导出本应用用到的部分
// 构建：npm run build:cm（产物全局名 CM6，见 renderer/app.js 顶部）
export {
  EditorView,
  keymap,
  lineNumbers,
  highlightActiveLine,
  highlightActiveLineGutter,
  drawSelection,
  placeholder,
  Decoration,
  ViewPlugin,
  gutter,
  highlightSpecialChars
} from '@codemirror/view';

export {
  EditorState,
  StateField,
  StateEffect,
  RangeSetBuilder,
  Compartment,
  EditorSelection
} from '@codemirror/state';

export {
  defaultKeymap,
  history,
  historyKeymap
} from '@codemirror/commands';
