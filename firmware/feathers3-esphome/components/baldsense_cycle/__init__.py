"""Battery reporting cycle and append-only SD fallback for the original FeatherS3."""
import esphome.codegen as cg
import esphome.config_validation as cv
from esphome import pins
from esphome.components import binary_sensor, deep_sleep, esp32, sensor, time
from esphome.const import CONF_ID

DEPENDENCIES = ["esp32", "api", "deep_sleep", "time"]
AUTO_LOAD = ["sensor", "binary_sensor"]
ns = cg.esphome_ns.namespace("baldsense_cycle")
BaldSenseCycle = ns.class_("BaldSenseCycle", cg.Component)

CONFIG_SCHEMA = cv.All(cv.Schema({
    cv.GenerateID(): cv.declare_id(BaldSenseCycle),
    cv.Required("sleep_id"): cv.use_id(deep_sleep.DeepSleepComponent),
    cv.Required("clock_id"): cv.use_id(time.RealTimeClock),
    cv.Required("wing_power_pin"): pins.internal_gpio_output_pin_schema,
    cv.Required("battery_enable_pin"): pins.internal_gpio_output_pin_schema,
    cv.Required("card_detect_id"): cv.use_id(binary_sensor.BinarySensor),
    cv.Required("usb_voltage_id"): cv.use_id(sensor.Sensor),
    cv.Required("battery_adc_id"): cv.use_id(cg.PollingComponent),
    cv.Required("usb_adc_id"): cv.use_id(cg.PollingComponent),
    cv.Required("pollers"): cv.ensure_list(cv.use_id(cg.PollingComponent)),
    cv.Required("readings"): cv.ensure_list(cv.Schema({
        cv.Required("sensor_id"): cv.use_id(sensor.Sensor),
        cv.Required("column"): cv.valid_name,
    })),
    cv.Optional("awake_timeout", default="60s"): cv.positive_time_period_milliseconds,
    cv.Optional("sample_timeout", default="10s"): cv.positive_time_period_milliseconds,
    cv.Optional("report_grace", default="3s"): cv.positive_time_period_milliseconds,
    cv.Optional("usb_interval", default="60s"): cv.positive_time_period_milliseconds,
    cv.Optional("stay_awake_on_usb", default=False): cv.boolean,
}).extend(cv.COMPONENT_SCHEMA), cv.only_with_framework("esp-idf"))


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    for key in ("sleep_id", "clock_id", "card_detect_id", "usb_voltage_id",
                "battery_adc_id", "usb_adc_id"):
        cg.add(getattr(var, "set_" + key)(await cg.get_variable(config[key])))
    for key in ("wing_power_pin", "battery_enable_pin"):
        cg.add(getattr(var, "set_" + key)(await cg.gpio_pin_expression(config[key])))
    for key in ("awake_timeout", "sample_timeout", "report_grace", "usb_interval",
                "stay_awake_on_usb"):
        cg.add(getattr(var, "set_" + key)(config[key]))
    for item in config["pollers"]:
        cg.add(var.add_poller(await cg.get_variable(item)))
    for item in config["readings"]:
        cg.add(var.add_reading(await cg.get_variable(item["sensor_id"]), item["column"]))
    esp32.require_fatfs()
    for component in ("fatfs", "sdmmc", "esp_driver_sdspi", "esp_driver_spi", "wear_levelling"):
        esp32.include_builtin_idf_component(component)
