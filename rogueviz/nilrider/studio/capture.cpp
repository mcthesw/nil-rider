// Included inside namespace nilrider. The game loop supplies batches of completed ticks.
namespace capture {
namespace fs = std::filesystem;

struct save_result {
  bool ok = false;
  std::string path, error;
  int samples = 0;
};

constexpr int sample_limit = 3600001; // One hour at 1000 Hz, including the initial state.
constexpr char signature[] = "Nil Rider capture 1";
constexpr char columns[] =
  "time_ms,timer_s,x,y,z,heading_rad,slope_rad,velocity,energy,circpos_rad,plan_t,"
  "triangles,goals,failed,map_x,map_y,heading_units,new_triangles,new_goals,new_failed";

// Guard against accidental edits or truncated copies, not an authenticity check.
struct fingerprint {
  std::uint32_t value = 2166136261u;
  void add(std::string_view bytes) {
    for(unsigned char c : bytes) value = (value ^ c) * 16777619u;
  }
};

static bool state_valid(const timestamp& s) {
  return std::abs(s.where[0]) < 4096 && std::abs(s.where[1]) < 4096 &&
    std::abs(s.where[2]) < 1e7 && std::abs(s.heading_angle) < 1000 &&
    std::abs(s.slope) <= 1.571 && s.vel >= 0 && s.vel < 10000 &&
    std::abs(s.circpos) < 1e12 && std::abs(s.t) < 1e7 &&
    s.timer >= 0 && s.timer <= sample_limit / tps &&
    !(s.goals & s.failed);
}

static int tick_of(const timestamp& s) {
  return static_cast<int>(std::llround(s.timer * tps));
}

// clear_path seeds tick zero. Manual steering then saves each PRE-step state,
// including zero and the current tick again after a rewind. The newer copy
// contains the heading chosen for the branch that the player actually rode.
struct branch {
  const std::vector<timestamp>& steps;
  const timestamp* tail;

  std::size_t size() const { return steps.size() + (tail ? 1u : 0u); }
  const timestamp& at(std::size_t i) const {
    return i < steps.size() ? steps[i] : *tail;
  }

  template<class Emit> int each(Emit emit) const {
    int n = 0;
    for(std::size_t i = 0; i < size(); ++i) {
      const auto& s = at(i);
      if(!state_valid(s) || n >= sample_limit ||
         std::abs(s.timer * tps - n) > 0.01) return -1;
      if(i+1 < size() && at(i+1).timer == s.timer) continue;
      if(!emit(n, s)) return -1;
      ++n;
    }
    return n;
  }
};

static std::string quoted_text(const std::string& raw) {
  std::string out = "\"";
  for(unsigned char c : raw) {
    if(c == '"' || c == '\\') out += '\\';
    if(c < 0x20) {
      const char* hex = "0123456789abcdef";
      out += "\\u00";
      out += hex[c >> 4];
      out += hex[c & 15];
    }
    else out += c;
  }
  return out + '"';
}

static std::string track_json(const level& track, bool planning, bool replay,
                              int rewinds, int samples, flagtype achieved) {
  std::ostringstream out;
  out.imbue(std::locale::classic());
  out << std::setprecision(std::numeric_limits<ld>::max_digits10);
  out << "{\n  \"version\": 1,\n  \"track\": " << quoted_text(track.name)
      << ",\n  \"mode\": " << (planning ? "\"planning\"" : "\"manual\"")
      << ",\n  \"view_replay_at_export\": " << (replay ? "true" : "false")
      << ",\n  \"reversals\": " << rewinds
      << ",\n  \"samples\": " << samples
      << ",\n  \"ticks_per_second\": " << tps
      << ",\n  \"gravity\": " << gravity
      << ",\n  \"slope_epsilon\": " << slope_eps
      << ",\n  \"coordinates\": \"Heisenberg xyz, horizontal dz=x*dy, heading 0 along +x towards +y\""
      << ",\n  \"energy\": \"velocity^2 / (2 * gravity)\""
      << ",\n  \"time_basis\": \"simulation milliseconds on retained branch, no pause or rewind duration\""
      << ",\n  \"map\": {\n    \"type\": "
      << ((track.flags & nrlPolar) ? "\"angle_from_positive_y_and_radius\"" : "\"xy\"")
      << ",\n    \"from\": [" << track.minx << ", " << track.miny << ']'
      << ",\n    \"to\": [" << track.maxx << ", " << track.maxy << ']'
      << ",\n    \"tiles\": [";
  bool first = true;
  for(auto& row : track.map_tiles) {
    if(!first) out << ',';
    out << "\n      " << quoted_text(row);
    first = false;
  }
  out << "\n    ]\n  },\n  \"triangles\": [";
  first = true;
  for(const auto& t : track.triangles) {
    if(!first) out << ',';
    out << "\n    {\"tile\": [" << t.x << ", " << t.y
        << "], \"xyz\": [" << t.where[0] << ", " << t.where[1] << ", " << t.where[2] << "]}";
    first = false;
  }
  out << "\n  ],\n  \"goals\": [";
  first = true;
  for(const auto& g : track.goals) {
    if(!first) out << ',';
    out << "\n    " << quoted_text(g.desc);
    first = false;
  }
  // collect() records the score before advancing the simulation by one tick.
  // A rewind can leave stale scores in memory; only include retained goals.
  out << "\n  ],\n  \"goal_times_s\": [";
  for(std::size_t i = 0; i < track.goals.size(); ++i) {
    if(i) out << ',';
    const ld score = i < track.current_score.size() ? track.current_score[i] : 0;
    if((achieved & (flagtype(1) << i)) && score >= 0 && score <= samples/tps)
      out << score;
    else out << 0;
  }
  out << "]\n}\n";
  return out.str();
}

static fs::path new_directory(const std::string& suffix = {}) {
  fs::path root("Captures");
  fs::create_directories(root);
  auto clock = std::time(nullptr);
  auto tm = std::localtime(&clock);
  char label[48];
  if(!tm || !std::strftime(label, sizeof(label), "%Y%m%d-%H%M%S", tm)) return {};
  for(int i = 0; i < 1000; ++i) {
    auto path = root / (std::string(label) + "-" + std::to_string(1000+i).substr(1) + suffix);
    if(fs::create_directory(path)) return path;
  }
  return {};
}

static void write_file(const fs::path& path, const std::string& bytes) {
  std::ofstream out;
  out.exceptions(std::ios::badbit | std::ios::failbit);
  out.open(path, std::ios::binary);
  out.write(bytes.data(), bytes.size());
  out.close();
}

// All columns are numeric. Floating-point to_chars is locale-independent and
// round-trips the exact binary values, even under a comma-decimal system locale.
struct sample_writer {
  std::ofstream out;
  fingerprint hash;
  flagtype picked = 0, cleared = 0, missed = 0;

  explicit sample_writer(const fs::path& path) {
    out.exceptions(std::ios::badbit | std::ios::failbit);
    out.open(path, std::ios::binary);
    std::string header = std::string(columns) + '\n';
    out.write(header.data(), header.size());
    hash.add(header);
  }

  bool write(level& track, int tick, const timestamp& s) {
    const auto xy = track.get_xy_f(s.where);
    char line[768];
    char* pos = line;
    auto field = [&](auto number) {
      auto r = std::to_chars(pos, line + sizeof(line) - 1, number);
      if(r.ec != std::errc()) throw std::runtime_error("capture field overflow");
      pos = r.ptr;
      *pos++ = ',';
    };
    field(tick);
    field(s.timer);
    field(s.where[0]);
    field(s.where[1]);
    field(s.where[2]);
    field(s.heading_angle);
    field(s.slope);
    field(s.vel);
    field(s.vel * s.vel / (2 * gravity));
    field(s.circpos);
    field(s.t);
    field(s.collected_triangles);
    field(s.goals);
    field(s.failed);
    field(xy.first);
    field(xy.second);
    field(heading_to_int(s.heading_angle));
    field(s.collected_triangles & ~picked);
    field(s.goals & ~cleared);
    field(s.failed & ~missed);
    pos[-1] = '\n';
    picked = s.collected_triangles;
    cleared = s.goals;
    missed = s.failed;
    hash.add({line, static_cast<std::size_t>(pos-line)});
    out.write(line, pos-line);
    return true;
  }
};

static std::string marker_text(const level& track, bool planning, int rewinds, int count,
                               std::uintmax_t bytes, fingerprint hash, const std::string& meta) {
  fingerprint track_hash;
  track_hash.add(meta);
  std::ostringstream out;
  out.imbue(std::locale::classic());
  out << signature << '\n' << track.name << '\n'
      << int(planning) << ' ' << rewinds << ' ' << count << ' '
      << bytes << ' ' << meta.size() << ' ' << hash.value << ' ' << track_hash.value << '\n';
  return out.str();
}

static void publish(const fs::path& dir, const std::string& meta, const std::string& marker) {
  // Only publish a replay once the samples, metadata and their hashes agree.
  write_file(dir / "track.json", meta);
  write_file(dir / "complete.tmp", marker);
  fs::rename(dir / "complete.tmp", dir / "complete.txt");
}

// The planning cursor and replay cursor can point into the middle of a run.
// Only accept a separately preserved manual endpoint while in replay.
save_result save_run(level& track, bool planning, bool replay, int rewinds,
                     const timestamp* live_tail = nullptr) {
  save_result r;
  const timestamp* end = planning ? nullptr : (replay ? live_tail : &track.current);
  const branch route{track.history, end};
  if(route.size() == 0 || (state_valid(route.at(route.size()-1)) &&
     tick_of(route.at(route.size()-1)) == 0)) {
    r.error = "empty";
    return r;
  }
  if(track.map_tiles.empty() || track.map_tiles.front().empty() || track.goals.size() >= 64 ||
     rewinds < 0 || route.each([](int, const timestamp&) { return true; }) < 2) {
    r.error = "invalid";
    return r;
  }
  try {
    auto dir = new_directory();
    if(dir.empty()) { r.error = "write"; return r; }
    sample_writer writer(dir / "samples.csv");
    int n = route.each([&](int tick, const timestamp& s) { return writer.write(track, tick, s); });
    writer.out.close();
    if(n < 2) { r.error = "invalid"; return r; }
    auto meta = track_json(track, planning, replay, rewinds, n, writer.cleared);
    publish(dir, meta, marker_text(track, planning, rewinds, n, fs::file_size(dir/"samples.csv"),
                                  writer.hash, meta));
    r.path = dir.generic_u8string();
    r.samples = n;
    r.ok = true;
  } catch(const std::exception&) { r.error = "write"; }
  return r;
}

#include "capture_load.cpp"
} // namespace capture
