import { common } from '@kit.AbilityKit';
import { router } from '@kit.ArkUI';
import { scanBarcode, scanCore } from '@kit.ScanKit';
import { BusinessError } from '@kit.BasicServicesKit';
import { DocPage, Project, Store, StoreIO } from '../model/Store';
import { Choice, PairInfo, SyncApi, SyncItem, kindText, parsePair, stateText } from '../model/Sync';

@Entry
@Component
struct SyncPage {
  @State phase: string = 'idle';
  @State device: string = '';
  @State pair: PairInfo | null = null;
  @State items: SyncItem[] = [];
  @State decides: string[] = [];
  @State tip: string = '';
  @State manual: string = '';
  @State resultText: string = '';

  private ctx(): common.UIAbilityContext {
    return getContext(this) as common.UIAbilityContext;
  }

  private defaultTake(item: SyncItem): string {
    if (item.state === 'conflict') {
      return 'copy';
    }
    if (item.state === 'onlyPhone') {
      return 'phone';
    }
    if (item.state === 'onlyPc') {
      return 'pc';
    }
    return 'skip';
  }

  private async scanPair(): Promise<void> {
    try {
      const opt: scanBarcode.ScanOptions = {
        scanTypes: [scanCore.ScanType.QR_CODE],
        enableMultiMode: false,
        enableAlbum: true
      };
      const res = await scanBarcode.startScanForResult(this.ctx(), opt);
      await this.usePairText(res.originalValue);
    } catch (e) {
      const err = e as BusinessError;
      this.tip = `扫码未完成（${err.code}）`;
    }
  }

  private async usePairText(text: string): Promise<void> {
    const p = parsePair(text);
    if (!p) {
      this.tip = '这不是阿三信息的配对码，请在电脑端点「手机同步（二维码）」后重新扫描';
      return;
    }
    this.pair = p;
    this.phase = 'scanned';
    this.tip = `正在连接 ${p.host} …`;
    try {
      const dev = await SyncApi.ping(p);
      this.device = dev;
      this.tip = `已连接 ${dev}`;
      await this.loadDiff();
    } catch (e) {
      this.tip = `连不上电脑端（${(e as Error).message}），确认电脑开着同步窗口且与手机在同一局域网`;
      this.phase = 'idle';
    }
  }

  private async loadDiff(): Promise<void> {
    const p = this.pair;
    if (!p) {
      return;
    }
    try {
      const st = StoreIO.load(this.ctx());
      const res = await SyncApi.diff(p, st);
      this.items = res.items;
      const dd: string[] = [];
      for (const it of this.items) {
        dd.push(this.defaultTake(it));
      }
      this.decides = dd;
      this.phase = 'diff';
      const n = this.items.filter((it: SyncItem) => it.state !== 'same').length;
      this.tip = n === 0 ? '两端已经完全一致，不需要同步' : `发现 ${n} 处差异，逐项选择后点「开始同步」`;
    } catch (e) {
      this.tip = `比对失败（${(e as Error).message}）`;
    }
  }

  private setDecide(idx: number, take: string): void {
    const dd = this.decides.slice();
    dd[idx] = take;
    this.decides = dd;
  }

  private async doApply(): Promise<void> {
    const p = this.pair;
    if (!p) {
      return;
    }
    this.phase = 'applying';
    this.tip = '正在合并，请不要退出…';
    try {
      const local = StoreIO.load(this.ctx());
      const choices: Choice[] = [];
      for (let i = 0; i < this.items.length; i++) {
        const it = this.items[i];
        if (it.state === 'same') {
          continue;
        }
        choices.push({ k: it.k, take: this.decides[i] });
      }
      const res = await SyncApi.apply(p, local, choices);
      if (!res.ok || !res.store) {
        this.tip = '电脑端没有返回合并结果，本次未改动本地资料';
        this.phase = 'diff';
        return;
      }
      const backup = StoreIO.backup(this.ctx(), 'before-sync');
      const finalStore = this.mergeSkips(res.store, local);
      StoreIO.save(this.ctx(), finalStore);
      this.resultText = `已同步 ${res.applied} 项，电脑端与手机端现在一致；本地 ${finalStore.projects.length} 个项目。` +
        (backup.length > 0 ? '同步前的资料已备份，可在同步页随时回退。' : '备份失败，请留意。');
      this.phase = 'done';
      this.tip = '';
    } catch (e) {
      this.tip = `同步失败（${(e as Error).message}），本地资料未改动`;
      this.phase = 'diff';
    }
  }

  /** 用户选「跳过」的项，按手机侧原样恢复，保证“跳过”确实等于不动 */
  private mergeSkips(adopted: Store, local: Store): Store {
    const out = StoreIO.normalize(adopted);
    for (let i = 0; i < this.items.length; i++) {
      const it = this.items[i];
      if (this.decides[i] !== 'skip') {
        continue;
      }
      const parts = it.k.split(':');
      if (parts[0] === 'proj' && parts.length >= 2) {
        const lid = parts[1];
        const lp = StoreIO.findProject(local, lid);
        const ai = out.projects.findIndex((p: Project) => p.id === lid);
        if (lp && ai >= 0) {
          out.projects[ai] = lp;
        } else if (lp && ai < 0) {
          out.projects.push(lp);
        } else if (!lp && ai >= 0) {
          out.projects.splice(ai, 1);
        }
      } else if (parts[0] === 'page' && parts.length >= 3) {
        const pid = parts[1];
        const gid = parts[2];
        const lp = StoreIO.findProject(local, pid);
        const lg = lp ? StoreIO.findPage(lp, gid) : undefined;
        const ap = StoreIO.findProject(out, pid);
        if (!ap) {
          continue;
        }
        const gi = ap.pages.findIndex((g: DocPage) => g.id === gid);
        if (lg && gi >= 0) {
          ap.pages[gi] = lg;
        } else if (lg && gi < 0) {
          ap.pages.push(lg);
        } else if (!lg && gi >= 0) {
          ap.pages.splice(gi, 1);
        }
      }
    }
    if (out.projects.length > 0 && !StoreIO.findProject(out, out.activeProjectId)) {
      out.activeProjectId = out.projects[0].id;
      out.activePageId = out.projects[0].pages.length > 0 ? out.projects[0].pages[0].id : '';
    }
    return out;
  }

  @Builder
  takeButton(idx: number, label: string, take: string) {
    Text(label)
      .fontSize(12)
      .fontColor(this.decides[idx] === take ? '#FFFFFF' : '#8A94A6')
      .padding({ left: 9, right: 9, top: 5, bottom: 5 })
      .margin({ right: 6 })
      .backgroundColor(this.decides[idx] === take ? '#2F6FED' : '#1B2330')
      .borderRadius(9)
      .onClick(() => {
        this.setDecide(idx, take);
      })
  }

  build() {
    Column() {
      Row() {
        Text('‹ 返回').fontSize(15).fontColor('#8A94A6').onClick(() => {
          router.back();
        })
        Blank()
        Text('手机同步').fontSize(17).fontColor('#EDF1F7').fontWeight(FontWeight.Medium)
        Blank()
        Text('重新比对').fontSize(13).fontColor(this.phase === 'diff' ? '#4C9AFF' : '#3A4351').onClick(() => {
          if (this.phase === 'diff') {
            this.loadDiff();
          }
        })
      }
      .width('100%')
      .padding({ left: 18, right: 18, top: 12, bottom: 10 })

      if (this.phase === 'idle' || this.phase === 'scanned') {
        Column() {
          Text('电脑端点「手机同步（二维码）」，把窗口里的码对准手机扫描；两端在同一局域网即可，不需要账号。')
            .fontSize(13)
            .fontColor('#8A94A6')
            .lineHeight(20)
            .margin({ bottom: 14 })
          Button(this.phase === 'scanned' ? '连接中…' : '扫一扫电脑上的二维码')
            .width('100%')
            .height(46)
            .backgroundColor('#2F6FED')
            .onClick(() => {
              if (this.phase === 'idle') {
                this.scanPair();
              }
            })
          TextInput({ text: this.manual, placeholder: '或粘贴 ASANINFO1|http://…|token' })
            .fontSize(12)
            .fontColor('#DDE3EC')
            .backgroundColor('#151B25')
            .margin({ top: 12 })
            .onChange((v: string) => {
              this.manual = v;
            })
          Button('用这串手输配对码连接')
            .width('100%')
            .height(40)
            .margin({ top: 10 })
            .backgroundColor('#1E2734')
            .fontColor('#D8DEE9')
            .onClick(() => {
              this.usePairText(this.manual);
            })
          if (this.tip.length > 0) {
            Text(this.tip).fontSize(12).fontColor('#E8A33D').margin({ top: 12 }).lineHeight(18)
          }
        }
        .padding({ left: 18, right: 18, top: 8 })
        .width('100%')
      }

      if (this.phase === 'diff' || this.phase === 'applying') {
        Row() {
          Text(`已连 ${this.device}`).fontSize(12).fontColor('#7FE3A0')
          Blank()
          Text(`${this.items.filter((it: SyncItem) => it.state !== 'same').length} 处差异`)
            .fontSize(12).fontColor('#8A94A6')
        }
        .width('100%')
        .padding({ left: 18, right: 18, bottom: 8 })

        List() {
          ForEach(this.items, (it: SyncItem, idx: number) => {
            ListItem() {
              Column() {
                Row() {
                  Text(kindText(it.kind))
                    .fontSize(11)
                    .fontColor('#4C9AFF')
                    .padding({ left: 6, right: 6, top: 2, bottom: 2 })
                    .backgroundColor('#172033')
                    .borderRadius(6)
                  Text(it.label)
                    .fontSize(13)
                    .fontColor('#DDE3EC')
                    .layoutWeight(1)
                    .maxLines(2)
                    .textOverflow({ overflow: TextOverflow.Ellipsis })
                    .margin({ left: 8 })
                  Text(stateText(it.state))
                    .fontSize(11)
                    .fontColor(it.state === 'conflict' ? '#E8A33D' : (it.state === 'same' ? '#5B6677' : '#8A94A6'))
                }
                if (it.state !== 'same') {
                  Row() {
                    this.takeButton(idx, '用电脑的', 'pc')
                    this.takeButton(idx, '用手机的', 'phone')
                    this.takeButton(idx, '两份都留', 'copy')
                    this.takeButton(idx, '跳过', 'skip')
                  }
                  .margin({ top: 8 })
                }
              }
              .alignItems(HorizontalAlign.Start)
              .width('100%')
              .padding(12)
              .backgroundColor('#151B25')
              .borderRadius(12)
            }
            .margin({ bottom: 8 })
          }, (it: SyncItem) => it.k)
        }
        .layoutWeight(1)
        .width('100%')
        .padding({ left: 18, right: 18 })
        .scrollBar(BarState.Off)

        Column() {
          if (this.tip.length > 0) {
            Text(this.tip).fontSize(12).fontColor('#E8A33D').margin({ bottom: 8 })
          }
          Button(this.phase === 'applying' ? '正在合并…' : '开始同步')
            .width('100%')
            .height(46)
            .backgroundColor('#2F6FED')
            .enabled(this.phase === 'diff')
            .onClick(() => {
              this.doApply();
            })
          Text('同步前手机端会自动备份一份；「跳过」的项目保持两端原样。')
            .fontSize(11)
            .fontColor('#5B6677')
            .margin({ top: 8 })
        }
        .width('100%')
        .padding({ left: 18, right: 18, top: 6, bottom: 14 })
      }

      if (this.phase === 'done') {
        Column() {
          Text('同步完成').fontSize(20).fontColor('#7FE3A0').fontWeight(FontWeight.Medium).margin({ bottom: 10 })
          Text(this.resultText).fontSize(13).fontColor('#B9C2D0').lineHeight(20)
          Button('回到项目列表')
            .width('100%')
            .height(46)
            .margin({ top: 18 })
            .backgroundColor('#2F6FED')
            .onClick(() => {
              router.back();
            })
          Button('再同步一次')
            .width('100%')
            .height(40)
            .margin({ top: 10 })
            .backgroundColor('#1E2734')
            .fontColor('#D8DEE9')
            .onClick(() => {
              this.phase = 'idle';
              this.items = [];
              this.tip = '';
            })
        }
        .padding({ left: 18, right: 18, top: 12 })
        .width('100%')
      }
    }
    .width('100%')
    .height('100%')
    .backgroundColor('#0E1116')
  }
}
