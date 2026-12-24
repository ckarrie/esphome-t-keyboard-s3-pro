import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import binary_sensor
from esphome.const import CONF_DEVICE, CONF_KEY, CONF_TYPE

from . import CONF_TKEYBOARD_S3_PRO_ID, TKeyboardS3Pro, validate_device

DEPENDENCIES = ["tkeyboard_s3_pro"]

TYPE_KEY = "key"
TYPE_CONNECTED = "connected"

HOST_KEYS = 4
SLAVE_KEYS = 5


def _validate(config):
    if config[CONF_TYPE] == TYPE_KEY:
        if CONF_KEY not in config:
            raise cv.Invalid("'key' is required for type: key")
        limit = HOST_KEYS if config[CONF_DEVICE] == "host" else SLAVE_KEYS
        if config[CONF_KEY] > limit:
            raise cv.Invalid(f"The {config[CONF_DEVICE]} module only has {limit} keys")
    elif CONF_KEY in config:
        raise cv.Invalid("'key' is only valid for type: key")
    return config


CONFIG_SCHEMA = cv.All(
    binary_sensor.binary_sensor_schema().extend(
        {
            cv.GenerateID(CONF_TKEYBOARD_S3_PRO_ID): cv.use_id(TKeyboardS3Pro),
            cv.Optional(CONF_TYPE, default=TYPE_KEY): cv.one_of(
                TYPE_KEY, TYPE_CONNECTED, lower=True
            ),
            cv.Optional(CONF_DEVICE, default="host"): validate_device,
            cv.Optional(CONF_KEY): cv.int_range(min=1, max=SLAVE_KEYS),
        }
    ),
    _validate,
)


async def to_code(config):
    hub = await cg.get_variable(config[CONF_TKEYBOARD_S3_PRO_ID])
    var = await binary_sensor.new_binary_sensor(config)
    if config[CONF_TYPE] == TYPE_KEY:
        cg.add(hub.register_key_sensor(config[CONF_DEVICE], config[CONF_KEY], var))
    else:
        cg.add(hub.register_connected_sensor(config[CONF_DEVICE], var))
