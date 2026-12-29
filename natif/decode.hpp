#pragma once
#include <cstdint>
#include <vector>
bool decode(const std::vector<uint8_t>& fichier, std::vector<int16_t>& stereo48k);
double duree(const std::vector<uint8_t>& fichier);   // secondes, 0 si illisible
