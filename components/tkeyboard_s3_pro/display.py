import esphome.codegen as cg
import esphome.config_validation as cv
from esphome import pins
from esphome.components import display, spi
from esphome.const import (
    CONF_COLOR_ORDER,
    CONF_DC_PIN,
    CONF_DEVICE,
    CONF_HEIGHT,
    CONF_ID,
    CONF_INDEX,
    CONF_INVERT_COLORS,
    CONF_LAMBDA,
    CONF_MODEL,
    CONF_RESET_PIN,
    CONF_WIDTH,
    CONF_X,
    CONF_Y,
)

from . import (
    CONF_TKEYBOARD_S3_PRO_ID,
    DEVICES,
    TKeyboardS3Pro,
    tkeyboard_ns,
)

DEPENDENCIES = ["spi", "tkeyboard_s3_pro"]

CONF_LAYOUT = "layout"
CONF_PANELS = "panels"
CONF_PANEL_ROTATION = "panel_rotation"

PANEL_SIZE = 128
HOST_PANELS = 4
SLAVE_PANELS = 5

TKeyboardDisplay = tkeyboard_ns.class_(
    "TKeyboardDisplay",
    display.Display,
    spi.SPIDevice,
)
PanelModel = tkeyboard_ns.enum("PanelModel")
MODELS = {
    "ST7735": PanelModel.MODEL_ST7735,
    "GC9107": PanelModel.MODEL_GC9107,
}


def _row(device, count, x0, y0):
    return [
        {CONF_DEVICE: device, CONF_INDEX: i + 1, CONF_X: x0 + i * PANEL_SIZE, CONF_Y: y0}
        for i in range(count)
    ]


# Preset arrangements of the 9 panels on the canvas. Adjust with `panels:` if your modules are arranged differently.
LAYOUTS = {
    # host and slave side by side: [H1 H2 H3 H4][S1 S2 S3 S4 S5]
    "row": _row("host", HOST_PANELS, 0, 0)
    + _row("slave", SLAVE_PANELS, HOST_PANELS * PANEL_SIZE, 0),
    # slave below the host:  [H1 H2 H3 H4]
    #                        [S1 S2 S3 S4 S5]
    "stacked": _row("host", HOST_PANELS, 0, 0) + _row("slave", SLAVE_PANELS, 0, PANEL_SIZE),
    # host only
    "host": _row("host", HOST_PANELS, 0, 0),
}


def _validate_panel(config):
    limit = HOST_PANELS if config[CONF_DEVICE] == "host" else SLAVE_PANELS
    if config[CONF_INDEX] > limit:
        raise cv.Invalid(f"The {config[CONF_DEVICE]} module only has {limit} panels")
    return config


PANEL_SCHEMA = cv.All(
    cv.Schema(
        {
            cv.Required(CONF_DEVICE): cv.one_of("host", "slave", lower=True),
            cv.Required(CONF_INDEX): cv.int_range(min=1, max=SLAVE_PANELS),
            cv.Required(CONF_X): cv.int_range(min=0, max=4096),
            cv.Required(CONF_Y): cv.int_range(min=0, max=4096),
        }
    ),
    _validate_panel,
)


def _validate(config):
    if CONF_PANELS not in config:
        config[CONF_PANELS] = LAYOUTS[config.get(CONF_LAYOUT, "row")]
    seen = set()
    for panel in config[CONF_PANELS]:
        key = (panel[CONF_DEVICE], panel[CONF_INDEX])
        if key in seen:
            raise cv.Invalid(f"Panel {key[0]} {key[1]} is listed twice")
        seen.add(key)
    width = max(p[CONF_X] for p in config[CONF_PANELS]) + PANEL_SIZE
    height = max(p[CONF_Y] for p in config[CONF_PANELS]) + PANEL_SIZE
    config.setdefault(CONF_WIDTH, width)
    config.setdefault(CONF_HEIGHT, height)
    if config[CONF_WIDTH] < width or config[CONF_HEIGHT] < height:
        raise cv.Invalid(
            f"width/height must be at least {width}x{height} to hold all panels"
        )
    display.add_metadata(
        config[CONF_ID],
        config[CONF_WIDTH],
        config[CONF_HEIGHT],
        has_hardware_rotation=False,
        byte_order="big_endian",
        has_writer=CONF_LAMBDA in config,
    )
    return config


CONFIG_SCHEMA = cv.All(
    display.BASIC_DISPLAY_SCHEMA.extend(
        {
            cv.GenerateID(): cv.declare_id(TKeyboardDisplay),
            cv.GenerateID(CONF_TKEYBOARD_S3_PRO_ID): cv.use_id(TKeyboardS3Pro),
            cv.Optional(CONF_MODEL, default="ST7735"): cv.enum(MODELS, upper=True),
            cv.Required(CONF_DC_PIN): pins.gpio_output_pin_schema,
            cv.Optional(CONF_RESET_PIN): pins.gpio_output_pin_schema,
            cv.Optional(CONF_INVERT_COLORS, default=True): cv.boolean,
            cv.Optional(CONF_COLOR_ORDER, default="BGR"): cv.one_of(
                "RGB", "BGR", upper=True
            ),
            cv.Optional(CONF_PANEL_ROTATION, default=0): cv.one_of(
                0, 90, 180, 270, int=True
            ),
            cv.Exclusive(CONF_LAYOUT, "panels"): cv.one_of(
                *LAYOUTS, lower=True
            ),
            cv.Exclusive(CONF_PANELS, "panels"): cv.All(
                cv.ensure_list(PANEL_SCHEMA), cv.Length(min=1)
            ),
            cv.Optional(CONF_WIDTH): cv.int_range(min=PANEL_SIZE, max=4096),
            cv.Optional(CONF_HEIGHT): cv.int_range(min=PANEL_SIZE, max=4096),
        }
    )
    .extend(cv.polling_component_schema("never"))
    .extend(
        spi.spi_device_schema(
            cs_pin_required=False, default_data_rate="10MHz", default_mode="MODE0"
        )
    ),
    _validate,
)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await display.register_display(var, config)
    await spi.register_spi_device(var, config, write_only=True)
    hub = await cg.get_variable(config[CONF_TKEYBOARD_S3_PRO_ID])
    cg.add(var.set_hub(hub))

    cg.add(var.set_model(config[CONF_MODEL]))
    cg.add(var.set_dc_pin(await cg.gpio_pin_expression(config[CONF_DC_PIN])))
    if reset := config.get(CONF_RESET_PIN):
        cg.add(var.set_reset_pin(await cg.gpio_pin_expression(reset)))
    cg.add(var.set_dimensions(config[CONF_WIDTH], config[CONF_HEIGHT]))
    cg.add(var.set_invert_colors(config[CONF_INVERT_COLORS]))
    cg.add(var.set_bgr(config[CONF_COLOR_ORDER] == "BGR"))
    cg.add(var.set_panel_rotation(config[CONF_PANEL_ROTATION]))
    for panel in config[CONF_PANELS]:
        cg.add(
            var.add_panel(
                DEVICES[panel[CONF_DEVICE]],
                panel[CONF_INDEX],
                panel[CONF_X],
                panel[CONF_Y],
            )
        )
    await display.add_writer(var, config)

