#pragma once

#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>

// Bounds-checked metadata only. The original received bytes are saved separately.
namespace WifiFrame {
inline uint16_t le16(const uint8_t* p) { return p[0] | (uint16_t(p[1]) << 8); }
inline uint16_t be16(const uint8_t* p) { return (uint16_t(p[0]) << 8) | p[1]; }
inline void mac(const uint8_t* p, char out[18]) {
  snprintf(out, 18, "%02X:%02X:%02X:%02X:%02X:%02X", p[0], p[1], p[2], p[3], p[4], p[5]);
}
struct Info {
  uint8_t type = 0, subtype = 0;
  bool protectedFrame = false, retry = false, malformed = false;
  char receiver[18] = {}, transmitter[18] = {}, bssid[18] = {}, station[18] = {};
  // SSIDs are arbitrary bytes; hex is the lossless representation in the log.
  char ssid[33] = {}, ssidHex[65] = {};
  bool ssidPresent = false;
  bool hiddenSsid = false;
  bool hasApTimer = false;
  uint64_t apTimerUs = 0;
  const char* event = "unknown";
  uint16_t sequence = 0, reason = 0, status = 0;
  bool hasReason = false, hasStatus = false;
  bool eapol = false, eapolKey = false, keyDataEncrypted = false;
  uint8_t keyMessage = 0;
  uint16_t keyInfo = 0;
  char replayCounter[17] = {};
  char pmkids[8 * 33] = {};
  uint8_t pmkidCount = 0;
};
inline void addPmkid(Info& out, const uint8_t* id) {
  if (out.pmkidCount >= 8) return;  // raw frame retains additional identifiers
  char* at = out.pmkids + out.pmkidCount * 33;
  if (out.pmkidCount) at[-1] = ';';
  for (unsigned i = 0; i < 16; ++i) snprintf(at + i * 2, 3, "%02x", id[i]);
  ++out.pmkidCount;
}
inline void rsn(const uint8_t* p, size_t n, Info& out) {
  if (n < 8 || le16(p) != 1) return;
  size_t at = 6;
  uint16_t count = le16(p + at); at += 2;
  if (count > (n - at) / 4) return;
  at += size_t(count) * 4;
  if (n - at < 2) return;
  count = le16(p + at); at += 2;
  if (count > (n - at) / 4) return;
  at += size_t(count) * 4;
  if (n - at < 4) return;  // capabilities then optional PMKID count
  at += 2;
  count = le16(p + at); at += 2;
  if (count > (n - at) / 16) return;
  for (uint16_t i = 0; i < count; ++i) addPmkid(out, p + at + i * 16);
}
inline void ies(const uint8_t* p, size_t n, Info& out) {
  while (n >= 2) {
    const uint8_t id = p[0], len = p[1]; p += 2; n -= 2;
    if (len > n) { out.malformed = true; return; }
    if (id == 0 && len <= 32) {
      out.ssidPresent = true;
      out.ssid[0] = out.ssidHex[0] = 0;
      bool nonzero = false;
      for (uint8_t i = 0; i < len; ++i) {
        nonzero = nonzero || p[i] != 0;
        out.ssid[i] = p[i] >= 32 && p[i] < 127 ? char(p[i]) : '.';
        snprintf(out.ssidHex + i * 2, 3, "%02x", p[i]);
      }
      out.ssid[len] = 0;
      out.hiddenSsid = !nonzero;
      if (out.hiddenSsid) out.ssid[0] = 0;
    }
    if (id == 48) rsn(p, len, out);
    // RSN PMKID KDE (00:0f:ac, type 4), including in unencrypted EAPOL key data.
    if (id == 221 && len == 20 && !memcmp(p, "\x00\x0f\xac\x04", 4)) addPmkid(out, p + 4);
    p += len; n -= len;
  }
  if (n) out.malformed = true;
}
inline Info parse(const uint8_t* p, size_t n) {
  Info out;
  if (n < 2) { out.malformed = true; return out; }
  const uint16_t fc = le16(p);
  out.type = (fc >> 2) & 3; out.subtype = (fc >> 4) & 15;
  out.protectedFrame = fc & 0x4000; out.retry = fc & 0x0800;
  if ((fc & 3) || n < 10) { out.malformed = true; return out; }
  mac(p + 4, out.receiver);
  if (out.type == 1) {
    out.event = "control";
    if (out.subtype != 12 && out.subtype != 13 && n >= 16) mac(p + 10, out.transmitter);
    return out;
  }
  if ((out.type != 0 && out.type != 2) || n < 24) { out.malformed = true; return out; }
  mac(p + 10, out.transmitter);
  out.sequence = le16(p + 22) >> 4;
  const unsigned ds = (fc >> 8) & 3;
  if (out.type == 0 || ds == 0) {
    mac(p + 16, out.bssid);
    const uint8_t* sta = memcmp(p + 10, p + 16, 6) ? p + 10 : p + 4;
    if (!(sta[0] & 1) && memcmp(sta, p + 16, 6)) mac(sta, out.station);
  } else if (ds == 1) { mac(p + 4, out.bssid); mac(p + 10, out.station); }
  else if (ds == 2) {
    mac(p + 10, out.bssid);
    if (!(p[4] & 1)) mac(p + 4, out.station);
  } // Four-address WDS frames have no single attributable BSSID/client.
  if (out.type == 0) {
    static const char* names[] = {"association_request", "association_response", "reassociation_request", "reassociation_response", "probe_request", "probe_response", "management", "management", "beacon", "atim", "disassociation", "authentication", "deauthentication", "action", "action_no_ack", "management"};
    out.event = names[out.subtype];
    if (out.protectedFrame) return out;
    size_t fixed = 0;
    switch (out.subtype) {
      case 0: fixed = 4; break;
      case 2: fixed = 10; break;
      case 1: case 3: fixed = 6; break;
      case 5: case 8: fixed = 12; break;
      case 4: break;
      case 10: case 12:
        if (n >= 26) { out.reason = le16(p + 24); out.hasReason = true; }
        else out.malformed = true;
        return out;
      case 11:
        if (n >= 30) { out.status = le16(p + 28); out.hasStatus = true; }
        else out.malformed = true;
        return out;
      default: return out;
    }
    if (n < 24 + fixed) { out.malformed = true; return out; }
    if (out.subtype == 5 || out.subtype == 8) {
      out.hasApTimer = true;
      for (unsigned i = 0; i < 8; ++i) out.apTimerUs |= uint64_t(p[24 + i]) << (i * 8);
    }
    if (out.subtype == 1 || out.subtype == 3) { out.status = le16(p + 26); out.hasStatus = true; }
    ies(p + 24 + fixed, n - 24 - fixed, out);
    return out;
  }
  out.event = out.protectedFrame ? "encrypted_data" : "unencrypted_data";
  size_t header = 24 + (ds == 3 ? 6 : 0);
  bool aggregate = false;
  if (out.subtype & 8) {
    if (n < header + 2) { out.malformed = true; return out; }
    aggregate = p[header] & 0x80;
    header += 2;
    if (fc & 0x8000) header += 4;
  }
  // Never interpret ciphertext, fragments or A-MSDU subframes as plaintext LLC.
  if (n < header) { out.malformed = true; return out; }
  if (out.protectedFrame || aggregate || (fc & 0x0400) || (le16(p + 22) & 15) || (out.subtype & 4)) return out;
  static const uint8_t llc[] = {0xaa, 0xaa, 0x03, 0, 0, 0, 0x88, 0x8e};
  if (n - header < 8 || memcmp(p + header, llc, 8)) return out;
  out.eapol = true; out.event = "eapol";
  const uint8_t* e = p + header + 8;
  const size_t left = n - header - 8;
  if (left < 4 || be16(e + 2) > left - 4) { out.malformed = true; return out; }
  const size_t body = be16(e + 2);
  if (e[1] != 3) return out;
  if (body < 95) { out.malformed = true; return out; }
  // Only RSN/WPA descriptors have this EAPOL-Key structure (not legacy RC4).
  if (e[4] != 2 && e[4] != 254) return out;
  out.eapolKey = true; out.event = "eapol_key";
  out.keyInfo = be16(e + 5);
  for (unsigned i = 0; i < 8; ++i) snprintf(out.replayCounter + i * 2, 3, "%02x", e[9 + i]);
  const bool pairwise = out.keyInfo & 0x0008, ack = out.keyInfo & 0x0080;
  const bool mic = out.keyInfo & 0x0100, secure = out.keyInfo & 0x0200;
  const bool special = out.keyInfo & (0x0400 | 0x0800);
  out.keyDataEncrypted = out.keyInfo & 0x1000;
  const uint16_t dataLen = be16(e + 97);
  if (dataLen > body - 95) { out.malformed = true; return out; }
  if (pairwise && !special) {
    if (ack && !mic) out.keyMessage = 1;
    else if (ack && mic) out.keyMessage = 3;
    else if (!ack && mic) out.keyMessage = secure ? 4 : 2;
  }
  if (!out.keyDataEncrypted) ies(e + 99, dataLen, out);
  return out;
}
}  // namespace WifiFrame
