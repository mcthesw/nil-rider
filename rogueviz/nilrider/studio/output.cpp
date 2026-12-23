#include "pen_input.cpp"

namespace hr {

#include "translations.cpp"

#if NIL_STUDIO_CHECKS
#include "checks.cpp"
#endif

void studio_present() {
  if(!nilrider::on || just_refreshing || screens.empty()) return;
  nilrider::desk::replay.presented();
  nilrider::desk::frames::write();
  #if NIL_STUDIO_CHECKS
  check_frame();
  #endif
  }
}
