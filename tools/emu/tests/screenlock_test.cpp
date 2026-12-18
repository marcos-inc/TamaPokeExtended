// Only PWR wakes a dark screen, whichever way it went dark.
//
//   * turned off with PWR: a touch does nothing, PWR brings it back
//   * turned off by the screen timeout: the same, a touch does nothing
//
// Each "a touch does nothing" check is paired with one proving the same touch really
// does something with the screen on, and PWR really does wake it, so none of them can
// pass because touches or the button simply never arrive. A fresh harness, as CLAUDE.md
// asks: the state a long suite leaves behind is how guards end up refused for the wrong
// reason.
#include "Arduino.h"
#include "Arduino_GFX_Library.h"
#include "Preferences.h"
#include "pet.h"
#include <cstdio>
#include <cstring>
#include <chrono>
#include <thread>
uint32_t g_seed=1234; FakeSerial Serial; FakeESP ESP; FakeWire Wire;
volatile int g_touchX=0,g_touchY=0; volatile bool g_touchDown=false;
void FakeESP::restart(){exit(0);}
int FakeSerial::available(){return 0;}
String FakeSerial::readStringUntil(char){return String("");}
void setup(); void loop(); void render();
uint8_t uiCurrentScreen();
extern Pet pet;
extern const char *const SCREEN_NAME[];
extern bool screenOff;
extern uint8_t gScreenTimeout;
extern uint32_t lastInteract;
extern uint8_t dimStage;
extern bool g_emuPwr, g_emuUsb;

static int bad=0;
static void ck(bool ok,const char*w){printf("%s  %s\n",ok?"PASS":"FAIL",w); if(!ok)bad++;}

// handleTouch() self-gates to 50 Hz and PWR is polled every 250 ms, both off millis()
static void pump(int n){ for(int i=0;i<n;i++){ std::this_thread::sleep_for(std::chrono::milliseconds(30)); loop(); } }
static void tap(int x,int y){
  g_touchX=x; g_touchY=y; g_touchDown=true; emuFireInterrupt();
  pump(5);
  g_touchDown=false; emuFireInterrupt(); pump(3);
}
static void pressPwr(){ g_emuPwr=true; pump(12); }
// an empty bit of sky: a tap that is not on any button
static void tapSky(){ tap(233, 150); }

int main(){
  setup();
  for(int i=0;i<4;i++) render();
  if (pet.awaitingStarter()) pet.chooseStarter(4);
  if (pet.isEgg()) pet.dbgHatchAs(6,false);
  pet.ageMinutes = 60UL*40;
  while (pet.hasLearnOffer()) pet.declineLearn();
  g_emuUsb = false;          // on battery, where the timeout lives
  gScreenTimeout = 0;
  pump(5);
  ck(!screenOff && !strcmp(SCREEN_NAME[uiCurrentScreen()],"main"), "starts awake on the main screen");

  // touches do arrive: with the screen on, a dim screen is woken by one
  lastInteract = millis() - 100000;
  pump(3);
  ck(dimStage > 0, "left alone, the screen dims");
  tapSky();
  ck(dimStage == 0, "and a touch brightens a dim screen (touches reach the firmware)");

  // ---- PWR
  pressPwr();
  ck(screenOff, "PWR turns the screen off");
  tapSky(); tapSky();
  ck(screenOff, "a touch does NOT wake a screen turned off with PWR");
  pressPwr();
  ck(!screenOff, "PWR wakes it again");
  pump(5);

  // ---- the timeout
  gScreenTimeout = 1;                       // 10 s
  lastInteract = millis() - 20000;
  pump(3);
  ck(screenOff, "untouched on battery the timeout turns it off");
  gScreenTimeout = 0;                       // so it does not go off again under the test
  tapSky(); tapSky();
  ck(screenOff, "a touch does NOT wake a screen the timeout turned off either");
  pressPwr();
  ck(!screenOff, "PWR wakes it");
  pressPwr();
  ck(screenOff, "and the next press turns it off");
  pressPwr();
  ck(!screenOff, "and on again");

  printf(bad ? "\n%d FAILED\n" : "\nall passed\n", bad);
  return bad ? 1 : 0;
}
