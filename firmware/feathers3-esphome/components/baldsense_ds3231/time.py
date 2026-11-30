import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import i2c, sensor, time
from esphome.const import (
    CONF_ID, CONF_TEMPERATURE, DEVICE_CLASS_TEMPERATURE,
    STATE_CLASS_MEASUREMENT, UNIT_CELSIUS,
)

DEPENDENCIES = ["i2c"]
AUTO_LOAD = ["sensor"]

ns = cg.esphome_ns.namespace("baldsense_ds3231")
DS3231 = ns.class_("DS3231", time.RealTimeClock, i2c.I2CDevice)

CONFIG_SCHEMA = time.TIME_SCHEMA.extend({
    cv.GenerateID(): cv.declare_id(DS3231),
    cv.Optional(CONF_TEMPERATURE): sensor.sensor_schema(
        unit_of_measurement=UNIT_CELSIUS,
        accuracy_decimals=2,
        device_class=DEVICE_CLASS_TEMPERATURE,
        state_class=STATE_CLASS_MEASUREMENT,
    ),
}).extend(i2c.i2c_device_schema(0x68))


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    await i2c.register_i2c_device(var, config)
    await time.register_time(var, config)
    if CONF_TEMPERATURE in config:
        temperature = await sensor.new_sensor(config[CONF_TEMPERATURE])
        cg.add(var.set_temperature_sensor(temperature))
