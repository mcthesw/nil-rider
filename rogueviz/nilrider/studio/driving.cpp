// Input boundaries for the recording build. The original turn loop still owns
// motion, the history, reversal counts, and goal checks.
namespace desk {
struct driving_input {
  bool ready = true;
  bool after_rewind = false;
  bool release_steering = false, release_reverse = false;
  int mouse_after = 0;

  void clear_pointer() {
    mouseaim_x = mouseaim_y = 0;
    mouse_after = ticks + 150;
    }

  void enter() {
    clear_pointer();
    // Ignore a key still down from the previous screen until it is released.
    auto keys = SDL12_GetKeyState(nullptr);
    release_steering = release_reverse = false;
    for(int i=0;i<KEYSTATES;i++) if(keys[i]) {
      int action = multi::scfg.keyaction[i];
      if(action==17 || action==19) release_steering = true;
      if(action==22) release_reverse = true;
      }
    }

  void reset() {
    ready = true;
    running = backing = after_rewind = false;
    min_gfx_slope = M_PI/2;
    }

  void resume() {
    paused = after_rewind = false;
    clear_pointer();
    }

  bool accept(bool steering, bool reverse) {
    if(!steering) release_steering = false;
    if(!reverse) release_reverse = false;
    if(!mouse_steer || ticks < mouse_after || steering || reverse) mouseaim_x = mouseaim_y = 0;
    if(release_reverse) return false;
    if(reverse) {
      if(curlev->history.size() <= 1) return false;
      paused = ready = after_rewind = false;
      return true;
      }
    if(backing) {
      // Don't run a single forward tick between releasing B and stopping.
      backing = false;
      paused = after_rewind = true;
      release_steering = steering;
      clear_pointer();
      return false;
      }
    if(release_steering) return false;
    if(after_rewind && steering) resume();
    if(paused) return false;
    if(ready && !steering && !mouseaim_x) return false;
    ready = false;
    return true;
    }
  };

driving_input driver;
} // namespace desk
