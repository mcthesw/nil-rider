// The map uses the level's real floor mesh and texture. Never invoke the
// planning editor to view a ride: it changes the selected simulated state.
namespace desk {
void draw_overhead() {
  if(just_refreshing) return;
  curlev->init_textures();
  dynamicval<eGeometry> g(geometry,gEuclid);
  dynamicval<eModel> pm(pmodel,mdDisk);
  dynamicval<bool> ga(vid.always3,false);
  dynamicval<geometryinfo1> gi(ginf[gEuclid].g,giEuclid2);
  dynamicval<color_t> po(poly_outline);
  check_cgi();
  cgi.require_shapes();
  curlev->init_shapes();
  initquickqueue();
  dynamicval<shiftmatrix> restore(curlev->plan_transform);
  curlev->compute_plan_transform();
  auto& T=curlev->plan_transform;
  auto& mesh=queuepolyat(T,curlev->shPlanFloor,0xFFFFFFFF,PPR::FLOOR);
  mesh.tinf=&curlev->uniltinf;
  curlev->uniltinf.texture_id=curlev->unil_texture->textureid;

  auto& s=curlev->current;
  const auto& data=view_replay ? replay.timeline() : curlev->history;
  int n=view_replay ? replay.index_at(replay.position)+1 : isize(data);
  ld units_per_px=std::max((curlev->real_maxx-curlev->real_minx)/vid.xres,
                           (curlev->real_maxy-curlev->real_miny)/vid.yres);
  int step=std::max(1,n/3000);
  auto trail=[&](color_t col,ld width) {
    auto old=vid.linewidth;
    vid.linewidth=width;
    for(int i=0;i<n;i+=step) curvepoint(hpxy(data[i].where[0],data[i].where[1]));
    curvepoint(hpxy(s.where[0],s.where[1]));
    queuecurve(T,col,0,PPR::ITEM);
    vid.linewidth=old;
    };
  trail(0x101D2BFF,6);
  trail(0x65FFECFF,3);
  auto point=[&](ld angle,ld r) {
    curvepoint(hpxy(s.where[0]+r*cos(s.heading_angle+angle)*units_per_px,
                    s.where[1]+r*sin(s.heading_angle+angle)*units_per_px));
    };
  ld size=std::max(12,vid.fsize*2/3);
  point(0,size);
  point(2.47,size*.85);
  point(M_PI,size*.37);
  point(-2.47,size*.85);
  point(0,size);
  queuecurve(T,0x071522FF,0xFFB14DFF,PPR::LIZEYE);
  quickqueue();
  glflush();
  }

void step_frame(int direction) {
  paused=true;
  // Round to a frame boundary, rather than accumulating 17 ms of drift.
  int now=std::lround(replay.position*60./1000.);
  replay.seek(std::lround((now+direction)*1000./60));
  }

constexpr int undo_plan=2510, redo_plan=2511;

void ride_key(int sym,int uni) {
  int k=sym ? sym:uni;
  // The host turns a right-click into F1, but sends no character with it.
  if(mousing && sym==SDLK_F1 && !uni) {
    if(in_practice()) practice.leave();
    else if(planning_mode && !view_replay) { holdmouse=false; move_id=-1; planmode='p'; }
    else if(view_replay) replay.leave();
    return;
    }
  if(k>0 && k<512 && !planning_mode && !view_replay) {
    int mapped=multi::scfg.keyaction[k];
    if(mapped==16+5) k='p';
    if(mapped==16+7) k='r';
    if(mapped==16+8) k=SDLK_ESCAPE;
    }
  if(in_practice() && (k==SDLK_ESCAPE || k==PSEUDOKEY_MENU)) { practice.leave(); return; }
  if(k==SDLK_ESCAPE && view_replay) { replay.leave(); return; }
  if(k==SDLK_ESCAPE || k==PSEUDOKEY_MENU) { open(page::home); return; }
  if(k==SDLK_F1) { open(page::help); return; }
  // L toggles contour lines in the route editor. It remains available there.
  if(view_replay || !planning_mode) {
    if(k=='l') { flip_language(); return; }
    if(k=='g') { open(page::options); return; }
    }
  if(k==SDLK_F6) {
    cycle_view();
    if(hud==0 && (!planning_mode || view_replay)) {
      tell(map_view ? tr("俯视轨迹","overhead") :
        pmodel==mdGeodesic ? tr("测地线","geodesics") : tr("恒向光线","constant direction"));
      notice_until=ticks+900;
      }
    return;
    }
  if(k==SDLK_F8) { save_recording(); return; }
  if(k==SDLK_F9) { hud=(hud+1)%3; notice.clear(); notice_until=0; return; }
  if(view_replay) {
    if(k==SDLK_UP || k==SDLK_DOWN) { notice_until=0; replay.pickup(k==SDLK_DOWN ? 1 : -1); }
    if(k==SDLK_RETURN || k==SDLK_KP_ENTER) {
      if(planning_mode) tell(tr("只有手动骑行的回放能接手","only manual replays support practice"));
      else if(!paused) tell(tr("先按空格暂停，再按回车接手","pause with Space, then press Enter to practice"));
      else practice.begin();
      return;
      }
    if(k==SDLK_LEFT || k==SDLK_RIGHT) replay.scrub(k);
    if(k==SDLK_HOME) { replay.seek(0); paused=true; }
    if(k==SDLK_END) { replay.seek(replay.end); paused=true; }
    if(k==',' || k=='.') step_frame(k==','?-1:1);
    if(k==SDLK_SPACE || k=='p') toggle_pause();
    if(k=='a' || k=='d') tell(tr("正在回放，Esc 返回","watching replay, Esc to return"));
    return;
    }
  if(k=='t' && !in_practice()) { select_track(); return; }
  if(k=='h' && !in_practice()) { open(page::library); return; }
  if(planning_mode) {
    if(k==undo_plan || k==redo_plan) {
      if(pen::tool.step(*curlev,k==redo_plan)) notice_until=0;
      return;
      }
    if(k==SDLK_TAB) { toggle_replay(); return; }
    curlev->handle_planning(sym,uni);
    return;
    }
  if(k=='r') { if(in_practice()) practice.retry(); else restart(); return; }
  if(k=='c') {
    min_gfx_slope=M_PI/2;
    driver.clear_pointer();
    curlev->current.centerview(curlev);
    return;
    }
  if(k==SDLK_SPACE || k=='p') { toggle_pause(); return; }
  if(paused && !driver.after_rewind) handlePanning(sym,uni);
  }

string planning_label(char c) {
  switch(c) {
    case 'b': return tr("钢笔","Pen");
    case 'a': return tr("加点","Add");
    case 'p': return tr("平移","Pan");
    case 'm': return tr("移动","Move");
    case 'i': return tr("插入","Insert");
    case 'd': return tr("删除","Delete");
    case 'l': return tr("等高线","Contours");
    }
  return {};
  }

void speed_legend() {
  int size=vid.fsize*4/5;
  int x=vid.fsize;
  // The three dial centres are fixed at y=80 with radius 40, even in 4K.
  int y=vid.fsize+size/2<40 ? vid.fsize : 120+size;
  auto key=[&](color_t col,string label) {
    displayfr(x,y,1,size,label,col>>8,0);
    x+=textwidth(size,label)+size;
    };
  key(pen::gaining,tr("加速","Speeding up"));
  key(pen::steady,tr("近匀速","Steady"));
  key(pen::losing,tr("减速","Slowing down"));
  }

void controls() {
  if(hud!=2 && paused && (view_replay || !planning_mode)) {
    string label=view_replay ?
      (replay.position==replay.end ? tr("回放结束，空格重播，Esc 返回","replay ended -- space to replay, Esc to return") :
       planning_mode ? tr("预演暂停，空格继续，Esc 返回","paused -- space to play, Esc to return") :
        tr("回放暂停，回车接手练习，空格继续","paused -- Enter to practice, space to play")) :
      in_practice() && driver.after_rewind ? tr("练习，转向或按空格继续","practice -- steer or press space to continue") :
      driver.after_rewind ? tr("倒带暂停，转向或按空格继续","rewind stopped -- steer or press space to continue") :
      tr("已暂停，按空格继续","paused -- press space to continue");
    // Leave the rider and the upcoming bend visible while choosing a point.
    int y=(map_view || view_replay || driver.after_rewind || in_practice())
      ? vid.fsize*2 : current_display->ycenter;
    displayButton(current_display->xcenter,y,label,'p',8,2);
    }
  if(!hud || (planning_mode && !view_replay)) {
    int x=vid.fsize;
    auto button=[&](int c,string label,color_t col=dialog::dialogcolor) {
      if(displayfr(x,vid.yres-vid.fsize,1,vid.fsize,label,col,0)) {
        displayfr(x,vid.yres-vid.fsize,1,vid.fsize,label,0xFFFF00,0);
        getcstat=c;
        }
      x+=textwidth(vid.fsize,label)+vid.fsize;
      };
    if(planning_mode && !view_replay) {
      if(curlev->plan.size()>1 && hud!=2) speed_legend();
      for(auto& b:buttons) button(b.first,planning_label(b.first),planmode==b.first ? 0xFFD500:dialog::dialogcolor);
      button(SDLK_TAB,tr("预演","simulation"));
      auto undo=tr("撤销","Undo"), redo=tr("重做","Redo");
      auto menu=tr("菜单 [Esc]","menu [Esc]");
      if(x+textwidth(vid.fsize,undo+redo+menu)+3*vid.fsize<=vid.xres) {
        button(undo_plan,undo,pen::tool.past.empty() ? 0x737373 : dialog::dialogcolor);
        button(redo_plan,redo,pen::tool.future.empty() ? 0x737373 : dialog::dialogcolor);
        }
      }
    else {
      if(view_replay) button(SDLK_ESCAPE,tr("退出回放 [Esc]","leave replay [Esc]"),0xFF0000);
      else if(in_practice()) button('r',tr("练习重来 [R]","retry practice [R]"));
      else button('r',tr("重来 [R]","restart [R]"));
      button('p',paused ? tr("继续","resume") : tr("暂停","pause"),paused ? 0xFF0000:dialog::dialogcolor);
      }
    if(in_practice()) button(SDLK_ESCAPE,tr("返回回放 [Esc]","back to replay [Esc]"));
    else button(PSEUDOKEY_MENU,view_replay ? tr("菜单","menu") : tr("菜单 [Esc]","menu [Esc]"));
    }
  if(recording.failed) {
    displayfr(vid.xres/2,vid.yres-vid.fsize*3,2,vid.fsize*4/5,
      tr("轨迹未保存，请检查磁盘后按 F8 重试","save failed, check disk then press F8"),0xFF6050,8);
    return;
    }
  if(hud==2) return;
  if(ticks<notice_until)
    displayfr(vid.xres/2,vid.yres-vid.fsize*3,2,vid.fsize*4/5,notice,0xFFFFFF,8);
  else if(!hud && !view_replay && !planning_mode && !paused && !backing) {
    string hint;
    if(driver.ready) hint=tr("按 A / D 转向下坡起步","steer downhill with A / D to start");
    else if(!running) {
      char tile=curlev->mapchar(curlev->current.where);
      hint=(tile=='!' || tile=='r') ?
        tr("按住 B 倒带，R 重来","hold B to rewind or R to restart") :
        tr("转向下坡，或按住 B 倒带","steer downhill or hold B to rewind");
      }
    if(!hint.empty())
      displayfr(vid.xres/2,vid.yres-vid.fsize*3,2,vid.fsize*4/5,hint,0xFFFFFF,8);
    }
  }
} // namespace desk

void run() {
  clearMessages();
  dialog::init();
  if(desk::in_menu()) { desk::draw_menu(); return; }
  smooth_scrolling=paused && !view_replay && !planning_mode && !desk::driver.after_rewind;
  cmode=sm::PANNING | sm::NORMAL;
  if(view_replay) desk::replay.step();
  if(planning_mode || view_replay || paused || !desk::mouse_steer || desk::map_view ||
     (!aimspeed_mouse_x && !aimspeed_mouse_y))
    cmode|=sm::SHOWCURSOR;
  #if NIL_STUDIO_CHECKS
  cmode|=sm::SHOWCURSOR;
  #endif
  gamescreen();
  if(planning_mode && !view_replay) {
    if(pen::canvas.resized(vid.xres,vid.yres)) recompute_plan_transform=true;
    curlev->draw_planning_screen();
    if(!pen::tool.dragging() && !just_refreshing)
      pen::simulate_frame(*curlev);
    }
  else if(desk::map_view) desk::draw_overhead();
  if(desk::hud!=2 && !desk::map_view && !just_refreshing)
    curlev->current.draw_instruments(curlev);
  if(desk::frames::pipe_out) {
    if(!just_refreshing) {
      desk::frames::labels();
      desk::frames::ready=true;
      }
    }
  else desk::controls();
  keyhandler=desk::ride_key;
  }
