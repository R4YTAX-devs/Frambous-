#include "raylib.h"
#include "rlgl.h"
#include <cmath>
#include <vector>
#include <algorithm>

struct Fram { int type, col, row; float cd, energy, anim; };
struct Zed  { int col; float y, hp, max, slow, hit; };
struct Fx   { int type; Vector2 a, b; float t; };
static const char* NAME[4] = {"Firewall","Voltail","Chocos","Relentless"};
static const int COST[4]  = {100,200,75,125};
static const Color BASE[4] = {{240,105,45,255},{60,90,190,255},{150,92,55,255},{75,170,80,255}};
static const Color INK = {28,24,40,255}, CREAM = {255,232,196,255}, CYAN = {95,230,250,255};
static std::vector<Fram> fs;
static std::vector<Zed> zs;
static std::vector<Fx> fx;
static Sound sPop, sBlub, sZap, sBoom;
static Font font;
static float H, TH, spawnT, sapT, cine = -1, shake;
static int hearts, kills, sap, pick = -1, screen, star = -1;

static float colX(float c){ return 200 + c*160; }
static float rowY(float r){ return 230 + TH*(r+0.5f); }

static Sound tone(float f0, float f1, float dur, float vol){
    int n = (int)(44100*dur);
    short* d = (short*)MemAlloc(n*sizeof(short));
    float ph = 0;
    for(int i=0;i<n;i++){
        float k = (float)i/n;
        ph += 2*PI*(f0+(f1-f0)*k*k)/44100;
        d[i] = (short)(sinf(ph)*fminf(1,i/300.0f)*(1-k)*(1-k)*vol*32000);
    }
    Wave w = {(unsigned)n, 44100, 16, 1, d};
    Sound s = LoadSoundFromWave(w);
    UnloadWave(w);
    return s;
}
static void text(const char* s, float x, float y, float size, Color c){
    float w = MeasureTextEx(font,s,size,1).x;
    DrawTextEx(font,s,{x-w/2+3,y+3},size,1,INK);
    DrawTextEx(font,s,{x-w/2,y},size,1,c);
}
// Shaded, outlined body part: outline, shadow tone, lit tone, highlight
static void ball(float x, float y, float rx, float ry, Color c){
    DrawEllipse(x,y,rx+4,ry+4,INK);
    DrawEllipse(x,y,rx,ry,ColorBrightness(c,-0.3f));
    DrawEllipse(x-rx*0.1f,y-ry*0.13f,rx*0.85f,ry*0.83f,c);
    DrawEllipse(x-rx*0.35f,y-ry*0.45f,rx*0.3f,ry*0.22f,ColorBrightness(c,0.3f));
}
static void limb(Vector2 a, Vector2 b, float r, Color c){
    DrawLineEx(a,b,r*2+8,INK); DrawCircleV(a,r+4,INK); DrawCircleV(b,r+4,INK);
    DrawLineEx(a,b,r*2,c); DrawCircleV(a,r,c); DrawCircleV(b,r,c);
}
static void tri(Vector2 a, Vector2 b, Vector2 c, Color col){
    DrawTriangle(a,b,c,col); DrawTriangle(a,c,b,col);
    DrawLineEx(a,b,4,INK); DrawLineEx(b,c,4,INK); DrawLineEx(c,a,4,INK);
}

static void drawFram(int t, float x, float y, float s, float anim, bool glow){
    float tm = GetTime()*3 + t*1.7f, br = sinf(tm)*2.5f, sw = sinf(tm*0.8f)*7;
    Color c = BASE[t], dk = ColorBrightness(c,-0.2f);
    DrawEllipse(x,y+48*s,46*s,12*s,Fade(BLACK,0.3f));
    rlPushMatrix();
    rlTranslatef(x, y - anim*12, 0);
    rlScalef(s,s,1);
    // tail
    if(t==0){ limb({18,22},{44,12},9,c); ball(52+sw*0.4f,0,13,19,{255,170,40,255}); ball(52+sw*0.6f,-12,6,11,{255,230,90,255}); }
    if(t==1){ tri({16,24},{58,8+sw},{34,2},CYAN); tri({34,2},{54,6+sw},{52,-32+sw},CYAN); }
    if(t==3){ limb({18,26},{46,28+sw*0.5f},7,c); tri({42,28},{68,6+sw},{62,36},{150,220,90,255}); }
    // legs and feet
    for(int k=-1;k<=1;k+=2){
        limb({k*13.0f,22},{k*17.0f,40},8,dk);
        ball(k*21.0f,44,13,8,c);
    }
    ball(0,14+br*0.5f,25,27,c);
    ball(0,19+br*0.5f,15,18,CREAM);
    // arms
    for(int k=-1;k<=1;k+=2){
        Vector2 hand = {k*(36.0f+anim*6), 24 - anim*30 + br};
        limb({k*20.0f,4},hand,7,c);
        ball(hand.x,hand.y,8,8,t==3?CREAM:dk);
    }
    float hy = -26 + br;
    // ears, horns
    for(int k=-1;k<=1;k+=2){
        if(t==0) tri({k*10.0f,hy-22},{k*34.0f,hy-48},{k*30.0f,hy-8},{255,205,70,255});
        if(t==1) tri({k*8.0f,hy-22},{k*36.0f,hy-52},{k*30.0f,hy-6},c);
        if(t==2){ ball(k*25.0f,hy-22,12,12,c); ball(k*25.0f,hy-22,5,5,{255,170,160,255}); }
        if(t==3) tri({k*4.0f,hy-24},{k*30.0f,hy-52+sw},{k*22.0f,hy-14},{150,220,90,255});
    }
    ball(0,hy,32,28,c);
    ball(0,hy+11,18,12,CREAM);
    if(t==1) tri({-8,hy-26},{8,hy-46},{3,hy-27},CYAN);
    if(t==2){ ball(0,hy-24,20,9,{255,245,235,255}); ball(0,hy-35,7,7,{230,55,80,255}); }
    for(int k=-1;k<=1;k+=2){
        float ex = k*14.0f, ey = hy-4;
        if(glow){ DrawCircleGradient(ex,ey,24,CYAN,Fade(CYAN,0)); DrawEllipse(ex,ey,9,5,WHITE); }
        else if(fmodf(tm,11)<0.25f) DrawLineEx({ex-7,ey},{ex+7,ey},4,INK);
        else { DrawEllipse(ex,ey,7,9,INK); DrawEllipse(ex,ey+3,5,4,ColorBrightness(c,0.2f)); DrawCircle(ex+2,ey-3,3,WHITE); }
        DrawLineEx({ex-k*8.0f,ey-9},{ex+k*7.0f,ey-14},3,INK);
    }
    DrawEllipse(0,hy+6,5,4,INK);
    DrawLineEx({-7,hy+14},{0,hy+17},3,INK); DrawLineEx({0,hy+17},{7,hy+14},3,INK);
    rlPopMatrix();
}

static void drawZed(const Zed& z){
    float x = colX(z.col), y = z.y, w = sinf(GetTime()*5 + z.col*2);
    Color skin = z.hit>0 ? WHITE : Color{125,165,125,255}, shirt = {105,85,125,255}, pants = {65,75,100,255};
    DrawEllipse(x,y+52,40,11,Fade(BLACK,0.3f));
    for(int k=-1;k<=1;k+=2){
        float st = w*k*7;
        limb({x+k*11,y+22},{x+k*15,y+44+st*0.6f},8,pants);
        ball(x+k*17,y+48+st*0.6f,13,7,{70,50,45,255});
    }
    ball(x,y+6,25,27,shirt);
    tri({x-16,y+26},{x-8,y+40},{x-2,y+28},shirt);
    DrawLineEx({x-8,y-6},{x+4,y+18},5,ColorBrightness(shirt,-0.4f));
    for(int k=-1;k<=1;k+=2){
        limb({x+k*24,y-2},{x+k*34,y+16},8,shirt);
        limb({x+k*34,y+16},{x+k*22,y+34+w*k*5},6,skin);
    }
    float hx = x+w*3;
    ball(hx,y-34,27,25,skin);
    ball(hx+10,y-52,11,8,{205,130,140,255});
    DrawEllipse(hx-10,y-36,9,8,INK); DrawCircle(hx-10,y-36,4,{255,215,60,255});
    DrawEllipse(hx+11,y-33,7,6,INK); DrawCircle(hx+11,y-33,3,{255,90,60,255});
    DrawEllipse(hx,y-19,12,6,INK);
    for(int i=-1;i<=1;i++) DrawRectangle(hx+i*7-2,y-24,4,5,CREAM);
    DrawRectangle(x-28,y-72,56,9,INK);
    DrawRectangle(x-26,y-70,52*fmaxf(0,z.hp)/z.max,5,{255,80,70,255});
}

// Forest and field are painted once into a texture, so detail costs no FPS
static void pine(float x, float y, float s){
    DrawEllipse(x,y+8*s,34*s,11*s,Fade(BLACK,0.35f));
    DrawRectangle(x-7*s,y-20*s,14*s,28*s,{95,62,45,255});
    for(int i=0;i<4;i++){
        float b = y-10*s-i*24*s, w = (48-i*8)*s, h = 46*s;
        DrawTriangle({x,b-h},{x-w,b},{x,b+6*s},ColorBrightness({45,135,80,255},i*0.07f));
        DrawTriangle({x,b-h},{x,b+6*s},{x+w,b},ColorBrightness({28,100,68,255},i*0.07f));
    }
}
static void paint(){
    DrawRectangleGradientV(0,0,720,H,{52,112,60,255},{38,92,52,255});
    for(int i=0;i<2600;i++){
        float x = GetRandomValue(0,720), y = GetRandomValue(0,H);
        DrawLineEx({x,y},{x+GetRandomValue(-4,4),y-GetRandomValue(6,14)},2,{(unsigned char)GetRandomValue(60,110),150,65,255});
    }
    DrawRectangleRounded({108,218,504,TH*6+24},0.08f,8,{92,68,48,255});
    for(int r=0;r<6;r++) for(int c=0;c<3;c++){
        Rectangle q = {123.0f+c*160, 233+r*TH, 154, TH-6};
        DrawRectangleRounded(q,0.18f,8,{92,140,52,255});
        q.height -= 7;
        DrawRectangleRounded(q,0.18f,8,(r+c)%2 ? Color{128,181,62,255} : Color{142,194,70,255});
        for(int i=0;i<14;i++){
            float x = q.x+GetRandomValue(14,140), y = q.y+GetRandomValue(16,(int)q.height-8);
            DrawLineEx({x,y},{x-4,y-9},2,{105,160,52,255}); DrawLineEx({x,y},{x+4,y-9},2,{165,212,85,255});
        }
    }
    for(float y=150; y<H+60; y+=62) for(int side=0;side<2;side++){
        float x = side ? 690 : 30;
        pine(x+GetRandomValue(-25,25), y, GetRandomValue(95,135)/100.0f);
        float fx_ = side ? 632 : 88;
        for(int i=0;i<5;i++) DrawCircle(fx_+cosf(i*1.26f)*7,y+30+sinf(i*1.26f)*7,5,GetRandomValue(0,1)?CREAM:Color{255,150,170,255});
        DrawCircle(fx_,y+30,4,GOLD);
    }
    for(int x=30;x<720;x+=85) pine(x,120+GetRandomValue(-20,20),1.1f);
}

static void hurt(Zed& z, float d){ z.hp -= d; z.hit = 0.08f; }
static void reset(){ fs.clear(); zs.clear(); fx.clear(); hearts=3; kills=0; sap=250; spawnT=9; sapT=0; cine=-1; pick=-1; }
static Rectangle card(int i){ return {20+i*172.0f, H-190, 164, 170}; }
static Vector2 ultPos(int slot){ return {660-slot*100.0f, H-250}; }

static void ultimate(int i){
    Fram& f = fs[i];
    f.energy = 0; f.anim = 1;
    if(f.type==1){ cine = 0; star = i; PlaySound(sZap); return; }
    PlaySound(sBoom); shake = 0.4f;
    for(auto& z: zs){
        if(f.type==0 && z.col==f.col) hurt(z,14);
        if(f.type==2){ hurt(z,4); z.slow = 4; }
        if(f.type==3) hurt(z,7);
    }
    fx.push_back({f.type==0?2:1,{colX(f.col),rowY(f.row)},{0,0},0});
}

static void update(float dt){
    sapT += dt;
    if(sapT>3){ sapT = 0; sap += 25; }
    spawnT -= dt;
    if(spawnT<=0){
        float hp = 10 + kills*0.3f;
        zs.push_back({GetRandomValue(0,2), 210, hp, hp, 0, 0});
        spawnT = fmaxf(1.2f, 4.5f-kills*0.08f);
    }
    for(auto& z: zs){ z.y += (z.slow>0?16:34)*dt; z.slow -= dt; z.hit -= dt; }
    for(auto& f: fs){
        f.cd -= dt; f.anim = fmaxf(0,f.anim-dt*3);
        if(f.cd>0) continue;
        Vector2 p = {colX(f.col),rowY(f.row)};
        Zed* t = nullptr;
        for(auto& z: zs) if(z.col==f.col && z.hp>0 && z.y<p.y+40 && (f.type!=2 || p.y-z.y<TH*1.6f) && (!t || z.y>t->y)) t = &z;
        if(!t) continue;
        f.anim = 1; f.energy = fminf(1,f.energy+0.08f);
        f.cd = f.type==3 ? 0.45f : f.type==2 ? 1.5f : 1.1f;
        float dmg[4] = {3.5f,4,3,1.3f};
        hurt(*t,dmg[f.type]);
        if(f.type==2) t->slow = 1;
        fx.push_back({f.type==1?0:3+f.type, {p.x,p.y-30}, {colX(t->col),t->y}, 0});
        PlaySound(f.type==1?sZap:f.type==2?sBlub:sPop);
    }
}
static void cleanup(){
    for(size_t i=0;i<zs.size();){
        if(zs[i].hp<=0){ kills++; sap += 15; PlaySound(sPop); fx.push_back({8,{colX(zs[i].col),zs[i].y},{0,0},0}); zs.erase(zs.begin()+i); }
        else if(zs[i].y>230+TH*6){ hearts--; shake = 0.3f; zs.erase(zs.begin()+i); }
        else i++;
    }
}
static void bolt(Vector2 a, Vector2 b, float w){
    Vector2 p = a;
    for(int i=1;i<=8;i++){
        float k = i/8.0f, j = i<8 ? GetRandomValue(-22,22) : 0;
        Vector2 q = {a.x+(b.x-a.x)*k+j, a.y+(b.y-a.y)*k};
        DrawLineEx(p,q,w*2.8f,Fade(CYAN,0.45f)); DrawLineEx(p,q,w,WHITE);
        p = q;
    }
}
static void drawFx(){
    for(auto& f: fx){
        float k = fminf(1,f.t/0.35f);
        Vector2 p = {f.a.x+(f.b.x-f.a.x)*k, f.a.y+(f.b.y-f.a.y)*k};
        if(f.type==0) bolt(f.a,f.b,5);
        if(f.type==1) DrawRing(f.a,k*380,k*380+16,0,360,48,Fade(CREAM,1-k));
        if(f.type==2) for(int i=0;i<16;i++) DrawCircleGradient(f.a.x+sinf(i*2.1f)*40,f.a.y-i*55*k,55*(1-k)+10,YELLOW,Fade(RED,0));
        if(f.type==3){ DrawCircleGradient(p.x,p.y,28,YELLOW,Fade(RED,0)); DrawCircleV(p,9,ORANGE); }
        if(f.type==5){ DrawCircleV(p,15,BASE[2]); DrawCircle(p.x-4,p.y-5,5,CREAM); }
        if(f.type==6) tri({p.x,p.y-20},{p.x-9,p.y+6},{p.x+9,p.y+6},{170,240,90,255});
        if(f.type==8) for(int i=0;i<9;i++) DrawCircle(f.a.x+cosf(i*0.7f)*80*k,f.a.y+sinf(i*0.7f)*80*k,12*(1-k),{185,255,150,255});
    }
}
static void drawCine(){
    const Fram& f = fs[star];
    Vector2 p = {colX(f.col),rowY(f.row)};
    DrawRectangle(0,0,720,H,Fade({5,8,35,255},0.75f));
    if(cine<1.6f){
        drawFram(1,p.x,p.y,1,0,false);
        float h = 200*fminf(1,fmaxf(0,cine-0.15f)*5), m = H/2;
        DrawLineEx({0,m+200},{720*fminf(1,cine*4),m-200},10,WHITE);
        if(h>0){
            Color bg = {25,45,115,255};
            DrawTriangle({0,m+200-h},{0,m+200+h},{720,m-200+h},bg);
            DrawTriangle({0,m+200-h},{720,m-200+h},{720,m-200-h},bg);
            DrawLineEx({0,m+200-h},{720,m-200-h},9,CYAN); DrawLineEx({0,m+200+h},{720,m-200+h},9,CYAN);
            drawFram(1,360,m+30,3.2f*h/200,0,cine>0.8f);
        }
    } else {
        float j = 1-fminf(1,(cine-1.6f)*2), y = 280+(p.y-280)*j*j;
        drawFram(1,p.x,y,1.4f,1,true);
        if(cine>2.2f){
            for(int c=0;c<3;c++) bolt({p.x,y},{colX(c),230+TH*6},18);
            DrawRectangle(0,0,720,H,Fade(WHITE,fmaxf(0,0.9f-(cine-2.2f)*1.6f)));
        }
    }
}

int main(int, char**){
    SetConfigFlags(FLAG_MSAA_4X_HINT|FLAG_VSYNC_HINT);
    InitWindow(0,0,"Frams");
    InitAudioDevice();
    font = LoadFontEx("/system/fonts/Roboto-Regular.ttf",96,0,0);
    SetTextureFilter(font.texture,TEXTURE_FILTER_BILINEAR);
    sPop = tone(300,900,0.12f,0.45f); sBlub = tone(220,620,0.16f,0.4f);
    sZap = tone(900,250,0.2f,0.25f);  sBoom = tone(160,60,0.6f,0.8f);
    float sc = GetScreenWidth()/720.0f;
    H = GetScreenHeight()/sc; TH = (H-580)/6;
    RenderTexture2D bg = LoadRenderTexture(GetScreenWidth(),GetScreenHeight());
    Camera2D cam = {{0,0},{0,0},0,sc};
    BeginTextureMode(bg); BeginMode2D(cam); paint(); EndMode2D(); EndTextureMode();

    while(!WindowShouldClose()){
        float dt = fminf(GetFrameTime(),0.033f);
        Vector2 m = {GetMouseX()/sc, GetMouseY()/sc};
        bool tap = IsMouseButtonPressed(0);
        Rectangle play = {180,H*0.66f,360,120};
        if(screen==0){
            if(tap && CheckCollisionPointRec(m,play)){ reset(); screen = 1; PlaySound(sBlub); }
        } else if(hearts<=0){
            if(tap) screen = 0;
        } else if(cine>=0){
            float was = cine; cine += dt;
            if(was<2.2f && cine>=2.2f){ PlaySound(sBoom); shake = 0.6f; for(auto& z: zs) z.hp = 0; cleanup(); }
            if(cine>3) cine = -1;
        } else {
            if(tap){
                bool used = false;
                for(int i=0,slot=0;i<(int)fs.size();i++) if(fs[i].energy>=1){
                    if(CheckCollisionPointCircle(m,ultPos(slot++),48)){ ultimate(i); used = true; break; }
                }
                for(int i=0;i<4;i++) if(CheckCollisionPointRec(m,card(i))){ pick = sap>=COST[i] ? i : -1; used = true; PlaySound(sPop); }
                int c = (int)floorf((m.x-120)/160), r = (int)floorf((m.y-230)/TH);
                if(!used && pick>=0 && c>=0 && c<3 && r>=1 && r<6){
                    bool free = true;
                    for(auto& f: fs) if(f.col==c && f.row==r) free = false;
                    if(free){ fs.push_back({pick,c,r,0.3f,0,1}); sap -= COST[pick]; pick = -1; PlaySound(sBlub); }
                }
            }
            if(cine<0){ update(dt); cleanup(); }
        }
        if(cine<0) for(auto& f: fx) f.t += dt;
        fx.erase(std::remove_if(fx.begin(),fx.end(),[](const Fx& f){return f.t>0.4f;}),fx.end());
        shake = fmaxf(0,shake-dt);
        cam.offset = {0,0};
        if(shake>0) cam.offset = {(float)GetRandomValue(-9,9),(float)GetRandomValue(-9,9)};

        BeginDrawing();
        ClearBackground({38,92,52,255});
        BeginMode2D(cam);
        DrawTexturePro(bg.texture,{0,0,(float)bg.texture.width,-(float)bg.texture.height},{0,0,720,H},{0,0},0,WHITE);
        if(screen==0){
            DrawRectangle(0,0,720,H,Fade(BLACK,0.45f));
            text("FRAMS",360,H*0.14f,170,GOLD);
            text("Defend the last green land",360,H*0.14f+175,38,WHITE);
            for(int i=0;i<4;i++){ float x = 105+i*170; drawFram(i,x,H*0.46f,1.35f,0,false); text(NAME[i],x,H*0.46f+85,30,WHITE); }
            DrawRectangleRounded({play.x,play.y+10,play.width,play.height},0.5f,12,INK);
            DrawRectangleRounded(play,0.5f,12,{255,165,40,255});
            text("PLAY",360,play.y+22,76,WHITE);
        } else {
            for(auto& z: zs) drawZed(z);
            for(int i=0;i<(int)fs.size();i++) if(cine<0 || i!=star) drawFram(fs[i].type,colX(fs[i].col),rowY(fs[i].row),1,fs[i].anim,false);
            drawFx();
            DrawRectangleRounded({110,60,500,80},0.5f,12,Fade(INK,0.85f));
            text(TextFormat("Hearts %d    Sap %d    Kills %d",hearts,sap,kills),360,82,34,WHITE);
            if(fs.empty()) text("Tap a Fram, then tap a tile",360,170,36,CREAM);
            for(int i=0;i<4;i++){
                Rectangle q = card(i);
                if(pick==i) q.y -= 18;
                DrawRectangleRounded({q.x-5,q.y-5,q.width+10,q.height+10},0.18f,8,pick==i?GOLD:INK);
                DrawRectangleRounded(q,0.18f,8,ColorBrightness(BASE[i],-0.45f));
                drawFram(i,q.x+82,q.y+66,0.75f,0,false);
                text(NAME[i],q.x+82,q.y+108,28,WHITE);
                text(TextFormat("%d sap",COST[i]),q.x+82,q.y+138,26,GOLD);
                if(sap<COST[i]) DrawRectangleRounded(q,0.18f,8,Fade(BLACK,0.55f));
            }
            for(int i=0,slot=0;i<(int)fs.size();i++) if(fs[i].energy>=1){
                Vector2 b = ultPos(slot++);
                DrawCircleV(b,48+sinf(GetTime()*8)*3,GOLD); DrawCircleV(b,41,INK);
                drawFram(fs[i].type,b.x,b.y+4,0.55f,0,false);
            }
            if(cine>=0) drawCine();
            if(hearts<=0){
                DrawRectangle(0,0,720,H,Fade(BLACK,0.7f));
                text("LAND LOST",360,H*0.4f,90,WHITE);
                text("Tap for menu",360,H*0.4f+120,40,CREAM);
            }
        }
        text(TextFormat("%d FPS",GetFPS()),60,20,26,WHITE);
        EndMode2D();
        EndDrawing();
    }
    CloseAudioDevice();
    CloseWindow();
    return 0;
}
