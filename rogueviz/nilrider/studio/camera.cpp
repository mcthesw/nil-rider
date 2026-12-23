// Included inside nilrider. Keep camera history out of recorded timestamps.
namespace desk {
enum class camera_mode { automatic, fixed, original };
camera_mode camera = camera_mode::automatic;

ld default_pitch() {
  if(camera == camera_mode::original) return M_PI/2;
  return camera == camera_mode::fixed ? -M_PI/6 : -18*degree;
  }

// Measure a short continuous stretch of road in the rider's local Nil frame.
// Stop at the first wall, gap, crest or trough instead of aiming across it.
ld road_pitch(level *lev, const timestamp& rider) {
  const auto origin = gpushxto0(rider.where);
  ld step = .05 * lev->scale;
  ld rise = 0, previous = 0, angle = 0;
  for(int i=1; i<=6; ++i) {
    auto p = rider.where;
    p[0] += i * step * cos(rider.heading_angle);
    p[1] += i * step * sin(rider.heading_angle);
    char tile = lev->mapchar(p);
    if(tile == 'r' || tile == '!') break;
    p[2] = lev->surface(p);
    ld height = (origin * p)[2];
    ld grade = atan2(height - rise, step);
    if(!std::isfinite(grade) || abs(grade) > 82*degree) break;
    if(i > 1 && (grade * previous < 0 || abs(grade - previous) > 20*degree)) break;
    previous = grade;
    rise = height;
    angle = atan2(rise, i * step);
    }
  return std::clamp(angle * ld(.72), -46*degree, 48*degree);
  }

struct pitch_filter {
  level *track = nullptr;
  ld time = 0, offset = 0;

  ld follow(level *lev, const timestamp& rider) {
    if(camera != camera_mode::automatic) return min_gfx_slope;
    ld dt = abs(rider.timer - time);
    ld target = road_pitch(lev, rider);
    if(track != lev || dt > .25) offset = target;
    else if(dt > 0) {
      ld error = target - offset;
      error -= std::clamp(error, -2*degree, 2*degree);
      ld limit = 32*degree * dt;
      offset += std::clamp(error * (1 - exp(-dt / .36)), -limit, limit);
      }
    track = lev;
    time = rider.timer;
    return std::clamp(min_gfx_slope + offset, -89*degree, 89*degree);
    }
  } pitch;

struct camera_arm {
  level *track = nullptr;
  ld time = 0, distance = 0;

  ld follow(level *lev, ld now, ld limit) {
    // Retract immediately. Extend over 1/3 s at the default distance.
    // Use simulation time so offline replay does not depend on rendering speed.
    ld elapsed = abs(now - time);
    if(track != lev || elapsed > .25)
      distance = limit;
    else
      distance = min(limit, distance + elapsed * 1.5 * lev->scale);
    track = lev;
    time = now;
    return distance;
    }
  } arm;

void reset_pitch() {
  min_gfx_slope = default_pitch();
  arm = {};
  pitch = {};
  }

ld clear_distance(level *lev, ld length) {
  // Sample from the same tilted origin as the final shift in either projection.
  // Probes must not apply their own transport to the display or the camera.
  auto blocked = [lev](ld d) {
    hyperpoint p = inverse(get_shift_view_of(ztangent(d), View)) * C0;
    if(p[2] - lev->surface(p) < .1 * lev->scale) return true;
    for(hyperpoint h: {point3(0,0,0), point3(.001,0,0), point3(-.001,0,0), point3(0,-.001,0), point3(0,.001,0)})
      if(lev->mapchar(p+h) == 'r') return true;
    return false;
    };
  int steps = max(8, int(ceil(32 * length / lev->scale)));
  ld safe = 0;
  for(int i=1; i<=steps; ++i) {
    ld d = length * i / steps;
    if(blocked(d)) {
      for(int j=0; j<8; ++j) {
        ld mid = (safe + d) / 2;
        if(blocked(mid)) d = mid;
        else safe = mid;
        }
      return safe;
      }
    safe = d;
    }
  return length;
  }
} // namespace desk
