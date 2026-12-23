// Keep the game's dialogs, navigation, font sizes and mouse hit testing.
namespace desk {
void option(const string& label,int key,reaction_t action) {
  dialog::addItem(label,key);
  dialog::add_action(action);
  }

void info(const string& label,color_t color=dialog::dialogcolor) {
  dialog::addInfo(label,color);
  dialog::lastItem().key=0;
  }

int track_key(level *l) {
  auto i=std::find(all_levels.begin(),all_levels.end(),l)-all_levels.begin();
  return '0'+(i+1)%10;
  }

void select_track() {
  open(page::tracks,'t',track_key(curlev));
  }

void choose_track() {
  dialog::init(tr("选择赛道","select the track"),0xC0C0FFFF,150,100);
  for(auto l:all_levels) {
    option(track_name(l,zh),track_key(l),[l]{
      preview_track=l;
      open(page::briefing,track_key(l));
      });
    }
  dialog::addBreak(100);
  info(tr("方向键选赛道，回车看目标，Esc 返回","arrows select, Enter shows goals, Esc returns"));
  }

void show_goals(level *track) {
  dialog::init();
  dialog::addBigItem(track_name(track,zh),0);
  dialog::lastItem().type=dialog::diInfo;
  dialog::addBreak(50);
  dialog::addHelp(track_help(track,zh));
  for(int i=0;i<isize(track->goals);i++) {
    dialog::addBreak(50);
    auto best=[&](int mode){auto& times=track->records[mode]; return i<isize(times)?times[i]:ld(0);};
    auto live=best(0), plan=best(1);
    string records;
    if(live) records=tr("手动 ","manual ")+format_timer(live);
    if(plan) records+=tr("  规划 ","  planning ")+format_timer(plan);
    if(records.empty()) records=tr("未达成","goal not obtained");
    info(records,track->goals[i].color);
    dialog::addHelp(track_goal(track,i,zh));
    }
  dialog::addBreak(70);
  option(tr("开始骑行","ride"),'c',[track]{start_track(track,false);});
  if(panel==page::home) option(tr("换赛道","change the track"),'t',select_track);
  option(tr("规划路线","planning mode"),'m',[track]{start_track(track,true);});
  if(panel==page::home)
    option(tr("已保存的回放","saved runs"),'h',[]{open(page::library,'h');});
  else dialog::add_key_action('t',back);
  }

void main_menu() {
  dialog::init(track_name(curlev,zh),0xC0C0FFFF,150,100);
  auto resume=[] {
    back();
    if(paused && (!planning_mode || view_replay)) toggle_pause();
    };
  option(view_replay ? tr("继续回放","resume replay") : tr("继续","continue"),'c',resume);
  dialog::add_key_action(SDLK_SPACE,resume);
  if(!view_replay && !planning_mode)
    option(tr("重新开始","restart"),'r',restart);
  option(view_replay ? tr("退出回放","leave replay") :
    planning_mode ? tr("预演","simulation") : tr("回放本局","view the replay"),SDLK_TAB,toggle_replay);
  if(!replay.from_file) option(tr("立即保存","save now"),SDLK_F8,save_recording);
  if(!view_replay) {
    option(tr("已保存的回放","saved runs"),'h',[]{open(page::library,'h');});
    dialog::addBreak(100);
    option(tr("换赛道","change the track"),'t',select_track);
    option(planning_mode ? tr("改为手动骑行","ride manually") : tr("规划路线","planning mode"),
      'm',[]{start_track(curlev,!planning_mode);});
    }
  option(tr("赛道说明和目标","track and goals"),'g',[]{open(page::options,'g');});
  option(tr("设置","change settings"),'o',[]{pushScreen(settings);});
  }

void library() {
  dialog::init(tr("已保存的回放","saved runs"),0xC0C0FFFF,150,100);
  if(recordings.empty()) info(tr("骑行后自动保存","rides are saved automatically"));
  for(int i=0;i<9 && library_page*9+i<isize(recordings);++i) {
    auto& saved=recordings[library_page*9+i];
    auto& m=saved.meta;
    string name=saved.dir.substr(saved.dir.find_last_of('/')+1);
    string type=m.source==capture::origin::estimate ? tr("估算","estimate") :
      m.source==capture::origin::practice ? tr("练习","practice") :
      m.plan ? tr("规划","plan") : tr("骑行","ride");
    if(name.size()>=19 && name[8]=='-')
      name=name.substr(4,2)+"/"+name.substr(6,2)+" "+name.substr(9,2)+":"+name.substr(11,2)+":"+name.substr(13,2);
    string result=saved.first_goal>0 ? tr("达标 ","goal ")+format_timer(saved.first_goal) :
      format_timer((m.count-1)/ld(tps));
    string label=name+"   "+track_name(m.track,zh)+"   "+type+"   "+result;
    option(label,'1'+i,[path=saved.dir,i]{load_recording(path,'1'+i);});
    }
  if(library_page>0) option(tr("上一页","previous"),'[',[]{library_page--;});
  if((library_page+1)*9<isize(recordings)) option(tr("下一页","next"),']',[]{library_page++;});
  }

void help() {
  dialog::init(tr("操作说明","controls"),0xC0C0FFFF,150,100);
  if(in_practice()) {
    info(tr("练习另存回放，不计纪录","practice saves separately, unranked"));
    info(tr("R 回到接手点    B 倒带    Esc 回原回放","R  retry from here    B  rewind    Esc  return to replay"));
    info(tr("A / D 转向    空格暂停或继续","A / D  steer    Space  pause or resume"));
    }
  else if(planning_mode && !view_replay) {
    info(tr("B 钢笔    单击落点，拖出手柄，点在线上插入","B  pen    Click to add, drag to curve, click path to insert"));
    info(tr("右键删点    右键空白处回钢笔    Alt 拖单侧手柄","Right-click a point to delete, blank space for pen    Alt  split handles"));
    info(tr("Ctrl+Z 撤销    Ctrl+Shift+Z 或 Ctrl+Y 重做","Ctrl+Z  undo    Ctrl+Shift+Z or Ctrl+Y  redo"));
    info(tr("A 强制加点    M 移动    I 插入    D 删除","A  append even over a point    M  move    I  insert    D  delete"));
    info(tr("Shift 锁定方向    方向键微调    拖动中按 Esc 取消","Shift  45-degree steps    Arrows  nudge    Esc  cancel drag"));
    info(tr("空格拖动平移    滚轮缩放    L 等高线","Space + drag to pan    Wheel to zoom    L  contours"));
    info(tr("Tab 预演    Esc 回到规划","Tab  simulate     Esc  return to plan"));
    }
  else {
    info(tr("向下坡转弯起步，平路靠惯性滑行","turn downhill to start, coast on level ground"));
    info(tr("A / D 或左右键转向    W / S 调镜头    C 回正","A / D or arrows  steer    W / S  tilt camera    C  reset view"));
    info(tr("按住左 Ctrl 微调    按住 B 倒带","hold left Ctrl for precision     hold B to rewind"));
    info(tr("松开 B 停住，按空格或转向继续","release B to stop, steer or press Space to resume"));
    info(tr("空格或 P 暂停    R 重来    T 选关","Space or P  pause     R  restart     T  tracks"));
    dialog::addBreak(60);
    info(tr("Esc 打开菜单，选择回放本局，Esc 返回","Esc opens menu, choose replay, Esc returns"));
    if(can_zh) info(tr("L 中英文切换    G 赛道目标","L  switch language    G  track goals"));
    info(tr("回放时左右方向键跳一秒，逗号和句号逐帧","in replay, left / right seek 1 s and , / . step at 60 fps"));
    info(tr("上下键跳到上次或下次拿三角的位置","up / down  previous or next pickup"));
    info(tr("手动回放暂停后，按回车接手练习","pause a manual replay and press Enter to practice"));
    }
  dialog::addBreak(60);
  info(tr("F6 测地线、恒向光线、俯视轨迹","F6  geodesic, constant direction, overhead"));
  if(!in_practice()) info(tr("自动保存    H 已存回放    F9 隐藏界面","auto-save     H  saved runs     F9  cycle HUD"));
  option(mouse_steer ? tr("鼠标转向    开","mouse steering    on") :
    tr("鼠标转向    关","mouse steering    off"),'m',[]{mouse_steer=!mouse_steer;persist();});
  }

// Resolve the selection by command rather than translated text. A new page
// starts on its first action. Esc restores the row that opened the subpage.
void focus_selection() {
  dialog::item *first=nullptr;
  for(auto& row:dialog::items) if(dialog::isitem(row)) {
    if(!first) first=&row;
    if(focus_key ? row.key==focus_key : row.body==dialog::highlight_text) {
      dialog::highlight_text=row.body;
      focus_key=0;
      return;
      }
    }
  if(first) dialog::highlight_text=first->body;
  focus_key=0;
  }

void menu_key(int sym,int uni) {
  if(sym=='l' && panel!=page::home) {
    for(auto& item:dialog::items)
      if(dialog::isitem(item) && item.body==dialog::highlight_text) focus_key=item.key;
    flip_language();
    return;
    }
  if(sym==SDLK_ESCAPE || sym==SDLK_BACKSPACE || (mousing && sym==SDLK_F1 && !uni)) {
    back();
    return;
    }
  if(sym=='w' || sym=='s') { uni=0; sym=sym=='w'?SDLK_UP:SDLK_DOWN; }
  if(sym==SDLK_KP_ENTER || sym==SDLK_RETURN) sym=uni=SDLK_RETURN;
  dialog::handleNavigation(sym,uni);
  }

void draw_menu() {
  recover_once();
  cmode=sm::SHOWCURSOR | sm::DIALOG_STRICT_X;
  poly_outline=0xFF;
  if(panel==page::home) {
    if(started || view_replay) main_menu();
    else show_goals(curlev);
    option(tr("操作说明","controls"),SDLK_F1,[]{open(page::help,SDLK_F1);});
    if(can_zh) option(tr("English","简体中文"),'l',[]{flip_language();focus_key='l';});
    option(tr("退出游戏","quit"),'q',[]{open(page::quit,'q');});
    }
  else if(panel==page::quit) {
    dialog::init(tr("退出游戏？","quit Nil Rider?"),0xC0C0FFFF,150,100);
    option(tr("返回","go back"),SDLK_ESCAPE,back);
    option(tr("确认退出","quit"),'y',[]{on_quit();});
    }
  else {
    if(panel==page::tracks) choose_track();
    if(panel==page::briefing) show_goals(preview_track);
    if(panel==page::help) help();
    if(panel==page::library) library();
    if(panel==page::options) {
      dialog::init(track_name(curlev,zh),0xC0C0FFFF,150,100);
      dialog::addHelp(track_help(curlev,zh));
      for(int i=0;i<isize(curlev->goals);++i) {
        info(track_goal(curlev,i,zh),curlev->goals[i].color);
        if(curlev->current_score[i]>0 && (curlev->current.goals & Flag(i)))
          info(format_timer(curlev->current_score[i]));
        else if(curlev->current.failed & Flag(i)) info(tr("本局未达成","failed this run"));
        }
      }
    dialog::addBreak(70);
    option(tr("返回","go back"),SDLK_ESCAPE,back);
    }
  if(recording.failed) info(tr("保存失败，检查磁盘后按 F8 重试","save failed, check disk and press F8"),0xFF6050);
  else if(recovery_failed) info(tr("有中断的轨迹未能恢复","could not recover an interrupted run"),0xFF6050);
  else if(ticks<notice_until) info(notice);
  focus_selection();
  dialog::display();
  keyhandler=menu_key;
  }
} // namespace desk
