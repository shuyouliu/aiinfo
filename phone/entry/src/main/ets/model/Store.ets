import { fileIo as fs } from '@kit.CoreFileKit';
import { common } from '@kit.AbilityKit';

/** 与电脑端 v4 projects.json 完全一致的字段，保证两端互换不丢字段 */
export interface DocPage {
  id: string;
  name: string;
  text: string;
  updatedAt: number;
}

export interface Shortcut {
  name: string;
  target: string;
  kind: number;
}

export interface AccHist {
  t: number;
  from: boolean;
  to: boolean;
  note: string;
}

export interface Account {
  id: string;
  account: string;
  password: string;
  note: string;
  sell: boolean;
  createdAt: number;
  updatedAt: number;
  hist: AccHist[];
}

export interface Project {
  id: string;
  name: string;
  pages: DocPage[];
  shortcuts: Shortcut[];
  accounts: Account[];
  updatedAt: number;
}

export interface Store {
  version: number;
  activeProjectId: string;
  activePageId: string;
  projects: Project[];
  common: Shortcut[];
}

export class StoreIO {
  static storePath(ctx: common.UIAbilityContext): string {
    return `${ctx.filesDir}/store.json`;
  }

  static backupDir(ctx: common.UIAbilityContext): string {
    return `${ctx.filesDir}/backup`;
  }

  static newId(prefix: string): string {
    const rnd = Math.floor(Math.random() * 0x7fffffff).toString(36);
    return `${prefix}_${Date.now().toString(36)}${rnd}`;
  }

  static empty(): Store {
    const pid = StoreIO.newId('p');
    const gid = StoreIO.newId('g');
    const page: DocPage = { id: gid, name: '默认', text: '', updatedAt: Date.now() };
    const proj: Project = {
      id: pid, name: '我的第一个项目', pages: [page], shortcuts: [], accounts: [], updatedAt: Date.now()
    };
    return { version: 4, activeProjectId: pid, activePageId: gid, projects: [proj], common: [] };
  }

  /** 补齐缺失字段，避免旧数据或电脑端早期版本缺项导致崩溃 */
  static normalize(s: Store): Store {
    if (!s.projects) {
      s.projects = [];
    }
    if (!s.common) {
      s.common = [];
    }
    s.version = 4;
    for (const p of s.projects) {
      if (!p.pages) {
        p.pages = [];
      }
      if (!p.shortcuts) {
        p.shortcuts = [];
      }
      if (!p.accounts) {
        p.accounts = [];
      }
      for (const g of p.pages) {
        if (!g.text) {
          g.text = '';
        }
        if (!g.name) {
          g.name = '默认';
        }
        if (!g.updatedAt) {
          g.updatedAt = Date.now();
        }
      }
      if (!p.name) {
        p.name = '未命名项目';
      }
    }
    if (s.projects.length === 0) {
      return StoreIO.empty();
    }
    if (!s.activeProjectId || !StoreIO.findProject(s, s.activeProjectId)) {
      s.activeProjectId = s.projects[0].id;
    }
    const act = StoreIO.findProject(s, s.activeProjectId);
    if (act && (!s.activePageId || !StoreIO.findPage(act, s.activePageId))) {
      s.activePageId = act.pages.length > 0 ? act.pages[0].id : '';
    }
    return s;
  }

  static findProject(s: Store, id: string): Project | undefined {
    return s.projects.find((p: Project) => p.id === id);
  }

  static findPage(p: Project, id: string): DocPage | undefined {
    return p.pages.find((g: DocPage) => g.id === id);
  }

  static load(ctx: common.UIAbilityContext): Store {
    const path = StoreIO.storePath(ctx);
    try {
      if (fs.accessSync(path)) {
        const raw = fs.readTextSync(path);
        if (raw && raw.length > 1) {
          const parsed = JSON.parse(raw) as Store;
          return StoreIO.normalize(parsed);
        }
      }
    } catch (e) {
      console.error(`读取本地资料失败：${(e as Error).message}`);
    }
    const s = StoreIO.empty();
    StoreIO.save(ctx, s);
    return s;
  }

  static save(ctx: common.UIAbilityContext, s: Store): void {
    const path = StoreIO.storePath(ctx);
    const text = JSON.stringify(s);
    const file = fs.openSync(path, fs.OpenMode.CREATE | fs.OpenMode.READ_WRITE | fs.OpenMode.TRUNC);
    try {
      fs.writeSync(file.fd, text);
    } finally {
      fs.closeSync(file);
    }
  }

  /** 覆盖本地之前先留一份，最多保留 30 份，与电脑端策略一致 */
  static backup(ctx: common.UIAbilityContext, tag: string): string {
    const dir = StoreIO.backupDir(ctx);
    try {
      if (!fs.accessSync(dir)) {
        fs.mkdirSync(dir);
      }
    } catch (e) {
      try {
        fs.mkdirSync(dir);
      } catch (e2) {
      }
    }
    const src = StoreIO.storePath(ctx);
    let target = '';
    try {
      if (!fs.accessSync(src)) {
        return '';
      }
      const stamp = new Date();
      const name = `${tag}-${stamp.getFullYear()}${StoreIO.pad(stamp.getMonth() + 1)}${StoreIO.pad(stamp.getDate())}` +
        `-${StoreIO.pad(stamp.getHours())}${StoreIO.pad(stamp.getMinutes())}${StoreIO.pad(stamp.getSeconds())}.json`;
      target = `${dir}/${name}`;
      const out = fs.openSync(target, fs.OpenMode.CREATE | fs.OpenMode.READ_WRITE | fs.OpenMode.TRUNC);
      try {
        fs.writeSync(out.fd, fs.readTextSync(src));
      } finally {
        fs.closeSync(out);
      }
    } catch (e) {
      console.error(`备份失败：${(e as Error).message}`);
      return '';
    }
    StoreIO.prune(dir, 30);
    return target;
  }

  static pad(n: number): string {
    return n < 10 ? `0${n}` : `${n}`;
  }

  static prune(dir: string, keep: number): void {
    try {
      const list = fs.listFileSync(dir).filter((n: string) => n.endsWith('.json'));
      if (list.length <= keep) {
        return;
      }
      list.sort();
      const drop = list.slice(0, list.length - keep);
      for (const n of drop) {
        try {
          fs.unlinkSync(`${dir}/${n}`);
        } catch (e) {
        }
      }
    } catch (e) {
    }
  }

  static backupCount(ctx: common.UIAbilityContext): number {
    try {
      const dir = StoreIO.backupDir(ctx);
      if (!fs.accessSync(dir)) {
        return 0;
      }
      return fs.listFileSync(dir).filter((n: string) => n.endsWith('.json')).length;
    } catch (e) {
      return 0;
    }
  }
}
