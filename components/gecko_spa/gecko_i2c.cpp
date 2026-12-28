#include "gecko_i2c.h"

#include <cstring>

#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "esphome/core/log.h"
#include "soc/soc_caps.h"

namespace esphome {
namespace gecko_spa {

static const char *const TAG = "gecko_spa.i2c";

static constexpr uint32_t BUS_SPEED_HZ = 100000;
static constexpr int XFER_TIMEOUT_MS = 50;
static constexpr int SEND_ATTEMPTS = 3;
static constexpr int RX_QUEUE_FRAMES = 24;
static constexpr int TX_QUEUE_FRAMES = 12;
// Leave a gap after the last received frame, so we don't cut into a multi-part message.
static constexpr int64_t RX_QUIET_US = 5000;
static constexpr int64_t IDLE_WAIT_MAX_US = 200000;
// SCL toggles every 5 us at 100 kHz, so this long with both lines high means the bus is idle.
static constexpr int IDLE_SAMPLE_US = 100;

// Task notification bits
static constexpr uint32_t EVT_ANSWER = 1 << 0;
static constexpr uint32_t EVT_SEND = 1 << 1;
static constexpr uint32_t EVT_RESTART = 1 << 2;

bool GeckoI2CLink::start(gpio_num_t sda, gpio_num_t scl) {
  this->sda_ = sda;
  this->scl_ = scl;
  this->rx_queue_ = xQueueCreate(RX_QUEUE_FRAMES, sizeof(GeckoFrame));
  this->tx_queue_ = xQueueCreate(TX_QUEUE_FRAMES, sizeof(GeckoFrame));
  if (this->rx_queue_ == nullptr || this->tx_queue_ == nullptr)
    return false;
  // High priority: on chips that stretch SCL, the bus stands still until this task has answered.
  return xTaskCreate(task_entry, "gecko_i2c", 4096, this, 19, &this->task_) == pdPASS;
}

bool GeckoI2CLink::send(const uint8_t *data, size_t len) {
  if (this->task_ == nullptr || len == 0 || len > GECKO_I2C_MAX_FRAME)
    return false;
  GeckoFrame frame;
  frame.len = len;
  memcpy(frame.data, data, len);
  if (xQueueSend(this->tx_queue_, &frame, 0) != pdTRUE)
    return false;
  xTaskNotify(this->task_, EVT_SEND, eSetBits);
  return true;
}

bool GeckoI2CLink::receive(GeckoFrame &frame) {
  return this->rx_queue_ != nullptr && xQueueReceive(this->rx_queue_, &frame, 0) == pdTRUE;
}

void GeckoI2CLink::restart() {
  if (this->task_ != nullptr)
    xTaskNotify(this->task_, EVT_RESTART, eSetBits);
}

// Interrupt context
bool GeckoI2CLink::on_receive(i2c_slave_dev_handle_t dev, const i2c_slave_rx_done_event_data_t *event, void *arg) {
  auto *self = static_cast<GeckoI2CLink *>(arg);
  BaseType_t woken = pdFALSE;
  self->last_rx_us_ = esp_timer_get_time();
  if (event->length > 0 && event->length <= GECKO_I2C_MAX_FRAME) {
    GeckoFrame frame;
    frame.len = event->length;
    memcpy(frame.data, event->buffer, event->length);
    if (xQueueSendFromISR(self->rx_queue_, &frame, &woken) != pdTRUE)
      self->dropped_++;
  } else {
    self->dropped_++;
  }
#if !SOC_I2C_SLAVE_CAN_GET_STRETCH_CAUSE
  // The original ESP32 can't hold SCL while we prepare an answer, so refill it for the next read.
  xTaskNotifyFromISR(self->task_, EVT_ANSWER, eSetBits, &woken);
#endif
  return woken == pdTRUE;
}

// Interrupt context
bool GeckoI2CLink::on_request(i2c_slave_dev_handle_t dev, const i2c_slave_request_event_data_t *event, void *arg) {
  auto *self = static_cast<GeckoI2CLink *>(arg);
  BaseType_t woken = pdFALSE;
  xTaskNotifyFromISR(self->task_, EVT_ANSWER, eSetBits, &woken);
  return woken == pdTRUE;
}

void GeckoI2CLink::task_entry(void *arg) { static_cast<GeckoI2CLink *>(arg)->run_(); }

bool GeckoI2CLink::enter_slave_() {
  i2c_slave_config_t config = {};
  config.i2c_port = I2C_NUM_0;
  config.sda_io_num = this->sda_;
  config.scl_io_num = this->scl_;
  config.clk_source = I2C_CLK_SRC_DEFAULT;
  config.send_buf_depth = 32;
  config.receive_buf_depth = 2 * GECKO_I2C_MAX_FRAME;
  config.slave_addr = GECKO_I2C_ADDRESS;
  config.addr_bit_len = I2C_ADDR_BIT_LEN_7;

  esp_err_t err = i2c_new_slave_device(&config, &this->slave_);
  if (err != ESP_OK) {
    this->slave_ = nullptr;
    ESP_LOGE(TAG, "Could not start I2C slave: %s", esp_err_to_name(err));
    return false;
  }
  i2c_slave_event_callbacks_t callbacks = {};
  callbacks.on_request = on_request;
  callbacks.on_receive = on_receive;
  err = i2c_slave_register_event_callbacks(this->slave_, &callbacks, this);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "Could not register I2C callbacks: %s", esp_err_to_name(err));
    this->leave_slave_();
    return false;
  }
#if !SOC_I2C_SLAVE_CAN_GET_STRETCH_CAUSE
  this->answer_read_();
#endif
  return true;
}

void GeckoI2CLink::leave_slave_() {
  if (this->slave_ == nullptr)
    return;
  i2c_del_slave_device(this->slave_);
  this->slave_ = nullptr;
}

void GeckoI2CLink::answer_read_() {
  if (this->slave_ == nullptr)
    return;
  static const uint8_t ANSWER[2] = {0x00, 0x00};
  uint32_t written = 0;
  i2c_slave_write(this->slave_, ANSWER, sizeof(ANSWER), &written, 10);
}

bool GeckoI2CLink::wait_bus_idle_() {
  const int64_t deadline = esp_timer_get_time() + IDLE_WAIT_MAX_US;
  while (esp_timer_get_time() < deadline) {
    // The pack may still be reading from us, and must get its answer.
    uint32_t events = 0;
    if (xTaskNotifyWait(0, EVT_ANSWER, &events, 0) == pdTRUE && (events & EVT_ANSWER))
      this->answer_read_();

    if (esp_timer_get_time() - this->last_rx_us_ >= RX_QUIET_US) {
      bool idle = true;
      for (int i = 0; i < IDLE_SAMPLE_US && idle; i++) {
        idle = gpio_get_level(this->sda_) && gpio_get_level(this->scl_);
        esp_rom_delay_us(1);
      }
      if (idle)
        return true;
    }
    vTaskDelay(1);
  }
  return false;
}

esp_err_t GeckoI2CLink::transmit_(const GeckoFrame &frame) {
  i2c_master_bus_config_t bus_config = {};
  bus_config.i2c_port = I2C_NUM_0;
  bus_config.sda_io_num = this->sda_;
  bus_config.scl_io_num = this->scl_;
  bus_config.clk_source = I2C_CLK_SRC_DEFAULT;
  bus_config.glitch_ignore_cnt = 7;

  i2c_master_bus_handle_t bus = nullptr;
  esp_err_t err = i2c_new_master_bus(&bus_config, &bus);
  if (err != ESP_OK)
    return err;

  i2c_device_config_t dev_config = {};
  dev_config.dev_addr_length = I2C_ADDR_BIT_LEN_7;
  dev_config.device_address = GECKO_I2C_ADDRESS;
  dev_config.scl_speed_hz = BUS_SPEED_HZ;

  i2c_master_dev_handle_t dev = nullptr;
  err = i2c_master_bus_add_device(bus, &dev_config, &dev);
  if (err == ESP_OK) {
    uint8_t answer[2];
    err = i2c_master_transmit_receive(dev, frame.data, frame.len, answer, sizeof(answer), XFER_TIMEOUT_MS);
    i2c_master_bus_rm_device(dev);
  }
  i2c_del_master_bus(bus);
  return err;
}

void GeckoI2CLink::run_() {
  // The answer task handle must be valid before the first interrupt.
  this->task_ = xTaskGetCurrentTaskHandle();
  this->enter_slave_();

  while (true) {
    uint32_t events = 0;
    xTaskNotifyWait(0, UINT32_MAX, &events, pdMS_TO_TICKS(1000));

    if (events & EVT_ANSWER)
      this->answer_read_();
    if (events & EVT_RESTART) {
      ESP_LOGI(TAG, "Restarting I2C driver");
      this->leave_slave_();
    }
    if (this->slave_ == nullptr && !this->enter_slave_())
      continue;  // Try again within a second

    GeckoFrame frame;
    while (xQueueReceive(this->tx_queue_, &frame, 0) == pdTRUE) {
      esp_err_t err = ESP_ERR_TIMEOUT;
      for (int attempt = 0; attempt < SEND_ATTEMPTS && err != ESP_OK; attempt++) {
        if (!this->wait_bus_idle_())
          continue;
        this->leave_slave_();
        err = this->transmit_(frame);
        if (!this->enter_slave_())
          break;
      }
      if (err != ESP_OK)
        ESP_LOGW(TAG, "Could not send %u-byte frame: %s", frame.len, esp_err_to_name(err));
    }
  }
}

}  // namespace gecko_spa
}  // namespace esphome
