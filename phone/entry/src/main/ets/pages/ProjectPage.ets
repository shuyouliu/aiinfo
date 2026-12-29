import { common } from '@kit.AbilityKit';
import { router } from '@kit.ArkUI';
import { DocPage, Project, Store, StoreIO } from '../model/Store';

interface PageParams {
  pid: string;
}

@Entry
@Component
struct ProjectPage {
  @State store: Store = StoreIO.empty();
  @State proj: Project | null = null;
  @State page: DocPage | null = null;
  @State text: string = '';
  @State tip: string = '';
  @State dirty: boolean = false;

  private pid: string = '';

  private ctx(): common.UIAbilityContext {
    return getContext(this) as common.UIAbilityContext;
  }

  aboutToAppear(): void {
    const p = router.getParams() as PageParams;
    this.pid = p && p.pid ? p.pid : '';
    this.load();
  }

  private load(): void {
    const s = StoreIO.load(this.ctx());
    this.store = s;
    const pr = StoreIO.findProject(s, this.pid);
    this.proj = pr ? pr : null;
    if (pr) {
      const g = StoreIO.findPage(pr, s.activePageId);
      const use = g ? g : (pr.pages.length > 0 ? pr.pages[0] : null);
      this.page = use;
      this.text = use ? use.text : '';
    }
  }

  private commit(): void {
    const pr = this.proj;
    const g = this.page;
    if (!pr || !g) {
      return;
    }
    if (this.text !== g.text) {
      g.text = this.text;
      g.updatedAt = Date.now();
      pr.updatedAt = Date.now();
      this.dirty = true;
    }
    this.store.activeProjectId = pr.id;
    this.store.activePageId = g.id;
    StoreIO.save(this.ctx(), this.store);
    this.dirty = false;
    this.tip = '已保存';
  }

  build() {
    Column() {
      Row() {
        Text('‹ 返回').fontSize(15).fontColor('#C3CBD8').onClick(() => {
          this.commit();
          router.back();
        })
        Blank()
        Text('保存').fontSize(15).fontColor('#4C9AFF').onClick(() => {
          this.commit();
        })
      }
      .width('100%')
      .padding({ left: 18, right: 18, top: 12, bottom: 8 })

      TextInput({ text: this.proj ? this.proj.name : '' })
        .fontSize(18)
        .fontColor('#EDF1F7')
        .backgroundColor('#151B25')
        .borderRadius(10)
        .padding({ left: 12 })
        .margin({ left: 18, right: 18, bottom: 10 })
        .onChange((v: string) => {
          const pr = this.proj;
          if (pr) {
            pr.name = v;
            pr.updatedAt = Date.now();
            this.tip = '未保存';
          }
        })

      Scroll() {
        Row() {
          ForEach(this.proj ? this.proj.pages : [], (g: DocPage) => {
            Text(g.name)
              .fontSize(13)
              .fontColor(this.page && this.page.id === g.id ? '#FFFFFF' : '#C3CBD8')
              .padding({ left: 12, right: 12, top: 6, bottom: 6 })
              .margin({ right: 8 })
              .backgroundColor(this.page && this.page.id === g.id ? '#2F6FED' : '#1B2330')
              .borderRadius(14)
              .onClick(() => {
                this.commit();
                this.store.activePageId = g.id;
                this.page = g;
                this.text = g.text;
                this.tip = '';
              })
          }, (g: DocPage) => g.id)
          Text('＋ 新页')
            .fontSize(13).fontColor('#4C9AFF')
            .padding({ left: 12, right: 12, top: 6, bottom: 6 })
            .backgroundColor('#172033')
            .borderRadius(14)
            .onClick(() => {
              const pr = this.proj;
              if (!pr) {
                return;
              }
              this.commit();
              const gid = StoreIO.newId('g');
              const g: DocPage = { id: gid, name: `新页 ${pr.pages.length + 1}`, text: '', updatedAt: Date.now() };
              pr.pages.push(g);
              pr.updatedAt = Date.now();
              this.store.activePageId = gid;
              StoreIO.save(this.ctx(), this.store);
              this.page = g;
              this.text = '';
              this.tip = '已新建页';
            })
        }
        .padding({ left: 18, right: 18 })
      }
      .scrollable(ScrollDirection.Horizontal)
      .scrollBar(BarState.Off)
      .width('100%')
      .height(44)

      TextArea({ text: this.text, placeholder: '在这里记录命令、链接、账号线索……' })
        .fontSize(14)
        .fontColor('#E8EDF5')
        .placeholderColor('#9AA4B4')
        .backgroundColor('#141A23')
        .borderRadius(12)
        .padding(12)
        .layoutWeight(1)
        .width('100%')
        .onChange((v: string) => {
          this.text = v;
          this.dirty = true;
        })

      Row() {
        Text(this.tip.length > 0 ? this.tip : (this.dirty ? '有改动未保存' : ''))
          .fontSize(12)
          .fontColor(this.dirty ? '#E8A33D' : '#6F7A8B')
        Blank()
        Text('全部保存')
          .fontSize(13)
          .fontColor('#4C9AFF')
          .onClick(() => {
            this.commit();
          })
      }
      .width('100%')
      .padding({ left: 18, right: 18, top: 8, bottom: 12 })
    }
    .width('100%')
    .height('100%')
    .backgroundColor('#0E1116')
  }

  onPageHide(): void {
    if (this.dirty) {
      this.commit();
    }
  }
}
