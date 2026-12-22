#include "bluetooth/light_protocol.h"
#include <iomanip>
#include <iostream>
using namespace Bluetooth;
void profile(const Profile &p) {
  const char *mode = p.mode == LightMode::Color ? "color" : p.mode == LightMode::Motion ? "motion" : "music";
  std::cout<<"{\"power\":"<<(p.power?"true":"false")<<",\"mode\":\""<<mode<<"\",\"color\":["<<unsigned(p.first[0])<<','<<unsigned(p.first[1])<<','<<unsigned(p.first[2])<<"],\"second\":["<<unsigned(p.second[0])<<','<<unsigned(p.second[1])<<','<<unsigned(p.second[2])<<"],\"brightness\":"<<unsigned(p.brightness)<<",\"effect\":"<<unsigned(p.effect)<<",\"speed\":"<<unsigned(p.speed)<<",\"reverse\":"<<(p.reverse?"true":"false")<<",\"music_mode\":"<<unsigned(p.musicMode)<<'}';
}
int main() {
  for (unsigned state = 0; state < 3; ++state) for (unsigned command = 0; command < 11; ++command) {
    Profile before; before.power = state != 0; if (state == 2) before.mode = LightMode::Music;
    Plan plan; if (!makePlan(static_cast<LightCommand>(command), before, plan)) return 2;
    std::cout<<"{\"command\":\""<<lightCommandName(static_cast<LightCommand>(command))<<"\",\"before\":";profile(before);
    std::cout<<",\"desired\":";profile(plan.desired);std::cout<<",\"packets\":[";
    for (size_t i = 0; i < plan.count; ++i) {
      const auto &p = plan.packets[i]; if(i)std::cout<<',';
      std::cout<<"{\"channel\":"<<unsigned(p.channel)<<",\"encrypted\":"<<(p.encrypted?"true":"false")<<",\"reply\":"<<unsigned(p.reply)<<",\"hex\":\"";
      for(size_t j=0;j<p.size;++j)std::cout<<std::hex<<std::setw(2)<<std::setfill('0')<<unsigned(p.bytes[j]);
      std::cout<<std::dec<<"\"}";
    }
    std::cout<<"]}\n";
  }
}
