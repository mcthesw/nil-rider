// Compiled only into the isolated test executable. Events stay in SDL's queue.
// Use the real track predicates with synthetic samples in a throwaway session.
// Keep these unranked so a check cannot create records or touch the ride.
static bool goal_cases(nilrider::level& track) {
  using namespace nilrider;
  dynamicval<bool> unranked(loaded_or_planned, true);
  dynamicval<bool> manual(planning_mode, false);
  dynamicval<vector<ld>> scores(track.current_score, vector<ld>(track.goals.size()));
  auto at = track.start;
  auto sample = [&](ld seconds, bool pickup, ld speed, int won, int missed) {
    at.timer = seconds;
    at.vel = speed;
    if(pickup) at.where = track.triangles.front().where;
    return at.collect(&track) && at.goals == won && at.failed == missed;
    };
  if(&track == &spirallev)
    return sample(61, false, 1, 0, 1) && sample(70, true, 1, 2, 1);
  if(&track == &hilbertlev)
    return sample(56, false, 1, 0, 1) && sample(60, true, 1, 2, 1);
  if(&track != &longtrack) return false;

  if(track_goal(&track, 1, false).find("1:45") == string::npos ||
     track_goal(&track, 1, true).find("1 分 45 秒") == string::npos) return false;
  // Match the actual clock, including floating point drift at the deadline.
  auto clock_at = [](int seconds) {
    ld time = 0;
    for(int i=0; i<seconds*tps; ++i) time += 1./tps;
    return time;
    };
  if(!sample(clock_at(75), true, 1, 5, 0) || !sample(105.001, false, 0, 5, 2)) return false;
  at = track.start;
  if(!sample(75.001, false, 1, 0, 1) || !sample(97.44, true, 0, 6, 1)) return false;
  // After the first two deadlines, a legal finish still earns the third cup.
  at = track.start;
  if(!sample(110, false, 1, 0, 3) || !sample(clock_at(120), true, 1, 4, 3)) return false;
  at = track.start;
  if(!sample(110, false, 1, 0, 3) || !sample(120.001, true, 1, 0, 7)) return false;
  at = track.start;
  at.where[1] = -.01;
  if(!sample(1, false, 1, 0, 4) || !sample(115, true, 1, 0, 7)) return false;
  // A stop in the last sample must neither vanish nor overwrite earlier times.
  at = track.start;
  if(!sample(68, true, 1, 5, 0)) return false;
  dynamicval<vector<timestamp>> history(track.history, {track.start, at});
  dynamicval<plan_t> path(track.plan, {{track.start.where, hpxy(0,0)}, {at.where, hpxy(0,0)}});
  auto& last = track.history.back();
  last.t = 1;
  last.vel = 0;
  last.timer = clock_at(105);
  if(track.simulate() || last.goals != 7 || last.failed) return false;
  return track.current_score == vector<ld>{68,last.timer,68};
  }

void check_frame() {
  using namespace nilrider;
  // Offline replay owns its own frame clock and termination.
  if(desk::frames::pipe_out) return;
  static std::ifstream steps("qa.txt");
  static std::ofstream trace("qa.log");
  static int waiting=3;
  static int checkpoint=-1, length=-1;
  if(waiting>0) { --waiting; return; }
  string row;
  if(!std::getline(steps,row)) {trace<<"done"<<std::endl; std::exit(0);}
  std::istringstream line(row);
  string op, arg0;
  line>>op>>arg0;
  int arg=atoi(arg0.c_str());
  trace<<SDL_GetTicks()<<" "<<row<<" "<<int(desk::panel)<<" "<<curlev->name<<" "
       <<curlev->history.size()<<" "<<capture::tick_of(curlev->current)
       <<" p"<<paused<<" r"<<view_replay<<" m"<<desk::map_view<<" "<<desk::notice<<std::endl;
  if(op=="shot") {
    int w=vid.xres,h=vid.yres;
    std::vector<char> pixels(w*h*3);
    glPixelStorei(GL_PACK_ALIGNMENT,1);
    glReadPixels(0,0,w,h,GL_RGB,GL_UNSIGNED_BYTE,pixels.data());
    glPixelStorei(GL_PACK_ALIGNMENT,4);
    std::ofstream out(arg0+".ppm",std::ios::binary);
    out<<"P6\n"<<w<<" "<<h<<"\n255\n";
    for(int y=h-1;y>=0;--y) out.write(pixels.data()+w*3*y,w*3);
    }
  if(op=="interrupt") {trace.flush(); std::_Exit(0);}
  if(op=="close") {SDL_Event ev{}; ev.type=SDL_QUIT; SDL_PushEvent(&ev); waiting=20;}
  if(op=="wait") waiting=arg;
  if(op=="mods") {
    // SDL 1.2 does not derive modifier state from events pushed by the test.
    int bits=0;
    if(arg0=="ctrl") bits=KMOD_LCTRL;
    else if(arg0=="ctrl+shift") bits=KMOD_LCTRL | KMOD_LSHIFT;
    else if(arg0=="alt") bits=KMOD_LALT;
    else if(arg0=="shift") bits=KMOD_LSHIFT;
    else if(arg0!="none" && arg0!="0") std::exit(4);
    SDL_SetModState(SDLMod(bits));
    auto keys=SDL_GetKeyState(nullptr);
    keys[SDLK_LCTRL]=bool(bits & KMOD_LCTRL);
    keys[SDLK_LSHIFT]=bool(bits & KMOD_LSHIFT);
    keys[SDLK_LALT]=bool(bits & KMOD_LALT);
    }
  if(op=="pos") {
    int y;
    if(!(line>>y) || arg<0 || arg>=vid.xres || y<0 || y>=vid.yres) std::exit(4);
    SDL_Event ev{};
    ev.type=SDL_MOUSEMOTION;
    ev.motion.x=arg;
    ev.motion.y=y;
    ev.motion.xrel=arg-mousex;
    ev.motion.yrel=y-mousey;
    ev.motion.state=mousepressed ? SDL_BUTTON_LMASK : 0;
    SDL_PushEvent(&ev);
    waiting=2;
    }
  if(op=="hold" || op=="release") {
    // SDL 1.2 does not update its held-key array for SDL_PushEvent.
    // Only this isolated test process reads the synthetic held states.
    int count=0;
    auto keys=SDL_GetKeyState(&count);
    if(arg<0 || arg>=count) std::exit(4);
    keys[arg]=op=="hold";
    waiting=2;
    }
  if(op=="hover" || op=="miss") {
    int y=-1;
    for(auto& row:dialog::items) if(row.key==arg) y=row.position;
    if(y<0) std::exit(4);
    SDL_Event ev{};
    ev.type=SDL_MOUSEMOTION;
    ev.motion.x=op=="hover" ? dialog::itemx+8 : vid.xres-2;
    ev.motion.y=y;
    SDL_PushEvent(&ev);
    waiting=2;
    }
  if(op=="click" || op=="press" || op=="lift") {
    SDL_Event ev{};
    ev.type=SDL_MOUSEBUTTONDOWN;
    ev.button.button=arg;
    ev.button.x=mousex;
    ev.button.y=mousey;
    ev.button.state=SDL_PRESSED;
    if(op!="lift") SDL_PushEvent(&ev);
    ev.type=SDL_MOUSEBUTTONUP;
    ev.button.state=SDL_RELEASED;
    if(op!="press") SDL_PushEvent(&ev);
    waiting=2;
    }
  if(op=="key") {
    SDL_Event ev{};
    ev.type=SDL_KEYDOWN;
    ev.key.state=SDL_PRESSED;
    ev.key.keysym.sym=SDLKey(arg);
    ev.key.keysym.mod=SDL_GetModState();
    ev.key.keysym.unicode=arg<128 ? arg:0;
    if((ev.key.keysym.mod & KMOD_CTRL) && arg>='a' && arg<='z')
      ev.key.keysym.unicode=arg-'a'+1;
    SDL_PushEvent(&ev);
    ev.type=SDL_KEYUP;
    ev.key.state=SDL_RELEASED;
    SDL_PushEvent(&ev);
    waiting=2;
    }
  if(op=="ride") {
    desk::driver.ready=false;
    for(int i=0;i<arg;i++) {
      auto& at=curlev->current;
      at.heading_angle=std::atan2(at.where[1],at.where[0])+M_PI/2;
      nilrider::turn(10);
      }
    }
  if(op=="burst") {
    // Run a deterministic input sequence between displayed frames. Each
    // pair gives a key (zero for coasting) and its duration in ms.
    auto keys=SDL_GetKeyState(nullptr);
    int key,duration;
    if(arg<=0) std::exit(4);
    while(line>>key>>duration) {
      if(key<0 || key>=KEYSTATES || duration<0) std::exit(4);
      if(key) keys[key]=1;
      for(int ms=0;ms<duration;ms+=arg) nilrider::turn(std::min(arg,duration-ms));
      if(key) keys[key]=0;
      }
    if(!paused) desk::toggle_pause();
    }
  if(op=="coast") {
    desk::driver.ready=false;
    // Try actual downhill directions at each spawn. A tangent to the
    // first track can be uphill on a polar track, so it never rolls.
    for(int i=0;i<32 && curlev->current.timer==0;i++) {
      curlev->current.heading_angle=i*M_PI/16;
      nilrider::turn(10);
      }
    nilrider::turn(arg);
    }
  if(op=="stairs") stepped_display=bool(arg);
  if(op=="checkpoint") {
    checkpoint=capture::tick_of(curlev->current);
    length=isize(curlev->history);
    }
  bool ok=true;
  if(op=="goal_cases") ok=goal_cases(*curlev);
  if(op=="points") ok=isize(curlev->plan)==arg;
  if(op=="tool") ok=arg0.size()==1 && planmode==arg0[0];
  if(op=="anchor" || op=="outgoing" || op=="incoming") {
    ok=arg>=0 && arg<isize(curlev->plan);
    if(ok) {
      auto& p=curlev->plan[arg];
      auto target=p.at;
      if(op=="outgoing") target=target+p.vel*(1./3);
      if(op=="incoming") target=target-p.incoming()*(1./3);
      // box is the map-space width of five pixels. Allow two pixels for rounding.
      ok=std::hypot(target[0]-mousept[0],target[1]-mousept[1])<=std::abs(box)*.4;
      if(!ok) trace<<"target "<<target[0]<<" "<<target[1]<<" cursor "<<mousept[0]<<" "<<mousept[1]<<std::endl;
      }
    }
  if(op=="same") ok=checkpoint==capture::tick_of(curlev->current) && length==isize(curlev->history);
  if(op=="advanced") ok=capture::tick_of(curlev->current)>=arg;
  if(op=="earlier") ok=capture::tick_of(curlev->current)<checkpoint && isize(curlev->history)<length;
  if(op=="focus") {
    ok=false;
    for(auto& row:dialog::items)
      if(row.key==arg && row.body==dialog::highlight_text) ok=true;
    }
  if(op=="zero") ok=curlev->current.timer==0 && curlev->history.size()==1;
  if(op=="ready") ok=desk::driver.ready==bool(arg);
  if(op=="revs") ok=reversals==arg;
  if(op=="review") ok=desk::driver.after_rewind==bool(arg);
  if(op=="mouse") ok=desk::mouse_steer==bool(arg);
  if(op=="centered") ok=(min_gfx_slope==desk::default_pitch())==bool(arg);
  if(op=="preview") ok=desk::preview_track==all_levels.at(arg-1);
  if(op=="position") ok=desk::replay.position==arg;
  if(op=="at") ok=capture::tick_of(curlev->current)==arg;
  if(op=="triangles") ok=curlev->current.collected_triangles==arg;
  if(op=="goals") ok=curlev->current.goals==arg;
  if(op=="failed") ok=curlev->current.failed==arg;
  if(op=="practice") ok=desk::in_practice()==bool(arg);
  if(op=="unranked") ok=loaded_or_planned==bool(arg);
  if(op=="record") ok=(curlev->records[0][0]!=0)==bool(arg);
  if(op=="goal_ms") ok=!desk::recordings.empty() && std::llround(desk::recordings.front().first_goal*tps)==arg;
  if(op=="spool") ok=bool(desk::recording.spool)==bool(arg);
  if(op=="save_error") ok=desk::recording.failed==bool(arg);
  if(op=="captures") ok=isize(capture::runs())==arg;
  if(op=="depth") ok=isize(desk::parents)==arg;
  if(op=="replay") ok=view_replay==bool(arg);
  if(op=="paused") ok=paused==bool(arg);
  if(op=="screen") ok=(current_screen_cfunction()==nilrider::run)==bool(arg);
  if(op=="geo") ok=(pmodel==mdGeodesic)==bool(arg);
  if(op=="panel") ok=int(desk::panel)==arg;
  if(op=="planning") ok=planning_mode==bool(arg);
  if(op=="track") ok=curlev==all_levels.at(arg-1);
  if(op=="map") ok=desk::map_view==bool(arg);
  if(op=="library") ok=isize(capture::runs())>=arg;
  if(op=="hud") ok=desk::hud==arg;
  if(op=="lang") ok=desk::zh==bool(arg);
  if(!ok) { trace<<"FAIL "<<row<<std::endl; std::exit(4); }
  }
