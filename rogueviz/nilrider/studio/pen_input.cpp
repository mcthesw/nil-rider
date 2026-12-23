// Planning consumes only canvas gestures and editor shortcuts. Keep the
// host's dialogs, localized toolbar and every ride/replay control untouched.
namespace nilrider::pen {
void history_key(level& track,bool redo) {
  if(tool.dragging()) { tool.cancel(track); return; }
  if(!tool.step(track,redo)) {
    desk::tell(redo ? desk::tr("没有可重做的操作","Nothing to redo") :
                      desk::tr("没有可撤销的操作","Nothing to undo"));
    desk::notice_until=ticks+750;
    }
  else desk::notice_until=0;
  }

bool key(level& track,const SDL_keysym& keys) {
  int k=keys.sym;
  if((keys.mod & KMOD_CTRL) && (k=='z' || k=='y')) {
    history_key(track,k=='y' || (keys.mod & KMOD_SHIFT));
    return true;
    }
  if(tool.dragging()) {
    if(k==SDLK_ESCAPE) tool.cancel(track);
    return true;
    }
  if(k==SDLK_DELETE || k==SDLK_BACKSPACE) {
    tool.erase(track,tool.selected);
    return true;
    }
  if(tool.selected>0 && (k==SDLK_UP || k==SDLK_DOWN || k==SDLK_LEFT || k==SDLK_RIGHT)) {
    tool.before={track.plan,tool.selected};
    auto& p=track.plan[tool.selected].at;
    ld step=canvas.unit*((keys.mod & KMOD_SHIFT) ? 10 : 1);
    p[0]+=step*((k==SDLK_RIGHT)-(k==SDLK_LEFT));
    p[1]+=step*((k==SDLK_UP)-(k==SDLK_DOWN));
    tool.remember(track);
    return true;
    }
  return false;
  }

bool event(level& track,const SDL_Event& ev) {
  if(ev.type==SDL_ACTIVEEVENT && !ev.active.gain && (ev.active.state & SDL_APPINPUTFOCUS))
    tool.cancel(track);
  if(ev.type==SDL_VIDEORESIZE || ev.type==SDL_QUIT) tool.cancel(track);
  if(ev.type==SDL_KEYDOWN) return key(track,ev.key.keysym);
  if(!canvas.width || recompute_plan_transform) return false;
  const auto mods=SDL_GetModState();
  const bool alt=mods & KMOD_ALT, shift=mods & KMOD_SHIFT;
  if(ev.type==SDL_MOUSEMOTION && tool.dragging()) {
    mousex=ev.motion.x; mousey=ev.motion.y;
    motion(track,mousex,mousey,alt,shift);
    return true;
    }
  if(ev.type!=SDL_MOUSEBUTTONDOWN && ev.type!=SDL_MOUSEBUTTONUP) return false;
  const int button=ev.button.button;
  const bool down=ev.type==SDL_MOUSEBUTTONDOWN;
  mousex=ev.button.x; mousey=ev.button.y;
  mousing=true;
  const bool toolbar=mousey>=vid.yres-vid.fsize*2;
  if(button==SDL_BUTTON_RIGHT) {
    // Consume both edges so the host never interprets a delete as F1.
    if(!down) return true;
    if(tool.dragging()) { tool.cancel(track); return true; }
    if(toolbar) return true;
    auto h=pick(track.plan,canvas.map(mousex,mousey),canvas.unit,true);
    if(h.index<0) planmode='b';
    else if(!h.side) tool.erase(track,h.index);
    return true;
    }
  if(tool.dragging()) {
    if(!down && button==tool.button) {
      motion(track,mousex,mousey,alt,shift);
      release(track);
      }
    return true;
    }
  if(!down || (button!=SDL_BUTTON_LEFT && button!=SDL_BUTTON_MIDDLE)) return false;
  if(toolbar && button==SDL_BUTTON_LEFT) return false;
  const bool pan=button==SDL_BUTTON_MIDDLE || SDL12_GetKeyState(nullptr)[SDLK_SPACE];
  tool.button=button;
  press(track,mousex,mousey,pan ? 'p' : planmode,alt,shift);
  return true;
  }
} // namespace nilrider::pen

namespace hr {
bool studio_plan_event(const SDL_Event& ev) {
  using namespace nilrider;
  if(!on || !planning_mode || view_replay || desk::in_menu() ||
     screens.empty() || current_screen_cfunction()!=nilrider::run) return false;
  return pen::event(*curlev,ev);
  }
}
