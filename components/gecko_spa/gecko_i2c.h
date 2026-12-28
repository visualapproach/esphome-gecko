#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>

#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "driver/i2c_slave.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

namespace esphome {
namespace gecko_spa {

static constexpr uint8_t GECKO_I2C_ADDRESS = 0x17;
static constexpr size_t GECKO_I2C_MAX_FRAME = 128;

struct GeckoFrame {
  uint8_t len;
  uint8_t data[GECKO_I2C_MAX_FRAME];
};

/// Half-duplex link to the spa pack on its multi-master I2C bus.
///
/// Both ends use address 0x17: the pack writes its frames to us, and we write ours to the pack.
/// The I2C controller is therefore a slave by default, and only becomes master for the duration
/// of one outgoing frame. Every write, in both directions, ends with a repeated start and a
/// two-byte read, which we answer with 00 00.
///
/// All driver calls are made from one task, so the mode switch never races with a reply.
class GeckoI2CLink {
 public:
  bool start(gpio_num_t sda, gpio_num_t scl);
  /// Queue a frame for sending. Returns false if the frame is invalid or the queue is full.
  bool send(const uint8_t *data, size_t len);
  /// Fetch the next received frame, if there is one. Never blocks.
  bool receive(GeckoFrame &frame);
  /// Reinstall the I2C driver.
  void restart();
  /// Number of received frames dropped since the last call.
  uint32_t take_dropped() { return this->dropped_.exchange(0); }

 protected:
  static void task_entry(void *arg);
  static bool on_receive(i2c_slave_dev_handle_t dev, const i2c_slave_rx_done_event_data_t *event, void *arg);
  static bool on_request(i2c_slave_dev_handle_t dev, const i2c_slave_request_event_data_t *event, void *arg);

  void run_();
  bool enter_slave_();
  void leave_slave_();
  void answer_read_();
  bool wait_bus_idle_();
  esp_err_t transmit_(const GeckoFrame &frame);

  gpio_num_t sda_{GPIO_NUM_NC};
  gpio_num_t scl_{GPIO_NUM_NC};
  i2c_slave_dev_handle_t slave_{nullptr};
  TaskHandle_t task_{nullptr};
  QueueHandle_t rx_queue_{nullptr};
  QueueHandle_t tx_queue_{nullptr};
  std::atomic<int64_t> last_rx_us_{0};
  std::atomic<uint32_t> dropped_{0};
};

}  // namespace gecko_spa
}  // namespace esphome
