#include <cassert>
#include <cstdio>

#include "button_input.h"
#include "piezo_feedback.h"
#include "little_pig_ui.h"
#include "active_probe_timing.h"

static void buttonTests() {
  ButtonInput b; b.reset(false, 0);
  assert(b.update(true,10)==ButtonEvent::None); assert(b.update(true,40)==ButtonEvent::None);
  assert(b.update(false,100)==ButtonEvent::None); assert(b.update(false,130)==ButtonEvent::None);
  assert(b.update(false,451)==ButtonEvent::ShortPress);

  b.reset(false,900); b.update(true,1000); b.update(true,1030); b.update(false,1100); b.update(false,1130);
  b.update(true,1200); b.update(true,1230); b.update(false,1270);
  assert(b.update(false,1300)==ButtonEvent::DoublePress);

  b.reset(false,1900); b.update(true,2000); b.update(true,2030);
  assert(b.update(true,3030)==ButtonEvent::None); b.update(false,3300);
  assert(b.update(false,3330)==ButtonEvent::LongPress);

  b.reset(false,3900); b.update(true,4000); b.update(true,4030);
  assert(b.update(true,7030)==ButtonEvent::SettingsHold);
  b.update(false,7100); assert(b.update(false,7130)==ButtonEvent::None);
  puts("Button: debounce, short, double, long and three-second settings hold passed");
}

static void configurationAndUiTests() {
  BoardPins pins;
  assert(pins.oledSda==1 && pins.oledScl==0 && pins.sdCs==23 && pins.buzzer==24);
  assert(pins.button==11 && pins.gpsRx==12 && pins.spiSck==8 && pins.spiMiso==9 && pins.spiMosi==10);
  assert(pins.tftCs==-1 && pins.tftDc==-1 && pins.touchCs==-1);

  TwoWire wire; LittlePigUI ui; AppState state;
  assert(ui.begin(wire,pins)); assert(wire.sdaPin==1 && wire.sclPin==0 && wire.hz==100000 && wire.lastAddress==0x3c);
  assert(ui.page()==LittlePigUI::Page::Pigotchi); ui.nextPage(); assert(ui.page()==LittlePigUI::Page::Wifi24);
  for (int i=0;i<5;++i) ui.nextPage(); assert(ui.page()==LittlePigUI::Page::Pigotchi);
  ui.openSettings(); assert(ui.page()==LittlePigUI::Page::Settings); ui.nextPage(); assert(ui.page()==LittlePigUI::Page::Pigotchi);
  assert(ui.draw(state,true)); const auto writes=wire.writes;
  state.labAcknowledged=true; state.sdAvailable=false; state.gps.receiverDetected=false;
  assert(ui.draw(state,true) && wire.writes>writes);

  TwoWire missing; missing.endStatus=4; LittlePigUI absent; const uint32_t before=hostMillis;
  assert(!absent.begin(missing,pins)); assert(!absent.displayDetected() && !absent.draw(state,true));
  assert(hostMillis-before<=30);
  puts("Little Pig: fixed pins, OLED navigation and bounded missing-display handling passed");
}

static void piezoTests() {
  PiezoFeedback piezo; PiezoTone tone;
  piezo.cue(1); assert(piezo.next(tone) && tone.frequency>0 && tone.durationMs>0);
  piezo.setMuted(true); piezo.cue(1); assert(!piezo.next(tone));
  piezo.setEnabled(false); piezo.setMuted(false); assert(!piezo.enabled() && !piezo.muted());
  piezo.cue(1); assert(!piezo.next(tone));
  piezo.setEnabled(true); piezo.cue(0); assert(piezo.next(tone));
  puts("Piezo: nonblocking cues, independent enable and mute settings passed");
}

static void activeProbeTimingTests() {
  ActiveProbeTiming probe; probe.begin(false,1000);
  assert(probe.attemptDue(1000)); probe.attempted(1000); assert(!probe.attemptDue(4999));
  assert(probe.attemptDue(5000)); probe.attempted(5000); assert(!probe.attemptDue(9000));
  assert(!probe.expired(10999) && probe.expired(11000));
  probe.begin(true,20000); for (int i=0;i<3;++i) { assert(probe.attemptDue(20000+i*4000)); probe.attempted(20000+i*4000); }
  assert(!probe.attemptDue(40000) && probe.expired(36000));
  puts("Active probes: bounded PMKID and handshake attempt timing passed");
}

int main() { buttonTests(); configurationAndUiTests(); piezoTests(); activeProbeTimingTests(); }
