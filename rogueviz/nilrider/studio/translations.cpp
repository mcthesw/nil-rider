// Legacy HyperRogue dialogs look up their captions through XLAT. Restrict
// this table to strings used by the standalone game, with English fallback.
void translate_nil(string& s) {
  if(!nilrider::desk::zh) return;
  static const std::map<string,string> labels={
    {"go back","返回"},{"settings","设置"},{"projection","投影方式"},
    {"projection of Nil","Nil 空间投影"},{"geodesics","测地线"},
    {"constant direction","恒向光线"},
    {"In this mode, the light is assumed to travel along the geodesics (the shortest paths in Nil).","光沿着测地线传播。"},
    {"In this mode, the light is assumed to travel along the lines of constant direction.","光沿着局部方向不变的路径传播。"},
    {"navigation sensitivity (keyboard)","键盘转向灵敏度"},
    {"camera sensitivity (keyboard)","键盘镜头灵敏度"},
    {"navigation sensitivity (mouse/vr)","鼠标转向灵敏度"},
    {"camera sensitivity (mouse/vr)","鼠标镜头灵敏度"},
    {"press Left/Right to navigate (lCtrl to fine-tune)","按 A 和 D 转向，按住左 Ctrl 微调"},
    {"W looks up, S looks down (L Ctrl for fine control)","W 抬头，S 低头，按住左 Ctrl 微调"},
    {"move mouse Left/Right to navigate (lCtrl to fine-tune)","左右移动鼠标转向，按住左 Ctrl 微调"},
    {"move mouse Up/Down to set the camera angle (lCtrl to fine-tune)","上下移动鼠标调整镜头，按住左 Ctrl 微调"},
    {"You can scroll with arrow keys -- Ctrl to fine-tune","用方向键调整，按住 Ctrl 微调"},
    {"note: this parameter is just visual, it does not affect the physics in any way","只改变车轮的外观"},
    {"how far is the unicycle from the camera","镜头到独轮车的距离"},
    {"Camera: automatic","跟车镜头：自动"},
    {"wheel radius","车轮显示半径"},{"camera distance","镜头距离"},
    {"Camera: fixed pitch","跟车镜头：固定俯角"},{"Camera: follow slope","跟车镜头：原版跟坡"},
    {"base camera pitch","镜头基础俯角"},{"configure keys","按键设置"},
    {"background music volume","音乐音量"},{"sound effects volume","音效音量"},
    {"RogueViz settings","RogueViz 高级设置"},
    {"Nilrider keys","骑行按键"},{"unassign a key","取消按键绑定"},
    {"press a key to unassign","按下要取消绑定的键"},
    {"press a key for '%1'","给“%1”设置按键"},
    {"ON","开"},{"OFF","关"},
    {"game mode","显示方式"},{"smooth","光滑"},{"blocky","阶梯"},
    {"camera down","镜头向下"},{"camera up","镜头向上"},
    {"move left","向左转"},{"move right","向右转"},
    {"fine control","微调"},{"pause","暂停"},{"menu","菜单"},
    {"reverse time","倒带"},{"restart","重新开始"},
    {"ride on a smooth surface","显示光滑地面"},
    {"makes slopes more visible -- actual physics are not affected","用阶梯显示坡度，骑行物理保持不变"},
    {"reset to default","恢复默认"},{"back","返回"}
    };
  auto it=labels.find(s);
  if(it!=labels.end()) s=it->second;
  }
