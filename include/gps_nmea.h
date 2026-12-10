#pragma once
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "app_state.h"

namespace GpsNmea {
inline int hex(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  return -1;
}
inline bool coordinate(const char* value, const char* hemi, bool longitude, double& out) {
  if (!value[0] || !hemi[0] || hemi[1]) return false;
  if (longitude ? (hemi[0] != 'E' && hemi[0] != 'W') : (hemi[0] != 'N' && hemi[0] != 'S')) return false;
  char* end = nullptr;
  const double raw = strtod(value, &end);
  if (*end || !isfinite(raw) || raw < 0) return false;
  const double degrees = floor(raw / 100), minutes = raw - degrees * 100;
  const int limit = longitude ? 180 : 90;
  if (minutes >= 60 || degrees > limit || (degrees == limit && minutes != 0)) return false;
  out = (degrees + minutes / 60) * ((hemi[0] == 'S' || hemi[0] == 'W') ? -1 : 1);
  return true;
}
inline bool sixDigits(const char* s) {
  if (strlen(s) < 6) return false;
  for (int i = 0; i < 6; ++i) if (s[i] < '0' || s[i] > '9') return false;
  return true;
}
// RMC supplies both date and time. GGA-only time is not a dated UTC anchor.
inline bool utcAnchor(const char* time, const char* date, GpsState& gps, uint32_t now) {
  if (!sixDigits(time) || strlen(date) != 6 || !sixDigits(date)) return false;
  const int hour = (time[0]-'0')*10 + time[1]-'0';
  const int minute = (time[2]-'0')*10 + time[3]-'0';
  const int second = (time[4]-'0')*10 + time[5]-'0';
  const int day = (date[0]-'0')*10 + date[1]-'0';
  const int month = (date[2]-'0')*10 + date[3]-'0';
  const int year = 2000 + (date[4]-'0')*10 + date[5]-'0';
  if (hour > 23 || minute > 59 || second > 59 || month < 1 || month > 12 || day < 1) return false;
  const int monthDays[] = {31,28,31,30,31,30,31,31,30,31,30,31};
  if (day > monthDays[month-1] + (month == 2 && year % 4 == 0)) return false;
  uint16_t fraction = 0;
  if (time[6]) {
    if (time[6] != '.' || !time[7]) return false;
    unsigned scale = 100;
    for (const char* p = time + 7; *p; ++p) {
      if (*p < '0' || *p > '9') return false;
      if (scale) { fraction += (*p - '0') * scale; scale /= 10; }
    }
  }
  uint32_t days = 10957;  // 1970-01-01 through 2000-01-01
  for (int y = 2000; y < year; ++y) days += 365 + (y % 4 == 0);
  for (int m = 1; m < month; ++m) days += monthDays[m-1] + (m == 2 && year % 4 == 0);
  gps.utcEpochSeconds = (days + day - 1) * 86400UL + hour * 3600UL + minute * 60UL + second;
  gps.utcFractionMs = fraction; gps.utcUpdatedMs = now; gps.utcValid = true;
  return true;
}
inline bool parse(char* sentence, GpsState& gps, uint32_t now) {
  if (!sentence || sentence[0] != '$') return false;
  char* star = strchr(sentence, '*');
  if (!star || strlen(star) != 3 || hex(star[1]) < 0 || hex(star[2]) < 0) return false;
  uint8_t checksum = 0;
  for (char* p = sentence + 1; p < star; ++p) checksum ^= *p;
  if (checksum != (hex(star[1]) * 16 + hex(star[2]))) return false;
  *star = 0;
  char* f[24] = {sentence}; int count = 1;
  // Empty fields are positional in NMEA; strtok would shift them.
  for (char* p = sentence; *p; ++p) if (*p == ',') {
    *p = 0; if (count >= 24) return false; f[count++] = p + 1;
  }
  if (strlen(f[0]) != 6) return false;
  const bool gga = strcmp(f[0] + 3, "GGA") == 0;
  const bool rmc = strcmp(f[0] + 3, "RMC") == 0;
  if ((!gga && !rmc) || (gga && count < 10) || (rmc && count < 10)) return false;
  gps.receiverDetected = gps.receiverConfigured = true;
  gps.lastSentenceMs = now;
  if (sixDigits(f[1]) && atoi(f[1]) < 240000) snprintf(gps.utcTime, sizeof(gps.utcTime), "%.2s:%.2s:%.2s", f[1], f[1] + 2, f[1] + 4);
  if (rmc && sixDigits(f[9])) snprintf(gps.utcDate, sizeof(gps.utcDate), "20%.2s-%.2s-%.2s", f[9] + 4, f[9] + 2, f[9]);
  if (rmc) utcAnchor(f[1], f[9], gps, now);
  if (gga) {
    gps.satellites = static_cast<uint8_t>(fmin(99, fmax(0, atoi(f[7]))));
    gps.hdop = atof(f[8]);
  }
  double lat = 0, lon = 0;
  const bool valid = (gga ? atoi(f[6]) > 0 : strcmp(f[2], "A") == 0) &&
      coordinate(f[gga ? 2 : 3], f[gga ? 3 : 4], false, lat) &&
      coordinate(f[gga ? 4 : 5], f[gga ? 5 : 6], true, lon);
  gps.hasFix = valid;
  if (valid) {
    gps.latitude = lat; gps.longitude = lon; gps.lastFixMs = now;
    if (gga) gps.altitudeMeters = atof(f[9]);
    else { gps.speedKmh = atof(f[7]) * 1.852f; gps.courseDegrees = atof(f[8]); }
  } else { gps.speedKmh = 0; }
  return true;
}
}  // namespace GpsNmea
