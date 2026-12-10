#include <M5Unified.h>
#include <SD.h>
#include <SPI.h>
#include "ColorReceiver.h"
#include "OrbitalArt.h"

constexpr uint32_t black=0x080d0b, panel=0x15211c, amber=0xffb000, green=0x86f79a, ivory=0xe8eee7;
uint8_t *frame;
ColorReceiver *rx;
int16_t pcm[2][512];
unsigned active=0;
bool listening=false;
int rendered=0;
char saved[40];

void label(int x,int y,int size,uint32_t color,const char *s) {
    auto &d=M5.Display;
    d.setTextSize(size); d.setTextColor(color); d.setCursor(x,y); d.print(s);
}
// Landscape Tab5 panel, 1280 x 720. Draw artwork before capture starts;
// the microphone loop only updates newly decoded lines and small meter regions.
constexpr int imageX=16, imageY=88, imageW=864, imageH=604, rail=904;
constexpr int listenY=610, listenW=344, listenH=72;
void sidebar(const char *state,const char *detail) {
    auto &d=M5.Display;
    d.fillRect(rail,88,360,612,panel);
    label(rail+16,108,2,amber,"RECEIVER");
    label(rail+16,145,4,ivory,state);
    label(rail+16,197,2,green,detail);
    d.drawFastHLine(rail+16,235,328,0x48645a);
    label(rail+16,254,2,ivory,"AUDIO LEVEL");
    d.drawRect(rail+16,284,328,28,0x48645a);
    label(rail+16,348,2,ivory,"IMAGE ROWS");
    d.drawRect(rail+16,410,328,14,0x48645a);
    label(rail+16,462,2,amber,"SUPPORTED MODES");
    label(rail+16,499,2,ivory,"Robot 36 / PD90 / PD120");
    if (!listening && rx) {
        d.fillRoundRect(rail+8,listenY,listenW,listenH,8,amber);
        label(rail+28,listenY+22,3,black,"Listen");
    }
}
void screen(const char *state,const char *detail,bool card=false) {
    auto &d=M5.Display;
    d.fillScreen(black);
    label(16,12,2,green,"ANUBIS DARKWATCH");
    label(16,38,4,ivory,"Darkwatch Postcards");
    label(rail,40,2,amber,"TAB5  /  SSTV");
    d.drawFastHLine(16,77,1248,amber);
    if (!card) d.drawJpg(orbitalJpeg,sizeof(orbitalJpeg),imageX,imageY);
    sidebar(state,detail);
}
void levelMeter(const int16_t *samples) {
    static uint32_t last=0;
    if (millis()-last<180) return;
    last=millis();
    int lo=samples[0],hi=lo;
    for (int i=1;i<512;++i) {
        if (samples[i]<lo) lo=samples[i];
        if (samples[i]>hi) hi=samples[i];
    }
    float db=20*log10f((hi-lo+1)/65536.0f);
    int bars=constrain(int((db+72)/3),0,24);
    for (int i=0;i<24;++i)
        M5.Display.fillRect(rail+20+i*13,289,10,18,i<bars?(i<19?green:amber):black);
}
bool writeBmp() {
    if (!SD.begin(42,SPI,25000000)) return false;
    for(int i=1;;++i) {
        if(i>99999) return false;
        snprintf(saved,sizeof(saved),"/RX%05d.BMP",i);
        if(!SD.exists(saved)) break;
    }
    const char *tmp="/postcard.tmp";
    if(SD.exists(tmp) && !SD.remove(tmp)) return false;
    File f=SD.open(tmp,FILE_WRITE);
    if(!f) return false;
    int w=rx->width(),h=rx->height();
    uint32_t bytes=3*w*h;
    uint8_t header[54]={'B','M'};
    auto put=[&](int at,uint32_t v){memcpy(header+at,&v,4);};
    put(2,54+bytes);put(10,54);put(14,40);put(18,w);put(22,h);
    header[26]=1;header[28]=24;put(34,bytes);
    bool ok=f.write(header,54)==54;
    static uint8_t row[640*3];
    for(int y=h-1;ok && y>=0;--y) {
        for(int x=0;x<w;++x) {
            const uint8_t *p=frame+3*(y*w+x);
            row[3*x]=p[2];row[3*x+1]=p[1];row[3*x+2]=p[0];
        }
        ok=f.write(row,w*3)==size_t(w*3);
    }
    f.close();
    return ok && SD.rename(tmp,saved);
}
void drawRows(int end) {
    if (end<=rendered) return;
    static uint16_t line[imageW];
    int w=rx->width(),h=rx->height();
    int dw=min(imageW,imageH*w/h),dh=dw*h/w;
    int left=imageX+(imageW-dw)/2,top=imageY+(imageH-dh)/2;
    for (;rendered<end;++rendered) {
        const uint8_t *source=frame+3*rendered*w;
        for (int x=0;x<dw;++x) {
            const uint8_t *p=source+3*(x*w/dw);
            line[x]=M5.Display.color565(p[0],p[1],p[2]);
        }
        for (int y=rendered*dh/h;y<(rendered+1)*dh/h;++y)
            M5.Display.pushImage(left,top+y,dw,1,line);
    }
    M5.Display.fillRect(rail+18,412,324*end/h,10,green);
    static int lastGroup=-1;
    if (end/8!=lastGroup || end==h) {
        lastGroup=end/8;
        char progress[32];
        snprintf(progress,sizeof(progress),"%d / %d",end,h);
        M5.Display.fillRect(rail+16,375,270,30,panel);
        label(rail+16,375,3,green,progress);
    }
}
void setup() {
    M5.begin();
    auto micCfg=M5.Mic.config();
    micCfg.dma_buf_count=24; // Buffer audio while the display refreshes.
    M5.Mic.config(micCfg);
    if(M5.Display.width()<M5.Display.height()) M5.Display.setRotation(1);
    SPI.begin(43,39,44,42);
    frame=(uint8_t*)ps_malloc(640*496*3);
    if(frame) rx=new ColorReceiver(frame);
    screen(rx?"Ready":"Memory error",rx?"Tap Listen to receive":"PSRAM unavailable");
}
void loop() {
    M5.update();
    if(!rx) {delay(10);return;}
    if(!listening) {
        auto t=M5.Touch.getDetail();
        if(!t.wasPressed() || t.x<rail+8 || t.x>=rail+8+listenW ||
           t.y<listenY || t.y>=listenY+listenH) {delay(4);return;}
        rx->reset();active=0;
        listening=true;
        screen("Starting","Opening microphone");
        if(!M5.Mic.begin() || !M5.Mic.record(pcm[0],512,16000)) {
            M5.Mic.end();listening=false;screen("Mic error","Tap Listen to retry");return;
        }
        sidebar("Listening","Play from the beginning");
    }
    if(!M5.Mic.record(pcm[1-active],512,16000)) {
        M5.Mic.end();listening=false;screen("Mic error","Tap Listen to retry");return;
    }
    while(M5.Mic.isRecording()>1) delay(1);
    levelMeter(pcm[active]);
    for(auto sample:pcm[active]) {
        auto ev=rx->push(sample);
        if(ev==ColorReceiver::Locked) {
            rendered=0;
            M5.Display.fillRect(imageX,imageY,imageW,imageH,black);
            sidebar(ColorReceiver::modeName(rx->vis()),"Receiving postcard");
        } else if(ev==ColorReceiver::Lost) {
            sidebar("Sync lost",ColorReceiver::modeName(rx->vis()));
            char rows[20];
            snprintf(rows,sizeof(rows),"%d / %d",rendered,rx->height());
            label(rail+16,375,3,green,rows);
            M5.Display.fillRect(rail+18,412,324*rendered/rx->height(),10,amber);
            label(rail+16,564,2,ivory,"Replay from the beginning");
            rendered=0;
        } else if(ev==ColorReceiver::Complete) {
            M5.Mic.end();listening=false;
            bool ok=writeBmp();
            screen(ColorReceiver::modeName(rx->vis()),ok?saved:"RAM only - SD save failed",true);
            rendered=0;drawRows(rx->height());break;
        }
    }
    if(listening && rx->receiving()) drawRows(rx->rows() & ~1);
    active=1-active;
}
