// Included in namespace nilrider after levels.cpp. Saves, geometry caches and
// -unillevel all use the original level::name. Only the UI sees these labels.
namespace track_i18n {

struct text {
  string title;
  string help;
  vector<string> goals;
  };

const map<string, text>& chinese() {
  static const map<string, text> entries = {
    {"Trying to be horizontal", {
      "试着走平路",
      "在这片场地上，只有穿过中心的直线才水平。\n"
      "绕着中心骑，顺时针上坡，逆时针下坡。\n"
      "独轮车只靠重力加速，试着借下坡攒点速度。",
      {"60 秒内集齐 4 个三角", "38 秒内集齐 4 个三角"}
      }},

    {"A Long Track", {
      "长直道",
      "主路和垂直于它的直线都是水平的。",
      // The English text says 1:45, but fullstop_check(75, 999) tests for
      // a stop after collecting the triangle, with a 75-second limit.
      {"1 分 15 秒内拿到三角",
       "1 分 15 秒内拿到三角并停稳",
       "2 分钟内拿到三角，全程留在中线或左侧"}
      }},

    {"Roads are Geodesics", {
      "测地线公路",
      "测地线上足够短的一段是两端之间的最短路。\n"
      "默认按费马原理渲染，光沿测地线传播。\n"
      "Nil 中有水平、竖直和螺旋三种测地线。\n"
      "这关每条路都是一段螺旋测地线。",
      {"30 秒内拿到两个三角"}
      }},

    {"Helical Geodesic", {
      "螺旋测地线",
      "主路是一条螺旋测地线。\n"
      "和它垂直的直线都是水平的。",
      {"35 秒内拿到三角"}
      }},

    {"Heisenberg Zero", {
      "海森堡零平面",
      "在 Nil 的海森堡群模型中，地面取 z = 0。\n"
      "两条路分别沿着 x 轴和 y 轴。",
      {"55 秒内集齐 4 个三角"}
      }},

    {"Deep Well", {
      "深井",
      "你能骑出这口井吗？\n"
      "井中央的雕塑沿着八条螺旋测地线建成。\n"
      "它们从地面同一点出发，又在空中交于一点。\n"
      "试着找到那个交点，往下看！\n"
      "暂停后可用方向键、Page Up、Page Down、\n"
      "Home 和 End 自由移动镜头。",
      {"1 分 25 秒内集齐 12 个三角"}
      }},

    {"Labyrinth", {
      "迷宫",
      "这次得顺时针绕了！\n"
      "这里每格的边长只有平时的一半。",
      {"1 分 15 秒内拿到三角"}
      }},

    {"Obstacle Course", {
      "障碍赛",
      "主路和垂直于它的直线都是水平的。",
      {"1 分 25 秒内拿到三角，最多倒带 3 次",
       "1 分 10 秒内拿到三角，最多倒带 3 次"}
      }},

    {"Square Spiral", {
      "方形螺旋",
      "从正上方看，赛道绕成了方形螺旋。",
      {"60 秒内拿到三角", "70 秒内拿到三角"}
      }},

    {"Hilbert's Curve", {
      "希尔伯特曲线",
      "从正上方看，赛道的形状像希尔伯特曲线。",
      {"55 秒内拿到三角", "60 秒内拿到三角"}
      }}
    };
  return entries;
  }

const text* lookup(const level *l, bool zh) {
  if(!zh || !l) return nullptr;
  const auto& entries = chinese();
  auto it = entries.find(l->name);
  return it == entries.end() ? nullptr : &it->second;
  }

}

string track_name(level *l, bool zh) {
  auto labels = track_i18n::lookup(l, zh);
  if(labels) return labels->title;
  return l ? l->name : string();
  }

string track_help(level *l, bool zh) {
  auto labels = track_i18n::lookup(l, zh);
  if(labels) return labels->help;
  return l ? l->longdesc : string();
  }

string track_goal(level *l, int index, bool zh) {
  if(!l || index < 0 || index >= isize(l->goals)) return {};
  // Display the same time limit as the predicate in both languages.
  // Keep the original track and archive data intact.
  if(!zh && l==&longtrack && index==1)
    return "Collect the triangle and come to a stop within 1:15";
  auto labels = track_i18n::lookup(l, zh);
  if(labels && index < isize(labels->goals)) return labels->goals[index];
  return l->goals[index].desc;
  }
