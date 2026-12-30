#pragma once

#include <MiLightRadio.h>
#include <MiLightRadioFactory.h>

#include <deque>
#include <vector>

// Radio that records what is sent and plays back what a test queues. One factory serves all
// radio configs, as on the device:
//
//   auto factory = std::make_shared<FakeRadioFactory>();
//   RadioSwitchboard switchboard(factory, &stateStore, settings);
//   ... factory->sent[0].packet ...
class FakeRadioFactory : public MiLightRadioFactory {
public:
  struct Packet {
    const MiLightRadioConfig* config;
    std::vector<uint8_t> packet;
  };

  // Every write, repeats included
  std::vector<Packet> sent;
  // Packets waiting to be read, seen only by the radio with the same config
  std::deque<Packet> incoming;

  std::shared_ptr<MiLightRadio> create(const MiLightRadioConfig& config) override {
    return std::make_shared<Radio>(*this, config);
  }

private:
  class Radio : public MiLightRadio {
  public:
    Radio(FakeRadioFactory& factory, const MiLightRadioConfig& config) : factory(factory), _config(config) {}

    int begin() override { return 0; }
    int configure() override { return 0; }
    int resend() override { return 0; }
    const MiLightRadioConfig& config() override { return _config; }

    bool available() override {
      return !factory.incoming.empty() && factory.incoming.front().config == &_config;
    }

    // Like the NRF24 driver, frame_length is the buffer size on entry and the packet size on return
    int read(uint8_t frame[], size_t& frame_length) override {
      if (!available()) {
        frame_length = 0;
        return -1;
      }
      const std::vector<uint8_t>& packet = factory.incoming.front().packet;
      frame_length = std::min(frame_length, packet.size());
      std::copy_n(packet.begin(), frame_length, frame);
      factory.incoming.pop_front();
      return frame_length;
    }

    int write(uint8_t frame[], size_t frame_length) override {
      factory.sent.push_back({&_config, std::vector<uint8_t>(frame, frame + frame_length)});
      return frame_length;
    }

  private:
    FakeRadioFactory& factory;
    const MiLightRadioConfig& _config;
  };
};
