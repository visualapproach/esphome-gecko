import esphome.codegen as cg
import esphome.config_validation as cv
from esphome import pins
from esphome.components.esp32 import include_builtin_idf_component
from esphome.const import CONF_ID, CONF_SCL, CONF_SDA

DEPENDENCIES = ["esp32"]
AUTO_LOAD = ["climate", "switch", "select", "binary_sensor", "text_sensor", "sensor"]

CONF_LISTEN_ONLY = "listen_only"
CONF_NOTIF_DATE_FORMAT = "notif_date_format"

gecko_spa_ns = cg.esphome_ns.namespace("gecko_spa")
GeckoSpa = gecko_spa_ns.class_("GeckoSpa", cg.Component)

NotifDateFormat = gecko_spa_ns.enum("NotifDateFormat", is_class=True)
NOTIF_DATE_FORMATS = {
    "Y-M-D": NotifDateFormat.Y_M_D,
    "D-M-Y": NotifDateFormat.D_M_Y,
}

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(GeckoSpa),
        cv.Required(CONF_SDA): pins.internal_gpio_output_pin_number,
        cv.Required(CONF_SCL): pins.internal_gpio_output_pin_number,
        cv.Optional(CONF_LISTEN_ONLY, default=False): cv.boolean,
        cv.Optional(CONF_NOTIF_DATE_FORMAT, default="D-M-Y"): cv.enum(NOTIF_DATE_FORMATS, upper=True),
    }
).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    include_builtin_idf_component("esp_driver_i2c")

    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)

    cg.add(var.set_i2c_pins(config[CONF_SDA], config[CONF_SCL]))
    cg.add(var.set_listen_only(config[CONF_LISTEN_ONLY]))
    cg.add(var.set_notif_date_format(config[CONF_NOTIF_DATE_FORMAT]))
