#pragma once

#include <MiLightRadio.h>

#include <memory>
#include <vector>

// The real LT8900 driver, connected to a fake chip that has received one frame. The first byte of
// frame is the packet length, as in the chip's FIFO.
std::shared_ptr<MiLightRadio> createLT8900(const MiLightRadioConfig& config, const std::vector<uint8_t>& frame);

// The chip reports a checksum error from the given read of its status register on (0 is the first)
void failLT8900Status(int fromRead);
