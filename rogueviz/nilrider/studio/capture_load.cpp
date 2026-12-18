// Included in namespace nilrider::capture. Nothing here ticks, initializes or
// updates a level. The caller chooses when to show a successfully loaded run.
enum class origin { ride, plan, practice, estimate };
static origin identify_origin(const std::string& text, bool planning) {
  if(text.find("\"source_kind\": \"estimated_from_obs\"")!=std::string::npos) return origin::estimate;
  if(text.find("\"practice_from_ms\"")!=std::string::npos) return origin::practice;
  return planning ? origin::plan : origin::ride;
}

struct load_result {
  origin source = origin::ride;
  bool ok = false;
  std::string error;
  level* track = nullptr;
  bool planning = false;
  int reversals = 0;
  std::vector<timestamp> history;
  std::vector<ld> scores;
};

struct manifest {
  level* track = nullptr;
  int plan = 0, rewinds = 0, count = 0;
  origin source = origin::ride;
  std::uint32_t samples_hash = 0, track_hash = 0;
};

static bool small_file(const fs::path& path, std::uintmax_t limit) {
  auto status = fs::symlink_status(path);
  return fs::is_regular_file(status) && fs::file_size(path) <= limit;
}

static bool describe(const fs::path& dir, manifest& m) {
  if(!small_file(dir / "complete.txt", 512) ||
     !small_file(dir / "track.json", 128*1024) ||
     !small_file(dir / "samples.csv", 2ull * 1024 * 1024 * 1024)) return false;
  std::ifstream in(dir / "complete.txt", std::ios::binary);
  in.imbue(std::locale::classic());
  std::string name, header;
  if(!std::getline(in, header) || header != signature || !std::getline(in, name)) return false;
  std::uintmax_t csv_size, json_size;
  if(!(in >> m.plan >> m.rewinds >> m.count >> csv_size >> json_size >>
       m.samples_hash >> m.track_hash)) return false;
  if(in.get() != '\n' || in.peek() != EOF || m.plan < 0 || m.plan > 1 ||
     m.rewinds < 0 || m.count < 2 || m.count > sample_limit ||
     csv_size < 40ull * m.count || csv_size != fs::file_size(dir / "samples.csv") ||
     json_size != fs::file_size(dir / "track.json")) return false;
  for(auto candidate : all_levels) if(candidate->name == name) m.track = candidate;
  return m.track != nullptr;
}

std::vector<std::string> runs() {
  std::vector<std::string> result;
  std::error_code ec;
  fs::directory_iterator dir("Captures", ec);
  for(; !ec && dir != fs::directory_iterator(); dir.increment(ec)) {
    try {
      if(!fs::is_directory(dir->symlink_status())) continue;
      manifest info;
      if(describe(dir->path(), info)) result.push_back(dir->path().generic_u8string());
    } catch(const fs::filesystem_error&) { /* skip a missing or unreadable entry */ }
  }
  std::sort(result.rbegin(), result.rend());
  return result;
}

struct csv_cursor {
  const char *p, *end;
  template<class T> bool next(T& dst) {
    auto result = std::from_chars(p, end, dst);
    if(result.ec != std::errc() || result.ptr == end || *result.ptr != ',') return false;
    p = result.ptr + 1;
    return true;
  }
};

static bool parse_row(char* row, std::size_t n, int tick, level& track, timestamp& s,
                      const timestamp* prev, flagtype triangle_mask, flagtype goal_mask) {
  // The final field is handled by the same strict numeric parser.
  row[n] = ',';
  csv_cursor f{row, row+n+1};
  int time_ms, units;
  ld energy, map_x, map_y;
  flagtype new_pickups, new_goals, new_failed;
  s.where[3] = 1;
  if(!f.next(time_ms) || !f.next(s.timer) || !f.next(s.where[0]) || !f.next(s.where[1]) ||
     !f.next(s.where[2]) || !f.next(s.heading_angle) || !f.next(s.slope) ||
     !f.next(s.vel) || !f.next(energy) || !f.next(s.circpos) || !f.next(s.t) ||
     !f.next(s.collected_triangles) || !f.next(s.goals) || !f.next(s.failed) ||
     !f.next(map_x) || !f.next(map_y) || !f.next(units) || !f.next(new_pickups) ||
     !f.next(new_goals) || !f.next(new_failed) || f.p != f.end) return false;

  if(!state_valid(s) || time_ms != tick || std::abs(s.timer*tps-tick) > .01 ||
     units != heading_to_int(s.heading_angle) || !(std::abs(energy - s.vel*s.vel/(2*gravity)) < 1e-7) ||
     (s.collected_triangles & ~triangle_mask) || ((s.goals | s.failed) & ~goal_mask)) return false;
  auto xy = track.get_xy_f(s.where);
  if(!(std::abs(xy.first-map_x) < 1e-7 && std::abs(xy.second-map_y) < 1e-7)) return false;
  const flagtype old_pickups = prev ? prev->collected_triangles : 0;
  const flagtype old_goals = prev ? prev->goals : 0;
  const flagtype old_failed = prev ? prev->failed : 0;
  return (s.collected_triangles ^ old_pickups) == new_pickups &&
         (s.goals ^ old_goals) == new_goals && (s.failed ^ old_failed) == new_failed &&
         !(old_pickups & new_pickups) && !(old_goals & new_goals) && !(old_failed & new_failed);
}

static bool read_samples(const fs::path& path, const manifest& m, std::vector<timestamp>& result) {
  level& track = *m.track;
  std::size_t pickups = 0;
  for(const auto& row : track.map_tiles) pickups += std::count(row.begin(), row.end(), '*');
  if(pickups >= 64 || track.goals.size() >= 64) return false;
  const flagtype picked = (flagtype(1) << pickups) - 1;
  const flagtype goals = (flagtype(1) << track.goals.size()) - 1;
  std::ifstream in(path, std::ios::binary);
  char line[768];
  if(!in.getline(line, sizeof(line)) || in.gcount() != sizeof(columns) ||
     std::string_view(line) != columns) return false;
  fingerprint hash;
  hash.add(columns);
  hash.add("\n");
  result.reserve(m.count);
  for(int i = 0; i < m.count; ++i) {
    if(!in.getline(line, sizeof(line)) || in.eof() || in.gcount() < 2) return false;
    auto n = static_cast<std::size_t>(in.gcount()-1);
    hash.add({line, n});
    hash.add("\n");
    timestamp sample{};
    if(!parse_row(line, n, i, track, sample, i ? &result.back() : nullptr, picked, goals))
      return false;
    result.push_back(sample);
  }
  return in.peek() == EOF && !in.bad() && hash.value == m.samples_hash;
}

// Read only the fixed layout we write. No external path or executable logic
// is taken from the JSON. Early captures only stored the completion flags.
static bool read_scores(const std::string& meta, const manifest& m,
                        const std::vector<timestamp>& samples, std::vector<ld>& scores) {
  if(meta.find("\n  \"track\": " + quoted_text(m.track->name) + ",\n") == std::string::npos ||
     meta.find(m.plan ? "\n  \"mode\": \"planning\"," : "\n  \"mode\": \"manual\",") ==
       std::string::npos) return false;
  scores.resize(m.track->goals.size(), 0);
  std::string key = "\n  \"goal_times_s\": [";
  auto pos = meta.find(key);
  if(pos == std::string::npos) {
    for(std::size_t k = 1; k < samples.size(); ++k) {
      flagtype added = samples[k].goals & ~samples[k-1].goals;
      if(added) for(std::size_t i = 0; i < scores.size(); ++i)
        if(added & (flagtype(1) << i)) scores[i] = samples[k-1].timer;
    }
    return true;
  }
  auto p = meta.data() + pos + key.size();
  auto end = meta.data() + meta.size();
  for(std::size_t i = 0; i < scores.size(); ++i) {
    if(i && (p == end || *p++ != ',')) return false;
    auto parsed = std::from_chars(p, end, scores[i]);
    if(parsed.ec != std::errc() || !(scores[i] >= 0 && scores[i] <= m.count/tps)) return false;
    p = parsed.ptr;
  }
  return p != end && *p == ']';
}

// Read the small sidecar for the library. Opening a selection still verifies
// every state and the checksum of the full ride before touching the game.
static ld goal_time(const fs::path& dir, manifest& m) {
  std::ifstream file(dir / "track.json", std::ios::binary);
  std::string text((std::istreambuf_iterator<char>(file)), {});
  fingerprint hash;
  hash.add(text);
  std::vector<ld> scores;
  if(hash.value != m.track_hash || !read_scores(text, m, {}, scores)) return 0;
  m.source = identify_origin(text, m.plan);
  ld first = 0;
  for(auto time : scores) if(time > 0 && (!first || time < first)) first = time;
  return first;
}

load_result load_run(const std::string& folder) {
  load_result r;
  r.error = "invalid";
  try {
    fs::path dir = fs::u8path(folder);
    manifest m;
    if(!describe(dir, m)) return r;
    std::ifstream meta(dir / "track.json", std::ios::binary);
    std::ostringstream text;
    text << meta.rdbuf();
    fingerprint hash;
    hash.add(text.str());
    if(!text || hash.value != m.track_hash) return r;
    std::vector<timestamp> samples;
    if(!read_samples(dir / "samples.csv", m, samples)) return r;
    std::vector<ld> scores;
    if(!read_scores(text.str(), m, samples, scores)) return r;
    r.track = m.track;
    r.source = identify_origin(text.str(), m.plan);
    r.history = std::move(samples);
    r.scores = std::move(scores);
    r.planning = m.plan != 0;
    r.reversals = m.rewinds;
    r.ok = true;
    r.error.clear();
  } catch(const std::exception&) { r.error = "read"; }
  return r;
}
