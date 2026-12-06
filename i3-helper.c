/* Dynamic Island helper: asynchronous weather/update/network polling, persistent
 * monotonic work timer and XKB layout notifications.
 * No network or external command runs in the i3 X11 event loop.
 */
#define _DEFAULT_SOURCE
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <fcntl.h>
#include <poll.h>
#include <limits.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <dirent.h>
#include <linux/netlink.h>
#include <linux/rtnetlink.h>
#include <X11/Xlib.h>
#include <X11/XKBlib.h>

static volatile sig_atomic_t running=1;
static void stop(int sig) {(void)sig;running=0;}
static uint64_t clockms(clockid_t id) {
 struct timespec ts;
 return clock_gettime(id,&ts)==0?(uint64_t)ts.tv_sec*1000+ts.tv_nsec/1000000:0;
}
static uint64_t nowms(void) {return clockms(CLOCK_MONOTONIC);}
static uint64_t suspend_offset(void) {return clockms(CLOCK_BOOTTIME)-nowms();}
static uint64_t realtime_ms(void) {return clockms(CLOCK_REALTIME);}
static const char *sockpath(void) {
 static char path[108];
 const char *custom=getenv("I3_ISLAND_SOCKET"),*xdg=getenv("XDG_RUNTIME_DIR");
 if(custom && *custom && strlen(custom)<sizeof path) {snprintf(path,sizeof path,"%s",custom);return path;}
 if(xdg && *xdg && strlen(xdg)<64) snprintf(path,sizeof path,"%s/i3-island.sock",xdg);
 else snprintf(path,sizeof path,"/tmp/i3-island-%lu.sock",(unsigned long)getuid());
 return path;
}
static int connect_island(void) {
 int fd=socket(AF_UNIX,SOCK_STREAM,0);struct sockaddr_un a;
 if(fd<0)return -1;
 memset(&a,0,sizeof a);a.sun_family=AF_UNIX;
 snprintf(a.sun_path,sizeof a.sun_path,"%s",sockpath());
 if(connect(fd,(struct sockaddr*)&a,sizeof a)<0){close(fd);return -1;}
 fcntl(fd,F_SETFL,fcntl(fd,F_GETFL,0)|O_NONBLOCK);
 return fd;
}
static int send_line(int fd,const char *line) {
 ssize_t n;size_t length;
 if(fd<0)return -1;
 length=strlen(line);
 n=send(fd,line,length,MSG_DONTWAIT|MSG_NOSIGNAL);
 return n==(ssize_t)length?0:-1;
}
static void notify(int fd,int critical,int seconds,const char *message) {
 char buf[300];
 snprintf(buf,sizeof buf,"N|%d|%d|%s\n",critical,seconds,message);
 (void)send_line(fd,buf);
}
static void read_boot_id(char *dest,size_t cap) {
 FILE *f=fopen("/proc/sys/kernel/random/boot_id","r");
 if(f && fgets(dest,cap,f)) dest[strcspn(dest,"\n")]=0;
 else snprintf(dest,cap,"unknown");
 if(f)fclose(f);
}
static const char *timer_filepath(void) {
 static char path[PATH_MAX];char parent[PATH_MAX],base[PATH_MAX];
 const char *state=getenv("XDG_STATE_HOME"),*home=getenv("HOME");
 if(state && *state && strlen(state)<PATH_MAX-80) snprintf(base,sizeof base,"%s",state);
 else snprintf(base,sizeof base,"%s/.local/state",home&&*home?home:"/tmp");
 if(strlen(base)+sizeof("/i3-island/timer.state")>=sizeof parent)
   return "/tmp/i3-island-timer-invalid-path";
 snprintf(parent,sizeof parent,"%s/i3-island",base);
 /* Directory permissions are private, and file is never used as code. */
 if(home && *home && (!state || !*state)) {
   char p[PATH_MAX];snprintf(p,sizeof p,"%s/.local",home);mkdir(p,0700);
 }
 /* XDG_STATE_HOME may be defined but not yet created. */
 mkdir(base,0700);
 mkdir(parent,0700);
 if(strlen(parent)+sizeof("/timer.state")>=sizeof path)
   return "/tmp/i3-island-timer-invalid-path";
 snprintf(path,sizeof path,"%s/timer.state",parent);
 return path;
}
#include "island-worktimer.h"
#include "island-conf.h"
static int sound_enabled=1;
static pid_t sound_pid=0;
static const char *sound_settings_path(void) {
 static char path[PATH_MAX];
 const char *timerfile=timer_filepath();
 if(strlen(timerfile)+sizeof(".sound")>=sizeof path)return "/tmp/i3-island-invalid-sound-settings";
 snprintf(path,sizeof path,"%s.sound",timerfile);
 return path;
}
static void sound_save(void) {
 int fd=open(sound_settings_path(),O_WRONLY|O_CREAT|O_TRUNC|O_NOFOLLOW,0600);
 if(fd>=0){char v=sound_enabled?'1':'0';(void)write(fd,&v,1);close(fd);}
}
static void sound_load(void) {
 char c;int fd=open(sound_settings_path(),O_RDONLY|O_NOFOLLOW);
 if(fd>=0){if(read(fd,&c,1)==1 && (c=='0'||c=='1'))sound_enabled=(c=='1');close(fd);}
}
static void sound_send(int fd) {
 char buf[12];snprintf(buf,sizeof buf,"S|%d\n",sound_enabled);(void)send_line(fd,buf);
}
/* A player is launched only when a timer completes. Nothing polls audio. */
static void sound_play(void) {
 const char *home=getenv("HOME"),*data=getenv("XDG_DATA_HOME");
 const char *override=getenv("I3_ISLAND_TIMER_SOUND");
 char path[PATH_MAX];pid_t pid;
 if(!sound_enabled || sound_pid>0)return;
 if(override && *override && strlen(override)<sizeof path)
   snprintf(path,sizeof path,"%s",override);
 else if(data && *data && strlen(data)<sizeof path-40)
   snprintf(path,sizeof path,"%s/i3-island/timer-done.wav",data);
 else if(home && *home && strlen(home)<sizeof path-60)
   snprintf(path,sizeof path,"%s/.local/share/i3-island/timer-done.wav",home);
 else return;
 if(access(path,R_OK)!=0)return;
 pid=fork();
 if(pid<0)return;
 if(pid==0) {
   int null=open("/dev/null",O_RDWR);
   if(null>=0){dup2(null,STDIN_FILENO);dup2(null,STDOUT_FILENO);dup2(null,STDERR_FILENO);if(null>2)close(null);}
   execlp("pw-play","pw-play",path,(char*)NULL);
   execlp("paplay","paplay",path,(char*)NULL);
   execlp("aplay","aplay","-q",path,(char*)NULL);
   _exit(127);
 }
 sound_pid=pid;
}

static void timer_send(int fd,uint64_t now) {
 char line[256],date[11];uint64_t worktoday=0,btoday=0,workall=0,ball=0;
 int mode=wt.active,state=mode?(wt.running?1:2):0;
 uint64_t left=mode?wt.mode[mode].left:0;
 uint64_t total=mode?(mode==3?wt.mode[3].custom_total:wt_phase_length(wt.mode[mode].phase)):0;
 if(mode==1||mode==2){wt_day_of(realtime_ms(),date);wt_totals(mode,date,&worktoday,&btoday);wt_totals(mode,NULL,&workall,&ball);}
 snprintf(line,sizeof line,"T|%d|%llu|%llu|%d|%d|%llu|%llu|%llu|%llu\n",state,
  (unsigned long long)((left+999)/1000),(unsigned long long)((total+999)/1000),mode,
  mode?wt.mode[mode].phase:0,(unsigned long long)(worktoday/1000),(unsigned long long)(btoday/1000),
  (unsigned long long)(workall/1000),(unsigned long long)(ball/1000));
 (void)send_line(fd,line);
 (void)now;
}
/* Caffeine is a supervised sidecar; the helper never blocks X11 or timers.
 * It must own its inhibitor lifetime and undo all X11 / Dunst changes even
 * when island-helper disappears (the sidecar checks its parent PID). */
typedef struct {pid_t pid;int readfd;int enabled;int stopping;char line[240];size_t used;} Caffeine;
static Caffeine caffeine={.pid=0,.readfd=-1,.enabled=0,.stopping=0};
static void caffeine_send(int fd) {
  char line[16];snprintf(line,sizeof line,"F|%d\n",caffeine.pid>0?(caffeine.enabled?1:2):0);
  (void)send_line(fd,line);
}
static const char *caffeine_script(const char *argv0,char *dest,size_t cap) {
  const char *override=getenv("I3_ISLAND_CAFFEINE_SCRIPT"),*slash;
  if(override && *override)return override;
  slash=strrchr(argv0,'/');
  if(slash && (size_t)(slash-argv0)+sizeof("/caffeine-session.py")<cap) {
    size_t n=(size_t)(slash-argv0);memcpy(dest,argv0,n);dest[n]=0;
    strcat(dest,"/caffeine-session.py");return dest;
  }
  return "caffeine-session.py";
}
static void caffeine_start(int fd,const char *script) {
  int pipefd[2];pid_t pid;
  if(caffeine.pid>0 || pipe(pipefd)<0) return;
  pid=fork();
  if(pid<0){close(pipefd[0]);close(pipefd[1]);notify(fd,1,5,"Caffeine: nelze spustit");return;}
  if(pid==0){
    close(pipefd[0]);
    if(fd>=0)close(fd);
    if(dup2(pipefd[1],STDOUT_FILENO)<0)_exit(127);
    close(pipefd[1]);
    execlp("python3","python3",script,(char*)NULL);
    _exit(127);
  }
  close(pipefd[1]);fcntl(pipefd[0],F_SETFL,fcntl(pipefd[0],F_GETFL,0)|O_NONBLOCK);
  caffeine.pid=pid;caffeine.readfd=pipefd[0];caffeine.enabled=0;
  caffeine.stopping=0;caffeine.used=0;
  caffeine_send(fd);
}
static void caffeine_stop(void) {
  if(caffeine.pid>0 && !caffeine.stopping){caffeine.stopping=1;kill(caffeine.pid,SIGTERM);}
}
static void caffeine_tick(int fd) {
  char buf[192];ssize_t n;
  if(caffeine.readfd>=0){
    while((n=read(caffeine.readfd,buf,sizeof buf))>0){
      for(ssize_t j=0;j<n;j++){
        if(buf[j]=='\n'){
          caffeine.line[caffeine.used]=0;
          if(!strcmp(caffeine.line,"READY") && !caffeine.stopping){
            caffeine.enabled=1;caffeine_send(fd);
          }else if(!strncmp(caffeine.line,"ERROR|",6)){
            caffeine.enabled=0;caffeine_send(fd);
            notify(fd,1,6,caffeine.line+6);
            caffeine_stop();
          }
          caffeine.used=0;
        }else if(caffeine.used<sizeof caffeine.line-1)caffeine.line[caffeine.used++]=buf[j];
        else caffeine.used=0;
      }
    }
  }
  if(caffeine.pid>0){
    int status=0;pid_t ended=waitpid(caffeine.pid,&status,WNOHANG);
    if(ended==caffeine.pid || (ended<0 && errno==ECHILD)){
      if(caffeine.readfd>=0)close(caffeine.readfd);
      caffeine.pid=0;caffeine.readfd=-1;caffeine.enabled=0;
      caffeine.stopping=0;caffeine.used=0;
      caffeine_send(fd);
    }
  }
}

/* timer.conf is watched by mtime/size/inode; edits apply without a restart. */
typedef struct {int exists;long long mtime_s,mtime_ns,size,ino;} ConfStamp;
static ConfStamp conf_stamp={-1,0,0,0,0};
static int conf_changed_at(const char *path,ConfStamp *stamp){
 struct stat st;ConfStamp now={0,0,0,0,0};
 if(*path&&stat(path,&st)==0){now.exists=1;now.mtime_s=(long long)st.st_mtim.tv_sec;
  now.mtime_ns=(long long)st.st_mtim.tv_nsec;now.size=(long long)st.st_size;now.ino=(long long)st.st_ino;}
 if(now.exists==stamp->exists&&now.mtime_s==stamp->mtime_s&&now.mtime_ns==stamp->mtime_ns&&
    now.size==stamp->size&&now.ino==stamp->ino)return 0;
 *stamp=now;return 1;
}
static int conf_changed(const char *path){return conf_changed_at(path,&conf_stamp);}
/* island.conf (1.0.25): which modules are shown. i3-island parses the same
 * file itself (island-conf.h); the helper only needs to know which data
 * sources to run, tells the UI to re-read it and reports mistakes. */
static IslandConf hconf;
static ConfStamp island_stamp={-1,0,0,0,0};
static int island_conf_exists=0;
static void island_conf_notice(int fd,int announce){
 char msg[220];
 if(hconf.errors){
  /* Short enough for the notice line: first problem + how many more. */
  if(hconf.errors==1)snprintf(msg,sizeof msg,"island.conf: %s",hconf.first);
  else snprintf(msg,sizeof msg,"island.conf: %s, +%d další",hconf.first,hconf.errors-1);
  notify(fd,1,8,msg);
 } else if(announce&&island_conf_exists)notify(fd,0,3,"Rozložení ostrůvku načteno");
}
/* Returns 1 when the file changed since the last call. */
static int island_conf_reload(int fd,int announce){
 char path[PATH_MAX];island_conf_path(path,sizeof path);
 if(!conf_changed_at(path,&island_stamp))return 0;
 island_conf_defaults(&hconf,70,85,60,85,100);
 island_conf_exists=island_conf_load(&hconf,path);
 if(fd>=0){(void)send_line(fd,"K|RELOAD\n");island_conf_notice(fd,announce);}
 return 1;
}
static void conf_describe(char *dst,size_t cap){
 int w=(int)(wtc.work_ms/60000),b=(int)(wtc.break_ms/60000),l=(int)(wtc.last_break_ms/60000);
 if(l==b)snprintf(dst,cap,"%d× %d min práce / %d min pauza",wtc.rounds,w,b);
 else snprintf(dst,cap,"%d× %d min práce / %d min pauza, poslední %d min",wtc.rounds,w,b,l);
}
static int conf_errors=0; /* invalid lines in the last loaded timer.conf */
static void conf_error_notice(int fd){
 if(!conf_errors)return;
 char msg[160];snprintf(msg,sizeof msg,"timer.conf: neplatné řádky (%d) – použity výchozí hodnoty",conf_errors);
 notify(fd,1,8,msg);
}
/* Returns 1 if the timer state changed and should be saved/sent. */
static int conf_reload(int fd,int announce){
 char path[PATH_MAX];wt_config_path(path,sizeof path);
 if(!conf_changed(path))return 0;
 WTConfig c;int errors=0;wt_config_parse(path,&c,&errors);conf_errors=errors;
 int changed=wt_config_apply(&c);
 if(announce||errors){
  char msg[200],desc[120];conf_describe(desc,sizeof desc);
  const char *what=errors==1?"neplatný řádek ignorován":errors<5?"neplatné řádky ignorovány":"neplatných řádků ignorováno";
  if(errors)snprintf(msg,sizeof msg,"timer.conf: %d %s – %s",errors,what,desc);
  else snprintf(msg,sizeof msg,"Časovač: %s",desc);
  notify(fd,errors?1:0,errors?8:4,msg);
 }
 return changed;
}
static void timer_command(const char *command,int fd,uint64_t now) {
 int mins=0,mode=0;uint64_t wall=realtime_ms();
 if(!strcmp(command,"C|SOUND|0") || !strcmp(command,"C|SOUND|1")) {
   sound_enabled=command[8]=='1';sound_save();sound_send(fd);return;
 }
 if(sscanf(command,"C|MODE|%d",&mode)==1 && (mode==1||mode==2))wt_select(mode,now,wall);
 else if((sscanf(command,"C|CUSTOM|%d",&mins)==1||sscanf(command,"C|START|%d",&mins)==1) && mins>=1&&mins<=720)wt_custom(mins,now,wall);
 else if(!strcmp(command,"C|PAUSE"))wt_pause(now,wall);
 else if(!strcmp(command,"C|RESUME"))wt_resume_at(now,wall);
 else if(!strcmp(command,"C|RESTART"))wt_restart(now);
 else if(!strcmp(command,"C|STOP"))wt_stop(now,wall);
 else if(!strcmp(command,"C|EXPORT")){
   wt_tick(now,wall);wt_save();
   /* Export is user-initiated: show the result even while the timer popup is open. */
   (void)send_line(fd,wt_export()==0?"E|CSV uloženo: timer-report.csv\n":"E|CSV se nepodařilo uložit\n");
   timer_send(fd,now);return;
 }else return;
 wt.offset=suspend_offset();wt_save();timer_send(fd,now);
}
/* Battery information comes directly from sysfs; no upower polling. */
static int read_value(const char *path,char *buf,size_t n) {
 FILE *f=fopen(path,"r");if(!f)return -1;
 if(!fgets(buf,(int)n,f)){fclose(f);return -1;}
 fclose(f);buf[strcspn(buf,"\r\n")]=0;return 0;
}
static void battery_read(int *pct,int *ac) {
 DIR *dir=opendir("/sys/class/power_supply");
 *pct=-1;*ac=-1;if(!dir)return;
 struct dirent *e;char path[512],type[64],value[80],status[64]={0};
 while((e=readdir(dir))) {
  if(e->d_name[0]=='.')continue;
  snprintf(path,sizeof path,"/sys/class/power_supply/%s/type",e->d_name);
  if(read_value(path,type,sizeof type))continue;
  if(!strcmp(type,"Battery")) {
   snprintf(path,sizeof path,"/sys/class/power_supply/%s/capacity",e->d_name);
   if(!read_value(path,value,sizeof value)) {
    int n=atoi(value);if(n>=0&&n<=100)*pct=n;
   }
   snprintf(path,sizeof path,"/sys/class/power_supply/%s/status",e->d_name);
   (void)read_value(path,status,sizeof status);
  } else if(!strcmp(type,"Mains") || !strcmp(type,"USB")) {
   snprintf(path,sizeof path,"/sys/class/power_supply/%s/online",e->d_name);
   if(!read_value(path,value,sizeof value)&&atoi(value)>0)*ac=1;
   else if(*ac<0)*ac=0;
  }
 }
 closedir(dir);
 if(*ac<0)*ac=!strcmp(status,"Charging")||!strcmp(status,"Full");
}
static const char *find_weather_script(const char *argv0,char *dest,size_t n) {
 const char *env=getenv("ISLAND_WEATHER_SCRIPT"),*slash;
 if(env && *env)return env;
 slash=strrchr(argv0,'/');
 if(slash) {size_t len=(size_t)(slash-argv0);
   if(len+sizeof "/island-weather.sh"<n) {
     memcpy(dest,argv0,len);dest[len]=0;strcat(dest,"/island-weather.sh");return dest;
   }
 }
 return "./island-weather.sh";
}
static void keyboard_label(Display *dpy,int group,char *buf,size_t n) {
 XkbDescPtr desc=XkbGetMap(dpy,0,XkbUseCoreKbd);
 if(desc) {
  if(XkbGetNames(dpy,XkbGroupNamesMask,desc)==Success &&
     desc->names && group>=0 && group<XkbNumKbdGroups && desc->names->groups[group]!=None) {
    char *v=XGetAtomName(dpy,desc->names->groups[group]);
    if(v) {size_t i;snprintf(buf,n,"%s",v);
      for(i=0;buf[i];i++)if(buf[i]=='|'||buf[i]=='\n')buf[i]=' ';
      XFree(v);XkbFreeKeyboard(desc,0,True);return;}
  }
  XkbFreeKeyboard(desc,0,True);
 }
 snprintf(buf,n,"skupina %d",group+1);
}
/* Internet checks are a subprocess with hard HTTP/timeout bounds. No network
 * operation is executed inside the main helper (or the window manager). */
static int probe_http(const char *url) {
 char cmd[512],code[16]={0};FILE *f;int st;
 snprintf(cmd,sizeof cmd,
  "curl --silent --show-error --location --max-time 5 --connect-timeout 3 "
  "--output /dev/null --write-out '%%{http_code}' '%s' 2>/dev/null",url);
 f=popen(cmd,"r");if(!f)return 0;
 (void)fgets(code,sizeof code,f);st=pclose(f);
 return st==0 && !strcmp(code,"204");
}
static pid_t start_net_probe(void) {
 pid_t pid=fork();
 if(pid==0) {
   int ok=probe_http("https://cp.cloudflare.com/generate_204");
   if(!ok)ok=probe_http("https://www.google.com/generate_204");
   _exit(ok?0:1);
 }
 return pid;
}
/* Single output pipe for non-blocking weather/updates worker results. */
typedef struct {pid_t pid;int fd;uint64_t began;char buf[4096];size_t len;} Worker;
static void worker_start(Worker *w,int kind,const char *script,uint64_t now) {
 int fds[2];pid_t pid;
 if(w->pid>0 || pipe(fds)<0)return;
 pid=fork();
 if(pid<0){close(fds[0]);close(fds[1]);return;}
 if(pid==0) {
   close(fds[0]);dup2(fds[1],STDOUT_FILENO);close(fds[1]);
   int null=open("/dev/null",O_WRONLY);if(null>=0){dup2(null,STDERR_FILENO);close(null);}
   if(kind==0)execlp("timeout","timeout","24s","/bin/bash",script,(char*)NULL);
   else {
     char line[512];int count=0;
     FILE *f=popen("timeout 25s sh -c 'checkupdates 2>/dev/null; yay -Qua 2>/dev/null'","r");
     if(f){while(fgets(line,sizeof line,f))if(line[0]!='\n')count++;pclose(f);}
     printf("U|%d\n",count);fflush(stdout);_exit(0);
   }
   _exit(127);
 }
 close(fds[1]);fcntl(fds[0],F_SETFL,fcntl(fds[0],F_GETFL,0)|O_NONBLOCK);
 w->pid=pid;w->fd=fds[0];w->began=now;w->len=0;
}
static void worker_finish(Worker *w,int fd,int *old_updates,uint64_t now) {
 if(w->pid<=0)return;
 for(;;) {
  ssize_t n=read(w->fd,w->buf+w->len,sizeof w->buf-w->len-1);
  if(n>0) {w->len+=(size_t)n;w->buf[w->len]=0;
    if(w->len>=sizeof w->buf-2)break;
    continue;
  }
  if(n<0 && (errno==EINTR))continue;
  break;
 }
 int status=0;pid_t done=waitpid(w->pid,&status,WNOHANG);
 if(done==0 && now-w->began>30000) {kill(w->pid,SIGTERM);done=waitpid(w->pid,&status,WNOHANG);}
 if(done==0)return;
 if(w->len>1) {
  w->buf[w->len]=0;
  if(!strncmp(w->buf,"W|",2))send_line(fd,w->buf);
  else if(!strncmp(w->buf,"U|",2)) {
    int updates=atoi(w->buf+2);
    if(*old_updates>=0 && updates>*old_updates) {
      char notice[140];snprintf(notice,sizeof notice,"Aktualizace Arch/AUR: %d balíčků",updates);
      notify(fd,0,4,notice);
    }
    *old_updates=updates;
  }
 }
 close(w->fd);w->fd=-1;w->pid=0;w->len=0;
}

/* Google integration runs only when requested, as a bounded worker. The WM
 * never makes HTTP requests. Events and tokens are not written to logs. */
typedef struct {
 pid_t pid; int pipefd; uint64_t began; int is_day,is_month,is_auth;
 char key[16],rx[2048]; size_t rxlen;
 char collect[65536]; size_t used;
 char cache[65536],cachekey[16]; size_t cachelen; uint64_t cachetime;
 int finished_ok,failed;
} GoogleJob;
static void google_stop(GoogleJob *g) {
 if(g->pid>0) {kill(g->pid,SIGTERM);(void)waitpid(g->pid,NULL,WNOHANG);}
 if(g->pipefd>=0) close(g->pipefd);
 g->pid=0;g->pipefd=-1;g->rxlen=g->used=0;
}
static void google_start(GoogleJob *g,const char *script,const char *action,
                         const char *value,int fd,uint64_t now,int bypass_cache) {
 int pipes[2];pid_t pid;
 if(!script||!*script)return;
 if((!strcmp(action,"day") || !strcmp(action,"month")) && !bypass_cache && g->cachelen &&
    !strcmp(g->cachekey,value) && now>=g->cachetime && now-g->cachetime<300000) {
   /* send cached lines separately: island's read buffer parses newline frames */
   const char *p=g->cache,*end=p+g->cachelen;
   while(p<end) {
     const char *nl=memchr(p,'\n',(size_t)(end-p));size_t len=nl?(size_t)(nl-p)+1:(size_t)(end-p);
     char line[2048];
     if(len<sizeof line) {memcpy(line,p,len);line[len]=0;(void)send_line(fd,line);}
     p+=len;
   }
   return;
 }
 google_stop(g);
 if(strcmp(action,"day")!=0 && strcmp(action,"month")!=0)g->cachelen=0;
 if(pipe(pipes)<0)return;
 pid=fork();
 if(pid<0){close(pipes[0]);close(pipes[1]);return;}
 if(pid==0) {
   int null=open("/dev/null",O_RDWR);
   close(pipes[0]);dup2(pipes[1],STDOUT_FILENO);close(pipes[1]);
   if(null>=0){dup2(null,STDIN_FILENO);dup2(null,STDERR_FILENO);if(null>2)close(null);}
   if(value && *value)execlp("python3","python3","-u",script,action,value,(char*)NULL);
   else execlp("python3","python3","-u",script,action,(char*)NULL);
   _exit(127);
 }
 close(pipes[1]);fcntl(pipes[0],F_SETFL,fcntl(pipes[0],F_GETFL,0)|O_NONBLOCK);
 g->pid=pid;g->pipefd=pipes[0];g->began=now;
 g->is_day=!strcmp(action,"day");g->is_month=!strcmp(action,"month");g->is_auth=!strcmp(action,"auth");g->rxlen=g->used=0;g->finished_ok=0;g->failed=0;
 snprintf(g->key,sizeof g->key,"%s",value?value:"");
 if(g->is_month) {
   char line[48];snprintf(line,sizeof line,"G|MONTHWAIT|%s\n",value?value:"");
   (void)send_line(fd,line);
 } else (void)send_line(fd,"G|WAIT\n");
}
static void google_input(GoogleJob *g,GoogleJob *month,const char *s,
                         const char *script,int fd,uint64_t now) {
 if(!strncmp(s,"C|GCAL|MONTH|",13)) {
   const char *key=s+13;int i,valid=strlen(key)==7;
   for(i=0;i<7 && valid;i++)if(i==4?key[i]!='-':key[i]<'0'||key[i]>'9')valid=0;
   if(valid && key[5]>='0' && key[5]<='1' &&
      !(key[5]=='0' && key[6]=='0') && !(key[5]=='1' && key[6]>'2'))
     google_start(month,script,"month",key,fd,now,0);
   return;
 }

 if(!strncmp(s,"C|GCAL|DAY|",11)) {
   const char *date=s+11;int i,valid=strlen(date)==10;
   for(i=0;i<10 && valid;i++)if((i==4||i==7)?date[i]!='-':(date[i]<'0'||date[i]>'9'))valid=0;
   if(valid)google_start(g,script,"day",date,fd,now,0);
 } else if(!strcmp(s,"C|GCAL|REFRESH")) {
   if(g->key[0]) {char key[16];snprintf(key,sizeof key,"%s",g->key);
     google_start(g,script,"day",key,fd,now,1);}
 } else if(!strcmp(s,"C|GCAL|LIST"))google_start(g,script,"list",NULL,fd,now,0);
 else if(!strcmp(s,"C|GCAL|AUTH"))google_start(g,script,"auth",NULL,fd,now,0);
 else if(!strncmp(s,"C|GCAL|SAVE|",12)) {
   const char *n=s+12;int i,valid=*n && strlen(n)<=10;
   for(i=0;n[i] && valid;i++)if(!((n[i]>='0'&&n[i]<='9')||(n[i]>='a'&&n[i]<='f')||(n[i]>='A'&&n[i]<='F')))valid=0;
   if(valid) {
     /* A new calendar selection invalidates both day and month results. */
     month->cachelen=0;
     google_stop(month);
     google_start(g,script,"save",n,fd,now,0);
   }
 }
 else if(!strncmp(s,"C|GCAL|TOGGLE|",14)) {
   const char *n=s+14;int i,valid=*n && strlen(n)<=2;
   for(i=0;n[i] && valid;i++)if(n[i]<'0'||n[i]>'9')valid=0;
   if(valid) {
     month->cachelen=0;google_stop(month);
     google_start(g,script,"toggle",n,fd,now,0);
   }
 }
}
static void google_line(GoogleJob *g,int fd,const char *line) {
 char wire[2048];size_t len=strlen(line);
 if(len<3 || strncmp(line,"G|",2) || len>=sizeof wire-2)return;
 memcpy(wire,line,len);wire[len]='\n';wire[len+1]=0;
 if(((g->is_day && !strncmp(line,"G|ERR|",6)) ||
     (g->is_month && !strncmp(line,"G|MONTHERR|",11))) && g->cachelen &&
    !strcmp(g->cachekey,g->key)) {g->failed=1;return;}
 (void)send_line(fd,wire);
 if((g->is_day || g->is_month) && g->used+len+1<sizeof g->collect) {
   memcpy(g->collect+g->used,wire,len+1);g->used+=len+1;
   if((g->is_day && !strncmp(line,"G|END|DAY|",10)) ||
      (g->is_month && !strncmp(line,"G|MONTH|",8))) {
     g->finished_ok=1;
     memcpy(g->cache,g->collect,g->used);g->cachelen=g->used;
     g->cachetime=nowms();
     snprintf(g->cachekey,sizeof g->cachekey,"%s",g->key);
   }
 }
}
static void google_tick(GoogleJob *g,int fd,uint64_t now) {
 if(g->pid<=0)return;
 for(;;) {
   char buf[2048];ssize_t n=read(g->pipefd,buf,sizeof buf);
   if(n<=0)break;
   for(ssize_t i=0;i<n;i++) {
     if(buf[i]=='\n') {
       g->rx[g->rxlen]=0;google_line(g,fd,g->rx);g->rxlen=0;
     } else if(g->rxlen<sizeof g->rx-1) g->rx[g->rxlen++]=buf[i];
     else g->rxlen=0;
   }
 }
 int status=0;pid_t done=waitpid(g->pid,&status,WNOHANG);
 uint64_t maxruntime=g->is_auth?180000:45000;
 if(done==0 && now-g->began>maxruntime) {
   kill(g->pid,SIGKILL);(void)waitpid(g->pid,&status,0);done=g->pid;
   if(g->is_month) {
     char line[128];snprintf(line,sizeof line,"G|MONTHERR|%s|Požadavek vypršel\n",g->key);
     (void)send_line(fd,line);
   } else (void)send_line(fd,"G|ERR|Požadavek vypršel\n");
 }
 if(done==0)return;
 if((g->is_day || g->is_month) && g->failed && g->cachelen && !strcmp(g->cachekey,g->key)) {
   const char *pos=g->cache,*end=g->cache+g->cachelen;
   while(pos<end) {
     const char *nl=memchr(pos,'\n',(size_t)(end-pos));
     size_t len=nl?(size_t)(nl-pos)+1:(size_t)(end-pos);
     char wire[2048];
     if(len<sizeof wire) {memcpy(wire,pos,len);wire[len]=0;(void)send_line(fd,wire);}
     pos+=len;
   }
   if(g->is_month) {
     char line[50];snprintf(line,sizeof line,"G|MONTHSTALE|%s\n",g->key);
     (void)send_line(fd,line);
   } else (void)send_line(fd,"G|STALE\n");
 }
 if((g->is_day || g->is_month) && g->finished_ok && g->used<=sizeof g->cache) {
   memcpy(g->cache,g->collect,g->used);
   g->cachelen=g->used;g->cachetime=now;
   snprintf(g->cachekey,sizeof g->cachekey,"%s",g->key);
 }
 close(g->pipefd);g->pipefd=-1;g->pid=0;g->rxlen=g->used=0;
}
/* RAM ring (1.0.24): one /proc/meminfo read per sample for the ring in the
 * right capsule. All values are kB as the kernel reports. */
struct meminfo {long total,avail,buffers,cached,sreclaim,swaptotal,swapfree;};
static int read_meminfo(struct meminfo *mi) {
 FILE *f=fopen("/proc/meminfo","r");char b[256];
 memset(mi,0,sizeof *mi);
 if(!f)return -1;
 while(fgets(b,sizeof b,f)) {
  if(!strncmp(b,"MemTotal:",9))sscanf(b+9,"%ld",&mi->total);
  else if(!strncmp(b,"MemAvailable:",13))sscanf(b+13,"%ld",&mi->avail);
  else if(!strncmp(b,"Buffers:",8))sscanf(b+8,"%ld",&mi->buffers);
  else if(!strncmp(b,"Cached:",7))sscanf(b+7,"%ld",&mi->cached);
  else if(!strncmp(b,"SReclaimable:",13))sscanf(b+13,"%ld",&mi->sreclaim);
  else if(!strncmp(b,"SwapTotal:",10))sscanf(b+10,"%ld",&mi->swaptotal);
  else if(!strncmp(b,"SwapFree:",9))sscanf(b+9,"%ld",&mi->swapfree);
 }
 fclose(f);return mi->total>0?0:-1;
}
/* R|used%|total|avail|buff+cache|swaptotal|swapfree  (used = total - avail,
 * the same figure as free(1)/htop, page cache is not counted as used). */
static void ram_send(int fd,const struct meminfo *mi) {
 char line[160];
 int used=(int)((mi->total-mi->avail)*100/mi->total);
 if(used<0)used=0;
 if(used>100)used=100;
 snprintf(line,sizeof line,"R|%d|%ld|%ld|%ld|%ld|%ld\n",used,mi->total,mi->avail,
   mi->buffers+mi->cached+mi->sreclaim,mi->swaptotal,mi->swapfree);
 (void)send_line(fd,line);
}
/* Top 5 memory users, grouped by program name (chrome = all its processes).
 * Resident set from /proc/PID/statm; runs only while the RAM panel is open. */
#define RAM_GROUPS 512
static void ram_top_send(int fd) {
 static struct {char name[20];long rss;int count;} g[RAM_GROUPS];
 int n=0,i,k;long page=sysconf(_SC_PAGESIZE)/1024;
 DIR *d=opendir("/proc");struct dirent *e;
 char path[300],name[20],line[5*48+8];size_t len;
 if(!d)return;
 if(page<=0)page=4;
 while((e=readdir(d))) {
  const char *p=e->d_name;long size=0,res=0;FILE *f;
  if(*p<'1'||*p>'9')continue;
  for(;*p;p++)if(*p<'0'||*p>'9')break;
  if(*p)continue;
  snprintf(path,sizeof path,"/proc/%s/statm",e->d_name);
  if(!(f=fopen(path,"r")))continue;
  k=fscanf(f,"%ld %ld",&size,&res);fclose(f);
  if(k!=2||res<=0)continue;              /* kernel threads have no RSS */
  snprintf(path,sizeof path,"/proc/%s/comm",e->d_name);
  if(!(f=fopen(path,"r")))continue;
  if(!fgets(name,sizeof name,f)){fclose(f);continue;}
  fclose(f);
  for(len=0;name[len];len++)            /* keep the wire format unambiguous */
   if(name[len]=='\n'){name[len]=0;break;}
   else if(name[len]=='|'||name[len]==','||(unsigned char)name[len]<32)name[len]='_';
  if(!name[0])continue;
  for(i=0;i<n;i++)if(!strcmp(g[i].name,name))break;
  if(i==n){
   if(n==RAM_GROUPS)continue;
   snprintf(g[n].name,sizeof g[n].name,"%s",name);g[n].rss=0;g[n].count=0;n++;
  }
  g[i].rss+=res*page;g[i].count++;
 }
 closedir(d);
 len=(size_t)snprintf(line,sizeof line,"P");
 for(k=0;k<5&&n>0;k++) {
  int best=0;
  for(i=1;i<n;i++)if(g[i].rss>g[best].rss)best=i;
  if(g[best].rss<=0)break;
  if(len<sizeof line)
   len+=(size_t)snprintf(line+len,sizeof line-len,"|%ld,%d,%s",g[best].rss,g[best].count,g[best].name);
  g[best].rss=-1;
 }
 if(len+1<sizeof line){line[len]='\n';line[len+1]=0;(void)send_line(fd,line);}
}
/* CPU ring (1.0.24): /proc/stat deltas give total and per-core load.
 * jiffies: user nice system idle iowait irq softirq steal (guest is already
 * counted in user/nice). idle = idle + iowait, like top/htop. */
#define CPU_MAX 64
struct cpustat {unsigned long long total[CPU_MAX+1],idle[CPU_MAX+1];int n,ok;};
static int read_cpustat(struct cpustat *s) {
 FILE *f=fopen("/proc/stat","r");char b[512];
 memset(s,0,sizeof *s);
 if(!f)return -1;
 while(fgets(b,sizeof b,f)) {
  unsigned long long v[8]={0};int idx,i;char *p;
  if(strncmp(b,"cpu",3))break;               /* cpu lines come first */
  if(b[3]==' ')idx=0;
  else {idx=atoi(b+3)+1;if(idx<1||idx>CPU_MAX)continue;}
  p=b+3;while(*p&&*p!=' ')p++;
  if(sscanf(p,"%llu %llu %llu %llu %llu %llu %llu %llu",
     &v[0],&v[1],&v[2],&v[3],&v[4],&v[5],&v[6],&v[7])<4)continue;
  for(i=0;i<8;i++)s->total[idx]+=v[i];
  s->idle[idx]=v[3]+v[4];
  if(idx>s->n)s->n=idx;
 }
 fclose(f);s->ok=s->total[0]>0;return s->ok?0:-1;
}
static int cpu_pct(const struct cpustat *a,const struct cpustat *b,int i) {
 unsigned long long dt,di;
 if(b->total[i]<=a->total[i])return 0;
 dt=b->total[i]-a->total[i];
 di=b->idle[i]>a->idle[i]?b->idle[i]-a->idle[i]:0;
 if(di>dt)di=dt;
 return (int)(((dt-di)*100+dt/2)/dt);
}
/* Average "cpu MHz" over all cores; 0 if the kernel does not report it.
 * Only read while the CPU panel is open (cpuinfo can be slowish). */
static int cpu_mhz(void) {
 FILE *f=fopen("/proc/cpuinfo","r");char b[256];double sum=0,v;int n=0;
 if(!f)return 0;
 while(fgets(b,sizeof b,f))
  if(!strncmp(b,"cpu MHz",7)){char *c=strchr(b,':');if(c&&sscanf(c+1,"%lf",&v)==1){sum+=v;n++;}}
 fclose(f);return n?(int)(sum/n+0.5):0;
}
/* U|total%|cores|c1,c2,...|load1,load5,load15 (x100)|MHz */
static void cpu_send(int fd,const struct cpustat *a,const struct cpustat *b,int open) {
 char line[CPU_MAX*4+96];size_t len;int i,n=b->n<a->n?b->n:a->n;
 double l1=0,l5=0,l15=0;FILE *f=fopen("/proc/loadavg","r");
 if(f){if(fscanf(f,"%lf %lf %lf",&l1,&l5,&l15)!=3)l1=l5=l15=0;fclose(f);}
 len=(size_t)snprintf(line,sizeof line,"U|%d|%d|",cpu_pct(a,b,0),n);
 for(i=1;i<=n&&len<sizeof line;i++)
  len+=(size_t)snprintf(line+len,sizeof line-len,i>1?",%d":"%d",cpu_pct(a,b,i));
 if(n==0&&len<sizeof line)len+=(size_t)snprintf(line+len,sizeof line-len,"-");
 if(len<sizeof line)
  len+=(size_t)snprintf(line+len,sizeof line-len,"|%d,%d,%d|%d\n",(int)(l1*100+0.5),
    (int)(l5*100+0.5),(int)(l15*100+0.5),open?cpu_mhz():0);
 if(len<sizeof line)(void)send_line(fd,line);
}
/* Top 5 CPU users by program name since the previous scan, in tenths of a
 * percent of the WHOLE machine (same scale as the ring). Runs only while the
 * CPU panel is open; the first scan after opening just primes the table. */
#define CPU_PIDS 8192
struct pidticks {int pid;unsigned long long ticks;};
static int pidticks_cmp(const void *a,const void *b) {
 int x=((const struct pidticks*)a)->pid,y=((const struct pidticks*)b)->pid;
 return (x>y)-(x<y);
}
static void cpu_top_send(int fd,unsigned long long agg_total,int reset) {
 static struct pidticks prev[CPU_PIDS],cur[CPU_PIDS];
 static int nprev=0;static unsigned long long prev_total=0;
 static struct {char name[20];unsigned long long d;int count;} g[RAM_GROUPS];
 int ncur=0,n=0,i,k,have=!reset&&nprev>0&&prev_total>0&&agg_total>prev_total;
 unsigned long long dtotal=have?agg_total-prev_total:0;
 DIR *d=opendir("/proc");struct dirent *e;
 char path[300],buf[512],name[20],line[5*48+8];size_t len;
 if(!d)return;
 while((e=readdir(d))) {
  const char *p=e->d_name;char *open,*close;FILE *f;
  unsigned long long ut=0,st=0;int pid;
  if(*p<'1'||*p>'9')continue;
  for(;*p;p++)if(*p<'0'||*p>'9')break;
  if(*p)continue;
  pid=atoi(e->d_name);
  snprintf(path,sizeof path,"/proc/%s/stat",e->d_name);
  if(!(f=fopen(path,"r")))continue;
  if(!fgets(buf,sizeof buf,f)){fclose(f);continue;}
  fclose(f);
  /* comm may contain spaces and ')' – it ends at the LAST ')'. */
  if(!(open=strchr(buf,'('))||!(close=strrchr(buf,')'))||close<open)continue;
  if(sscanf(close+2,"%*c %*d %*d %*d %*d %*d %*u %*u %*u %*u %*u %llu %llu",&ut,&st)!=2)continue;
  if(ncur<CPU_PIDS){cur[ncur].pid=pid;cur[ncur].ticks=ut+st;ncur++;}
  if(!have)continue;
  {
   struct pidticks key,*hit;unsigned long long delta;
   key.pid=pid;
   hit=bsearch(&key,prev,(size_t)nprev,sizeof *prev,pidticks_cmp);
   delta=hit&&ut+st>=hit->ticks?ut+st-hit->ticks:0; /* new pid: no baseline */
   len=(size_t)(close-open-1);
   if(len>=sizeof name)len=sizeof name-1;
   memcpy(name,open+1,len);name[len]=0;
   for(k=0;name[k];k++)
    if(name[k]=='|'||name[k]==','||(unsigned char)name[k]<32)name[k]='_';
   if(!name[0])continue;
   for(i=0;i<n;i++)if(!strcmp(g[i].name,name))break;
   if(i==n){
    if(n==RAM_GROUPS)continue;
    snprintf(g[n].name,sizeof g[n].name,"%s",name);g[n].d=0;g[n].count=0;n++;
   }
   g[i].d+=delta;g[i].count++;
  }
 }
 closedir(d);
 qsort(cur,(size_t)ncur,sizeof *cur,pidticks_cmp);
 memcpy(prev,cur,(size_t)ncur*sizeof *cur);nprev=ncur;prev_total=agg_total;
 if(!have)return;
 len=(size_t)snprintf(line,sizeof line,"Q");
 for(k=0;k<5&&n>0;k++) {
  int best=0;unsigned long long pct10;
  for(i=1;i<n;i++)if(g[i].d>g[best].d)best=i;
  if(!g[best].d)break;
  pct10=(g[best].d*1000+dtotal/2)/dtotal;
  if(len<sizeof line)
   len+=(size_t)snprintf(line+len,sizeof line-len,"|%llu,%d,%s",pct10,g[best].count,g[best].name);
  g[best].d=0;
 }
 if(len+1<sizeof line){line[len]='\n';line[len+1]=0;(void)send_line(fd,line);}
}
/* Network ring (1.0.24): the interface of the default IPv4 route (lowest
 * metric) and its byte counters from /proc/net/dev. */
static int default_iface(char *dest,size_t n) {
 FILE *f=fopen("/proc/net/route","r");char b[256],ifc[32],dst[16];
 unsigned flags;int metric,best=-1;
 dest[0]=0;
 if(!f)return -1;
 while(fgets(b,sizeof b,f))
  if(sscanf(b,"%31s %15s %*s %x %*d %*d %d",ifc,dst,&flags,&metric)==4 &&
     !strcmp(dst,"00000000") && (flags&1) && (best<0||metric<best)) {
   best=metric;snprintf(dest,n,"%s",ifc);
  }
 fclose(f);return dest[0]?0:-1;
}
static int read_netdev(const char *ifc,unsigned long long *rx,unsigned long long *tx) {
 FILE *f=fopen("/proc/net/dev","r");char b[512];size_t l=strlen(ifc);int ok=-1;
 if(!f)return -1;
 while(fgets(b,sizeof b,f)) {
  char *p=b;while(*p==' ')p++;
  if(!strncmp(p,ifc,l)&&p[l]==':'&&
     sscanf(p+l+1,"%llu %*u %*u %*u %*u %*u %*u %*u %llu",rx,tx)==2){ok=0;break;}
 }
 fclose(f);return ok;
}
/* L|iface|rx B/s|tx B/s|rx total|tx total   (iface "-" = no default route).
 * N| is taken by notices in this project, hence L (link). */
static void net_send(int fd,uint64_t now) {
 static char last[32]="";static unsigned long long prx=0,ptx=0;static uint64_t pat=0;
 char ifc[32],line[160];unsigned long long rx=0,tx=0,rrx=0,rtx=0;
 if(default_iface(ifc,sizeof ifc)!=0||read_netdev(ifc,&rx,&tx)!=0) {
  last[0]=0;(void)send_line(fd,"L|-|0|0|0|0\n");return;
 }
 if(!strcmp(ifc,last)&&pat&&now>pat) {
  rrx=rx>=prx?(rx-prx)*1000/(now-pat):0;   /* counter reset -> 0 */
  rtx=tx>=ptx?(tx-ptx)*1000/(now-pat):0;
 }
 snprintf(last,sizeof last,"%s",ifc);prx=rx;ptx=tx;pat=now;
 snprintf(line,sizeof line,"L|%s|%llu|%llu|%llu|%llu\n",ifc,rrx,rtx,rx,tx);
 (void)send_line(fd,line);
}
/* ---- 1.0.26: spouštěč (Alt+Space) -------------------------------------------
 * i3-island sends the query, the helper searches its own index and answers
 * with the visible rows only. The UI never scans directories or runs programs. */
#define IL_APPNAME "i3-island"
#define IL_PLATFORM 2
#include "island-launcher.h"
/* A whole result block in one buffer: one send, never half a line. */
typedef struct {char buf[65536];size_t len;} LauncherBlock;
static void launcher_out(void *ctx,const char *line) {
 LauncherBlock *b=ctx;size_t n=strlen(line);
 if(b->len+n<sizeof b->buf){memcpy(b->buf+b->len,line,n);b->len+=n;}
}
static void send_block(int fd,const char *data,size_t len) {
 uint64_t until=nowms()+150;
 while(fd>=0&&len) {
  ssize_t n=send(fd,data,len,MSG_DONTWAIT|MSG_NOSIGNAL);
  if(n>0){data+=n;len-=(size_t)n;continue;}
  if(n<0&&errno!=EAGAIN&&errno!=EWOULDBLOCK&&errno!=EINTR)return;
  if(nowms()>=until)return;
  {struct pollfd w={fd,POLLOUT,0};(void)poll(&w,1,50);}
 }
}
static void launcher_reply(int fd) {
 static LauncherBlock b;
 b.len=0;il_send(il_seq,launcher_out,&b);send_block(fd,b.buf,b.len);
}
static void launcher_config(void) {
 /* the client search lives in the dwm-island libexec dir on both machines */
 char script[PATH_MAX];const char *home=getenv("HOME"),*env=getenv("I3_ISLAND_CLIENT_SEARCH");
 if(env&&*env)snprintf(script,sizeof script,"%s",env);
 else snprintf(script,sizeof script,"%s/.local/libexec/dwm-island/island-client-search.py",home?home:"");
 il_configure(hconf.terminal,hconf.clients,hconf.clients_current,script);
 il_configure_web(hconf.browser,hconf.player);
}
/* C|L|... lines. Fields are '|' separated; the query is the rest. */
static void launcher_command(int fd,char *rx) {
 long long wall=(long long)time(NULL);
 char *f=rx+4;
 if(!strncmp(f,"OPEN|",5)){launcher_config();il_open(atoi(f+5),wall);il_windows_begin();}
 else if(!strncmp(f,"WIN|",4)) {
   char *v[5];int k=0;char *p=f+4;
   for(v[k++]=p;k<5&&(p=strchr(p,'|'));){*p++=0;v[k++]=p;}
   if(k==5)il_window_add(v[0],atoi(v[1]),v[2],v[3],v[4]);
 }
 else if(!strcmp(f,"WEND"))il_windows_end();
 else if(!strncmp(f,"Q|",2)) {
   int seq=0,mode=0,used=0;
   if(sscanf(f+2,"%d|%d|%n",&seq,&mode,&used)>=2&&used&&mode>=0&&mode<IL_MODES) {
     il_seq=seq;il_search(mode,f+2+used,wall);launcher_reply(fd);
   }
 }
 else if(!strncmp(f,"RUN|",4)) {
   int seq=-1,idx=-1,alt=0;char msg[200];const char *err;
   if(sscanf(f+4,"%d|%d|%d",&seq,&idx,&alt)==3&&seq==il_seq) {
     il_focus_req[0]=0;
     err=il_run(idx,alt,wall,msg,sizeof msg);
     if(err)notify(fd,strncmp(err,"Zkop",4)!=0,4,err);
     if(il_focus_req[0]){char b[96];int l=snprintf(b,sizeof b,"A|FOCUS|%s\n",il_focus_req);
      if(l>0&&l<(int)sizeof b)send_block(fd,b,(size_t)l);
      il_focus_req[0]=0;}
   }
 }
 else if(!strncmp(f,"HIT|",4)) {
   int seq=-1,idx=-1;
   if(sscanf(f+4,"%d|%d",&seq,&idx)==2&&seq==il_seq)il_hit(idx,wall);
 }
 else if(!strncmp(f,"YT|",3)){launcher_config();il_yt_start(f+3);} /* search runs in the background */
 else if(!strcmp(f,"CLOSE"))il_close();
}
/* ---- 1.0.26: internet check after network changes, not every 30 s -------- */
static int netlink_open(void) {
 int fd=socket(AF_NETLINK,SOCK_RAW|SOCK_CLOEXEC|SOCK_NONBLOCK,NETLINK_ROUTE);
 struct sockaddr_nl a;
 if(fd<0)return -1;
 memset(&a,0,sizeof a);a.nl_family=AF_NETLINK;
 a.nl_groups=RTMGRP_LINK|RTMGRP_IPV4_IFADDR|RTMGRP_IPV4_ROUTE|RTMGRP_IPV6_IFADDR;
 if(bind(fd,(struct sockaddr*)&a,sizeof a)<0){close(fd);return -1;}
 return fd;
}
static int netlink_read(int fd) {
 char buf[8192];int any=0;
 while(read(fd,buf,sizeof buf)>0)any=1;
 return any;
}

int main(int argc,char **argv) {
 int fd=-1,old_updates=-1,old_group=-1;
 char line[1024],rx[2048],scriptpath[PATH_MAX],google_script[PATH_MAX];size_t rxlen=0;
 uint64_t next_conn=0,next_weather=0,next_updates=0,next_battery=0,next_net=0;
  int battery_percent=-1,battery_ac=1,battery_low=0,battery_critical=0;
 uint64_t last_timer_second=UINT64_MAX,next_save=0,next_timer_refresh=0,net_began=0;
 uint64_t next_conf=0,next_daycheck=0,next_meter=0;
 int ram_open=0,cpu_open=0,cpu_reset=1;
 static struct cpustat cpu_prev,cpu_cur;
 int net_state=-1,net_fail=0,net_ok=0;
 char caffeine_path[PATH_MAX];
 const char *caffeine_runner=caffeine_script(argv[0],caffeine_path,sizeof caffeine_path);
 pid_t net_pid=0;Worker weather={.pid=0,.fd=-1},updates={.pid=0,.fd=-1};
 int nlfd=netlink_open();uint64_t net_kick=0,spin_at=0;int spins=0;
 uint64_t prewarm=nowms()+10000; /* launcher index ready before the first Alt+Space */
 GoogleJob google={.pid=0,.pipefd=-1},google_month={.pid=0,.pipefd=-1};
 Display *kdpy=NULL;int xi_opcode=0,xkb_evt=0,xkb_err=0;
 int xkb_major=XkbMajorVersion,xkb_minor=XkbMinorVersion;
 const char *script=find_weather_script(argv[0],scriptpath,sizeof scriptpath);
 const char *override_google=getenv("I3_ISLAND_GOOGLE_SCRIPT");
 if(override_google && *override_google)snprintf(google_script,sizeof google_script,"%s",override_google);
 else {
   const char *slash=strrchr(argv[0],'/');
   if(slash && (size_t)(slash-argv[0])+sizeof("/google-calendar.py")<sizeof google_script) {
     size_t n=(size_t)(slash-argv[0]);memcpy(google_script,argv[0],n);google_script[n]=0;
     strcat(google_script,"/google-calendar.py");
   } else snprintf(google_script,sizeof google_script,"google-calendar.py");
 }
 (void)argc;
 signal(SIGINT,stop);signal(SIGTERM,stop);signal(SIGPIPE,SIG_IGN);
 sound_load();(void)conf_reload(-1,0);(void)island_conf_reload(-1,0);
 char wtboot[64];read_boot_id(wtboot,sizeof wtboot);wt_load(nowms(),wtboot,suspend_offset());
 kdpy=XOpenDisplay(NULL);
 if(kdpy) {
  if(XkbQueryExtension(kdpy,&xi_opcode,&xkb_evt,&xkb_err,&xkb_major,&xkb_minor)) {
   XkbStateRec state;
   XkbSelectEvents(kdpy,XkbUseCoreKbd,XkbStateNotifyMask,XkbStateNotifyMask);
   if(XkbGetState(kdpy,XkbUseCoreKbd,&state)==Success)old_group=state.group;
  } else {XCloseDisplay(kdpy);kdpy=NULL;}
 }
 while(running) {
  uint64_t now=nowms();
  if(fd<0 && now>=next_conn) {
    fd=connect_island();next_conn=now+3000;
    if(fd>=0){rxlen=0;next_weather=0;next_battery=0;next_updates=0;last_timer_second=UINT64_MAX;
      next_meter=0;ram_open=cpu_open=0;cpu_reset=1;sound_send(fd);caffeine_send(fd);conf_error_notice(fd);
      (void)send_line(fd,"K|RELOAD\n");island_conf_notice(fd,0);}
  }
  if(fd>=0) {
    char buf[256];ssize_t n;
    while((n=read(fd,buf,sizeof buf))>0) {
      for(ssize_t j=0;j<n;j++) {
        if(buf[j]=='\n'&&rxlen>=4&&!strncmp(rx,"C|L|",4)){rx[rxlen]=0;launcher_command(fd,rx);rxlen=0;}
        else if(buf[j]=='\n') {rx[rxlen]=0;if(!strncmp(rx,"C|GCAL|",7))google_input(&google,&google_month,rx,google_script,fd,now);
          else if(!strcmp(rx,"C|RAM|OPEN")){ram_open=1;next_meter=0;}
          else if(!strcmp(rx,"C|RAM|CLOSE"))ram_open=0;
          else if(!strcmp(rx,"C|CPU|OPEN")){cpu_open=1;cpu_reset=1;next_meter=0;}
          else if(!strcmp(rx,"C|CPU|CLOSE"))cpu_open=0;
          else if(!strcmp(rx,"C|CAFFEINE|TOGGLE")){
            if(caffeine.pid>0)caffeine_stop();
            else caffeine_start(fd,caffeine_runner);
          } else timer_command(rx,fd,now);
          rxlen=0;last_timer_second=UINT64_MAX;}
        else if(rxlen<sizeof rx-1)rx[rxlen++]=buf[j];else rxlen=0;
      }
    }
    if(n==0 || (n<0 && errno!=EAGAIN && errno!=EWOULDBLOCK && errno!=EINTR)) {
      close(fd);fd=-1;next_conn=now+3000;
    }
  }
  /* CLOCK_MONOTONIC excludes time spent asleep: preserve a running timer
   * over idle, screen locks and suspend/resume. A wake-up must never become
   * an implicit PAUSE. The active timer advances only for awake elapsed time.
   * (1.0.19) */
  wt.offset=suspend_offset();
  int mode_before=wt.active;
  int transition=wt_tick(now,realtime_ms());
  if(transition){
    /* 2.0: the end of a timer is just the sound, the capsule stays small */
    (void)mode_before;
    sound_play();wt_save();last_timer_second=UINT64_MAX;
  }
  /* Edited timer.conf applies within 5 s; a new work day resets paused cycles. */
  if(now>=next_conf){
    if(conf_reload(fd,1)){wt_save();last_timer_second=UINT64_MAX;}
    {
      int had_weather=island_conf_has(&hconf,IM_WEATHER);
      if(island_conf_reload(fd,1)&&!had_weather&&island_conf_has(&hconf,IM_WEATHER))
        next_weather=0; /* weather just switched on: fetch now */
    }
    next_conf=now+5000;
  }
  if(now>=next_daycheck){
    if(wt_daily_check(realtime_ms())){wt_save();last_timer_second=UINT64_MAX;}
    next_daycheck=now+30000;
  }
  uint64_t second=wt.active?(wt.mode[wt.active].left+999)/1000:0;
  if(fd>=0 && (last_timer_second==UINT64_MAX || (wt.running && second!=last_timer_second) || now>=next_timer_refresh)) {
    timer_send(fd,now);last_timer_second=second;next_timer_refresh=now+60000;
  }
  if(wt.running && now>=next_save) {wt_save_periodic();next_save=now+15000;}
  if(now>=next_battery) {
    int old_ac=battery_ac;
    battery_read(&battery_percent,&battery_ac);
    if(old_ac!=battery_ac){next_weather=0;next_net=0;if(battery_ac)next_updates=0;}
    if(fd>=0){char b[48];snprintf(b,sizeof b,"B|%d|%d\n",battery_percent,battery_ac);(void)send_line(fd,b);}
    if(battery_percent>=0 && !battery_ac) {
      if(battery_percent<=10 && !battery_critical){notify(fd,1,5,"Kriticky nízká baterie (10 % nebo méně)");battery_critical=1;}
      else if(battery_percent<=20 && !battery_low){notify(fd,0,5,"Nízká baterie (20 % nebo méně)");battery_low=1;}
    }
    if(battery_ac || battery_percent>25)battery_low=battery_critical=0;
    next_battery=now+60000;
  }
  /* NET | CPU | RAM rings (1.0.24): cheap /proc reads every 2 s on AC,
   * every 5 s on battery; an open details panel always gets 2 s. The /proc
   * scans for top programs run only while their panel is open. */
  if(fd>=0 && now>=next_meter) {
    struct meminfo mi;
    /* Only the rings island.conf shows are sampled. */
    if(island_conf_has(&hconf,IM_CPU) && read_cpustat(&cpu_cur)==0) {
      if(cpu_prev.ok)cpu_send(fd,&cpu_prev,&cpu_cur,cpu_open);
      if(cpu_open){cpu_top_send(fd,cpu_cur.total[0],cpu_reset);cpu_reset=0;}
      cpu_prev=cpu_cur;
    }
    else cpu_prev.ok=0; /* re-enabled later: start from a fresh sample */
    if(island_conf_has(&hconf,IM_RAM) && read_meminfo(&mi)==0)ram_send(fd,&mi);
    if(ram_open)ram_top_send(fd);
    if(island_conf_has(&hconf,IM_NET))net_send(fd,now);
    next_meter=now+((battery_ac||ram_open||cpu_open)?2000:5000);
  }
  if(kdpy)while(XPending(kdpy)) {
    XEvent e;XNextEvent(kdpy,&e);
    if(e.type==xkb_evt && ((XkbEvent*)&e)->any.xkb_type==XkbStateNotify) {
      int group=((XkbEvent*)&e)->state.group;
      if(group!=old_group && old_group>=0 && fd>=0) {
        char label[96];keyboard_label(kdpy,group,label,sizeof label);
        snprintf(line,sizeof line,"Rozložení klávesnice: %s",label);notify(fd,0,3,line);
      }
      old_group=group;
    }
  }
  if(fd>=0 && now>=next_weather && island_conf_has(&hconf,IM_WEATHER)) {worker_start(&weather,0,script,now);next_weather=now+(battery_ac?1800000:3600000);}
  if(fd>=0 && battery_ac && now>=next_updates) {worker_start(&updates,1,NULL,now);next_updates=now+3600000;}
  worker_finish(&weather,fd,&old_updates,now);
  worker_finish(&updates,fd,&old_updates,now);
  google_tick(&google,fd,now);
  google_tick(&google_month,fd,now);
  if(prewarm&&now>=prewarm){prewarm=0;launcher_config();il_open(0,(long long)time(NULL));}
  /* 1.0.26: a network change (netlink) re-checks 2 s later; online, the
   * plain re-check is every 2 min (5 min on battery) instead of 30/90 s. */
  if(net_kick&&now>=net_kick&&net_pid==0){next_net=now;net_kick=0;}
  if(now>=next_net && net_pid==0) {net_pid=start_net_probe();net_began=now;
    next_net=now+(net_state==1&&nlfd>=0?(battery_ac?120000:300000):(battery_ac?30000:90000));}
  if(net_pid>0) {
    int status=0;pid_t end=waitpid(net_pid,&status,WNOHANG);
    if(end==0 && now-net_began>16000) {kill(net_pid,SIGKILL);waitpid(net_pid,&status,0);end=net_pid;status=1;}
    if(end==net_pid) {
      int ok=WIFEXITED(status)&&WEXITSTATUS(status)==0;net_pid=0;
      if(ok) {net_fail=0;if(net_ok<2)net_ok++;
        if(net_ok>=2 && net_state!=1) {
          if(net_state==0)notify(fd,0,5,"Internetové připojení obnoveno");
          net_state=1;
        }
      } else {net_ok=0;if(net_fail<2)net_fail++;
        if(net_fail>=2 && net_state!=0) {
          net_state=0;notify(fd,0,5,"Internetové připojení není dostupné");
        }
      }
    }
  }
  caffeine_tick(fd);
  if(sound_pid>0) {
    int status=0;pid_t ended=waitpid(sound_pid,&status,WNOHANG);
    if(ended==sound_pid || (ended<0 && errno==ECHILD))sound_pid=0;
  }
  /* 1.0.26: sleep in poll() until the next deadline or until something
   * arrives (island, X keyboard, a worker pipe, netlink), instead of waking
   * every 200 ms. */
  {
   struct pollfd pf[12];int np=0,iyt=-1,inl=-1,idir=-1;
   uint64_t wake=now+5000;int timeout;
#define WAKE(t) do{uint64_t w_=(t);if(w_<wake)wake=w_;}while(0)
   if(fd<0)WAKE(next_conn);
   WAKE(next_conf);WAKE(next_daycheck);if(prewarm)WAKE(prewarm);WAKE(next_battery);
   if(fd>=0){
     WAKE(next_timer_refresh);WAKE(next_meter);
     if(island_conf_has(&hconf,IM_WEATHER))WAKE(next_weather);
     if(battery_ac)WAKE(next_updates);
   }
   if(wt.running){uint64_t left=wt.mode[wt.active].left;WAKE(now+(left%1000?left%1000:1000));WAKE(next_save);}
   if(net_pid==0)WAKE(next_net);
   if(net_kick)WAKE(net_kick);
   /* children without a pipe (or with a closed one) are reaped by polling */
   if(net_pid>0||sound_pid>0||weather.pid>0||updates.pid>0||google.pid>0||google_month.pid>0)WAKE(now+250);
   if(fd>=0)pf[np++]=(struct pollfd){fd,POLLIN,0};
   if(kdpy)pf[np++]=(struct pollfd){ConnectionNumber(kdpy),POLLIN,0};
   if(weather.pid>0&&weather.fd>=0)pf[np++]=(struct pollfd){weather.fd,POLLIN,0};
   if(updates.pid>0&&updates.fd>=0)pf[np++]=(struct pollfd){updates.fd,POLLIN,0};
   if(google.pid>0&&google.pipefd>=0)pf[np++]=(struct pollfd){google.pipefd,POLLIN,0};
   if(google_month.pid>0&&google_month.pipefd>=0)pf[np++]=(struct pollfd){google_month.pipefd,POLLIN,0};
   if(caffeine.readfd>=0)pf[np++]=(struct pollfd){caffeine.readfd,POLLIN,0};
   if(nlfd>=0){inl=np;pf[np++]=(struct pollfd){nlfd,POLLIN,0};}
   if(il_dirs_fd>=0){idir=np;pf[np++]=(struct pollfd){il_dirs_fd,POLLIN,0};}
   if(il_yt_fd>=0){iyt=np;pf[np++]=(struct pollfd){il_yt_fd,POLLIN,0};}
#undef WAKE
   timeout=wake<=now?0:(int)(wake-now);
   /* a pipe that keeps reporting HUP before its child exits must not spin */
   if(spins>50)timeout=timeout<20?20:timeout;
   if(kdpy)XFlush(kdpy);
   (void)poll(pf,(nfds_t)np,timeout);
   {
    uint64_t after=nowms();
    if(after-now<2){if(!spin_at||after-spin_at>1000){spin_at=after;spins=0;}spins++;}
    else spins=0;
    if(inl>=0&&(pf[inl].revents&POLLIN)&&netlink_read(nlfd)&&!net_kick)net_kick=after+2000;
    if(idir>=0&&(pf[idir].revents&(POLLIN|POLLHUP|POLLERR))&&il_dirs_poll()&&il_active()&&fd>=0&&
       (il_last_mode==IL_MODE_CLIENTS||il_last_mode==IL_MODE_ALL)){
      /* the client folders just finished loading: refresh the open list */
      il_search(il_last_mode,il_last_query,(long long)time(NULL));launcher_reply(fd);
    }
    /* YouTube results arrived: show them if the query still asks for them */
    if(iyt>=0&&(pf[iyt].revents&(POLLIN|POLLHUP|POLLERR))&&il_yt_poll()&&il_yt_query_active()&&fd>=0){
      il_search(il_last_mode,il_last_query,(long long)time(NULL));launcher_reply(fd);
    }
   }
  }
 }
 caffeine_stop();
 if(nlfd>=0)close(nlfd);
 if(caffeine.readfd>=0)close(caffeine.readfd);
 if(fd>=0)close(fd);
 if(weather.pid>0)kill(weather.pid,SIGTERM);
 if(updates.pid>0)kill(updates.pid,SIGTERM);
 if(net_pid>0)kill(net_pid,SIGTERM);
 if(sound_pid>0){kill(sound_pid,SIGTERM);waitpid(sound_pid,NULL,0);}
 google_stop(&google);
 google_stop(&google_month);
 if(kdpy)XCloseDisplay(kdpy);
 wt_tick(nowms(),realtime_ms());wt_save();
 return 0;
}
