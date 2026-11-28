/* i3 Dynamic Island work timers v1.0.22
 * 1.0.18 cycle 50/10 + Restart, 1.0.19 continuity, 1.0.22 timer.conf + daily reset
 * Header-only state machine; independent of X11 / UI, suitable for unit tests.
 * All durations and accounting are in milliseconds (CLOCK_MONOTONIC).
 */
#ifndef I3_ISLAND_WORKTIMER_H
#define I3_ISLAND_WORKTIMER_H
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/stat.h>
#include <limits.h>

#define WT_DAY_LIMIT 8192
#define WT_LEGACY_PHASE_COUNT 6 /* v1.0.18 and older used 50/10/50/10/50/20. */
#define WT_MAX_ROUNDS 8
#define WT_MAX_PHASES (WT_MAX_ROUNDS*2)
#define WT_MINUTE 60000ULL

/* Cycle configuration (~/.config/i3-island/timer.conf). Defaults = 1.0.21:
 * one round of 50 min work + 10 min break, repeating forever. */
typedef struct {
 uint64_t work_ms,break_ms,last_break_ms;
 int rounds,auto_reset,day_start_hour;
} WTConfig;
#define WT_CONFIG_DEFAULTS {50*WT_MINUTE,10*WT_MINUTE,10*WT_MINUTE,1,1,4}
static WTConfig wtc=WT_CONFIG_DEFAULTS;
/* Kept for older code and tests: current lengths come from wtc. */
#define WT_PHASE_COUNT (wtc.rounds*2)
#define WT_WORK_MS (wtc.work_ms)
#define WT_SHORT_MS (wtc.break_ms)

typedef struct {int initialized,phase;uint64_t left, custom_total;char day[11];} WTMode;
typedef struct {char day[11];int mode;uint64_t work,planned_break;} WTDay;
typedef struct {
 WTMode mode[4];
 WTDay days[WT_DAY_LIMIT];
 size_t ndays;
 int active,running;
 uint64_t last_ms,offset;
 char bootid[64];
} WTState;
static WTState wt;

static int wt_phase_count(void){return wtc.rounds*2;}
static uint64_t wt_phase_length(int phase){
 if(phase<0||phase>=wt_phase_count())phase=0;
 if(!(phase&1))return wtc.work_ms;
 return phase==wt_phase_count()-1?wtc.last_break_ms:wtc.break_ms;
}
static int wt_is_break(int phase){return (phase&1)!=0;}
static const char *wt_name(int mode){return mode==1?"Projekt":mode==2?"Poradenská práce":"Vlastní časovač";}
static void wt_path(char *dst,size_t cap,const char *name){
 char base[PATH_MAX],parent[PATH_MAX];
 const char *state=getenv("XDG_STATE_HOME"),*home=getenv("HOME");
 if(state&&*state&&strlen(state)<sizeof base-80)snprintf(base,sizeof base,"%s",state);
 else snprintf(base,sizeof base,"%s/.local/state",home&&*home?home:"/tmp");
 if(home&&*home&&(!state||!*state)){char sub[PATH_MAX];snprintf(sub,sizeof sub,"%s/.local",home);mkdir(sub,0700);}
 mkdir(base,0700);
 if(strlen(base)+sizeof("/i3-island")>=sizeof parent){*dst=0;return;}
 snprintf(parent,sizeof parent,"%s/i3-island",base);mkdir(parent,0700);
 if(strlen(parent)+strlen(name)+2>=cap){*dst=0;return;}
 if(snprintf(dst,cap,"%s/%s",parent,name)>=(int)cap)*dst=0;
}
static void wt_day_of(uint64_t wallms,char dst[11]){
 time_t sec=(time_t)(wallms/1000);struct tm tm;
 if(!localtime_r(&sec,&tm)){snprintf(dst,11,"1970-01-01");return;}
 if(!strftime(dst,11,"%Y-%m-%d",&tm))snprintf(dst,11,"1970-01-01");
}
/* Work day: a day starts at wtc.day_start_hour (default 04:00), so late work
 * after midnight still belongs to the previous day. Records (CSV) keep using
 * the real calendar day; this is only used for the automatic cycle reset. */
static void wt_workday(uint64_t wallms,char dst[11]){
 uint64_t shift=(uint64_t)wtc.day_start_hour*3600000ULL;
 wt_day_of(wallms>shift?wallms-shift:0,dst);
}

/* ---- configuration: ~/.config/i3-island/timer.conf ---- */
static void wt_config_path(char *dst,size_t cap){
 const char *cfg=getenv("XDG_CONFIG_HOME"),*home=getenv("HOME");
 int n;
 if(cfg&&*cfg)n=snprintf(dst,cap,"%s/i3-island/timer.conf",cfg);
 else n=snprintf(dst,cap,"%s/.config/i3-island/timer.conf",home&&*home?home:"/tmp");
 if(n<0||(size_t)n>=cap)*dst=0;
}
static int wt_config_equal(const WTConfig *a,const WTConfig *b){
 return a->work_ms==b->work_ms&&a->break_ms==b->break_ms&&a->last_break_ms==b->last_break_ms&&
  a->rounds==b->rounds&&a->auto_reset==b->auto_reset&&a->day_start_hour==b->day_start_hour;
}
/* Parse "klic = hodnota" lines; '#' starts a comment. Unknown keys or values
 * out of range are ignored (default kept) and counted in *errors.
 * A missing file means defaults. Returns 0, or -1 if the file can't be read. */
static int wt_config_parse(const char *path,WTConfig *out,int *errors){
 WTConfig c=WT_CONFIG_DEFAULTS;int last_set=0,bad=0;
 FILE *f=path&&*path?fopen(path,"r"):NULL;
 if(f){
  char line[256];
  while(fgets(line,sizeof line,f)){
   char *hash=strchr(line,'#');if(hash)*hash=0;
   char key[40],val[40],extra[8];
   int got=sscanf(line," %39[a-z_] = %39s %7s",key,val,extra);
   if(got<=0){
    char *p=line;while(*p==' '||*p=='\t'||*p=='\r'||*p=='\n')p++;
    if(*p)bad++;
    continue;
   }
   if(got!=2){bad++;continue;}
   char *end=NULL;long v=strtol(val,&end,10);
   int isnum=end&&end!=val&&*end==0;
   if(!strcmp(key,"denni_vynulovani")){
    if(!strcmp(val,"ano")||(isnum&&v==1))c.auto_reset=1;
    else if(!strcmp(val,"ne")||(isnum&&v==0))c.auto_reset=0;
    else bad++;
   }else if(!isnum)bad++;
   else if(!strcmp(key,"prace_min")&&v>=1&&v<=180)c.work_ms=(uint64_t)v*WT_MINUTE;
   else if(!strcmp(key,"pauza_min")&&v>=1&&v<=120)c.break_ms=(uint64_t)v*WT_MINUTE;
   else if(!strcmp(key,"posledni_pauza_min")&&v>=1&&v<=120){c.last_break_ms=(uint64_t)v*WT_MINUTE;last_set=1;}
   else if(!strcmp(key,"kola")&&v>=1&&v<=WT_MAX_ROUNDS)c.rounds=(int)v;
   else if(!strcmp(key,"zacatek_dne")&&v>=0&&v<=23)c.day_start_hour=(int)v;
   else bad++;
  }
  fclose(f);
 }
 if(!last_set)c.last_break_ms=c.break_ms; /* default: last break = normal break */
 *out=c;if(errors)*errors=bad;
 return 0;
}
/* Switch to a new configuration without losing the running cycle:
 * a phase that no longer exists starts over at work 1, an untouched phase
 * takes the new length, a started phase is only shortened if needed.
 * Returns 1 if anything changed. */
static int wt_config_apply(const WTConfig *c){
 if(wt_config_equal(&wtc,c))return 0;
 uint64_t oldlen[3]={0};
 for(int i=1;i<=2;i++)oldlen[i]=wt_phase_length(wt.mode[i].phase);
 wtc=*c;
 for(int i=1;i<=2;i++){
  WTMode *m=&wt.mode[i];if(!m->initialized)continue;
  if(m->phase>=wt_phase_count()){m->phase=0;m->left=wtc.work_ms;continue;}
  uint64_t len=wt_phase_length(m->phase);
  if(m->left==oldlen[i]||m->left>len)m->left=len;
 }
 return 1;
}
/* Automatic daily reset of a work cycle that is not running right now.
 * Runs only for cycles that were used on an earlier work day. Measured
 * records are untouched. Returns 1 if the cycle was reset. */
static int wt_day_reset(int mode,uint64_t wallms){
 if(mode<1||mode>2||!wtc.auto_reset)return 0;
 WTMode *m=&wt.mode[mode];
 if(!m->initialized||!m->day[0]||(wt.running&&wt.active==mode))return 0;
 char today[11];wt_workday(wallms,today);
 if(!strcmp(today,m->day))return 0;
 snprintf(m->day,sizeof m->day,"%s",today);
 if(m->phase==0&&m->left==wtc.work_ms)return 0;
 m->phase=0;m->left=wtc.work_ms;
 return 1;
}
/* Bitmask (1 = Projekt, 2 = Poradenská práce) of cycles reset now. */
static int wt_daily_check(uint64_t wallms){
 return (wt_day_reset(1,wallms)?1:0)|(wt_day_reset(2,wallms)?2:0);
}
static void wt_mark_day(int mode,uint64_t wallms){
 if(mode>=1&&mode<=2)wt_workday(wallms,wt.mode[mode].day);
}
static WTDay *wt_find_day(const char *date,int mode,int create){
 for(size_t i=0;i<wt.ndays;i++)if(wt.days[i].mode==mode&&!strcmp(wt.days[i].day,date))return &wt.days[i];
 if(!create||wt.ndays>=WT_DAY_LIMIT)return NULL;
 WTDay *d=&wt.days[wt.ndays++];memset(d,0,sizeof *d);
 snprintf(d->day,sizeof d->day,"%s",date);d->mode=mode;return d;
}
/* Book measured time by local calendar day, including transitions over midnight. */
static void wt_book(int mode,int breaktime,uint64_t duration,uint64_t wallend){
 if(mode<1||mode>2||!duration)return;
 uint64_t start=wallend>duration?wallend-duration:0;
 while(start<wallend){
  char date[11];wt_day_of(start,date);
  time_t sec=(time_t)(start/1000);struct tm today;
  if(!localtime_r(&sec,&today))break;
  today.tm_hour=0;today.tm_min=0;today.tm_sec=0;today.tm_isdst=-1;
  time_t midnight=mktime(&today);
  today.tm_mday++;today.tm_isdst=-1;
  time_t following=mktime(&today);
  uint64_t boundary=following>midnight?(uint64_t)following*1000:wallend;
  if(boundary<=start)boundary=wallend;
  uint64_t end=boundary<wallend?boundary:wallend;
  WTDay *d=wt_find_day(date,mode,1);
  if(d){if(breaktime)d->planned_break+=end-start;else d->work+=end-start;}
  start=end;
 }
}
static void wt_totals(int mode,const char *day,uint64_t *work,uint64_t *paused){
 *work=*paused=0;
 for(size_t i=0;i<wt.ndays;i++)if(wt.days[i].mode==mode && (!day||!strcmp(day,wt.days[i].day))){
  *work+=wt.days[i].work;*paused+=wt.days[i].planned_break;
 }
}
/* Return 1 if the work phase switched, 2 if custom timer finished, 0 otherwise.
 * The caller can play a single gong for either completion. */
static int wt_tick(uint64_t now,uint64_t wallms){
 uint64_t elapsed=now>=wt.last_ms?now-wt.last_ms:0;
 wt.last_ms=now;
 if(!wt.running||wt.active<1||wt.active>3)return 0;
 int event=0;int mode=wt.active;WTMode *m=&wt.mode[mode];
 while(elapsed&&wt.running){
  if(!m->left){
   if(mode==3){wt.running=0;wt.active=0;event=2;break;}
   m->phase=(m->phase+1)%WT_PHASE_COUNT;m->left=wt_phase_length(m->phase);event=1;
  }
  uint64_t step=elapsed<m->left?elapsed:m->left;
  if(mode<3)wt_book(mode,wt_is_break(m->phase),step,wallms-(elapsed-step));
  m->left-=step;elapsed-=step;
  if(!m->left){
   if(mode==3){wt.running=0;wt.active=0;event=2;break;}
   m->phase=(m->phase+1)%WT_PHASE_COUNT;m->left=wt_phase_length(m->phase);event=1;
  }
 }
 /* A cycle in use keeps its work day, also when running past day start. */
 if(mode<3&&wt.running)wt_mark_day(mode,wallms);
 return event;
}
static void wt_pause(uint64_t now,uint64_t wallms){wt_tick(now,wallms);wt.running=0;}
static void wt_select(int mode,uint64_t now,uint64_t wallms){
 if(mode<1||mode>2)return;
 wt_pause(now,wallms);
 wt.active=mode;
 WTMode *m=&wt.mode[mode];
 if(!m->initialized){m->initialized=1;m->phase=0;m->left=WT_WORK_MS;}
 else wt_day_reset(mode,wallms); /* first use on a new work day starts fresh */
 wt_mark_day(mode,wallms);
 wt.running=1;wt.last_ms=now;
}
static void wt_custom(int minutes,uint64_t now,uint64_t wallms){
 if(minutes<1||minutes>720)return;
 wt_pause(now,wallms);
 wt.active=3;wt.mode[3].initialized=1;wt.mode[3].phase=0;
 wt.mode[3].left=(uint64_t)minutes*60000;wt.mode[3].custom_total=wt.mode[3].left;
 wt.running=1;wt.last_ms=now;
}
static void wt_resume(uint64_t now){
 if(wt.active&&wt.mode[wt.active].left){wt.running=1;wt.last_ms=now;}
}
/* Resume used by the helper: a paused work cycle from an earlier work day
 * starts fresh (Práce, full length) before it runs. */
static void wt_resume_at(uint64_t now,uint64_t wallms){
 if(wt.running)return;
 if(wt.active==1||wt.active==2){wt_day_reset(wt.active,wallms);wt_mark_day(wt.active,wallms);}
 wt_resume(now);
}
/* Reset the active timer to its first phase. Recorded daily totals are kept. */
static void wt_restart(uint64_t now){
 if(wt.active<1||wt.active>3)return;
 WTMode *m=&wt.mode[wt.active];
 if(wt.active==3){
  if(!m->custom_total)m->custom_total=m->left;
  m->left=m->custom_total;
 }else{
  m->phase=0;m->left=WT_WORK_MS;
 }
 m->initialized=1;wt.running=1;wt.last_ms=now;
}
static void wt_stop(uint64_t now,uint64_t wallms){
 wt_pause(now,wallms);
 if(wt.active==3){wt.mode[3].left=0;wt.active=0;}
}
static int wt_save_impl(int durable){
 char path[PATH_MAX],tmp[PATH_MAX];wt_path(path,sizeof path,"timer-v3.state");
 if(!*path||strlen(path)+sizeof(".tmp")>=sizeof tmp)return -1;
 snprintf(tmp,sizeof tmp,"%s.tmp",path);
 FILE *f=fopen(tmp,"w");if(!f)return -1;
 chmod(tmp,0600);
 /* Timestamp the checkpoint in monotonic time, so a helper restart can
  * resume elapsed awake time without including time spent suspended. Older
  * I3ISLAND3 files without this additional field remain readable. (1.0.19) */
 fprintf(f,"I3ISLAND3 %s %llu %d %d %llu\n",wt.bootid,
  (unsigned long long)wt.offset,wt.active,wt.running,(unsigned long long)wt.last_ms);
 for(int i=1;i<=3;i++){
  WTMode *m=&wt.mode[i];fprintf(f,"M %d %d %d %llu %llu %s\n",i,m->initialized,m->phase,
   (unsigned long long)m->left,(unsigned long long)m->custom_total,m->day[0]?m->day:"-");
 }
 for(size_t i=0;i<wt.ndays;i++){WTDay *d=&wt.days[i];fprintf(f,"D %s %d %llu %llu\n",d->day,d->mode,
  (unsigned long long)d->work,(unsigned long long)d->planned_break);}
 int ok=fflush(f)==0;
 if(ok && durable)ok=fsync(fileno(f))==0;
 if(fclose(f))ok=0;
 if(!ok){unlink(tmp);return -1;}
 if(rename(tmp,path)){unlink(tmp);return -1;}return 0;
}
/* Periodic snapshots remain atomic, but avoid blocking on disk flush.
 * Explicit actions and shutdown keep the durable fsync path. */
static int wt_save(void){return wt_save_impl(1);}
static int wt_save_periodic(void){return wt_save_impl(0);}
static void wt_load_legacy(void){
 char path[PATH_MAX],line[256],magic[24],boot[64];int state=0;
 unsigned long long deadline=0,rem=0,off=0,total=0;
 wt_path(path,sizeof path,"timer.state");FILE *f=fopen(path,"r");if(!f)return;
 if(fgets(line,sizeof line,f)&&sscanf(line,"%23s %d %llu %llu %llu %63s %llu",magic,&state,&deadline,&rem,&off,boot,&total)>=6 &&
  !strcmp(magic,"I3ISLAND2")&&(state==1||state==2)){
  wt.mode[3].initialized=1;
  wt.mode[3].left=rem<=720ULL*60000?rem:720ULL*60000;
  wt.mode[3].custom_total=total<=720ULL*60000?total:wt.mode[3].left;
  if(wt.mode[3].left)wt.active=3;
 }
 fclose(f);
}
static void wt_load(uint64_t now,const char *boot,uint64_t offset){
 memset(&wt,0,sizeof wt);
 snprintf(wt.bootid,sizeof wt.bootid,"%s",boot);wt.offset=offset;wt.last_ms=now;
 char path[PATH_MAX],line[256];wt_path(path,sizeof path,"timer-v3.state");
 FILE *f=fopen(path,"r");
 if(!f){wt_load_legacy();wt_save();return;}
 if(!fgets(line,sizeof line,f)||strncmp(line,"I3ISLAND3 ",10)){fclose(f);return;}
 char savedboot[64];unsigned long long savedoffset=0,savedlast=0;int active=0,running=0;
 int fields=sscanf(line,"I3ISLAND3 %63s %llu %d %d %llu",savedboot,
  &savedoffset,&active,&running,&savedlast);
 if(fields<4){fclose(f);return;}
 (void)savedoffset;
 if(active>=0&&active<=3)wt.active=active;
 while(fgets(line,sizeof line,f)){
  int id,initialized,phase;unsigned long long left,total;
  char date[11];unsigned long long work,brk;
  char mday[11]="";
  int mfields=sscanf(line,"M %d %d %d %llu %llu %10s",&id,&initialized,&phase,&left,&total,mday);
  if(mfields>=5 && id>=1&&id<=3 &&
     initialized>=0&&initialized<=1 && phase>=0&&phase<WT_MAX_PHASES && left<=720ULL*60000){
   /* Migrate an older 6-phase snapshot (or a shorter timer.conf cycle). */
   if(phase>=WT_PHASE_COUNT && id<3){
    phase%=WT_PHASE_COUNT;
    uint64_t limit=wt_phase_length(phase);
    if(left>limit)left=limit;
   }else if(id<3&&left>wt_phase_length(phase))left=wt_phase_length(phase);
   wt.mode[id]=(WTMode){.initialized=initialized,.phase=phase,.left=left,.custom_total=total};
   if(mfields==6&&strlen(mday)==10&&mday[4]=='-'&&mday[7]=='-')
    snprintf(wt.mode[id].day,sizeof wt.mode[id].day,"%s",mday);
  }else if(sscanf(line,"D %10s %d %llu %llu",date,&id,&work,&brk)==4&&id>=1&&id<=2 &&
   strlen(date)==10&&date[4]=='-'&&date[7]=='-'&&wt.ndays<WT_DAY_LIMIT){
   WTDay *d=wt_find_day(date,id,1);if(d){d->work=work;d->planned_break=brk;}
  }
 }
 fclose(f);
 if(wt.active&&!wt.mode[wt.active].initialized)wt.active=0;
 /* A helper restart is not a user pause. Re-enable only a timer that was
  * genuinely running and only in the same boot (CLOCK_MONOTONIC resets
  * across reboot). Manual PAUSE and STOP remain authoritative.
  * If the old file lacks a monotonic checkpoint, resume from now without
  * inventing elapsed time that cannot be reconstructed. (1.0.19) */
 if(!strcmp(savedboot,boot) && running==1 && wt.active>=1 && wt.active<=3 &&
    wt.mode[wt.active].initialized && wt.mode[wt.active].left>0){
   wt.running=1;
   wt.last_ms=(fields>=5 && savedlast>0 && savedlast<=now)?savedlast:now;
 }else{
   wt.running=0;
   wt.last_ms=now;
 }
 wt_save();
}
static void wt_fmt_clock(uint64_t ms,char *dst,size_t cap){
 uint64_t seconds=ms/1000;snprintf(dst,cap,"%llu:%02llu:%02llu",(unsigned long long)(seconds/3600),
  (unsigned long long)((seconds/60)%60),(unsigned long long)(seconds%60));
}
static int wt_export(void){
 char path[PATH_MAX],tmp[PATH_MAX];wt_path(path,sizeof path,"timer-report.csv");
 if(!*path||strlen(path)+sizeof(".tmp")>=sizeof tmp)return -1;
 snprintf(tmp,sizeof tmp,"%s.tmp",path);
 FILE *f=fopen(tmp,"w");if(!f)return -1;
 chmod(tmp,0600);
 fprintf(f,"Datum;Činnost;Práce;Plánovaná přestávka;Celkem vč. přestávek\n");
 for(size_t i=0;i<wt.ndays;i++){
  WTDay *d=&wt.days[i];char a[32],b[32],c[32];
  wt_fmt_clock(d->work,a,sizeof a);wt_fmt_clock(d->planned_break,b,sizeof b);
  wt_fmt_clock(d->work+d->planned_break,c,sizeof c);
  fprintf(f,"%s;%s;%s;%s;%s\n",d->day,wt_name(d->mode),a,b,c);
 }
 for(int mode=1;mode<=2;mode++){
  uint64_t work,brk;char a[32],b[32],c[32];wt_totals(mode,NULL,&work,&brk);
  wt_fmt_clock(work,a,sizeof a);wt_fmt_clock(brk,b,sizeof b);wt_fmt_clock(work+brk,c,sizeof c);
  fprintf(f,"CELKEM;%s;%s;%s;%s\n",wt_name(mode),a,b,c);
 }
 int ok=fflush(f)==0&&fsync(fileno(f))==0;if(fclose(f))ok=0;
 if(!ok){unlink(tmp);return -1;}
 if(rename(tmp,path)){unlink(tmp);return -1;}return 0;
}
#endif
