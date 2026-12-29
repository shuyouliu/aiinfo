import { http } from '@kit.NetworkKit';
import { Store } from './Store';

/** 二维码内容：ASANINFO1|http://192.168.1.20:18523|1a2b3c4d */
export interface PairInfo {
  baseUrl: string;
  token: string;
  host: string;
}

export interface SyncItem {
  k: string;
  kind: string;
  label: string;
  state: string;
}

export interface DiffResp {
  ok: boolean;
  items: SyncItem[];
  pc: string;
}

export interface ApplyResp {
  ok: boolean;
  applied: number;
  store: Store;
}

export interface Choice {
  k: string;
  take: string;
}

export function parsePair(text: string): PairInfo | null {
  if (!text) {
    return null;
  }
  const t = text.trim();
  if (t.indexOf('ASANINFO1|') !== 0) {
    return null;
  }
  const parts = t.split('|');
  if (parts.length < 3) {
    return null;
  }
  let base = parts[1].trim();
  while (base.endsWith('/')) {
    base = base.substring(0, base.length - 1);
  }
  if (base.indexOf('http://') !== 0 && base.indexOf('https://') !== 0) {
    return null;
  }
  const token = parts[2].trim();
  if (token.length < 4) {
    return null;
  }
  let host = base;
  const idx = base.indexOf('://');
  if (idx > 0) {
    host = base.substring(idx + 3);
  }
  return { baseUrl: base, token: token, host: host };
}

async function request(url: string, body: string | undefined): Promise<string> {
  const req = http.createHttp();
  try {
    const method = body === undefined ? http.RequestMethod.GET : http.RequestMethod.POST;
    const opt: http.HttpRequestOptions = {
      method: method,
      header: { 'Content-Type': 'application/json; charset=utf-8' },
      connectTimeout: 8000,
      readTimeout: 20000,
      expectDataType: http.HttpDataType.STRING
    };
    if (body !== undefined) {
      opt.extraData = body;
    }
    const resp = await req.request(url, opt);
    if (resp.responseCode !== 200) {
      throw new Error(`HTTP ${resp.responseCode}`);
    }
    return resp.result as string;
  } finally {
    req.destroy();
  }
}

export class SyncApi {
  static async ping(p: PairInfo): Promise<string> {
    const txt = await request(`${p.baseUrl}/ping?t=${p.token}`, undefined);
    const obj = JSON.parse(txt) as Record<string, string>;
    return obj.device ? obj.device : '电脑端';
  }

  static async diff(p: PairInfo, local: Store): Promise<DiffResp> {
    const payload = JSON.stringify({ store: local, device: 'phone' });
    const txt = await request(`${p.baseUrl}/diff?t=${p.token}`, payload);
    const res = JSON.parse(txt) as DiffResp;
    if (!res.items) {
      res.items = [];
    }
    return res;
  }

  static async apply(p: PairInfo, local: Store, choices: Choice[]): Promise<ApplyResp> {
    const payload = JSON.stringify({ store: local, device: 'phone', choices: choices });
    const txt = await request(`${p.baseUrl}/apply?t=${p.token}`, payload);
    return JSON.parse(txt) as ApplyResp;
  }
}

export function stateText(state: string): string {
  if (state === 'conflict') {
    return '两边不一样';
  }
  if (state === 'onlyPhone') {
    return '只在手机上';
  }
  if (state === 'onlyPc') {
    return '只在电脑上';
  }
  return '完全一致';
}

export function kindText(kind: string): string {
  if (kind === 'proj') {
    return '项目';
  }
  if (kind === 'page') {
    return '页';
  }
  if (kind === 'short') {
    return '快捷';
  }
  if (kind === 'acc') {
    return '账号';
  }
  return '公共';
}
