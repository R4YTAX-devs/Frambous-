#include "raylib.h"
#include "rlgl.h"
#include <cmath>
#include <vector>
#include <algorithm>

struct Critter { int type, col, row; float cd, energy, anim; };
struct Zombie  { int col; float y, hp, slow, hit; };
struct Fx      { int type; Vector2 a, b; float t, life; };

static std::vector<Zombie> zs;
static std::vector<Fx> fx;
static Critter cs[3];
static Sound sPop, sBlub, sZap, sBoom;
static int hearts, kills, drag;
static float spawnT, cine, shake;
static const Color INK = {35,30,55,255};

static float colX(int c){ return 200 + c*160.0f; }
static float rowY(int r){ return 190 + r*145.0f; }
static Vector2 pos(const Critter& c){ return {colX(c.col), rowY(c.row)}; }

// Soft synthesized bubble sound: a sine that slides in pitch
static Sound tone(float f0, float f1, float dur, float vol){
    int rate = 44100, n = (int)(rate*dur);
    short* d = (short*)MemAlloc(n*sizeof(short));
    float ph = 0;
    for(int i=0;i<n;i++){
        float k = (float)i/n;
        ph += 2*PI*(f0 + (f1-f0)*k*k)/rate;
        float env = fminf(1.0f, i/300.0f) * (1-k)*(1-k);
        d[i] = (short)(sinf(ph)*env*vol*32000);
    }
    Wave w = { (unsigned)n, (unsigned)rate, 16, 1, d };
    Sound s = LoadSoundFromWave(w);
    UnloadWave(w);
    return s;
}

static void reset(){
    zs.clear(); fx.clear();
    cs[0] = {0,0,4,0,0,0};
    cs[1] = {1,1,5,0,0,0};
    cs[2] = {2,2,4,0,0,0};
    hearts = 3; kills = 0; drag = -1; spawnT = 1; cine = -1; shake = 0;
}

static void blob(float x, float y, float rx, float ry, Color c){
    DrawEllipse((int)x,(int)y,rx+4,ry+4,INK);
    DrawEllipse((int)x,(int)y,rx,ry,c);
}
static void tri(Vector2 a, Vector2 b, Vector2 c, Color col){
    DrawTriangle(a,b,c,col); DrawTriangle(a,c,b,col);
    DrawLineEx(a,b,4,INK); DrawLineEx(b,c,4,INK); DrawLineEx(c,a,4,INK);
}
static void eyes(float x, float y, float gap, bool glow){
    for(int s=-1;s<=1;s+=2){
        float ex = x+s*gap;
        if(glow){
            DrawCircleGradient((int)ex,(int)y,22,{120,240,255,255},{0,180,255,0});
            DrawEllipse((int)ex,(int)y,9,5,WHITE);
        } else {
            DrawEllipse((int)ex,(int)y,7,9,INK);
            DrawCircle((int)ex+2,(int)y-3,3,WHITE);
        }
    }
}

static void drawCritter(int type, float x, float y, float s, float anim, bool glow){
    float bob = sinf(GetTime()*3 + type*2)*3;
    DrawEllipse((int)x,(int)(y+42*s),42*s,11*s,Fade(BLACK,0.25f));
    rlPushMatrix();
    rlTranslatef(x, y + bob - anim*14, 0);
    rlScalef(s*(1+anim*0.12f), s*(1-anim*0.08f), 1);
    if(type==0){ // Volt pup
        Color navy={52,70,150,255}, cyan={90,225,245,255};
        tri({30,20},{66,-8},{48,8},cyan); tri({48,8},{74,6},{36,34},cyan);
        blob(0,18,30,24,navy);
        tri({-36,-20},{-34,-60},{-8,-36},navy); tri({36,-20},{34,-60},{8,-36},navy);
        blob(0,-12,35,30,navy);
        blob(0,0,20,14,{235,245,255,255});
        eyes(0,-17,15,glow);
        DrawCircle(0,-4,5,INK);
        tri({-7,-42},{6,-56},{2,-40},cyan);
    } else if(type==1){ // Bubble axolotl
        Color pink={255,160,190,255}, deep={235,90,145,255};
        for(int i=-1;i<=1;i++){ blob(-40,-18+i*17,14,6,deep); blob(40,-18+i*17,14,6,deep); }
        blob(0,20,28,22,pink);
        blob(0,-10,39,29,pink);
        eyes(0,-14,20,glow);
        blob(0,5,7,4+anim*6,deep);
        blob(-19,36,10,7,pink); blob(19,36,10,7,pink);
    } else { // Mushroom tortoise
        Color skin={140,205,110,255}, cap={220,85,65,255};
        blob(-27,30,12,10,skin); blob(27,30,12,10,skin);
        blob(0,-8,44,31,cap);
        DrawCircle(-20,-18,9,RAYWHITE); DrawCircle(16,-26,7,RAYWHITE); DrawCircle(28,-4,6,RAYWHITE);
        blob(0,14,27,22,skin);
        eyes(0,10,11,glow);
        DrawLineEx({-6,24},{6,24},3,INK);
    }
    rlPopMatrix();
}

static void drawZombie(const Zombie& z){
    float x = colX(z.col), y = z.y, w = sinf(GetTime()*5 + z.col)*4;
    Color skin = z.hit>0 ? WHITE : Color{130,175,135,255};
    DrawEllipse((int)x,(int)y+44,34,10,Fade(BLACK,0.25f));
    blob(x-13,y+36,9,12,{80,65,70,255}); blob(x+13,y+36,9,12,{80,65,70,255});
    blob(x,y+12,27,24,{120,105,150,255});
    blob(x-31,y+14+w,9,17,skin); blob(x+31,y+14-w,9,17,skin);
    blob(x+w*0.5f,y-22,26,23,skin);
    DrawCircle(x-9,y-25,7,{255,225,90,255}); DrawCircle(x+10,y-22,5,{255,225,90,255});
    DrawCircle(x-9,y-25,2,INK); DrawCircle(x+10,y-22,2,INK);
    DrawLineEx({x-9,y-9},{x+9,y-11},4,INK);
    DrawRectangle(x-25,y-56,50,7,INK);
    DrawRectangle(x-24,y-55,(int)(48*fmaxf(0,z.hp)/10),5,{255,90,70,255});
}

static void bolt(Vector2 a, Vector2 b, float w){
    Vector2 p = a;
    for(int i=1;i<=8;i++){
        float k = i/8.0f, j = i<8 ? GetRandomValue(-22,22) : 0;
        Vector2 q = { a.x+(b.x-a.x)*k+j, a.y+(b.y-a.y)*k };
        DrawLineEx(p,q,w*2.5f,Fade({60,190,255,255},0.5f));
        DrawLineEx(p,q,w,WHITE);
        p = q;
    }
}

static void hurt(Zombie& z, float d){ z.hp -= d; z.hit = 0.1f; }

static void ultimate(Critter& c){
    c.energy = 0; c.anim = 1;
    if(c.type==0){ cine = 0; PlaySound(sZap); return; }
    PlaySound(sBoom);
    for(auto& z: zs){
        if(c.type==1 && z.col==c.col){ hurt(z,5); z.y = fmaxf(90, z.y-260); }
        if(c.type==2){ hurt(z,4); z.slow = 3; }
    }
    if(c.type==1) fx.push_back({2,{colX(c.col),rowY(c.row)},{0,0},0,0.8f});
    else { fx.push_back({1,pos(c),{0,0},0,0.8f}); shake = 0.4f; }
}

static void update(float dt){
    spawnT -= dt;
    if(spawnT<=0){
        zs.push_back({GetRandomValue(0,2), 90, 10, 0, 0});
        spawnT = fmaxf(0.9f, 3.0f - kills*0.04f);
    }
    for(auto& z: zs){
        z.y += (z.slow>0 ? 18 : 38)*dt;
        z.slow -= dt; z.hit -= dt;
    }
    for(auto& c: cs){
        c.cd -= dt; c.anim = fmaxf(0, c.anim - dt*3);
        if(c.cd>0) continue;
        Vector2 p = pos(c);
        Zombie* t = nullptr;
        for(auto& z: zs){
            bool in = c.type==2 ? (fabsf(z.y-p.y)<210 && std::abs(z.col-c.col)<=1)
                                : (z.col==c.col && z.y<p.y+40);
            if(in && z.hp>0 && (!t || z.y>t->y)) t = &z;
        }
        if(!t) continue;
        Vector2 q = {colX(t->col), t->y};
        c.anim = 1;
        c.energy = fminf(1, c.energy + 0.09f);
        if(c.type==0){ c.cd=1.1f; hurt(*t,3); fx.push_back({0,{p.x,p.y-45},q,0,0.18f}); PlaySound(sZap); }
        if(c.type==1){ c.cd=0.8f; hurt(*t,2); t->slow=1; fx.push_back({3,p,q,0,0.25f}); PlaySound(sBlub); }
        if(c.type==2){
            c.cd=1.6f;
            for(auto& z: zs) if(fabsf(z.y-p.y)<210 && std::abs(z.col-c.col)<=1) hurt(z,2.5f);
            fx.push_back({1,p,{0,0},0,0.4f}); PlaySound(sPop);
        }
    }
}

static void cleanup(){
    for(size_t i=0;i<zs.size();){
        if(zs[i].hp<=0){
            fx.push_back({4,{colX(zs[i].col),zs[i].y},{0,0},0,0.45f});
            kills++; PlaySound(sPop); zs.erase(zs.begin()+i);
        } else if(zs[i].y>1070){ hearts--; shake=0.3f; zs.erase(zs.begin()+i); }
        else i++;
    }
}

static void drawFx(){
    for(auto& f: fx){
        float k = f.t/f.life;
        if(f.type==0) bolt(f.a,f.b,5);
        if(f.type==1) for(int i=0;i<3;i++) DrawRing(f.a,k*230+i*14,k*230+i*14+7,0,360,48,Fade({255,200,120,255},1-k));
        if(f.type==2) for(int i=0;i<18;i++){
            Vector2 p = {f.a.x + sinf(i*2.3f)*55, f.a.y - k*800 + (i%5)*45};
            DrawCircleV(p,14+i%4*6,Fade(SKYBLUE,0.6f*(1-k)));
            DrawCircle(p.x-5,p.y-6,4,Fade(WHITE,1-k));
        }
        if(f.type==3){
            Vector2 p = {f.a.x+(f.b.x-f.a.x)*k, f.a.y+(f.b.y-f.a.y)*k};
            DrawCircleV(p,17,Fade(SKYBLUE,0.85f)); DrawCircle(p.x-5,p.y-6,5,WHITE);
        }
        if(f.type==4) for(int i=0;i<8;i++){
            float a = i*PI/4;
            DrawCircle(f.a.x+cosf(a)*70*k, f.a.y+sinf(a)*70*k, 11*(1-k), {190,255,160,255});
        }
    }
}

static void drawMap(){
    DrawRectangle(-200,-200,1120,1680,{45,120,65,255});
    for(int r=0;r<6;r++) for(int c=0;c<3;c++)
        DrawRectangle(120+c*160, 118+r*145, 160, 145, (r+c)%2 ? Color{125,185,60,255} : Color{140,198,68,255});
    for(int i=0;i<22;i++){
        float x = (i%2 ? 660 : 60) + sinf(i*7.0f)*25, y = 60 + (i/2)*118;
        blob(x,y,52,44,{35,105,62,255});
        DrawCircle(x-12,y-12,22,{55,135,72,255});
        DrawCircle(x+(i%2?-62:62), y+45, 6, i%3 ? Color{255,170,90,255} : RAYWHITE);
    }
}

// Cinematic for the rare pup: slash, glowing eyes, sky jump, beam
static void drawCine(const Critter& pup){
    float t = cine;
    DrawRectangle(-200,-200,1120,1680,Fade({5,5,30,255},0.75f));
    Vector2 p = pos(pup);
    if(t<1.6f){
        drawCritter(0,p.x,p.y,1,0,false);
        float open = fminf(1, t/0.25f);
        float h = 190*fminf(1, fmaxf(0, t-0.2f)/0.2f);
        DrawLineEx({-50,800},{-50+820*open,800-400*open},10,WHITE);
        if(h>0){
            Vector2 a={-50,800-h}, b={770,400-h}, c={770,400+h}, d={-50,800+h};
            Color bg={25,40,100,255};
            DrawTriangle(a,d,c,bg); DrawTriangle(a,c,b,bg);
            DrawLineEx(a,b,9,SKYBLUE); DrawLineEx(d,c,9,SKYBLUE);
            drawCritter(0,360,610,3.2f*h/190,0,t>0.8f);
        }
    } else {
        float j = fminf(1, (t-1.6f)/0.5f);
        float y = p.y + (240-p.y)*(1-(1-j)*(1-j));
        drawCritter(0,p.x,y,1.3f,0,true);
        if(t>2.2f){
            for(int c=0;c<3;c++) bolt({p.x,y},{colX(c),1100},16);
            DrawRectangle(-200,-200,1120,1680,Fade(WHITE,fmaxf(0,0.9f-(t-2.2f)*1.6f)));
        }
    }
}

static Vector2 btnPos(int i){ return {440 + i*105.0f, 1195}; }

int main(int, char**){
    SetConfigFlags(FLAG_MSAA_4X_HINT | FLAG_VSYNC_HINT);
    InitWindow(0,0,"Sproutland");
    InitAudioDevice();
    sPop  = tone(300,900,0.12f,0.5f);
    sBlub = tone(220,620,0.16f,0.4f);
    sZap  = tone(900,250,0.2f,0.35f);
    sBoom = tone(160,60,0.6f,0.8f);
    reset();

    while(!WindowShouldClose()){
        float dt = fminf(GetFrameTime(), 0.033f);
        float sc = fminf(GetScreenWidth()/720.0f, GetScreenHeight()/1280.0f);
        Vector2 off = {(GetScreenWidth()-720*sc)/2, (GetScreenHeight()-1280*sc)/2};
        Vector2 m = {(GetMouseX()-off.x)/sc, (GetMouseY()-off.y)/sc};

        if(hearts<=0){
            if(IsMouseButtonPressed(0)) reset();
        } else if(cine>=0){
            float before = cine;
            cine += dt;
            if(before<0.8f && cine>=0.8f) PlaySound(sBlub);
            if(before<2.2f && cine>=2.2f){
                PlaySound(sBoom); shake=0.6f;
                for(auto& z: zs) z.hp = 0;
            }
            if(cine>3) { cine = -1; cleanup(); }
        } else {
            if(IsMouseButtonPressed(0)){
                for(int i=0;i<3;i++){
                    if(CheckCollisionPointCircle(m,btnPos(i),50)){
                        if(cs[i].energy>=1) ultimate(cs[i]);
                    } else if(CheckCollisionPointCircle(m,pos(cs[i]),60)) drag = i;
                }
            }
            if(drag>=0 && IsMouseButtonReleased(0)){
                int c = (int)floorf((m.x-120)/160), r = (int)floorf((m.y-118)/145);
                bool ok = c>=0 && c<3 && r>=1 && r<6;
                for(auto& o: cs) if(o.col==c && o.row==r) ok = false;
                if(ok){ cs[drag].col=c; cs[drag].row=r; PlaySound(sPop); }
                drag = -1;
            }
            if(cine<0){ update(dt); cleanup(); }
        }
        if(cine<0){
            for(auto& f: fx) f.t += dt;
            fx.erase(std::remove_if(fx.begin(),fx.end(),[](const Fx& f){return f.t>=f.life;}),fx.end());
        }
        shake = fmaxf(0, shake-dt);

        Camera2D cam = { off, {0,0}, 0, sc };
        if(shake>0){ cam.offset.x += GetRandomValue(-9,9); cam.offset.y += GetRandomValue(-9,9); }

        BeginDrawing();
        ClearBackground({30,80,50,255});
        BeginMode2D(cam);
        drawMap();
        for(auto& z: zs) drawZombie(z);
        for(int i=0;i<3;i++){
            if(cine>=0 && cs[i].type==0) continue;
            Vector2 p = i==drag ? m : pos(cs[i]);
            drawCritter(cs[i].type,p.x,p.y,1,cs[i].anim,false);
        }
        drawFx();
        for(int i=0;i<3;i++){
            Vector2 b = btnPos(i);
            bool ready = cs[i].energy>=1;
            float r = ready ? 48 + sinf(GetTime()*8)*3 : 46;
            DrawCircleV(b,r+4,ready?GOLD:INK);
            DrawCircleV(b,r,{60,55,90,255});
            drawCritter(cs[i].type,b.x,b.y+2,0.6f,0,false);
            DrawRing(b,r-2,r+6,-90,-90+360*cs[i].energy,48,ready?GOLD:SKYBLUE);
        }
        DrawText(TextFormat("HEARTS %d   KILLS %d",hearts,kills),130,45,34,WHITE);
        DrawText(TextFormat("%d FPS",GetFPS()),30,1180,28,WHITE);
        if(cine>=0) drawCine(cs[0]);
        if(hearts<=0){
            DrawRectangle(-200,-200,1120,1680,Fade(BLACK,0.7f));
            DrawText("LAND LOST",210,560,56,WHITE);
            DrawText("Tap to try again",230,650,32,WHITE);
        }
        EndMode2D();
        EndDrawing();
    }
    CloseAudioDevice();
    CloseWindow();
    return 0;
}
