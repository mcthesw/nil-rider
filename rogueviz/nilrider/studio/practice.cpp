// Pause a manual replay and temporarily take control of its displayed state.
// The backing vectors never alias those used by the player or by F8.
namespace desk {
struct practice_session {
  bool active=false;
  timestamp mark{};
  vector<timestamp> original_history;
  vector<ld> original_scores;
  driving_input previous_input;
  int previous_rewinds=0;
  bool old_loaded=false, old_running=false, old_backing=false, old_crash=false;
  bool old_map=false, old_geo=false;
  ld old_tilt=0;

  void retry() {
    if(!seal_ride()) return;
    clear_capture();
    driver.reset();
    driver.ready=false;
    driver.after_rewind=true;
    paused=true;
    loaded_or_planned=true; // timestamp::collect may score, but must not write records.
    // The capture contains a whole-run count, not the count at this instant.
    reversals=0;
    curlev->history.assign(1,mark);
    curlev->current=mark;
    for(int i=0;i<isize(original_scores);++i)
      curlev->current_score[i]=(mark.goals & Flag(i)) ? original_scores[i] : 0;
    min_gfx_slope=old_tilt;
    crash_sound=true;
    notice_until=0;
    driver.enter();
    curlev->current.centerview(curlev);
    }

  void begin() {
    if(!view_replay || !paused || planning_mode || active) return;
    char tile=curlev->mapchar(curlev->current.where);
    if(tile=='!' || tile=='r') {
      tell(tr("此处已撞停，按左方向键退一秒","off track, press left to go back one second"));
      return;
      }
    mark=curlev->current;
    previous_input=driver;
    previous_rewinds=reversals;
    old_loaded=loaded_or_planned;
    old_running=running;
    old_backing=backing;
    old_crash=crash_sound;
    old_map=map_view;
    old_geo=pmodel==mdGeodesic;
    old_tilt=min_gfx_slope;
    original_scores=curlev->current_score;
    original_history.swap(curlev->history);
    view_replay=false;
    active=true;
    retry();
    }

  void leave() {
    if(!active || !seal_ride()) return;
    clear_capture();
    original_history.swap(curlev->history);
    vector<timestamp>().swap(original_history);
    curlev->current_score=std::move(original_scores);
    driver=previous_input;
    reversals=previous_rewinds;
    loaded_or_planned=old_loaded;
    running=old_running;
    backing=old_backing;
    crash_sound=old_crash;
    map_view=old_map;
    min_gfx_slope=old_tilt;
    active=false;
    paused=view_replay=true;
    notice_until=0;
    driver.clear_pointer();
    if((pmodel==mdGeodesic)!=old_geo) set_projection(old_geo);
    replay.seek(replay.position);
    }
  };
practice_session practice;

bool in_practice() { return practice.active; }

// The original goal predicates decide the result. Do not stop recording or
// invent a second timeout based on the language of the track description.
void report_outcome(flagtype previous_goals,flagtype previous_failures) {
  const auto& s=curlev->current;
  if(previous_goals==s.goals && previous_failures==s.failed) return;
  if(backing) { notice_until=0; return; }
  if(hud || recording_has_error()) return;
  if(s.goals & ~previous_goals) {
    for(int i=0;i<isize(curlev->goals);i++) if((s.goals & ~previous_goals) & Flag(i)) {
      auto result=in_practice() ? tr("练习达标  ","practice goal  ") : tr("目标达成  ","goal reached  ");
      tell(result+format_timer(curlev->current_score[i]));
      break;
      }
    return;
    }
  if(!s.goals && s.failed==Flag(isize(curlev->goals))-1) {
    // Test only the newly failed goals, with time removed. Other conditions
    // include a reversal limit and staying on one side of the track.
    auto without_clock=s;
    without_clock.timer=0;
    bool timed_out=false;
    for(int i=0;i<isize(curlev->goals);i++) if(!(previous_failures & Flag(i)))
      if(curlev->goals[i].check({&without_clock,curlev,reversals})!=grFailed) timed_out=true;
    auto status=timed_out ? tr("超时","time up") : tr("目标未达成","goal missed");
    tell(status+tr("    按住 B 倒带，R 重来","    hold B to rewind or R to retry"));
    }
  }
} // namespace desk
