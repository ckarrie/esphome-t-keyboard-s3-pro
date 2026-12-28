// BT-Control device handling for media-menu.yaml: bonded hosts, the name of the connected host and which
// host may connect.
//
// The name comes from the host itself: a GATT client reads its GAP device name (0x2A00) over the existing link.
// ESPHome only registers a GATT client callback with ble_client, so this file registers its own (the YAML enables
// CONFIG_BT_GATTC_ENABLE). The choice of host is an advertising whitelist; ESPHome has no setter for the
// advertising filter policy, so it is written into ESPHome's advertising parameters directly.
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

#include <esp_gap_ble_api.h>
#include <esp_gattc_api.h>
#include <esp_gatts_api.h>

#include "esphome/components/esp32_ble/ble.h"
#include "esphome/components/esp32_ble_server/ble_characteristic.h"
#include "esphome/components/esp32_ble_server/ble_server.h"
#include "esphome/components/esp32_ble_server/ble_service.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"
#include "esphome/core/preferences.h"

namespace bt_devices {

constexpr size_t MAX_DEVICES = 8;
constexpr size_t NAME_SIZE = 28;

// Names of bonded hosts, kept in flash
struct Name {
  uint64_t address;
  char name[NAME_SIZE];
};
using Names = std::array<Name, MAX_DEVICES>;

// The host connected over BLE, written by the Bluedroid task
struct Peer {
  uint64_t address;
  char name[NAME_SIZE];
};

inline uint64_t to_u64(const uint8_t *bda) {
  uint64_t value = 0;
  for (int i = 0; i < 6; i++)
    value = (value << 8) | bda[i];
  return value;
}

inline void to_bda(uint64_t value, esp_bd_addr_t bda) {
  for (int i = 5; i >= 0; i--, value >>= 8)
    bda[i] = value & 0xFF;
}

inline std::string format_address(uint64_t address) {
  esp_bd_addr_t bda;
  to_bda(address, bda);
  char text[18];
  snprintf(text, sizeof(text), "%02X:%02X:%02X:%02X:%02X:%02X", bda[0], bda[1], bda[2], bda[3], bda[4], bda[5]);
  return text;
}

namespace detail {

constexpr const char *TAG = "bt_devices";

inline std::mutex mutex;
inline Peer peer{};
inline uint32_t peer_sequence = 0;
inline esp_gatt_if_t gattc_if = ESP_GATT_IF_NONE;
inline bool registered = false;
// Host link whose GATT client is not open yet, see open_pending()
inline bool open_pending = false;
inline esp_bd_addr_t open_bda{};
inline esp_ble_addr_type_t open_addr_type{};
inline uint32_t open_connected_at = 0;

// Access to protected members without changing ESPHome: explicit instantiations may name them.
template<typename Tag, typename Tag::type Member> struct Access {
  friend typename Tag::type member(Tag) { return Member; }
};
struct AdvertisingTag {
  using type = esphome::esp32_ble::BLEAdvertising *esphome::esp32_ble::ESP32BLE::*;
  friend type member(AdvertisingTag);
};
template struct Access<AdvertisingTag, &esphome::esp32_ble::ESP32BLE::advertising_>;
struct ParamsTag {
  using type = esp_ble_adv_params_t esphome::esp32_ble::BLEAdvertising::*;
  friend type member(ParamsTag);
};
template struct Access<ParamsTag, &esphome::esp32_ble::BLEAdvertising::advertising_params_>;
struct HandleTag {
  using type = uint16_t esphome::esp32_ble_server::BLECharacteristic::*;
  friend type member(HandleTag);
};
template struct Access<HandleTag, &esphome::esp32_ble_server::BLECharacteristic::handle_>;

inline void read_name(esp_gatt_if_t gattc_if, uint16_t conn_id, esp_gatt_auth_req_t auth) {
  esp_bt_uuid_t uuid{};
  uuid.len = ESP_UUID_LEN_16;
  uuid.uuid.uuid16 = ESP_GATT_UUID_GAP_DEVICE_NAME;
  esp_err_t err = esp_ble_gattc_read_by_type(gattc_if, conn_id, 0x0001, 0xFFFF, &uuid, auth);
  if (err != ESP_OK)
    ESP_LOGW(TAG, "Cannot read the host name: %s", esp_err_to_name(err));
}

// Runs in the Bluedroid task
inline void gattc_event(esp_gattc_cb_event_t event, esp_gatt_if_t gattc_if, esp_ble_gattc_cb_param_t *param) {
  switch (event) {
    case ESP_GATTC_REG_EVT:
      if (param->reg.status == ESP_GATT_OK)
        detail::gattc_if = gattc_if;
      else
        ESP_LOGW(TAG, "GATT client registration failed: %d", param->reg.status);
      break;
    case ESP_GATTC_CONNECT_EVT: {
      // Every link is reported; only hosts connecting to the keyboard (peripheral role) are of interest.
      if (param->connect.link_role != 1 || detail::gattc_if == ESP_GATT_IF_NONE)
        break;
      {
        std::lock_guard<std::mutex> lock(mutex);
        peer = {to_u64(param->connect.remote_bda), {}};
        peer_sequence++;
      }
      // Opening the client here would run its service discovery during the host's pairing; Android then often
      // fails the first pairing. take_peer() opens it later.
      std::lock_guard<std::mutex> lock(mutex);
      memcpy(open_bda, param->connect.remote_bda, sizeof(esp_bd_addr_t));
      open_addr_type = param->connect.ble_addr_type;
      open_connected_at = esphome::millis();
      open_pending = true;
      ESP_LOGD(TAG, "Link from %s (address type %d)", format_address(peer.address).c_str(), param->connect.ble_addr_type);
      break;
    }
    case ESP_GATTC_OPEN_EVT:
      if (param->open.status == ESP_GATT_OK)
        read_name(gattc_if, param->open.conn_id, ESP_GATT_AUTH_REQ_NONE);
      else
        ESP_LOGW(TAG, "Opening the GATT client failed: %d", param->open.status);
      break;
    case ESP_GATTC_READ_CHAR_EVT: {
      if (param->read.status == ESP_GATT_INSUF_AUTHENTICATION || param->read.status == ESP_GATT_INSUF_ENCRYPTION) {
        // Some hosts only answer over the encrypted link
        read_name(gattc_if, param->read.conn_id, ESP_GATT_AUTH_REQ_NO_MITM);
        break;
      }
      if (param->read.status != ESP_GATT_OK) {
        ESP_LOGW(TAG, "Reading the host name failed: %d", param->read.status);
        break;
      }
      size_t length = std::min<size_t>(param->read.value_len, NAME_SIZE - 1);
      // Do not cut a UTF-8 sequence
      if (length < param->read.value_len)
        while (length > 0 && (param->read.value[length] & 0xC0) == 0x80)
          length--;
      std::lock_guard<std::mutex> lock(mutex);
      memcpy(peer.name, param->read.value, length);
      peer.name[length] = '\0';
      peer_sequence++;
      break;
    }
    case ESP_GATTC_DISCONNECT_EVT: {
      std::lock_guard<std::mutex> lock(mutex);
      if (peer.address == to_u64(param->disconnect.remote_bda)) {
        peer = {};
        open_pending = false;
        peer_sequence++;
      }
      break;
    }
    default:
      break;
  }
}

}  // namespace detail

// Registers the GATT client once Bluetooth runs; call it repeatedly until it returns true.
inline bool setup() {
  if (detail::registered)
    return true;
  auto *ble = esphome::esp32_ble::global_ble;
  if (ble == nullptr || !ble->is_active())
    return false;
  esp_err_t err = esp_ble_gattc_register_callback(detail::gattc_event);
  if (err == ESP_OK)
    err = esp_ble_gattc_app_register(0x4B);
  if (err != ESP_OK)
    ESP_LOGW(detail::TAG, "Cannot register the GATT client: %s", esp_err_to_name(err));
  detail::registered = true;
  return true;
}

inline bool is_bonded(uint64_t address);

// Copies the connected host if it changed since the last call (address 0: none). Call it regularly: it also
// starts reading the host name once the host is bonded (or after 10 s for a host that does not bond).
inline bool take_peer(Peer &out) {
  bool open = false;
  esp_bd_addr_t bda;
  esp_ble_addr_type_t addr_type;
  {
    std::lock_guard<std::mutex> lock(detail::mutex);
    const uint32_t elapsed = esphome::millis() - detail::open_connected_at;
    if (detail::open_pending && elapsed >= 2000 && (elapsed >= 10000 || is_bonded(detail::peer.address))) {
      detail::open_pending = false;
      open = true;
      memcpy(bda, detail::open_bda, sizeof(bda));
      addr_type = detail::open_addr_type;
    }
  }
  if (open) {
    // The link exists already, so this only opens the GATT client on it
    esp_err_t err = esp_ble_gattc_open(detail::gattc_if, bda, addr_type, true);
    if (err != ESP_OK)
      ESP_LOGW(detail::TAG, "Cannot open a GATT client on the host link: %s", esp_err_to_name(err));
  }
  static uint32_t seen = 0;
  std::lock_guard<std::mutex> lock(detail::mutex);
  if (seen == detail::peer_sequence)
    return false;
  seen = detail::peer_sequence;
  out = detail::peer;
  return true;
}

inline std::vector<esp_ble_bond_dev_t> bonded() {
  int count = esp_ble_get_bond_device_num();
  std::vector<esp_ble_bond_dev_t> list(std::max(count, 0));
  if (count > 0 && esp_ble_get_bond_device_list(&count, list.data()) == ESP_OK)
    list.resize(count);
  else
    list.clear();
  return list;
}

inline bool is_bonded(uint64_t address) {
  for (const auto &device : bonded())
    if (to_u64(device.bd_addr) == address)
      return true;
  return false;
}

namespace detail {

inline esphome::ESPPreferenceObject &names_preference() {
  static esphome::ESPPreferenceObject preference =
      esphome::global_preferences->make_preference<Names>(0x42544E4D, true);
  return preference;
}

}  // namespace detail

inline Names &names() {
  static Names table{};
  static bool loaded = false;
  if (!loaded) {
    loaded = true;
    if (!detail::names_preference().load(&table))
      table = {};
  }
  return table;
}

inline const char *name_of(uint64_t address) {
  for (const auto &entry : names())
    if (address != 0 && entry.address == address && entry.name[0] != '\0')
      return entry.name;
  return nullptr;
}

// Name for display: the stored name or the address
inline std::string label_of(uint64_t address) {
  const char *name = name_of(address);
  return name != nullptr ? std::string(name) : format_address(address);
}

// Stores a name. Entries of hosts that are no longer bonded make room.
inline void remember(uint64_t address, const char *name) {
  Names &names = bt_devices::names();
  Name *slot = nullptr;
  for (auto &entry : names)
    if (entry.address == address)
      slot = &entry;
  if (slot != nullptr && strcmp(slot->name, name) == 0)
    return;
  if (slot == nullptr) {
    for (auto &entry : names)
      if (entry.address == 0 || !is_bonded(entry.address)) {
        slot = &entry;
        break;
      }
  }
  if (slot == nullptr)
    slot = &names[0];
  slot->address = address;
  snprintf(slot->name, NAME_SIZE, "%s", name);
  detail::names_preference().save(&names);
}

inline void forget(uint64_t address) {
  for (auto &entry : names())
    if (entry.address == address)
      entry = {};
  detail::names_preference().save(&names());
}

// Lets only `address` connect (0: every host). Returns false while advertising is not set up yet.
inline bool allow_only(uint64_t address) {
  auto *ble = esphome::esp32_ble::global_ble;
  if (ble == nullptr || !ble->is_active())
    return false;
  auto *advertising = ble->*member(detail::AdvertisingTag{});
  if (advertising == nullptr)
    return false;
  // The controller rejects whitelist changes while advertising uses it
  esp_ble_gap_stop_advertising();
  esp_ble_gap_clear_whitelist();
  auto &params = advertising->*member(detail::ParamsTag{});
  params.adv_filter_policy = ADV_FILTER_ALLOW_SCAN_ANY_CON_ANY;
  if (address != 0) {
    esp_ble_wl_addr_type_t type = BLE_WL_ADDR_TYPE_PUBLIC;
    for (const auto &device : bonded())
      if (to_u64(device.bd_addr) == address && device.bd_addr_type == BLE_ADDR_TYPE_RANDOM)
        type = BLE_WL_ADDR_TYPE_RANDOM;
    esp_bd_addr_t bda;
    to_bda(address, bda);
    esp_ble_gap_update_whitelist(true, bda, type);
    params.adv_filter_policy = ADV_FILTER_ALLOW_SCAN_ANY_CON_WLST;
  }
  ESP_LOGI(detail::TAG, "Hosts allowed to connect: %s", address == 0 ? "all" : format_address(address).c_str());
  // Restarts advertising if the server still wants it (not while a host is connected)
  ble->advertising_refresh();
  return true;
}

inline void disconnect(uint64_t address) {
  esp_bd_addr_t bda;
  to_bda(address, bda);
  esp_ble_gap_disconnect(bda);
}

inline void remove_bond(uint64_t address) {
  esp_bd_addr_t bda;
  to_bda(address, bda);
  esp_err_t err = esp_ble_remove_bond_device(bda);
  if (err != ESP_OK)
    ESP_LOGW(detail::TAG, "Cannot remove the bond with %s: %s", format_address(address).c_str(), esp_err_to_name(err));
}

// Sends the characteristic's value to every connected host. BLECharacteristic::notify() only reaches hosts that
// enabled notifications on this connection, but a bonded host may keep that setting from an earlier connection
// (Android does after the keyboard restarts) and then never receives a key.
inline void notify_all(esphome::esp32_ble_server::BLECharacteristic *characteristic) {
  auto *server = characteristic->get_service()->get_server();
  const uint16_t handle = characteristic->*member(detail::HandleTag{});
  auto &value = characteristic->get_value();
  const uint16_t *clients = server->get_clients();
  for (uint8_t i = 0; i < server->get_client_count(); i++) {
    esp_err_t err =
        esp_ble_gatts_send_indicate(server->get_gatts_if(), clients[i], handle, value.size(), value.data(), false);
    if (err != ESP_OK)
      ESP_LOGW(detail::TAG, "Cannot send the report: %s", esp_err_to_name(err));
  }
}

}  // namespace bt_devices
