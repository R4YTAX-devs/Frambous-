#include "raylib.h"
#include <cmath>
#include <vector>
#include <algorithm>
#include "art.h"

struct Fram { int col,row; float hp,cd,energy,act,born; int kind; float ult; };
struct Zed  { int col; float y,hp,atk,hit; };
#define ZHP (level==1?22.0f:36.0f)
struct Fx   { int type; Vector2 a,b; float t; };
static std::vector<Fram> fs;
static std::vector<Zed> zs;
static std::vector<Fx> fx;
static Texture2D wolf[3], zed[3], bg, bar, card, roundT, button, walk[4], ult[4], blink, title;
static float ultCd;
static Sound buzz;
static int drag=-1, level=1, goal=20, starK;
static float cardCd[2];
static Texture2D wolfB[3], ultB[4], blinkB;
static int starC, starR;
static Font font;
static Sound bubble, zap, thud;
static float H, ms, ox, oy, spawnT, shake, cine=-1;
static int hearts, kills, screen;
static const Color DARK={96,52,24,255}, CYAN={110,230,255,255};

static float colX(int c){ const float x[3]={297,470,648}; return ox+x[c]*ms; }
static float rowY(int r){ return oy+(199+r*166)*ms; }
static bool allowed(int r){ return r>=0 && r<10 && rowY(r)>H*0.33f && rowY(r)<H-320; }

static float Clamp01(float k){ return k<0?0:k>1?1:k; }
static Texture2D paintArt(const Art& a){
    Image im=GenImageColor(a.w,a.h,BLANK);
    for(int i=0;i<a.count;i++){ Run r=a.runs[i]; ImageDrawRectangle(&im,r.x,r.y,r.n,1,{a.pal[r.c][0],a.pal[r.c][1],a.pal[r.c][2],255}); }
    Texture2D t=LoadTextureFromImage(im); UnloadImage(im); SetTextureFilter(t,TEXTURE_FILTER_BILINEAR); return t;
}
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

static float ease(float k){ k=k<0?0:k>1?1:k; return k*k*(3-2*k); }
static void drawFram(const Fram& f){
    float x=colX(f.col), y=rowY(f.row)+55, sc=140.0f/wolf[0].height, t=GetTime()+f.col+f.row*0.7f;
    bool flip=f.col==2;
    float dir=flip?-1:1;
    if(f.born<0.12f) return;
    Texture2D* W=f.kind?wolfB:wolf;
    float pop=fminf(1,(f.born-0.12f)/0.35f);
    sc*=1+sinf(pop*PI)*0.25f-(1-pop)*0.5f;
    DrawEllipse(x,y-4,50,11,Fade(BLACK,0.18f));
    if(f.ult>0){                       // ultimate form
        float br=sinf(t*9)*0.03f;
        DrawCircleGradient(x,y-50,95+sinf(t*14)*8,Fade(CYAN,0.55f),Fade(CYAN,0));
        if(f.act>=0 && f.act<0.18f) spr(ult[1],x+dir*8,y-30*sinf(f.act/0.18f*PI),170.0f/471,1.05f,0.96f,0,flip,WHITE);
        else spr(ult[0],x,y+8,170.0f/471,1-br,1+br,0,flip,WHITE);
    } else if(f.act<0){
        float br=sinf(t*3)*0.025f;
        spr(fmodf(t,3.4f)<0.16f?blinkB:W[0],x,y,sc,1-br,1+br,sinf(t*1.3f)*1.5f,flip,WHITE);
    } else if(f.act<0.1f){             // in-between: start sinking
        float k=ease(f.act/0.1f);
        spr(W[0],x-dir*5*k,y,sc,1+0.1f*k,1-0.12f*k,-dir*4*k,flip,WHITE);
    } else if(f.act<0.32f){            // crouch and charge
        float k=ease((f.act-0.1f)/0.22f);
        spr(W[1],x-dir*(5+9*k),y,sc,1.02f+0.08f*k,0.98f-0.08f*k,0,flip,WHITE);
        for(int i=0;i<5;i++){ float a=t*12+i*1.26f; DrawCircle(x+cosf(a)*55*(1-k*0.5f),y-55+sinf(a)*45*(1-k*0.5f),4,CYAN); }
    } else if(f.act<0.68f){            // stretch, fly, fall
        float k=(f.act-0.32f)/0.36f, j=sinf(k*PI), st=(1-ease(k*3))*0.14f;
        spr(W[2],x-dir*14*(1-ease(k*4))+dir*18*j,y-44*j,sc,1+st,1-st,dir*(-9+18*k),flip,WHITE);
    } else {                           // land softly and stand up
        float k=ease((f.act-0.68f)/0.22f), q=0.13f*(1-k);
        spr(k<0.5f?W[1]:W[0],x,y,sc,1+q,1-q,0,flip,WHITE);
    }
    DrawRectangleRounded({x-32,y+4,64,9},1,6,DARK);
    DrawRectangleRounded({x-30,y+6,60*fmaxf(0,f.hp)/30,5},1,6,{130,230,70,255});
}
static void drawZed(const Zed& z){
    float x=colX(z.col), y=z.y+55, sc=175.0f/zed[0].height;
    bool flip=z.col==2;
    Color c=z.hit>0?Color{255,150,150,255}:WHITE;
    DrawEllipse(x,y-4,55,12,Fade(BLACK,0.18f));
    float d=flip?-1.0f:1.0f, a=z.atk, zs_=175.0f/315;
    if(a<0){
        float step=z.y/10; int i=(int)step%4; float u=fmodf(step,1);
        spr(walk[i],x,y,zs_,1,1-sinf(u*PI)*0.025f,sinf(step*PI/2)*2.5f,flip,c);
    } else if(a<0.25f){                // plant feet, lean back
        float k=ease(a/0.25f);
        spr(walk[1],x,y,zs_,1+0.05f*k,1-0.07f*k,-d*9*k,flip,c);
    } else if(a<0.65f){                // lift the club
        float k=ease((a-0.25f)/0.4f);
        spr(zed[1],x-d*6*k,y,sc,1.04f-0.06f*k,0.95f+0.11f*k,d*(5-15*k),flip,c);
    } else if(a<0.75f){                // fast swing with a motion trail
        float k=(a-0.65f)/0.1f;
        spr(zed[1],x+d*12*k,y,sc,1,1.06f-0.1f*k,d*(-10+28*k*k),flip,c);
        DrawRing({x+d*10,y-95},78,94,flip?270.0f:-90.0f,(flip?270.0f:-90.0f)+d*130*k,24,Fade(WHITE,0.5f));
    } else if(a<1.1f){                 // impact and bounce
        float k=ease((a-0.75f)/0.35f), q=0.14f*(1-k);
        spr(zed[2],x,y,sc,1+q,1-q,0,flip,c);
        DrawRing({x+d*45,y-8},k*60,k*60+9*(1-k),0,360,32,Fade(WHITE,1-k));
    } else {                           // pull the club back up
        float k=ease((a-1.1f)/0.3f);
        spr(k<0.4f?zed[2]:walk[1],x,y,sc*(k<0.4f?1:zed[0].height/315.0f),1,0.94f+0.06f*k,d*8*(1-k),flip,c);
    }
    DrawRectangleRounded({x-30,y-190,60,9},1,6,DARK);
    DrawRectangleRounded({x-28,y-188,56*fmaxf(0,z.hp)/ZHP,5},1,6,{245,80,60,255});
}
static void bolt(Vector2 a,Vector2 b,float w){
    Vector2 p=a;
    for(int i=1;i<=8;i++){
        float k=i/8.0f, j=i<8?GetRandomValue(-20,20):0;
        Vector2 q={a.x+(b.x-a.x)*k+j,a.y+(b.y-a.y)*k};
        DrawLineEx(p,q,w*2.8f,Fade(CYAN,0.45f)); DrawLineEx(p,q,w,WHITE); p=q;
    }
}
static void reset(){ fs.clear(); zs.clear(); fx.clear(); hearts=3; kills=0; spawnT=7; cine=-1; drag=-1; ultCd=0; cardCd[0]=cardCd[1]=0; goal=level==1?20:35; }
static void kill(){
    for(size_t i=0;i<zs.size();){
        if(zs[i].hp<=0){ fx.push_back({1,{colX(zs[i].col),zs[i].y},{0,0},0}); kills++; zs.erase(zs.begin()+i); }
        else if(zs[i].y>H-270){ hearts--; shake=0.3f; zs.erase(zs.begin()+i); }
        else i++;
    }
}
static void update(float dt){
    cardCd[0]-=dt; cardCd[1]-=dt;
    spawnT-=dt;
    if(spawnT<=0){ zs.push_back({GetRandomValue(0,2),120,ZHP,-1,0}); spawnT=fmaxf(level==1?1.8f:1.2f,(level==1?4.0f:3.0f)-kills*0.09f); }
    for(auto& z:zs){
        z.hit-=dt;
        Fram* block=nullptr;
        for(auto& f:fs) if(f.col==z.col && rowY(f.row)-z.y<95 && rowY(f.row)-z.y>0) block=&f;
        if(!block){ z.atk=-1; z.y+=(level==1?34:44)*dt; continue; }
        float was=z.atk<0?0:z.atk;
        z.atk=was+dt;
        if(was<0.75f && z.atk>=0.75f){ if(block->ult<=0) block->hp-=level==1?12:17; shake=0.15f; PlaySound(thud); }
        if(z.atk>1.4f) z.atk=0;
    }
    ultCd-=dt;
    for(auto& f:fs){
        f.born+=dt; if(f.born<0.5f) continue;
        f.cd-=dt;
        if(f.ult>0){                   // close range only: two tiles, huge damage
            f.ult-=dt; f.energy=0;
            if(f.act>=0){ f.act+=dt; if(f.act>0.18f) f.act=-1; }
            if(f.cd<=0){
                for(auto& z:zs){
                    float gap=rowY(f.row)-z.y;
                    if(z.col!=f.col || gap<-30 || gap>2*166*ms) continue;
                    z.hp-=14; z.hit=0.15f; f.act=0; f.cd=0.35f; shake=0.1f;
                    fx.push_back({0,{colX(f.col),rowY(f.row)-10},{colX(z.col),z.y-10},0});
                }
            }
            if(!IsSoundPlaying(buzz)) PlaySound(buzz);
            if(f.ult<=0){ f.act=-1; f.cd=0.3f; }
            continue;
        }
        Zed* t=nullptr;
        for(auto& z:zs) if(z.col==f.col && z.y<rowY(f.row)+30 && (!t || z.y>t->y)) t=&z;
        if(f.act<0){ if(t && f.cd<=0) f.act=0; continue; }
        float was=f.act;
        f.act+=dt;
        if(was<0.46f && f.act>=0.46f && t){
            t->hp-=4; t->hit=0.12f; f.energy=fminf(1,f.energy+0.1f);
            float d=f.col==2?-1.0f:1.0f;
            fx.push_back({0,{colX(f.col)+d*54,rowY(f.row)+55-93},{colX(t->col),t->y-20},0});
            PlaySound(zap);
        }
        if(f.act>0.9f){ f.act=-1; f.cd=0.3f; }
    }
    fs.erase(std::remove_if(fs.begin(),fs.end(),[](const Fram& f){return f.hp<=0;}),fs.end());
    kill();
}
int main(int,char**){
    SetConfigFlags(FLAG_MSAA_4X_HINT|FLAG_VSYNC_HINT);
    InitWindow(0,0,"Frams");
    InitAudioDevice();
    font=LoadFontEx("font.ttf",72,0,0);
    if(font.texture.id==0) font=GetFontDefault();
    SetTextureFilter(font.texture,TEXTURE_FILTER_BILINEAR);
bg=load("map.png"); bar=load("bar.png"); card=load("card.png"); roundT=load("round.png"); button=load("button.png");
    blink=blinkB=paintArt(blink_a); title=load("title.png");
    wolf[0]=wolfB[0]=paintArt(wolf0_a); zed[0]=paintArt(zed0_a);
    wolf[1]=wolfB[1]=paintArt(wolf1_a); zed[1]=paintArt(zed1_a);
    wolf[2]=wolfB[2]=paintArt(wolf2_a); zed[2]=paintArt(zed2_a);
    ult[0]=ultB[0]=paintArt(ult0_a); walk[0]=paintArt(walk0_a);
    ult[1]=ultB[1]=paintArt(ult1_a); walk[1]=paintArt(walk1_a);
    ult[2]=ultB[2]=paintArt(ult2_a); walk[2]=paintArt(walk2_a);
    ult[3]=ultB[3]=paintArt(ult3_a); walk[3]=paintArt(walk3_a);
    bubble=tone(0,260,880,0.14f,0.6f); zap=tone(1,900,300,0.14f,0.3f); thud=tone(2,140,50,0.22f,0.7f);
    { int n=22050; short* d=(short*)MemAlloc(n*sizeof(short));
      for(int i=0;i<n;i++){ float t=i/44100.0f; float gate=fmodf(t*34,1)<0.55f?1.0f:0.15f;
        d[i]=(short)((sinf(2*PI*95*t)>0?0.5f:-0.5f)*gate*(0.6f+GetRandomValue(0,40)/100.0f)*9000); }
      Wave w={(unsigned)n,44100,16,1,d}; buzz=LoadSoundFromWave(w); UnloadWave(w); }
    float sc=GetScreenWidth()/720.0f;
    H=GetScreenHeight()/sc;
    ms=fmaxf(720.0f/bg.width,H/bg.height); ox=(720-bg.width*ms)/2; oy=(H-bg.height*ms)/2;
    Camera2D cam={{0,0},{0,0},0,sc};
    Vector2 star={0,0};

    while(!WindowShouldClose()){
        float dt=fminf(GetFrameTime(),0.033f);
        Vector2 m={GetMouseX()/sc,GetMouseY()/sc};
        bool tap=IsMouseButtonPressed(0);
        Rectangle lv1={110,H*0.71f,500,125}, lv2={110,H*0.71f+145,500,125}, ult_={560,H-375,130,130};
        int ready=-1;
        for(int i=0;i<(int)fs.size();i++) if(fs[i].energy>=1 && ultCd<=0){ ready=i; break; }

        if(screen==0){
            int pickL=tap?(CheckCollisionPointRec(m,lv1)?1:CheckCollisionPointRec(m,lv2)?2:0):0;
            if(pickL){ PlaySound(bubble); level=pickL; reset(); screen=1; }
        } else if(hearts<=0 || kills>=goal){
            if(tap){ PlaySound(bubble); screen=0; }
        } else if(cine>=0){
            float was=cine; cine+=dt;
            if(was<2.1f && cine>=2.1f){ PlaySound(thud); PlaySound(zap); shake=0.6f; for(auto& z:zs) z.hp=0; kill(); }
            if(cine>3.5f) cine=-1;
        } else {
            if(tap){
                if(ready>=0 && CheckCollisionPointRec(m,ult_)){
                    fs[ready].energy=0; ultCd=8; fs[ready].ult=8; fs[ready].act=-1; fs[ready].cd=0;
                    shake=0.4f; PlaySound(buzz);
                } else for(int i=0;i<1;i++) if(CheckCollisionPointRec(m,{20+i*172.0f,H-230,170,215}) && cardCd[i]<=0){ drag=i; PlaySound(bubble); }
            }
            if(drag>=0 && IsMouseButtonReleased(0)){
                int k=drag; drag=-1;
                for(int c=0;c<3;c++) for(int r=0;r<10;r++){
                    if(!allowed(r) || fabsf(m.x-colX(c))>84*ms || fabsf(m.y-rowY(r))>83*ms) continue;
                    bool free=true;
                    for(auto& f:fs) if(f.col==c && f.row==r) free=false;
                    if(free && cardCd[k]<=0){
                        fs.push_back({c,r,30,0.2f,0,-1,0,k}); cardCd[k]=7; shake=0.3f; PlaySound(thud);
                        fx.push_back({2,{colX(c),rowY(r)+45},{0,0},0});
                    }
                }
            }
            if(cine<0) update(dt);
        }
        if(cine<0) for(auto& f:fx) f.t+=dt;
        fx.erase(std::remove_if(fx.begin(),fx.end(),[](const Fx& f){return f.t>(f.type==0?0.18f:0.5f);}),fx.end());
        shake=fmaxf(0,shake-dt);
        cam.offset={0,0};
        if(shake>0) cam.offset={(float)GetRandomValue(-8,8),(float)GetRandomValue(-8,8)};

        BeginDrawing();
        ClearBackground({40,130,60,255});
        BeginMode2D(cam);
        ui(bg,{ox,oy,bg.width*ms,bg.height*ms},WHITE);
        if(screen==0){
            float ts=fmaxf(720.0f/title.width,H/title.height);
            ui(title,{(720-title.width*ts)/2,H-title.height*ts,title.width*ts,title.height*ts},WHITE);
            ui(bar,{60,H*0.1f,600,160},WHITE);
            text("FRAMS",360,H*0.1f+78,100,DARK);
            for(int i=0;i<2;i++){
                Rectangle q=i?lv2:lv1;
                ui(button,q,WHITE);
                text(i?"PLAY LEVEL 2":"PLAY LEVEL 1",360,q.y+q.height/2,46,DARK);
            }
        } else {
            if(drag>=0) for(int c=0;c<3;c++) for(int r=0;r<10;r++) if(allowed(r))
                DrawRectangleRounded({colX(c)-70*ms,rowY(r)-70*ms,140*ms,140*ms},0.25f,8,Fade(WHITE,fabsf(m.x-colX(c))<84*ms && fabsf(m.y-rowY(r))<83*ms?0.55f:0.18f));
            std::vector<std::pair<float,int>> order;
            for(int i=0;i<(int)fs.size();i++) order.push_back({rowY(fs[i].row),i});
            for(int i=0;i<(int)zs.size();i++) order.push_back({zs[i].y,-1-i});
            std::sort(order.begin(),order.end());
            for(auto& f:fs) if(f.ult>0){       // charged lane
                float x=colX(f.col), y=rowY(f.row), top=y-2*166*ms;
                DrawRectangleRounded({x-70*ms,top,140*ms,y-top},0.3f,8,Fade(CYAN,0.2f));
                bolt({x-60*ms,y},{x-60*ms,top},3); bolt({x+60*ms,y},{x+60*ms,top},3);
                bolt({x-60*ms,top},{x+60*ms,top},6);
            }
            for(auto& o:order) if(o.second>=0){ Fram& f=fs[o.second]; drawFram(f); } else drawZed(zs[-1-o.second]);
            for(auto& f:fx){
                if(f.type==0) bolt(f.a,f.b,5);
                else if(f.type==2){
                    float k=f.t/0.5f;
                    DrawRing(f.a,k*130,k*130+14*(1-k),0,360,40,Fade(WHITE,1-k));
                    for(int i=0;i<14;i++){ float a=i*0.45f; DrawCircle(f.a.x+cosf(a)*120*k,f.a.y+sinf(a)*55*k,20*(1-k),Fade({255,245,200,255},1-k)); }
                    if(k<0.35f) bolt({f.a.x,f.a.y-420},f.a,10);
                }
                else for(int i=0;i<8;i++){ float k=f.t/0.45f; DrawCircle(f.a.x+cosf(i*0.79f)*85*k,f.a.y+sinf(i*0.79f)*85*k,13*(1-k),{200,255,130,255}); }
            }
            ui(bar,{40,50,640,100},WHITE);
            text(TextFormat("Level %d     Hearts %d     %d / %d",level,hearts,kills,goal),360,98,32,DARK);
            for(int i=0;i<4;i++){
                Rectangle q={20+i*172.0f,H-230,170,215};
                if(i==drag) q.y-=20;
                ui(card,q,i<1?WHITE:Color{190,180,170,255});
                if(i<1){
                    spr(i?wolfB[0]:wolf[0],q.x+92,q.y+145,105.0f/wolf[0].height,1,1,0,false,WHITE);
                    text(i?"Voltail II":"Voltail",q.x+85,q.y+163,26,DARK);
                    text(cardCd[i]>0?TextFormat("wait %d",(int)cardCd[i]+1):"drag me",q.x+85,q.y+192,22,DARK);
                    if(cardCd[i]>0) DrawRectangleRounded({q.x+10,q.y+10,q.width-20,(q.height-20)*cardCd[i]/7},0.2f,6,Fade(BLACK,0.45f));
                } else text("Soon",q.x+85,q.y+100,32,DARK);
            }
            if(drag>=0) spr(drag?wolfB[0]:wolf[0],m.x,m.y+30,150.0f/wolf[0].height,1,1,sinf(GetTime()*14)*5,false,Fade(WHITE,0.85f));
            if(ready>=0){
                float p=sinf(GetTime()*8)*5;
                ui(roundT,{ult_.x-p,ult_.y-p,ult_.width+p*2,ult_.height+p*2},WHITE);
                spr((fs[ready].kind?wolfB:wolf)[2],ult_.x+70,ult_.y+102,66.0f/wolf[2].height,1,1,0,false,WHITE);
            }
            if(hearts<=0 || kills>=goal){
                DrawRectangle(0,0,720,H,Fade(BLACK,0.55f));
                ui(button,{90,H*0.42f,540,170},WHITE);
                text(hearts<=0?"LAND LOST":"YOU WIN!",360,H*0.42f+65,60,DARK);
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
