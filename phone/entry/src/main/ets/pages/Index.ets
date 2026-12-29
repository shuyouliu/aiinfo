import { common } from '@kit.AbilityKit';
import { router } from '@kit.ArkUI';
import { DocPage, Project, Store, StoreIO } from '../model/Store';

const GITEE_RELEASES: string = 'https://gitee.com/shuyouliu/aiinfo/releases';
const GITHUB_RELEASES: string = 'https://github.com/shuyouliu/aiinfo/releases';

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

  private reload(): void {
    this.store = StoreIO.load(this.ctx());
    this.backups = StoreIO.backupCount(this.ctx());
  }

  private openUrl(url: string): void {
    const ctx = this.ctx();
    ctx.startAbility({
      action: 'ohos.want.action.viewData',
      entities: ['entity.system.browsable'],
      uri: url
    }).catch(() => {
      this.tip = `没能打开浏览器，请手动访问 ${url}`;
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
          .height(42)
          .margin({ left: 10 })
          .layoutWeight(1)
          .backgroundColor('#1E2734')
          .fontColor('#D8DEE9')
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

      Row() {
        Column() {
          Text('电脑版 AsanInfo（Windows）').fontSize(14).fontColor('#EDF1F7')
          Text('单文件 555 KB，装上后手机扫码就是同一份资料').fontSize(11).fontColor('#8A94A6').margin({ top: 3 })
        }
        .alignItems(HorizontalAlign.Start)
        .layoutWeight(1)
        Text('下载 ›').fontSize(13).fontColor('#4C9AFF').onClick(() => {
          this.openUrl(GITEE_RELEASES);
        })
      }
      .width('100%')
      .padding({ left: 14, right: 14, top: 12, bottom: 12 })
      .backgroundColor('#151B25')
      .borderRadius(12)
      .margin({ left: 18, right: 18, bottom: 8 })
      .onClick(() => {
        this.openUrl(GITEE_RELEASES);
      })

      Text('Gitee 打不开？用 GitHub 镜像下载')
        .fontSize(11)
        .fontColor('#6F7A8B')
        .margin({ bottom: 8 })
        .onClick(() => {
          this.openUrl(GITHUB_RELEASES);
        })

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
      .padding({ left: 18, right: 18 })
      .scrollBar(BarState.Off)

      Column() {
        Text(this.tip.length > 0 ? this.tip : `本地备份 ${this.backups} 份，同步前会自动再备份一次`)
          .fontSize(12)
          .fontColor(this.tip.length > 0 ? '#E8A33D' : '#6F7A8B')
          .margin({ bottom: 6 })
      }
      .width('100%')
      .padding({ bottom: 14 })
    }
    .width('100%')
    .height('100%')
    .backgroundColor('#0E1116')
  }
}
