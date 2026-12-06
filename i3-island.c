/* i3 Dynamic Island – lightweight standalone X11 dock with i3 IPC.
 * No changes to i3 source, no polling for workspace/window changes.
 * Dependencies: Xlib, json-c. Optional compositor supplies ARGB transparency.
 */
#define _POSIX_C_SOURCE 200809L
#define _DEFAULT_SOURCE
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/Xatom.h>
#include <X11/keysym.h>
#ifdef HAVE_XSHAPE
#include <X11/extensions/shape.h>
#endif
#include <json-c/json.h>
#ifdef HAVE_XFT
#include <X11/Xft/Xft.h>
#endif
#include <errno.h>
#include <fcntl.h>
#include <locale.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <math.h>
#include <unistd.h>
#include <poll.h>
#include "island-ui-model.h"
#include "i3-notes-target.h"
#include "island-czech-date.h"
#include <sys/socket.h>
#include <sys/wait.h>
#include <sys/un.h>
#include <sys/stat.h>
#include <sys/types.h>

#define MAX_MON 8
#define MAX_EV 60
#define MAX_CAL 40
#define GOLD 0xfffabd2fUL
#define GREEN 0xffb8bb26UL
#define BLUE 0xff83a598UL
#define INK 0xffebdbb2UL
#define MUTED 0xffa89984UL
#define RED 0xfffb4934UL
#define BG 0xff282828UL
#define BG2 0xff3c3836UL
/* ARGB32 pixels require premultiplied RGB channels. Text/icons remain
 * fully opaque while only the painted capsule background is translucent. */
#define PILL_GLASS 0xd9222222UL  /* 85.1% opacity of Gruvbox #282828 */
#define POPUP_GLASS 0xeb252525UL /* 92.2% opacity of Gruvbox #282828 */
#define CLEAR 0x00000000UL
#define NAME_LEN 160
#define I3_EVENT (1U<<31)

static Display *dpy;
static Window root;
static Visual *visual;
static Colormap cmap;
static GC gc;
static int depth;
static XFontSet fontset,largefont;
static XFontStruct *fixedfont;
static int panel_large(int height){return height>=40;}
static int bar_px(int old){return (old*4+1)/3;}
/* Filled open folder, with a raised tab and clear front flap.  Drawn in X11
 * to avoid Nerd Font glyph variations across notebook and external monitor. */
/* Notebook button: document page with horizontal lines. Fully native X11. */
static void draw_notes_icon(Drawable d,int x,int y,int boxw,int boxh,unsigned long ink){
 int w=panel_large(boxh)?19:15, h=panel_large(boxh)?22:18;
 int xx=x+(boxw-w)/2, yy=y+(boxh-h)/2;
 XSetForeground(dpy,gc,ink);
 XDrawRectangle(dpy,d,gc,xx,yy,(unsigned)(w-1),(unsigned)(h-1));
 int inset=panel_large(boxh)?4:3;
 for(int k=0;k<3;k++){
  int ly=yy+inset+3+k*(panel_large(boxh)?5:4);
  if(ly<yy+h-2)XDrawLine(dpy,d,gc,xx+inset,ly,xx+w-inset-1,ly);
 }
}
/* Caffeine switch: drawn with native X11 lines, no font or icon pack change.
 * Only the cup appears, on the right of weather in the middle capsule. */
static void caffeine_icon(Drawable d,int x,int y,int slotw,int barh,int state){
 int size=panel_large(barh)?20:17;
 int xx=x+(slotw-size)/2,yy=y+(barh-size)/2;
 unsigned long ink=state==1?GREEN:state==2?GOLD:MUTED;
 XSetForeground(dpy,gc,ink);
 XSetLineAttributes(dpy,gc,panel_large(barh)?2:1,LineSolid,CapRound,JoinRound);
 XDrawLine(dpy,d,gc,xx+1,yy+6,xx+size-6,yy+6);
 XDrawLine(dpy,d,gc,xx+1,yy+6,xx+2,yy+size-4);
 XDrawLine(dpy,d,gc,xx+size-6,yy+6,xx+size-7,yy+size-4);
 XDrawLine(dpy,d,gc,xx+2,yy+size-4,xx+size-7,yy+size-4);
 XDrawArc(dpy,d,gc,xx+size-9,yy+6,7,7,-90*64,180*64);
 XDrawLine(dpy,d,gc,xx,yy+size-1,xx+size-4,yy+size-1);
 XDrawLine(dpy,d,gc,xx+4,yy+1,xx+4,yy+4);
 XDrawLine(dpy,d,gc,xx+9,yy+1,xx+9,yy+4);
 XSetLineAttributes(dpy,gc,0,LineSolid,CapButt,JoinMiter);
 if(state==1)XFillArc(dpy,d,gc,x+slotw-7,yy-1,5,5,0,360*64);
}
static void draw_folder_icon(Drawable d,int x,int y,int width,int height,unsigned long col){
  int fw=panel_large(height)?27:22,fh=panel_large(height)?21:17;
  int fx=x+(width-fw)/2,fy=y+(height-fh)/2;
  XSetForeground(dpy,gc,col);
  XPoint back[]={
    {fx+2,fy+4},{fx+2,fy+2},{fx+fw/3,fy+2},
    {fx+fw/3+3,fy+5},{fx+fw-3,fy+5},
    {fx+fw-3,fy+fh-3},{fx+2,fy+fh-3}
  };
  XFillPolygon(dpy,d,gc,back,7,Nonconvex,CoordModeOrigin);
  /* A folded front flap provides the recognisable open-directory shape. */
  XPoint flap[]={
    {fx+5,fy+8},{fx+fw-1,fy+8},
    {fx+fw-4,fy+fh-1},{fx+2,fy+fh-1}
  };
  XFillPolygon(dpy,d,gc,flap,4,Convex,CoordModeOrigin);
  XSetForeground(dpy,gc,BG2);
  XDrawLine(dpy,d,gc,fx+7,fy+10,fx+fw-4,fy+10);
}
#ifdef HAVE_XFT
static XftFont *xft_small=NULL,*xft_medium=NULL,*xft_large=NULL;
static XftFont *xft_bar_small=NULL,*xft_bar_medium=NULL;
static XftFont *xft_tiny[2]={NULL,NULL}; /* 2.1: the notch's battery %, digits as tall as the gauge */
static XftDraw *xdraw=NULL;
/* Keep Polybar's original Nerd Font symbols, using the actual glyph-bearing
 * font found by Fontconfig. Commit Mono alone need not contain private glyphs. */
static const char *tag_symbols[10] = {
  "", "\xef\x84\xa0", "\xef\x8c\x83", "\xef\x90\x93",
  "\xee\x9e\x8c", "\xee\x9e\x8c", "\xee\x9e\x8c",
  "\xee\x9e\x8c", "\xee\x9e\x8c", "\xee\x9e\x8c"
};
/* The original Polybar folder (U+F413) has inconsistent glyph mappings
 * across Nerd Font releases. Draw it directly in X11 instead of relying
 * on a fallback font that may display an unrelated character. */
static const FcChar32 tag_codepoints[3] = {0xf120,0xf303,0xe78c};
static XftFont *tag_fonts[2][3]={{NULL}};
static int tag_font_slot(int number){return number<=2?number-1:2;}
static XftFont *tag_font(int height,int number){return tag_fonts[panel_large(height)?1:0][tag_font_slot(number)];}
static int tag_text_width(int height,int number){
  if(number==3)return panel_large(height)?27:22;
  XftFont *f=tag_font(height,number);
  if(f){XGlyphInfo e;XftTextExtentsUtf8(dpy,f,(const FcChar8 *)tag_symbols[number],
       (int)strlen(tag_symbols[number]),&e);return e.xOff;}
  return panel_large(height)?25:20;
}
static void textdraw(Drawable,int,int,int,const char*,unsigned long,int,int);
static void tag_draw(Drawable d,int x,int y,int width,int height,int number,unsigned long col){
  if(number==3){draw_folder_icon(d,x,y,width,height,col);return;}
  XftFont *f=tag_font(height,number);
  if(f&&xdraw){
    XGlyphInfo e;XftTextExtentsUtf8(dpy,f,(const FcChar8*)tag_symbols[number],
       (int)strlen(tag_symbols[number]),&e);
    XRenderColor rc={(unsigned short)(((col>>16)&255)*257),
       (unsigned short)(((col>>8)&255)*257),
       (unsigned short)((col&255)*257),65535};
    XftColor xc;
    if(XftColorAllocValue(dpy,visual,cmap,&rc,&xc)){
      int baseline=y+(height-f->height)/2+f->ascent;
      XftDrawStringUtf8(xdraw,&xc,f,x+(width-e.xOff)/2,baseline,
       (const FcChar8*)tag_symbols[number],(int)strlen(tag_symbols[number]));
      XftColorFree(dpy,visual,cmap,&xc);
    }
    return;
  }
  /* Missing icon font: show a digit rather than an empty replacement glyph. */
  char fallback[8];snprintf(fallback,sizeof fallback,"%d",number);
  textdraw(d,x,y+(height-22)/2,width,fallback,col,1,0);
}
static XftFont *find_tag_font(FcChar32 code,int pts){
  FcPattern *request=FcPatternCreate();
  FcCharSet *chars=FcCharSetCreate();
  if(!request||!chars){if(request)FcPatternDestroy(request);if(chars)FcCharSetDestroy(chars);return NULL;}
  FcCharSetAddChar(chars,code);
  FcPatternAddCharSet(request,FC_CHARSET,chars);
  FcPatternAddDouble(request,FC_SIZE,(double)pts);
  FcConfigSubstitute(NULL,request,FcMatchPattern);
  FcDefaultSubstitute(request);
  FcResult result;
  FcPattern *matched=FcFontMatch(NULL,request,&result);
  FcPatternDestroy(request);
  FcCharSetDestroy(chars);
  if(!matched)return NULL;
  XftFont *font=XftFontOpenPattern(dpy,matched); /* consumes matched pattern */
  if(font&&!XftCharExists(dpy,font,code)){XftFontClose(dpy,font);return NULL;}
  return font;
}

static int draw_scale=0,bar_drawing=0;
static XftFont *active_xft(int header){
 if(header)return xft_large;
 if(bar_drawing)return draw_scale?xft_bar_medium:xft_bar_small;
 return draw_scale?xft_medium:xft_small;
}
#endif
static volatile sig_atomic_t running=1;
static int i3sub=-1,lsock=-1,helper=-1;
static char socket_path[108];
static unsigned long last_minute=0;
static int panel=0,month_delta=0,selected_day=0,chosen_mon=0,scroll=0;
static int sound_on=1,timer_state=0,timer_remaining=0,timer_total=0;
static int caffeine_state=0; /* 0 off, 1 on, 2 enabling/disabling */
static int timer_mode=0,timer_phase=0;
static unsigned long long timer_today_work=0,timer_today_break=0,timer_all_work=0,timer_all_break=0;
static int battery_pct=-1,battery_charging=0;
/* NET | CPU | RAM rings (1.0.24), fed by the helper every 2 s (5 s on
 * battery). Panels 9 RAM, 10 CPU, 11 network open under the right capsule.
 * pct<0 = no data yet (network: no default route). */
#define METER_TOP 5
#define CPU_MAXC 64
#define NET_HIST 60 /* samples in the graph */
#ifndef ISLAND_RAM_WARN
#define ISLAND_RAM_WARN 70
#endif
#ifndef ISLAND_RAM_CRIT
#define ISLAND_RAM_CRIT 85
#endif
#ifndef ISLAND_CPU_WARN
#define ISLAND_CPU_WARN 60
#endif
#ifndef ISLAND_CPU_CRIT
#define ISLAND_CPU_CRIT 85
#endif
#ifndef ISLAND_NET_MAX_MBIT
#define ISLAND_NET_MAX_MBIT 100 /* line speed = full ring (log scale) */
#endif
#include "island-conf.h"
#define IL_UI_ONLY
#include "island-launcher.h"
/* island.conf (1.0.25): modules per capsule + thresholds. The defines above
 * are the defaults when the file or a key is missing. */
static IslandConf conf;static int conf_ready=0;
static void l_grab_keys(void);
static void island_conf_read(void){char path[4096];conf_ready=1;
 island_conf_defaults(&conf,ISLAND_RAM_WARN,ISLAND_RAM_CRIT,ISLAND_CPU_WARN,ISLAND_CPU_CRIT,ISLAND_NET_MAX_MBIT);
 island_conf_path(path,sizeof path);island_conf_load(&conf,path);l_grab_keys();}
typedef struct {unsigned long val;int count;char name[20];} MeterTop; /* RAM: kB, CPU: tenths of % */
static int ram_pct=-1;static unsigned long ram_total=0,ram_avail=0,ram_cache=0,ram_swaptotal=0,ram_swapfree=0;
static MeterTop ram_top[METER_TOP];static int ram_top_count=-1;
static int cpu_pct=-1,cpu_n=0,cpu_mhz=0,cpu_load[3];static unsigned char cpu_core[CPU_MAXC];
static MeterTop cpu_top[METER_TOP];static int cpu_top_count=-1;
static int net_pct=-1,net_seen=0;static char net_iface[32]="";
static unsigned long long net_rx=0,net_tx=0,net_rxtotal=0,net_txtotal=0,net_hist_rx[NET_HIST],net_hist_tx[NET_HIST];
static int net_hist_n=0,net_hist_pos=0;
static char weather_temp[12]="--";
static IslandForecast forecast[3]={0};
static int weather_code=-1, weather_stale=0;
static char input_minutes[5]="";
static char notice[240]="";
static time_t notice_until=0;
static char google_date[24]="",google_error[240]="";
static int save_pending=0;
static int google_status=0; /* 0 unknown, 1 loading, 2 loaded, 3 auth, 4 error, 5 stale */
static struct {char start[20],end[20],color[16],title[190],location[128];} ev[MAX_EV];
static int nev=0;
static struct {char name[140],color[16];int checked;} cals[MAX_CAL];
static int ncals=0;
static int marker_state=0;
static uint32_t marker_bits=0;
static char marker_month[8]="";
static unsigned long marker_loaded=0; /* now_ms() of the last month result; dots older than 5 min are reloaded */
static int use_argb=0;
static int preview_mode=0, reserve_mode=0, debug_mode=0;
/* 1.9: auto-hide: overlay_bar = the bars are override-redirect windows
 * without a reserved row (they come and go over the windows) */
static int overlay_bar=0,ah_conf_seen=-1;
static unsigned long last_stack_raise=0;
static void close_panel(void);
static void open_day(void);

typedef struct {char name[64];int x,y,w,h,height,fontpx;Window bar,pop;
  int enabled,full,mapped,work[10],active_tag,tag_x[10],tag_w[10];
  char title[NAME_LEN],wsname[40],layout[24];
  /* 1.0.25: capsules and module click targets follow island.conf. */
  int cap_x[ISLAND_CAPS],cap_w[ISLAND_CAPS];
  short item_x[ISLAND_CAPS][ISLAND_CAP_ITEMS],item_w[ISLAND_CAPS][ISLAND_CAP_ITEMS];
  /* 1.1: one capsule. lay/nlay = what each capsule shows right now (clicks
   * use it), expand = pointer over the capsule, mw_* = width glide. */
  unsigned char lay[ISLAND_CAPS][ISLAND_CAP_ITEMS];int nlay[ISLAND_CAPS];
  int expand,urgent,mw_cur,mw_from,mw_to;unsigned long mw_t0;
  /* 1.9: auto-hide – shown over the windows for now, leave/attention times */
  int peek;unsigned long peek_leave,peek_until;int urg_seen,tag_seen;
  /* 1.10: corner clock while auto-hidden (own small window, always on top) */
  Window clk;int clk_x,clk_w,clk_h;
  /* 2.1: mini-notch – the island grows out of it:
   * pk_dir +1 out / -1 back in, slide = y offset of the bar window now */
  int pk_dir,slide,slid;double pk_from;unsigned long pk_t0;
  /* 1.2.1: dial needle (degrees x10): drawn, start and target of a turn */
  int dial_cur,dial_from,dial_to;unsigned long dial_t0;
} Monitor;
static Monitor mon[MAX_MON];static int nmon=0;
static void bar_input_shape(Monitor *m);static void update_state(void);static void close_panel(void);

static void on_signal(int s){(void)s;running=0;}
static unsigned long now_ms(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return (unsigned long)t.tv_sec*1000+t.tv_nsec/1000000;}
static int jnum(json_object *o,const char *k){json_object *v;return o&&json_object_object_get_ex(o,k,&v)?json_object_get_int(v):0;}
static int jbool(json_object *o,const char *k){json_object *v;return o&&json_object_object_get_ex(o,k,&v)?json_object_get_boolean(v):0;}
static const char *jstr(json_object *o,const char *k){json_object *v;const char *s=o&&json_object_object_get_ex(o,k,&v)?json_object_get_string(v):NULL;return s?s:"";}
static json_object *jobj(json_object *o,const char *k){json_object *v=NULL;if(o)json_object_object_get_ex(o,k,&v);return v;}
static void safe_copy(char *to,size_t cap,const char *from){if(!cap)return;snprintf(to,cap,"%s",from?from:"");for(size_t i=0;to[i];i++)if(to[i]=='\n'||to[i]=='\r'||to[i]=='|')to[i]=' ';}
static int nb_days(int y,int m){static const int days[]={31,28,31,30,31,30,31,31,30,31,30,31};if(m==2)return 28+(y%4==0&&(y%100!=0||y%400==0));return days[m-1];}
static void month_of(int offset,int *year,int *month){time_t t=time(NULL);struct tm d;localtime_r(&t,&d);d.tm_mday=15;d.tm_mon+=offset;d.tm_hour=12;d.tm_isdst=-1;mktime(&d);*year=d.tm_year+1900;*month=d.tm_mon+1;}
static int weekday(int y,int m,int d){struct tm x={.tm_year=y-1900,.tm_mon=m-1,.tm_mday=d,.tm_hour=12,.tm_isdst=-1};mktime(&x);return (x.tm_wday+6)%7;}
static int write_all(int fd,const void *data,size_t n){const char *p=data;while(n){ssize_t k=send(fd,p,n,MSG_NOSIGNAL);if(k<0&&errno==EINTR)continue;if(k<=0)return -1;p+=k;n-=k;}return 0;}
static uint32_t little(const unsigned char *p){return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
static void put32(unsigned char *p,uint32_t v){for(int i=0;i<4;i++)p[i]=(unsigned char)(v>>(8*i));}
static int recv_all(int fd,void *out,size_t n){char *p=out;while(n){ssize_t r=recv(fd,p,n,MSG_WAITALL);if(r<0&&errno==EINTR)continue;if(r<=0)return -1;p+=r;n-=r;}return 0;}
static int ipc_packet(int fd,uint32_t type,const char *text){unsigned char head[14];size_t n=strlen(text?text:"");if(n>100000)return -1;memcpy(head,"i3-ipc",6);put32(head+6,(uint32_t)n);put32(head+10,type);return write_all(fd,head,14)||(n?write_all(fd,text,n):0);}
static json_object *ipc_receive(int fd,uint32_t *type){unsigned char head[14];if(recv_all(fd,head,14)||memcmp(head,"i3-ipc",6))return NULL;uint32_t len=little(head+6);*type=little(head+10);if(len>4000000)return NULL;char *buf=malloc(len+1);if(!buf)return NULL;if(recv_all(fd,buf,len)){free(buf);return NULL;}buf[len]=0;json_object *obj=json_tokener_parse(buf);free(buf);return obj;}
static int ipc_connect(void){char path[256]={0};static char cached[256]; /* 1.0.26: "i3 --get-socketpath" only once */
 const char *env=getenv("I3SOCK");if(env&&*env)safe_copy(path,sizeof path,env);else if(cached[0])safe_copy(path,sizeof path,cached);else {FILE *p=popen("i3 --get-socketpath 2>/dev/null","r");if(p){(void)fgets(path,sizeof path,p);pclose(p);path[strcspn(path,"\r\n")]=0;safe_copy(cached,sizeof cached,path);}}
 if(!*path)return -1;
 int fd=socket(AF_UNIX,SOCK_STREAM,0);if(fd<0)return -1;struct sockaddr_un addr={.sun_family=AF_UNIX};if(strlen(path)>=sizeof addr.sun_path){close(fd);return -1;}strcpy(addr.sun_path,path);if(connect(fd,(struct sockaddr*)&addr,sizeof addr)){close(fd);return -1;}return fd;}
static json_object *ipc_query(uint32_t kind,const char *arg){int fd=ipc_connect();if(fd<0)return NULL;if(ipc_packet(fd,kind,arg?arg:"")){close(fd);return NULL;}uint32_t ty=0;json_object *o=ipc_receive(fd,&ty);close(fd);if(ty!=kind){if(o)json_object_put(o);return NULL;}return o;}
static void ipc_command(const char *s){json_object *o=ipc_query(0,s);if(o)json_object_put(o);}
static int ipc_command_checked(const char *s);
/* The note editor is a normal managed X11 window, not a popup. For this
 * notebook's i3 setup workspaces 1..5 are eDP-1 and 6..9 are DP-2.
 * Inspect actual client windows, not the mere existence of workspaces; an
 * empty but visible workspace is available for a note. */
static long long notes_tree_scan(json_object *node,int ws,int used[10],int lvl){
 if(!node||lvl>90)return 0;
 if(!strcmp(jstr(node,"type"),"workspace")){
  int n=jnum(node,"num");if(n>=1&&n<=9)ws=n;else ws=0;
 }
 json_object *props=jobj(node,"window_properties");
 if(!strcmp(jstr(props,"class"),"i3-island-notes")){
  json_object *id=jobj(node,"id");return id?json_object_get_int64(id):0;
 }
 json_object *window=jobj(node,"window");
 if(ws>=1&&ws<=9&&window&&json_object_get_int64(window)>0)
   used[ws]=1;
 const char *keys[]={"nodes","floating_nodes"};
 for(int k=0;k<2;k++){
  json_object *list=jobj(node,keys[k]);
  if(!json_object_is_type(list,json_type_array))continue;
  for(int j=0;j<(int)json_object_array_length(list);j++){
   long long id=notes_tree_scan(json_object_array_get_idx(list,j),ws,used,lvl+1);
   if(id)return id;
  }
 }
 return 0;
}
static unsigned long notes_last_launch=0;
static void launch_quick_notes(Monitor *m){
 unsigned long now=now_ms();
 if(notes_last_launch&&now-notes_last_launch<1500)return;
 int used[10]={0};long long existing=0;
 json_object *tree=ipc_query(4,NULL);
 if(tree){existing=notes_tree_scan(tree,0,used,0);json_object_put(tree);}
 if(existing){
  char cmd[128];snprintf(cmd,sizeof cmd,"[con_id=%lld] focus",existing);
  (void)ipc_command_checked(cmd);return;
 }
 const char *home=getenv("HOME");
 if(!home||strlen(home)>900)return;
 char app[1024];snprintf(app,sizeof app,"%s/.local/libexec/i3-island/quick-notes-x11",home);
 if(access(app,X_OK)!=0){fprintf(stderr,"i3-island: chybí editor %s\n",app);return;}
 int lo=!strcmp(m->name,"DP-2")?6:1,hi=!strcmp(m->name,"DP-2")?9:5;
 int current=m->active_tag;
 if(current<lo||current>hi)current=lo;
 int target=i3_notes_workspace(used,current,lo,hi);
 /* Open the target workspace first, so i3 assigns the newly managed window
  * there without async races or modifying the user's i3 configuration. */
 char cmd[96];snprintf(cmd,sizeof cmd,"workspace number %d",target);
 if(!ipc_command_checked(cmd))return;
 pid_t child=fork();
 if(child==0){
  (void)setsid();
  execl(app,"quick-notes-x11",(char*)NULL);
  _exit(127);
 }
 if(child<0){fprintf(stderr,"i3-island: nejde spustit zápisník: %s\n",strerror(errno));return;}
 notes_last_launch=now_ms();
}

/* i3 IPC replies are arrays; don't silently swallow failed layout commands. */
static int ipc_command_checked(const char *s){
 json_object *reply=ipc_query(0,s);
 if(!reply||!json_object_is_type(reply,json_type_array)){
  fprintf(stderr,"i3-island: žádná odpověď i3 na příkaz: %s\n",s);
  if(reply)json_object_put(reply);
  return 0;
 }
 int ok=1;
 size_t count=json_object_array_length(reply);
 if(!count)ok=0;
 for(size_t i=0;i<count;i++){
  json_object *entry=json_object_array_get_idx(reply,(int)i);
  if(!jbool(entry,"success")){
   fprintf(stderr,"i3-island: i3 odmítlo příkaz %s: %s\n",s,jstr(entry,"error"));
   ok=0;
  }
 }
 json_object_put(reply);return ok;
}
static int ipc_change_layout(const char *requested){
 /* Operate on the parent of the currently focused tiled window so multiple
  * existing windows actually reflow. Restore focus to its child afterwards.
  * i3 itself controls the cycle and knows the actual (possibly nested) layout.
  */
 char cmd[196];
 snprintf(cmd,sizeof cmd,"focus parent; %s; focus child",requested);
 return ipc_command_checked(cmd);
}
static int helper_send(const char *s){if(helper<0)return -1;return write_all(helper,s,strlen(s));}
static void helper_command(const char *cmd){char b[1024];snprintf(b,sizeof b,"%s\n",cmd);helper_send(b);}
static void google_month_request(void){int y,m;month_of(month_delta,&y,&m);char cmd[100],key[12];snprintf(key,sizeof key,"%04d-%02d",y,m);if(!strcmp(marker_month,key)&&marker_state==2&&now_ms()-marker_loaded<300000UL)return;snprintf(marker_month,sizeof marker_month,"%.7s",key);marker_bits=0;marker_state=1;snprintf(cmd,sizeof cmd,"C|GCAL|MONTH|%s",key);helper_command(cmd);}
static void choose_day(int day){int y,m;month_of(month_delta,&y,&m);snprintf(google_date,sizeof google_date,"%04d-%02d-%02d",y,m,day);}

static void color(unsigned long c){XSetForeground(dpy,gc,c);}
static void fill(Drawable d,int x,int y,int w,int h,unsigned long c){if(w<1||h<1)return;color(c);XFillRectangle(dpy,d,gc,x,y,(unsigned)w,(unsigned)h);}
static void roundrect(Drawable d,int x,int y,int w,int h,int r,unsigned long c){if(w<1||h<1)return;if(r<0)r=0;if(r>w/2)r=w/2;if(r>h/2)r=h/2; if(r<1){fill(d,x,y,w,h,c);return;}color(c);XFillRectangle(dpy,d,gc,x+r,y,(unsigned)(w-2*r),(unsigned)h);XFillRectangle(dpy,d,gc,x,y+r,(unsigned)r,(unsigned)(h-2*r));XFillRectangle(dpy,d,gc,x+w-r,y+r,(unsigned)r,(unsigned)(h-2*r));XFillArc(dpy,d,gc,x,y,2*r,2*r,90*64,90*64);XFillArc(dpy,d,gc,x+w-2*r,y,2*r,2*r,0,90*64);XFillArc(dpy,d,gc,x,y+h-2*r,2*r,2*r,180*64,90*64);XFillArc(dpy,d,gc,x+w-2*r,y+h-2*r,2*r,2*r,270*64,90*64);}
/* 2.1: a notch – square top corners (flush with the screen edge), only
 * the bottom ones are round. */
static int notch_radius(int h){return (h*47+50)/100;}
static void notchrect(Drawable d,int x,int y,int w,int h,int r,unsigned long c){if(w<1||h<1)return;if(r<0)r=0;if(r>w/2)r=w/2;if(r>h/2)r=h/2; if(r<1){fill(d,x,y,w,h,c);return;}color(c);XFillRectangle(dpy,d,gc,x,y,(unsigned)w,(unsigned)(h-r));XFillRectangle(dpy,d,gc,x+r,y+h-r,(unsigned)(w-2*r),(unsigned)r);XFillArc(dpy,d,gc,x,y+h-2*r,2*r,2*r,180*64,90*64);XFillArc(dpy,d,gc,x+w-2*r,y+h-2*r,2*r,2*r,270*64,90*64);}
static int text_width(const char *s,int large){if(!s)return 0;
#ifdef HAVE_XFT
 XftFont *f=active_xft(large);if(f){XGlyphInfo e;XftTextExtentsUtf8(dpy,f,(const FcChar8*)s,(int)strlen(s),&e);return e.xOff;}
#endif
XFontSet fs=large?largefont:fontset;if(fs){XRectangle ext,log;Xutf8TextExtents(fs,s,(int)strlen(s),&ext,&log);return log.width;}if(fixedfont)return XTextWidth(fixedfont,s,(int)strlen(s));return (int)strlen(s)*8;}
static void textdraw(Drawable d,int x,int top,int w,const char *s,unsigned long col,int centered,int large){if(!s||w<1)return;int max=(int)strlen(s),width=text_width(s,large);char tmp[512];if(max>=(int)sizeof tmp)max=(int)sizeof tmp-1;strncpy(tmp,s,max);tmp[max]=0;while(max>0&&width>w-5){tmp[--max]=0;while(max>0&&((unsigned char)tmp[max]&0xc0)==0x80)tmp[--max]=0;width=text_width(tmp,large);}color(col);int pos=centered?x+(w-width)/2:x+4;int baseline=top+(large?21:17);
#ifdef HAVE_XFT
 XftFont *xf=active_xft(large);
 if(xf&&xdraw){XftColor xc;XRenderColor rc={(unsigned short)(((col>>16)&255)*257),(unsigned short)(((col>>8)&255)*257),(unsigned short)((col&255)*257),65535};
 if(XftColorAllocValue(dpy,visual,cmap,&rc,&xc)){
  XftDrawStringUtf8(xdraw,&xc,xf,pos,top+xf->ascent+1,(const FcChar8*)tmp,(int)strlen(tmp));XftColorFree(dpy,visual,cmap,&xc);
 }return;}
#endif
if(largefont||fontset){XFontSet fs=large?largefont:fontset;if(!fs)fs=fontset;Xutf8DrawString(dpy,d,fs,gc,pos,baseline,tmp,(int)strlen(tmp));}else if(fixedfont){char ascii[512];for(int i=0;tmp[i]&&i<511;i++)ascii[i]=(unsigned char)tmp[i]<128?tmp[i]:'?';ascii[strlen(tmp)]=0;XDrawString(dpy,d,gc,pos,baseline,ascii,(int)strlen(ascii));}}
/* Preserve UTF-8 character boundaries when a title is too wide.  No marquee:
 * changing window titles resize the pill instead of starting a fast timer. */
static void fit_title(const char *src,int width,char *out,size_t cap){
 if(!cap)return;
 safe_copy(out,cap,src);
 if(text_width(out,0)+5<=width)return;
 const char *dots="…";
 int dots_w=text_width(dots,0);
 if(width<dots_w+5){out[0]=0;return;}
 size_t n=strlen(out);
 while(n){
  do{--n;}while(n>0&&((unsigned char)out[n]&0xc0)==0x80);
  out[n]=0;
  if(text_width(out,0)+dots_w+5<=width){
   if(n+strlen(dots)<cap)strcat(out,dots);
   return;
  }
 }
 safe_copy(out,cap,dots);
}
static void weather_icon(Drawable d,int x,int y,int code){
 unsigned long c=(code==0||code==1||code==2)?GOLD:BLUE;
 color(c);
 if(code==0||code==1||code==2){XDrawArc(dpy,d,gc,x+3,y+2,9,9,0,360*64);XDrawLine(dpy,d,gc,x+7,y,x+7,y+2);XDrawLine(dpy,d,gc,x+7,y+13,x+7,y+15);}
 else if(code==61||code==63||code==65||code==80||code==81||code==82){XDrawArc(dpy,d,gc,x,y+3,15,10,10*64,160*64);XDrawLine(dpy,d,gc,x+3,y+12,x+12,y+12);XDrawLine(dpy,d,gc,x+3,y+14,x+1,y+17);XDrawLine(dpy,d,gc,x+9,y+14,x+7,y+17);}
 else {XDrawArc(dpy,d,gc,x,y+3,15,10,10*64,160*64);XDrawLine(dpy,d,gc,x+2,y+12,x+13,y+12);}
}
/* Small layout pictograms use X11 primitives rather than font glyphs.
 * splith: columns, splitv: rows, stacked: overlapping windows. */
static void layout_icon(Drawable d,int x,int y,const char *layout,
                        unsigned long c){
 color(c);
 if(!strcmp(layout,"stacked")){
  XDrawRectangle(dpy,d,gc,x+bar_px(4),y,bar_px(14),bar_px(11));
  XDrawRectangle(dpy,d,gc,x+bar_px(2),y+bar_px(3),bar_px(14),bar_px(11));
  XDrawRectangle(dpy,d,gc,x,y+bar_px(6),bar_px(14),bar_px(11));
  XDrawLine(dpy,d,gc,x+bar_px(2),y+bar_px(9),x+bar_px(12),y+bar_px(9));
 }else{
  XDrawRectangle(dpy,d,gc,x,y,bar_px(18),bar_px(16));
  if(!strcmp(layout,"splitv")){
   XDrawLine(dpy,d,gc,x,y+bar_px(8),x+bar_px(18),y+bar_px(8));
  }else if(!strcmp(layout,"tabbed")){
   XDrawLine(dpy,d,gc,x,y+bar_px(5),x+bar_px(18),y+bar_px(5));
   XDrawLine(dpy,d,gc,x+bar_px(9),y,x+bar_px(9),y+bar_px(5));
  }else{
   XDrawLine(dpy,d,gc,x+bar_px(9),y,x+bar_px(9),y+bar_px(16));
  }
 }
}
static void forecast_day_label(const char *iso,char *dst,size_t len){
 int yy=0,mm=0,dd=0;
 if(sscanf(iso,"%d-%d-%d",&yy,&mm,&dd)!=3){snprintf(dst,len,"--");return;}
 struct tm t={.tm_year=yy-1900,.tm_mon=mm-1,.tm_mday=dd,.tm_hour=12,.tm_isdst=-1};
 if(mktime(&t)==(time_t)-1){snprintf(dst,len,"--");return;}
 static const char *days[]={"Ne","Po","Út","St","Čt","Pá","So"};
 snprintf(dst,len,"%s %d.%d.",days[t.tm_wday],dd,mm);
}
static void weather_icon_bar(Drawable d,int x,int y,int code){
 unsigned long c=(code==0||code==1||code==2)?GOLD:BLUE;
 color(c);
 if(code==0||code==1||code==2){
  XDrawArc(dpy,d,gc,x+4,y+3,12,12,0,360*64);
  XDrawLine(dpy,d,gc,x+9,y,x+9,y+3);
  XDrawLine(dpy,d,gc,x+9,y+15,x+9,y+19);
 }else if(code==61||code==63||code==65||code==80||code==81||code==82){
  XDrawArc(dpy,d,gc,x,y+4,19,13,10*64,160*64);
  XDrawLine(dpy,d,gc,x+4,y+16,x+16,y+16);
  XDrawLine(dpy,d,gc,x+5,y+18,x+3,y+22);
  XDrawLine(dpy,d,gc,x+13,y+18,x+11,y+22);
 }else{
  XDrawArc(dpy,d,gc,x,y+4,19,13,10*64,160*64);
  XDrawLine(dpy,d,gc,x+3,y+16,x+17,y+16);
 }
}
/* Minimalist stopwatch, drawn directly with Xlib: no extra icon font.
 * The face, upper stem and small side pusher remain legible on both panels.
 * Color is supplied by the timer state (green=running, gold=paused). */
static void stopwatch_icon(Drawable d,int x,int y,int diameter,unsigned long c){
 int cx=x+diameter/2, cy=y+4+diameter/2;
 color(c);
 /* Rounded outline and hands, with temporary 2px stroke. */
 XSetLineAttributes(dpy,gc,2,LineSolid,CapRound,JoinRound);
 XDrawArc(dpy,d,gc,x+1,y+4,diameter-3,diameter-3,0,360*64);
 XDrawLine(dpy,d,gc,cx,cy,cx+diameter/5,cy-diameter/5);
 XSetLineAttributes(dpy,gc,0,LineSolid,CapButt,JoinMiter);
 /* Crown and the characteristic right-hand button distinguish a stopwatch
  * from the old plain clock face. */
 XFillRectangle(dpy,d,gc,cx-2,y,5,3);
 XDrawLine(dpy,d,gc,cx,y+3,cx,y+4);
 XDrawLine(dpy,d,gc,x+diameter-5,y+2,x+diameter-2,y+5);
 XFillArc(dpy,d,gc,cx-1,cy-1,3,3,0,360*64);
}
static void battery_icon(Drawable d,int x,int y,int pct,int plugged,unsigned long c){
 color(c);XDrawRectangle(dpy,d,gc,x,y,21,12);
 XFillRectangle(dpy,d,gc,x+22,y+4,3,5);
 int n=pct<0?0:(pct>100?100:pct)*19/100;
 if(n)fill(d,x+2,y+2,n,9,c);
 if(plugged){color(GREEN);XDrawLine(dpy,d,gc,x+11,y-3,x+7,y+8);XDrawLine(dpy,d,gc,x+7,y+8,x+14,y+8);}
}
static void draw_button(Drawable d,int x,int y,int w,int h,const char *s,unsigned long accent){roundrect(d,x,y,w,h,10,BG2);textdraw(d,x,y+7,w,s,accent,1,0);}
/* ---- NET | CPU | RAM rings (1.0.24) ---- */
#define TRACK 0xff504945UL
static unsigned long ram_ink(int p){return p<0?MUTED:p<conf.ram_warn?GREEN:p<conf.ram_crit?GOLD:RED;}
static unsigned long cpu_ink(int p){return p<0?MUTED:p<conf.cpu_warn?GREEN:p<conf.cpu_crit?GOLD:RED;}
/* Icon-only ring: grey track, coloured arc clockwise from 12 o'clock.
 * which: 0 NET, 1 CPU, 2 RAM; active = its panel is open (lighter track). */
static void meter_ring(Drawable d,int x,int barh,int dia,int which,int active){
 int pct=which==0?net_pct:which==1?cpu_pct:ram_pct,lw=panel_large(barh)?3:2,y=(barh-dia)/2;
 unsigned long ink=which==0?BLUE:which==1?cpu_ink(pct):ram_ink(pct);
 XSetLineAttributes(dpy,gc,lw,LineSolid,CapRound,JoinRound);
 /* Offline network: the whole track turns red instead of grey. */
 color(which==0&&net_seen&&pct<0?RED:active?MUTED:TRACK);
 XDrawArc(dpy,d,gc,x,y,(unsigned)dia,(unsigned)dia,0,360*64);
 if(pct>0){color(ink);XDrawArc(dpy,d,gc,x,y,(unsigned)dia,(unsigned)dia,90*64,-((pct>100?100:pct)*360*64/100));}
 XSetLineAttributes(dpy,gc,0,LineSolid,CapButt,JoinMiter);
}
/* Text whose right edge ends at x=right (textdraw adds a 4 px inset). */
static void rtext(Drawable d,int right,int top,const char *s,unsigned long col){int w=text_width(s,0);textdraw(d,right-w-4,top,w+8,s,col,0,0);}
/* kB -> "1,5 GiB" / "512 MiB" with a Czech decimal comma. */
static void size_kb(char *d,size_t n,unsigned long kb){if(kb>=1048576UL){unsigned long t=(kb*10+524288UL)/1048576UL;snprintf(d,n,"%lu,%lu GiB",t/10,t%10);}else snprintf(d,n,"%lu MiB",(kb+512)/1024);}
/* Bytes/s, decimal units like browsers and speed tests. */
static void net_rate(char *d,size_t n,unsigned long long b){if(b>=1000000ULL){unsigned long long t=(b+50000ULL)/100000ULL;snprintf(d,n,"%llu,%llu MB/s",t/10,t%10);}else if(b>=1000ULL)snprintf(d,n,"%llu kB/s",(b+500ULL)/1000ULL);else snprintf(d,n,"%llu B/s",b);}
/* 256*log2(x), linear between powers of two: no libm needed for a ring. */
static unsigned log2_256(unsigned long long x){unsigned m=0;if(x<1)return 0;while(m<63&&(x>>(m+1)))m++;return m*256+(unsigned)(((x-(1ULL<<m))*256ULL)>>m);}
/* Log scale: idle = empty, ~10 kB/s = a quarter, [net] max_mbit = full.
 * Linear would leave ordinary browsing invisible next to a 100 Mbit line. */
static int net_ring_pct(unsigned long long b){unsigned top=log2_256(1+(unsigned long long)conf.net_max_mbit*125ULL);int p;if(b<200)return 0;p=top?(int)(100U*log2_256(1+b/1000)/top):0;return p<4?4:p>100?100:p;}
static int cpu_rows(void){int n=cpu_n>0?cpu_n:4;n=(n+1)/2;return n>8?8:n;}
/* Top-5 list shared by the RAM and CPU panels; share = faint bar width. */
static void meter_list(Drawable d,int w,int y0,const MeterTop *t,int count,int cpu){
 char v[40];int inner=w-36;
 for(int i=0;i<count;i++){
  int y=y0+i*30;unsigned long share=cpu?(unsigned long)inner*(t[i].val>1000?1000:t[i].val)/1000:t[0].val?(unsigned long)inner*t[i].val/t[0].val:0;
  if(share>=14)roundrect(d,18,y,(int)share,26,6,BG2);
  textdraw(d,22,y+1,inner-120,t[i].name,INK,0,0);
  if(t[i].count>1){snprintf(v,sizeof v,"×%d",t[i].count);int nw=text_width(t[i].name,0);if(nw<inner-170)textdraw(d,22+nw+6,y+1,60,v,MUTED,0,0);}
  if(cpu)snprintf(v,sizeof v,"%lu,%lu %%",t[i].val/10,t[i].val%10);else size_kb(v,sizeof v,t[i].val);
  rtext(d,w-24,y+1,v,INK);
 }
}
static void meter_header(Drawable d,int w,const char *title,const char *value,unsigned long col,int pct){
 textdraw(d,18,16,w-36,title,INK,0,1);if(value)rtext(d,w-18,20,value,col);
 if(pct>=0){roundrect(d,18,62,w-36,8,4,TRACK);int f=(w-36)*pct/100;if(f<8)f=8;roundrect(d,18,62,f,8,4,col);}
}
static void render_ram_panel(Drawable d,int w){
 static const char *keys[]={"Využito","Dostupné","Cache a buffery","Swap"};char v[64],a[24],b[24];
 if(ram_pct<0||!ram_total){meter_header(d,w,"Paměť RAM",NULL,MUTED,-1);textdraw(d,18,80,w-36,"Čekám na data z helperu…",MUTED,0,0);return;}
 snprintf(v,sizeof v,"%d %%",ram_pct);meter_header(d,w,"Paměť RAM",v,ram_ink(ram_pct),ram_pct);
 for(int i=0;i<4;i++){int y=80+i*28;
  if(i==0){size_kb(a,sizeof a,ram_total-ram_avail);size_kb(b,sizeof b,ram_total);snprintf(v,sizeof v,"%s z %s",a,b);}
  else if(i==1)size_kb(v,sizeof v,ram_avail);else if(i==2)size_kb(v,sizeof v,ram_cache);
  else if(!ram_swaptotal)snprintf(v,sizeof v,"vypnutý");
  else{size_kb(a,sizeof a,ram_swaptotal-(ram_swapfree<ram_swaptotal?ram_swapfree:ram_swaptotal));size_kb(b,sizeof b,ram_swaptotal);snprintf(v,sizeof v,"%s z %s",a,b);}
  textdraw(d,18,y,w-160,keys[i],MUTED,0,0);rtext(d,w-18,y,v,INK);}
 fill(d,18,196,w-36,1,TRACK);textdraw(d,18,204,w-36,"Nejvíc paměti",MUTED,0,0);rtext(d,w-18,204,"podle programu",MUTED);
 if(ram_top_count<0)textdraw(d,18,236,w-36,"Načítám procesy…",MUTED,0,0);
 meter_list(d,w,234,ram_top,ram_top_count,0);
}
static void render_cpu_panel(Drawable d,int w){
 char v[64];int rows=cpu_rows(),colw=(w-48)/2,y,sep;
 if(cpu_pct<0){meter_header(d,w,"Procesor",NULL,MUTED,-1);textdraw(d,18,80,w-36,"Čekám na data z helperu…",MUTED,0,0);return;}
 snprintf(v,sizeof v,"%d %%",cpu_pct);meter_header(d,w,"Procesor",v,cpu_ink(cpu_pct),cpu_pct);
 /* Per-core rows in two columns; a dim bar behind each shows its load. */
 int shown=cpu_n<rows*2?cpu_n:rows*2;
 for(int i=0;i<shown;i++){int x=18+(i%2)*(colw+12),pc=cpu_core[i];y=80+(i/2)*28;
  if(colw*pc/100>=8)roundrect(d,x,y,colw*pc/100,26,6,pc>=conf.cpu_crit?0xff5c2a26UL:pc>=conf.cpu_warn?0xff554820UL:BG2);
  snprintf(v,sizeof v,"Jádro %d",i+1);textdraw(d,x+2,y+1,colw-60,v,MUTED,0,0);
  snprintf(v,sizeof v,"%d %%",pc);rtext(d,x+colw-6,y+1,v,cpu_ink(pc));}
 y=80+rows*28;
 snprintf(v,sizeof v,"%d,%02d  %d,%02d  %d,%02d",cpu_load[0]/100,cpu_load[0]%100,cpu_load[1]/100,cpu_load[1]%100,cpu_load[2]/100,cpu_load[2]%100);
 textdraw(d,18,y,w-200,"Zátěž 1/5/15 min",MUTED,0,0);rtext(d,w-18,y,v,INK);y+=28;
 if(cpu_mhz>0){int t=(cpu_mhz+50)/100;snprintf(v,sizeof v,"%d,%d GHz",t/10,t%10);}else snprintf(v,sizeof v,"–");
 textdraw(d,18,y,w-160,"Frekvence (průměr)",MUTED,0,0);rtext(d,w-18,y,v,INK);
 sep=y+38;fill(d,18,sep,w-36,1,TRACK);textdraw(d,18,sep+8,w-36,"Nejvíc CPU",MUTED,0,0);rtext(d,w-18,sep+8,"podle programu",MUTED);
 if(cpu_top_count<0)textdraw(d,18,sep+40,w-36,"Měřím procesy…",MUTED,0,0);
 else if(cpu_top_count==0)textdraw(d,18,sep+40,w-36,"Procesor odpočívá",MUTED,0,0);
 meter_list(d,w,sep+38,cpu_top,cpu_top_count,1);
}
static void render_net_panel(Drawable d,int w){
 static const char *keys[]={"↓ Stahování","↑ Odesílání","Staženo od připojení","Odesláno od připojení","Měřítko grafu"};
 char v[64],r[32];int inner=w-36,gy=60,gh=80,mid=gy+gh/2;unsigned long long peak=64000ULL;
 textdraw(d,18,16,w-36,"Síť",INK,0,1);
 if(!net_seen){textdraw(d,18,80,w-36,"Čekám na data z helperu…",MUTED,0,0);return;}
 if(net_pct<0){rtext(d,w-18,20,"bez připojení",RED);textdraw(d,18,72,w-36,"Žádná výchozí trasa (route).",MUTED,0,0);textdraw(d,18,100,w-36,"Kabel, Wi-Fi nebo NetworkManager?",MUTED,0,0);return;}
 rtext(d,w-18,20,net_iface,MUTED);
 /* Mirrored history: download grows up, upload down; newest on the right. */
 for(int i=0;i<net_hist_n;i++){int k=(net_hist_pos-net_hist_n+i+NET_HIST)%NET_HIST;if(net_hist_rx[k]>peak)peak=net_hist_rx[k];if(net_hist_tx[k]>peak)peak=net_hist_tx[k];}
 roundrect(d,18,gy,inner,gh,8,BG2);
 for(int i=0;i<net_hist_n;i++){int k=(net_hist_pos-net_hist_n+i+NET_HIST)%NET_HIST,slot=NET_HIST-net_hist_n+i;
  int x0=22+(inner-8)*slot/NET_HIST,x1=22+(inner-8)*(slot+1)/NET_HIST,bw=x1-x0-1<1?1:x1-x0-1;
  int hd=(int)((unsigned long long)(gh/2-4)*net_hist_rx[k]/peak),hu=(int)((unsigned long long)(gh/2-4)*net_hist_tx[k]/peak);
  if(hd>0)fill(d,x0,mid-hd,bw,hd,BLUE);
  if(hu>0)fill(d,x0,mid+1,bw,hu,GOLD);}
 fill(d,22,mid,inner-8,1,TRACK);
 for(int i=0;i<5;i++){int y=152+i*28;unsigned long col=i==0?BLUE:i==1?GOLD:INK;
  if(i==0)net_rate(v,sizeof v,net_rx);else if(i==1)net_rate(v,sizeof v,net_tx);
  else if(i==2)size_kb(v,sizeof v,(unsigned long)(net_rxtotal/1024ULL));else if(i==3)size_kb(v,sizeof v,(unsigned long)(net_txtotal/1024ULL));
  else{net_rate(r,sizeof r,peak);snprintf(v,sizeof v,"max %s",r);col=MUTED;}
  textdraw(d,18,y,w-170,keys[i],MUTED,0,0);rtext(d,w-18,y,v,col);}
}
static unsigned long parse_color(const char *str,unsigned long fallback){unsigned int r,g,b;if(str[0]=='#'&&strlen(str)==7&&sscanf(str+1,"%02x%02x%02x",&r,&g,&b)==3)return 0xff000000UL|(r<<16)|(g<<8)|b;return fallback;}
static void date_text(char *d,size_t dc,char *t,size_t tc){
 time_t now=time(NULL);struct tm a;
 if(!localtime_r(&now,&a)){
  snprintf(d,dc,"-- --.--.");snprintf(t,tc,"--:--");return;
 }
 island_czech_day_date(&a,d,dc);
 strftime(t,tc,"%H:%M",&a);
}
static void destroy_monitor(Monitor *m){if(m->clk){XDestroyWindow(dpy,m->clk);m->clk=0;}if(m->pop){XDestroyWindow(dpy,m->pop);m->pop=0;}if(m->bar){XDestroyWindow(dpy,m->bar);m->bar=0;}}
static void set_atom(Window win,const char *name,const char *value){Atom a=XInternAtom(dpy,name,False),v=XInternAtom(dpy,value,False);XChangeProperty(dpy,win,a,XA_ATOM,32,PropModeReplace,(unsigned char*)&v,1);}
/* EWMH partial strut: reserve only the monitor's portion of the top edge.
 * In i3 the DOCK window itself provides the work-area reservation; these
 * properties also describe the reservation to other EWMH-aware WMs. */
static void reserve_top(Window win,int x,int y,int w,int h){
 if(y!=0||x<0||w<=0||h<=0)return; /* no fake root-wide reservation */
 unsigned long strut[4]={0,0,(unsigned long)h,0};
 unsigned long partial[12]={0,0,(unsigned long)h,0,0,0,0,0,
                           (unsigned long)x,(unsigned long)(x+w-1),0,0};
 Atom a=XInternAtom(dpy,"_NET_WM_STRUT",False);
 XChangeProperty(dpy,win,a,XA_CARDINAL,32,PropModeReplace,(unsigned char*)strut,4);
 a=XInternAtom(dpy,"_NET_WM_STRUT_PARTIAL",False);
 XChangeProperty(dpy,win,a,XA_CARDINAL,32,PropModeReplace,(unsigned char*)partial,12);
}
static Window create_window(int x,int y,int w,int h,int dock){XSetWindowAttributes attr={0};attr.colormap=cmap;attr.border_pixel=0;attr.background_pixel=0;attr.event_mask=ExposureMask|ButtonPressMask|KeyPressMask|StructureNotifyMask|VisibilityChangeMask|(dock?PointerMotionMask|LeaveWindowMask:0);attr.override_redirect=(!dock || overlay_bar || (preview_mode && !reserve_mode))?True:False;
 Window win=XCreateWindow(dpy,root,x,y,(unsigned)w,(unsigned)h,0,depth,InputOutput,visual,CWColormap|CWBorderPixel|CWBackPixel|CWEventMask|CWOverrideRedirect,&attr);
 /* Exact Picom targeting without affecting other docks or app windows. */
 XClassHint hint={.res_name=dock?"i3-island":"i3-island-popup",.res_class="I3Island"};
 XSetClassHint(dpy,win,&hint);
 if(dock){
  /* Prevent the dock from stealing the focused i3 client used by layout IPC. */
  XWMHints wmh={0};wmh.flags=InputHint;wmh.input=False;XSetWMHints(dpy,win,&wmh);

  if((!preview_mode||reserve_mode)&&!overlay_bar){
   set_atom(win,"_NET_WM_WINDOW_TYPE","_NET_WM_WINDOW_TYPE_DOCK");
   reserve_top(win,x,y,w,h);
  }
  XStoreName(dpy,win,preview_mode?"i3-island preview":"i3-island dock");
 }else XStoreName(dpy,win,"i3-island popup");if(!(dock&&overlay_bar))XMapRaised(dpy,win);return win;}
static int findmon(const char *name){for(int i=0;i<nmon;i++)if(!strcmp(mon[i].name,name))return i;return -1;}
static void refresh_outputs(void){
 json_object *list=ipc_query(3,NULL);
 if(!list||!json_object_is_type(list,json_type_array)){
  if(list)json_object_put(list);
  if(debug_mode)fprintf(stderr,"i3-island: nepodařilo se získat výstupy i3\n");
  return;
 }
 Monitor candidate[MAX_MON]={0};int count=0;
 int a=json_object_array_length(list);
 for(int j=0;j<a&&count<MAX_MON;j++){
  json_object *o=json_object_array_get_idx(list,j),*rect=jobj(o,"rect");
  if(!jbool(o,"active")||!rect)continue;
  Monitor *m=&candidate[count];safe_copy(m->name,sizeof m->name,jstr(o,"name"));
  m->x=jnum(rect,"x");m->y=jnum(rect,"y");m->w=jnum(rect,"width");m->h=jnum(rect,"height");
  if(m->w<=0||m->h<=0)continue;
  m->height=!strcmp(m->name,"eDP-1")?43:32;
  m->fontpx=panel_large(m->height)?22:18;
  count++;
 }
 json_object_put(list);
 /* i3 may emit output events that do not change output geometry. Avoid
  * destroying/recreating our X11 windows: a managed dock can otherwise
  * repeatedly reflow the work area and make the entire desktop jump. */
 int same=(count==nmon);
 for(int i=0;same&&i<count;i++)if(strcmp(mon[i].name,candidate[i].name)||
  mon[i].x!=candidate[i].x||mon[i].y!=candidate[i].y||
  mon[i].w!=candidate[i].w||mon[i].h!=candidate[i].h||
  mon[i].height!=candidate[i].height)same=0;
 if(same)return;
 char active_name[64]="";
 if(chosen_mon>=0&&chosen_mon<nmon)safe_copy(active_name,sizeof active_name,mon[chosen_mon].name);
 for(int i=0;i<nmon;i++)destroy_monitor(&mon[i]);
 memcpy(mon,candidate,sizeof mon);nmon=count;chosen_mon=0;
 for(int i=0;i<nmon;i++){
  Monitor *m=&mon[i];
  m->bar=create_window(m->x,m->y,m->w,m->height,1);
  m->enabled=1;m->mapped=!overlay_bar;m->peek=0;
  if(active_name[0]&&!strcmp(active_name,m->name))chosen_mon=i;
  if(debug_mode)fprintf(stderr,"i3-island: %s %dx%d+%d+%d výška=%d okno=0x%lx preview=%d reserve=%d\n",
   m->name,m->w,m->h,m->x,m->y,m->height,(unsigned long)m->bar,preview_mode,reserve_mode);
 }
}
static json_object *find_tree_id(json_object *node,int64_t id,int depthloop){
 if(!node||depthloop>64)return NULL;
 json_object *key=jobj(node,"id");
 if(key&&json_object_get_int64(key)==id)return node;
 const char *lists[]={"nodes","floating_nodes"};
 for(int k=0;k<2;k++){json_object *arr=jobj(node,lists[k]);
  if(json_object_is_type(arr,json_type_array))for(int i=0;i<(int)json_object_array_length(arr);i++){
   json_object *found=find_tree_id(json_object_array_get_idx(arr,i),id,depthloop+1);if(found)return found;
  }
 }return NULL;
}
/* i3 nests split/tab/stack containers; use the focused window's parent
 * layout where possible, instead of always reading workspace.layout. */
static int focused_parent_layout(json_object *node,const char *parent,
                                 char *out,size_t n,int level){
 if(!node||level>64)return 0;
 if(jbool(node,"focused")){
  safe_copy(out,n,parent&&*parent?parent:jstr(node,"layout"));
  return 1;
 }
 const char *own=jstr(node,"layout");
 const char *lists[]={"nodes","floating_nodes"};
 for(int k=0;k<2;k++){
  json_object *arr=jobj(node,lists[k]);
  if(!json_object_is_type(arr,json_type_array))continue;
  for(int j=0;j<(int)json_object_array_length(arr);j++)
   if(focused_parent_layout(json_object_array_get_idx(arr,j),own,out,n,level+1))
    return 1;
 }
 return 0;
}
static char urg_name[160]; /* 2.0: a window that wants attention */
static void walk_tree(json_object *node,const char *workspace,int depthloop){if(!node||depthloop>64)return;const char *type=jstr(node,"type"),*current=workspace;
 if(!strcmp(type,"con")&&jbool(node,"urgent")&&*jstr(node,"name")&&!urg_name[0])safe_copy(urg_name,sizeof urg_name,jstr(node,"name"));
 if(!strcmp(type,"workspace")){current=jstr(node,"name");for(int i=0;i<nmon;i++)if(!strcmp(mon[i].wsname,current)){
 safe_copy(mon[i].layout,sizeof mon[i].layout,jstr(node,"layout"));
 /* Focused nested layouts override the workspace-level default. */
 (void)focused_parent_layout(node,NULL,mon[i].layout,sizeof mon[i].layout,0);
 json_object *focus=jobj(node,"focus");if(json_object_is_type(focus,json_type_array)&&json_object_array_length(focus)>0){
  int64_t id=json_object_get_int64(json_object_array_get_idx(focus,0));
  json_object *picked=find_tree_id(node,id,0);if(picked&&*jstr(picked,"name"))safe_copy(mon[i].title,sizeof mon[i].title,jstr(picked,"name"));
 }
 }}
 if(!strcmp(type,"con")&&jbool(node,"focused")&&current&&*current){for(int i=0;i<nmon;i++)if(!strcmp(mon[i].wsname,current))safe_copy(mon[i].title,sizeof mon[i].title,jstr(node,"name"));}
 json_object *nodes=jobj(node,"nodes");if(json_object_is_type(nodes,json_type_array))for(int i=0;i<(int)json_object_array_length(nodes);i++)walk_tree(json_object_array_get_idx(nodes,i),current,depthloop+1);
 nodes=jobj(node,"floating_nodes");if(json_object_is_type(nodes,json_type_array))for(int i=0;i<(int)json_object_array_length(nodes);i++)walk_tree(json_object_array_get_idx(nodes,i),current,depthloop+1);
}
static void refresh_workspaces(void){json_object *ws=ipc_query(1,NULL);if(!ws)return;int before=chosen_mon;
 for(int j=0;j<nmon;j++){memset(mon[j].work,0,sizeof mon[j].work);mon[j].urgent=0;mon[j].active_tag=0;mon[j].title[0]=0;mon[j].wsname[0]=0;}
 int n=json_object_array_length(ws);for(int i=0;i<n;i++){json_object *w=json_object_array_get_idx(ws,i);int m=findmon(jstr(w,"output")),number=jnum(w,"num");if(m<0||number<1||number>9)continue;mon[m].work[number]=1;if(jbool(w,"urgent"))mon[m].urgent|=1<<number;if(jbool(w,"visible")){mon[m].active_tag=number;safe_copy(mon[m].wsname,sizeof mon[m].wsname,jstr(w,"name"));}if(jbool(w,"focused"))chosen_mon=m;}
 json_object_put(ws);if(before!=chosen_mon&&panel&&panel!=12)close_panel();json_object *tree=ipc_query(4,NULL);urg_name[0]=0;if(tree){walk_tree(tree,"",0);json_object_put(tree);}
 }
/* ---- Capsules from island.conf (1.0.25) ----
 * Every module measures itself, the capsule adds padding and gaps. With the
 * default island.conf the result is pixel-identical to 1.0.24. */
typedef struct {
 char date[40],clock[20],battery[16],temp[24],title[NAME_LEN],countdown[16],wday[16],live[176];
 int large,h,pad,sep_gap,sep_h,ring_d,ring_gap,tag_gap,tag_min,weather_gap,caffeine_gap,timer_color;
} BarFrame;
static int is_meter(int id){return id==IM_NET||id==IM_CPU||id==IM_RAM;}
/* 2.0: live activities (below) */
static char live_text[160];static int live_icon_w(int h);static void live_fit(char *out,size_t cap,const char *text,int max);
static void live_draw(Pixmap pix,int x,const BarFrame *f,int ty);static void live_click(void);static void today_take(const char *date);
static void live_tick(void);static void pl_read(void);static void spawn_sh(const char *cmd);static void set_nonblock(int fd);static int pl_fd;static unsigned long live_until;
/* ---- 1.1: one capsule ----------------------------------------------------
 * style = single: at rest the capsule shows workspace dots, weather and the
 * time (+ running timer, caffeine, a low battery, problem rings). Pointing
 * at it, or an open panel, shows everything from the center and right
 * lines. bar_layout() says what each capsule shows; paint and clicks use it. */
#define ID_DOTS 98 /* pseudo module: page dots of the workspaces */
#define ID_WDAY 97 /* pseudo module: the weekday before the time (1.1.4) */
#define ID_BATSEG 96 /* 1.2: battery as a 5-segment gauge + percent */
#define ID_CLOCK 95  /* 1.2: weekday + time (1.3: on the capsule, no box) */
#define ID_NUMS 94   /* 1.3: clickable workspace numbers (expanded) */
#define ID_LIVE 93   /* 2.0: live activity (song, event, attention) */
static int live_on(int mi);
#define MORPH_MS 120
static unsigned long morph_until=0,morph_frame=0;
static int bar_alerts(void){int a=0;
 if(net_seen&&net_pct<0)a|=1;
 if(cpu_pct>=conf.cpu_crit)a|=2;
 if(ram_pct>=conf.ram_crit)a|=4;
 return a;}
static int bar_expanded(Monitor *m,int mi){return m->expand||(panel&&panel!=8&&mi==chosen_mon);}
static void bar_layout(Monitor *m,int mi,unsigned char it[ISLAND_CAPS][ISLAND_CAP_ITEMS],int n[ISLAND_CAPS]){
 int has_tags=island_conf_has(&conf,IM_TAGS);
 memcpy(n,conf.n,sizeof conf.n);memcpy(it,conf.item,sizeof conf.item);
 if(!conf.single)return;
 n[0]=n[1]=n[2]=0;
#define BAR_ADD(id) do{if(n[1]<ISLAND_CAP_ITEMS)it[1][n[1]++]=(unsigned char)(id);}while(0)
 /* 1.1.2: the workspaces sit in the middle of the row: at rest page dots
  * between the weather and the time, pointing at the capsule turns them
  * into the clickable icons (center line | workspaces | right line). */
 /* 1.3: the orbit stays; unfolded it gets the clickable numbers */
 {int ex=bar_expanded(m,mi),mid=has_tags?ID_DOTS:IM_SEP;
 if(ex){
  static const int order[ISLAND_CAPS]={1,2,0};
  for(int o=0;o<ISLAND_CAPS;o++){int c=order[o];
   if(o==1){while(n[1]&&it[1][n[1]-1]==IM_SEP)n[1]--;if(n[1]||mid!=IM_SEP)BAR_ADD(mid);}
   else if(o==2&&conf.n[0]>(has_tags?1:0)&&n[1]&&it[1][n[1]-1]!=IM_SEP)BAR_ADD(IM_SEP);
   for(int i=0;i<conf.n[c];i++){int id=conf.item[c][i];
    if(id==IM_TAGS)continue;
    if(id==IM_SEP){if(n[1]&&it[1][n[1]-1]!=IM_SEP&&it[1][n[1]-1]!=mid)BAR_ADD(IM_SEP);continue;}
    BAR_ADD(id);}}
 }else{
  int a=bar_alerts();
  /* 1.1.4: the stopwatch only while a timer really runs (a chosen work
   * mode stays "paused" for days), the weekday and the battery always */
  /* 1.2 (instrument panel): weather | workspaces | battery | weekday+time
   * at the far right. A running timer comes first, caffeine and problem
   * rings sit before the clock. */
  int live=live_on(mi);
  if(live){BAR_ADD(ID_LIVE);BAR_ADD(IM_SEP);} /* 2.0: a live activity leads */
  if(mi==chosen_mon&&timer_state==1&&island_conf_has(&conf,IM_TIMER))BAR_ADD(IM_TIMER);
  if(!live&&island_conf_has(&conf,IM_WEATHER))BAR_ADD(IM_WEATHER);
  if(has_tags)BAR_ADD(ID_DOTS);
  if(battery_pct>=0&&island_conf_has(&conf,IM_BATTERY))BAR_ADD(ID_BATSEG);
  if(caffeine_state==1&&island_conf_has(&conf,IM_CAFFEINE))BAR_ADD(IM_CAFFEINE);
  if((a&1)&&island_conf_has(&conf,IM_NET))BAR_ADD(IM_NET);
  if((a&2)&&island_conf_has(&conf,IM_CPU))BAR_ADD(IM_CPU);
  if((a&4)&&island_conf_has(&conf,IM_RAM))BAR_ADD(IM_RAM);
  if(island_conf_has(&conf,IM_TIME))BAR_ADD(ID_CLOCK);
 }}
#undef BAR_ADD
 while(n[1]&&it[1][n[1]-1]==IM_SEP)n[1]--;
}
/* Icons that carry their own padding inside their slot. */
static int self_padded(int id){return id==IM_LAYOUT||id==IM_TIMER||id==IM_NOTES;}
static int item_gap(const BarFrame *f,int a,int b){
 if(a==IM_SEP||b==IM_SEP)return 0;
 if(a==ID_WDAY&&b==IM_TIME)return bar_px(6); /* "Pá 21:46" reads as one */
 if(is_meter(a)&&is_meter(b))return f->ring_gap;
 if(self_padded(a)||self_padded(b))return 0;
 if(a==IM_TITLE||b==IM_TITLE)return f->weather_gap;
 if((a==IM_WEATHER&&b==IM_CAFFEINE)||(a==IM_CAFFEINE&&b==IM_WEATHER))return f->caffeine_gap;
 return f->sep_gap;
}
static int tags_width(Monitor *m,const BarFrame *f){
 int n=0,w=0;
 for(int j=1;j<=9;j++)if(m->work[j]||m->active_tag==j){
  n++;
#ifdef HAVE_XFT
  int tw=tag_text_width(f->h,j);if(tw<f->tag_min)tw=f->tag_min;w+=tw;
#else
  w+=f->tag_min;
#endif
 }
 if(n>1)w+=f->tag_gap*(n-1);
 return w<bar_px(16)?bar_px(16):w;
}
/* Gold glow of the shown workspace dot, mixed by hand over the capsule
 * colour: the bar is an ARGB window, a translucent fill would punch a hole. */
static unsigned long mix_over_pill(unsigned long top,int a256){
 unsigned long bg=use_argb?PILL_GLASS:BG,out=bg&0xff000000UL;
 for(int sh=0;sh<24;sh+=8){unsigned long b=(bg>>sh)&255,t=(top>>sh)&255;
  out|=((b*(256-a256)+t*a256)>>8)<<sh;}
 return out;}
/* 1.2: workspace glyphs drawn with the font from "tagfont" (the user's
 * Predator font maps the digits to glyphs). NULL when the font is missing
 * or turned off: then the page dots stay. */
#ifdef HAVE_XFT
static XftFont *glyph_font(int h){
 static XftFont *f[2];static char name_for[2][64];static int tried[2];int big=h>=40;
 if(!conf.tagfont[0])return NULL;
 if(tried[big]&&!strcmp(name_for[big],conf.tagfont))return f[big];
 if(f[big]){XftFontClose(dpy,f[big]);f[big]=NULL;}
 tried[big]=1;snprintf(name_for[big],sizeof name_for[big],"%s",conf.tagfont);
 {char name[128];FcChar8 *fam=NULL;
  snprintf(name,sizeof name,"%s:pixelsize=%d",conf.tagfont,big?24:18);
  f[big]=XftFontOpenName(dpy,DefaultScreen(dpy),name);
  /* fontconfig always finds *some* font: accept only the asked family */
  if(f[big]&&(FcPatternGetString(f[big]->pattern,FC_FAMILY,0,&fam)!=FcResultMatch||strcasecmp((const char*)fam,conf.tagfont))){
   XftFontClose(dpy,f[big]);f[big]=NULL;}}
 return f[big];
}
static int glyph_w(int h,int j){
 XftFont *g=glyph_font(h);char num[4];XGlyphInfo e;
 if(!g)return 0;
 snprintf(num,sizeof num,"%d",j);
 XftTextExtentsUtf8(dpy,g,(const FcChar8*)num,(int)strlen(num),&e);return e.xOff>4?e.xOff:4;
}
#else
static void *glyph_font(int h){(void)h;return NULL;}
static int glyph_w(int h,int j){(void)h;(void)j;return 0;}
#endif
/* ---- 1.9: workspaces from island.conf [tagy] ------------------------------
 * Every workspace with windows (and the shown one) gets its look from
 * [tagy]: a glyph from the user's Nerd Font, "tecka" (a big round dot) or
 * "blob" (a 7x6 pixel creature, three shapes taking turns), separately for
 * the shown workspace and the others, per workspace or as the default for
 * all. The shown one is bigger and hops after a switch (a shown blob also
 * blinks: after the hop and then every 6 s); red = wants attention. No
 * glow. The same look folded and unfolded; a click opens the workspace. */
static const char *const blob_shape[3][6]={
 {".#####.","#######","#E##E##","#######","#######",".#####."},
 {"#.....#","##...##","#######","#E###E#","#######",".#####."},
 {"..###..",".#####.","###E###","#######","#######",".##.##."}};
static unsigned long blob_wake=0; /* next blink edge, 0 = none */
static int blob_px(int h){return h>=40?3:2;}
static int tg_gap(int h){return h>=40?9:7;}
static int tg_dot(int h){return h*3/10<7?7:h*3/10;}
#ifdef HAVE_XFT
static const char *const tg_fam[]={"MesloLGM Nerd Font","Symbols Nerd Font","Symbols Nerd Font Mono","JetBrainsMono Nerd Font","Hack Nerd Font","Iosevka Nerd Font","Material Design Icons"};
#define TG_NFAM ((int)(sizeof tg_fam/sizeof *tg_fam))
/* [panel size][family][small/big] */
static XftFont *tg_fonts[2][TG_NFAM][2];static unsigned char tg_tried[2][TG_NFAM][2];
static XftFont *tg_font_for(int h,unsigned cp,int big){
 int t=h>=40;
 for(int i=0;i<TG_NFAM;i++){
  if(!tg_tried[t][i][big]){tg_tried[t][i][big]=1;
   tg_fonts[t][i][big]=XftFontOpen(dpy,DefaultScreen(dpy),XFT_FAMILY,XftTypeString,tg_fam[i],XFT_PIXEL_SIZE,XftTypeDouble,h*(big?0.70:0.56),NULL);}
  if(tg_fonts[t][i][big]&&XftCharExists(dpy,tg_fonts[t][i][big],(FcChar32)cp))return tg_fonts[t][i][big];}
 return NULL;
}
#else
static void *tg_font_for(int h,unsigned cp,int big){(void)h;(void)cp;(void)big;return NULL;}
#endif
/* Look of workspace j (1..9) and its width; a glyph no font has = a dot. */
static int tg_item(int h,int j,int on,unsigned *cp,int *w){
 int kind=island_tag_look(&conf,j-1,on,cp);
 if(kind==ISLAND_TK_GLYPH){
#ifdef HAVE_XFT
  XftFont *fn=tg_font_for(h,*cp,on);
  if(fn){XGlyphInfo e;FcChar32 ch=(FcChar32)*cp;XftTextExtents32(dpy,fn,&ch,1,&e);
   *w=(e.width>e.xOff?e.width:e.xOff)+2;return kind;}
#endif
  kind=ISLAND_TK_DOT;}
 *w=kind==ISLAND_TK_BLOB?7*blob_px(h):tg_dot(h);
 return kind;
}
static int tags_look_width(Monitor *m,int h){
 int w=0,c=0;
 for(int j=1;j<=9;j++){unsigned cp;int iw;
  if(!(m->work[j]||m->active_tag==j))continue;
  tg_item(h,j,m->active_tag==j,&cp,&iw);w+=iw;c++;}
 return c?w+(c-1)*tg_gap(h):0;
}
static void draw_tags_look(Pixmap pix,Monitor *m,const BarFrame *f,int x){
 static const int hop[6]={-1,-2,-3,-2,-1,0};
 int h=f->h,dy=0,blink=0,nblob=0,sc=h>=40?2:1;unsigned long now=now_ms(),since;
 unsigned cpa;
 if(m->dial_to!=m->active_tag||!m->dial_t0){m->dial_to=m->active_tag;m->dial_t0=now;
  if(conf.anim&&morph_until<now+1000)morph_until=now+1000;}
 since=now-m->dial_t0;
 if(conf.anim){
  if(since<540)dy=hop[since/90]*sc;
  if(m->active_tag>=1&&m->active_tag<=9&&island_tag_look(&conf,m->active_tag-1,1,&cpa)==ISLAND_TK_BLOB){
   blink=(since>=700&&since<850)||(since>=1000&&(since-1000)%6000>=5850);
   if(since>=1000){unsigned long k=(since-1000)%6000,edge=now+(k<5850?5850-k:6000-k);
    if(!blob_wake||edge<blob_wake||blob_wake<=now)blob_wake=edge;}}}
 for(int j=1;j<=9;j++){m->tag_x[j]=0;m->tag_w[j]=0;
  if(!(m->work[j]||m->active_tag==j))continue;
  int on=m->active_tag==j,urg=!!(m->urgent&(1<<j)),w,kind;unsigned cp;
  kind=tg_item(h,j,on,&cp,&w);
  unsigned long col=urg?RED:on?(conf.tag_col[0]?conf.tag_col[0]:0xfffe8019UL)
   :conf.tag_col[1]?conf.tag_col[1]:kind==ISLAND_TK_DOT?0xff6a5f55UL:0xff7c6f64UL;
  int yo=on?dy:0;
  if(kind==ISLAND_TK_DOT)roundrect(pix,x,(h-w)/2+yo,w,w,w/2,col);
  else if(kind==ISLAND_TK_BLOB){int px=blob_px(h),yy=(h-6*px)/2+yo,awake=on||urg;
   const char *const *rows=blob_shape[nblob++%3];
   for(int ry=0;ry<6;ry++)for(int rx=0;rx<7;rx++){char c=rows[ry][rx];int X=x+rx*px,Y=yy+ry*px;
    if(c=='.')continue;
    fill(pix,X,Y,px,px,col);
    if(c!='E')continue;
    if(!awake||(on&&blink))fill(pix,X,Y+px/2,px,1,0xff141414UL);
    else{fill(pix,X,Y,px,px,0xff141414UL);fill(pix,X,Y,1,1,0xffffffffUL);}}}
#ifdef HAVE_XFT
  else if(xdraw){XftFont *fn=tg_font_for(h,cp,on);XGlyphInfo e;XftColor xc;FcChar32 ch=(FcChar32)cp;
   XftTextExtents32(dpy,fn,&ch,1,&e);
   xc.pixel=0;xc.color.red=(unsigned short)(((col>>16)&255)*257);xc.color.green=(unsigned short)(((col>>8)&255)*257);
   xc.color.blue=(unsigned short)((col&255)*257);xc.color.alpha=65535;
   XftDrawString32(xdraw,&xc,fn,x+(w-(int)e.width)/2+e.x,(h-(int)e.height)/2+e.y+yo,&ch,1);}
#endif
  m->tag_x[j]=x-tg_gap(h)/2;m->tag_w[j]=w+tg_gap(h);x+=w+tg_gap(h);}
}
/* 1.1.2: 5 px page dots (6 px on the tall panel), the shown one a pill */
static int dot_size(const BarFrame *f){return f->h/6<5?5:f->h/6>7?7:f->h/6;}
static int dots_width(Monitor *m,const BarFrame *f){
 int d=dot_size(f),w=0,c=0;
 if(!glyph_font(f->h))return tags_look_width(m,f->h); /* 1.9: [tagy] */
 if(glyph_font(f->h)){ /* 1.2: glyphs, 7 px apart */
  for(int j=1;j<=9;j++)if(m->work[j]||m->active_tag==j){w+=glyph_w(f->h,j);c++;}
  return c?w+7*(c-1)+8:d;}
 for(int j=1;j<=9;j++)if(m->work[j]||m->active_tag==j){w+=m->active_tag==j?d*14/5:d;c++;}
 return c?w+d*(c-1)+8:d;
}
static int item_width(Monitor *m,const BarFrame *f,int id){
 switch(id){
 case ID_DOTS:return dots_width(m,f);
 case IM_TAGS:return tags_width(m,f);
 case IM_LAYOUT:return bar_px(44);
 case IM_TIMER:return bar_px(18)+(*f->countdown?text_width(f->countdown,0)+bar_px(10):0);
 case IM_NOTES:return bar_px(25);
 case IM_WEATHER:return bar_px(25)+text_width(f->temp,0)+6;
 case IM_CAFFEINE:return bar_px(22);
 case IM_NET:case IM_CPU:case IM_RAM:return f->ring_d;
 case IM_BATTERY:return 25+8+text_width(f->battery,0);
 case IM_DATE:return text_width(f->date,0);
 case ID_WDAY:return text_width(f->wday,0);
 case ID_BATSEG:return 5*4+4*2+6+text_width(f->battery,0);
 case ID_CLOCK:return text_width(f->wday,0)+bar_px(6)+text_width(f->clock,0);
 case ID_LIVE:return *f->live?live_icon_w(f->h)+bar_px(7)+text_width(f->live,0):0;
 case ID_NUMS:{int w=0,c=0;char num[4];
  for(int j=1;j<=9;j++)if(m->work[j]||m->active_tag==j){snprintf(num,sizeof num,"%d",j);w+=text_width(num,0);c++;}
  return c?w+(c-1)*bar_px(7):0;}
 case IM_TIME:return text_width(f->clock,0);
 case IM_SEP:return 2*f->sep_gap+1; /* the line sits in the middle */
 }
 return 0; /* IM_TITLE: flexible */
}
static void draw_item(Pixmap pix,Monitor *m,int mi,const BarFrame *f,int id,int x,int w){
 int h=f->h,ty=(h-23)/2;
#ifdef HAVE_XFT
 if(active_xft(0))ty=(h-active_xft(0)->height)/2-1;
#endif
 switch(id){
 case ID_DOTS:{ /* 1.1.2: page dots in the middle of the row: the shown
                   workspace a gold pill with a glow, red = attention */
  if(!glyph_font(h)){draw_tags_look(pix,m,f,x);break;} /* 1.9: [tagy] */
#ifdef HAVE_XFT
  XftFont *g=glyph_font(h);
  if(g&&xdraw){ /* 1.2: one glyph per workspace, the shown one gold with
                   a soft halo (the glyph again, 1 px around, dimmed) */
   int gx=x+4,base=(h-(g->ascent+g->descent))/2+g->ascent;
   for(int j=1;j<=9;j++){m->tag_w[j]=0;if(!(m->work[j]||m->active_tag==j))continue;
    int on=m->active_tag==j,urg=!!(m->urgent&(1<<j)),gw=glyph_w(h,j);char num[4];
    snprintf(num,sizeof num,"%d",j);
    unsigned long cols[2]={on&&!urg?mix_over_pill(GOLD,90):0,urg?RED:on?GOLD:mix_over_pill(INK,170)};
    for(int pass=0;pass<2;pass++){if(!cols[pass])continue;
     XRenderColor rc={(unsigned short)(((cols[pass]>>16)&255)*257),(unsigned short)(((cols[pass]>>8)&255)*257),(unsigned short)((cols[pass]&255)*257),65535};XftColor xc;
     if(!XftColorAllocValue(dpy,visual,cmap,&rc,&xc))continue;
     if(pass==0){static const int o[8][2]={{-1,0},{1,0},{0,-1},{0,1},{-1,-1},{1,1},{-1,1},{1,-1}};
      for(int k=0;k<8;k++)XftDrawStringUtf8(xdraw,&xc,g,gx+o[k][0],base+o[k][1],(const FcChar8*)num,(int)strlen(num));}
     else XftDrawStringUtf8(xdraw,&xc,g,gx,base,(const FcChar8*)num,(int)strlen(num));
     XftColorFree(dpy,visual,cmap,&xc);}
    m->tag_x[j]=gx-3;m->tag_w[j]=gw+7;gx+=gw+7;
   }
   break;}
#endif
  int d=dot_size(f),gap=d,dx=x+4,dy=h/2-d-2; /* 1.1.3: number under it */
  for(int j=1;j<=9;j++){m->tag_w[j]=0;if(!(m->work[j]||m->active_tag==j))continue;
   int on=m->active_tag==j,urg=!!(m->urgent&(1<<j)),dw=on?d*14/5:d;
   if(on&&!urg){static const int a[3]={28,44,72};
    for(int k=0;k<3;k++){int g=3-k;roundrect(pix,dx-g,dy-g,dw+2*g,d+2*g,(d+2*g)/2,mix_over_pill(GOLD,a[k]));}}
   roundrect(pix,dx,dy,dw,d,d/2,urg?RED:on?GOLD:INK);
#ifdef HAVE_XFT
   if(on&&xdraw){ /* 1.1.3: the workspace number under the shown one */
    static XftFont *tiny[2];static int tried[2];int big=h>=40;
    if(!tried[big]){char name[96];tried[big]=1;
     snprintf(name,sizeof name,"MesloLGM Nerd Font,Commit Mono:pixelsize=%d:bold",h/3<10?10:h/3);
     tiny[big]=XftFontOpenName(dpy,DefaultScreen(dpy),name);}
    if(tiny[big]){char num[4];XGlyphInfo e;XftColor xc;unsigned long col=urg?RED:GOLD;
     XRenderColor rc={(unsigned short)(((col>>16)&255)*257),(unsigned short)(((col>>8)&255)*257),(unsigned short)((col&255)*257),65535};
     snprintf(num,sizeof num,"%d",j);
     XftTextExtentsUtf8(dpy,tiny[big],(const FcChar8*)num,(int)strlen(num),&e);
     if(XftColorAllocValue(dpy,visual,cmap,&rc,&xc)){
      XftDrawStringUtf8(xdraw,&xc,tiny[big],dx+(dw-e.xOff)/2,h-2-tiny[big]->descent,(const FcChar8*)num,(int)strlen(num));
      XftColorFree(dpy,visual,cmap,&xc);}}
   }
#endif
   m->tag_x[j]=dx-gap/2;m->tag_w[j]=dw+gap;
   dx+=dw+gap;
  }
  break;}
 case IM_TAGS:{
  int tx=x;
  for(int j=1;j<=9;j++){m->tag_w[j]=0;if(!(m->work[j]||m->active_tag==j))continue;
   int tw=f->tag_min;
#ifdef HAVE_XFT
   int measured=tag_text_width(h,j);if(measured>tw)tw=measured;
#endif
   m->tag_x[j]=tx;m->tag_w[j]=tw;
#ifdef HAVE_XFT
   tag_draw(pix,tx,0,tw,h,j,j==m->active_tag?GOLD:INK);
#else
   if(j==3)draw_folder_icon(pix,tx,0,tw,h,j==m->active_tag?GOLD:INK);
   else {char t[8];snprintf(t,sizeof t,"%d",j);textdraw(pix,tx,(h-25)/2,tw,t,j==m->active_tag?GOLD:INK,1,0);}
#endif
   tx+=tw+f->tag_gap;
  }
  break;}
 case IM_LAYOUT:layout_icon(pix,x+bar_px(6),(h-bar_px(17))/2,m->layout,GOLD);break;
 case IM_TIMER:{
  /* Center the stopwatch within its slot; a countdown (no title module)
   * follows it. */
  int stopwatch_d=f->large?20:16,timer_slot=bar_px(18);
  stopwatch_icon(pix,x+(timer_slot-stopwatch_d)/2,(h-(stopwatch_d+4))/2,stopwatch_d,
   timer_state==1&&mi==chosen_mon?GREEN:timer_state==2&&mi==chosen_mon?GOLD:MUTED);
  if(*f->countdown)textdraw(pix,x+timer_slot-2,ty,text_width(f->countdown,0)+8,f->countdown, /* 2.0: room for the last digit */
   timer_state==1&&timer_remaining<60?0xfffe8019UL:(unsigned long)f->timer_color,0,0); /* 2.0: last minute orange */
  break;}
 case IM_NOTES:draw_notes_icon(pix,x,0,w,h,GOLD);break;
 case IM_TITLE:{
  char fitted_title[NAME_LEN];
  fit_title(f->title,w,fitted_title,sizeof fitted_title);
  textdraw(pix,x,ty,w,fitted_title,timer_state==1&&mi==chosen_mon?GREEN:INK,0,0);
  break;}
 case IM_WEATHER:{
  /* A 19px weather glyph needs padding on both sides, not a 19px slot. */
  const int weather_slot=bar_px(25),wx=x,temperature_w=w-weather_slot-6;
  const char *temperature=f->temp;
  weather_icon_bar(pix,wx+bar_px(4),(h-24)/2,weather_code);
  textdraw(pix,wx+weather_slot,ty,temperature_w+6,temperature,BLUE,1,0);
  break;}
 case IM_CAFFEINE:caffeine_icon(pix,x,0,w,h,caffeine_state);break;
 case IM_NET:case IM_CPU:case IM_RAM:{
  int k=id==IM_NET?0:id==IM_CPU?1:2;
  meter_ring(pix,x,h,f->ring_d,k,mi==chosen_mon&&panel==11-k);
  break;}
 case IM_BATTERY:{
  unsigned long batc=battery_pct<0?MUTED:battery_charging?GREEN:battery_pct<=10?RED:battery_pct<=20?GOLD:INK;
  battery_icon(pix,x,(h-13)/2,battery_pct,battery_charging,batc);
  textdraw(pix,x+25+8-4,ty,w-25-8+6,f->battery,batc,0,0);
  break;}
 case IM_DATE:textdraw(pix,x-4,ty,w+6,f->date,MUTED,0,0);break;
 case ID_WDAY:textdraw(pix,x-4,ty,w+6,f->wday,MUTED,0,0);break;
 case ID_BATSEG:{ /* 1.2: 5 segments, green / gold / red, + percent */
  int lit=battery_pct<0?0:(battery_pct+19)/20,sh=f->large?13:10,sy=(h-sh)/2;
  unsigned long on=battery_charging?GREEN:battery_pct<=20?RED:battery_pct<=50?GOLD:GREEN;
  for(int k=0;k<5;k++)fill(pix,x+k*6,sy,4,sh,k<lit?on:0xff3c3836UL);
  textdraw(pix,x+5*4+4*2+6-4,ty,w-28,f->battery,battery_charging?GREEN:MUTED,0,0);
  break;}
 case ID_NUMS:{ /* 1.3: shown = gold, attention = red, others muted */
  int nx=x;char num[4];
  for(int j=1;j<=9;j++){m->tag_w[j]=0;if(!(m->work[j]||m->active_tag==j))continue;
   snprintf(num,sizeof num,"%d",j);int nw=text_width(num,0);
   textdraw(pix,nx-4,ty,nw+8,num,(m->urgent&(1<<j))?RED:m->active_tag==j?GOLD:MUTED,0,0);
   m->tag_x[j]=nx-bar_px(3);m->tag_w[j]=nw+bar_px(7);nx+=nw+bar_px(7);}
  break;}
 case ID_LIVE:live_draw(pix,x,f,ty);break;
 case ID_CLOCK:{ /* 1.3: weekday + time straight on the capsule */
  textdraw(pix,x-4,ty,text_width(f->wday,0)+6,f->wday,MUTED,0,0);
  textdraw(pix,x+text_width(f->wday,0)+bar_px(6)-4,ty,text_width(f->clock,0)+6,f->clock,INK,0,0);
  break;}
 case IM_TIME:textdraw(pix,x-4,ty,w+6,f->clock,INK,0,0);break;
 case IM_SEP:fill(pix,x+f->sep_gap,(h-f->sep_h)/2,1,f->sep_h,0xff504945UL);break;
 }
}
/* Lay out and paint one capsule at x (width w). title_w is the room the
 * flexible title gets. Click targets reach halfway into the gaps and out to
 * the capsule's rounded ends. */
static void paint_capsule(Pixmap pix,Monitor *m,int mi,const BarFrame *f,int c,
                          int x,int w,int title_w,int shift){
 int n=m->nlay[c],prev=-1,p=x+f->pad+shift,x0[ISLAND_CAP_ITEMS],x1[ISLAND_CAP_ITEMS],h=m->height; /* 1.1.1: full height, the row (f->h) may be lower */
 notchrect(pix,x,0,w,h,notch_radius(h),use_argb?PILL_GLASS:BG); /* 2.1: notch, no lit top edge */
 m->cap_x[c]=x;m->cap_w[c]=w;
 for(int i=0;i<n;i++){
  int id=m->lay[c][i],iw=id==IM_TITLE?title_w:item_width(m,f,id);
  x0[i]=x1[i]=0;
  if(prev>=0)p+=item_gap(f,prev,id);
  draw_item(pix,m,mi,f,id,p,iw);
  x0[i]=p;x1[i]=p+iw;p+=iw;prev=id;
 }
 for(int i=0;i<n;i++){
  int id=m->lay[c][i],lo,hi;
  m->item_x[c][i]=m->item_w[c][i]=0;
  if(id==IM_SEP)continue;
  lo=i==0?x:(x1[i-1]+x0[i])/2;
  hi=i==n-1?x+w:(x1[i]+x0[i+1]+1)/2;
  if(i>0&&m->lay[c][i-1]==IM_SEP)lo=x0[i-1]+f->sep_gap; /* up to the line */
  if(i<n-1&&m->lay[c][i+1]==IM_SEP)hi=x0[i+1]+f->sep_gap;
  m->item_x[c][i]=(short)lo;m->item_w[c][i]=(short)(hi-lo);
 }
}
static void render_corner(Monitor *m);static void mini_size(Monitor *m,int *w,int *h);static double pk_progress(Monitor *m,unsigned long now); /* 2.1 */
static void render_bars_only(int only){
 BarFrame f;
 if(!conf_ready)island_conf_read();
 memset(&f,0,sizeof f);
 date_text(f.date,sizeof f.date,f.clock,sizeof f.clock);
 /* 1.1.4: "Pá" from "Pá 04.12." for the capsule at rest */
 {size_t k=strcspn(f.date," ");if(k>=sizeof f.wday)k=sizeof f.wday-1;memcpy(f.wday,f.date,k);f.wday[k]=0;}
 for(int i=0;i<nmon;i++){
  if(only>=0&&i!=only)continue;
  Monitor *m=&mon[i];if(!m->bar||m->full)continue;
  Pixmap pix=XCreatePixmap(dpy,m->bar,(unsigned)m->w,(unsigned)m->height,(unsigned)depth);
#ifdef HAVE_XFT
  draw_scale=panel_large(m->height);bar_drawing=1;
  xdraw=XftDrawCreate(dpy,pix,visual,cmap);
#endif
  fill(pix,0,0,m->w,m->height,CLEAR);
  int h=m->height,large=panel_large(h);
  f.h=h;f.large=large;f.pad=large?16:13;f.tag_gap=large?24:19;f.tag_min=large?25:20;
  f.sep_gap=large?16:13;f.sep_h=large?24:19;f.ring_d=large?18:15;f.ring_gap=large?11:9;
  /* Leave a full buffer between window title and the weather pictogram. */
  f.weather_gap=large?22:17;f.caffeine_gap=bar_px(5);
  int outer_gap=large?24:19;
  snprintf(f.battery,sizeof f.battery,battery_pct<0?"--%%":"%d%%",battery_pct);
  snprintf(f.temp,sizeof f.temp,"%s",*weather_temp?weather_temp:"--");
  /* A running timer takes over the title on the chosen monitor; without a
   * title module its countdown sits next to the stopwatch instead. */
  bar_layout(m,i,m->lay,m->nlay);
  int has_title=0;
  for(int k=0;k<m->nlay[1];k++)if(m->lay[1][k]==IM_TITLE)has_title=1;
  f.countdown[0]=0;f.timer_color=timer_state==2?GOLD:GREEN;
  if(i==chosen_mon&&timer_state>0){
   const char *label=timer_mode==1?"Projekt":timer_mode==2?"Poradenství":"Vlastní";
   snprintf(f.title,sizeof f.title,"%s %s%02d:%02d",label,timer_state==2?"Pozast. ":"",
    timer_remaining/60,timer_remaining%60);
   if(!has_title)snprintf(f.countdown,sizeof f.countdown,"%02d:%02d",timer_remaining/60,timer_remaining%60);
  }
  else safe_copy(f.title,sizeof f.title,*m->title?m->title:"i3");
  f.live[0]=0;if(live_on(i))live_fit(f.live,sizeof f.live,live_text,bar_px(330)); /* 2.0 */
  /* Bar-row widths of all three capsules (0 = hidden). */
  int base[ISLAND_CAPS];
  for(int c=0;c<ISLAND_CAPS;c++){
   int prev=-1,w=0;
   for(int k=0;k<m->nlay[c];k++){int id=m->lay[c][k];
    if(prev>=0)w+=item_gap(&f,prev,id);
    if(id!=IM_TITLE)w+=item_width(m,&f,id);
    prev=id;}
   base[c]=m->nlay[c]?2*f.pad+w:0;
   m->cap_x[c]=m->cap_w[c]=0;
  }
  int left_x=4,leftw=base[0];
  int rightw=base[2],rightx=m->w-rightw-4;
  if(rightw&&rightx<leftw+50)rightx=leftw+50;
  if(leftw)paint_capsule(pix,m,i,&f,0,left_x,leftw,0,0);
  if(rightw)paint_capsule(pix,m,i,&f,2,rightx,rightw,0,0);
  if(m->nlay[1]){
   /* The center stays screen-centred inside the corridor between the side
    * capsules; only the title gives way when space runs out. */
   int left_limit=leftw?left_x+leftw+outer_gap:4,right_limit=rightw?rightx-outer_gap:m->w-4;
   int fixed=base[1],cw,cx,title_w=0;
   if(has_title){
    /* Same model as before: everything but the title is "fixed" (passed as
     * one slot), the title shrinks first, the pill stays centred. */
    IslandCenterGeometry cg=island_center_geometry_sized(m->w,left_limit,right_limit,
     text_width(f.title,0),0,f.pad,0,fixed-2*f.pad-6,0,0,bar_px(18));
    cw=cg.width;cx=cg.x;title_w=cg.title_width;
   }else{
    int available=right_limit-left_limit;
    cw=fixed<available?fixed:available;cx=(m->w-cw)/2;
    if(cx<left_limit)cx=left_limit;
    if(cx+cw>right_limit)cx=right_limit-cw;
   }
   /* 1.1: glide to a new width in MORPH_MS (ease-out); the content is
    * clipped to the capsule meanwhile. An open panel keeps it still. */
   int shift=0,gliding=0,target=cw;
   if(m->pk_dir&&panel&&i==chosen_mon)m->pk_dir=0; /* 2.1: a panel takes over */
   if(!m->pk_dir&&conf.single&&conf.anim&&!(panel&&i==chosen_mon)&&m->mw_to>0&&cw>0){
    unsigned long now=now_ms();
    if(cw!=m->mw_to){m->mw_from=m->mw_cur>0?m->mw_cur:cw;m->mw_to=cw;m->mw_t0=now;
     if(morph_until<now+MORPH_MS)morph_until=now+MORPH_MS;}
    if(now-m->mw_t0<MORPH_MS){
     double t=(double)(now-m->mw_t0)/MORPH_MS,e=1-(1-t)*(1-t)*(1-t);
     int g=m->mw_from+(int)((cw-m->mw_from)*e+0.5);
     if(g<1)g=1;
     if(has_title){title_w-=cw-g;if(title_w<0)title_w=0;}else shift=(g-cw)/2;
     cx+=(cw-g)/2;cw=g;gliding=1;}
   }else m->mw_to=cw;
   /* 2.1: coming out of the mini-notch (or going back): the centre grows
    * from the notch's width and the whole bar slides down from the top. */
   if(m->pk_dir&&target>0){
    double p=pk_progress(m,now_ms());int nw,nh;mini_size(m,&nw,&nh);
    int g=nw+(int)((target-nw)*p+0.5);if(g<1)g=1;
    if(has_title){title_w-=target-g;if(title_w<0)title_w=0;}else shift=(g-target)/2;
    cx+=(target-g)/2;cw=g;gliding=1;m->mw_to=target;
    m->slide=-(int)((1-p)*(h-nh)+0.5);
   }else m->slide=0;
   m->mw_cur=cw;
   if(cw>0)paint_capsule(pix,m,i,&f,1,cx,cw,title_w,shift);
   if(gliding){fill(pix,0,0,cx,h,CLEAR);fill(pix,cx+cw,0,m->w-cx-cw,h,CLEAR);}
  }
  XCopyArea(dpy,pix,m->bar,gc,0,0,(unsigned)m->w,(unsigned)h,0,0);
  if(m->slide!=m->slid){XMoveWindow(dpy,m->bar,m->x,m->y+m->slide);m->slid=m->slide;} /* 2.1 */
  if(preview_mode&&!reserve_mode)XRaiseWindow(dpy,m->bar);
  bar_input_shape(m);
#ifdef HAVE_XFT
  if(xdraw){XftDrawDestroy(xdraw);xdraw=NULL;}
  bar_drawing=0;
#endif
  XFreePixmap(dpy,pix);
 }
 for(int i=0;i<nmon;i++)if(only<0||i==only)render_corner(&mon[i]);
 XFlush(dpy);
}
static void render_bars(void){render_bars_only(-1);}
/* ---- 1.10: corner clock, 2.1: mini-notch -----------------------------------
 * While the island is auto-hidden, a small notch stays in the middle of the
 * top edge, over the windows (fullscreen too), not taking a row: the time
 * and the battery, always; a running timer is a progress bar along its top
 * edge. It goes away
 * while the island itself is out; the island grows out of it. */
/* 2.1: the battery % in the notch – a small font, digits as tall as the
 * gauge's segments, bottom-aligned with them. */
static int tiny_width(const char *s,int large){
#ifdef HAVE_XFT
 XftFont *f=xft_tiny[large?1:0];
 if(f){XGlyphInfo e;XftTextExtentsUtf8(dpy,f,(const FcChar8*)s,(int)strlen(s),&e);return e.xOff;}
#endif
 return text_width(s,0);}
static void tiny_draw(Drawable d,int x,int bottom,int ty,const char *s,unsigned long col,int large){
#ifdef HAVE_XFT
 XftFont *f=xft_tiny[large?1:0];
 if(f&&xdraw){XftColor xc;XRenderColor rc={(unsigned short)(((col>>16)&255)*257),(unsigned short)(((col>>8)&255)*257),(unsigned short)((col&255)*257),65535};
  if(XftColorAllocValue(dpy,visual,cmap,&rc,&xc)){
   XftDrawStringUtf8(xdraw,&xc,f,x,bottom,(const FcChar8*)s,(int)strlen(s));XftColorFree(dpy,visual,cmap,&xc);}
  return;}
#endif
 (void)bottom;textdraw(d,x-4,ty,text_width(s,0)+8,s,col,0,0);}
typedef struct{char t[16],bat[16];int w,h,pad,bw,ww,timer;}MiniNotch;
static void mini_layout(Monitor *m,MiniNotch *n){
 char d[32];int mi=(int)(m-mon),large=panel_large(m->height);
 memset(n,0,sizeof *n);date_text(d,sizeof d,n->t,sizeof n->t);
 n->h=m->height-6;n->pad=large?13:10;
 if(mi==chosen_mon&&timer_state==1&&island_conf_has(&conf,IM_TIMER)){ /* 2.1: only while it runs */
  n->timer=timer_total>0;}
 if(battery_pct>=0){ /* 2.1: the battery is always there (notebook) */
  snprintf(n->bat,sizeof n->bat,"%d%%",battery_pct); /* 2.1: segments + exact % */
  n->bw=5*4+4*2+5+tiny_width(n->bat,large);}
 if(strcmp(weather_temp,"--")&&strcmp(weather_temp,"?")) /* 2.1: weather left of the time */
  n->ww=bar_px(25)+text_width(weather_temp,0);
 n->w=2*n->pad+text_width(n->t,0)+(n->bw?n->bw+14:0)+(n->ww?n->ww+14:0); /* the bar does not change it */
}
/* Notch size with the bar's fonts (render_bars has them selected). */
static void mini_size(Monitor *m,int *w,int *h){MiniNotch n;mini_layout(m,&n);*w=n.w;*h=n.h;}
/* ---- 2.1: the mini-notch pops out on timer events -------------------------
 * Start / resume (play), pause, end of a phase or of the timer: the notch
 * widens for ~2 s with an icon and a label right of the time, then shrinks
 * back. Only while the island is hidden (out, it shows the timer itself). */
enum{POP_NONE,POP_PLAY,POP_PAUSE,POP_PHASE,POP_DONE};
#define POP_IN_MS 150
#define POP_HOLD_MS 1800
#define POP_OUT_MS 150
static int pop_mon=-1,pop_kind,pop_from_w;static unsigned long pop_col,pop_t0;static char pop_text[24];
static int pop_icon_w(int large){return large?13:10;}
static int pop_width(Monitor *m,MiniNotch *n){(void)m;return n->w+pop_icon_w(panel_large(m->height))+6+text_width(pop_text,0)+14;}
/* Current width; *popped = draw the popped layout (growing / holding). */
static int pop_now(Monitor *m,MiniNotch *n,unsigned long now,int *popped){
 unsigned long t=now-pop_t0;int ex=pop_width(m,n);double e;*popped=1;
 if(t<POP_IN_MS){e=(double)t/POP_IN_MS;e=1-(1-e)*(1-e)*(1-e);return pop_from_w+(int)((ex-pop_from_w)*e+0.5);}
 if(t<POP_IN_MS+POP_HOLD_MS)return ex;
 *popped=0;t-=POP_IN_MS+POP_HOLD_MS;if(t>=POP_OUT_MS)return n->w;
 e=(double)t/POP_OUT_MS;return ex+(int)((n->w-ex)*e*e+0.5);
}
static void render_corner(Monitor *m);
static void pop_start(int kind,unsigned long col,const char *text){
 if(chosen_mon<0||chosen_mon>=nmon||!island_conf_has(&conf,IM_TIMER))return;
 Monitor *m=&mon[chosen_mon];if(!m->clk)return;
 pop_from_w=m->clk_w;pop_mon=chosen_mon;pop_kind=kind;pop_col=col;
 snprintf(pop_text,sizeof pop_text,"%s",text);pop_t0=now_ms();render_corner(m);XFlush(dpy);
}
/* Called on every T| line: which event was it? */
static void pop_timer_event(int pst,int psec,int pmode,int pphase){
 int st=timer_state,sec=timer_remaining,work=timer_mode==1||timer_mode==2,brk=work&&timer_phase%2;
 unsigned long run=brk?BLUE:GREEN;char t[24];snprintf(t,sizeof t,"%02d:%02d",sec/60,sec%60);
 if(work&&pmode==timer_mode&&pphase!=timer_phase)pop_start(POP_PHASE,run,brk?"Přestávka":"Práce");
 else if(pst==1&&st!=1&&sec<=0)pop_start(POP_DONE,GREEN,"Hotovo");
 else if(pst==1&&st==2)pop_start(POP_PAUSE,GOLD,t);
 else if(st==1&&(pst!=1||sec>psec+2))pop_start(POP_PLAY,run,t); /* start, resume, restart */
}
/* The icon: play triangle, pause bars, a check for an end. */
static void pop_icon(Drawable d,int x,int h,int large,int kind,unsigned long col){
 int s=pop_icon_w(large),y=(h-s)/2;color(col);
 if(kind==POP_PLAY){XPoint pt[3]={{(short)x,(short)y},{(short)x,(short)(y+s)},{(short)(x+s-1),(short)(y+s/2)}};XFillPolygon(dpy,d,gc,pt,3,Convex,CoordModeOrigin);}
 else if(kind==POP_PAUSE){int bw=s/3<2?2:s/3;XFillRectangle(dpy,d,gc,x,y,(unsigned)bw,(unsigned)s);XFillRectangle(dpy,d,gc,x+s-bw,y,(unsigned)bw,(unsigned)s);}
 else{XPoint pt[3]={{(short)x,(short)(y+s/2)},{(short)(x+s/3),(short)(y+s-1)},{(short)(x+s),(short)(y+1)}};
  XSetLineAttributes(dpy,gc,2,LineSolid,CapRound,JoinRound);XDrawLines(dpy,d,gc,pt,3,CoordModeOrigin);XSetLineAttributes(dpy,gc,1,LineSolid,CapButt,JoinMiter);}
}
static void render_corner(Monitor *m){
 int want=overlay_bar&&!m->peek&&m->bar;
 if(!want){if(m->clk){XDestroyWindow(dpy,m->clk);m->clk=0;}
  if(pop_mon==(int)(m-mon))pop_mon=-1; /* the island is out: it shows the timer */
  return;}
 int large=panel_large(m->height);
#ifdef HAVE_XFT
 draw_scale=large;bar_drawing=1;
#endif
 MiniNotch n;mini_layout(m,&n);
 int popped=0,cw=n.w;
 if(pop_mon==(int)(m-mon))cw=pop_now(m,&n,now_ms(),&popped); /* 2.1: popped out */
 int ch=n.h,cx=m->x+(m->w-cw)/2,cy=m->y,pad=n.pad;
 if(!m->clk){m->clk=create_window(cx,cy,cw,ch,0);XStoreName(dpy,m->clk,"i3-island clock");m->clk_x=cx;m->clk_w=cw;m->clk_h=ch;}
 else if(m->clk_x!=cx||m->clk_w!=cw||m->clk_h!=ch){XMoveResizeWindow(dpy,m->clk,cx,cy,(unsigned)cw,(unsigned)ch);m->clk_x=cx;m->clk_w=cw;m->clk_h=ch;}
 Pixmap pix=XCreatePixmap(dpy,m->clk,(unsigned)cw,(unsigned)ch,(unsigned)depth);
 fill(pix,0,0,cw,ch,CLEAR);
 notchrect(pix,0,0,cw,ch,notch_radius(ch),use_argb?PILL_GLASS:BG);
 int ty=(ch-23)/2,x=pad;
 /* growing: the popped layout, centred and clipped; shrinking: the plain one */
 x+=popped?(cw-pop_width(m,&n))/2:(cw-n.w)/2;
#ifdef HAVE_XFT
 XftDraw *keep=xdraw;xdraw=XftDrawCreate(dpy,pix,visual,cmap);
 if(active_xft(0))ty=(ch-active_xft(0)->height)/2-1;
#endif
 if(n.timer){
  /* a running timer: a bar along the top edge that grows to the full width
   * at the end. green = work / countdown, blue = break, orange = last minute */
  int brk=(timer_mode==1||timer_mode==2)&&timer_phase%2,el=timer_total-timer_remaining;
  int done=(int)((long)cw*(el<0?0:el)/timer_total);
  unsigned long col=timer_remaining<60?0xfffe8019UL:brk?BLUE:GREEN;
  fill(pix,0,0,cw,3,0xff3c3836UL);
  if(done>0)fill(pix,0,0,done<cw?done:cw,3,col);}
 if(n.ww){ /* 2.1: weather, as in the capsule: glyph + temperature */
  weather_icon_bar(pix,x+bar_px(4),(ch-24)/2,weather_code);
  textdraw(pix,x+bar_px(25)-4,ty,text_width(weather_temp,0)+8,weather_temp,BLUE,0,0);
  x+=n.ww+7;fill(pix,x,ch/2-5,1,10,0xff504945UL);x+=7;}
 textdraw(pix,x-4,ty,text_width(n.t,0)+8,n.t,INK,0,0);
 x+=text_width(n.t,0);
 if(popped){ /* the event, right of the time */
  x+=7;fill(pix,x,ch/2-5,1,10,0xff504945UL);x+=7;
  pop_icon(pix,x,ch,large,pop_kind,pop_col);x+=pop_icon_w(large)+6;
  textdraw(pix,x-4,ty,text_width(pop_text,0)+8,pop_text,pop_col,0,0);
  x+=text_width(pop_text,0);}
 if(n.bw){
  /* the same gauge as the capsule's: green / gold (<= 50 %) / red (<= 20 %),
   * green while charging; one segment per 20 % */
  int lit=(battery_pct+19)/20,sh=large?13:10,sy=(ch-sh)/2;
  unsigned long on=battery_charging?GREEN:battery_pct<=20?RED:battery_pct<=50?GOLD:GREEN;
  x+=7;fill(pix,x,ch/2-5,1,10,0xff504945UL);x+=7;
  for(int k=0;k<5;k++)fill(pix,x+k*6,sy,4,sh,k<lit?on:0xff504945UL);
  /* the exact percentage, small and in the gauge's colour */
  tiny_draw(pix,x+5*4+4*2+5,sy+sh,ty,n.bat,on,large);}
#ifdef HAVE_XFT
 if(xdraw)XftDrawDestroy(xdraw);
 xdraw=keep;bar_drawing=0;
#endif
 XCopyArea(dpy,pix,m->clk,gc,0,0,(unsigned)cw,(unsigned)ch,0,0);
 XFreePixmap(dpy,pix);
}
static int popup_w(Monitor *m){if(panel==12)return panel_large(m->height)?820:700;return panel_large(m->height)?510:440;}
static int l_height(void);
static void l_resize(void);
static int popup_h(int p){return p==1?408:p==2?242:p==3?315:p==4?350:p==5?218:p==6?445:p==7?415:p==8?115:p==9?392:p==10?342+cpu_rows()*28:p==11?332:p==12?l_height():160;}
static void l_render(Pixmap pix,int w);
static void render_popup(void){if(!panel||chosen_mon<0||chosen_mon>=nmon)return;Monitor *m=&mon[chosen_mon];if(!m->pop)return;int w=popup_w(m),h=popup_h(panel);Pixmap pix=XCreatePixmap(dpy,m->pop,(unsigned)w,(unsigned)h,(unsigned)depth);
#ifdef HAVE_XFT
 draw_scale=panel_large(m->height);bar_drawing=0;xdraw=XftDrawCreate(dpy,pix,visual,cmap);
#endif
 fill(pix,0,0,w,h,CLEAR);roundrect(pix,0,0,w,h,15,use_argb?POPUP_GLASS:BG);
 if(panel==1){int y,mo;month_of(month_delta,&y,&mo);static const char *months[]={"leden","únor","březen","duben","květen","červen","červenec","srpen","září","říjen","listopad","prosinec"};char s[128];
 draw_button(pix,18,18,40,32,"<",GOLD);draw_button(pix,w-58,18,40,32,">",GOLD);snprintf(s,sizeof s,"%s %d",months[mo-1],y);textdraw(pix,74,24,w-148,s,INK,1,1);
 fill(pix,18,60,w-36,1,0xff504945UL);static const char *days[]={"Po","Út","St","Čt","Pá","So","Ne"};int cell=(w-36)/7;
 for(int i=0;i<7;i++)textdraw(pix,18+i*cell,70,cell,days[i],MUTED,1,0);
 int shift=weekday(y,mo,1);time_t now=time(NULL);struct tm td;localtime_r(&now,&td);
 for(int d=1;d<=nb_days(y,mo);d++){int ind=shift+d-1,col=ind%7,row=ind/7;int px=18+col*cell,py=100+row*38;char nr[16];snprintf(nr,sizeof nr,"%d",d);
 if(d==selected_day)roundrect(pix,px+cell/2-17,py,34,30,5,0xff504521UL);
 unsigned long ink=d==selected_day?GOLD:(y==td.tm_year+1900&&mo==td.tm_mon+1&&d==td.tm_mday?GREEN:INK);
 textdraw(pix,px,py+4,cell,nr,ink,1,0);
 if((marker_state==2||marker_state==4)&&(marker_bits&(1U<<(d-1))))fill(pix,px+cell/2-2,py+30,4,4,GOLD);
 }
 char footer[110];if(marker_state==1)snprintf(footer,sizeof footer,"Načítám obsazenost...");else if(marker_state==3)snprintf(footer,sizeof footer,"Obsazenost se nepodařilo načíst");else if(marker_state==4)snprintf(footer,sizeof footer,"Tečky: starší údaje");else snprintf(footer,sizeof footer,"Zlatá tečka = schůzka");
 textdraw(pix,18,329,w-36,footer,marker_state==3?RED:MUTED,1,0);
 draw_button(pix,18,360,w-36,34,selected_day?"Program vybraného dne >":"Vyber datum",selected_day?GOLD:MUTED);
 }else if(panel==12){l_render(pix,w);
 }else if(panel==2){
 textdraw(pix,20,15,w-40,"Počasí – třídenní předpověď",INK,0,1);
 fill(pix,18,55,w-36,1,0xff504945UL);
 int gap=7,col=(w-36-2*gap)/3;
 for(int j=0;j<3;j++){
  int x=18+j*(col+gap);char label[36],temps[64],rain[48];
  roundrect(pix,x,67,col,111,6,BG2);
  if(!forecast[j].valid){
   textdraw(pix,x+4,105,col-8,"Bez údajů",MUTED,1,0);
   continue;
  }
  forecast_day_label(forecast[j].date,label,sizeof label);
  textdraw(pix,x+3,75,col-6,label,INK,1,0);
  weather_icon(pix,x+(col-15)/2,101,forecast[j].code);
  snprintf(temps,sizeof temps,"%d° / %d°",forecast[j].high,forecast[j].low);
  textdraw(pix,x+3,130,col-6,temps,GOLD,1,0);
  snprintf(rain,sizeof rain,"Déšť %d %%",forecast[j].rain);
  textdraw(pix,x+3,153,col-6,rain,BLUE,1,0);
 }
 if(weather_stale)textdraw(pix,18,181,w-36,"Poslední uložená předpověď",MUTED,1,0);
 draw_button(pix,18,197,w-36,34,"Zavřít",GOLD);
 }else if(panel==3){
  textdraw(pix,18,16,w-36,"Pracovní časovače",INK,0,1);
  draw_button(pix,18,57,w-36,42,"Projekt",GOLD);
  draw_button(pix,18,108,w-36,42,"Poradenská práce",GOLD);
  draw_button(pix,18,159,w-36,42,"Vlastní časovač",BLUE);
  draw_button(pix,18,214,w-36,39,"Export CSV – denní i celkový",INK);
  char b[70];snprintf(b,sizeof b,"Zvuk dokončení: %s",sound_on?"zapnut":"vypnut");
  draw_button(pix,18,267,w-36,34,b,sound_on?GREEN:MUTED);
 }else if(panel==4){
  char heading[110],t[40],summary[130],totaltext[130];
  const char *label=timer_mode==1?"Projekt":timer_mode==2?"Poradenská práce":"Vlastní časovač";
  char step[60];
  int bw3=(w-54)/3;
  if(timer_mode==3)snprintf(step,sizeof step,"Odpočet");
  else if(timer_phase%2)snprintf(step,sizeof step,"Pauza %d min",timer_total/60);
  else snprintf(step,sizeof step,"Práce %d min",timer_total/60);
  snprintf(heading,sizeof heading,"%s – %s",label,step);
  textdraw(pix,18,16,w-36,heading,INK,1,1);
  snprintf(t,sizeof t,"%02d:%02d",timer_remaining/60,timer_remaining%60);
  textdraw(pix,18,56,w-36,t,timer_state==1?GREEN:GOLD,1,1);
  int barw=w-40;roundrect(pix,20,108,barw,6,3,0xff504945UL);
  if(timer_total>0){int used=barw*(timer_total-timer_remaining)/timer_total;
   if(used>0)roundrect(pix,20,108,used,6,3,timer_mode<3&&timer_phase%2?GOLD:GREEN);}
  if(timer_mode<3){
   snprintf(summary,sizeof summary,"Dnes: práce %llu:%02llu  pauzy %llu:%02llu",
     timer_today_work/3600,(timer_today_work/60)%60,timer_today_break/3600,(timer_today_break/60)%60);
   snprintf(totaltext,sizeof totaltext,"Celkem: práce %llu:%02llu  pauzy %llu:%02llu",
     timer_all_work/3600,(timer_all_work/60)%60,timer_all_break/3600,(timer_all_break/60)%60);
   textdraw(pix,18,128,w-36,summary,MUTED,1,0);
   textdraw(pix,18,155,w-36,totaltext,MUTED,1,0);
  }else textdraw(pix,18,138,w-36,"Mimo evidenci pracovní doby",MUTED,1,0);
  draw_button(pix,18,190,bw3,44,timer_state==1?"Pozastavit":"Pokračovat",GOLD);
  draw_button(pix,27+bw3,190,bw3,44,timer_mode==3?"Zastavit":"Režimy",timer_mode==3?RED:BLUE);
  draw_button(pix,36+2*bw3,190,bw3,44,"Restart",BLUE);
  draw_button(pix,18,248,w-36,37,timer_mode==3?"Zpět na režimy":"Export CSV",INK);
  draw_button(pix,18,299,w-36,35,"Zavřít",MUTED);
 }else if(panel==5){textdraw(pix,18,24,w-36,"Vlastní délka (1–720 minut)",INK,0,0);char s[75];snprintf(s,sizeof s,"Minuty: %s_",input_minutes);draw_button(pix,18,75,w-36,50,s,GOLD);textdraw(pix,18,151,w-36,"Enter = spustit  |  Esc = zpět",MUTED,1,0);
 }else if(panel==6){char s[180];snprintf(s,sizeof s,"Program dne %s",*google_date?google_date:"");textdraw(pix,18,19,w-156,s,INK,0,1);draw_button(pix,w-114,19,36,31,"R",BLUE);draw_button(pix,w-70,19,51,31,"Vol",GOLD);fill(pix,18,62,w-36,1,0xff504945UL);
 if(google_status==1)textdraw(pix,18,90,w-36,"Načítám Google Kalendář...",MUTED,1,0);
 else if(google_status==3){textdraw(pix,18,90,w-36,"Google účet není připojen",MUTED,1,0);draw_button(pix,38,144,w-76,38,"Připojit Google účet",GOLD);}
 else if(google_status==4)textdraw(pix,18,99,w-36,google_error,RED,1,0);
 else if(!nev)textdraw(pix,18,90,w-36,"Žádné schůzky pro tento den",MUTED,1,0);
 else{int visible=nev-scroll;if(visible>5)visible=5;for(int i=0;i<visible;i++){int k=i+scroll,y=78+i*55;fill(pix,18,y+1,3,44,parse_color(ev[k].color,BLUE));snprintf(s,sizeof s,"%s%s%s",ev[k].start,ev[k].end[0]?"–":"",ev[k].end);textdraw(pix,28,y,w-60,s,MUTED,0,0);textdraw(pix,28,y+22,w-60,ev[k].title,INK,0,0);if(ev[k].location[0])textdraw(pix,28,y+42,w-60,ev[k].location,MUTED,0,0);}if(nev>5){snprintf(s,sizeof s,"%d–%d z %d – posouvej kolečkem",scroll+1,scroll+visible,nev);textdraw(pix,18,366,w-36,s,MUTED,1,0);}}
 if(google_status==5)textdraw(pix,18,367,w-36,"Starší údaje – offline",GOLD,1,0);
 draw_button(pix,18,406,w-36,34,"< Zpět na kalendář",GOLD);
 }else if(panel==7){textdraw(pix,18,18,w-36,"Výběr Google kalendářů",INK,0,1);fill(pix,18,63,w-36,1,0xff504945UL);
 if(google_status==1)textdraw(pix,18,98,w-36,"Načítám kalendáře...",MUTED,1,0);
 else if(google_status==3){textdraw(pix,18,94,w-36,"Google účet není připojen",MUTED,1,0);draw_button(pix,38,144,w-76,38,"Připojit Google účet",GOLD);}
 else if(google_status==4)textdraw(pix,18,100,w-36,google_error,RED,1,0);
 else{int show=ncals-scroll;if(show>6)show=6;for(int i=0;i<show;i++){int k=i+scroll,y=79+i*43;roundrect(pix,18,y,w-36,37,6,BG2);char s[190];snprintf(s,sizeof s,"%s  %s",cals[k].checked?"[x]":"[ ]",cals[k].name);textdraw(pix,26,y+7,w-52,s,cals[k].checked?INK:MUTED,0,0);fill(pix,21,y+6,3,22,parse_color(cals[k].color,BLUE));}if(ncals>6)textdraw(pix,18,347,w-36,"Další kalendáře: kolečko",MUTED,1,0);}
 draw_button(pix,18,375,w-36,34,"Uložit a zpět",GOLD);
 }else if(panel==8){textdraw(pix,18,18,w-36,notice,INK,1,0);draw_button(pix,18,69,w-36,32,"Zavřít",MUTED);}
 else if(panel==9)render_ram_panel(pix,w);
 else if(panel==10)render_cpu_panel(pix,w);
 else if(panel==11)render_net_panel(pix,w);
 XCopyArea(dpy,pix,m->pop,gc,0,0,(unsigned)w,(unsigned)h,0,0);
#ifdef HAVE_XFT
 if(xdraw){XftDrawDestroy(xdraw);xdraw=NULL;}
#endif
 XFreePixmap(dpy,pix);XFlush(dpy);
}
/* Which capsule a panel opens under: the one holding its module, else the
 * center (e.g. notices, or a module that island.conf hides). */
static int panel_cap(int p){
 if(conf.single)return 1; /* 1.1: every panel hangs under the one capsule */
 int mod=(p==1||p==6||p==7)?IM_DATE:p==2?IM_WEATHER:(p>=3&&p<=5)?IM_TIMER:
         p==9?IM_RAM:p==10?IM_CPU:p==11?IM_NET:-1;
 int c=mod<0?-1:island_conf_cap_of(&conf,mod);
 if(c<0&&mod==IM_DATE)c=island_conf_cap_of(&conf,IM_TIME);
 if(c<0&&mod==IM_DATE)c=island_conf_cap_of(&conf,IM_BATTERY);
 return c<0?1:c;
}
/* The helper scans /proc for top programs only while that panel is open. */
static void meter_switch(int from,int to){
 if(from==9&&to!=9)helper_command("C|RAM|CLOSE");
 if(from==10&&to!=10)helper_command("C|CPU|CLOSE");
 if(to==9&&from!=9){ram_top_count=-1;helper_command("C|RAM|OPEN");}
 if(to==10&&from!=10){cpu_top_count=-1;helper_command("C|CPU|OPEN");}
}
/* 1.10.2: the typing panels (5 timer minutes, 12 launcher) need the
 * keyboard. The popup was just mapped: grabbing before the server has it
 * on screen fails (GrabNotViewable), and the text then went nowhere until
 * the pointer touched the popup. Sync, grab, and retry every 25 ms for
 * up to 2 s until the grab holds. */
static unsigned long kb_until=0;
static void kb_grab(void){
 Monitor *m=(chosen_mon>=0&&chosen_mon<nmon)?&mon[chosen_mon]:NULL;
 if(!(panel==5||panel==12)||!m||!m->pop){kb_until=0;return;}
 XSync(dpy,False);
 XWindowAttributes wa;
 if(!XGetWindowAttributes(dpy,m->pop,&wa)||wa.map_state!=IsViewable)return;
 XSetInputFocus(dpy,m->pop,RevertToPointerRoot,CurrentTime);
 if(XGrabKeyboard(dpy,m->pop,True,GrabModeAsync,GrabModeAsync,CurrentTime)==GrabSuccess)kb_until=0;
}
static void close_panel(void){kb_until=0;meter_switch(panel,0);if(panel==12)helper_command("C|L|CLOSE");if(panel==5||panel==12)XUngrabKeyboard(dpy,CurrentTime);for(int i=0;i<nmon;i++)if(mon[i].pop){XDestroyWindow(dpy,mon[i].pop);mon[i].pop=0;}panel=0;scroll=0;if(conf.single)render_bars(); /* 1.1: fold the capsule */}
static void open_panel(int p){if(nmon<1)return;meter_switch(panel,p);if(panel==12&&p!=12)helper_command("C|L|CLOSE");if(panel==5||panel==12)XUngrabKeyboard(dpy,CurrentTime);for(int i=0;i<nmon;i++)if(mon[i].pop){XDestroyWindow(dpy,mon[i].pop);mon[i].pop=0;}
 panel=p;scroll=0;Monitor *m=&mon[chosen_mon];int w=popup_w(m),h=popup_h(p);
 /* 1.0.25: a panel hangs under the capsule of its module (island.conf):
  * left-aligned under the left one, right-aligned under the right one. */
 int c=panel_cap(p),px=m->x+(m->w-w)/2;
 if(c==0&&m->cap_w[0])px=m->x+m->cap_x[0];
 else if(c==2&&m->cap_w[2])px=m->x+m->cap_x[2]+m->cap_w[2]-w;
 if(px<m->x)px=m->x;
 if(px+w>m->x+m->w)px=m->x+m->w-w;
 m->pop=create_window(px,m->y+m->height,w,h,0);XRaiseWindow(dpy,m->pop);
 if(p==5)input_minutes[0]=0;
 if(p==5||p==12){kb_until=now_ms()+2000;kb_grab();} /* 1.10.2: until it holds */if(conf.single&&p!=8)render_bars();render_popup();}
static void start_calendar(void){time_t t=time(NULL);struct tm tm;localtime_r(&t,&tm);month_delta=0;selected_day=tm.tm_mday;google_month_request();open_panel(1);}
static void open_day(void){if(selected_day<1)return;choose_day(selected_day);nev=0;google_status=1;char cmd[80];snprintf(cmd,sizeof cmd,"C|GCAL|DAY|%s",google_date);helper_command(cmd);open_panel(6);}
static void open_choices(void){google_status=1;helper_command("C|GCAL|LIST");open_panel(7);}
static void save_choices(void){uint64_t bits=0;for(int i=0;i<ncals&&i<40;i++)if(cals[i].checked)bits|=1ULL<<i;char b[100];snprintf(b,sizeof b,"C|GCAL|SAVE|%llx",(unsigned long long)bits);helper_command(b);save_pending=1;google_status=1;marker_state=0;marker_month[0]=0;render_popup();}
static void timer_click(int minutes){char b[80];snprintf(b,sizeof b,"C|CUSTOM|%d",minutes);helper_command(b);timer_mode=3;timer_state=1;timer_remaining=minutes*60;timer_total=timer_remaining;open_panel(4);}
static void timer_select(int mode){char b[80];snprintf(b,sizeof b,"C|MODE|%d",mode);helper_command(b);timer_mode=mode;timer_state=1;timer_phase=0;timer_remaining=50*60;timer_total=timer_remaining;open_panel(4);}
/* ---- Spouštěč (1.0.26, Alt+Space) ----
 * Popup 12 under the center capsule: search field + eight rows. The UI only
 * draws and sends the query; i3-helper searches (island-launcher.h) and
 * starts programs. Windows (i3 IPC) and island actions are handled here. */
#define L_ROWS 7
#define L_FIELD_Y 14
#define L_FIELD_H 46
#define L_CHIP_Y 68
#define L_CHIP_H 26
#define L_ROW_Y 104
#define L_ROW_H 52
#define L_FOOT 38
typedef struct {char kind,glyph[8],key[304],name[364],detail[364];} LRow;
static LRow l_rows[IL_MAX_RESULTS],l_next[IL_MAX_RESULTS];
static int l_n=0,l_next_n=0,l_total=0,l_next_total=0,l_sel=0,l_top=0,l_mode=IL_MODE_ALL;
static int l_seq=0,l_shown=-1,l_tag=0;
static char l_query[IL_QUERY_MAX]="",l_note[160]="",l_next_note[160]="",l_armed[304]="";
static unsigned long l_armed_until=0;
#ifdef HAVE_XFT
static XftFont *l_icon_font[2]={NULL,NULL};static int l_icon_tried[2]={0,0};
#endif
static char l_pending[200]="";static int l_pending_s=0;
static unsigned l_key_mods=0,l_clients_mods=0;static KeyCode l_key_code=0,l_clients_code=0;
static void l_send_query(void){char b[IL_QUERY_MAX+64];snprintf(b,sizeof b,"C|L|Q|%d|%d|%s",++l_seq,l_mode,l_query);helper_command(b);}
/* Every window i3 manages (scratchpad excluded) for the helper's index. */
static void l_tree(json_object *node,int ws,int depthloop){
 if(!node||depthloop>64)return;
 const char *type=jstr(node,"type"),*name=jstr(node,"name");
 if(type&&!strcmp(type,"dockarea"))return; /* bars, i3-island itself */
 if(type&&!strcmp(type,"workspace")){if(name&&!strcmp(name,"__i3_scratch"))return;ws=jnum(node,"num");}
 json_object *win=jobj(node,"window");
 if(win&&json_object_get_type(win)==json_type_int&&json_object_get_int64(win)>0){
  json_object *props=jobj(node,"window_properties");char t[260],k[100],in[100],b[700];
  il_wire(t,sizeof t,name?name:"");il_wire(k,sizeof k,jstr(props,"class")?jstr(props,"class"):"");
  il_wire(in,sizeof in,jstr(props,"instance")?jstr(props,"instance"):"");
  snprintf(b,sizeof b,"C|L|WIN|%lld|%d|%s|%s|%s",(long long)json_object_get_int64(jobj(node,"id")),ws>0?ws-1:-1,in,k,t);
  helper_command(b);
 }
 const char *lists[]={"nodes","floating_nodes"};
 for(int l=0;l<2;l++){json_object *a=jobj(node,lists[l]);if(!a||json_object_get_type(a)!=json_type_array)continue;
  for(size_t i=0;i<json_object_array_length(a);i++)l_tree(json_object_array_get_idx(a,i),ws,depthloop+1);}
}
static void l_open(int mode){
 if(nmon<1)return;
 if(chosen_mon<0||chosen_mon>=nmon)chosen_mon=0;
 l_tag=mon[chosen_mon].active_tag>0?mon[chosen_mon].active_tag-1:0;
 l_query[0]=l_armed[0]=0;l_mode=mode;l_n=l_total=l_sel=l_top=0;l_shown=-1;
 safe_copy(l_note,sizeof l_note,helper<0?"Pomocný proces neběží":"");
 char b[40];snprintf(b,sizeof b,"C|L|OPEN|%d",l_tag);helper_command(b);
 json_object *tree=ipc_query(4,NULL);if(tree){l_tree(tree,0,0);json_object_put(tree);}
 helper_command("C|L|WEND");
 l_send_query();open_panel(12);
}
/* Helper (re)connected while the launcher is open: send it everything. */
static void l_resync(void){
 char b[40];snprintf(b,sizeof b,"C|L|OPEN|%d",l_tag);helper_command(b);
 json_object *tree=ipc_query(4,NULL);if(tree){l_tree(tree,0,0);json_object_put(tree);}
 helper_command("C|L|WEND");l_note[0]=0;l_send_query();
}
static void l_toggle(int mode){
 if(panel==12&&(mode==IL_MODE_ALL||l_mode==mode)){close_panel();return;}
 if(panel==12){l_mode=mode;l_send_query();render_popup();return;}
 l_open(mode);
}
/* "A|..." from the helper; empty fields are kept. */
static void l_line(char *rest){
 char *f[7];int n=0;char *p=rest;
 for(f[n++]=p;n<7&&(p=strchr(p,'|'));){*p++=0;f[n++]=p;}
 if(!strcmp(f[0],"BEGIN")&&n>=4){if(atoi(f[1])!=l_seq)return;l_next_n=0;l_next_total=atoi(f[2]);safe_copy(l_next_note,sizeof l_next_note,f[3]);il_unwire(l_next_note);}
 else if(!strcmp(f[0],"R")&&n>=6){if(l_next_n>=IL_MAX_RESULTS)return;LRow *r=&l_next[l_next_n++];r->kind=f[1][0];
  snprintf(r->glyph,sizeof r->glyph,"%s",f[2]);snprintf(r->key,sizeof r->key,"%s",f[3]);snprintf(r->name,sizeof r->name,"%s",f[4]);
  snprintf(r->detail,sizeof r->detail,"%s",f[5]);il_unwire(r->key);il_unwire(r->name);il_unwire(r->detail);}
 else if(!strcmp(f[0],"FOCUS")&&n>=2){char cmd[64];snprintf(cmd,sizeof cmd,"[con_id=%lld] focus",atoll(f[1]));ipc_command(cmd);} /* Zen tab via xdotool (1.0.30) */
 else if(!strcmp(f[0],"END")&&n>=2){int seq=atoi(f[1]);if(seq!=l_seq||panel!=12)return;
  memcpy(l_rows,l_next,sizeof l_rows[0]*(size_t)l_next_n);l_n=l_next_n;l_total=l_next_total;safe_copy(l_note,sizeof l_note,l_next_note);
  if(seq!=l_shown)l_sel=l_top=0;
  l_shown=seq;
  if(l_sel>=l_n)l_sel=l_n>0?l_n-1:0;
  l_resize();render_popup();}
}
static void l_action(const char *id){
 int mins=0;Monitor *m=&mon[chosen_mon];
 if(sscanf(id,"casovac-%d",&mins)==1&&mins>0){timer_click(mins);close_panel();}
 else if(!strcmp(id,"kalendar"))start_calendar();
 else if(!strcmp(id,"pocasi"))open_panel(2);
 else if(!strcmp(id,"casovac"))open_panel(timer_state?4:3);
 else if(!strcmp(id,"casovac-pauza")){if(timer_state==1)helper_command("C|PAUSE");else if(timer_state==2)helper_command("C|RESUME");if(timer_state)close_panel();else open_panel(3);}
 else if(!strcmp(id,"ram"))open_panel(9);
 else if(!strcmp(id,"cpu"))open_panel(10);
 else if(!strcmp(id,"sit"))open_panel(11);
 else{close_panel();
  if(!strcmp(id,"poznamky"))launch_quick_notes(m);
  else if(!strcmp(id,"caffeine")){if(caffeine_state!=2)helper_command("C|CAFFEINE|TOGGLE");}
  else if(!strcmp(id,"odhlasit"))ipc_command("exit");}
 render_bars();
}
static void l_activate(int idx,int shift){
 if(idx<0||idx>=l_n)return;
 LRow *r=&l_rows[idx];char b[400];
 if(il_needs_confirm(r->key)&&(strcmp(l_armed,r->key)||now_ms()>l_armed_until)){
  safe_copy(l_armed,sizeof l_armed,r->key);l_armed_until=now_ms()+4000;render_popup();return;}
 l_armed[0]=0;
 if(!strcmp(r->key,"ytwait")||!strcmp(r->key,"ytnone"))return;
 if(!strncmp(r->key,"ytq:",4)){ /* YouTube: search here, stay open */
  char text[IL_QUERY_MAX];safe_copy(text,sizeof text,r->key+4);
  snprintf(b,sizeof b,"C|L|YT|%s",text);helper_command(b);
  snprintf(l_query,sizeof l_query,"y %.190s",text);l_send_query();render_popup();return;}
 if(!strncmp(r->key,"win:",4)&&!(shift&&r->kind=='a')){
  snprintf(b,sizeof b,"C|L|HIT|%d|%d",l_shown,idx);helper_command(b);
  char cmd[64];snprintf(cmd,sizeof cmd,"[con_id=%lld] focus",atoll(r->key+4));close_panel();ipc_command(cmd);return;}
 if(!strncmp(r->key,"act:",4)&&strcmp(r->key,"act:uspat")&&strcmp(r->key,"act:restart")&&strcmp(r->key,"act:vypnout")){
  char id[64];safe_copy(id,sizeof id,r->key+4);snprintf(b,sizeof b,"C|L|HIT|%d|%d",l_shown,idx);helper_command(b);l_action(id);return;}
 snprintf(b,sizeof b,"C|L|RUN|%d|%d|%d",l_shown,idx,shift?1:0);helper_command(b);close_panel();
}
static void l_move(int d){if(!l_n)return;l_sel+=d;if(l_sel<0)l_sel=0;if(l_sel>l_n-1)l_sel=l_n-1;
 if(l_sel<l_top)l_top=l_sel;
 if(l_sel>=l_top+L_ROWS)l_top=l_sel-L_ROWS+1;
 l_armed[0]=0;render_popup();}
static void l_key(XKeyEvent *ke){
 char text[16];KeySym sym=NoSymbol;(void)XLookupString(ke,text,sizeof text,&sym,NULL);
 int ctrl=ke->state&ControlMask,shift=ke->state&ShiftMask,other=ke->state&(Mod1Mask|Mod4Mask),edited=0;
 if(sym==XK_Escape||(ke->keycode==l_key_code&&(ke->state&(ShiftMask|ControlMask|Mod1Mask|Mod4Mask))==l_key_mods)){close_panel();render_bars();return;}
 if(sym==XK_Return||sym==XK_KP_Enter){l_activate(l_sel,shift);return;}
 if(sym==XK_Down||sym==XK_KP_Down||(ctrl&&(sym==XK_j||sym==XK_n)))l_move(1);
 else if(sym==XK_Up||sym==XK_KP_Up||(ctrl&&(sym==XK_k||sym==XK_p)))l_move(-1);
 else if(sym==XK_Page_Down||sym==XK_KP_Page_Down)l_move(L_ROWS);
 else if(sym==XK_Page_Up||sym==XK_KP_Page_Up)l_move(-L_ROWS);
 else if(sym==XK_Tab||sym==XK_ISO_Left_Tab){int back=sym==XK_ISO_Left_Tab||shift;l_mode=(l_mode+(back?IL_MODES-1:1))%IL_MODES;l_send_query();render_popup();}
 else if(sym==XK_BackSpace){if(ctrl)il_utf8_pop_word(l_query);else il_utf8_pop(l_query);edited=1;}
 else if(ctrl&&(sym==XK_w||sym==XK_W)){il_utf8_pop_word(l_query);edited=1;}
 else if(ctrl&&(sym==XK_u||sym==XK_U)){l_query[0]=0;edited=1;}
 else if(!ctrl&&!other){
  /* Czech letters are Latin-2 keysyms: il_keysym_ucs() */
  unsigned long cp=il_keysym_ucs((unsigned long)sym);
  if(sym>=XK_KP_0&&sym<=XK_KP_9)cp='0'+(unsigned long)(sym-XK_KP_0);
  if(cp&&il_utf8_put(l_query,sizeof l_query,cp))edited=1;
 }
 if(edited){l_armed[0]=0;l_send_query();render_popup();}
}
/* ---- 1.9: auto-hide (island.conf skryvani / skryt_klavesa) ---------------
 * Alt+Space switches between the pinned island (a dock: i3 keeps its row)
 * and an auto-hidden one: the bars become override-redirect windows without
 * a reserved row, so windows get the whole screen. The island comes over
 * them while the pointer touches the top edge, stays while the pointer is
 * on it or a panel is open, and goes 0.5 s after the pointer leaves. A
 * window that wants attention shows it for 4 s; a notice keeps it shown. */
static unsigned ah_key_mods;static KeyCode ah_key_code;
static void ah_apply(int on){
 overlay_bar=on;close_panel();
 for(int i=0;i<nmon;i++){Monitor *m=&mon[i];
  if(m->bar){XDestroyWindow(dpy,m->bar);m->bar=0;}
  m->peek=0;m->peek_leave=m->peek_until=0;m->pk_dir=m->slide=m->slid=0;
  m->bar=create_window(m->x,m->y,m->w,m->height,1);m->mapped=!on;}
 update_state();
}
static int ah_hotkey(XKeyEvent *ke){
 unsigned st=ke->state&(ShiftMask|ControlMask|Mod1Mask|Mod4Mask);
 if(!ah_key_code||ke->keycode!=ah_key_code||st!=ah_key_mods)return 0;
 ah_apply(!overlay_bar);return 1;
}
static void ah_peek(Monitor *m,int on){
 if(m->peek==on)return;
 m->peek=on;m->peek_leave=0;if(!on)m->peek_until=0;
 m->pk_dir=0;m->slide=0;
 if(on&&!m->full&&!m->mapped){
  /* 2.1: grow out of the mini-notch (the first frame sits at its size) */
  if(conf.anim&&!(panel&&chosen_mon==(int)(m-mon))){
   m->pk_dir=1;m->pk_from=0;m->pk_t0=now_ms();m->slide=-6;
   XMoveWindow(dpy,m->bar,m->x,m->y+m->slide);m->slid=m->slide;}
  XMapRaised(dpy,m->bar);m->mapped=1;render_bars();render_corner(m);}
 else if(!on&&m->mapped){render_corner(m);XUnmapWindow(dpy,m->bar);m->mapped=0;} /* 2.1: the notch first, no gap */
 else render_corner(m); /* 1.10 */
 XFlush(dpy);
}
/* ---- 2.1: out of the mini-notch and back --------------------------------- */
#define PEEK_IN_MS 150
#define PEEK_OUT_MS 120
static double pk_progress(Monitor *m,unsigned long now){
 if(!m->pk_dir)return 1;
 int dur=m->pk_dir>0?PEEK_IN_MS:PEEK_OUT_MS;
 double t=now>m->pk_t0?(double)(now-m->pk_t0)/dur:0,e;if(t>1)t=1;
 e=m->pk_dir>0?1-(1-t)*(1-t)*(1-t):t*t; /* out: ease-out, back in: ease-in */
 return m->pk_from+((m->pk_dir>0?1.0:0.0)-m->pk_from)*e;
}
static void pk_turn(Monitor *m,int dir){
 unsigned long now=now_ms();
 if(m->pk_dir==dir)return;
 m->pk_from=pk_progress(m,now);m->pk_dir=dir;m->pk_t0=now;
}
static void ah_hide(Monitor *m){
 if(!conf.anim||!m->mapped||(panel&&chosen_mon==(int)(m-mon))){ah_peek(m,0);return;}
 pk_turn(m,-1);
}
static int pk_any(void){for(int i=0;i<nmon;i++)if(mon[i].pk_dir)return 1;return 0;}
/* One frame; ends the animation on time. */
static void pk_frame(Monitor *m){
 if(!m->pk_dir)return;
 unsigned long now=now_ms();int dur=m->pk_dir>0?PEEK_IN_MS:PEEK_OUT_MS;
 if(now-m->pk_t0<(unsigned long)dur){render_bars_only((int)(m-mon));return;}
 if(m->pk_dir<0){ah_peek(m,0);return;}
 m->pk_dir=0;render_bars_only((int)(m-mon)); /* the last frame at the exact size */
}
/* The mini-notch: a click brings the island for 3 s (not over a fullscreen
 * window, where it cannot come out). */
static void notch_click(Monitor *m,int x,int button){
 (void)x;
 if(button!=1)return;
 if(m->full)return;
 m->peek_until=now_ms()+3000;ah_peek(m,1);
}
/* every ~100 ms while auto-hidden */
static void ah_tick(void){
 Window r,c;int x=-1,y=-1,wx,wy;unsigned mask;unsigned long now=now_ms();
 if(ah_conf_seen!=conf.autohide&&conf_ready){ah_conf_seen=conf.autohide;if(overlay_bar!=conf.autohide)ah_apply(conf.autohide);}
 if(!overlay_bar)return;
 if(pop_mon>=0&&pop_mon<nmon){ /* 2.1: a frame of the popped notch, then back */
  Monitor *pm=&mon[pop_mon];
  if(now-pop_t0>=POP_IN_MS+POP_HOLD_MS+POP_OUT_MS)pop_mon=-1;
  render_corner(pm);}
 XQueryPointer(dpy,root,&r,&c,&x,&y,&wx,&wy,&mask);
 for(int i=0;i<nmon;i++){Monitor *m=&mon[i];int inx=x>=m->x&&x<m->x+m->w,keep;
  if(m->urgent&~m->urg_seen)m->peek_until=now+4000; /* attention */
  m->urg_seen=m->urgent;
  if(m->active_tag!=m->tag_seen){if(m->tag_seen&&m->active_tag&&now+1500>m->peek_until)m->peek_until=now+1500;m->tag_seen=m->active_tag;} /* 1.9.1: switch */
  if(m->full){ah_peek(m,0);continue;}
  if(!m->peek){
   /* 2.1: pointing at the mini-notch brings it out as well */
   int on_notch=m->clk&&x>=m->clk_x&&x<m->clk_x+m->clk_w&&y>=m->y&&y<m->y+m->clk_h;
   if((inx&&y<=m->y)||on_notch||m->peek_until>now||(panel&&chosen_mon==i))ah_peek(m,1);
   continue;}
  pk_frame(m); /* 2.1 */
  if(!m->peek)continue; /* just went back into the notch */
  keep=0; /* 1.10.1: only the capsules (+8 px) keep it out, not the whole row */
  if(y>=m->y&&y<m->y+m->height+8)for(int c=0;c<ISLAND_CAPS;c++)if(m->cap_w[c]>0&&x>=m->x+m->cap_x[c]-8&&x<m->x+m->cap_x[c]+m->cap_w[c]+8)keep=1;
  (void)inx;keep=keep||(panel&&chosen_mon==i)||m->peek_until>now;
  if(keep){m->peek_leave=0;if(m->pk_dir<0)pk_turn(m,1);} /* 2.1: back on it while going in */
  else if(!m->peek_leave)m->peek_leave=now;
  else if(now-m->peek_leave>=500)ah_hide(m);} /* 2.1: back into the notch */
}
/* Overlay bars take clicks only on the capsules, not the whole row. */
static void bar_input_shape(Monitor *m){
#ifdef HAVE_XSHAPE
 XRectangle r[ISLAND_CAPS];int n=0;
 if(!overlay_bar){XShapeCombineMask(dpy,m->bar,ShapeInput,0,0,None,ShapeSet);return;}
 for(int c=0;c<ISLAND_CAPS;c++)if(m->cap_w[c]>0)r[n++]=(XRectangle){(short)m->cap_x[c],0,(unsigned short)m->cap_w[c],(unsigned short)m->height};
 XShapeCombineRectangles(dpy,m->bar,ShapeInput,0,0,r,n,ShapeSet,Unsorted);
#else
 (void)m;
#endif
}
/* ---- 2.0: live activities ---------------------------------------------------
 * The folded capsule stays small (workspaces + time) and widens by itself
 * for a moment when something happens, in front of the workspaces (the
 * weather steps aside meanwhile): a new song (3 s, from playerctl), an
 * event of today's Google calendar 10 min ahead (10 s), a window that wants
 * attention (5 s). Stronger replaces weaker, never the other way round:
 * attention > calendar > song. An auto-hidden island comes out for it. */
enum{LIVE_NONE,LIVE_MUSIC,LIVE_CAL,LIVE_URG};
static int live_kind=0;
static int live_on(int mi){return live_kind&&live_until>now_ms()&&mi==chosen_mon;}
static void live_show(int kind,int secs,const char *text){
 unsigned long now=now_ms();
 if(caffeine_state==1)return; /* caffeine = no island notices */
 if(live_until>now&&live_kind>kind)return;
 live_kind=kind;safe_copy(live_text,sizeof live_text,text);live_until=now+(unsigned long)secs*1000UL;
 if(overlay_bar&&chosen_mon>=0&&chosen_mon<nmon){Monitor *m=&mon[chosen_mon];if(m->peek_until<live_until)m->peek_until=live_until;ah_peek(m,1);}
 render_bars();
}
static unsigned live_icon(void){return live_kind==LIVE_MUSIC?0xf001:live_kind==LIVE_CAL?0xf073:0x25cf;}
static int live_icon_w(int h){
#ifdef HAVE_XFT
 XftFont *fn=tg_font_for(h,live_icon(),0);XGlyphInfo e;FcChar32 ch=live_icon();
 if(fn){XftTextExtents32(dpy,fn,&ch,1,&e);return e.width>e.xOff?e.width:e.xOff;}
#endif
 return h/4;
}
static void live_fit(char *out,size_t cap,const char *text,int max){
 size_t n;safe_copy(out,cap,text);if(text_width(out,0)<=max)return;
 n=strlen(out);
 while(n>0){
  do{n--;}while(n>0&&((unsigned char)out[n]&0xc0)==0x80);
  if(n+4>cap)continue;
  memcpy(out+n,"\xe2\x80\xa6",4);
  if(text_width(out,0)<=max)return;}
 out[0]=0;
}
static void live_draw(Pixmap pix,int x,const BarFrame *f,int ty){
 int h=f->h,iw=live_icon_w(h);unsigned long col=live_kind==LIVE_URG?RED:0xfffe8019UL;
#ifdef HAVE_XFT
 XftFont *fn=tg_font_for(h,live_icon(),0);
 if(fn&&xdraw){XGlyphInfo e;XftColor xc;FcChar32 ch=live_icon();XftTextExtents32(dpy,fn,&ch,1,&e);
  xc.pixel=0;xc.color.red=(unsigned short)(((col>>16)&255)*257);xc.color.green=(unsigned short)(((col>>8)&255)*257);
  xc.color.blue=(unsigned short)((col&255)*257);xc.color.alpha=65535;
  XftDrawString32(xdraw,&xc,fn,x+e.x,(h-(int)e.height)/2+e.y,&ch,1);}
#else
 (void)pix;
#endif
 textdraw(pix,x+iw+bar_px(7)-4,ty,text_width(f->live,0)+8,f->live,INK,0,0);
}
static void live_click(void){
 int kind=live_kind;live_until=0;live_kind=LIVE_NONE;
 if(kind==LIVE_CAL)start_calendar();
 else if(kind==LIVE_URG)ipc_command("[urgent=latest] focus");
 else if(kind==LIVE_MUSIC)spawn_sh("playerctl play-pause >/dev/null 2>&1");
 render_bars();
}
/* playerctl --follow: one line per change, "Playing<TAB>artist - title" */
static int pl_fd=-1;static pid_t pl_pid=0;static unsigned long pl_next=0;static char pl_last[200],pl_rx[512];static size_t pl_rxn=0;
static void pl_spawn(void){
 int fd[2];if(pipe(fd)<0)return;
 pid_t c=fork();if(c<0){close(fd[0]);close(fd[1]);return;}
 if(c==0){int null=open("/dev/null",O_RDWR);dup2(fd[1],1);if(null>=0){dup2(null,0);dup2(null,2);}close(fd[0]);close(fd[1]);
  execlp("playerctl","playerctl","--follow","metadata","--format","{{status}}\t{{artist}}\t{{title}}",(char*)NULL);_exit(127);}
 close(fd[1]);set_nonblock(fd[0]);pl_fd=fd[0];pl_pid=c;
}
static void pl_line(char *l){
 char *a=strchr(l,'\t'),*t=a?strchr(a+1,'\t'):NULL,text[200];
 if(!a||!t)return;
 *a=0;*t=0;
 if(a[1]&&t[1])snprintf(text,sizeof text,"%s - %s",a+1,t+1);else safe_copy(text,sizeof text,t[1]?t+1:a+1);
 if(!text[0])return;
 if(!strcmp(l,"Playing")&&strcmp(text,pl_last))live_show(LIVE_MUSIC,3,text);
 if(!strcmp(l,"Playing"))safe_copy(pl_last,sizeof pl_last,text);
}
static void pl_read(void){
 char buf[512];ssize_t n=read(pl_fd,buf,sizeof buf);
 if(n<=0){close(pl_fd);pl_fd=-1;if(pl_pid>0)waitpid(pl_pid,NULL,WNOHANG);pl_pid=0;pl_next=now_ms()+30000;return;}
 for(ssize_t i=0;i<n;i++){if(buf[i]=='\n'){pl_rx[pl_rxn]=0;pl_line(pl_rx);pl_rxn=0;}else if(pl_rxn<sizeof pl_rx-1)pl_rx[pl_rxn++]=buf[i];}
}
/* Today's events from Google, fetched in the background every 10 min while
 * no calendar panel is open; only a reply for today is kept. */
static struct{int min,told;char title[120];} today_ev[24];static int today_n=0;static char today_date[11];static unsigned long today_next=0;
static void today_key(char out[11]){time_t w=time(NULL);struct tm t;localtime_r(&w,&t);strftime(out,11,"%Y-%m-%d",&t);}
static void today_take(const char *date){
 char today[11];today_key(today);if(!date||strcmp(date,today))return;
 if(strcmp(today_date,today)){today_n=0;safe_copy(today_date,sizeof today_date,today);}
 int n=0,told[24]={0};char titles[24][120];
 for(int i=0;i<today_n;i++){told[i]=today_ev[i].told;safe_copy(titles[i],sizeof titles[i],today_ev[i].title);}
 for(int i=0;i<nev&&n<24;i++){int hh,mm;if(sscanf(ev[i].start,"%d:%d",&hh,&mm)!=2)continue;
  today_ev[n].min=hh*60+mm;today_ev[n].told=0;safe_copy(today_ev[n].title,sizeof today_ev[n].title,ev[i].title);
  for(int k=0;k<today_n;k++)if(told[k]&&!strcmp(titles[k],today_ev[n].title))today_ev[n].told=1;
  n++;}
 today_n=n;
}
static void live_tick(void){
 static int urg_was[MAX_MON];unsigned long now=now_ms();
 if(live_until&&now>=live_until){live_until=0;live_kind=LIVE_NONE;render_bars();}
 for(int i=0;i<nmon;i++){if(mon[i].urgent&~urg_was[i])live_show(LIVE_URG,5,urg_name[0]?urg_name:"Okno chce pozornost");urg_was[i]=mon[i].urgent;}
 if(pl_fd<0&&now>=pl_next){pl_next=now+30000;pl_spawn();}
 if(now>=today_next){today_next=now+600000UL;
  if(google_status!=3&&panel!=1&&panel!=6&&panel!=7&&helper>=0){char cmd[40];today_key(google_date);snprintf(cmd,sizeof cmd,"C|GCAL|DAY|%s",google_date);helper_command(cmd);}}
 {time_t w=time(NULL);struct tm t;char today[11];localtime_r(&w,&t);today_key(today);int nowmin=t.tm_hour*60+t.tm_min;
  if(!strcmp(today,today_date))for(int i=0;i<today_n;i++){int left=today_ev[i].min-nowmin;
   if(!today_ev[i].told&&left>0&&left<=10){char text[160];today_ev[i].told=1;snprintf(text,sizeof text,"za %d min: %s",left,today_ev[i].title);live_show(LIVE_CAL,10,text);}}}
}
/* Alt+Space (island.conf [launcher] key) and the optional clients key. */
static int l_hotkey(XKeyEvent *ke){
 unsigned st=ke->state&(ShiftMask|ControlMask|Mod1Mask|Mod4Mask);
 if(l_key_code&&ke->keycode==l_key_code&&st==l_key_mods){l_toggle(IL_MODE_ALL);return 1;}
 if(l_clients_code&&ke->keycode==l_clients_code&&st==l_clients_mods){l_toggle(IL_MODE_CLIENTS);return 1;}
 return 0;
}
static int l_parse_key(const char *spec,unsigned *mods,KeyCode *code){
 char b[48],*p,*next;*mods=0;*code=0;safe_copy(b,sizeof b,spec);if(!b[0])return 0;
 for(p=b;p;p=next){next=strchr(p,'+');if(next)*next++=0;
  for(char *q=p;*q;q++)*q=(char)tolower((unsigned char)*q);
  if(!next){KeySym ks=XStringToKeysym(p);if(ks==NoSymbol&&strlen(p)==1)ks=(KeySym)(unsigned char)p[0];
   if(ks==NoSymbol)return 0;
   *code=XKeysymToKeycode(dpy,ks);return *code!=0;}
  if(!strcmp(p,"alt")||!strcmp(p,"mod1"))*mods|=Mod1Mask;
  else if(!strcmp(p,"super")||!strcmp(p,"mod4")||!strcmp(p,"win"))*mods|=Mod4Mask;
  else if(!strcmp(p,"ctrl")||!strcmp(p,"control"))*mods|=ControlMask;
  else if(!strcmp(p,"shift"))*mods|=ShiftMask;
  else return 0;}
 return 0;
}
static int l_grab_failed=0,ah_grab_failed=0;
static int l_xerror(Display *d,XErrorEvent *e){(void)d;if(e->error_code==BadAccess)l_grab_failed=1;return 0;}
static void l_grab(unsigned mods,KeyCode code,int on){
 static const unsigned locks[4]={0,LockMask,Mod2Mask,LockMask|Mod2Mask};
 if(!code)return;
 for(int i=0;i<4;i++){if(on)XGrabKey(dpy,code,mods|locks[i],root,True,GrabModeAsync,GrabModeAsync);else XUngrabKey(dpy,code,mods|locks[i],root);}
}
static void l_grab_keys(void){
 if(!dpy)return;
 l_grab(l_key_mods,l_key_code,0);l_grab(l_clients_mods,l_clients_code,0);
 l_grab(ah_key_mods,ah_key_code,0); /* 1.9: skryt_klavesa */
 if(!l_parse_key(conf.hide_key,&ah_key_mods,&ah_key_code))ah_key_code=0;
 l_parse_key(conf.key,&l_key_mods,&l_key_code);l_parse_key(conf.clients_key,&l_clients_mods,&l_clients_code);
 XSync(dpy,False);l_grab_failed=0;
 int (*old)(Display*,XErrorEvent*)=XSetErrorHandler(l_xerror);
 l_grab(l_key_mods,l_key_code,1);l_grab(l_clients_mods,l_clients_code,1);XSync(dpy,False);
 {int lf=l_grab_failed;l_grab_failed=0;l_grab(ah_key_mods,ah_key_code,1);XSync(dpy,False); /* 1.9 */
  if(l_grab_failed){ah_grab_failed=1;fprintf(stderr,"i3-island: zkratku schování (%s) už používá jiný program (i3 config?)\n",conf.hide_key);}l_grab_failed=lf;}
 XSetErrorHandler(old);
 if(l_grab_failed)fprintf(stderr,"i3-island: zkratku spouštěče (%s) už používá jiný program (i3 config?)\n",conf.key);
}
/* ---- look (1.0.27): pill for y/t/m/k, mode chips, two-line rows with a
 * tinted icon tile, height follows the number of rows ---- */
#ifdef HAVE_XFT
static XftFont *l_font(int big){XftFont *f=big?xft_medium:xft_small;return f?f:active_xft(0);}
static int l_w(XftFont *f,const char *s){XGlyphInfo e;if(!f||!s||!*s)return 0;XftTextExtentsUtf8(dpy,f,(const FcChar8*)s,(int)strlen(s),&e);return e.xOff;}
#endif
/* Text in a box, cut with "…"; big = name/query font, else small. */
static void l_draw(Pixmap pix,int big,int x,int y,int w,int h,const char *s,unsigned long col,int right){
 if(!s||!*s||w<8)return;
#ifdef HAVE_XFT
 XftFont *f=l_font(big);
 if(f&&xdraw){
  char out[400];safe_copy(out,sizeof out,s);
  if(l_w(f,out)>w){size_t n=strlen(out);const char *dots="…";
   while(n){do{--n;}while(n>0&&((unsigned char)out[n]&0xc0)==0x80);out[n]=0;
    char probe[410];snprintf(probe,sizeof probe,"%s%s",out,dots);if(l_w(f,probe)<=w){safe_copy(out,sizeof out,probe);break;}}}
  int tw=l_w(f,out),px=right?x+w-tw:x;
  XRenderColor rc={(unsigned short)(((col>>16)&255)*257),(unsigned short)(((col>>8)&255)*257),(unsigned short)((col&255)*257),65535};
  XftColor xc;if(XftColorAllocValue(dpy,visual,cmap,&rc,&xc)){XftDrawStringUtf8(xdraw,&xc,f,px,y+(h-(f->ascent+f->descent))/2+f->ascent,(const FcChar8*)out,(int)strlen(out));XftColorFree(dpy,visual,cmap,&xc);}
  return;}
#endif
 (void)big;char out[400];fit_title(s,w,out,sizeof out);int tw=text_width(out,0);
 textdraw(pix,(right?x+w-tw-5:x)-4,y+(h-18)/2,tw+12,out,col,0,0);
}
static int l_textw(int big,const char *s){
#ifdef HAVE_XFT
 if(xdraw||l_font(big))return l_w(l_font(big),s);
#endif
 (void)big;return text_width(s,0);
}
static void l_glyph(Pixmap pix,int x,int y,int w,int h,const char *g,unsigned long col,char kind){
#ifdef HAVE_XFT
 int large=draw_scale?1:0;
 if(!l_icon_tried[large]){l_icon_tried[large]=1;l_icon_font[large]=find_tag_font(0xf135,large?17:15);}
 XftFont *f=l_icon_font[large];
 if(f&&xdraw){XGlyphInfo e;XftTextExtentsUtf8(dpy,f,(const FcChar8*)g,(int)strlen(g),&e);
  XRenderColor rc={(unsigned short)(((col>>16)&255)*257),(unsigned short)(((col>>8)&255)*257),(unsigned short)((col&255)*257),65535};
  XftColor xc;if(XftColorAllocValue(dpy,visual,cmap,&rc,&xc)){XftDrawStringUtf8(xdraw,&xc,f,x+(w-e.xOff)/2,y+(h-f->height)/2+f->ascent,(const FcChar8*)g,(int)strlen(g));XftColorFree(dpy,visual,cmap,&xc);}
  return;}
#endif
 char fb[2]={kind=='='?'=':kind=='>'?'>':'*',0};l_draw(pix,1,x,y,w,h,fb,col,0);(void)g;
}
#define L_PURPLE 0xffd3869bUL
/* Tile tint + glyph colour per row kind. */
static void l_style(const LRow *r,unsigned long *tile,unsigned long *ink){
 int power=!strcmp(r->key,"act:vypnout")||!strcmp(r->key,"act:restart")||!strcmp(r->key,"act:odhlasit")||!strcmp(r->key,"act:uspat");
 switch(power?'P':r->kind){
 case 'a':case 'k':case 'M':*tile=0xff4f401aUL;*ink=GOLD;break;
 case 'w':case 'x':case 'g':case 'W':*tile=0xff2a3c3fUL;*ink=BLUE;break;
 case '=':case '>':*tile=0xff363f1cUL;*ink=GREEN;break;
 case 'v':case 'Y':case 'P':*tile=0xff52221fUL;*ink=RED;break;
 case 'T':*tile=0xff452e4fUL;*ink=L_PURPLE;break;
 default:*tile=0xff3f3b38UL;*ink=MUTED;
 }
}
static const char *l_hint(const LRow *r){
 switch(r->kind){
 case 'Y':return !strcmp(r->key,"ytwait")?"čekám na výsledky":!strcmp(r->key,"ytnone")?"napiš hledaný text a dej Enter":"Enter hledat na YouTube";
 case 'v':return "Enter otevřít v prohlížeči · Shift+Enter přehrát v mpv";
 case 'T':case 'M':case 'W':return "Enter otevřít v prohlížeči";
 case 'w':return "Enter přepnout";
 case 'k':return "Enter ranger · Shift+Enter správce souborů";
 case 'f':return "Enter otevřít · Shift+Enter složka";
 case '=':return "Enter zkopírovat";
 case '>':case 'c':return "Enter spustit · Shift+Enter v terminálu";
 case 'x':return "Enter provést";
 case 'g':return "Enter otevřít okno vyhledávače";
 default:return "Enter spustit · Shift+Enter nové okno";
 }
}
static const char *const l_chips[]={"Vše","Aplikace","Okna","Klienti","Soubory","YouTube","Twitch","Filmy"};
#define L_NCHIPS 8
static int l_chip_x0[L_NCHIPS],l_chip_x1[L_NCHIPS];
static int l_chip_active(int i){
 int svc=il_service(l_query,NULL);
 if(svc==IL_SVC_YT||svc==IL_SVC_TW||svc==IL_SVC_MK)return i==4+svc;
 if(svc==IL_SVC_KL)return i==IL_MODE_CLIENTS;
 return i==l_mode;
}
static void l_render(Pixmap pix,int w){
 char line[200];const char *rest=l_query;int svc=il_service(l_query,&rest),qx=26,x;
 int rows=l_n<L_ROWS?l_n:L_ROWS;
 /* search field */
 roundrect(pix,14,L_FIELD_Y,w-28,L_FIELD_H,11,BG2);
 if(svc!=IL_SVC_NONE){
  static const unsigned long tint[IL_SVCS]={0,0xff9d0006UL,0xff6c3ea8UL,0xff8f6a14UL,0xff456a70UL};
  int pw=l_textw(0,il_svc_names[svc])+20;
  roundrect(pix,qx,L_FIELD_Y+9,pw,L_FIELD_H-18,8,tint[svc]);
  l_draw(pix,0,qx+10,L_FIELD_Y+9,pw-20,L_FIELD_H-18,il_svc_names[svc],INK,0);
  qx+=pw+10;
 }else{l_glyph(pix,qx-4,L_FIELD_Y,28,L_FIELD_H,"",GOLD,'?');qx+=30;rest=l_query;}
 {int room=w-30-qx,tw=l_textw(1,rest),cursor_x;
  if(*rest){
   if(tw<=room){l_draw(pix,1,qx,L_FIELD_Y,room,L_FIELD_H,rest,INK,0);cursor_x=qx+tw+2;}
   else{const char *p=rest;while(*p&&l_textw(1,p)>room){p++;while(((unsigned char)*p&0xc0)==0x80)p++;}
    l_draw(pix,1,qx,L_FIELD_Y,room,L_FIELD_H,p,INK,0);cursor_x=qx+l_textw(1,p)+2;}
  }else{
   l_draw(pix,1,qx,L_FIELD_Y,room,L_FIELD_H,svc==IL_SVC_YT?"Co hledat na YouTube…":svc==IL_SVC_TW?"Kanál nebo co hledat na Twitchi…":
    svc==IL_SVC_MK?"Seriál, např. futurama s02e02…":svc==IL_SVC_KL||l_mode==IL_MODE_CLIENTS?"Klientská složka…":"Hledat programy, okna, soubory…",MUTED,0);
   cursor_x=qx-3;}
  fill(pix,cursor_x,L_FIELD_Y+12,2,L_FIELD_H-24,GOLD);}
 /* chips */
 x=16;int i;
 for(i=0;i<L_NCHIPS;i++){
  int cw=l_textw(0,l_chips[i])+18,on=l_chip_active(i);
  if(i==5){fill(pix,x+2,L_CHIP_Y+6,1,L_CHIP_H-12,0xff504945UL);x+=8;}
  if(x+cw>w-16)break;
  if(on)roundrect(pix,x,L_CHIP_Y,cw,L_CHIP_H,8,0xff504521UL);
  l_draw(pix,0,x+9,L_CHIP_Y,cw-18,L_CHIP_H,l_chips[i],on?INK:MUTED,0);
  l_chip_x0[i]=x;l_chip_x1[i]=x+cw;x+=cw+4;
 }
 for(;i<L_NCHIPS;i++)l_chip_x0[i]=l_chip_x1[i]=0;
 /* rows: tinted icon tile, name, detail below */
 for(i=0;i<rows;i++){
  LRow *r=&l_rows[l_top+i];int y=L_ROW_Y+i*L_ROW_H;unsigned long tile,ink;
  int armed=!strcmp(l_armed,r->key)&&now_ms()<=l_armed_until;
  l_style(r,&tile,&ink);
  if(l_top+i==l_sel)roundrect(pix,12,y+2,w-24,L_ROW_H-4,11,0xff504521UL);
  roundrect(pix,22,y+9,34,34,9,tile);
  l_glyph(pix,22,y+9,34,34,r->glyph,ink,r->kind);
  l_draw(pix,1,68,y+5,w-68-22,22,r->name,INK,0);
  l_draw(pix,0,68,y+27,w-68-22,19,armed?"Opravdu? Stiskni Enter znovu":r->detail,armed?RED:MUTED,0);
 }
 if(!l_n)l_draw(pix,0,26,L_ROW_Y,w-52,L_ROW_H,l_note[0]?l_note:l_shown<0?"Hledám…":rest[0]?"Nic nenalezeno":"Začni psát",MUTED,0);
 /* footer */
 {int fy=L_ROW_Y+(rows>0?rows:1)*L_ROW_H+6;
  fill(pix,18,fy-3,w-36,1,0xff504945UL);
  if(l_note[0]&&l_n)safe_copy(line,sizeof line,l_note);
  else if(l_n&&l_total>1)snprintf(line,sizeof line,"%d/%d · %s",l_sel+1,l_total,l_hint(&l_rows[l_sel]));
  else if(l_n)safe_copy(line,sizeof line,l_hint(&l_rows[l_sel]));
  else safe_copy(line,sizeof line,"Esc zavřít");
  if(l_query[0])l_draw(pix,0,18,fy,w-36,26,line,MUTED,0);
  else{l_draw(pix,0,18,fy,(w-36)/2,26,line,MUTED,0);l_draw(pix,0,18+(w-36)/2,fy,(w-36)/2,26,"y YouTube · t Twitch · m Filmy · k Klienti",MUTED,1);}
 }
}
/* Popup height for the current rows; the window follows it. */
static int l_height(void){int rows=l_n<L_ROWS?l_n:L_ROWS;if(rows<1)rows=1;return L_ROW_Y+rows*L_ROW_H+L_FOOT;}
static void l_resize(void){
 if(panel!=12||chosen_mon<0||chosen_mon>=nmon)return;
 Monitor *m=&mon[chosen_mon];
 if(m->pop)XResizeWindow(dpy,m->pop,(unsigned)popup_w(m),(unsigned)l_height());
}
/* Prefix for a service chip: replaces any prefix already typed. */
static void l_set_prefix(const char *prefix){
 const char *rest=l_query;char q[IL_QUERY_MAX];
 if(il_service(l_query,&rest)==IL_SVC_NONE)rest=l_query;
 snprintf(q,sizeof q,"%s%s",prefix,rest);safe_copy(l_query,sizeof l_query,q);
}
static void l_click(int x,int y,int button,unsigned state){
 if(button==4||button==5){int max_top=l_n>L_ROWS?l_n-L_ROWS:0;l_top+=button==5?1:-1;if(l_top<0)l_top=0;if(l_top>max_top)l_top=max_top;
  if(l_sel<l_top)l_sel=l_top;
  if(l_sel>l_top+L_ROWS-1)l_sel=l_top+L_ROWS-1;
  render_popup();return;}
 if(button!=1)return;
 if(y>=L_CHIP_Y&&y<L_CHIP_Y+L_CHIP_H){
  for(int i=0;i<L_NCHIPS;i++)if(x>=l_chip_x0[i]&&x<l_chip_x1[i]){
   if(i<5){l_set_prefix("");l_mode=i;}else l_set_prefix(i==5?"y ":i==6?"t ":"m ");
   l_send_query();render_popup();break;}
 }
 else if(y>=L_ROW_Y&&y<L_ROW_Y+L_ROWS*L_ROW_H){int idx=l_top+(y-L_ROW_Y)/L_ROW_H;if(idx<l_n){l_sel=idx;l_activate(idx,(state&ShiftMask)!=0);}}
}
static void timer_restart(void){helper_command("C|RESTART");timer_state=1;timer_phase=0;if(timer_mode==3)timer_remaining=timer_total;else{timer_total=50*60;timer_remaining=timer_total;}render_popup();}
static void pop_click(int x,int y,int button){if(!panel)return;Monitor *m=&mon[chosen_mon];int w=popup_w(m);int bw3=(w-54)/3;if(button==4||button==5){if(panel==6&&nev>5){scroll+=button==5?1:-1;if(scroll<0)scroll=0;if(scroll>nev-5)scroll=nev-5;render_popup();}else if(panel==7&&ncals>6){scroll+=button==5?1:-1;if(scroll<0)scroll=0;if(scroll>ncals-6)scroll=ncals-6;render_popup();}return;}
 if(button!=1)return;
 if(panel==1){if(y>=18&&y<=50){if(x<62)month_delta--;else if(x>w-62)month_delta++;else return;selected_day=0;marker_state=0;marker_month[0]=0;google_month_request();render_popup();return;}if(y>=100&&y<328){int yr,mo;month_of(month_delta,&yr,&mo);int col=(x-18)/((w-36)/7),row=(y-100)/38,shift=weekday(yr,mo,1),d=row*7+col+1-shift;if(col>=0&&col<7&&d>=1&&d<=nb_days(yr,mo)){selected_day=d;render_popup();}return;}if(y>=356&&selected_day>0){open_day();return;}}
 else if(panel==2){if(y>=185)close_panel();}
 else if(panel==3){
  if(y>=57&&y<=99){timer_select(1);return;}
  if(y>=108&&y<=150){timer_select(2);return;}
  if(y>=159&&y<=201){open_panel(5);return;}
  if(y>=214&&y<=253){helper_command("C|EXPORT");return;}
  if(y>=267&&y<=301){helper_command(sound_on?"C|SOUND|0":"C|SOUND|1");sound_on=!sound_on;render_popup();}
 }
 else if(panel==4){
  if(y>=190&&y<=234){if(x<18+bw3)helper_command(timer_state==1?"C|PAUSE":"C|RESUME");
   else if(x<27+2*bw3){if(timer_mode==3){helper_command("C|STOP");open_panel(3);}else open_panel(3);}
   else timer_restart();}
  else if(y>=248&&y<=285){if(timer_mode==3)open_panel(3);else helper_command("C|EXPORT");}
  else if(y>=299)close_panel();
 }
 else if(panel==5){if(y>=150){open_panel(3);}}
 else if(panel==6){if(y>=19&&y<=53){if(x>w-120&&x<w-74){helper_command("C|GCAL|REFRESH");google_status=1;nev=0;render_popup();}else if(x>=w-73)open_choices();return;}if(google_status==3&&y>=135&&y<=182){helper_command("C|GCAL|AUTH");google_status=1;render_popup();return;}if(y>=404)open_panel(1);}
 else if(panel==7){if(google_status==3&&y>=135&&y<185){helper_command("C|GCAL|AUTH");google_status=1;render_popup();return;}if(y>=78&&y<339&&google_status==2){int idx=(y-79)/43+scroll;if(idx>=0&&idx<ncals){cals[idx].checked=!cals[idx].checked;render_popup();}}else if(y>=371)save_choices();}
 else if(panel==8)close_panel();
}
/* A single capsule button controls all subviews of its popup family.
 * Clicking that same button again must close the popup, not recreate it. */
/* 1.1: wheel over the capsule walks through the workspaces of the monitor. */
static void bar_cycle_ws(Monitor *m,int dir){
 int cur=m->active_tag>0?m->active_tag:1;
 for(int k=1;k<=9;k++){int t=((cur-1+dir*k)%9+9)%9+1;
  if(m->work[t]){char cmd[64];if(panel)close_panel();snprintf(cmd,sizeof cmd,"workspace number %d",t);ipc_command(cmd);return;}}
}
static void spawn_sh(const char *cmd){pid_t c=fork();if(c==0){setsid();execl("/bin/sh","sh","-c",cmd,(char*)NULL);_exit(127);}}
static int popup_family(int p){
 if(p==1||p==6||p==7)return 1; /* month / day / calendars */
 if(p==2)return 2;             /* forecast */
 if(p==3||p==4||p==5)return 3; /* timer / running / custom */
 if(p>=9&&p<=11)return p-5;   /* RAM 4 / CPU 5 / network 6 */
 return 0;
}
static void bar_click(Monitor *m,int x,int button){
 if(conf.single&&(button==4||button==5)){bar_cycle_ws(m,button==5?1:-1);return;}
 if(conf.single&&button==2){spawn_sh("playerctl play-pause >/dev/null 2>&1");return;}
 if(button!=1&&button!=3)return;
 int idx=(int)(m-mon),id=-1;
 /* 1.0.25: find the module under the pointer (island.conf decides where). */
 for(int c=0;c<ISLAND_CAPS&&id<0;c++){
  if(!m->cap_w[c]||x<m->cap_x[c]||x>=m->cap_x[c]+m->cap_w[c])continue;
  for(int k=0;k<m->nlay[c];k++)
   if(m->item_w[c][k]&&x>=m->item_x[c][k]&&x<m->item_x[c][k]+m->item_w[c][k]){id=m->lay[c][k];break;}
 }
 /* Cycle the *actual* layout via i3, not a possibly stale label.
  * Right click reflows existing split containers, rather than merely marking
  * the next new window's split orientation. */
 if(id==IM_LAYOUT){
  if(panel)close_panel();
  if(m->active_tag>0&&idx!=chosen_mon){
   char target[64];snprintf(target,sizeof target,"workspace number %d",m->active_tag);
   (void)ipc_command_checked(target);
  }
  (void)ipc_change_layout(button==3?"layout toggle split":
                          "layout toggle splith splitv stacking");
  refresh_workspaces();render_bars();return;
 }
 if(button!=1)return;
 /* Remember the previous popup only when the click is on its monitor. */
 int opened_family=idx==chosen_mon?popup_family(panel):0;
 if(idx!=chosen_mon&&panel)close_panel();
 chosen_mon=idx;
 switch(id){
 case ID_DOTS: /* 1.4: a click on a cat (or glyph) opens its workspace */
 case ID_NUMS:
 case IM_TAGS:
  for(int j=1;j<=9;j++)if(m->tag_w[j]&&x>=m->tag_x[j]&&x<m->tag_x[j]+m->tag_w[j]){
   if(panel)close_panel();
   char cmd[80];snprintf(cmd,sizeof cmd,"workspace number %d",j);
   ipc_command(cmd);return;
  }
  break;
 case IM_NET:case IM_CPU:case IM_RAM:{
  int p=id==IM_NET?11:id==IM_CPU?10:9;
  if(opened_family==popup_family(p))close_panel();else open_panel(p);
  render_bars();return;}
 case ID_LIVE:live_click();return;
 case IM_BATTERY:case IM_DATE:case IM_TIME:case ID_WDAY:case ID_BATSEG:case ID_CLOCK:
  if(opened_family==1)close_panel();else start_calendar();
  return;
 case IM_NOTES:
  if(panel)close_panel();
  launch_quick_notes(m);
  return;
 case IM_TIMER:
  if(opened_family==3)close_panel();else open_panel(timer_state?4:3);
  return;
 case IM_CAFFEINE:
  if(caffeine_state!=2){helper_command("C|CAFFEINE|TOGGLE");}
  return;
 case IM_WEATHER:
  if(opened_family==2)close_panel();else open_panel(2);
  return;
 }
 /* Clicking non-interactive space also dismisses an expanded panel. */
 if(panel)close_panel();
}
static void key_event(XKeyEvent *ke){if(panel==12){l_key(ke);return;}if(ah_hotkey(ke))return;if(l_hotkey(ke))return;if(panel!=5)return;KeySym sym=NoSymbol;char str[64];int n=XLookupString(ke,str,sizeof str,&sym,NULL);if(sym==XK_Escape){open_panel(3);return;}if(sym==XK_Return||sym==XK_KP_Enter){int val=atoi(input_minutes);if(val>=1&&val<=720)timer_click(val);return;}
 int len=strlen(input_minutes);if(sym==XK_BackSpace){if(len)input_minutes[len-1]=0;render_popup();return;}
 /* XLookupString handles active CZ layout and Shift, plus keypad digits. */
 for(int i=0;i<n;i++){if(str[i]>='0'&&str[i]<='9'&&len<3){input_minutes[len++]=str[i];input_minutes[len]=0;}}
 if(sym>=XK_KP_0&&sym<=XK_KP_9&&n==0&&len<3){input_minutes[len++]=(char)('0'+sym-XK_KP_0);input_minutes[len]=0;}render_popup();}
static void decode(char *dest,size_t cap,const char *src){size_t n=0;for(size_t i=0;src&&src[i]&&n+1<cap;i++){if(src[i]=='%'&&src[i+1]&&src[i+2]){if(src[i+1]=='7'&&src[i+2]=='C'){dest[n++]='|';i+=2;continue;}if(src[i+1]=='2'&&src[i+2]=='5'){dest[n++]='%';i+=2;continue;}}dest[n++]=src[i];}dest[n]=0;}
static void protocol_line(const char *src){char copy[8192];snprintf(copy,sizeof copy,"%s",src);
 if(!strncmp(copy,"A|",2)){l_line(copy+2);return;} /* launcher results (1.0.26) */
 if(!strncmp(copy,"T|",2)){
  int t=0,rem=0,total=0,mode=0,phase=0;
  unsigned long long dw=0,db=0,aw=0,ab=0;
  int n=sscanf(copy+2,"%d|%d|%d|%d|%d|%llu|%llu|%llu|%llu",
    &t,&rem,&total,&mode,&phase,&dw,&db,&aw,&ab);
  int pst=timer_state,psec=timer_remaining,pmode=timer_mode,pphase=timer_phase;
  static int seen; /* 2.1: no pop for the first state after a start */
  if(n>=3){timer_state=t;timer_remaining=rem;timer_total=total;
   if(n==9){timer_mode=mode;timer_phase=phase;timer_today_work=dw;timer_today_break=db;
    timer_all_work=aw;timer_all_break=ab;
    if(!mode && panel==4)open_panel(3);
   }
   if(seen)pop_timer_event(pst,psec,pmode,pphase); /* 2.1 */
   seen=1;
   render_bars_only(chosen_mon);if(panel==4)render_popup();}
  return;
 }
 if(!strncmp(copy,"F|",2)){
   if(copy[2]>='0'&&copy[2]<='2'){
     caffeine_state=copy[2]-'0';
     if(caffeine_state==1 && panel==8)close_panel();
     render_bars();
   }
   return;
 }
 if(!strncmp(copy,"S|",2)){sound_on=atoi(copy+2)!=0;if(panel==3)render_popup();return;}
 /* K|RELOAD: island.conf changed (the helper watches it and reports
  * mistakes). A panel of a module that moved would hang in the wrong place. */
 if(!strncmp(copy,"K|",2)){if(panel&&panel!=12)close_panel();island_conf_read();render_bars();return;}
 /* Rings (1.0.24): repaint the bar only when a ring moved by a whole
  * percent; an open details panel repaints on every sample. */
 if(!strncmp(copy,"R|",2)){ /* R|used%|total|avail|cache|swaptotal|swapfree (kB) */
  int pc;unsigned long t,a,c,st,sf;
  if(sscanf(copy+2,"%d|%lu|%lu|%lu|%lu|%lu",&pc,&t,&a,&c,&st,&sf)!=6||pc<0||pc>100||!t)return;
  int old=ram_pct;ram_pct=pc;ram_total=t;ram_avail=a<t?a:t;ram_cache=c;ram_swaptotal=st;ram_swapfree=sf;
  if(pc!=old)render_bars();
  if(panel==9)render_popup();
  return;
 }
 if(!strncmp(copy,"U|",2)){ /* U|total%|cores|c1,c2,...|l1,l5,l15 (x100)|MHz */
  char *save,*f[6];int k=0;for(char *q=strtok_r(copy,"|",&save);q&&k<6;q=strtok_r(NULL,"|",&save))f[k++]=q;
  if(k<6)return;
  int pc=atoi(f[1]);
  if(pc<0||pc>100)return;
  int old=cpu_pct,n=0;cpu_pct=pc;char *cs;
  for(char *q=strtok_r(f[3],",",&cs);q&&n<CPU_MAXC;q=strtok_r(NULL,",",&cs))if(*q!='-'){int v=atoi(q);cpu_core[n++]=(unsigned char)(v<0?0:v>100?100:v);}
  cpu_n=n;if(sscanf(f[4],"%d,%d,%d",&cpu_load[0],&cpu_load[1],&cpu_load[2])!=3)cpu_load[0]=cpu_load[1]=cpu_load[2]=0;
  cpu_mhz=atoi(f[5]);if(cpu_mhz<0)cpu_mhz=0;
  if(pc!=old)render_bars();
  if(panel==10)render_popup();
  return;
 }
 if(!strncmp(copy,"P|",2)||!strncmp(copy,"Q|",2)||!strcmp(copy,"Q")){ /* P|kB,count,name|...  Q|pct10,count,name|... */
  int cpu=copy[0]=='Q',n=0;MeterTop *t=cpu?cpu_top:ram_top;char *save,*q=strtok_r(copy,"|",&save);
  while(n<METER_TOP&&(q=strtok_r(NULL,"|",&save))){unsigned long v;int c,used=0;
   if(sscanf(q,"%lu,%d,%n",&v,&c,&used)!=2||!used||!q[used])continue;
   t[n].val=cpu&&v>1000?1000:v;t[n].count=c;safe_copy(t[n].name,sizeof t[n].name,q+used);n++;}
  if(cpu)cpu_top_count=n;
  else ram_top_count=n;
  if(panel==(cpu?10:9))render_popup();
  return;
 }
 if(!strncmp(copy,"L|",2)){ /* L|iface|rx B/s|tx B/s|rx total|tx total ("-" = offline) */
  char ifc[32];unsigned long long rx,tx,rt,tt;int old=net_pct;
  if(sscanf(copy+2,"%31[^|]|%llu|%llu|%llu|%llu",ifc,&rx,&tx,&rt,&tt)!=5)return;
  net_seen=1;
  if(!strcmp(ifc,"-")){net_iface[0]=0;net_rx=net_tx=0;net_pct=-1;}
  else{safe_copy(net_iface,sizeof net_iface,ifc);net_rx=rx;net_tx=tx;net_rxtotal=rt;net_txtotal=tt;net_pct=net_ring_pct(rx>tx?rx:tx);}
  net_hist_rx[net_hist_pos]=net_rx;net_hist_tx[net_hist_pos]=net_tx;net_hist_pos=(net_hist_pos+1)%NET_HIST;
  if(net_hist_n<NET_HIST)net_hist_n++;
  if(net_pct!=old)render_bars();
  if(panel==11)render_popup();
  return;
 }
 if(!strncmp(copy,"B|",2)){int b,p;if(sscanf(copy+2,"%d|%d",&b,&p)==2){battery_pct=b;battery_charging=p;render_bars();}return;}
 /* An explicit export result must not be suppressed by an open popup. */
 if(!strncmp(copy,"E|",2)){if(caffeine_state==1)return;safe_copy(notice,sizeof notice,copy+2);notice_until=time(NULL)+6;open_panel(8);return;}
 if(!strncmp(copy,"N|",2)){if(caffeine_state==1)return;int critical,duration;char message[200];if(sscanf(copy+2,"%d|%d|%199[^\n]",&critical,&duration,message)==3){
   /* 1.0.26: the open launcher is never replaced; a critical notice waits */
   if(panel==12){if(critical){safe_copy(l_pending,sizeof l_pending,message);l_pending_s=duration;}return;}
   if(!panel||critical){safe_copy(notice,sizeof notice,message);notice_until=time(NULL)+duration;open_panel(8);}}return;}
 if(!strncmp(copy,"W|",2)){
 char *save,*p=strtok_r(copy,"|",&save);
 p=strtok_r(NULL,"|",&save);
 if(p){snprintf(weather_temp,sizeof weather_temp,"%s",p);
  if(strcmp(p,"--")&&strcmp(p,"?"))strncat(weather_temp,"°",sizeof weather_temp-strlen(weather_temp)-1);}
 p=strtok_r(NULL,"|",&save);weather_code=p?atoi(p):-1;
 for(int j=0;j<3;j++){
  p=strtok_r(NULL,"|",&save);
  memset(&forecast[j],0,sizeof forecast[j]);
  if(p)(void)island_parse_forecast(p,&forecast[j]);
 }
 p=strtok_r(NULL,"|",&save);weather_stale=p&&!strcmp(p,"STALE");
 render_bars();if(panel==2)render_popup();return;
}
 if(strncmp(copy,"G|",2))return;
 char *save,*field[9]={0};int k=0;char *p=strtok_r(copy,"|",&save);while(p&&k<9){field[k++]=p;p=strtok_r(NULL,"|",&save);}if(k<2)return;
 if(!strcmp(field[1],"MONTHWAIT")&&k>=3){if(!strcmp(field[2],marker_month))marker_state=1;}
 else if(!strcmp(field[1],"MONTH")&&k>=4){if(!strcmp(field[2],marker_month)){marker_bits=(uint32_t)strtoul(field[3],NULL,16);marker_state=2;marker_loaded=now_ms();}}
 else if(!strcmp(field[1],"MONTHERR")&&k>=3){if(!strcmp(field[2],marker_month))marker_state=3;}
 else if(!strcmp(field[1],"MONTHSTALE")&&k>=3){if(!strcmp(field[2],marker_month))marker_state=4;}
 else if(!strcmp(field[1],"WAIT")){google_status=1;}
 else if(!strcmp(field[1],"AUTH")&&k>=3){if(atoi(field[2])==1){google_status=2;helper_command("C|GCAL|LIST");}}
 else if(!strcmp(field[1],"BEGIN")&&k>=3){if(!strcmp(field[2],"DAY")){nev=0;scroll=0;google_status=1;}else if(!strcmp(field[2],"LIST")){ncals=0;google_status=1;}}
 else if(!strcmp(field[1],"EV")&&k>=7){if(nev<MAX_EV){decode(ev[nev].start,sizeof ev[nev].start,field[2]);decode(ev[nev].end,sizeof ev[nev].end,field[3]);decode(ev[nev].color,sizeof ev[nev].color,field[4]);decode(ev[nev].title,sizeof ev[nev].title,field[5]);decode(ev[nev].location,sizeof ev[nev].location,field[6]);nev++;}}
 else if(!strcmp(field[1],"CAL")&&k>=6){int idx=atoi(field[2]);if(idx>=0&&idx<MAX_CAL){cals[idx].checked=atoi(field[3]);decode(cals[idx].color,sizeof cals[idx].color,field[4]);decode(cals[idx].name,sizeof cals[idx].name,field[5]);if(idx>=ncals)ncals=idx+1;}}
 else if(!strcmp(field[1],"END")&&k>=3){google_status=2;
  if(!strcmp(field[2],"DAY")&&k>=4)today_take(field[3]); /* 2.0 */
  if(save_pending&&!strcmp(field[2],"LIST")){save_pending=0;open_day();return;}
 }
 else if(!strcmp(field[1],"STALE")){google_status=5;}
 else if(!strcmp(field[1],"ERR")){save_pending=0;decode(google_error,sizeof google_error,k>=3?field[2]:"Chyba Google API");google_status=strstr(google_error,"připojen")||strstr(google_error,"oauth-client")?3:4;}
 if(panel==1||panel==6||panel==7)render_popup();
}
static void set_nonblock(int fd){int f=fcntl(fd,F_GETFL,0);if(f>=0)fcntl(fd,F_SETFL,f|O_NONBLOCK);}
static void socket_listen(void){const char *run=getenv("XDG_RUNTIME_DIR");if(run&&strlen(run)<60)snprintf(socket_path,sizeof socket_path,"%s/i3-island.sock",run);else snprintf(socket_path,sizeof socket_path,"/tmp/i3-island-%lu.sock",(unsigned long)getuid());
 const char *env=getenv("I3_ISLAND_SOCKET");if(env&&strlen(env)<sizeof socket_path)safe_copy(socket_path,sizeof socket_path,env);
 lsock=socket(AF_UNIX,SOCK_STREAM,0);if(lsock<0)return;struct sockaddr_un addr={.sun_family=AF_UNIX};strcpy(addr.sun_path,socket_path);struct stat st;if(!lstat(socket_path,&st)&&S_ISSOCK(st.st_mode))unlink(socket_path);
 mode_t prior=umask(077);int ok=bind(lsock,(struct sockaddr*)&addr,sizeof addr);umask(prior);if(ok||listen(lsock,2)){perror("i3-island socket");close(lsock);lsock=-1;return;}chmod(socket_path,0600);set_nonblock(lsock);}
/* i3's tree contains root/output/workspace nodes as well as real client
 * containers.  Only client containers may suppress our panel.  Do not
 * interpret fullscreen_mode reported on an ancestor as a fullscreen app. */
static void refresh_fullscreen(json_object *node,const char *workspace,int lvl){
 if(!node||lvl>64)return;
 const char *current=workspace,*type=jstr(node,"type");
 if(!strcmp(type,"workspace"))current=jstr(node,"name");
 int mode=jnum(node,"fullscreen_mode");
 int client_container=!strcmp(type,"con")||!strcmp(type,"floating_con");
 if(client_container&&mode>0){
  if(mode==2){ /* Global fullscreen */
   for(int i=0;i<nmon;i++)mon[i].full=1;
  }else if(current&&*current){
   for(int i=0;i<nmon;i++)if(!strcmp(current,mon[i].wsname))mon[i].full=1;
  }
 }
 json_object *arr=jobj(node,"nodes");
 if(json_object_is_type(arr,json_type_array))
  for(int i=0;i<(int)json_object_array_length(arr);i++)
   refresh_fullscreen(json_object_array_get_idx(arr,i),current,lvl+1);
 arr=jobj(node,"floating_nodes");
 if(json_object_is_type(arr,json_type_array))
  for(int i=0;i<(int)json_object_array_length(arr);i++)
   refresh_fullscreen(json_object_array_get_idx(arr,i),current,lvl+1);
}
static void update_state(void){
 refresh_workspaces();
 /* Preview must stay visible even if i3 reports fullscreen. When reservation
  * testing is enabled, i3 will still manage the dock and allocate its space. */
 for(int i=0;i<nmon;i++)mon[i].full=0;
 if(!preview_mode){
  json_object *tree=ipc_query(4,NULL);
  if(tree){refresh_fullscreen(tree,"",0);json_object_put(tree);}
 }
 for(int i=0;i<nmon;i++)if(mon[i].bar){
  if(mon[i].full||(overlay_bar&&!mon[i].peek)){ /* 1.9: auto-hidden */
   if(mon[i].full&&panel&&chosen_mon==i)close_panel();
   if(mon[i].mapped){XUnmapWindow(dpy,mon[i].bar);mon[i].mapped=0;}
  }else if(!mon[i].mapped){
   XMapRaised(dpy,mon[i].bar);mon[i].mapped=1;
  }
 }
 render_bars();
 if(debug_mode){XSync(dpy,False);for(int i=0;i<nmon;i++)if(mon[i].bar){
  XWindowAttributes a;
  if(XGetWindowAttributes(dpy,mon[i].bar,&a))
   fprintf(stderr,"i3-island: window-state %s map_state=%d expected_mapped=%d fullscreen=%d depth=%d geom=%dx%d+%d+%d\n",
    mon[i].name,a.map_state,mon[i].mapped,mon[i].full,a.depth,a.width,a.height,a.x,a.y);
 }}
}
static void event_i3(void){uint32_t type;json_object *o=ipc_receive(i3sub,&type);if(!o){close(i3sub);i3sub=-1;return;}if(type&I3_EVENT){int n=type&~I3_EVENT;if(n==3){close_panel();refresh_outputs();update_state();}else if(n==0||n==1||n==2||n==4||n==7)update_state();}json_object_put(o);}
static void connect_events(void){if(i3sub>=0)return;int fd=ipc_connect();if(fd<0)return;if(ipc_packet(fd,2,"[\"workspace\",\"window\",\"output\"]")){close(fd);return;}uint32_t type;json_object *ack=ipc_receive(fd,&type);int ok=jbool(ack,"success");if(ack)json_object_put(ack);if(type!=2||!ok){close(fd);return;}i3sub=fd;refresh_outputs();update_state();}
static void grab_xevent(void){while(XPending(dpy)){XEvent e;XNextEvent(dpy,&e);
 if(e.type==Expose){for(int i=0;i<nmon;i++){if(e.xexpose.window==mon[i].bar){render_bars();break;}if(e.xexpose.window==mon[i].pop){render_popup();break;}}}
 else if(e.type==VisibilityNotify){
   for(int i=0;i<nmon;i++)if(mon[i].clk&&e.xvisibility.window==mon[i].clk&&e.xvisibility.state!=VisibilityUnobscured)XRaiseWindow(dpy,mon[i].clk); /* 1.10 */
   for(int i=0;i<nmon;i++)if(e.xvisibility.window==mon[i].bar){
    if(debug_mode)fprintf(stderr,"i3-island: visibility %s state=%d full=%d mapped=%d\n",mon[i].name,e.xvisibility.state,mon[i].full,mon[i].mapped);
    if(((preview_mode && !reserve_mode)||overlay_bar) && !mon[i].full && e.xvisibility.state!=VisibilityUnobscured && now_ms()-last_stack_raise>1000){XRaiseWindow(dpy,mon[i].bar);last_stack_raise=now_ms();}
    break;
   }
 }
 else if(e.type==ButtonPress){for(int i=0;i<nmon;i++){if(mon[i].clk&&e.xbutton.window==mon[i].clk){notch_click(&mon[i],e.xbutton.x,(int)e.xbutton.button);break;}if(e.xbutton.window==mon[i].bar){bar_click(&mon[i],e.xbutton.x,e.xbutton.button);break;}if(e.xbutton.window==mon[i].pop){if(panel==12)l_click(e.xbutton.x,e.xbutton.y,(int)e.xbutton.button,e.xbutton.state);else pop_click(e.xbutton.x,e.xbutton.y,e.xbutton.button);break;}}}
 else if(e.type==KeyPress)key_event(&e.xkey);
 else if(conf.single&&(e.type==MotionNotify||e.type==LeaveNotify)){
  /* 1.1: pointing at the capsule unfolds it, leaving it folds it back */
  for(int i=0;i<nmon;i++){Monitor *m=&mon[i];int in=0;
   if((e.type==MotionNotify?e.xmotion.window:e.xcrossing.window)!=m->bar)continue;
   if(e.type==MotionNotify){
    XEvent more;while(XCheckTypedWindowEvent(dpy,m->bar,MotionNotify,&more))e=more;
    in=m->cap_w[1]&&e.xmotion.x>=m->cap_x[1]&&e.xmotion.x<m->cap_x[1]+m->cap_w[1];
   }else if(e.xcrossing.mode!=NotifyNormal)break;
   if(in!=m->expand){m->expand=in;render_bars_only(i);}
   break;}
 }
 }}
static void fonts_setup(void){
#ifdef HAVE_XFT
 /* 1.1.2: the same font as dwm Island (MesloLGM Nerd Font, 18 px in the
  * bar like dwm), Commit Mono only when Meslo is missing. */
 xft_small=XftFontOpenName(dpy,DefaultScreen(dpy),"MesloLGM Nerd Font,Commit Mono:pixelsize=17");
 xft_medium=XftFontOpenName(dpy,DefaultScreen(dpy),"MesloLGM Nerd Font,Commit Mono:pixelsize=20");
 xft_large=XftFontOpenName(dpy,DefaultScreen(dpy),"MesloLGM Nerd Font,Commit Mono:pixelsize=24");
 xft_bar_small=XftFontOpenName(dpy,DefaultScreen(dpy),"MesloLGM Nerd Font,Commit Mono:pixelsize=18");
 xft_bar_medium=XftFontOpenName(dpy,DefaultScreen(dpy),"MesloLGM Nerd Font,Commit Mono:pixelsize=24");
 xft_tiny[0]=XftFontOpenName(dpy,DefaultScreen(dpy),"MesloLGM Nerd Font,Commit Mono:pixelsize=14");
 xft_tiny[1]=XftFontOpenName(dpy,DefaultScreen(dpy),"MesloLGM Nerd Font,Commit Mono:pixelsize=18");
 for(int scale=0;scale<2;scale++)for(int k=0;k<3;k++){
   tag_fonts[scale][k]=find_tag_font(tag_codepoints[k],scale?22:17);
   if(!tag_fonts[scale][k])fprintf(stderr,
       "i3-island: varování: font bez ikony workspace U+%04X; zobrazím číslo\n",
       (unsigned)tag_codepoints[k]);
 }
 if(!xft_bar_small)xft_bar_small=XftFontOpenName(dpy,DefaultScreen(dpy),"monospace:size=16");
 if(!xft_bar_medium)xft_bar_medium=XftFontOpenName(dpy,DefaultScreen(dpy),"monospace:size=18");
 if(!xft_small)xft_small=XftFontOpenName(dpy,DefaultScreen(dpy),"monospace:size=13");
 if(!xft_medium)xft_medium=XftFontOpenName(dpy,DefaultScreen(dpy),"monospace:size=15");
 if(!xft_large)xft_large=XftFontOpenName(dpy,DefaultScreen(dpy),"monospace:size=18");
 if(xft_small&&xft_medium&&xft_large&&xft_bar_small&&xft_bar_medium)return;
#endif
 char **missing=NULL,*def=NULL;int count=0;const char *names[]={"-*-*-medium-r-normal--19-*-*-*-*-*-*-*","-*-*-medium-r-normal--16-*-*-*-*-*-*-*","fixed"};
 fontset=XCreateFontSet(dpy,names[1],&missing,&count,&def);if(missing)XFreeStringList(missing);
 missing=NULL;largefont=XCreateFontSet(dpy,names[0],&missing,&count,&def);if(missing)XFreeStringList(missing);
 if(!fontset){fontset=XCreateFontSet(dpy,names[2],&missing,&count,&def);if(missing)XFreeStringList(missing);}
 if(!largefont)largefont=fontset;
 if(!fontset){fixedfont=XLoadQueryFont(dpy,"fixed");if(fixedfont)XSetFont(dpy,gc,fixedfont->fid);}
}
static int choose_visual(void){XVisualInfo info;if(XMatchVisualInfo(dpy,DefaultScreen(dpy),32,TrueColor,&info)){visual=info.visual;depth=32;cmap=XCreateColormap(dpy,root,visual,AllocNone);use_argb=1;return 1;}visual=DefaultVisual(dpy,DefaultScreen(dpy));depth=DefaultDepth(dpy,DefaultScreen(dpy));cmap=DefaultColormap(dpy,DefaultScreen(dpy));return 0;}
int main(void){setlocale(LC_ALL,"");signal(SIGINT,on_signal);signal(SIGTERM,on_signal);signal(SIGPIPE,SIG_IGN);signal(SIGCHLD,SIG_IGN);
 preview_mode=getenv("I3_ISLAND_PREVIEW")&&strcmp(getenv("I3_ISLAND_PREVIEW"),"0")!=0;
 reserve_mode=getenv("I3_ISLAND_RESERVE")&&strcmp(getenv("I3_ISLAND_RESERVE"),"0")!=0;
 debug_mode=getenv("I3_ISLAND_DEBUG")&&strcmp(getenv("I3_ISLAND_DEBUG"),"0")!=0;
 dpy=XOpenDisplay(NULL);if(!dpy){fprintf(stderr,"i3-island: X11 DISPLAY není dostupný\n");return 1;}root=DefaultRootWindow(dpy);choose_visual();Pixmap gcbase=XCreatePixmap(dpy,root,1,1,(unsigned)depth);gc=XCreateGC(dpy,gcbase,0,NULL);XFreePixmap(dpy,gcbase);fonts_setup();socket_listen();connect_events();
 if(nmon==0){fprintf(stderr,"i3-island: nelze načíst výstupy i3 – spouštěj pouze v i3\n");if(lsock>=0){close(lsock);unlink(socket_path);}XCloseDisplay(dpy);return 1;}
 unsigned long last=now_ms(),reconnect=last;static char rx[8192];size_t rxlen=0;
 for(;running;){struct pollfd fds[5];int ct=0,idx_x=ct,idx_pl=-1;fds[ct++]=(struct pollfd){ConnectionNumber(dpy),POLLIN,0};int idx_ipc=-1,idx_listen=-1,idx_helper=-1;
 if(i3sub>=0){idx_ipc=ct;fds[ct++]=(struct pollfd){i3sub,POLLIN|POLLHUP,0};}
 if(lsock>=0){idx_listen=ct;fds[ct++]=(struct pollfd){lsock,POLLIN,0};}
 if(helper>=0){idx_helper=ct;fds[ct++]=(struct pollfd){helper,POLLIN|POLLHUP,0};}
 {int timeout=timer_state==1?240:900;
  if(morph_until){unsigned long nw=now_ms(),next=morph_frame+15;if(next>morph_until)next=morph_until;timeout=nw>=next?0:(int)(next-nw);}
  if(blob_wake){unsigned long nw=now_ms();int w=blob_wake>nw?(int)(blob_wake-nw):0;if(w<timeout)timeout=w;} /* 1.5: blink edge */
  if(overlay_bar&&timeout>100)timeout=100; /* 1.9: watch the top edge */
  if(overlay_bar&&pk_any()&&timeout>15)timeout=15; /* 2.1: notch frames */
  if(overlay_bar&&pop_mon>=0){ /* 2.1: popped notch frames */
   unsigned long d=now_ms()-pop_t0;
   int want=d<POP_IN_MS||d>=POP_IN_MS+POP_HOLD_MS?15:(int)(POP_IN_MS+POP_HOLD_MS-d);
   if(timeout<0||timeout>want)timeout=want;}
  if(kb_until&&timeout>25)timeout=25; /* 1.10.2: keyboard grab pending */
  if(live_until){unsigned long nw=now_ms();int w=live_until>nw?(int)(live_until-nw):0;if(w<timeout)timeout=w;} /* 2.0 */
  if(pl_fd>=0){idx_pl=ct;fds[ct++]=(struct pollfd){pl_fd,POLLIN|POLLHUP,0};}
  poll(fds,ct,timeout);}
 if(fds[idx_x].revents&POLLIN)grab_xevent();
 if(idx_ipc>=0&&(fds[idx_ipc].revents&(POLLIN|POLLHUP)))event_i3();
 if(idx_listen>=0&&(fds[idx_listen].revents&POLLIN)){int fd=accept(lsock,NULL,NULL);if(fd>=0){if(helper>=0)close(helper);helper=fd;set_nonblock(helper);rxlen=0;caffeine_state=0;render_bars();if(panel==12)l_resync();}}
 if(idx_helper>=0&&(fds[idx_helper].revents&(POLLIN|POLLHUP))){char buf[2048];ssize_t n=recv(helper,buf,sizeof buf,0);if(n<=0){close(helper);helper=-1;caffeine_state=0;render_bars();}else for(ssize_t i=0;i<n;i++){if(buf[i]=='\n'){rx[rxlen]=0;protocol_line(rx);rxlen=0;}else if(rxlen<sizeof rx-1)rx[rxlen++]=buf[i];else rxlen=0;}}
 unsigned long now=now_ms();
 /* 1.1: width glide frames (~60/s), the last one at the exact width */
 if(morph_until&&(now>=morph_until||now-morph_frame>=15)){int done=now>=morph_until;morph_frame=now;render_bars();if(done)morph_until=0;}
 if(blob_wake&&now>=blob_wake){blob_wake=0;render_bars();} /* 1.5: blink frame */
 ah_tick(); /* 1.9: auto-hide */
 if(idx_pl>=0&&(fds[idx_pl].revents&(POLLIN|POLLHUP)))pl_read();
 live_tick(); /* 2.0 */
 if(kb_until){if(now_ms()>kb_until)kb_until=0;else kb_grab();} /* 1.10.2 */
 if(now-last>=1000){time_t wall=time(NULL);struct tm t;localtime_r(&wall,&t);if(t.tm_min!=(int)last_minute){last_minute=(unsigned long)t.tm_min;render_bars();}last=now;}
 if(panel==8&&notice_until&&time(NULL)>=notice_until)close_panel();
 if(l_pending[0]&&!panel&&nmon>0){safe_copy(notice,sizeof notice,l_pending);notice_until=time(NULL)+l_pending_s;l_pending[0]=0;open_panel(8);}
 /* 1.0.26: say once when Alt+Space could not be grabbed (bound in i3) */
 if(ah_grab_failed==1&&!panel&&nmon>0){ah_grab_failed=2;snprintf(notice,sizeof notice,"Schování: %s už má jiný program",conf.hide_key);notice_until=time(NULL)+8;open_panel(8);}
 if(l_grab_failed==1&&!panel&&nmon>0){l_grab_failed=2;snprintf(notice,sizeof notice,"Spouštěč: %s už má jiný program",conf.key);notice_until=time(NULL)+8;open_panel(8);}
 if(i3sub<0&&now>=reconnect){connect_events();reconnect=now+3000;}
 }
 close_panel();for(int i=0;i<nmon;i++)destroy_monitor(&mon[i]);if(helper>=0)close(helper);if(i3sub>=0)close(i3sub);if(lsock>=0){close(lsock);unlink(socket_path);}if(gc)XFreeGC(dpy,gc);if(largefont&&largefont!=fontset)XFreeFontSet(dpy,largefont);if(fontset)XFreeFontSet(dpy,fontset);if(fixedfont)XFreeFont(dpy,fixedfont);
#ifdef HAVE_XFT
 if(xft_small)XftFontClose(dpy,xft_small);
 if(xft_medium)XftFontClose(dpy,xft_medium);
 if(xft_large)XftFontClose(dpy,xft_large);
 if(xft_bar_small)XftFontClose(dpy,xft_bar_small);
 if(xft_bar_medium)XftFontClose(dpy,xft_bar_medium);
 for(int scale=0;scale<2;scale++)for(int k=0;k<3;k++)
  if(tag_fonts[scale][k])XftFontClose(dpy,tag_fonts[scale][k]);
#endif
 XCloseDisplay(dpy);return 0;
}
