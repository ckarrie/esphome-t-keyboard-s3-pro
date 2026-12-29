# esp32_ble_server (patched copy)

Copy of the ESPHome 2026.12.2 `esp32_ble_server` component with one fix in `ble_characteristic.cpp`:
ESPHome assigns the "characteristic added" event (`ESP_GATTS_ADD_CHAR_EVT`) by UUID only. With two characteristics of the
same UUID, like the two HID reports (`0x2A4D`) of `examples/media-menu` (media keys and keyboard), the second one takes the
event of the first before it exists itself and the firmware crashes at boot (`BLEDescriptor::do_create`, LoadProhibited).
The patch only accepts the event in the characteristic the service is creating right now.

Remove this copy once ESPHome fixes the issue upstream.
