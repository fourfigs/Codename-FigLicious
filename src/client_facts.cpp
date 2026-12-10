#include "client_facts.h"
#include <Arduino.h>
#include <SD.h>
#include <stddef.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>

namespace ClientFacts {
namespace {
uint32_t crc(const Record& record) {
  uint32_t value = 0xffffffff;
  const auto* p = reinterpret_cast<const uint8_t*>(&record);
  for (size_t n = 0; n < offsetof(Record, crc); ++n) { value ^= p[n]; for (unsigned i = 0; i < 8; ++i) value = (value >> 1) ^ (0xedb88320 & (0u - (value & 1))); }
  return ~value;
}
bool compact(const char* mac, char out[13]) {
  if (strlen(mac) != 17) return false;
  unsigned at = 0;
  for (unsigned i = 0; i < 17; ++i) {
    if (i % 3 == 2) { if (mac[i] != ':') return false; }
    else { if (!isxdigit(mac[i])) return false; out[at++] = toupper(mac[i]); }
  }
  out[12] = 0; return true;
}
bool directory(const char* bssid, char path[48]) {
  char key[13]; if (!compact(bssid, key)) return false;
  snprintf(path, 48, "/pig-clients/%s", key); return true;
}
bool filename(const char* bssid, const char* mac, char path[72]) {
  char folder[48], key[13]; if (!directory(bssid, folder) || !compact(mac, key)) return false;
  snprintf(path, 72, "%s/%s.bin", folder, key); return true;
}
bool readFile(File& file, Record& record) {
  return file && file.size() == sizeof(record) && file.read(reinterpret_cast<uint8_t*>(&record), sizeof(record)) == sizeof(record) &&
      record.magic == 0x31464350 && !record.bssid[17] && !record.mac[17] && !record.name[64] && !record.ip[15] &&
      !record.nameSource[15] && !record.ipSource[15] && record.crc == crc(record);
}
bool save(const Record& record) {
  char folder[48], path[72]; if (!directory(record.bssid, folder) || !filename(record.bssid, record.mac, path)) return false;
  if (!SD.exists("/pig-clients") && !SD.mkdir("/pig-clients")) return false;
  if (!SD.exists(folder) && !SD.mkdir(folder)) return false;
  // A complete latest snapshot is written separately before replacing the old one.
  String temporary = String(path) + ".tmp";
  File file = SD.open(temporary.c_str(), FILE_WRITE);
  if (!file) return false;
  const bool ok = file.write(reinterpret_cast<const uint8_t*>(&record), sizeof(record)) == sizeof(record);
  file.flush(); const bool writeError = file.getWriteError(); file.close();
  if (!ok || writeError) return false;
  if (SD.exists(path) && !SD.remove(path)) return false;
  return SD.rename(temporary.c_str(), path);
}
void ipv4(const uint8_t* p, char out[16]) {
  if (!p[0] || p[0] >= 224 || p[0] == 127 || (p[0] == 255 && p[1] == 255)) return;
  snprintf(out, 16, "%u.%u.%u.%u", p[0], p[1], p[2], p[3]);
}
void apply(ContactObservation& contact, const Record& record) {
  if (record.name[0]) strlcpy(contact.name, record.name, sizeof(contact.name));
  strlcpy(contact.deviceName, record.name, sizeof(contact.deviceName)); strlcpy(contact.ipAddress, record.ip, sizeof(contact.ipAddress));
  strlcpy(contact.nameSource, record.nameSource, sizeof(contact.nameSource)); strlcpy(contact.ipSource, record.ipSource, sizeof(contact.ipSource));
}
}  // namespace

void load(AppState& state, ContactObservation& contact) {
  if (!contact.isClient || contact.clientFactsLoaded || !state.sdAvailable) return;
  char path[72]; if (!filename(contact.parentBssid, contact.address, path)) return;
  Record record;
  File file = SD.open(path, FILE_READ);
  bool valid = readFile(file, record); if (file) file.close();
  if (!valid) {
    file = SD.open((String(path) + ".tmp").c_str(), FILE_READ);
    valid = readFile(file, record); if (file) file.close();
  }
  if (valid && !strcasecmp(record.bssid, contact.parentBssid) && !strcasecmp(record.mac, contact.address)) apply(contact, record);
  contact.clientFactsLoaded = true;
  if (!valid) {
    record = Record{};
    strlcpy(record.bssid, contact.parentBssid, sizeof(record.bssid)); strlcpy(record.mac, contact.address, sizeof(record.mac)); record.crc = crc(record);
    if (!save(record)) state.historyWriteFailed = true;
  }
}

void received(AppState& state, const WifiFrame::Info& info, const uint8_t* p, size_t n) {
  if (info.type != 2 || info.protectedFrame || n < 24 || !info.bssid[0]) return;
  const uint16_t fc = WifiFrame::le16(p); const unsigned ds = (fc >> 8) & 3;
  if (ds != 1 && ds != 2) return;
  size_t header = 24;
  if (info.subtype & 8) { if (n < header + 2 || (p[header] & 0x80)) return; header += 2; if (fc & 0x8000) header += 4; }
  if ((fc & 0x0400) || (WifiFrame::le16(p + 22) & 15) || (info.subtype & 4) || n < header + 8) return;
  static const uint8_t snap[] = {0xaa,0xaa,3,0,0,0};
  if (memcmp(p + header, snap, sizeof(snap))) return;
  const uint16_t ether = WifiFrame::be16(p + header + 6);
  const uint8_t* data = p + header + 8; size_t left = n - header - 8;
  Record claim; strlcpy(claim.bssid, info.bssid, sizeof(claim.bssid));
  const bool fromClient = ds == 1 && info.station[0] && !strcasecmp(info.transmitter, info.station);
  if (fromClient) strlcpy(claim.mac, info.station, sizeof(claim.mac));
  if (ether == 0x0806 && fromClient) {
    if (left < 28 || WifiFrame::be16(data) != 1 || WifiFrame::be16(data + 2) != 0x0800 || data[4] != 6 || data[5] != 4 || (WifiFrame::be16(data + 6) != 1 && WifiFrame::be16(data + 6) != 2)) return;
    char sender[18]; WifiFrame::mac(data + 8, sender); if (strcasecmp(sender, claim.mac)) return;
    ipv4(data + 14, claim.ip); strlcpy(claim.ipSource, "arp_sender", sizeof(claim.ipSource));
  } else if (ether == 0x0800) {
    if (left < 20 || (data[0] >> 4) != 4) return;
    const unsigned ihl = (data[0] & 15) * 4; const unsigned total = WifiFrame::be16(data + 2);
    if (ihl < 20 || ihl > left || total < ihl || total > left || (WifiFrame::be16(data + 6) & 0x3fff)) return;
    if (fromClient) { ipv4(data + 12, claim.ip); strlcpy(claim.ipSource, "ipv4_source", sizeof(claim.ipSource)); }
    if (data[9] == 17 && total >= ihl + 8) {
      const uint8_t* udp = data + ihl; const unsigned udpLength = WifiFrame::be16(udp + 4);
      const bool request = WifiFrame::be16(udp) == 68 && WifiFrame::be16(udp + 2) == 67;
      const bool reply = WifiFrame::be16(udp) == 67 && WifiFrame::be16(udp + 2) == 68;
      if ((request || reply) && udpLength >= 248 && udpLength <= total - ihl) {
        const uint8_t* boot = udp + 8; const size_t size = udpLength - 8;
        if (boot[1] == 1 && boot[2] == 6 && !memcmp(boot + 236, "\x63\x82\x53\x63", 4)) {
          char client[18]; WifiFrame::mac(boot + 28, client);
          if ((request && fromClient && !strcasecmp(client, claim.mac)) ||
              (reply && ds == 2 && info.station[0] && !strcasecmp(client, info.station))) {
            strlcpy(claim.mac, client, sizeof(claim.mac)); uint8_t message = 0; char name[65] = {}; bool valid = true;
            for (size_t at = 240; at < size;) {
              const uint8_t option = boot[at++]; if (option == 255) break; if (!option) continue;
              if (at >= size) { valid = false; break; }
              const unsigned length = boot[at++]; if (length > size - at) { valid = false; break; }
              if (option == 53 && length == 1) message = boot[at];
              if (option == 12 && length && length <= 64 && request) {
                for (unsigned i = 0; i < length; ++i) name[i] = boot[at+i] >= 32 && boot[at+i] < 127 ? char(boot[at+i]) : '.';
                name[length] = 0;
              }
              at += length;
            }
            if (valid) {
              if (name[0]) { strlcpy(claim.name, name, sizeof(claim.name)); strlcpy(claim.nameSource, "dhcp_hostname", sizeof(claim.nameSource)); }
              if (reply && boot[0] == 2 && message == 5) { ipv4(boot + 16, claim.ip); strlcpy(claim.ipSource, "dhcp_ack", sizeof(claim.ipSource)); }
            }
          }
        }
      }
    }
  } else return;
  if (!claim.mac[0] || (!claim.name[0] && !claim.ip[0])) return;
  for (uint8_t i = 0; i < state.contactCount; ++i) {
    auto& contact = state.contacts[i];
    if (!contact.isClient || strcasecmp(contact.address, claim.mac) || strcasecmp(contact.parentBssid, claim.bssid)) continue;
    load(state, contact);
    const bool changed = (claim.name[0] && strcmp(claim.name, contact.deviceName)) || (claim.ip[0] && strcmp(claim.ip, contact.ipAddress));
    if (!changed) return;
    if (!claim.name[0]) { strlcpy(claim.name, contact.deviceName, sizeof(claim.name)); strlcpy(claim.nameSource, contact.nameSource, sizeof(claim.nameSource)); }
    if (!claim.ip[0]) { strlcpy(claim.ip, contact.ipAddress, sizeof(claim.ip)); strlcpy(claim.ipSource, contact.ipSource, sizeof(claim.ipSource)); }
    if (state.gps.utcValid && millis() - state.gps.utcUpdatedMs <= 4000) claim.observedEpoch = state.gps.utcEpochSeconds;
    claim.crc = crc(claim); apply(contact, claim);
    if (!save(claim)) state.historyWriteFailed = true;
    return;
  }
}

bool next(const char* bssid, uint32_t& cursor, Record& record) {
  char path[48]; if (!directory(bssid, path)) return false;
  File root = SD.open(path, FILE_READ); if (!root || !root.isDirectory()) { if (root) root.close(); return false; }
  uint32_t position = 0; File file = root.openNextFile();
  while (file) {
    const uint32_t at = position++;
    if (at >= cursor && !file.isDirectory() && readFile(file, record) && !strcasecmp(record.bssid, bssid)) {
      cursor = position; file.close(); root.close(); return true;
    }
    file.close(); file = root.openNextFile();
  }
  root.close(); return false;
}
}  // namespace ClientFacts
