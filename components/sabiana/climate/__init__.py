import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import ble_client, climate
from esphome.const import CONF_ID, CONF_MAC_ADDRESS, CONF_UPDATE_INTERVAL

DEPENDENCIES = ["ble_client", "esp32_ble_tracker"]
CODEOWNERS = ["@yourname"]

sabiana_ns = cg.esphome_ns.namespace("sabiana")
SabianaClimate = sabiana_ns.class_(
    "SabianaClimate", climate.Climate, ble_client.BLEClientNode, cg.Component
)

CONFIG_SCHEMA = (
    climate.CLIMATE_SCHEMA.extend(
        {
            cv.GenerateID(): cv.declare_id(SabianaClimate),
            cv.Required(CONF_MAC_ADDRESS): cv.mac_address,
            cv.Optional(CONF_UPDATE_INTERVAL, default="30s"): cv.positive_time_period_milliseconds,
        }
    )
    .extend(ble_client.BLE_CLIENT_SCHEMA)
    .extend(cv.COMPONENT_SCHEMA)
)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    await climate.register_climate(var, config)
    await ble_client.register_ble_node(var, config)

    cg.add(var.set_update_interval(config[CONF_UPDATE_INTERVAL]))
