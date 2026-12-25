import esphome.codegen as cg
import esphome.config_validation as cv
from esphome import automation
from esphome.components import i2c, tinyusb_keyboard
from esphome.const import (
    CONF_BRIGHTNESS,
    CONF_DEVICE,
    CONF_ID,
    CONF_MODE,
    CONF_TEXT,
    CONF_TRIGGER_ID,
)

CODEOWNERS = ["@ckarrie"]
DEPENDENCIES = ["i2c"]
MULTI_CONF = False

CONF_TKEYBOARD_S3_PRO_ID = "tkeyboard_s3_pro_id"
CONF_SLAVE_ADDRESS = "slave_address"
CONF_KEY_POLL_INTERVAL = "key_poll_interval"
CONF_PRESENCE_INTERVAL = "presence_interval"
CONF_CONNECT_DELAY = "connect_delay"
CONF_CS_DELAY = "cs_delay"
CONF_READ_DELAY = "read_delay"
CONF_LED_MODE = "led_mode"
CONF_LED_BRIGHTNESS = "led_brightness"
CONF_ON_SLAVE_CONNECTED = "on_slave_connected"
CONF_ON_SLAVE_DISCONNECTED = "on_slave_disconnected"
CONF_LEDS = "leds"
CONF_HUE = "hue"
CONF_SATURATION = "saturation"
CONF_HID = "hid"
CONF_CLEAR = "clear"
CONF_KEY = "key"
CONF_EFFECT = "effect"
CONF_PERIOD = "period"
CONF_LED_UPDATE_INTERVAL = "led_update_interval"
CONF_KEYBOARD_ID = "keyboard_id"
CONF_KEY_DELAY = "key_delay"
CONF_KEYBOARD_LAYOUT = "keyboard_layout"

tkeyboard_ns = cg.esphome_ns.namespace("tkeyboard_s3_pro")
TKeyboardS3Pro = tkeyboard_ns.class_("TKeyboardS3Pro", cg.Component, i2c.I2CDevice)
ConnectionTrigger = tkeyboard_ns.class_("ConnectionTrigger", automation.Trigger.template())
SetLedModeAction = tkeyboard_ns.class_("SetLedModeAction", automation.Action)
SetLedsAction = tkeyboard_ns.class_("SetLedsAction", automation.Action)
SetKeyLedAction = tkeyboard_ns.class_("SetKeyLedAction", automation.Action)
LED_EFFECTS = {"off": 0, "solid": 1, "blink": 2, "fade": 3}
HidTyper = tkeyboard_ns.class_("HidTyper", cg.Component)
TypeTextAction = tkeyboard_ns.class_("TypeTextAction", automation.Action)
TypeTextCancelAction = tkeyboard_ns.class_("TypeTextCancelAction", automation.Action)
IsTypingCondition = tkeyboard_ns.class_("IsTypingCondition", automation.Condition)

KeyboardLayout = tkeyboard_ns.enum("KeyboardLayout")
KEYBOARD_LAYOUTS = {
    "us": KeyboardLayout.LAYOUT_US,
    "de": KeyboardLayout.LAYOUT_DE,
}

HID_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(HidTyper),
        cv.GenerateID(CONF_KEYBOARD_ID): cv.use_id(tinyusb_keyboard.TinyUSBKeyboard),
        cv.Optional(CONF_KEYBOARD_LAYOUT, default="us"): cv.enum(
            KEYBOARD_LAYOUTS, lower=True
        ),
        cv.Optional(CONF_KEY_DELAY, default="20ms"): cv.All(
            cv.positive_time_period_milliseconds,
            cv.Range(min=cv.TimePeriod(milliseconds=5)),
        ),
    }
).extend(cv.COMPONENT_SCHEMA)

Device = tkeyboard_ns.enum("Device")
DEVICES = {
    "host": Device.DEVICE_HOST,
    "slave": Device.DEVICE_SLAVE,
}
DEVICE_INDEX = {"host": 0, "slave": 1}

LED_MODES = {
    "normal": 0x01,
    "free": 0x02,
    "test_1": 0x03,
    "test_2": 0x04,
}

validate_device = cv.enum(DEVICES, lower=True)

CONFIG_SCHEMA = (
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(TKeyboardS3Pro),
            cv.Optional(CONF_SLAVE_ADDRESS, default=0x02): cv.i2c_address,
            cv.Optional(
                CONF_KEY_POLL_INTERVAL, default="20ms"
            ): cv.positive_time_period_milliseconds,
            cv.Optional(
                CONF_PRESENCE_INTERVAL, default="500ms"
            ): cv.positive_time_period_milliseconds,
            cv.Optional(
                CONF_CONNECT_DELAY, default="300ms"
            ): cv.positive_time_period_milliseconds,
            cv.Optional(CONF_CS_DELAY, default="10ms"): cv.All(
                cv.positive_time_period_milliseconds,
                cv.Range(max=cv.TimePeriod(milliseconds=100)),
            ),
            cv.Optional(CONF_READ_DELAY, default="0us"): cv.All(
                cv.positive_time_period_microseconds,
                cv.Range(max=cv.TimePeriod(milliseconds=20)),
            ),
            cv.Optional(CONF_LED_MODE): cv.enum(LED_MODES, lower=True),
            cv.Optional(CONF_LED_BRIGHTNESS): cv.int_range(min=0, max=100),
            cv.Optional(CONF_LED_UPDATE_INTERVAL, default="50ms"): cv.All(
                cv.positive_time_period_milliseconds,
                cv.Range(min=cv.TimePeriod(milliseconds=20)),
            ),
            cv.Optional(CONF_ON_SLAVE_CONNECTED): automation.validate_automation(
                {cv.GenerateID(CONF_TRIGGER_ID): cv.declare_id(ConnectionTrigger)}
            ),
            cv.Optional(CONF_ON_SLAVE_DISCONNECTED): automation.validate_automation(
                {cv.GenerateID(CONF_TRIGGER_ID): cv.declare_id(ConnectionTrigger)}
            ),
            cv.Optional(CONF_HID): HID_SCHEMA,
        }
    )
    .extend(cv.COMPONENT_SCHEMA)
    .extend(i2c.i2c_device_schema(0x01))
)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    await i2c.register_i2c_device(var, config)

    cg.add(var.set_slave_address(config[CONF_SLAVE_ADDRESS]))
    cg.add(var.set_key_poll_interval(config[CONF_KEY_POLL_INTERVAL]))
    cg.add(var.set_presence_interval(config[CONF_PRESENCE_INTERVAL]))
    cg.add(var.set_connect_delay(config[CONF_CONNECT_DELAY]))
    cg.add(var.set_cs_delay(config[CONF_CS_DELAY]))
    cg.add(var.set_read_delay(config[CONF_READ_DELAY]))
    cg.add(var.set_led_update_interval(config[CONF_LED_UPDATE_INTERVAL]))
    if CONF_LED_MODE in config:
        cg.add(var.set_led_mode_on_connect(config[CONF_LED_MODE]))
    if CONF_LED_BRIGHTNESS in config:
        cg.add(var.set_led_brightness_on_connect(config[CONF_LED_BRIGHTNESS]))

    for conf_key, connected in (
        (CONF_ON_SLAVE_CONNECTED, True),
        (CONF_ON_SLAVE_DISCONNECTED, False),
    ):
        for conf in config.get(conf_key, []):
            trigger = cg.new_Pvariable(
                conf[CONF_TRIGGER_ID], var, DEVICES["slave"], connected
            )
            await automation.build_automation(trigger, [], conf)

    if hid := config.get(CONF_HID):
        cg.add_define("USE_TKEYBOARD_HID")
        typer = cg.new_Pvariable(hid[CONF_ID])
        await cg.register_component(typer, hid)
        keyboard = await cg.get_variable(hid[CONF_KEYBOARD_ID])
        cg.add(typer.set_keyboard(keyboard))
        cg.add(typer.set_layout(hid[CONF_KEYBOARD_LAYOUT]))
        cg.add(typer.set_key_delay(hid[CONF_KEY_DELAY]))


def _device_index(value):
    return DEVICE_INDEX[cv.one_of(*DEVICE_INDEX, lower=True)(value)]


@automation.register_action(
    "tkeyboard_s3_pro.set_led_mode",
    SetLedModeAction,
    cv.Schema(
        {
            cv.GenerateID(): cv.use_id(TKeyboardS3Pro),
            cv.Optional(CONF_DEVICE, default="host"): cv.templatable(_device_index),
            cv.Required(CONF_MODE): cv.templatable(cv.enum(LED_MODES, lower=True)),
        }
    ),
    synchronous=True,
)
async def set_led_mode_to_code(config, action_id, template_arg, args):
    var = cg.new_Pvariable(action_id, template_arg)
    await cg.register_parented(var, config[CONF_ID])
    device = await cg.templatable(config[CONF_DEVICE], args, cg.uint8)
    cg.add(var.set_device(device))
    mode = await cg.templatable(config[CONF_MODE], args, cg.uint8)
    cg.add(var.set_mode(mode))
    return var


@automation.register_action(
    "tkeyboard_s3_pro.set_leds",
    SetLedsAction,
    cv.Schema(
        {
            cv.GenerateID(): cv.use_id(TKeyboardS3Pro),
            cv.Optional(CONF_DEVICE, default="host"): cv.templatable(_device_index),
            cv.Optional(CONF_LEDS, default=0x3FFF): cv.templatable(
                cv.int_range(min=0, max=0x3FFF)
            ),
            cv.Optional(CONF_HUE, default=0): cv.templatable(
                cv.int_range(min=0, max=360)
            ),
            cv.Optional(CONF_SATURATION, default=100): cv.templatable(
                cv.int_range(min=0, max=100)
            ),
            cv.Optional(CONF_BRIGHTNESS, default=50): cv.templatable(
                cv.int_range(min=0, max=100)
            ),
            cv.Optional(CONF_CLEAR, default=True): cv.templatable(cv.boolean),
        }
    ),
    synchronous=True,
)
async def set_leds_to_code(config, action_id, template_arg, args):
    var = cg.new_Pvariable(action_id, template_arg)
    await cg.register_parented(var, config[CONF_ID])
    for key, setter, type_ in (
        (CONF_DEVICE, var.set_device, cg.uint8),
        (CONF_LEDS, var.set_leds, cg.uint16),
        (CONF_HUE, var.set_hue, cg.uint16),
        (CONF_SATURATION, var.set_saturation, cg.uint8),
        (CONF_BRIGHTNESS, var.set_brightness, cg.uint8),
        (CONF_CLEAR, var.set_clear, cg.bool_),
    ):
        value = await cg.templatable(config[key], args, type_)
        cg.add(setter(value))
    return var


def _key_led_schema(config):
    if not isinstance(config.get(CONF_DEVICE), cv.Lambda) and not isinstance(
        config.get(CONF_KEY), cv.Lambda
    ):
        if config[CONF_DEVICE] == DEVICE_INDEX["host"] and config[CONF_KEY] > 4:
            raise cv.Invalid("The host module only has 4 keys")
    return config


@automation.register_action(
    "tkeyboard_s3_pro.set_key_led",
    SetKeyLedAction,
    cv.All(
        cv.Schema(
            {
                cv.GenerateID(): cv.use_id(TKeyboardS3Pro),
                cv.Optional(CONF_DEVICE, default="host"): cv.templatable(
                    _device_index
                ),
                cv.Required(CONF_KEY): cv.templatable(cv.int_range(min=1, max=5)),
                cv.Optional(CONF_EFFECT, default="solid"): cv.templatable(
                    cv.enum(LED_EFFECTS, lower=True)
                ),
                cv.Optional(CONF_HUE, default=0): cv.templatable(
                    cv.int_range(min=0, max=360)
                ),
                cv.Optional(CONF_SATURATION, default=100): cv.templatable(
                    cv.int_range(min=0, max=100)
                ),
                cv.Optional(CONF_BRIGHTNESS, default=50): cv.templatable(
                    cv.int_range(min=0, max=100)
                ),
                cv.Optional(CONF_PERIOD, default="1s"): cv.templatable(
                    cv.All(
                        cv.positive_time_period_milliseconds,
                        cv.Range(max=cv.TimePeriod(milliseconds=60000)),
                    )
                ),
            }
        ),
        _key_led_schema,
    ),
    synchronous=True,
)
async def set_key_led_to_code(config, action_id, template_arg, args):
    var = cg.new_Pvariable(action_id, template_arg)
    await cg.register_parented(var, config[CONF_ID])
    for key, setter, type_ in (
        (CONF_DEVICE, var.set_device, cg.uint8),
        (CONF_KEY, var.set_key, cg.uint8),
        (CONF_EFFECT, var.set_effect, cg.uint8),
        (CONF_HUE, var.set_hue, cg.uint16),
        (CONF_SATURATION, var.set_saturation, cg.uint8),
        (CONF_BRIGHTNESS, var.set_brightness, cg.uint8),
        (CONF_PERIOD, var.set_period, cg.uint16),
    ):
        value = await cg.templatable(config[key], args, type_)
        cg.add(setter(value))
    return var


TYPER_ID_SCHEMA = {cv.GenerateID(): cv.use_id(HidTyper)}


@automation.register_action(
    "tkeyboard_s3_pro.type_text",
    TypeTextAction,
    cv.maybe_simple_value(
        {
            **TYPER_ID_SCHEMA,
            cv.Required(CONF_TEXT): cv.templatable(cv.string),
            cv.Optional(CONF_KEYBOARD_LAYOUT): cv.enum(KEYBOARD_LAYOUTS, lower=True),
        },
        key=CONF_TEXT,
    ),
    synchronous=True,
)
async def type_text_to_code(config, action_id, template_arg, args):
    var = cg.new_Pvariable(action_id, template_arg)
    await cg.register_parented(var, config[CONF_ID])
    text = await cg.templatable(config[CONF_TEXT], args, cg.std_string)
    cg.add(var.set_text(text))
    if CONF_KEYBOARD_LAYOUT in config:
        cg.add(var.set_layout(config[CONF_KEYBOARD_LAYOUT]))
    return var


@automation.register_action(
    "tkeyboard_s3_pro.type_text_cancel",
    TypeTextCancelAction,
    automation.maybe_simple_id(TYPER_ID_SCHEMA),
    synchronous=True,
)
async def type_text_cancel_to_code(config, action_id, template_arg, args):
    var = cg.new_Pvariable(action_id, template_arg)
    await cg.register_parented(var, config[CONF_ID])
    return var


@automation.register_condition(
    "tkeyboard_s3_pro.is_typing",
    IsTypingCondition,
    automation.maybe_simple_id(TYPER_ID_SCHEMA),
)
async def is_typing_to_code(config, condition_id, template_arg, args):
    var = cg.new_Pvariable(condition_id, template_arg)
    await cg.register_parented(var, config[CONF_ID])
    return var
