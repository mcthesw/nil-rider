// The open file contains only settled ticks. The latest position is still
// steerable. Append that last sample only when the branch actually closes.
namespace capture {
struct journal {
  fs::path dir;
  std::unique_ptr<sample_writer> csv;
  std::unique_ptr<FILE, decltype(&std::fclose)> lock{nullptr, &std::fclose};
  std::size_t cursor = 0;
  int count = 0, checkpoint = 0, takeover = -1;
  flagtype committed_goals = 0;

  explicit journal(int mark):dir(new_directory(mark<0 ? "-auto" : "-practice")),takeover(mark) {
    if(dir.empty()) throw std::runtime_error("no capture directory");
    lock.reset(_wfsopen((dir/"writing.lock").c_str(), L"wb", _SH_DENYRW));
    if(!lock) throw std::runtime_error("cannot lock capture");
    csv=std::make_unique<sample_writer>(dir/"samples.csv");
  }

  void append(level& track, const timestamp& row) {
    if(!state_valid(row) || count>=sample_limit || std::abs(row.timer*tps-count)>.01)
      throw std::runtime_error("non-contiguous ride");
    csv->write(track,count++,row);
  }

  // Rewinds duplicate the first point of each new branch. Only the most
  // recent copy carries the heading the rider actually used on departure.
  void extend(level& track, const vector<timestamp>& rows, std::size_t& next, int stop) {
    while(next<rows.size()) {
      const auto& s=rows[next];
      if(tick_of(s)>=stop) break;
      ++next;
      if(next<rows.size() && rows[next].timer==s.timer) continue;
      append(track,s);
    }
    if(count!=stop) throw std::runtime_error("missing ride samples");
  }

  void commit(level& track, int rewinds, bool final) {
    if(count<2) return;
    csv->out.flush();
    auto meta=track_json(track,false,false,rewinds,count,csv->cleared);
    auto extra=string(",\n  \"automatic\": true");
    if(takeover>=0) extra+=",\n  \"practice_from_ms\": "+std::to_string(takeover);
    meta.insert(meta.rfind("\n}"),extra);
    auto marker=marker_text(track,false,rewinds,count,fs::file_size(dir/"samples.csv"),csv->hash,meta);
    if(final) {
      csv->out.close();
      publish(dir,meta,marker);
      lock.reset();
      std::error_code ec;
      fs::remove(dir/"resume.txt",ec);
      fs::remove(dir/"writing.lock",ec);
    } else {
      write_file(dir/"resume.tmp",marker+meta);
      fs::rename(dir/"resume.tmp",dir/"resume.txt");
    }
    checkpoint=count;
    committed_goals=csv->cleared;
  }
};

// After interruption copy only the byte range from the last flushed marker.
// Never truncate a source file or recover another running game's journal.
static bool recover_one(const fs::path& dir) {
  if(fs::exists(dir/"complete.txt") || fs::exists(dir/"restored.txt") ||
     !small_file(dir/"resume.txt",132*1024) || !small_file(dir/"writing.lock",0) ||
     !small_file(dir/"samples.csv",2ull*1024*1024*1024)) return true;
  std::unique_ptr<FILE,decltype(&std::fclose)> lock(
    _wfsopen((dir/"writing.lock").c_str(),L"rb",_SH_DENYRW),&std::fclose);
  if(!lock || fs::exists(dir/"complete.txt") || fs::exists(dir/"restored.txt")) return true;
  std::ifstream stream(dir/"resume.txt",std::ios::binary);
  string head, track, details;
  if(!std::getline(stream,head) || !std::getline(stream,track) || !std::getline(stream,details) ||
     head!=signature) return false;
  int plan,rewinds,count;
  std::uintmax_t bytes,meta_len;
  std::uint32_t data_hash,meta_hash;
  std::istringstream parse(details);
  if(!(parse>>plan>>rewinds>>count>>bytes>>meta_len>>data_hash>>meta_hash) ||
     plan!=0 || count<2 || count>sample_limit || bytes<40ull*count ||
     bytes>fs::file_size(dir/"samples.csv") || meta_len>128*1024) return false;
  string meta((std::istreambuf_iterator<char>(stream)),{});
  fingerprint mh,sh;
  mh.add(meta);
  if(meta.size()!=meta_len || mh.value!=meta_hash) return false;
  std::ifstream raw(dir/"samples.csv",std::ios::binary);
  const auto dest=new_directory(meta.find("\"practice_from_ms\"")!=string::npos ?
    "-practice-recovered" : "-auto-recovered");
  if(dest.empty()) return false;
  std::ofstream out(dest/"samples.csv",std::ios::binary);
  out.exceptions(std::ios::badbit | std::ios::failbit);
  char buffer[32768];
  while(bytes) {
    auto n=std::min<std::uintmax_t>(bytes,sizeof(buffer));
    if(!raw.read(buffer,n)) return false;
    sh.add({buffer,static_cast<std::size_t>(n)});
    out.write(buffer,n);
    bytes-=n;
  }
  out.close();
  if(sh.value!=data_hash) return false;
  publish(dest,meta,head+"\n"+track+"\n"+details+"\n");
  write_file(dir/"restored.txt",dest.filename().generic_u8string()+"\n");
  return true;
}

bool recover_open_runs() {
  std::error_code ec;
  if(!fs::exists("Captures",ec)) return !ec;
  bool ok=true;
  fs::directory_iterator it("Captures",ec);
  for(; !ec && it!=fs::directory_iterator(); it.increment(ec)) {
    try {
      auto path=it->path();
      auto name=path.filename().generic_u8string();
      if(name.size()<24 || (name.substr(19)!="-auto" && name.substr(19)!="-practice")) continue;
      if(fs::is_directory(it->symlink_status()) && !recover_one(path)) ok=false;
    } catch(const std::exception&) {ok=false;}
  }
  return ok && !ec;
}
} // namespace capture
