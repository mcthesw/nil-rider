// Route editing for the standalone Studio build. Only points and selection
// belong in undo history. The riding timeline is derived, often very large.
namespace pen {

struct viewport {
  hyperpoint origin{};
  ld unit=0;
  int width=0, height=0;

  void update(hyperpoint start,ld scale,int w,int h) {
    origin=start; unit=scale; width=w; height=h;
    }
  bool resized(int w,int h) const { return w!=width || h!=height; }
  hyperpoint map(int x,int y) const {
    auto p=origin;
    p[0]+=x*unit;
    p[1]-=y*unit;
    return p;
    }
  void zoom(int x,int y,ld factor) {
    auto fixed=map(x,y);
    unit/=factor;
    origin=origin+(fixed-map(x,y));
    }
  } canvas;

bool same_xy(const hyperpoint& a,const hyperpoint& b) {
  return a[0]==b[0] && a[1]==b[1];
  }

bool same_point(const planpoint& a,const planpoint& b) {
  return same_xy(a.at,b.at) && same_xy(a.vel,b.vel) &&
    same_xy(a.incoming(),b.incoming()) && a.smooth==b.smooth;
  }

struct snapshot {
  plan_t points;
  int selection=-1;
  };

enum class action { idle, append, anchor, handle, shape, pan, contours };

struct editor {
  int selected=-1;
  vector<snapshot> past, future;
  snapshot before;
  action drag=action::idle;
  int side=0, x0=0, y0=0, button=0;
  bool moving=false, pending=false, alt_down=false;
  shiftmatrix old_transform;
  hyperpoint pivot{}, old_origin{};

  bool dragging() const { return drag!=action::idle; }

  // Cut only the first affected segment and its successors. Leave records,
  // collected captures and the map transform alone.
  void invalidate(level& track,int changed) {
    auto& rows=track.history;
    int from=std::max(0,changed-1);
    if(!from || rows.empty()) rows.assign(1,track.start);
    else while(rows.size()>1 && rows.back().t>from) rows.pop_back();
    track.current=rows.back();
    for(int i=0;i<isize(track.current_score);++i)
      if(!(track.current.goals & Flag(i))) track.current_score[i]=0;
    pending=true;
    }

  void remember(level& track) {
    int i=0;
    while(i<isize(before.points) && i<isize(track.plan) &&
          same_point(before.points[i],track.plan[i])) ++i;
    if(i!=isize(before.points) || i!=isize(track.plan)) {
      if(past.size()>=128) past.erase(past.begin());
      past.push_back(std::move(before));
      future.clear();
      invalidate(track,i);
      }
    before={};
    drag=action::idle;
    }

  bool step(level& track,bool redo) {
    auto& src=redo ? future : past;
    auto& dst=redo ? past : future;
    if(src.empty()) return false;
    dst.push_back({std::move(track.plan),selected});
    track.plan=std::move(src.back().points);
    selected=src.back().selection;
    src.pop_back();
    invalidate(track,0);
    return true;
    }

  void cancel(level& track) {
    if(drag==action::pan) {
      track.plan_transform=old_transform;
      canvas.origin=old_origin;
      }
    else if(!before.points.empty()) {
      track.plan=std::move(before.points);
      selected=before.selection;
      }
    before={};
    drag=action::idle;
    }

  void erase(level& track,int index) {
    if(index<=0 || index>=isize(track.plan)) return;
    before={track.plan,selected};
    track.plan.erase(track.plan.begin()+index);
    selected=std::min(index,isize(track.plan)-1);
    remember(track);
    }
  } tool;

void reset_session() {
  tool=editor{};
  canvas=viewport{};
  }

// Keep the original physics and goal checker. An immediate Tab, F8 or track
// switch must see the whole edit even if only one display frame has elapsed.
void simulate_frame(level& track) {
  if(!tool.pending) return;
  const auto start=SDL_GetTicks();
  do {
    tool.pending=track.simulate();
    } while(tool.pending && SDL_GetTicks()-start<12);
  }

void finish_simulation(level& track) {
  if(tool.dragging()) tool.cancel(track);
  while(tool.pending) simulate_frame(track);
  }

hyperpoint handle_at(const planpoint& p,int side) {
  return side==1 ? p.at+p.vel*(1./3) : p.at-p.incoming()*(1./3);
  }

struct hit {
  int index=-1, side=0;
  };

hit pick(const plan_t& points,const hyperpoint& pos,ld unit,bool handles) {
  hit best;
  ld distance=unit*unit*81;
  auto consider=[&](hyperpoint at,int i,int side) {
    ld d=sqhypot_d(2,at-pos);
    if(d<distance) { distance=d; best={i,side}; }
    };
  // The last point wins for coincident anchors. A collapsed handle must
  // never steal a click from its anchor.
  for(int i=isize(points)-1;i>=0;--i) consider(points[i].at,i,0);
  if(handles) for(int i=isize(points)-1;i>=0;--i) {
    for(int side : {-1,1}) {
      if(!i && side<0) continue;
      auto h=handle_at(points[i],side);
      if(sqhypot_d(2,h-points[i].at)>unit*unit*16) consider(h,i,side);
      }
    }
  return best;
  }

// Project onto the displayed chords first. Even a straight segment longer
// than the screen can have gaps much wider than the grab radius at high zoom.
ld segment_at(level& track,hyperpoint pos,ld unit) {
  ld best=unit*unit*49, time=-1;
  for(int i=0;i+1<isize(track.plan);++i) {
    auto a=track.plan[i].at;
    for(int j=1;j<=100;++j) {
      auto b=track.get_spline(i+j/100.);
      auto ab=b-a;
      ld norm=sqhypot_d(2,ab);
      if(norm>0) {
        ld u=std::clamp<ld>(((pos[0]-a[0])*ab[0]+(pos[1]-a[1])*ab[1])/norm,0,1);
        ld d=sqhypot_d(2,a+ab*u-pos);
        if(d<best) { time=i+(j-1+u)/100.; best=d; }
        }
      a=b;
      }
    }
  return time;
  }

// De Casteljau subdivision: both new segments trace the original cubic.
// In Hermite form, each endpoint derivative scales with the subinterval.
int split(plan_t& points,ld t) {
  int i=int(t);
  ld u=t-i;
  if(i<0 || i+1>=isize(points) || u<=1e-6 || u>=1-1e-6) return -1;
  auto& left=points[i];
  auto& right=points[i+1];
  auto a=left.at, b=handle_at(left,1), c=handle_at(right,-1), d=right.at;
  auto blend=[u](hyperpoint p,hyperpoint q) { return p+(q-p)*u; };
  auto middle=blend(b,c);
  auto p=blend(blend(a,b),middle), q=blend(middle,blend(c,d));
  auto at=blend(p,q);
  planpoint knot(at,(q-at)*3);
  knot.in_vel=(at-p)*3;
  left.vel=left.vel*u;
  right.in_vel=right.in_vel*(1-u);
  points.insert(points.begin()+i+1,knot);
  return i+1;
  }

// Keep straight runs exact even when the two clicks are screens apart.
hyperpoint constrain(hyperpoint v) {
  const ld x=std::abs(v[0]), y=std::abs(v[1]);
  if(y<x*(std::sqrt(2.)-1)) v[1]=0;
  else if(x<y*(std::sqrt(2.)-1)) v[0]=0;
  else {
    v[0]=std::copysign((x+y)/2,v[0]);
    v[1]=std::copysign((x+y)/2,v[1]);
    }
  return v;
  }

void press(level& track,int x,int y,char mode,bool alt,bool shift) {
  auto& plan=track.plan;
  auto pos=canvas.map(x,y);
  tool.x0=x; tool.y0=y; tool.pivot=pos; tool.moving=false; tool.side=0;
  tool.alt_down=alt;
  if(mode=='p') {
    tool.drag=action::pan;
    tool.old_transform=track.plan_transform;
    tool.old_origin=canvas.origin;
    return;
    }
  if(mode=='l') {
    tool.drag=action::contours;
    track.new_levellines_for=pos;
    track.new_levellines_for[2]=track.surface(pos);
    return;
    }
  hit h=pick(plan,pos,canvas.unit,mode!='d');
  if(mode=='d') { tool.erase(track,h.index); return; }
  if(mode=='m' && h.index<0) return;
  tool.before={plan,tool.selected};
  if(mode!='a' && h.index>=0) {
    tool.selected=h.index;
    tool.side=h.side;
    auto& p=plan[h.index];
    if(h.side) tool.drag=action::handle;
    else if(alt || !h.index) {
      tool.drag=action::shape;
      tool.pivot=p.at;
      }
    else tool.drag=action::anchor;
    return;
    }
  if(mode=='b' || mode=='i') {
    ld t=segment_at(track,pos,canvas.unit);
    int index=t<0 ? -1 : split(plan,t);
    if(index>=0) {
      tool.selected=index;
      tool.drag=action::anchor;
      return;
      }
    if(mode=='i') { tool.before={}; return; }
    }
  if(shift && !plan.empty()) pos=plan.back().at+constrain(pos-plan.back().at);
  plan.emplace_back(pos,pos-pos);
  tool.selected=isize(plan)-1;
  tool.drag=action::append;
  }

void motion(level& track,int x,int y,bool alt,bool shift) {
  auto d=tool.drag;
  if(d==action::idle) return;
  if(!tool.moving && std::hypot(x-tool.x0,y-tool.y0)<4) return;
  tool.moving=true;
  auto pos=canvas.map(x,y);
  if(d==action::pan) {
    dynamicval<eGeometry> g(geometry,gEuclid);
    track.plan_transform.T=atscreenpos(x,y,1)*inverse(atscreenpos(tool.x0,tool.y0,1))*tool.old_transform.T;
    canvas.origin=tool.old_origin;
    canvas.origin[0]-=(x-tool.x0)*canvas.unit;
    canvas.origin[1]+=(y-tool.y0)*canvas.unit;
    return;
    }
  if(d==action::contours) {
    track.new_levellines_for=pos;
    track.new_levellines_for[2]=track.surface(pos);
    return;
    }
  auto& p=track.plan[tool.selected];
  auto delta=pos-tool.pivot;
  if(d==action::anchor) {
    // Preserve the offset between the cursor and the center of the knot.
    if(shift) delta=constrain(delta);
    p.at=track.plan.size()==tool.before.points.size()
      ? tool.before.points[tool.selected].at+delta : tool.pivot+delta;
    }
  else if(d==action::handle) {
    const auto& original=tool.before.points[tool.selected];
    bool out=tool.side==1;
    auto v=(out ? original.vel : original.incoming())+delta*(tool.side*3);
    if(shift) v=constrain(v);
    (out ? p.vel : p.in_vel)=v;
    if(tool.alt_down || alt) p.smooth=false;
    if(p.smooth) {
      ld same=hypot_d(2,out ? original.vel : original.incoming());
      ld other=hypot_d(2,out ? original.incoming() : original.vel);
      (out ? p.in_vel : p.vel)=v*(same>0 ? other/same : 1);
      }
    }
  else {
    p.vel=p.in_vel=(shift ? constrain(delta) : delta)*3;
    p.smooth=true;
    }
  }

void release(level& track) {
  if(tool.drag==action::shape && !tool.moving && tool.selected>0) {
    auto& p=track.plan[tool.selected];
    p.vel=p.in_vel=p.at-p.at;
    p.smooth=true;
    }
  if(tool.before.points.empty()) tool.drag=action::idle;
  else tool.remember(track);
  }

template<class Square,class Line>
void draw_knots(level& track,Square square,Line line) {
  for(int i=0;i<isize(track.plan);++i) {
    auto& p=track.plan[i];
    for(int side : {-1,1}) {
      if(i==0 && side<0) continue;
      auto h=handle_at(p,side);
      if(sqhypot_d(2,h-p.at)<=canvas.unit*canvas.unit*16) continue;
      line(p.at,h,0x000000B0,PPR::BFLOOR);
      square(h,side>0 ? 0x80FF80FF : 0xFF8080FF,PPR::ITEM);
      }
    square(p.at,i==tool.selected ? 0xFFFFFFFF : 0xFFFF00FF,PPR::ITEM);
    }
  }
} // namespace pen
