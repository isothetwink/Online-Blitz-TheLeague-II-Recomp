#pragma once

#include <array>

namespace blitz::juice {
// Campaign DB drug IDs and their on-field stat IDs (after sub_822B1540).
// The native juice modifier adds to zero-based stats and scales one-based stats.
struct Effect {
  const char* name;
  const char* description;
  int drug, stat;
  float amount;
  int secondStat = -1;
};
inline constexpr std::array<Effect,16> effects{{
  {"Plascerol","Reduce tackle stamina loss by 25%.",1,22,0.25f},
  {"Trilophene","Decrease Clash drain by 25%.",2,17,0.25f},
  {"Suluston","Increase stamina damage to opponents by 50%.",3,23,1.5f},
  {"Rytitol","Slow Turbo drain.",4,20,0.5f},
  {"Droxilyn","Reduce injury chance and severity.",5,15,0.5f},
  {"Ziolphene","Shorten the offensive Clash cooldown.",6,19,0.5f},
  {"Lastix","Gain two stamina on a successful Clash or Unleash move.",7,14,2.f},
  {"TGP","Regenerate two stamina per play on the field.",8,11,2.f},
  {"Andersol","Remove the Clash cooldown.",9,19,0.f},
  {"Hoptenal","Halve tackle stamina loss.",11,22,0.5f},
  {"Mastaphene","Prevent normal tackle stamina loss.",12,22,0.f},
  {"Zoltox","Give players injury immunity.",13,15,0.f},
  {"Letaciline","Drain opposing Clash on a successful Clash move.",14,18,0.075f},
  {"Ultranol","Increase the severity of injuries your players cause.",15,16,2.f},
  {"BF-56","Earn Clash icons for long gains by the ball carrier.",16,13,10.f},
  {"Cyloderm","Slow both Clash and Turbo drain.",17,20,0.5f,17},
}};
}  // namespace blitz::juice
