// One spool per forward branch. Playback, map display and offline rendering
// never advance this writer. All durable replays use the same capture format.
namespace desk {
const vector<timestamp>* practice_prefix() {
  if(!practice.active) return nullptr;
  return replay.from_file ? &replay.imported : &practice.original_history;
}
int practice_start() { return practice.active ? capture::tick_of(practice.mark) : -1; }

struct automatic_recording {
  std::unique_ptr<capture::journal> spool;
  bool dirty=false, failed=false;
  string last;
  int plan_size=0;
  std::uint32_t plan_hash=0;

  void sync(level& track, int rewind_count, bool final) {
    const auto& end=track.current;
    const int tick=capture::tick_of(end);
    if(!spool) {
      int mark=practice_start();
      spool=std::make_unique<capture::journal>(mark);
      if(auto source=practice_prefix()) {
        std::size_t first=0;
        spool->extend(track,*source,first,mark);
      }
    }
    auto& file=*spool;
    file.extend(track,track.history,file.cursor,tick);
    // A goal can land on the last tick of a batch, or stop the rider without
    // advancing the clock. Preserve that endpoint now, before any more input.
    if(final || end.goals!=file.csv->cleared) {
      file.append(track,end);
      file.commit(track,rewind_count,true);
      last=file.dir.generic_u8string();
      spool.reset();
      dirty=false;
    }
    else if(file.count>=2 && (file.checkpoint==0 || file.count-file.checkpoint>=1000 ||
                             file.committed_goals!=file.csv->cleared)) {
      file.commit(track,rewind_count,false);
    }
  }
  bool error() {
    spool.reset();
    failed=true;
    tell(tr("轨迹未保存，请检查磁盘后按 F8 重试","Save failed. Check disk and retry with F8."));
    return false;
  }
};
automatic_recording recording;
bool recovery_failed=false;
bool recording_has_error() { return recording.failed; }
bool already_saved() { return !recording.last.empty(); }
string saved_name() { return recording.last; }

void clear_capture() {
  recording=automatic_recording{};
}

bool keep_plan() {
  if(!planning_mode || view_replay) return true;
  pen::finish_simulation(*curlev);
  if(curlev->history.size()<2) return true;
  // Only an actual simulated path is a recording. Moving the cursor is not.
  auto& rows=curlev->history;
  capture::fingerprint hash;
  for(auto& row:rows) {
    int angle=heading_to_int(row.heading_angle);
    hash.add({reinterpret_cast<const char*>(&angle),sizeof(angle)});
  }
  if(recording.plan_size==isize(rows) && recording.plan_hash==hash.value) return true;
  auto save=capture::save_run(*curlev,true,false,reversals);
  if(!save.ok) return recording.error();
  recording.last=save.path;
  recording.plan_size=isize(rows);
  recording.plan_hash=hash.value;
  recording.failed=false;
  return true;
}

bool seal_ride() {
  if(view_replay || (!started && !practice.active)) return true;
  if(planning_mode) return keep_plan();
  if(!recording.dirty) return true;
  try {
    recording.sync(*curlev,reversals,true);
    recording.failed=false;
    return true;
  } catch(const std::exception&) { return recording.error(); }
}

void record_step() {
  if(view_replay || planning_mode || capture::tick_of(curlev->current)<=std::max(0,practice_start())) return;
  recording.dirty=true;
  if(recording.failed) return;
  try { recording.sync(*curlev,reversals,false); }
  catch(const std::exception&) { recording.error(); }
}

void begin_recording_service() {
  // Register after the engine and tracks are initialized, before the first ride.
  static const int once=std::atexit([] {
    try { if(curlev) seal_ride(); } catch(...) {}
  });
  (void)once;
}

void recover_once() {
  // Never scan or write a recording directory when exporting offline views.
  static bool checked=false;
  if(checked) return;
  checked=true;
  recovery_failed=!capture::recover_open_runs();
}
} // namespace desk
