import { common } from '@kit.AbilityKit';
import { pasteboard } from '@kit.BasicServicesKit';
import { router } from '@kit.ArkUI';
import { DocPage, Project, Store, StoreIO } from '../model/Store';

const PC_DOWNLOAD_URL: string = 'https://gitee.com/shuyouliu/aiinfo/releases';

@Entry
@Component
struct Index {
  @State store: Store = StoreIO.empty();
  @State backups: number = 0;
  @State tip: string = '';

  private ctx(): common.UIAbilityContext {
    return getContext(this) as common.UIAbilityContext;
  }

  aboutToAppear(): void {
    this.reload();
  }

  onPageShow(): void {
    this.reload();
  }

  private reload(): void {
    this.store = StoreIO.load(this.ctx());
    this.backups = StoreIO.backupCount(this.ctx());
  }

  private copyUrl(): void {
    const data = pasteboard.createData(pasteboard.MIMETYPE_TEXT_PLAIN, PC_DOWNLOAD_URL);
    pasteboard.getSystemPasteboard().setData(data).then(() => {
      this.tip = '电脑版链接已复制，粘到浏览器里打开';
    }).catch(() => {
      this.tip = '复制失败，长按上面那行链接也能复制';
    });
  }

  build() {
    Column() {
      Row() {
        Column() {
          Text('阿三信息').fontSize(22).fontWeight(FontWeight.Bold).fontColor('#F2F5FA')
          Text('手机与电脑同一份资料，扫码即可双向同步').fontSize(12).fontColor('#8A94A6').margin({ top: 4 })
        }.alignItems(HorizontalAlign.Start).layoutWeight(1)
        Text(`${this.store.projects.length} 个项目`).fontSize(12).fontColor('#8A94A6')
      }
      .width('100%')
      .padding({ left: 18, right: 18, top: 16, bottom: 12 })

      Row() {
        Button('扫一扫同步')
          .fontSize(15)
          .height(42)
          .layoutWeight(1)
          .backgroundColor('#2F6FED')
          .onClick(() => {
            router.pushUrl({ url: 'pages/SyncPage' }).catch(() => {
              this.tip = '打开同步页失败';
            });
          })
        Button('新建项目')
          .fontSize(15)
          .fontWeight(FontWeight.Medium)
          .height(42)
          .margin({ left: 10 })
          .layoutWeight(1)
          .backgroundColor('#2B3646')
          .fontColor('#F5F8FF')
          .onClick(() => {
            const s = this.store;
            const pid = StoreIO.newId('p');
            const gid = StoreIO.newId('g');
            const page: DocPage = { id: gid, name: '默认', text: '', updatedAt: Date.now() };
            const proj: Project = {
              id: pid, name: '新项目', pages: [page], shortcuts: [], accounts: [], updatedAt: Date.now()
            };
            s.projects.push(proj);
            s.activeProjectId = pid;
            s.activePageId = gid;
            StoreIO.save(this.ctx(), s);
            this.reload();
            router.pushUrl({ url: 'pages/ProjectPage', params: { pid: pid } });
          })
      }
      .width('100%')
      .padding({ left: 18, right: 18, bottom: 10 })

      Column() {
        Text('电脑版 AsanInfo（Windows，555 KB 单文件）').fontSize(13).fontColor('#EDF1F7')
        Row() {
          Text(PC_DOWNLOAD_URL)
            .fontSize(11)
            .fontColor('#8FB6FF')
            .layoutWeight(1)
            .maxLines(2)
            .copyOption(CopyOptions.LocalDevice)
          Button('复制')
            .fontSize(11)
            .fontColor('#D8DEE9')
            .height(28)
            .padding({ left: 12, right: 12 })
            .backgroundColor('#2A3444')
            .margin({ left: 8 })
            .onClick(() => {
              this.copyUrl();
            })
        }
        .width('100%')
        .alignItems(VerticalAlign.Center)
        .margin({ top: 6 })
        Text('长按链接也能复制，粘到浏览器打开；手机上先扫码同步，电脑端装好两边同一份资料')
          .fontSize(10)
          .fontColor('#7A8494')
          .margin({ top: 6 })
      }
      .alignItems(HorizontalAlign.Start)
      .width('100%')
      .padding({ left: 14, right: 14, top: 12, bottom: 12 })
      .backgroundColor('#151B25')
      .borderRadius(12)
      .margin({ left: 18, right: 18, bottom: 10 })

      List() {
        ForEach(this.store.projects, (p: Project) => {
          ListItem() {
            Row() {
              Column() {
                Text(p.name).fontSize(16).fontColor('#EDF1F7').maxLines(1).textOverflow({ overflow: TextOverflow.Ellipsis })
                Text(`${p.pages.length} 页 · ${p.accounts.length} 个账号`)
                  .fontSize(12).fontColor('#8A94A6').margin({ top: 4 })
              }.alignItems(HorizontalAlign.Start).layoutWeight(1)
              Text('›').fontSize(22).fontColor('#5B6677')
            }
            .width('100%')
            .padding({ left: 16, right: 16, top: 14, bottom: 14 })
            .backgroundColor('#151B25')
            .borderRadius(12)
          }
          .margin({ bottom: 10 })
          .onClick(() => {
            router.pushUrl({ url: 'pages/ProjectPage', params: { pid: p.id } });
          })
        }, (p: Project) => p.id)
      }
      .layoutWeight(1)
      .width('100%')
      .padding({ left: 18, right: 18, bottom: 6 })
      .scrollBar(BarState.Off)

      Column() {
        Text(this.tip.length > 0 ? this.tip : `本地备份 ${this.backups} 份，同步前会自动再备份一次`)
          .fontSize(12)
          .fontColor(this.tip.length > 0 ? '#E8A33D' : '#7F8A9B')
          .margin({ bottom: 6 })
      }
      .width('100%')
      .padding({ top: 6, bottom: 14 })
      .backgroundColor('#0E1116')
    }
    .width('100%')
    .height('100%')
    .backgroundColor('#0E1116')
  }
}
