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
#include <time.h>
#include <unistd.h>
#include <poll.h>
#include "island-ui-model.h"
#include "i3-notes-target.h"
#include "island-czech-date.h"
#include <sys/socket.h>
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
static int capsule_radius(int height){return (height*39+50)/100;}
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
static unsigned long last_stack_raise=0;
static void close_panel(void);
static void open_day(void);

typedef struct {char name[64];int x,y,w,h,height,fontpx;Window bar,pop;
  int enabled,full,mapped,work[10],active_tag,tag_x[10],tag_w[10];
  char title[NAME_LEN],wsname[40],layout[24];int layout_x,layout_w,timer_x,notes_x,notes_w,weather_x,caffeine_x,caffeine_w,clock_x,bat_x;
  int meter_x[3],meter_w[3]; /* NET|CPU|RAM ring click targets (1.0.24) */
} Monitor;
static Monitor mon[MAX_MON];static int nmon=0;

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
static int ipc_connect(void){char path[256]={0};const char *env=getenv("I3SOCK");if(env&&*env)safe_copy(path,sizeof path,env);else {FILE *p=popen("i3 --get-socketpath 2>/dev/null","r");if(p){(void)fgets(path,sizeof path,p);pclose(p);path[strcspn(path,"\r\n")]=0;}}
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
static void helper_command(const char *cmd){char b[256];snprintf(b,sizeof b,"%s\n",cmd);helper_send(b);}
static void google_month_request(void){int y,m;month_of(month_delta,&y,&m);char cmd[100],key[12];snprintf(key,sizeof key,"%04d-%02d",y,m);if(!strcmp(marker_month,key)&&marker_state==2&&now_ms()-marker_loaded<300000UL)return;snprintf(marker_month,sizeof marker_month,"%.7s",key);marker_bits=0;marker_state=1;snprintf(cmd,sizeof cmd,"C|GCAL|MONTH|%s",key);helper_command(cmd);}
static void choose_day(int day){int y,m;month_of(month_delta,&y,&m);snprintf(google_date,sizeof google_date,"%04d-%02d-%02d",y,m,day);}

static void color(unsigned long c){XSetForeground(dpy,gc,c);}
static void fill(Drawable d,int x,int y,int w,int h,unsigned long c){if(w<1||h<1)return;color(c);XFillRectangle(dpy,d,gc,x,y,(unsigned)w,(unsigned)h);}
static void roundrect(Drawable d,int x,int y,int w,int h,int r,unsigned long c){if(w<1||h<1)return;if(r<0)r=0;if(r>w/2)r=w/2;if(r>h/2)r=h/2; if(r<1){fill(d,x,y,w,h,c);return;}color(c);XFillRectangle(dpy,d,gc,x+r,y,(unsigned)(w-2*r),(unsigned)h);XFillRectangle(dpy,d,gc,x,y+r,(unsigned)r,(unsigned)(h-2*r));XFillRectangle(dpy,d,gc,x+w-r,y+r,(unsigned)r,(unsigned)(h-2*r));XFillArc(dpy,d,gc,x,y,2*r,2*r,90*64,90*64);XFillArc(dpy,d,gc,x+w-2*r,y,2*r,2*r,0,90*64);XFillArc(dpy,d,gc,x,y+h-2*r,2*r,2*r,180*64,90*64);XFillArc(dpy,d,gc,x+w-2*r,y+h-2*r,2*r,2*r,270*64,90*64);}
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
static unsigned long ram_ink(int p){return p<0?MUTED:p<ISLAND_RAM_WARN?GREEN:p<ISLAND_RAM_CRIT?GOLD:RED;}
static unsigned long cpu_ink(int p){return p<0?MUTED:p<ISLAND_CPU_WARN?GREEN:p<ISLAND_CPU_CRIT?GOLD:RED;}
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
/* Log scale: idle = empty, ~10 kB/s = a quarter, ISLAND_NET_MAX_MBIT = full.
 * Linear would leave ordinary browsing invisible next to a 100 Mbit line. */
static int net_ring_pct(unsigned long long b){unsigned top=log2_256(1+(unsigned long long)ISLAND_NET_MAX_MBIT*125ULL);int p;if(b<200)return 0;p=top?(int)(100U*log2_256(1+b/1000)/top):0;return p<4?4:p>100?100:p;}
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
  if(colw*pc/100>=8)roundrect(d,x,y,colw*pc/100,26,6,pc>=ISLAND_CPU_CRIT?0xff5c2a26UL:pc>=ISLAND_CPU_WARN?0xff554820UL:BG2);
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
static void destroy_monitor(Monitor *m){if(m->pop){XDestroyWindow(dpy,m->pop);m->pop=0;}if(m->bar){XDestroyWindow(dpy,m->bar);m->bar=0;}}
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
static Window create_window(int x,int y,int w,int h,int dock){XSetWindowAttributes attr={0};attr.colormap=cmap;attr.border_pixel=0;attr.background_pixel=0;attr.event_mask=ExposureMask|ButtonPressMask|KeyPressMask|StructureNotifyMask|VisibilityChangeMask;attr.override_redirect=(!dock || (preview_mode && !reserve_mode))?True:False;
 Window win=XCreateWindow(dpy,root,x,y,(unsigned)w,(unsigned)h,0,depth,InputOutput,visual,CWColormap|CWBorderPixel|CWBackPixel|CWEventMask|CWOverrideRedirect,&attr);
 /* Exact Picom targeting without affecting other docks or app windows. */
 XClassHint hint={.res_name=dock?"i3-island":"i3-island-popup",.res_class="I3Island"};
 XSetClassHint(dpy,win,&hint);
 if(dock){
  /* Prevent the dock from stealing the focused i3 client used by layout IPC. */
  XWMHints wmh={0};wmh.flags=InputHint;wmh.input=False;XSetWMHints(dpy,win,&wmh);

  if(!preview_mode||reserve_mode){
   set_atom(win,"_NET_WM_WINDOW_TYPE","_NET_WM_WINDOW_TYPE_DOCK");
   reserve_top(win,x,y,w,h);
  }
  XStoreName(dpy,win,preview_mode?"i3-island preview":"i3-island dock");
 }else XStoreName(dpy,win,"i3-island popup");XMapRaised(dpy,win);return win;}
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
  m->enabled=1;m->mapped=1;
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
static void walk_tree(json_object *node,const char *workspace,int depthloop){if(!node||depthloop>64)return;const char *type=jstr(node,"type"),*current=workspace;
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
 for(int j=0;j<nmon;j++){memset(mon[j].work,0,sizeof mon[j].work);mon[j].active_tag=0;mon[j].title[0]=0;mon[j].wsname[0]=0;}
 int n=json_object_array_length(ws);for(int i=0;i<n;i++){json_object *w=json_object_array_get_idx(ws,i);int m=findmon(jstr(w,"output")),number=jnum(w,"num");if(m<0||number<1||number>9)continue;mon[m].work[number]=1;if(jbool(w,"visible")){mon[m].active_tag=number;safe_copy(mon[m].wsname,sizeof mon[m].wsname,jstr(w,"name"));}if(jbool(w,"focused"))chosen_mon=m;}
 json_object_put(ws);if(before!=chosen_mon&&panel)close_panel();json_object *tree=ipc_query(4,NULL);if(tree){walk_tree(tree,"",0);json_object_put(tree);}
 }
static void render_bars_only(int only){
 char date[40],clockstr[20],v[64];
 date_text(date,sizeof date,clockstr,sizeof clockstr);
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
  int left_x=4,pad=large?16:13,gap=large?24:19;
  int tag_min=large?25:20;
  int n=0,leftw=2*pad;
  for(int j=1;j<=9;j++)if(m->work[j]||m->active_tag==j){
   n++;
#ifdef HAVE_XFT
   int tw=tag_text_width(h,j);
   if(tw<tag_min)tw=tag_min;
   leftw+=tw;
#else
   leftw+=tag_min;
#endif
  }
  if(n>1)leftw+=gap*(n-1);
  if(leftw<2*pad+bar_px(16))leftw=2*pad+bar_px(16);
  roundrect(pix,left_x,0,leftw,h,capsule_radius(h),use_argb?PILL_GLASS:BG);
  int tx=left_x+pad;
  for(int j=1;j<=9;j++)if(m->work[j]||m->active_tag==j){
   int tw=tag_min;
#ifdef HAVE_XFT
   int measured=tag_text_width(h,j);if(measured>tw)tw=measured;
#endif
   m->tag_x[j]=tx;m->tag_w[j]=tw;
#ifdef HAVE_XFT
   tag_draw(pix,tx,0,tw,h,j,j==m->active_tag?GOLD:INK);
#else
   if(j==3)draw_folder_icon(pix,tx,0,tw,h,j==m->active_tag?GOLD:INK);
   else {
    char t[8];snprintf(t,sizeof t,"%d",j);
    textdraw(pix,tx,(h-25)/2,tw,t,j==m->active_tag?GOLD:INK,1,0);
   }
#endif
   tx+=tw+gap;
  }
  /* Three right-side groups with consistently scaled gaps, no blank space. */
  snprintf(v,sizeof v,battery_pct<0?"--%%":"%d%%",battery_pct);
  int pctw=text_width(v,0),datew=text_width(date,0),timew=text_width(clockstr,0);
  int sep_gap=large?16:13,sep_h=large?24:19;
  const int icon_w=25,icon_gap=8;
  /* NET | CPU | RAM rings + a separator come first in this capsule (1.0.24). */
  int ring_d=large?18:15,ring_gap=large?11:9,rings_w=3*ring_d+2*ring_gap;
  int rightw=2*pad+rings_w+icon_w+icon_gap+pctw+datew+timew+6*sep_gap+3;
  int rightx=m->w-rightw-4;
  if(rightx<leftw+50)rightx=leftw+50;
  roundrect(pix,rightx,0,rightw,h,capsule_radius(h),use_argb?PILL_GLASS:BG);
  unsigned long batc=battery_pct<0?MUTED:battery_charging?GREEN:battery_pct<=10?RED:battery_pct<=20?GOLD:INK;
  int p=rightx+pad;
  int ty=(h-23)/2;
#ifdef HAVE_XFT
 if(active_xft(0))ty=(h-active_xft(0)->height)/2-1;
#endif
  for(int k=0;k<3;k++){
   int rx=p+k*(ring_d+ring_gap);
   /* Click targets touch each other: half of the gap on either side. */
   m->meter_x[k]=k?rx-ring_gap/2:rightx;
   m->meter_w[k]=(k<2?rx+ring_d+(ring_gap+1)/2:rx+ring_d+sep_gap/2)-m->meter_x[k];
   meter_ring(pix,rx,h,ring_d,k,i==chosen_mon&&panel==11-k);
  }
  p+=rings_w+sep_gap;
  fill(pix,p,(h-sep_h)/2,1,sep_h,0xff504945UL);p+=1+sep_gap;
  int clock_from=p-sep_gap/2;
  battery_icon(pix,p,(h-13)/2,battery_pct,battery_charging,batc);
  p+=icon_w+icon_gap;
  textdraw(pix,p-4,ty,pctw+6,v,batc,0,0);p+=pctw+sep_gap;
  fill(pix,p,(h-sep_h)/2,1,sep_h,0xff504945UL);p+=1+sep_gap;
  textdraw(pix,p-4,ty,datew+6,date,MUTED,0,0);p+=datew+sep_gap;
  fill(pix,p,(h-sep_h)/2,1,sep_h,0xff504945UL);p+=1+sep_gap;
  textdraw(pix,p-4,ty,timew+6,clockstr,INK,0,0);
  m->clock_x=clock_from;m->bat_x=clock_from+sep_gap/2;
  /* The dynamic middle pill scales each interactive slot along with text. */
  char title[NAME_LEN];
  if(i==chosen_mon&&timer_state>0){
   const char *label=timer_mode==1?"Projekt":timer_mode==2?"Poradenství":"Vlastní";
   snprintf(title,sizeof title,"%s %s%02d:%02d",label,timer_state==2?"Pozast. ":"",
    timer_remaining/60,timer_remaining%60);
  }
  else safe_copy(title,sizeof title,*m->title?m->title:"i3");
  /* Leave a full buffer between window title and the weather pictogram. */
  int weather_gap=large?22:17,outer_gap=large?24:19;
  /* A 19px weather glyph needs padding on both sides, not a 19px slot. */
  const int layout_slot=bar_px(44),timer_slot=bar_px(18),notes_slot=bar_px(25),weather_slot=bar_px(25);
  const int caffeine_slot=bar_px(22),caffeine_gap=bar_px(5);
  const char *temperature=*weather_temp?weather_temp:"--";
  int temperature_w=text_width(temperature,0);
  IslandCenterGeometry cg=island_center_geometry_sized(m->w,
   left_x+leftw+outer_gap,rightx-outer_gap,
   text_width(title,0),temperature_w+caffeine_gap+caffeine_slot,pad,weather_gap,
   layout_slot,timer_slot+notes_slot,weather_slot,bar_px(18));
  int cx=cg.x,cw=cg.width;
  roundrect(pix,cx,0,cw,h,capsule_radius(h),use_argb?PILL_GLASS:BG);
  int inner=cx+pad;
  m->layout_x=inner;m->layout_w=bar_px(34);
  layout_icon(pix,inner+bar_px(6),(h-bar_px(17))/2,m->layout,GOLD);
  m->timer_x=inner+layout_slot;
  /* Center the stopwatch within its existing click target; never extend into
   * the adjacent notes button, including on the smaller external display. */
  int stopwatch_d=large?20:16;
  stopwatch_icon(pix,m->timer_x+(timer_slot-stopwatch_d)/2,
   (h-(stopwatch_d+4))/2,stopwatch_d,
   timer_state==1&&i==chosen_mon?GREEN:timer_state==2&&i==chosen_mon?GOLD:MUTED);
  m->notes_x=m->timer_x+timer_slot;
  m->notes_w=notes_slot;
  draw_notes_icon(pix,m->notes_x,0,notes_slot,h,GOLD);
  int title_x=m->notes_x+notes_slot;
  char fitted_title[NAME_LEN];
  fit_title(title,cg.title_width,fitted_title,sizeof fitted_title);
  textdraw(pix,title_x,ty,cg.title_width,fitted_title,
   timer_state==1&&i==chosen_mon?GREEN:INK,0,0);
  int wx=title_x+cg.title_width+weather_gap;
  m->weather_x=wx-weather_gap/2;
  weather_icon_bar(pix,wx+bar_px(4),(h-24)/2,weather_code);
  textdraw(pix,wx+weather_slot,ty,temperature_w+6,temperature,BLUE,1,0);
  m->caffeine_x=wx+weather_slot+temperature_w+6+caffeine_gap;
  m->caffeine_w=caffeine_slot;
  caffeine_icon(pix,m->caffeine_x,0,caffeine_slot,h,caffeine_state);
  XCopyArea(dpy,pix,m->bar,gc,0,0,(unsigned)m->w,(unsigned)h,0,0);
  if(preview_mode&&!reserve_mode)XRaiseWindow(dpy,m->bar);
#ifdef HAVE_XFT
  if(xdraw){XftDrawDestroy(xdraw);xdraw=NULL;}
  bar_drawing=0;
#endif
  XFreePixmap(dpy,pix);
 }
 XFlush(dpy);
}
static void render_bars(void){render_bars_only(-1);}
static int popup_w(Monitor *m){return panel_large(m->height)?510:440;}
static int popup_h(int p){return p==1?408:p==2?242:p==3?315:p==4?350:p==5?218:p==6?445:p==7?415:p==8?115:p==9?392:p==10?342+cpu_rows()*28:p==11?332:160;}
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
/* The helper scans /proc for top programs only while that panel is open. */
static void meter_switch(int from,int to){
 if(from==9&&to!=9)helper_command("C|RAM|CLOSE");
 if(from==10&&to!=10)helper_command("C|CPU|CLOSE");
 if(to==9&&from!=9){ram_top_count=-1;helper_command("C|RAM|OPEN");}
 if(to==10&&from!=10){cpu_top_count=-1;helper_command("C|CPU|OPEN");}
}
static void close_panel(void){meter_switch(panel,0);if(panel==5)XUngrabKeyboard(dpy,CurrentTime);for(int i=0;i<nmon;i++)if(mon[i].pop){XDestroyWindow(dpy,mon[i].pop);mon[i].pop=0;}panel=0;scroll=0;}
static void open_panel(int p){if(nmon<1)return;meter_switch(panel,p);if(panel==5)XUngrabKeyboard(dpy,CurrentTime);for(int i=0;i<nmon;i++)if(mon[i].pop){XDestroyWindow(dpy,mon[i].pop);mon[i].pop=0;}
 panel=p;scroll=0;Monitor *m=&mon[chosen_mon];int w=popup_w(m),h=popup_h(p);
 /* RAM/CPU/network details hang under the right capsule, the rest centred. */
 m->pop=create_window(p>=9&&p<=11?m->x+m->w-w-4:m->x+(m->w-w)/2,m->y+m->height,w,h,0);XRaiseWindow(dpy,m->pop);
 if(p==5){input_minutes[0]=0;XSetInputFocus(dpy,m->pop,RevertToPointerRoot,CurrentTime);XGrabKeyboard(dpy,m->pop,True,GrabModeAsync,GrabModeAsync,CurrentTime);}render_popup();}
static void start_calendar(void){time_t t=time(NULL);struct tm tm;localtime_r(&t,&tm);month_delta=0;selected_day=tm.tm_mday;google_month_request();open_panel(1);}
static void open_day(void){if(selected_day<1)return;choose_day(selected_day);nev=0;google_status=1;char cmd[80];snprintf(cmd,sizeof cmd,"C|GCAL|DAY|%s",google_date);helper_command(cmd);open_panel(6);}
static void open_choices(void){google_status=1;helper_command("C|GCAL|LIST");open_panel(7);}
static void save_choices(void){uint64_t bits=0;for(int i=0;i<ncals&&i<40;i++)if(cals[i].checked)bits|=1ULL<<i;char b[100];snprintf(b,sizeof b,"C|GCAL|SAVE|%llx",(unsigned long long)bits);helper_command(b);save_pending=1;google_status=1;marker_state=0;marker_month[0]=0;render_popup();}
static void timer_click(int minutes){char b[80];snprintf(b,sizeof b,"C|CUSTOM|%d",minutes);helper_command(b);timer_mode=3;timer_state=1;timer_remaining=minutes*60;timer_total=timer_remaining;open_panel(4);}
static void timer_select(int mode){char b[80];snprintf(b,sizeof b,"C|MODE|%d",mode);helper_command(b);timer_mode=mode;timer_state=1;timer_phase=0;timer_remaining=50*60;timer_total=timer_remaining;open_panel(4);}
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
static int popup_family(int p){
 if(p==1||p==6||p==7)return 1; /* month / day / calendars */
 if(p==2)return 2;             /* forecast */
 if(p==3||p==4||p==5)return 3; /* timer / running / custom */
 if(p>=9&&p<=11)return p-5;   /* RAM 4 / CPU 5 / network 6 */
 return 0;
}
static void bar_click(Monitor *m,int x,int button){
 if(button!=1&&button!=3)return;
 int idx=(int)(m-mon);
 /* Cycle the *actual* layout via i3, not a possibly stale label.
  * Right click reflows existing split containers, rather than merely marking
  * the next new window's split orientation. */
 if(x>=m->layout_x&&x<m->layout_x+m->layout_w){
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
 for(int j=1;j<=9;j++)if(m->tag_w[j]&&x>=m->tag_x[j]&&x<m->tag_x[j]+m->tag_w[j]){
  if(panel)close_panel();
  char cmd[80];snprintf(cmd,sizeof cmd,"workspace number %d",j);
  ipc_command(cmd);return;
 }
 for(int k=0;k<3;k++)if(m->meter_w[k]&&x>=m->meter_x[k]&&x<m->meter_x[k]+m->meter_w[k]){
  int p=11-k; /* NET 11, CPU 10, RAM 9 */
  if(opened_family==popup_family(p))close_panel();else open_panel(p);
  render_bars();return;
 }
 if(x>=m->clock_x){if(opened_family==1)close_panel();else start_calendar();return;}
 if(x>=m->notes_x&&x<m->notes_x+m->notes_w){
  if(panel)close_panel();
  launch_quick_notes(m);
  return;
 }
 if(x>=m->timer_x-7&&x<m->notes_x){if(opened_family==3)close_panel();else open_panel(timer_state?4:3);return;}
 if(x>=m->caffeine_x&&x<m->caffeine_x+m->caffeine_w){
  if(caffeine_state!=2){helper_command("C|CAFFEINE|TOGGLE");}
  return;
 }
 if(x>=m->weather_x&&x<m->caffeine_x){if(opened_family==2)close_panel();else open_panel(2);return;}
 /* Clicking non-interactive space also dismisses an expanded panel. */
 if(panel)close_panel();
}
static void key_event(XKeyEvent *ke){if(panel!=5)return;KeySym sym=NoSymbol;char str[64];int n=XLookupString(ke,str,sizeof str,&sym,NULL);if(sym==XK_Escape){open_panel(3);return;}if(sym==XK_Return||sym==XK_KP_Enter){int val=atoi(input_minutes);if(val>=1&&val<=720)timer_click(val);return;}
 int len=strlen(input_minutes);if(sym==XK_BackSpace){if(len)input_minutes[len-1]=0;render_popup();return;}
 /* XLookupString handles active CZ layout and Shift, plus keypad digits. */
 for(int i=0;i<n;i++){if(str[i]>='0'&&str[i]<='9'&&len<3){input_minutes[len++]=str[i];input_minutes[len]=0;}}
 if(sym>=XK_KP_0&&sym<=XK_KP_9&&n==0&&len<3){input_minutes[len++]=(char)('0'+sym-XK_KP_0);input_minutes[len]=0;}render_popup();}
static void decode(char *dest,size_t cap,const char *src){size_t n=0;for(size_t i=0;src&&src[i]&&n+1<cap;i++){if(src[i]=='%'&&src[i+1]&&src[i+2]){if(src[i+1]=='7'&&src[i+2]=='C'){dest[n++]='|';i+=2;continue;}if(src[i+1]=='2'&&src[i+2]=='5'){dest[n++]='%';i+=2;continue;}}dest[n++]=src[i];}dest[n]=0;}
static void protocol_line(const char *src){char copy[8192];snprintf(copy,sizeof copy,"%s",src);
 if(!strncmp(copy,"T|",2)){
  int t=0,rem=0,total=0,mode=0,phase=0;
  unsigned long long dw=0,db=0,aw=0,ab=0;
  int n=sscanf(copy+2,"%d|%d|%d|%d|%d|%llu|%llu|%llu|%llu",
    &t,&rem,&total,&mode,&phase,&dw,&db,&aw,&ab);
  if(n>=3){timer_state=t;timer_remaining=rem;timer_total=total;
   if(n==9){timer_mode=mode;timer_phase=phase;timer_today_work=dw;timer_today_break=db;
    timer_all_work=aw;timer_all_break=ab;
    if(!mode && panel==4)open_panel(3);
   }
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
 if(!strncmp(copy,"N|",2)){if(caffeine_state==1)return;int critical,duration;char message[200];if(sscanf(copy+2,"%d|%d|%199[^\n]",&critical,&duration,message)==3){if(!panel||critical){safe_copy(notice,sizeof notice,message);notice_until=time(NULL)+duration;open_panel(8);}}return;}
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
  if(mon[i].full){
   if(panel&&chosen_mon==i)close_panel();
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
   for(int i=0;i<nmon;i++)if(e.xvisibility.window==mon[i].bar){
    if(debug_mode)fprintf(stderr,"i3-island: visibility %s state=%d full=%d mapped=%d\n",mon[i].name,e.xvisibility.state,mon[i].full,mon[i].mapped);
    if(preview_mode && !reserve_mode && !mon[i].full && e.xvisibility.state!=VisibilityUnobscured && now_ms()-last_stack_raise>1000){XRaiseWindow(dpy,mon[i].bar);last_stack_raise=now_ms();}
    break;
   }
 }
 else if(e.type==ButtonPress){for(int i=0;i<nmon;i++){if(e.xbutton.window==mon[i].bar){bar_click(&mon[i],e.xbutton.x,e.xbutton.button);break;}if(e.xbutton.window==mon[i].pop){pop_click(e.xbutton.x,e.xbutton.y,e.xbutton.button);break;}}}
 else if(e.type==KeyPress)key_event(&e.xkey);
 }}
#ifdef HAVE_XFT
/* 1.0.25: ~/.config/i3-island/vzhled.conf, řádek "pismo = 80" (procenta 50–150)
 * zmenší/zvětší všechna písma Islandu na tomto počítači. Čte se při startu;
 * bez souboru zůstává 100 %. Šířky kapslí se počítají z textu, výška panelu ne. */
static int font_pct=100;
static void appearance_load(void){const char *x=getenv("XDG_CONFIG_HOME"),*h=getenv("HOME");char p[512],l[256];int v;
 if(x&&*x)snprintf(p,sizeof p,"%s/i3-island/vzhled.conf",x);else if(h&&*h)snprintf(p,sizeof p,"%s/.config/i3-island/vzhled.conf",h);else return;
 FILE *f=fopen(p,"r");if(!f)return;
 while(fgets(l,sizeof l,f)){char *s=l;while(*s==' '||*s=='\t')s++;if(*s=='#')continue;
  if(sscanf(s,"pismo = %d",&v)==1){if(v>=50&&v<=150)font_pct=v;else fprintf(stderr,"i3-island: vzhled.conf: pismo musí být 50–150, používám 100\n");}}
 fclose(f);}
/* "Rodina:size=N" → stejná rodina s velikostí N·pismo/100. */
static const char *fname(const char *spec){static char b[96];const char *p=strstr(spec,":size=");
 if(!p||font_pct==100)return spec;
 snprintf(b,sizeof b,"%.*s:size=%.1f",(int)(p-spec),spec,atof(p+6)*font_pct/100.0);return b;}
#endif
static void fonts_setup(void){
#ifdef HAVE_XFT
 appearance_load();
 xft_small=XftFontOpenName(dpy,DefaultScreen(dpy),fname("Commit Mono:size=13"));
 xft_medium=XftFontOpenName(dpy,DefaultScreen(dpy),fname("Commit Mono:size=15"));
 xft_large=XftFontOpenName(dpy,DefaultScreen(dpy),fname("Commit Mono:size=18"));
 xft_bar_small=XftFontOpenName(dpy,DefaultScreen(dpy),fname("Commit Mono:size=16"));
 xft_bar_medium=XftFontOpenName(dpy,DefaultScreen(dpy),fname("Commit Mono:size=18"));
 for(int scale=0;scale<2;scale++)for(int k=0;k<3;k++){
   tag_fonts[scale][k]=find_tag_font(tag_codepoints[k],(scale?22:17)*font_pct/100);
   if(!tag_fonts[scale][k])fprintf(stderr,
       "i3-island: varování: font bez ikony workspace U+%04X; zobrazím číslo\n",
       (unsigned)tag_codepoints[k]);
 }
 if(!xft_bar_small)xft_bar_small=XftFontOpenName(dpy,DefaultScreen(dpy),fname("monospace:size=16"));
 if(!xft_bar_medium)xft_bar_medium=XftFontOpenName(dpy,DefaultScreen(dpy),fname("monospace:size=18"));
 if(!xft_small)xft_small=XftFontOpenName(dpy,DefaultScreen(dpy),fname("monospace:size=13"));
 if(!xft_medium)xft_medium=XftFontOpenName(dpy,DefaultScreen(dpy),fname("monospace:size=15"));
 if(!xft_large)xft_large=XftFontOpenName(dpy,DefaultScreen(dpy),fname("monospace:size=18"));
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
 for(;running;){struct pollfd fds[4];int ct=0,idx_x=ct;fds[ct++]=(struct pollfd){ConnectionNumber(dpy),POLLIN,0};int idx_ipc=-1,idx_listen=-1,idx_helper=-1;
 if(i3sub>=0){idx_ipc=ct;fds[ct++]=(struct pollfd){i3sub,POLLIN|POLLHUP,0};}
 if(lsock>=0){idx_listen=ct;fds[ct++]=(struct pollfd){lsock,POLLIN,0};}
 if(helper>=0){idx_helper=ct;fds[ct++]=(struct pollfd){helper,POLLIN|POLLHUP,0};}
 poll(fds,ct,timer_state==1?240:900);
 if(fds[idx_x].revents&POLLIN)grab_xevent();
 if(idx_ipc>=0&&(fds[idx_ipc].revents&(POLLIN|POLLHUP)))event_i3();
 if(idx_listen>=0&&(fds[idx_listen].revents&POLLIN)){int fd=accept(lsock,NULL,NULL);if(fd>=0){if(helper>=0)close(helper);helper=fd;set_nonblock(helper);rxlen=0;caffeine_state=0;render_bars();}}
 if(idx_helper>=0&&(fds[idx_helper].revents&(POLLIN|POLLHUP))){char buf[2048];ssize_t n=recv(helper,buf,sizeof buf,0);if(n<=0){close(helper);helper=-1;caffeine_state=0;render_bars();}else for(ssize_t i=0;i<n;i++){if(buf[i]=='\n'){rx[rxlen]=0;protocol_line(rx);rxlen=0;}else if(rxlen<sizeof rx-1)rx[rxlen++]=buf[i];else rxlen=0;}}
 unsigned long now=now_ms();
 if(now-last>=1000){time_t wall=time(NULL);struct tm t;localtime_r(&wall,&t);if(t.tm_min!=(int)last_minute){last_minute=(unsigned long)t.tm_min;render_bars();}last=now;}
 if(panel==8&&notice_until&&time(NULL)>=notice_until)close_panel();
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
