// Optional offline output. The caller supplies a validated capture and the
// exact millisecond column from frames.csv, never a wall-clock frame rate.
namespace desk::frames {
std::ifstream times;
FILE *pipe_out = nullptr;
int width = 0, height = 0;
bool ready = false;

bool next() {
  int t;
  if(!(times >> t)) {
    if(!times.eof()) std::exit(32);
    return false;
    }
  if(t<0 || t>replay.end) std::exit(32);
  replay.seek(t);
  return true;
  }

void prepare_textures() {
  // The engine bakes triangle surfaces during initialization, before
  // phase 3 loads the ride. Seed both texture generators for exports only.
  if(std::find(arg::argument.begin(),arg::argument.end(),"-studio-frames")==arg::argument.end()) return;
  std::srand(1);
  shrand(1);
  }

void start() {
  times.open("frames.job", std::ios::binary);
  string folder, view;
  std::intptr_t handle;
  if(!std::getline(times, folder) || !(times >> view >> width >> height >> handle) ||
     (view!="geo" && view!="constant" && view!="map") ||
     width<1 || width>8192 || height<1 || height>8192 || handle<=0)
    std::exit(30);
  // The legacy job has no language column and renders a clean plate.
  string options,language;
  if(!std::getline(times,options)) std::exit(30);
  std::istringstream tail(options);
  if(tail>>language) {
    string extra;
    if((language!="zh" && language!="en") || tail>>extra) std::exit(30);
    if(language=="zh" && !can_zh) std::exit(36);
    zh=language=="zh";
    }
  auto data = capture::load_run(folder);
  if(!data.ok) std::exit(31);
  int fd = _open_osfhandle(handle, _O_WRONLY | _O_BINARY);
  if(fd < 0 || !(pipe_out=_fdopen(fd, "wb"))) std::exit(33);
  replay.begin(&data);
  paused=true;
  hud=language.empty() ? 2 : 1;
  mouse_steer=false;
  set_projection(view!="constant");
  map_view=view=="map";
  if(!next()) std::exit(32);
  }

// Use the normal game font and instruments. Offline sampling always pauses
// between frames, so never render playback buttons, hints or the pause banner.
void labels() {
  if(hud==2) return;
  string mode;
  switch(replay.source) {
    case capture::origin::plan: mode=tr("规划预演","Plan preview"); break;
    case capture::origin::practice: mode=tr("练习回放","Practice replay"); break;
    case capture::origin::estimate: mode=tr("录屏估算","Reconstruction"); break;
    case capture::origin::ride: mode=tr("骑行回放","Replay"); break;
    }
  string label=track_name(curlev,zh)+"   "+mode;
  if(map_view) label+="   "+format_timer(curlev->current.timer);
  int size=vid.fsize;
  while(size>10 && textwidth(size,label)>vid.xres-2*vid.fsize) --size;
  displayfr(vid.fsize,vid.yres-vid.fsize,1,size,label,0xFFFFFF,0);
  }

void write() {
  if(!ready || !pipe_out) return;
  ready=false;
  if(width!=vid.xres || height!=vid.yres) std::exit(34);
  static std::vector<unsigned char> rgb(width*height*3);
  glPixelStorei(GL_PACK_ALIGNMENT,1);
  glReadPixels(0,0,width,height,GL_RGB,GL_UNSIGNED_BYTE,rgb.data());
  glPixelStorei(GL_PACK_ALIGNMENT,4);
  if(std::fwrite(rgb.data(),1,rgb.size(),pipe_out)!=rgb.size()) std::exit(35);
  if(!next()) std::exit(std::fclose(pipe_out) ? 35 : 0);
  }
} // namespace desk::frames

auto batch_frames = arg::add3("-studio-frames",desk::frames::start);
