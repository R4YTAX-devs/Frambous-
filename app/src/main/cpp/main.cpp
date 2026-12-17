#include "raylib.h"
#include <cmath>
#include <vector>
#include <algorithm>

struct Fram { int col,row; float hp,cd,energy,act; };
struct Zed  { int col; float y,hp,atk,hit; };
struct Fx   { int type; Vector2 a,b; float t; };
static std::vector<Fram> fs;
static std::vector<Zed> zs;
static std::vector<Fx> fx;
static Texture2D wolf[3], zed[3], bg, bar, card, roundT, button;
static Font font;
static Sound bubble, zap, thud;
static float H, ms, ox, oy, spawnT, sapT, shake, cine=-1;
static int hearts, kills, sap, screen;
static bool picked;
static const Color DARK={96,52,24,255}, CYAN={110,230,255,255};

static float colX(int c){ const float x[3]={297,470,648}; return ox+x[c]*ms; }
static float rowY(int r){ return oy+(199+r*166)*ms; }
static bool allowed(int r){ return r>=0 && r<10 && rowY(r)>H*0.33f && rowY(r)<H-320; }

static Texture2D load(const char* n){
    Texture2D t=LoadTexture(n); SetTextureFilter(t,TEXTURE_FILTER_BILINEAR); return t;
}
// kind 0 bubble, 1 electric crackle, 2 heavy thud
static Sound tone(int kind,float f0,float f1,float dur,float vol){
    int n=(int)(44100*dur);
    short* d=(short*)MemAlloc(n*sizeof(short));
    float ph=0;
    for(int i=0;i<n;i++){
        float k=(float)i/n;
        ph+=2*PI*(f0+(f1-f0)*k*k)/44100;
        float v=sinf(ph);
        if(kind==1) v=(v>0?0.5f:-0.5f)*(GetRandomValue(0,100)/100.0f);
        d[i]=(short)(v*fminf(1,i/250.0f)*(1-k)*(1-k)*vol*32000);
    }
    Wave w={(unsigned)n,44100,16,1,d};
    Sound s=LoadSoundFromWave(w); UnloadWave(w); return s;
}
// Draws a sprite standing on (x, footY). sc is shared by all poses of one character.
static void spr(Texture2D t,float x,float y,float sc,float sx,float sy,float rot,bool flip,Color c){
    Rectangle src={0,0,flip?-(float)t.width:(float)t.width,(float)t.height};
    Rectangle dst={x,y,t.width*sc*sx,t.height*sc*sy};
    DrawTexturePro(t,src,dst,{dst.width*(flip?0.45f:0.55f),dst.height},rot,c);
}
static void ui(Texture2D t,Rectangle r,Color c){
    DrawTexturePro(t,{0,0,(float)t.width,(float)t.height},r,{0,0},0,c);
}
static void text(const char* s,float x,float y,float size,Color c){
    Vector2 m=MeasureTextEx(font,s,size,1);
    DrawTextEx(font,s,{x-m.x/2,y-m.y/2},size,1,c);
}

static void drawFram(const Fram& f){
    float x=colX(f.col), y=rowY(f.row)+55, sc=140.0f/wolf[0].height, t=GetTime()+f.col+f.row*0.7f;
    bool flip=f.col==2;
    float dir=flip?-1:1;
    DrawEllipse(x,y-4,50,11,Fade(BLACK,0.18f));
    if(f.act<0){                       // idle: breathing and a small look-around tilt
        float br=sinf(t*3)*0.025f;
        spr(wolf[0],x,y,sc,1-br,1+br,sinf(t*1.3f)*2,flip,WHITE);
    } else if(f.act<0.32f){            // wind up: sink down and charge
        float k=f.act/0.32f;
        spr(wolf[1],x-dir*10*k,y,sc,1+0.08f*k,1-0.08f*k,0,flip,WHITE);
        for(int i=0;i<5;i++){ float a=t*12+i*1.26f; DrawCircle(x+cosf(a)*55*(1-k*0.5f),y-55+sinf(a)*45*(1-k*0.5f),4,CYAN); }
    } else {                           // pounce and return
        float k=fminf(1,(f.act-0.32f)/0.35f), j=sinf(k*PI);
        spr(wolf[2],x+dir*14*j,y-42*j,sc,1,1,-dir*6*j,flip,WHITE);
    }
    DrawRectangleRounded({x-32,y+4,64,9},1,6,DARK);
    DrawRectangleRounded({x-30,y+6,60*fmaxf(0,f.hp)/30,5},1,6,{130,230,70,255});
}
static void drawZed(const Zed& z){
    float x=colX(z.col), y=z.y+55, sc=175.0f/zed[0].height, t=GetTime()*5+z.col*2;
    bool flip=z.col==2;
    Color c=z.hit>0?Color{255,150,150,255}:WHITE;
    DrawEllipse(x,y-4,55,12,Fade(BLACK,0.18f));
    if(z.atk<0) spr(zed[0],x,y-fabsf(sinf(t))*7,sc,1,1+sinf(t*2)*0.02f,sinf(t)*4,flip,c);
    else if(z.atk<0.6f) spr(zed[1],x,y,sc,1,1,-z.atk*7*(flip?-1:1),flip,c);
    else spr(zed[2],x,y,sc,1.04f,0.96f,0,flip,c);
    DrawRectangleRounded({x-30,y-190,60,9},1,6,DARK);
    DrawRectangleRounded({x-28,y-188,56*fmaxf(0,z.hp)/12,5},1,6,{245,80,60,255});
}
static void bolt(Vector2 a,Vector2 b,float w){
    Vector2 p=a;
    for(int i=1;i<=8;i++){
        float k=i/8.0f, j=i<8?GetRandomValue(-20,20):0;
        Vector2 q={a.x+(b.x-a.x)*k+j,a.y+(b.y-a.y)*k};
        DrawLineEx(p,q,w*2.8f,Fade(CYAN,0.45f)); DrawLineEx(p,q,w,WHITE); p=q;
    }
}
static void reset(){ fs.clear(); zs.clear(); fx.clear(); hearts=3; kills=0; sap=200; spawnT=7; sapT=0; cine=-1; picked=false; }
static void kill(){
    for(size_t i=0;i<zs.size();){
        if(zs[i].hp<=0){ fx.push_back({1,{colX(zs[i].col),zs[i].y},{0,0},0}); kills++; sap+=15; zs.erase(zs.begin()+i); }
        else if(zs[i].y>H-270){ hearts--; shake=0.3f; zs.erase(zs.begin()+i); }
        else i++;
    }
}
static void update(float dt){
    sapT+=dt; if(sapT>3){ sapT=0; sap+=25; }
    spawnT-=dt;
    if(spawnT<=0){ zs.push_back({GetRandomValue(0,2),120,12,-1,0}); spawnT=fmaxf(1.8f,5-kills*0.1f); }
    for(auto& z:zs){
        z.hit-=dt;
        Fram* block=nullptr;
        for(auto& f:fs) if(f.col==z.col && rowY(f.row)-z.y<95 && rowY(f.row)-z.y>0) block=&f;
        if(!block){ z.atk=-1; z.y+=30*dt; continue; }
        float was=z.atk<0?0:z.atk;
        z.atk=was+dt;
        if(was<0.6f && z.atk>=0.6f){ block->hp-=6; shake=0.15f; PlaySound(thud); }
        if(z.atk>1.1f) z.atk=0;
    }
    for(auto& f:fs){
        f.cd-=dt;
        Zed* t=nullptr;
        for(auto& z:zs) if(z.col==f.col && z.y<rowY(f.row)+30 && (!t || z.y>t->y)) t=&z;
        if(f.act<0){ if(t && f.cd<=0) f.act=0; continue; }
        float was=f.act;
        f.act+=dt;
        if(was<0.32f && f.act>=0.32f && t){
            t->hp-=4; t->hit=0.12f; f.energy=fminf(1,f.energy+0.12f);
            fx.push_back({0,{colX(f.col),rowY(f.row)-25},{colX(t->col),t->y-20},0});
            PlaySound(zap);
        }
        if(f.act>0.7f){ f.act=-1; f.cd=0.5f; }
    }
    fs.erase(std::remove_if(fs.begin(),fs.end(),[](const Fram& f){return f.hp<=0;}),fs.end());
    kill();
}
// Ultimate: screen slash, glowing eyes, sky jump, lightning beam
static void drawCine(Vector2 p){
    DrawRectangle(0,0,720,H,Fade({6,10,40,255},0.75f));
    float m=H/2;
    if(cine<1.7f){
        float open=fminf(1,cine*4), h=230*fminf(1,fmaxf(0,cine-0.2f)*5);
        DrawLineEx({0,m+220},{720*open,m+220-440*open},12,WHITE);
        if(h<=0) return;
        Color b={28,48,125,255};
        DrawTriangle({0,m+220-h},{0,m+220+h},{720,m-220+h},b);
        DrawTriangle({0,m+220-h},{720,m-220+h},{720,m-220-h},b);
        DrawLineEx({0,m+220-h},{720,m-220-h},10,CYAN); DrawLineEx({0,m+220+h},{720,m-220+h},10,CYAN);
        float tall=390*h/230, sc=tall/wolf[0].height, w=wolf[0].width*sc, x=340, y=m+200;
        spr(wolf[0],x,y,sc,1,1,0,false,WHITE);
        if(cine>0.85f){
            Vector2 e={x-w*0.55f+w*0.776f,y-tall+tall*0.31f};
            float r=55+sinf(cine*30)*10;
            DrawCircleGradient(e.x,e.y,r,Fade(CYAN,0.9f),Fade(CYAN,0));
            DrawEllipse(e.x,e.y,17,9,WHITE);
            DrawLineEx({e.x-90,e.y},{e.x+90,e.y},4,Fade(WHITE,0.8f));
        }
    } else {
        float j=1-fminf(1,(cine-1.7f)*2), y=330+(p.y-330)*j*j;
        spr(wolf[2],p.x,y,190.0f/wolf[0].height,1,1,0,false,WHITE);
        if(cine>2.3f){
            for(int c=0;c<3;c++) bolt({p.x,y-60},{colX(c),H-270},18);
            DrawRectangle(0,0,720,H,Fade(WHITE,fmaxf(0,0.9f-(cine-2.3f)*1.6f)));
        }
    }
}

int main(int,char**){
    SetConfigFlags(FLAG_MSAA_4X_HINT|FLAG_VSYNC_HINT);
    InitWindow(0,0,"Frams");
    InitAudioDevice();
    font=LoadFontEx("font.ttf",72,0,0);
    if(font.texture.id==0) font=GetFontDefault();
    SetTextureFilter(font.texture,TEXTURE_FILTER_BILINEAR);
    for(int i=0;i<3;i++){ wolf[i]=load(TextFormat("wolf%d.png",i)); zed[i]=load(TextFormat("zed%d.png",i)); }
    bg=load("map.png"); bar=load("bar.png"); card=load("card.png"); roundT=load("round.png"); button=load("button.png");
    bubble=tone(0,260,880,0.14f,0.6f); zap=tone(1,900,300,0.14f,0.3f); thud=tone(2,140,50,0.22f,0.7f);
    float sc=GetScreenWidth()/720.0f;
    H=GetScreenHeight()/sc;
    ms=fmaxf(720.0f/bg.width,H/bg.height); ox=(720-bg.width*ms)/2; oy=(H-bg.height*ms)/2;
    Camera2D cam={{0,0},{0,0},0,sc};
    Vector2 star={0,0};

    while(!WindowShouldClose()){
        float dt=fminf(GetFrameTime(),0.033f);
        Vector2 m={GetMouseX()/sc,GetMouseY()/sc};
        bool tap=IsMouseButtonPressed(0);
        Rectangle play={150,H*0.7f,420,130}, slot={20,H-230,170,215}, ult={560,H-375,130,130};
        int ready=-1;
        for(int i=0;i<(int)fs.size();i++) if(fs[i].energy>=1){ ready=i; break; }

        if(screen==0){
            if(tap && CheckCollisionPointRec(m,play)){ PlaySound(bubble); reset(); screen=1; }
        } else if(hearts<=0){
            if(tap){ PlaySound(bubble); screen=0; }
        } else if(cine>=0){
            float was=cine; cine+=dt;
            if(was<2.3f && cine>=2.3f){ PlaySound(thud); PlaySound(zap); shake=0.6f; for(auto& z:zs) z.hp=0; kill(); }
            if(cine>3.1f) cine=-1;
        } else {
            if(tap){
                if(ready>=0 && CheckCollisionPointRec(m,ult)){
                    PlaySound(bubble); fs[ready].energy=0; cine=0;
                    star={colX(fs[ready].col),rowY(fs[ready].row)+55};
                } else if(CheckCollisionPointRec(m,slot)){
                    PlaySound(bubble); picked=!picked && sap>=100;
                } else if(picked){
                    for(int c=0;c<3;c++) for(int r=0;r<10;r++){
                        if(!allowed(r) || fabsf(m.x-colX(c))>84*ms || fabsf(m.y-rowY(r))>83*ms) continue;
                        bool free=true;
                        for(auto& f:fs) if(f.col==c && f.row==r) free=false;
                        if(free && picked){ fs.push_back({c,r,30,0.2f,0,-1}); sap-=100; picked=false; PlaySound(bubble); }
                    }
                }
            }
            if(cine<0) update(dt);
        }
        if(cine<0) for(auto& f:fx) f.t+=dt;
        fx.erase(std::remove_if(fx.begin(),fx.end(),[](const Fx& f){return f.t>(f.type==0?0.18f:0.45f);}),fx.end());
        shake=fmaxf(0,shake-dt);
        cam.offset={0,0};
        if(shake>0) cam.offset={(float)GetRandomValue(-8,8),(float)GetRandomValue(-8,8)};

        BeginDrawing();
        ClearBackground({40,130,60,255});
        BeginMode2D(cam);
        ui(bg,{ox,oy,bg.width*ms,bg.height*ms},WHITE);
        if(screen==0){
            ui(bar,{30,H*0.1f,660,170},WHITE);
            text("FRAMS",360,H*0.1f+80,100,DARK);
            float br=sinf(GetTime()*3)*0.02f;
            spr(wolf[0],375,H*0.58f,360.0f/wolf[0].height,1-br,1+br,0,false,WHITE);
            ui(button,play,WHITE);
            text("PLAY",360,play.y+65,64,DARK);
        } else {
            if(picked) for(int c=0;c<3;c++) for(int r=0;r<10;r++) if(allowed(r))
                DrawRectangleRounded({colX(c)-70*ms,rowY(r)-70*ms,140*ms,140*ms},0.25f,8,Fade(WHITE,0.22f));
            std::vector<std::pair<float,int>> order;
            for(int i=0;i<(int)fs.size();i++) order.push_back({rowY(fs[i].row),i});
            for(int i=0;i<(int)zs.size();i++) order.push_back({zs[i].y,-1-i});
            std::sort(order.begin(),order.end());
            for(auto& o:order) if(o.second>=0) drawFram(fs[o.second]); else drawZed(zs[-1-o.second]);
            for(auto& f:fx){
                if(f.type==0) bolt(f.a,f.b,5);
                else for(int i=0;i<8;i++){ float k=f.t/0.45f; DrawCircle(f.a.x+cosf(i*0.79f)*85*k,f.a.y+sinf(i*0.79f)*85*k,13*(1-k),{200,255,130,255}); }
            }
            ui(bar,{40,50,640,100},WHITE);
            text(TextFormat("Hearts %d     Sap %d     Kills %d",hearts,sap,kills),360,98,32,DARK);
            for(int i=0;i<4;i++){
                Rectangle q={20+i*172.0f,H-230,170,215};
                if(i==0 && picked) q.y-=20;
                ui(card,q,i==0?WHITE:Color{190,180,170,255});
                if(i==0){
                    spr(wolf[0],q.x+92,q.y+145,105.0f/wolf[0].height,1,1,0,false,sap>=100?WHITE:GRAY);
                    text("Voltail",q.x+85,q.y+163,26,DARK);
                    text("100 sap",q.x+85,q.y+192,22,DARK);
                } else text("Soon",q.x+85,q.y+100,32,DARK);
            }
            if(ready>=0){
                float p=sinf(GetTime()*8)*5;
                ui(roundT,{ult.x-p,ult.y-p,ult.width+p*2,ult.height+p*2},WHITE);
                spr(wolf[2],ult.x+70,ult.y+102,66.0f/wolf[2].height,1,1,0,false,WHITE);
            }
            if(cine>=0) drawCine(star);
            if(hearts<=0){
                DrawRectangle(0,0,720,H,Fade(BLACK,0.55f));
                ui(button,{90,H*0.42f,540,170},WHITE);
                text("LAND LOST",360,H*0.42f+65,60,DARK);
                text("Tap for menu",360,H*0.42f+120,30,DARK);
            }
        }
        EndMode2D();
        EndDrawing();
    }
    CloseAudioDevice();
    CloseWindow();
    return 0;
}
