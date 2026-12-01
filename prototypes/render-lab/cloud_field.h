#pragma once
#include <cstdint>

namespace labsky {
constexpr int faceSize=512;
struct Cloud { uint8_t coverage,light; };
static_assert(sizeof(Cloud)==2);
extern "C" const Cloud rageLabCloudField[6*faceSize*faceSize];
}
