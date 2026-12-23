// Included inside nilrider. The game's simulation and scoring still own live state.
namespace desk {
bool zh = true, can_zh = false, started = false;
int hud = 0;
int library_page = 0;
bool mouse_steer = false;
level *preview_track = nullptr;
struct recording {
  string dir;
  capture::manifest meta;
  ld first_goal;
  };
vector<recording> recordings;
string notice;
int notice_until = 0;

string tr(const char* cn, const char* en) { return zh ? cn : en; }
void tell(string message) {
  notice = std::move(message);
  notice_until = ticks + 3300;
  }

void read_options() {
  can_zh = !hr::studio_cjk.empty();
  string lang;
  int mouse = 0;
  std::ifstream file("studio-language.txt");
  if(file) file >> lang >> mouse;
  zh = can_zh && lang != "en";
  mouse_steer = mouse != 0;
  }

void persist() {
  std::ofstream file("studio-language.txt");
  file << (zh ? "zh" : "en") << " " << int(mouse_steer) << "\n";
  if(!file) tell(tr("设置未能写入磁盘", "Could not save preferences"));
  }

void flip_language() {
  if(!can_zh) { tell("Install Microsoft YaHei, SimHei or Noto Sans SC for Chinese."); return; }
  zh = !zh;
  // One-shot notices are already formatted in the old language.
  notice_until = 0;
  persist();
  }

// A menu visit remembers its caller and selection. Browsing never changes
// curlev. Only starting a ride or a plan replaces the active attempt.
struct location {
  page screen;
  int key;
  };
vector<location> parents;
int focus_key = 0;

void show(location next) {
  panel = next.screen;
  focus_key = next.key;
  dialog::highlight_text.clear();
  mousemoved = false;
  mouseaim_x = mouseaim_y = 0;
  holdmouse = false;
  move_id = -1;
  if(panel==page::ride) driver.enter();
  }

// Manual history stores pre-step states, with a duplicate t=0 after restart.
// Never write the replay cursor, camera, or archive records into live history.
bool already_saved();
bool recording_has_error();
string saved_name();
void recover_once();
struct replay_session {
  level *live = nullptr;
  timestamp before{}, overwritten{};
  bool was_paused = false, was_planning = false, had_loaded = false, old_map = false;
  bool from_file = false, original_geodesics = true, old_plan_dirty = false;
  capture::origin source = capture::origin::ride;
  int old_rewinds = 0, last_clock = 0, position = 0, end = 0;
  bool first_frame = false;
  int scrub_key = 0, repeat_at = 0;
  vector<timestamp> imported;
  vector<ld> score_backup;
  location origin{};
  vector<location> callers;

  const vector<timestamp>& timeline() const {
    return from_file ? imported : curlev->history;
    }
  int index_at(int ms) const {
    const auto& data = timeline();
    // Rewind + resume can also produce multiple states at any later tick.
    auto it = std::upper_bound(data.begin(), data.end(), ms,
      [](int t, const timestamp& s) { return t < capture::tick_of(s); });
    return it==data.begin() ? 0 : int(it-data.begin()-1);
    }
  void seek(int ms) {
    int previous = position;
    position = std::max(0, std::min(ms, end));
    last_clock = ticks;
    const auto& data = timeline();
    // Rebuild only the pitch filter on a cut. Never simulate or draw these samples.
    if(camera == camera_mode::automatic && (position < previous || position - previous > 250)) {
      pitch = {};
      for(int t=std::max(0, position-2000); t<position; t+=25)
        pitch.follow(curlev, data[index_at(t)]);
      }
    curlev->current = !from_file && !planning_mode && position >= end ?
      before : data[index_at(position)];
    curlev->current.centerview(curlev);
    }
  void presented() {
    if(first_frame && view_replay && !in_menu()) {
      first_frame=false;
      last_clock=SDL_GetTicks();
      }
    }
  void scrub(int key) {
    scrub_key=key;
    repeat_at=ticks+400;
    seek(position+(key==SDLK_LEFT ? -1000 : 1000));
    }
  void step() {
    if(in_menu() || first_frame || just_refreshing) return;
    if(scrub_key && !SDL12_GetKeyState(nullptr)[scrub_key]) scrub_key=0;
    if(scrub_key && ticks>=repeat_at) {
      seek(position+(scrub_key==SDLK_LEFT ? -1000 : 1000));
      repeat_at=ticks+120;
      }
    if(paused) return;
    int now = ticks;
    int delta = std::max(0, now-last_clock);
    if(position + delta >= end) {
      seek(end);
      paused = true;
      }
    else seek(position+delta);
    }
  void pickup(int direction) {
    // Each pickup only adds bits on the retained branch, so the rows for
    // one collection state form a contiguous interval.
    const auto& data=timeline();
    auto bits=curlev->current.collected_triangles;
    auto next=std::upper_bound(data.begin(),data.end(),bits,
      [](flagtype mask,const timestamp& row){return mask<row.collected_triangles;});
    paused=true;
    if(direction>0) {
      if(next!=data.end()) seek(capture::tick_of(*next));
      else if(!from_file && !planning_mode && before.collected_triangles!=bits) seek(end);
      else tell(tr("后面没有三角了","no later pickup"));
      return;
      }
    if(!bits || position==0) { seek(0); return; }
    auto start=std::lower_bound(data.begin(),next,bits,
      [](const timestamp& row,flagtype mask){return row.collected_triangles<mask;});
    if(start!=next && capture::tick_of(*start)<position) { seek(capture::tick_of(*start)); return; }
    if(start==data.begin()) { seek(0); return; }
    auto previous=std::lower_bound(data.begin(),start,(start-1)->collected_triangles,
      [](const timestamp& row,flagtype mask){return row.collected_triangles<mask;});
    seek(capture::tick_of(*previous));
    }
  void begin(capture::load_result *file = nullptr, int source_key = 0) {
    if(!seal_ride()) return;
    origin = {panel,source_key};
    callers.swap(parents);
    live = curlev;
    before = live->current;
    was_paused = paused;
    was_planning = planning_mode;
    had_loaded = loaded_or_planned;
    old_rewinds = reversals;
    old_map = map_view;
    old_plan_dirty = recompute_plan_transform;
    original_geodesics = pmodel==mdGeodesic;
    from_file = file != nullptr;
    source = file ? file->source : (planning_mode ? capture::origin::plan : capture::origin::ride);
    if(file) {
      curlev = file->track;
      curlev->init();
      imported = std::move(file->history);
      planning_mode = file->planning;
      reversals = file->reversals;
      }
    overwritten = curlev->current;
    score_backup = curlev->current_score;
    if(file) curlev->current_score = std::move(file->scores);
    end = int(std::llround((file || planning_mode ? timeline().back() : before).timer*tps));
    view_replay = true;
    paused = false;
    first_frame=true;
    scrub_key=0;
    show({page::ride,0});
    recompute_plan_transform = true;
    seek(0);
    }
  void leave() {
    if(!view_replay || !live) return;
    curlev->current = overwritten;
    curlev->current_score = std::move(score_backup);
    curlev = live;
    live = nullptr;
    curlev->current = before;
    planning_mode = was_planning;
    view_replay = false;
    paused = was_paused;
    loaded_or_planned = had_loaded;
    reversals = old_rewinds;
    map_view = old_map;
    if(original_geodesics) nil_set_geodesic();
    else nil_set_perspective();
    reset_projection();
    parents.clear();
    parents.swap(callers);
    show(origin);
    recompute_plan_transform = old_plan_dirty;
    mouseaim_x = mouseaim_y = 0;
    curlev->current.centerview(curlev);
    vector<timestamp>().swap(imported);
    notice_until=0;
    from_file = false;
    }
  };
replay_session replay;

void open(page target,int caller_key=0,int initial_key=0) {
  if(target==page::library && !seal_ride()) return;
  parents.push_back({panel,caller_key});
  show({target,initial_key});
  if(target==page::library) {
    library_page=0;
    recordings.clear();
    for(auto& path : capture::runs()) {
      capture::manifest details;
      try {
        if(!capture::describe(path, details)) continue;
        auto first = capture::goal_time(path,details);
        recordings.push_back({path,details,first});
        }
      catch(const std::filesystem::filesystem_error&) { continue; }
      }
    }
  }

void back() {
  if(parents.empty()) return;
  auto next = parents.back();
  parents.pop_back();
  show(next);
  if(panel==page::ride && view_replay) replay.last_clock=ticks;
  }

void toggle_pause() {
  if(view_replay) {
    if(paused && replay.position==replay.end) replay.seek(0);
    replay.last_clock=ticks;
    }
  if(!view_replay && paused) driver.resume();
  else paused = !paused;
  driver.clear_pointer();
  }

void toggle_replay() {
  if(view_replay) { replay.leave(); return; }
  if(planning_mode) pen::finish_simulation(*curlev);
  if(curlev->history.empty() ||
     (planning_mode ? curlev->history.back().timer : curlev->current.timer) <= 0) {
    tell(tr("有了行驶轨迹才能回放", "Ride a little before replaying"));
    return;
    }
  notice_until=0;
  replay.begin();
  }

void load_recording(const string& folder, int source_key) {
  auto data = capture::load_run(folder);
  if(!data.ok) {
    tell(tr("读取失败，已保留当前进度", "Cannot open recording. Current run kept."));
    return;
    }
  replay.begin(&data, source_key);
  }

void save_recording() {
  if(view_replay && replay.from_file) {
    tell(tr("已保存在回放里","already saved"));
    return;
    }
  if(!seal_ride()) return;
  if(already_saved()) tell(tr("已保存  ","Saved  ")+saved_name());
  else tell(tr("先骑一段","ride a little first"));
  }

void set_projection(bool geo) {
  if(geo) nil_set_geodesic();
  else nil_set_perspective();
  reset_projection();
  curlev->current.centerview(curlev);
  }

void cycle_view() {
  if(planning_mode && !view_replay) return;
  if(!map_view && pmodel == mdGeodesic) set_projection(false);
  else if(!map_view) { map_view=true; recompute_plan_transform=true; }
  else { map_view=false; set_projection(true); }
  }

void start_track(level *track,bool planning) {
  if(!seal_ride()) return;
  replay.leave();
  clear_capture();
  curlev = track;
  curlev->init();
  planning_mode=planning;
  map_view=false;
  holdmouse=false;
  move_id=-1;
  recompute_plan_transform=true;
  notice.clear();
  notice_until=0;
  started=true;
  clear_path(curlev);
  driver.reset();
  std::fill(curlev->current_score.begin(),curlev->current_score.end(),0);
  pen::reset_session();
  if(planning) { curlev->plan.clear(); curlev->init_plan(); planmode='b'; }
  parents.clear();
  show({page::ride,0});
  curlev->current.centerview(curlev);
  }
} // namespace desk

void restart() {
  desk::start_track(curlev,planning_mode);
  }
