// Settings > Motion: the tilt games' saved level and sensitivity.
//
// What is pinned here, each against the GAMES rather than the setting alone:
//   * with no saved level a tilt game is level as the ball sat when it began, in
//     Brick Bash and Marble Roll too (both used to read the raw sample, so a ball
//     resting on a slightly tilted stand rolled the marble by itself)
//   * a saved level replaces that, and the same resting tilt then DOES steer, so
//     the auto check cannot pass by the tilt being dead
//   * HIGH steers further than LOW over the same time
//   * SET LEVEL refuses a ball held on its edge or at an angle, and with no sample
//   * it survives New game and WIPE; AUTO and LEVEL RESET undo it
//   * SWAP XY / MIRROR X / MIRROR Y each toggle from their own pill, are saved, and steer
//     the GAMES: a ball tilted only on the sensor's y moves nothing until SWAP is on, and
//     MIRROR X turns the paddle round. A saved level stays valid across a change.
#include "Arduino.h"
#include "Arduino_GFX_Library.h"
#include "Preferences.h"
#include "pet.h"
#include "i18n.h"
#include <cstdio>
#include <cmath>
#include <chrono>
#include <thread>
uint32_t g_seed=0x7117; FakeSerial Serial; FakeESP ESP; FakeWire Wire;
volatile int g_touchX=0,g_touchY=0; volatile bool g_touchDown=false;
void FakeESP::restart(){}
static String serialLine; static bool serialHas=false;
int FakeSerial::available(){return serialHas?1:0;}
String FakeSerial::readStringUntil(char){serialHas=false; return serialLine;}
void setup(); void loop(); void render();
void wipeGame(bool); void motionLoad(); void startFunPackGame(uint8_t g);
extern Pet pet;
extern Arduino_Canvas *gfx;
extern bool clockOpen, gAccFresh, gLevelSet, fpOpen, brkServing;
extern uint8_t settingsPage, dimStage, gTiltSens, motionResult, gTiltOrient;
extern uint32_t fpOverUntil;
extern float gAccX, gAccY, gAccZ, gLevelX, gLevelY, brkPad, rllX, rllY, rllVX, rllVY, rllHX[4], rllHY[4];

static int bad=0;
static void ck(bool ok,const char*w){printf("%s  %s\n",ok?"PASS":"FAIL",w); if(!ok)bad++;}
#define SET_MOTION 12
#define SET_X (233 - 152 + 90)
#define AUTO_X (233 + 36 + 58)
#define BTN_Y (218 + 20)
#define SENS_Y (262 + 13)
#define ORI_Y (293 + 13)
#define ORI_W 114
#define ORI_X(i) (233 - (3 * ORI_W + 2 * 6) / 2 + (i) * (ORI_W + 6) + ORI_W / 2)

static void pump(int n){ for(int i=0;i<n;i++){ std::this_thread::sleep_for(std::chrono::milliseconds(30)); loop(); } }
static void tap(int x,int y){ dimStage=0; g_touchX=x; g_touchY=y; g_touchDown=true; emuFireInterrupt(); pump(2); g_touchDown=false; emuFireInterrupt(); pump(3); }
static void openPage(){ dimStage=0; clockOpen=true; settingsPage=SET_MOTION; pump(2); }
static void serial(const char *l){ serialLine=String(l); serialHas=true; pump(1); }
static void readyPet(){
  if (pet.awaitingStarter()) pet.chooseStarter(4);
  pet.dbgHatchAs(1,false); pet.ceremony=CER_NONE; pet.sleeping=false;
  pet.fullness=pet.joy=pet.energy=pet.hygiene=80; pet.sickness=SICK_NONE; pet.poops=0;
  while (pet.hasLearnOffer()) pet.declineLearn();
}
static void lie(float x,float y,float z){ gAccX=x; gAccY=y; gAccZ=z; gAccFresh=true; }
static void endGame(){ fpOpen=false; fpOverUntil=0; clockOpen=false; pump(1); }
// how far Brick Bash's paddle travels in ~0.4 s with the ball resting at x tilt
static float paddleDrift(float x, float y=0){
  readyPet(); clockOpen=false; lie(x,y,0.97f);
  startFunPackGame(MINI_BRICK);
  float p0=brkPad; pump(14); float d=brkPad-p0; endGame(); return d;
}
// Marble Roll's speed after ~0.2 s, holes moved out of the way
static float marbleSpeed(float x){
  readyPet(); clockOpen=false; lie(x,0.1f,0.97f);
  startFunPackGame(MINI_ROLL);
  for(int i=0;i<4;i++){ rllHX[i]=-999; rllHY[i]=-999; }
  rllX=233; rllY=233; rllVX=rllVY=0; pump(7);
  float v=sqrtf(rllVX*rllVX+rllVY*rllVY); endGame(); return v;
}

int main(){
  setup();
  for(int i=0;i<4;i++) render();
  readyPet(); pet.saveNow();
  setLang(LANG_EN);

  openPage();
  gfx->frameReady=false; render();
  ck(gfx->frameReady, "the Motion page flushes");
  ck(!gLevelSet && gTiltSens==1, "a fresh device levels each game as it starts, at normal sensitivity");

  // auto level: a ball resting at a tilt stays still in both games that used to read raw
  ck(fabsf(paddleDrift(0.2f)) < 1, "auto: Brick Bash's paddle stays put on a ball resting at a tilt");
  ck(marbleSpeed(0.2f) < 1e-4f, "auto: Marble Roll's marble stays put too");

  // a saved flat level: the same resting tilt now steers
  openPage(); lie(0.01f,-0.02f,0.99f);
  tap(SET_X, BTN_Y);
  ck(gLevelSet && motionResult==1 && fabsf(gLevelX-0.01f)<1e-4f, "SET LEVEL on a flat ball saves it");
  const float drift=paddleDrift(0.2f), speed=marbleSpeed(0.2f);
  ck(fabsf(drift) > 20, "saved: the same tilt moves the paddle");
  ck(speed > 1e-4f, "saved: and rolls the marble");
  ck(drift < 0, "and the paddle goes the way the maze rolls (tilt right, it moves left on this axis)");

  // sensitivity
  openPage(); tap(233, SENS_Y); ck(gTiltSens==2, "the TILT pill steps NORMAL -> HIGH");
  const float hi=fabsf(paddleDrift(0.08f));
  openPage(); tap(233, SENS_Y); ck(gTiltSens==0, "and HIGH -> LOW");
  const float lo=fabsf(paddleDrift(0.08f));
  printf("      paddle drift: high %.1f, low %.1f\n", hi, lo);
  ck(hi > lo * 2 && lo > 1, "HIGH steers more than twice as far as LOW, and LOW still steers");
  openPage(); tap(233, SENS_Y); ck(gTiltSens==1, "and back to NORMAL");

  // orientation: the board Mike has reads its tilt on the other axis
  ck(gTiltOrient==0, "a fresh device has no orientation flags");
  ck(fabsf(paddleDrift(0, 0.2f)) < 1, "no flags: a tilt on the sensor's y does not move the paddle (an x game)");
  openPage(); tap(ORI_X(0), ORI_Y);
  ck(gTiltOrient==1, "the SWAP XY pill turns swap on, and only swap");
  const float swapped=paddleDrift(0, 0.2f);
  ck(swapped < -20, "SWAP: the same y tilt now steers the paddle, the way x used to");
  ck(fabsf(paddleDrift(0.2f, 0)) < 1, "and the sensor's x no longer does");
  openPage(); tap(ORI_X(1), ORI_Y);
  ck(gTiltOrient==3, "MIRROR X adds to swap");
  ck(paddleDrift(0, 0.2f) > 20, "MIRROR X turns the paddle round");
  openPage(); tap(ORI_X(2), ORI_Y);
  ck(gTiltOrient==7, "MIRROR Y adds too");
  gTiltOrient=0; motionLoad();
  ck(gTiltOrient==7, "all three are saved");
  ck(gLevelSet && fabsf(gLevelX-0.01f)<1e-4f, "and changing them kept the saved level");
  openPage(); tap(ORI_X(2)-ORI_W/2-5, ORI_Y);   // the gap between MIRROR X and MIRROR Y, 1 px from X
  ck(gTiltOrient==5, "a tap in a gap goes to the nearer pill");
  tap(ORI_X(1), ORI_Y); ck(gTiltOrient==7, "(MIRROR X on again)");
  tap(ORI_X(2), ORI_Y); tap(ORI_X(0), ORI_Y); tap(ORI_X(1), ORI_Y);
  ck(gTiltOrient==0, "and each pill turns its own flag back off");
  ck(gTiltSens==1, "(no orientation tap stepped the tilt pill)");
  openPage(); gfx->frameReady=false; render(); ck(gfx->frameReady, "the page still flushes with the new row");

  // refusals: on its edge, at an angle, no sample yet -- the saved level stays
  const float keepX=gLevelX;
  openPage(); lie(0.9f,0.1f,0.3f); tap(SET_X, BTN_Y);
  ck(motionResult==2 && gLevelX==keepX, "SET LEVEL refuses a ball held on its edge");
  lie(0.1f,0.1f,0.3f); tap(SET_X, BTN_Y);   // x and y look flat but it is mid shake or drop
  ck(motionResult==2 && gLevelX==keepX, "and a sample taken mid shake, where only z gives it away");
  lie(0.5f,0.0f,0.85f); tap(SET_X, BTN_Y);
  ck(motionResult==2 && gLevelX==keepX, "and one held at an angle");
  gAccFresh=false; tap(SET_X, BTN_Y);
  ck(motionResult==2 && gLevelX==keepX && gLevelSet, "and one with no sample yet");
  gAccFresh=true;

  // it belongs to the device
  wipeGame(true); gLevelSet=false; gTiltSens=1; motionLoad();
  ck(gLevelSet && gLevelX==keepX, "the saved level survives New game");
  serial("WIPE"); gLevelSet=false; motionLoad();
  ck(gLevelSet, "and the serial WIPE");
  readyPet();

  openPage(); tap(AUTO_X, BTN_Y);
  ck(!gLevelSet, "AUTO goes back to levelling as each game starts");
  motionLoad(); ck(!gLevelSet, "and saves that");
  openPage(); lie(0,0,1); tap(SET_X, BTN_Y); tap(233, SENS_Y); tap(ORI_X(0), ORI_Y);
  ck(gLevelSet && gTiltSens==2 && gTiltOrient==1, "(set again)");
  serial("LEVEL RESET"); motionLoad();
  ck(!gLevelSet && gTiltSens==1 && gTiltOrient==0, "LEVEL RESET on the console clears all three");

  printf("\n%s (%d failed)\n", bad?"FAILED":"ALL PASSED", bad);
  return bad?1:0;
}
