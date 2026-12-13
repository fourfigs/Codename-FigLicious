#include <Arduino.h>
#include <SPI.h>
#include <cassert>
#include <cstring>
#include <cstdio>
#define private public
#include "ui.h"
#undef private
#include "gps_nmea.h"

static void sentence(const char* payload, GpsState& gps, bool expected=true) {
  uint8_t checksum=0; for (const char* p=payload;*p;++p) checksum^=*p;
  char line[160]; snprintf(line,sizeof(line),"$%s*%02X",payload,checksum);
  assert(GpsNmea::parse(line,gps,hostMillis)==expected);
}
static void gpsTests() {
  GpsState gps;
  sentence("GPGGA,123519,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,",gps);
  assert(gps.hasFix && gps.satellites==8 && fabs(gps.latitude-48.1173)<0.00001);
  assert(fabs(gps.longitude-11.5166667)<0.00001 && fabs(gps.altitudeMeters-545.4)<0.01);
  sentence("GPRMC,123520,A,4807.038,N,01131.000,E,22.4,84.4,161126,,,A",gps);
  assert(gps.hasFix && strcmp(gps.utcDate,"2026-11-16")==0 && strcmp(gps.utcTime,"12:35:20")==0);
  // Missing fields in a no-fix sentence must retain their positions.
  sentence("GNGGA,123521,,,,,0,03,9.9,,,,,,",gps);
  assert(!gps.hasFix && gps.satellites==3 && fabs(gps.hdop-9.9)<0.01);
  sentence("GNRMC,123522,V,,,,,,,161126,,,N",gps); assert(!gps.hasFix);
  sentence("GPRMC,123523,A,4807.038,S,01131.000,W,0,0,161126,,,A",gps);
  assert(gps.hasFix && gps.latitude<0 && gps.longitude<0);
  sentence("GPRMC,123524,A,9999.999,N,01131.000,E,0,0,161126,,,A",gps); assert(!gps.hasFix);
  char bad[]="$GPRMC,123525,A,4807.038,N,01131.000,E,0,0,161126,,,A*00";
  const auto before=gps.lastSentenceMs; ++hostMillis;
  assert(!GpsNmea::parse(bad,gps,hostMillis) && gps.lastSentenceMs==before);
  char shortLine[]="$GPRMC*"; assert(!GpsNmea::parse(shortLine,gps,hostMillis));
  puts("GPS: checksums, empty fields, no fix, UTC, hemispheres, bounds passed");
}
#if defined(FIGLICIOUS_CYD28)
#if defined(FIGLICIOUS_CYD28_2USB)
#include "xpt2046_bitbang.h"
#endif
int main() {
  gpsTests();
  SPIClass spi; BoardPins pins; WardriverUI ui; AppState app;
  spi.dcPin = pins.tftDc;
#if defined(FIGLICIOUS_CYD28_2USB)
  spi.displayId = 0;
  const uint16_t sample = 0x5ab << 3;
  for (int i=0; i<16; ++i) hostReadBits[i] = (sample >> (15-i)) & 1;
  hostReadIndex = 0;
  assert(readXpt2046(pins.touchCs,pins.touchSck,pins.touchMosi,pins.touchMiso,0xd0)==0x5ab);
  assert(hostReadIndex==16 && hostPins[pins.touchCs]==HIGH && hostPins[pins.touchSck]==LOW);
#else
  spi.displayId = 0x9341;
#endif
  assert(ui.begin(spi, pins));
  assert(hostPins[pins.tftBacklight] == HIGH);
  const size_t initialWrites = spi.writes;
  assert(ui.draw(app, true));
  assert(spi.writes - initialWrites == 320 * 240);
  assert(spi.y1 == 239 && spi.x1 == 319);
  app.labAcknowledged = true;
  assert(ui.draw(app, true));
  assert(spi.writes - initialWrites == 2 * 320 * 240);
  // The SD label must retain every pixel of its 5x7 glyph after scaling.
  constexpr uint16_t foreground = ((245 & 0xf8) << 8) | ((233 & 0xfc) << 3) | (255 >> 3);
  constexpr uint16_t background = ((18 & 0xf8) << 8) | ((10 & 0xfc) << 3) | (32 >> 3);
  const char* s = ui.glyph('S');
  for (int y = 0; y < 7; ++y)
    for (int x = 0; x < 5; ++x)
      assert(spi.pixels[(7 + y) * 480 + 202 + x] ==
             ((static_cast<uint8_t>(s[x]) & (1U << y)) ? foreground : background));
  app.scanningEnabled = true;
  app.contactCount = kMaxContacts;
  for (uint8_t i = 0; i < app.contactCount; ++i) {
    auto& contact = app.contacts[i];
    snprintf(contact.address, sizeof(contact.address), "02:00:00:00:00:%02X", i);
    snprintf(contact.name, sizeof(contact.name), "TEST %u", i);
    contact.rssiDbm = -30 - i / 2;
    contact.lastSeenMs = hostMillis;
  }
  const size_t before = spi.writes;
  assert(ui.draw(app, true) && spi.writes - before == 320 * 240);
  assert(ui.sortedCount_ == kMaxContacts);
  assert(ui.radarPoints_[0].x != 0 && ui.radarPoints_[99].y != 0);
  const char* t = ui.glyph('T');
  constexpr uint16_t panel = ((28 & 0xf8) << 8) | ((17 & 0xfc) << 3) | (46 >> 3);
  for (int py = 78; py < 88; ++py) for (int px = 146; px < 152; ++px) {
    const int glyphX = (px * 480 / 320 - 218) / 2;
    const int glyphY = (py * 320 / 240 - 104) / 2;
    assert(spi.pixels[py * 480 + px] ==
           ((static_cast<uint8_t>(t[glyphX]) & (1U << glyphY)) ? foreground : panel));
  }
  puts("CYD UI: native glyphs, strip bounds, and full radar cache passed");
}
#else
int main() {
  gpsTests();
  SPIClass spi; BoardPins pins; WardriverUI ui; AppState app;
  for (const uint16_t id : {0x0000, 0xffff, 0x9488}) {
    spi.displayId=id;
    assert(!ui.begin(spi,pins) && !ui.displayDetected());
    const size_t before=spi.writes;
    ui.drawLoading(app,0);
    assert(!ui.draw(app,true) && spi.writes==before);
  }
  spi.displayId=0x7796;
  assert(ui.begin(spi,pins));
  assert(ui.displayDetected());
  ui.drawLoading(app,2); spi.save("docs/ui/loading.ppm");
  ui.draw(app,true); spi.save("docs/ui/first-run.ppm");
  assert(ui.handleTouch(140,260,0,app)==UiAction::None);
  assert(ui.handleTouch(30,180,0,app)==UiAction::ToggleLabCheck);
  app.labCheckboxChecked=true;
  assert(ui.handleTouch(140,260,0,app)==UiAction::ConfirmLabUse);
  app.labAcknowledged=true; app.touchCalibrated=true;
  const size_t before=spi.writes; ui.draw(app,true);
  assert(spi.writes-before==480*320); spi.save("docs/ui/main-empty.ppm");
  assert(ui.handleTouch(20,299,0,app)==UiAction::ToggleScanning);
  assert(ui.handleTouch(0,299,0,app)==UiAction::None);
  assert(ui.handleTouch(480,299,0,app)==UiAction::None);
  // Synthetic observations exist only in this host fixture, never in firmware.
  app.scanningEnabled=true; app.wifiReady=true; app.sdAvailable=true; app.bleAvailable=true;
  app.gps.hasFix=app.gps.receiverDetected=app.gps.receiverConfigured=true;
  app.gps.latitude=37.7749; app.gps.longitude=-122.4194; app.gps.satellites=9;
  app.gps.hdop=0.9; app.gps.speedKmh=24.3; app.gps.altitudeMeters=15;
  strcpy(app.gps.utcDate,"2026-11-16"); strcpy(app.gps.utcTime,"19:42:08");
  strcpy(app.logPath,"/run-00001.csv"); app.contactCount=14; app.observations=248; app.scanCount=12;
  for (uint8_t i=0;i<app.contactCount;++i) {
    auto& c=app.contacts[i];
    snprintf(c.name,sizeof(c.name),i%2 ? "BLE BEACON %02u" : "FIELD WIFI %02u",i);
    snprintf(c.address,sizeof(c.address),"02:00:00:00:00:%02X",i);
    c.protocol=i%2 ? ContactProtocol::Ble : ContactProtocol::Wifi;
    c.rssiDbm=-40-i*3; c.bestRssiDbm=c.rssiDbm+2; c.channel=i%2 ? 0 : 6;
    c.security=WifiSecurity::Wpa2; c.lastSeenMs=hostMillis; c.sightings=6+i;
  }
  ui.drawLoading(app,4); spi.save("docs/ui/loading-ready.ppm");
  ui.draw(app,true); spi.save("docs/ui/main-active.ppm");
  uint8_t ids[kMaxContacts]; assert(ui.sortedContacts(app,ids)==14 && ids[0]==0);
  ui.handleTouch(200,299,0,app); assert(ui.sortedContacts(app,ids)==7 && ids[0]==0);
  ui.handleTouch(200,299,0,app); assert(ui.sortedContacts(app,ids)==7 && ids[0]==1);
  ui.handleTouch(200,299,0,app); assert(ui.sortedContacts(app,ids)==0); // Clients
  ui.handleTouch(200,299,0,app); assert(ui.sortedContacts(app,ids)==0); // Review
  ui.handleTouch(200,299,0,app); assert(ui.sortedContacts(app,ids)==14); // All
  ui.handleTouch(350,299,0,app); ui.handleTouch(350,299,0,app);
  assert(ui.sortedContacts(app,ids)==14 && ids[0]==13);
  ui.selectContact(app.contacts[0], false);
  ContactObservation target; char scope[18];
  assert(ui.selectedWifiTarget(app, target, scope) && !strcmp(scope,"00:00:00:00:00:00"));
  strcpy(app.labStations[0].bssid, target.address); strcpy(app.labStations[0].address,"02:11:22:33:44:55"); app.labStationCount=1;
  ui.cycleReconnectScope(app, target); assert(ui.selectedWifiTarget(app, target, scope) && !strcmp(scope,"FF:FF:FF:FF:FF:FF"));
  ui.cycleReconnectScope(app, target); assert(ui.selectedWifiTarget(app, target, scope) && !strcmp(scope,"02:11:22:33:44:55"));
  ui.cycleReconnectScope(app, target); assert(ui.selectedWifiTarget(app, target, scope) && !strcmp(scope,"00:00:00:00:00:00"));
  ui.detail_=false;
  ui.handleTouch(450,254,0,app); assert(ui.contactPage_==1);
  ui.handleTouch(240,120,700,app); assert(ui.detail_ && ui.foxhunting_);
  const auto* selected=ui.selectedContact(app); assert(selected && strcmp(selected->address,app.contacts[10].address)==0);
  std::swap(app.contacts[10],app.contacts[0]); assert(ui.selectedContact(app)==&app.contacts[0]);
  ui.draw(app,true); spi.save("docs/ui/contact-locate.ppm");
  ui.handleTouch(30,95,0,app); assert(!ui.detail_);
  for (int tab=1;tab<6;++tab) {
    ui.handleTouch(tab*80+20,55,0,app); ui.draw(app,true);
    char path[80]; snprintf(path,sizeof(path),"docs/ui/tab-%d.ppm",tab); spi.save(path);
  }
  assert(ui.handleTouch(30,120,0,app)==UiAction::TogglePrivacyNomap);
  assert(ui.handleTouch(30,165,0,app)==UiAction::ExportCsv);
  app.honorNomap=false; ui.draw(app,true);
  app.sdAvailable=false; ui.handleTouch(340,55,0,app); ui.draw(app,true); spi.save("docs/ui/sd-missing.ppm");
  assert(ui.handleTouch(400,95,0,app)==UiAction::RetryStorage);
  ui.handleTouch(180,55,0,app); app.gps.hasFix=false; app.gps.receiverDetected=false;
  ui.draw(app,true); spi.save("docs/ui/gps-missing.ppm");
  ui.drawCalibrationTarget(0,4,28,28); spi.save("docs/ui/calibration.ppm");
  ui.drawCalibrationError();
  // Maximum cache, long labels and stale records exercise all render bounds.
  app.contactCount=kMaxContacts;
  for (auto& c:app.contacts) { memset(c.name,'Z',32); c.name[32]=0; c.lastSeenMs=0; }
  for (int tab=0;tab<6;++tab) { ui.handleTouch(tab*80+20,55,0,app); ui.draw(app,true); }
  puts("UI: loading, strip bounds, gate, controls, paging, sorting, identity, all screens passed");
}
#endif
