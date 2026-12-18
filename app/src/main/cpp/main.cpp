#include "raylib.h"
#include <cmath>
#include <vector>
#include <algorithm>
#include "art.h"
#include "art2.h"

struct Fram { int col,row; float hp,cd,energy,act,born; int kind; float ult; float tx,ty,tf,ucd; int face; float mhp; };
struct Zed  { int col; float y,hp,atk,hit,age; };
#define ZHP (level==1?22.0f:36.0f)
#define ULT_TIME 10.0f      // seconds of rampage after the transform
#define ULT_FORM 1.3f       // transform: charge, burst, settle
#define ULT_FRAM_CD 60.0f   // each Fram: seconds before it can use its ultimate again
#define ULT_ALL_CD 30.0f    // whole team: seconds before ANY Fram can start another ultimate
#define ULT_CHARGE 0.05f    // energy per hit (1.0 = ready), so about 20 hits
struct Fx   { int type; Vector2 a,b; float t; };
static std::vector<Fram> fs;
static std::vector<Zed> zs;
static std::vector<Fx> fx;
static Texture2D wolf[3], bg, bar, card, roundT, button, ult[4], blink, title;
static float ultCd;
static Sound buzz;
static int drag=-1, level=1, goal=20, starK;
static float cardCd[4];
static Texture2D wolfB[3], ultB[4], blinkB;
static int starC, starR;
static Font font;
static Sound bubble, zap, thud, whoosh;
static float H, ms, ox, oy, spawnT, shake, cine=-1;
static int hearts, kills, screen;
static float scrT;
static void go(int s){ screen=s; scrT=0; }
static const Color DARK={96,52,24,255}, CYAN={110,230,255,255};

static float colX(int c){ const float x[3]={297,470,648}; return ox+x[c]*ms; }
static float rowY(int r){ return oy+(199+r*166)*ms; }
static bool allowed(int r){ return r>=0 && r<10 && rowY(r)>H*0.33f && rowY(r)<H-320; }

static float Clamp01(float k){ return k<0?0:k>1?1:k; }
static Texture2D paintArt(const Art& a){
    Image im=GenImageColor(a.w,a.h,BLANK);
    Color* px=(Color*)im.data;
    for(int i=0;i<a.count;i++){ Run r=a.runs[i]; Color c={a.pal[r.c][0],a.pal[r.c][1],a.pal[r.c][2],255}; Color* p=px+(size_t)r.y*a.w+r.x; for(int j=0;j<r.n;j++) p[j]=c; }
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
        if(kind==3) v=((GetRandomValue(0,200)-100)/100.0f)*0.7f+v*0.3f;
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
static float easeBack(float k){ k=k<0?0:k>1?1:k; float c=1.70158f; return 1+(c+1)*powf(k-1,3)+c*powf(k-1,2); }
static void bolt(Vector2 a,Vector2 b,float w);
// Rampage lunge: ground offset from the Fram's tile at time a of its attack (back-step, dash, hold, return).
static Vector2 rampOffAt(const Fram& f,float a){
    float vx=f.tx-colX(f.col), vy=f.ty-(rowY(f.row)+55);
    float len=sqrtf(vx*vx+vy*vy), ux=len>1?vx/len:0, uy=len>1?vy/len:0;
    float bx=-ux*14, by=-uy*8;
    if(a<0.2f){ float k=ease(a/0.2f); return {bx*k,by*k}; }
    if(a<0.42f){ float k=(a-0.2f)/0.22f, e=k*k; return {bx+(vx-bx)*e,by+(vy-by)*e}; }
    if(a<0.58f) return {vx,vy};
    float k=ease((a-0.58f)/0.42f); return {vx*(1-k),vy*(1-k)};
}
// ================= v8: Blazey, Mossback and the new zombie =================
struct Spr { Texture2D t; float ax; };            // ax = feet-centre of the sprite (fraction of its width)
static Spr dr[23], tu[18], zb[12];
static Spr* SETS[3]={nullptr,dr,tu};
static const bool NL[3]={false,true,false};       // does the drawn sheet face left? (only Blazey)
static const Color GLOW[3]={{110,230,255,255},{255,150,50,255},{130,255,90,255}};
static float KSC[3];
static const float ATKD[3]={0.9f,1.0f,1.15f};     // attack length
static const float ATKH[3]={0.46f,0.56f,0.70f};   // moment the hit lands (matches the impact frame)
static const float MAXHP[3]={30,26,48};
static const float SHW[3]={50,56,68};
static const char* NAMES[3]={"Voltail","Blazey","Mossback"};

static void sp2(const Spr& s,float x,float y,float sc,float sx,float sy,float rot,bool flip,Color c,float oy=1){
    Rectangle src={0,0,flip?-(float)s.t.width:(float)s.t.width,(float)s.t.height};
    float w=s.t.width*sc*sx, h=s.t.height*sc*sy;
    Rectangle dst={x,y-(1-oy)*h,w,h};
    DrawTexturePro(s.t,src,dst,{w*(flip?1-s.ax:s.ax),h*oy},rot,c);
}
// In-between: B fades in over A, A only fades out in the second half, so the body never goes see-through.
static void sp2x(const Spr& A,const Spr& B,float k,float x,float y,float sc,float sx,float sy,float rot,bool flip,Color c,float oy=1){
    if(k<=0.001f){ sp2(A,x,y,sc,sx,sy,rot,flip,c,oy); return; }
    Color ca=c, cb=c;
    ca.a=(unsigned char)(c.a*(1-fmaxf(0,2*k-1))); cb.a=(unsigned char)(c.a*k);
    sp2(A,x,y,sc,sx,sy,rot,flip,ca,oy); sp2(B,x,y,sc,sx,sy,rot,flip,cb,oy);
}
struct PK{ float t,dx,dy,rot,sx,sy; };            // pose key: time, offset, lean, squash/stretch
static PK poseAt(const PK* K,int n,float a){
    if(a<=K[0].t) return K[0];
    if(a>=K[n-1].t) return K[n-1];
    int i=0; while(i<n-2 && a>=K[i+1].t) i++;
    float k=(a-K[i].t)/(K[i+1].t-K[i].t), e=k*0.5f+ease(k)*0.5f;
    PK r; r.t=a;
    r.dx=K[i].dx+(K[i+1].dx-K[i].dx)*e; r.dy=K[i].dy+(K[i+1].dy-K[i].dy)*e; r.rot=K[i].rot+(K[i+1].rot-K[i].rot)*e;
    r.sx=K[i].sx+(K[i+1].sx-K[i].sx)*e; r.sy=K[i].sy+(K[i+1].sy-K[i].sy)*e;
    return r;
}
// Which drawn frame is showing at time a, and how far the next one has faded in (k).
static void seqAt(const float* T,int n,float a,float bw,int& s,float& k){
    s=n-1; for(int i=0;i<n;i++) if(a<T[i+1]){ s=i; break; }
    k=0; if(s<n-1){ float end=T[s+1]; if(a>end-bw) k=ease((a-(end-bw))/bw); }
}
struct UD{ int stand,dash,impact,hop,crouch,land,nseq; int seq[8]; };
static const UD UDS[3]={ {0,0,0,0,0,0,0,{0}},
    {17,18,20,18,21,22,7,{0,12,13,14,15,16,17}},     // Blazey: Inferno
    {12,17,14,15,16,13,7,{0,7,8,14,15,13,12}} };     // Mossback: Overgrowth
static void drawBars(const Fram& f,float x,float y){
    DrawRectangleRounded({x-32,y+4,64,9},1,6,DARK);
    DrawRectangleRounded({x-30,y+6,60*fmaxf(0,f.hp)/f.mhp,5},1,6,{130,230,70,255});
    DrawRectangleRounded({x-32,y+15,64,8},1,6,DARK);       // ultimate energy / rampage time
    if(f.ult>0) DrawRectangleRounded({x-30,y+17,60*Clamp01(f.ult/ULT_TIME),4},1,6,GLOW[f.kind]);
    else DrawRectangleRounded({x-30,y+17,60*Clamp01(f.energy),4},1,6,f.energy>=1?(f.ucd>0?Color{150,150,150,255}:Color{255,225,90,255}):Color{90,200,255,255});
}
static void icon(int k,float cx,float by,float h,float rot,Color c){
    if(k==0) spr(wolf[0],cx,by,h/wolf[0].height,1,1,rot,false,c);
    else { const Spr& s=SETS[k][0]; sp2(s,cx,by,h/s.t.height,1,1,rot,NL[k],c); }
}
static void drawFramX(const Fram& f){
    const int K=f.kind; Spr* S=SETS[K]; const UD& U=UDS[K];
    float x=colX(f.col), y=rowY(f.row)+55, t=GetTime()+f.col+f.row*0.7f;
    bool wl=f.col==2; float dir=wl?-1:1; bool fl=(wl!=NL[K]);
    float sc=KSC[K]; Color gc=GLOW[K];
    if(f.born<0.5f){                       // walk in from the side: 4-frame walk cycle, dust kicked up behind
        float p=f.born/0.5f, e=1-(1-p)*(1-p), off=-dir*150*(1-e);
        float u=f.born*9.0f; int i=((int)u)%4; float fr=u-floorf(u);
        float kk=ease(Clamp01((fr-0.55f)/0.45f)), hop=fabsf(sinf(u*PI))*5*(1-p*0.5f);
        DrawEllipse(x+off,y-4,SHW[K],11,Fade(BLACK,0.18f));
        for(int j=0;j<4;j++) DrawCircle(x+off-dir*(14+j*20),y-6-j*3,6+j*3,Fade({225,205,170,255},Clamp01(1-j*0.28f)*(1-p)*0.6f));
        sp2x(S[2+i],S[2+(i+1)%4],kk,x+off,y-hop,sc,1,1,dir*2,fl,WHITE);
        drawBars(f,x+off,y); return;
    }
    Vector2 ro=(f.ult>0&&f.tf<=0&&f.act>=0)?rampOffAt(f,f.act):Vector2{0,0};
    DrawEllipse(x+ro.x,y-4+ro.y,SHW[K],11,Fade(BLACK,0.18f));
    float land=f.born<0.7f?0.12f*(1-ease((f.born-0.5f)/0.2f)):0;
    if(f.ult>0){
        bool fLeft=f.face?f.face==2:wl; bool uf=(fLeft!=NL[K]); float ud=fLeft?-1:1, us=sc;
        if(f.tf>0){                        // transform: charge, burst through the drawn frames, settle
            float p=1-f.tf/ULT_FORM;
            DrawCircleGradient(x,y-50,70+p*70+sinf(t*30)*6,Fade(gc,0.2f+0.45f*p),Fade(gc,0));
            if(p<0.25f){
                float k=ease(p/0.25f); Color tc={(unsigned char)(255-(255-gc.r)*0.35f*k),(unsigned char)(255-(255-gc.g)*0.35f*k),(unsigned char)(255-(255-gc.b)*0.35f*k),255};
                sp2(S[0],x+sinf(t*70)*3*k,y,sc,1.02f+0.1f*k,0.98f-0.1f*k,0,fl,tc);
                for(int i=0;i<8;i++){ float a=t*11+i*0.785f, r=95*(1-k)+18; DrawCircle(x+cosf(a)*r,y-55+sinf(a)*r*0.7f,4,gc); }
            } else {
                float q=Clamp01((p-0.25f)/0.65f), u=q*(U.nseq-1); int s=(int)u; if(s>U.nseq-2) s=U.nseq-2; float fr=u-s;
                float kk=ease(Clamp01((fr-0.55f)/0.45f)), pl=sinf(fr*PI);
                sp2x(S[U.seq[s]],S[U.seq[s+1]],kk,x,y+6,us,1+0.06f*pl,1-0.05f*pl,0,uf,WHITE);
            }
        } else {
            float a=f.act, br=sinf(t*9)*0.03f;
            DrawCircleGradient(x+ro.x,y-50+ro.y,110+sinf(t*7)*10,Fade(gc,0.5f+0.15f*sinf(t*6)),Fade(gc,0));
            for(int i=0;i<5;i++){ float b=t*3+i*1.257f; DrawCircle(x+ro.x+cosf(b)*68,y-62+ro.y+sinf(b)*42,3,Fade(WHITE,0.8f)); }
            if(K==1) for(int i=0;i<6;i++){ float ph=fmodf(t*0.9f+i*0.17f,1.0f); DrawCircle(x+ro.x+sinf(i*2.1f+t)*50,y-20+ro.y-ph*110,4*(1-ph)+1,Fade({255,190,60,255},1-ph)); }
            else for(int i=0;i<6;i++){ float b=t*2.2f+i*1.047f; DrawRectanglePro({x+ro.x+cosf(b)*74,y-55+ro.y+sinf(b)*34,12,6},{6,3},b*80,Fade({120,220,70,255},0.9f)); }
            if(a<0) sp2(S[U.stand],x,y+6,us,1-br,1+br,0,uf,WHITE);
            else if(a<0.2f){                // anticipation: crouch, lean back, gather
                float k=ease(a/0.2f);
                sp2x(S[U.stand],S[U.crouch],k,x+ro.x,y+6+ro.y,us,1+0.12f*k,1-0.14f*k,-ud*7*k,uf,WHITE);
                for(int i=0;i<6;i++){ float b=t*14+i*1.05f, r=90*(1-k)+20; DrawCircle(x+cosf(b)*r,y-55+sinf(b)*r*0.6f,4,gc); }
            } else if(a<0.42f){             // dash with a trail
                float k=(a-0.2f)/0.22f, vx=f.tx-colX(f.col), vy=f.ty-(rowY(f.row)+55);
                float rot=ud*atan2f(vy,fabsf(vx))*57.3f*0.5f;
                for(int g=3;g>=1;g--){ Vector2 og=rampOffAt(f,fmaxf(0.2f,a-0.035f*g)); sp2(S[U.dash],x+og.x,y+og.y,us,1.1f,0.94f,rot,uf,Fade(gc,0.3f/g)); }
                sp2(S[U.dash],x+ro.x,y+ro.y,us,1.1f+0.08f*k,0.94f-0.06f*k,rot,uf,WHITE);
            } else if(a<0.58f){             // impact: heavy squash
                float k=(a-0.42f)/0.16f, q=0.16f*(1-ease(k));
                sp2(S[U.impact],x+ro.x,y+6+ro.y,us,1+q*1.2f,1-q,0,uf,WHITE);
            } else {                        // hop back and land
                float k=(a-0.58f)/0.42f, hop=sinf(k*PI)*26;
                if(k<0.6f) sp2(S[U.hop],x+ro.x,y+ro.y-hop,us,1,1,-ud*6,uf,WHITE);
                else { float kk=ease((k-0.6f)/0.4f), q=0.12f*(1-kk); sp2x(S[U.land],S[U.stand],kk,x+ro.x,y+6+ro.y-hop,us,1+q,1-q,0,uf,WHITE); }
            }
        }
    } else if(f.act<0){
        float br=sinf(t*3)*0.025f; bool bl=fmodf(t,3.4f)<0.16f;      // blink swaps only the eye patch, same canvas
        sp2(S[bl?1:0],x,y,sc,1-br+land,1+br-land,sinf(t*1.3f)*1.2f,fl,WHITE);
    } else {                               // attack: ready, wind-up, peak, swing, impact, recover, idle
        float a=f.act;
        static const float TB[]={0,.14f,.34f,.50f,.64f,.80f,.92f,1.0f}, TT[]={0,.15f,.35f,.52f,.70f,.86f,1.0f,1.15f};
        static const int FB[]={6,7,8,9,10,11,0}, FT[]={6,7,8,9,10,11,0};
        static const PK PB[]={{0,0,0,0,1,1},{.14f,-3,0,-3,1.05f,.95f},{.34f,-8,0,-7,1.07f,.92f},{.50f,-4,0,-3,1.03f,.99f},{.58f,16,0,4,.98f,1.05f},{.72f,12,0,2,1.06f,.94f},{.86f,3,0,0,1.02f,.98f},{1.0f,0,0,0,1,1}};
        static const PK PT[]={{0,0,0,0,1,1},{.15f,-4,0,-2,1.04f,.95f},{.35f,-10,0,-6,1.08f,.90f},{.45f,-6,-18,0,.96f,1.10f},{.52f,0,-26,0,.95f,1.08f},{.60f,10,-6,0,1,1},{.70f,18,0,0,1.14f,.86f},{.80f,14,0,0,1.04f,.97f},{.92f,4,0,0,1,1},{1.15f,0,0,0,1,1}};
        const float* T=K==1?TB:TT; const int* F=K==1?FB:FT; const PK* P=K==1?PB:PT; int np=K==1?8:10;
        int s; float k; seqAt(T,7,a,0.05f,s,k);
        PK p=poseAt(P,np,a);
        int ia=F[s], ib=F[s<6?s+1:6];
        if(K==2 && a>0.45f && a<0.70f){    // Mossback curls up and spins; two full turns land exactly on the smash frame
            float sp=Clamp01((a-0.45f)/0.25f), rot=dir*720*ease(sp);
            sp2(S[a<0.52f?8:9],x+dir*p.dx,y+p.dy,sc,p.sx,p.sy,rot,fl,WHITE,0.5f);
            for(int i=0;i<5;i++){ float b=t*9+i*1.257f; DrawRectanglePro({x+dir*p.dx+cosf(b)*62,y+p.dy-45+sinf(b)*30,12,6},{6,3},b*70,Fade({120,220,70,255},0.85f)); }
        } else sp2x(S[ia],S[ib],k,x+dir*p.dx,y+p.dy,sc,p.sx,p.sy,dir*p.rot,fl,WHITE);
        if(K==1 && a>0.14f && a<0.62f){    // gather fire at the mouth, flare as it breathes
            float g=a<0.5f?ease((a-0.14f)/0.36f):1-ease((a-0.5f)/0.12f);
            Vector2 mp={x+dir*(58+p.dx),y-62};
            DrawCircleGradient(mp.x,mp.y,16+22*g,Fade({255,190,60,255},0.75f*g),Fade({255,90,20,255},0));
            if(a<0.5f) for(int i=0;i<5;i++){ float b=t*13+i*1.26f, r=48*(1-g)+8; DrawCircle(mp.x+cosf(b)*r,mp.y+sinf(b)*r*0.7f,3,Fade({255,210,90,255},0.9f)); }
        }
    }
    drawBars(f,x,y);
}
static void drawZed(const Zed& z){
    float x=colX(z.col), y=z.y+55, sc=175.0f/285.0f, a=z.atk;
    bool flip=z.col==2; float d=flip?-1.0f:1.0f;
    Color c=z.hit>0?Color{255,150,150,255}:WHITE;
    DrawEllipse(x,y-4,55,12,Fade(BLACK,0.18f));
    if(z.age<0.45f){                       // arrives standing, drops in with a bounce
        float k=easeBack(Clamp01(z.age/0.45f));
        sp2(zb[0],x,y,sc*(0.7f+0.3f*k),1,1,0,flip,c);
    } else if(z.hit>0){                    // flinch
        float k=Clamp01(z.hit/0.18f);
        sp2(zb[1],x-d*10*k,y,sc,1+0.05f*k,1-0.05f*k,-d*7*k,flip,c);
    } else if(a<0){                        // walk cycle, 4 frames cross-faded, planted on each step
        float step=z.y/10; int i=((int)step)%4; float u=step-floorf(step);
        float kk=ease(Clamp01((u-0.65f)/0.35f)), bob=sinf(u*PI)*3;
        sp2x(zb[2+i],zb[2+(i+1)%4],kk,x,y-bob,sc,1,1-sinf(u*PI)*0.02f,d*sinf(step*PI/2)*1.5f,flip,c);
    } else {                               // ready, wind-up, peak, swing, impact, recover
        static const float T[]={0,.2f,.4f,.58f,.70f,.90f,1.15f,1.4f}; static const int F[]={6,7,8,9,10,11,0};
        static const PK P[]={{0,0,0,0,1,1},{.2f,-4,0,-4,1.02f,.97f},{.4f,-8,0,-7,.97f,1.05f},{.58f,-6,0,-5,.97f,1.06f},{.66f,8,0,6,1.03f,.95f},{.75f,12,0,4,1.08f,.92f},{.9f,6,0,1,1.02f,.98f},{1.15f,0,0,0,1,1},{1.4f,0,0,0,1,1}};
        int s; float k; seqAt(T,7,a,0.05f,s,k);
        PK p=poseAt(P,9,a);
        sp2x(zb[F[s]],zb[F[s<6?s+1:6]],k,x+d*p.dx,y,sc,p.sx,p.sy,d*p.rot,flip,c);
        if(a>=0.58f && a<0.72f){ float q=(a-0.58f)/0.14f; DrawRing({x+d*10,y-95},78,94,flip?270.0f:-90.0f,(flip?270.0f:-90.0f)+d*130*q,24,Fade(WHITE,0.5f)); }
        if(a>=0.72f && a<1.1f){ float q=ease((a-0.72f)/0.38f); DrawRing({x+d*45,y-8},q*60,q*60+9*(1-q),0,360,32,Fade(WHITE,1-q)); }
    }
    DrawRectangleRounded({x-30,y-205,60,9},1,6,DARK);
    DrawRectangleRounded({x-28,y-203,56*fmaxf(0,z.hp)/ZHP,5},1,6,{245,80,60,255});
}
static void drawFram(const Fram& f){
    if(f.kind>0){ drawFramX(f); return; }
    float x=colX(f.col), y=rowY(f.row)+55, sc=140.0f/wolf[0].height, t=GetTime()+f.col+f.row*0.7f;
    bool flip=f.col==2;
    float dir=flip?-1:1;
    if(f.born<0.12f) return;
    Texture2D* W=f.kind?wolfB:wolf;
    float pop=fminf(1,(f.born-0.12f)/0.35f);
    sc*=1+sinf(pop*PI)*0.25f-(1-pop)*0.5f;
    Vector2 ro=(f.ult>0&&f.tf<=0&&f.act>=0)?rampOffAt(f,f.act):Vector2{0,0};
    DrawEllipse(x+ro.x,y-4+ro.y,50,11,Fade(BLACK,0.18f));
    if(f.ult>0){                       // ultimate: transform, then rampage
        Texture2D* U=f.kind?ultB:ult;
        bool uf=f.face?f.face==2:flip; float ud=uf?-1:1, us=170.0f/471;
        if(f.tf>0){                    // charge, burst, roar, settle
            float p=1-f.tf/ULT_FORM;
            DrawCircleGradient(x,y-50,70+p*70+sinf(t*30)*6,Fade(CYAN,0.2f+0.45f*p),Fade(CYAN,0));
            if(p<0.4f){
                float k=ease(p/0.4f); Color tc={(unsigned char)(255-100*k),(unsigned char)(255-30*k),255,255};
                spr(W[1],x+sinf(t*70)*3*k,y,sc,1.02f+0.1f*k,0.98f-0.1f*k,0,flip,tc);
                for(int i=0;i<8;i++){ float a=t*11+i*0.785f, r=95*(1-k)+18; DrawCircle(x+cosf(a)*r,y-55+sinf(a)*r*0.7f,4,CYAN); }
            } else if(p<0.62f){ float k=ease((p-0.4f)/0.22f); spr(U[2],x,y+8,us,1+0.18f*(1-k),1-0.1f*(1-k),0,uf,WHITE); }
            else if(p<0.82f){ float k=ease((p-0.62f)/0.2f), q=0.16f*(1-k); spr(U[3],x,y+8,us,1+q,1-q,0,uf,WHITE); }
            else { float k=ease((p-0.82f)/0.18f), q=0.08f*(1-k); spr(U[0],x,y+8,us,1+q,1-q,0,uf,WHITE); }
        } else {
            float a=f.act, br=sinf(t*9)*0.03f;
            DrawCircleGradient(x+ro.x,y-50+ro.y,110+sinf(t*7)*10,Fade(CYAN,0.5f+0.15f*sinf(t*6)),Fade(CYAN,0));
            float sa=floorf(t*6)*2.3f, px=x+ro.x+cosf(sa)*55, py=y-40+ro.y+sinf(sa*1.7f)*30;
            bolt({px,py},{px+cosf(sa*3)*35,py+sinf(sa*3)*35},2.5f);
            for(int i=0;i<5;i++){ float b=t*3+i*1.257f; DrawCircle(x+ro.x+cosf(b)*68,y-62+ro.y+sinf(b)*42,3,Fade(WHITE,0.8f)); }
            if(a<0) spr(U[0],x,y+8,us,1-br,1+br,0,uf,WHITE);
            else if(a<0.2f){                   // anticipation: crouch, lean back, gather
                float k=ease(a/0.2f);
                spr(U[0],x+ro.x,y+8+ro.y,us,1+0.14f*k,1-0.16f*k,-ud*7*k,uf,WHITE);
                for(int i=0;i<6;i++){ float b=t*14+i*1.05f, r=90*(1-k)+20; DrawCircle(x+cosf(b)*r,y-55+sinf(b)*r*0.6f,4,CYAN); }
            } else if(a<0.42f){                // dash with a trail
                float k=(a-0.2f)/0.22f, vx=f.tx-colX(f.col), vy=f.ty-(rowY(f.row)+55);
                float rot=ud*atan2f(vy,fabsf(vx))*57.3f*0.5f;
                for(int g=3;g>=1;g--){ Vector2 og=rampOffAt(f,fmaxf(0.2f,a-0.035f*g)); spr(U[1],x+og.x,y+og.y,us,1.1f,0.94f,rot,uf,Fade(CYAN,0.3f/g)); }
                spr(U[1],x+ro.x,y+ro.y,us,1.12f+0.08f*k,0.92f-0.06f*k,rot,uf,WHITE);
            } else if(a<0.58f){                // impact: heavy squash
                float k=(a-0.42f)/0.16f, q=0.18f*(1-ease(k));
                spr(U[3],x+ro.x,y+8+ro.y,us,1+q*1.2f,1-q,0,uf,WHITE);
            } else {                           // hop back and land
                float k=(a-0.58f)/0.42f, hop=sinf(k*PI)*26;
                if(k<0.6f) spr(U[1],x+ro.x,y+ro.y-hop,us,1,1,-ud*6,uf,WHITE);
                else { float kk=ease((k-0.6f)/0.4f), q=0.14f*(1-kk); spr(U[0],x+ro.x,y+8+ro.y-hop,us,1+q,1-q,0,uf,WHITE); }
            }
        }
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
    drawBars(f,x,y);
}
static void bolt(Vector2 a,Vector2 b,float w){
    Vector2 p=a;
    for(int i=1;i<=8;i++){
        float k=i/8.0f, j=i<8?GetRandomValue(-20,20):0;
        Vector2 q={a.x+(b.x-a.x)*k+j,a.y+(b.y-a.y)*k};
        DrawLineEx(p,q,w*2.8f,Fade(CYAN,0.45f)); DrawLineEx(p,q,w,WHITE); p=q;
    }
}
// Pop-in button: grows with an overshoot, then (optionally) pulses.
static void bigBtn(Rectangle q,const char* label,float size,float k,float T,float pulse){
    float s=easeBack(k); if(k>=1) s*=1+pulse*sinf(T*4);
    float a=Clamp01(k*3);
    Rectangle r={q.x+q.width*(1-s)/2,q.y+q.height*(1-s)/2,q.width*s,q.height*s};
    ui(button,r,Fade(WHITE,a)); text(label,q.x+q.width/2,q.y+q.height/2,size*s,Fade(DARK,a));
}
static void fit(const char* s,float x,float y,float maxW,float size,Color c){
    Vector2 m=MeasureTextEx(font,s,size,1); if(m.x>maxW) size*=maxW/m.x;
    DrawTextEx(font,s,{x,y},size,1,c);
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
        z.hit-=dt; z.age+=dt;
        if(z.age<0.45f){ z.atk=-1; continue; }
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
        float wasB=f.born; f.born+=dt;
        if(f.kind>0 && wasB<0.5f && f.born>=0.5f){ fx.push_back({6,{colX(f.col),rowY(f.row)+55},{0,0},0}); shake=fmaxf(shake,0.12f); PlaySound(thud); }
        if(f.born<0.5f) continue;
        f.cd-=dt;
        f.ucd-=dt;
        if(f.ult>0){                   // rampage: glow, then lunge at zombies that come near
            f.energy=0;
            if(f.tf>0){                // transform, cannot be hurt
                float was=f.tf; f.tf-=dt;
                if(was>ULT_FORM*0.6f && f.tf<=ULT_FORM*0.6f){
                    shake=0.5f; PlaySound(thud); PlaySound(zap);
                    fx.push_back({3,{colX(f.col),rowY(f.row)+30},{(float)f.kind,0},0});
                }
                continue;
            }
            f.ult-=dt;
            if(f.ult<=0 && f.act>=0) f.ult=0.001f;      // finish the swing first
            if(f.act>=0){
                float was=f.act; f.act+=dt;
                if(was<0.2f && f.act>=0.2f) PlaySound(zap);
                if(was<0.42f && f.act>=0.42f){          // impact: big damage around the landing spot
                    for(auto& z:zs){
                        float dx=colX(z.col)-f.tx, dy=z.y+55-f.ty;
                        if(sqrtf(dx*dx+dy*dy)>150) continue;
                        z.hp-=24; z.hit=0.2f; z.y=fmaxf(100,z.y-28);
                    }
                    shake=0.35f; PlaySound(thud);
                    fx.push_back({3,{f.tx,f.ty-20},{(float)f.kind,0},0});
                }
                if(f.act>=1.0f){ f.act=-1; f.cd=0.25f; }
            } else if(f.ult>1.0f && f.cd<=0){
                float hx=colX(f.col), hy=rowY(f.row)+55, R=2.3f*166*ms, bd=1e9f; Zed* best=nullptr;
                for(auto& z:zs){
                    if(z.y>rowY(f.row)+60) continue;
                    float dx=colX(z.col)-hx, dy=z.y+55-hy, d=sqrtf(dx*dx+dy*dy);
                    if(d<R && d<bd){ bd=d; best=&z; }
                }
                if(best){
                    float zx=colX(best->col), zy=best->y+55, vx=zx-hx, vy=zy-hy, len=fmaxf(1,sqrtf(vx*vx+vy*vy)), m=fmaxf(0,len-70);
                    f.tx=hx+vx/len*m; f.ty=hy+vy/len*m; f.act=0;
                    f.face=zx<hx-5?2:zx>hx+5?1:(f.col==2?2:1);
                }
            }
            if(f.ult<=0){              // rampage over
                f.ult=0; f.act=-1; f.cd=0.3f; f.tf=0;
                fx.push_back({3,{colX(f.col),rowY(f.row)+30},{(float)f.kind,0},0});
            }
            continue;
        }
        Zed* t=nullptr;
        for(auto& z:zs) if(z.col==f.col && z.y<rowY(f.row)+30 && (!t || z.y>t->y)) t=&z;
        if(t && f.kind==2 && rowY(f.row)-t->y>190) t=nullptr;      // Mossback fights up close
        if(f.act<0){ if(t && f.cd<=0) f.act=0; continue; }
        float was=f.act, Hh=ATKH[f.kind];
        f.act+=dt;
        if(was<Hh && f.act>=Hh){
            float d=f.col==2?-1.0f:1.0f;
            if(f.kind==0 && t){
                t->hp-=4; t->hit=0.18f; f.energy=fminf(1,f.energy+ULT_CHARGE);
                fx.push_back({0,{colX(f.col)+d*54,rowY(f.row)+55-93},{colX(t->col),t->y-20},0});
                PlaySound(zap);
            } else if(f.kind==1 && t){                              // fireball with a little splash
                float tx=colX(t->col), ty=t->y+35;
                for(auto& z:zs){ if(&z==t) continue; float dx=colX(z.col)-tx, dy=z.y+35-ty; if(sqrtf(dx*dx+dy*dy)<110){ z.hp-=2; z.hit=0.18f; } }
                t->hp-=5; t->hit=0.18f; f.energy=fminf(1,f.energy+ULT_CHARGE);
                fx.push_back({4,{colX(f.col)+d*58,rowY(f.row)+55-62},{tx,ty},0});
                PlaySound(whoosh);
            } else if(f.kind==2){                                   // shell smash: shockwave on the ground in front
                bool hit=false;
                for(auto& z:zs){ float dy=z.y-rowY(f.row); if(dy<-200||dy>40||fabsf(colX(z.col)-colX(f.col))>190) continue;
                    z.hp-=(z.col==f.col?7:3); z.hit=0.18f; z.y=fmaxf(100,z.y-6); hit=true; }
                if(hit) f.energy=fminf(1,f.energy+ULT_CHARGE);
                fx.push_back({5,{colX(f.col)+d*50,rowY(f.row)+62},{0,0},0});
                shake=fmaxf(shake,0.22f); PlaySound(thud);
            }
        }
        if(f.act>ATKD[f.kind]){ f.act=-1; f.cd=f.kind==0?0.3f:f.kind==1?0.35f:0.5f; }
    }
    fs.erase(std::remove_if(fs.begin(),fs.end(),[](const Fram& f){return f.hp<=0;}),fs.end());
    kill();
}
int main(int,char**){
    SetConfigFlags(FLAG_MSAA_4X_HINT|FLAG_VSYNC_HINT);
    InitWindow(0,0,"Frams");
    SetTargetFPS(60);
    InitAudioDevice();
    font=LoadFontEx("font.ttf",72,0,0);
    if(font.texture.id==0) font=GetFontDefault();
    SetTextureFilter(font.texture,TEXTURE_FILTER_BILINEAR);
bg=load("map.png"); bar=load("bar.png"); card=load("card.png"); roundT=load("round.png"); button=load("button.png");
    blink=blinkB=paintArt(blink_a); title=load("title.png");
    wolf[0]=wolfB[0]=paintArt(wolf0_a); 
    wolf[1]=wolfB[1]=paintArt(wolf1_a); 
    wolf[2]=wolfB[2]=paintArt(wolf2_a); 
    ult[0]=ultB[0]=paintArt(ult0_a); 
    ult[1]=ultB[1]=paintArt(ult1_a); 
    ult[2]=ultB[2]=paintArt(ult2_a); 
    ult[3]=ultB[3]=paintArt(ult3_a); 
    for(int i=0;i<23;i++) dr[i]={paintArt(*DR_A[i]),DR_AX[i]};
    for(int i=0;i<18;i++) tu[i]={paintArt(*TU_A[i]),TU_AX[i]};
    for(int i=0;i<12;i++) zb[i]={paintArt(*ZB_A[i]),ZB_AX[i]};
    KSC[1]=126.0f/dr[0].t.height; KSC[2]=108.0f/tu[0].t.height;
    bubble=tone(0,260,880,0.14f,0.6f); zap=tone(1,900,300,0.14f,0.3f); thud=tone(2,140,50,0.22f,0.7f); whoosh=tone(3,500,120,0.3f,0.45f);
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
        scrT+=dt;
        Rectangle playB={110,H*0.66f,500,125}, updB={170,H*0.66f+150,380,100};
        Rectangle lv1={40,H*0.25f,310,460}, lv2={370,H*0.25f,310,460}, backB={210,H*0.25f+520,300,110};
        Rectangle ult_={560,H-375,130,130};
        int ready=-1, coolI=-1; float coolLeft=0;
        for(int i=0;i<(int)fs.size();i++) if(fs[i].energy>=1 && ultCd<=0 && fs[i].ucd<=0){ ready=i; break; }
        if(ready<0) for(int i=0;i<(int)fs.size();i++) if(fs[i].energy>=1){ float c=fmaxf(fs[i].ucd,ultCd); if(coolI<0||c<coolLeft){ coolI=i; coolLeft=c; } }

        if(screen==0){
            if(tap && scrT>1.1f){
                if(CheckCollisionPointRec(m,playB)){ PlaySound(bubble); go(2); }
                else if(CheckCollisionPointRec(m,updB)){ PlaySound(bubble); go(3); }
            }
        } else if(screen==2){
            if(tap && scrT>0.4f){
                int pickL=CheckCollisionPointRec(m,lv1)?1:CheckCollisionPointRec(m,lv2)?2:0;
                if(pickL){ PlaySound(bubble); level=pickL; reset(); go(1); }
                else if(CheckCollisionPointRec(m,backB)){ PlaySound(bubble); go(0); }
            }
        } else if(screen==3){
            if(tap && scrT>0.3f){ PlaySound(bubble); go(0); }
        } else if(hearts<=0 || kills>=goal){
            if(tap){ PlaySound(bubble); go(0); }
        } else if(cine>=0){
            float was=cine; cine+=dt;
            if(was<2.1f && cine>=2.1f){ PlaySound(thud); PlaySound(zap); shake=0.6f; for(auto& z:zs) z.hp=0; kill(); }
            if(cine>3.5f) cine=-1;
        } else {
            if(tap){
                if(ready>=0 && CheckCollisionPointRec(m,ult_)){
                    Fram& u=fs[ready];
                    u.energy=0; u.ult=ULT_TIME; u.tf=ULT_FORM; u.ucd=ULT_FRAM_CD; ultCd=ULT_ALL_CD;
                    u.act=-1; u.cd=0.5f; u.face=0; shake=0.2f; PlaySound(buzz);
                } else for(int i=0;i<3;i++) if(CheckCollisionPointRec(m,{20+i*172.0f,H-230,170,215}) && cardCd[i]<=0){ drag=i; PlaySound(bubble); }
            }
            if(drag>=0 && IsMouseButtonReleased(0)){
                int k=drag; drag=-1;
                for(int c=0;c<3;c++) for(int r=0;r<10;r++){
                    if(!allowed(r) || fabsf(m.x-colX(c))>84*ms || fabsf(m.y-rowY(r))>83*ms) continue;
                    bool free=true;
                    for(auto& f:fs) if(f.col==c && f.row==r) free=false;
                    if(free && cardCd[k]<=0){
                        fs.push_back({c,r,MAXHP[k],0.2f,0,-1,0,k,0,0,0,0,0,0,MAXHP[k]}); cardCd[k]=7; shake=k?0.1f:0.3f; if(k==0){ PlaySound(thud); fx.push_back({2,{colX(c),rowY(r)+45},{0,0},0}); }
                    }
                }
            }
            if(cine<0) update(dt);
        }
        if(cine<0) for(auto& f:fx) f.t+=dt;
        fx.erase(std::remove_if(fx.begin(),fx.end(),[](const Fx& f){return f.t>(f.type==0?0.18f:f.type==4?0.34f:0.5f);}),fx.end());
        shake=fmaxf(0,shake-dt);
        cam.offset={0,0};
        if(shake>0) cam.offset={(float)GetRandomValue(-8,8),(float)GetRandomValue(-8,8)};

        BeginDrawing();
        ClearBackground({40,130,60,255});
        BeginMode2D(cam);
        ui(bg,{ox,oy,bg.width*ms,bg.height*ms},WHITE);
        if(screen==0){
            float T=scrT, ts=fmaxf(720.0f/title.width,H/title.height);
            float z=1+0.045f*(0.5f-0.5f*cosf(T*0.45f));        // slow breathing zoom
            float tw=title.width*ts*z, th=title.height*ts*z, tx0=360-tw/2, ty0=H-th;
            ui(title,{tx0,ty0,tw,th},WHITE);
            for(int i=0;i<26;i++){                              // drifting light motes
                float x=fmodf(i*97.0f+T*(5+(i%4)*3)+sinf(T*0.6f+i)*28,720.0f);
                float y=fmodf(i*137.0f,H*0.8f)-fmodf(T*(9+(i%5)*5),H*0.8f); if(y<0) y+=H*0.8f;
                float tw2=0.5f+0.5f*sinf(T*2+i*1.7f);
                DrawCircleGradient(x,y+H*0.05f,9+tw2*4,Fade({255,240,150,255},0.1f+0.45f*tw2),Fade({255,240,150,255},0));
                DrawCircle(x,y+H*0.05f,2,Fade(WHITE,0.4f+0.5f*tw2));
            }
            for(int i=0;i<7;i++){                               // falling leaves
                float x=fmodf(i*131.0f+T*(22+i*3),800.0f)-40, y=fmodf(i*257.0f+T*(30+i*5),H+80)-40;
                DrawRectanglePro({x,y,13,7},{6,3},T*60+i*40,Fade({110,200,60,255},0.85f));
            }
            float wx=tx0+0.74f*tw, wy=ty0+0.66f*th, ex=tx0+0.686f*tw, ey=ty0+0.722f*th;
            if(fmodf(T,2.2f)<0.28f) bolt({wx-30,wy-40},{wx+30,wy+30},3);   // wolf sparks
            float gl=fmodf(T+0.6f,3.2f);                        // eye glint
            if(gl<0.4f){ float k=gl/0.4f, r=26*sinf(k*PI); DrawLineEx({ex-r,ey},{ex+r,ey},3,Fade(WHITE,1-k*0.5f)); DrawLineEx({ex,ey-r},{ex,ey+r},3,Fade(WHITE,1-k*0.5f)); }
            float kb=Clamp01((T-0.35f)/0.8f), amp=6*Clamp01((T-1.2f)/0.6f);
            float by=(1-easeBack(kb))*-260+sinf(T*1.6f)*amp, ka=Clamp01(kb*4);
            ui(bar,{60,H*0.1f+by,600,160},Fade(WHITE,ka));
            text("FRAMS",360,H*0.1f+78+by,100,Fade(DARK,ka));
            bigBtn(playB,"PLAY",64,Clamp01((T-0.75f)/0.55f),T,0.035f);
            bigBtn(updB,"UPDATE",44,Clamp01((T-0.95f)/0.55f),T,0);
            float kn=Clamp01((T-1.45f)/0.4f);
            if(kn>0){ float bs=easeBack(kn)*(1+0.08f*sinf(T*5)); Vector2 c={updB.x+updB.width-28,updB.y+14};
                DrawCircle(c.x,c.y,30*bs,{235,60,50,255}); DrawRing(c,26*bs,30*bs,0,360,24,{255,230,200,255}); text("NEW",c.x,c.y,22*bs,WHITE); }
        } else if(screen==2){
            float T=scrT;
            DrawRectangle(0,0,720,H,Fade(BLACK,0.28f));
            float hy=(1-easeBack(Clamp01(T/0.5f)))*-200;
            ui(bar,{40,60+hy,640,130},WHITE); text("CHOOSE YOUR LEVEL",360,125+hy,44,DARK);
            for(int i=0;i<2;i++){
                Rectangle q=i?lv2:lv1;
                float k=Clamp01((T-0.15f-i*0.12f)/0.5f), s2=easeBack(k), bob=k>=1?sinf(T*2+i*1.5f)*4:0;
                ui(card,{q.x+q.width*(1-s2)/2,q.y+q.height*(1-s2)/2+bob,q.width*s2,q.height*s2},WHITE);
                float a=Clamp01((k-0.5f)/0.5f), cx=q.x+q.width/2, cy=q.y+bob;
                text(i?"LEVEL 2":"LEVEL 1",cx,cy+75,42,Fade(DARK,a));
                sp2(zb[0],cx,cy+325,215.0f/zb[0].t.height,1,1,0,false,i?Color{255,175,160,(unsigned char)(255*a)}:Fade(WHITE,a));
                text(i?"35 zombies":"20 zombies",cx,cy+362,30,Fade(DARK,a));
                text(i?"Hard":"Easy",cx,cy+397,26,Fade(DARK,a));
            }
            bigBtn(backB,"BACK",44,Clamp01((T-0.5f)/0.5f),T,0);
            float tt=T+1.3f, br=sinf(tt*3)*0.025f;
            DrawEllipse(360,H-95,85,18,Fade(BLACK,0.2f));
            spr(fmodf(tt,3.4f)<0.16f?blinkB:wolf[0],360,H-90,220.0f/wolf[0].height,1-br,1+br,sinf(tt*1.3f)*1.5f,false,Fade(WHITE,Clamp01((T-0.6f)/0.4f)));
        } else if(screen==3){
            float T=scrT;
            DrawRectangle(0,0,720,H,Fade(BLACK,0.35f));
            float hy=(1-easeBack(Clamp01(T/0.5f)))*-200;
            ui(bar,{40,60+hy,640,130},WHITE); text("WHAT'S NEW",360,125+hy,48,DARK);
            Rectangle pr={60,H*0.2f,600,720};
            float s2=easeBack(Clamp01((T-0.15f)/0.5f));
            ui(card,{pr.x+pr.width*(1-s2)/2,pr.y+pr.height*(1-s2)/2,pr.width*s2,pr.height*s2},WHITE);
            if(T>0.65f){
                const char* L[]={"- New Fram: Blazey the dragon","- New Fram: Mossback the turtle","- New club-swinging zombie","- Fire and Overgrowth ultimates","- Walk-in entrances, 60 FPS","- Smoother attack animations"};
                float a=Clamp01((T-0.65f)/0.3f);
                text("Version 8",360,pr.y+120,46,Fade(DARK,a));
                for(int i=0;i<6;i++) fit(L[i],pr.x+80,pr.y+190+i*78,pr.width-160,30,Fade(DARK,a));
            }
            text("Tap to go back",360,pr.y+pr.height+60,34,Fade(WHITE,0.65f+0.35f*sinf(T*4)));
        } else {
            if(drag>=0) for(int c=0;c<3;c++) for(int r=0;r<10;r++) if(allowed(r))
                DrawRectangleRounded({colX(c)-70*ms,rowY(r)-70*ms,140*ms,140*ms},0.25f,8,Fade(WHITE,fabsf(m.x-colX(c))<84*ms && fabsf(m.y-rowY(r))<83*ms?0.55f:0.18f));
            std::vector<std::pair<float,int>> order;
            for(int i=0;i<(int)fs.size();i++) order.push_back({rowY(fs[i].row)+((fs[i].ult>0&&fs[i].tf<=0&&fs[i].act>=0)?rampOffAt(fs[i],fs[i].act).y:0.0f),i});
            for(int i=0;i<(int)zs.size();i++) order.push_back({zs[i].y,-1-i});
            std::sort(order.begin(),order.end());
            for(auto& o:order) if(o.second>=0){ Fram& f=fs[o.second]; drawFram(f); } else drawZed(zs[-1-o.second]);
            for(auto& f:fx){
                if(f.type==0) bolt(f.a,f.b,5);
                else if(f.type==2){
                    float k=f.t/0.5f;
                    DrawRing(f.a,k*130,k*130+14*(1-k),0,360,40,Fade(WHITE,1-k));
                    for(int i=0;i<14;i++){ float a=i*0.45f; DrawCircle(f.a.x+cosf(a)*120*k,f.a.y+sinf(a)*55*k,20*(1-k),Fade({255,245,200,255},1-k)); }
                    if(k<0.35f) bolt({f.a.x,f.a.y-420},f.a,10);
                }
                else if(f.type==3){                  // power burst
                    float k=f.t/0.5f; Color gc=GLOW[(int)f.b.x];
                    DrawCircleGradient(f.a.x,f.a.y-30,40+k*170,Fade(WHITE,0.7f*(1-k)),Fade(gc,0));
                    DrawRing(f.a,k*150,k*150+16*(1-k),0,360,40,Fade(gc,1-k));
                    for(int i=0;i<10;i++){ float a=i*0.628f+0.3f, r0=k*70, r1=k*70+30*(1-k); DrawLineEx({f.a.x+cosf(a)*r0,f.a.y+sinf(a)*r0*0.6f},{f.a.x+cosf(a)*r1,f.a.y+sinf(a)*r1*0.6f},4,Fade(WHITE,1-k)); }
                }
                else if(f.type==4){                  // fireball: glowing head with a comet tail, burst on arrival
                    float k=Clamp01(f.t/0.2f);
                    if(f.t<0.2f){
                        for(int j=6;j>=0;j--){ float kk=fmaxf(0,k-0.05f*j); Vector2 p={f.a.x+(f.b.x-f.a.x)*kk,f.a.y+(f.b.y-f.a.y)*kk}; float r=18-j*2;
                            DrawCircleGradient((int)p.x,(int)p.y,r*2.2f,Fade({255,170,40,255},0.55f-0.06f*j),Fade({255,90,20,255},0));
                            DrawCircle(p.x,p.y,r*0.7f,Fade({255,235,130,255},1-j*0.12f)); }
                    } else { float q=(f.t-0.2f)/0.14f;
                        DrawCircleGradient((int)f.b.x,(int)f.b.y,40+q*50,Fade({255,200,80,255},0.75f*(1-q)),Fade({255,80,20,255},0));
                        DrawRing(f.b,q*55,q*55+8*(1-q),0,360,28,Fade({255,150,40,255},1-q));
                        for(int i=0;i<8;i++){ float an=i*0.785f; DrawCircle(f.b.x+cosf(an)*60*q,f.b.y+sinf(an)*60*q,6*(1-q),{255,190,60,255}); } }
                }
                else if(f.type==5){                  // Mossback smash: ground ring, rock and leaf chips
                    float k=f.t/0.5f;
                    DrawEllipseLines((int)f.a.x,(int)f.a.y,k*150,k*60,Fade({170,255,110,255},1-k));
                    DrawEllipseLines((int)f.a.x,(int)f.a.y,k*150-7,k*60-3,Fade({120,220,80,255},1-k));
                    DrawCircleGradient((int)f.a.x,(int)(f.a.y-20),60*(1-k)+20,Fade({200,255,140,255},0.5f*(1-k)),Fade({120,255,90,255},0));
                    for(int i=0;i<10;i++){ float an=i*0.628f+0.3f, sp=60+(i%3)*30;
                        float px=f.a.x+cosf(an)*sp*k, py=f.a.y-(sinf(an*0.5f)+1)*55*k+90*k*k;
                        DrawRectanglePro({px,py,9,6},{4,3},k*400+i*30,Fade(i%2?Color{120,90,55,255}:Color{90,170,60,255},1-k)); }
                }
                else if(f.type==6){                  // dust puff
                    float k=f.t/0.5f;
                    for(int i=0;i<6;i++){ float an=i*1.05f; DrawCircle(f.a.x+cosf(an)*55*k,f.a.y-6-sinf(an)*20*k-14*k,8+14*k,Fade({225,205,170,255},0.55f*(1-k))); }
                }
                else for(int i=0;i<8;i++){ float k=f.t/0.45f; DrawCircle(f.a.x+cosf(i*0.79f)*85*k,f.a.y+sinf(i*0.79f)*85*k,13*(1-k),{200,255,130,255}); }
            }
            ui(bar,{40,50,640,100},WHITE);
            text(TextFormat("Level %d     Hearts %d     %d / %d",level,hearts,kills,goal),360,98,32,DARK);
            for(int i=0;i<4;i++){
                Rectangle q={20+i*172.0f,H-230,170,215};
                if(i==drag) q.y-=20;
                ui(card,q,i<3?WHITE:Color{190,180,170,255});
                if(i<3){
                    icon(i,q.x+92,q.y+145,i==2?84.0f:105.0f,0,WHITE);
                    text(NAMES[i],q.x+85,q.y+163,26,DARK);
                    text(cardCd[i]>0?TextFormat("wait %d",(int)cardCd[i]+1):"drag me",q.x+85,q.y+192,22,DARK);
                    if(cardCd[i]>0) DrawRectangleRounded({q.x+10,q.y+10,q.width-20,(q.height-20)*cardCd[i]/7},0.2f,6,Fade(BLACK,0.45f));
                } else text("Soon",q.x+85,q.y+100,32,DARK);
            }
            if(drag>=0) icon(drag,m.x,m.y+30,drag==2?120.0f:150.0f,sinf(GetTime()*14)*5,Fade(WHITE,0.85f));
            if(ready>=0){
                float p=sinf(GetTime()*8)*5;
                ui(roundT,{ult_.x-p,ult_.y-p,ult_.width+p*2,ult_.height+p*2},WHITE);
                if(fs[ready].kind==0) spr(wolf[2],ult_.x+70,ult_.y+102,66.0f/wolf[2].height,1,1,0,false,WHITE); else { const Spr& us=SETS[fs[ready].kind][UDS[fs[ready].kind].stand]; sp2(us,ult_.x+68,ult_.y+102,52.0f/us.t.height,1,1,0,NL[fs[ready].kind],WHITE); }
            }
            else if(coolI>=0 && coolLeft>0){
                ui(roundT,ult_,Color{120,120,130,210});
                if(fs[coolI].kind==0) spr(wolf[2],ult_.x+70,ult_.y+102,66.0f/wolf[2].height,1,1,0,false,Fade(GRAY,0.6f)); else { const Spr& us=SETS[fs[coolI].kind][UDS[fs[coolI].kind].stand]; sp2(us,ult_.x+68,ult_.y+102,52.0f/us.t.height,1,1,0,NL[fs[coolI].kind],Fade(GRAY,0.6f)); }
                text(TextFormat("%d",(int)coolLeft+1),ult_.x+65,ult_.y+62,46,WHITE);
            }
            if(hearts<=0 || kills>=goal){
                DrawRectangle(0,0,720,H,Fade(BLACK,0.55f));
                ui(button,{90,H*0.42f,540,170},WHITE);
                text(hearts<=0?"LAND LOST":"YOU WIN!",360,H*0.42f+65,60,DARK);
                text("Tap for menu",360,H*0.42f+120,30,DARK);
            }
        }
        { float fa=1-ease(scrT/(screen==0?1.1f:0.3f)); if(fa>0) DrawRectangle(-20,-20,760,(int)H+40,Fade(BLACK,fa)); }
        EndMode2D();
        EndDrawing();
    }
    CloseAudioDevice();
    CloseWindow();
    return 0;
}
