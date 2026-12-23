// 2026-12-19. Route colours are a read-only view of the pen simulation.
namespace pen {
constexpr color_t gaining=0x70F4DCFF, steady=0xF0F2FFFF, losing=0xFF8094FF;

color_t speed_colour(const timestamp& a,const timestamp& b) {
  // Use the actual velocity change, not the plan tangent or the screen slope.
  const ld tolerance=.001*(b.timer-a.timer);
  const ld change=b.vel-a.vel;
  return change>tolerance ? gaining : change<-tolerance ? losing : steady;
  }

void speed_path(level& track) {
  if(track.plan.size()<2) return;
  const auto& rows=track.history;
  const auto& T=track.plan_transform;
  const int last=tool.before.points.empty() ? isize(rows)-1 : 0;
  const int step=std::max(16,last/8000);
  auto point=[](const hyperpoint& p) { curvepoint(hpxy(p[0],p[1])); };
  auto width=vid.linewidth;
  if(last>0) {
    // Separate passes for contrast against the road and its white dashes.
    vid.linewidth=6;
    for(int i=0;i<last;i+=step) point(rows[i].where);
    point(rows[last].where);
    queuecurve(T,0x11182AFF,0,PPR::LIZEYE);
    vid.linewidth=3;
    point(rows[0].where);
    color_t colour=0;
    for(int i=0;i<last;i+=step) {
      const int next=std::min(i+step,last);
      color_t c=speed_colour(rows[i],rows[next]);
      if(i && c!=colour) {
        queuecurve(T,colour,0,PPR::LIZEYE);
        point(rows[i].where);
        }
      point(rows[next].where);
      colour=c;
      }
    queuecurve(T,colour,0,PPR::LIZEYE);
    }

  // Never suggest deceleration beyond a crash, during an edit or while
  // simulation is catching up. Keep the remaining geometry selectable.
  const ld from=last>0 ? rows[last].t : 0;
  auto prev=track.get_spline(from);
  ld distance=0;
  vid.linewidth=2;
  for(int i=int(from*100)+1;i<=100*(isize(track.plan)-1);++i) {
    auto next=track.get_spline(i/100.);
    ld length=hypot_d(2,next-prev)/canvas.unit;
    // Restrict subdivision even for an extreme close-up.
    int parts=int(std::min<ld>(length,96)/3)+1;
    for(int j=0;j<parts;++j) {
      if(distance<8) {
        point(prev+(next-prev)*(ld(j)/parts));
        point(prev+(next-prev)*(ld(j+1)/parts));
        queuecurve(T,0xDEC5FFD0,0,PPR::LIZEYE);
        }
      distance=std::fmod(distance+length/parts,13.);
      }
    prev=next;
    }
  vid.linewidth=width;
  }
} // namespace pen
