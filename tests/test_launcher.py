"""Spouštěč 1.0.26 (Alt+Space): island-launcher.h compiled directly, no X11."""
import os
import subprocess
import tempfile
import time
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

CODE = r'''
#define _DEFAULT_SOURCE
#define _POSIX_C_SOURCE 200809L
#define IL_APPNAME "i3-island"
#define IL_PLATFORM 2
#include "island-launcher.h"
#define CHECK(c) do {if(!(c)){fprintf(stderr,"FAIL %s at %d\n",#c,__LINE__);return 1;}}while(0)
static char out[65536];static size_t outlen;
static void collect(void *ctx,const char *l){(void)ctx;size_t n=strlen(l);if(outlen+n<sizeof out){memcpy(out+outlen,l,n);outlen+=n;out[outlen]=0;}}
static int find(const char *kind_key){return strstr(out,kind_key)!=NULL;}
static int row_of(const char *needle){ /* 0-based row of the first R line containing needle */
 int row=-1;const char *p=out;
 while((p=strstr(p,"A|R|"))){
  const char *nl=strchr(p,'\n'),*hit=strstr(p,needle);
  row++;
  if(nl&&hit&&hit<nl)return row;
  p=nl?nl:p+1;
 }
 return -1;}
int main(int argc,char **argv){
 char b[256],buf[1024],*av[16];double v;long long now=(long long)time(NULL);
 CHECK(argc==3);
 /* folding, keyboard, UTF-8 editing */
 il_fold("Prohlížeč Ěščřžýáíéůú",b,sizeof b);CHECK(!strcmp(b,"prohlizec escrzyaieuu"));
 CHECK(il_keysym_ucs(0x1ec)==0x11b&&il_keysym_ucs(0x1b9)==0x161&&il_keysym_ucs(0x1f9)==0x16f);
 CHECK(il_keysym_ucs(0xe1)==0xe1&&il_keysym_ucs('a')=='a'&&il_keysym_ucs(0xff0d)==0);
 b[0]=0;CHECK(il_utf8_put(b,sizeof b,0x159));CHECK(il_utf8_put(b,sizeof b,'x'));CHECK(!strcmp(b,"\xc5\x99x"));
 il_utf8_pop(b);il_utf8_pop(b);CHECK(!b[0]);
 snprintf(b,sizeof b,"ahoj svete");il_utf8_pop_word(b);CHECK(!strcmp(b,"ahoj "));
 il_wire(b,sizeof b,"a|b%c\nd");CHECK(!strcmp(b,"a%7Cb%25c d"));il_unwire(b);CHECK(!strcmp(b,"a|b%c d"));
 il_wire(b,6,"\xc4\x9b\xc5\xa1\xc4\x8d");CHECK(!strcmp(b,"\xc4\x9b\xc5\xa1"));
 /* fuzzy matching */
 CHECK(il_match("fire","firefox","",1)>il_match("fire","wine firefox","",1));
 CHECK(il_match("zb","zen-browser","",1)>=0&&il_match("xyz","firefox","",1)<0);
 CHECK(il_match("web","firefox","web browser",1)>0);
 CHECK(il_match("dvo eva","dvorakova eva","",0)>0&&il_match("dvo petr","dvorakova eva","",0)<0);
 /* calculator */
 CHECK(il_calc("2+3*4",&v)&&v==14);CHECK(il_calc("(1,5+0.5)^3",&v)&&v==8);
 CHECK(il_calc("1500*15%",&v)&&v==225);CHECK(il_calc("10:4",&v)&&v==2.5);
 CHECK(!il_calc("2+",&v)&&!il_calc("1/0",&v));
 CHECK(il_calc_like("2+3")&&!il_calc_like("firefox")&&!il_calc_like("42")&&!il_calc_like("-5"));
 il_calc_format(2.5,b,sizeof b);CHECK(!strcmp(b,"2,5"));il_calc_format(1e6,b,sizeof b);CHECK(!strcmp(b,"1000000"));
 CHECK(il_timer_minutes("t 25")==25&&il_timer_minutes("casovac 10")==10&&il_timer_minutes("25 min")==25);
 CHECK(il_timer_minutes("15m")==15&&!il_timer_minutes("2*21")&&!il_timer_minutes("t 900"));
 /* Exec= field codes and quoting */
 CHECK(il_exec_split("env A=1 \"my prog\" --x %U %%done %c","Jméno","/p",buf,sizeof buf,av,16)==6);
 CHECK(!strcmp(av[2],"my prog")&&!strcmp(av[4],"%done")&&!strcmp(av[5],"Jméno"));
 /* index: .desktop files (user copy hides the system one), $PATH commands */
 il_configure("xterm",argv[2],"__Aktuálně","");
 il_open(2,now);
 CHECK(il_progs.n>0);
 while(il_dirs_fd>=0){struct timespec t={0,5000000};nanosleep(&t,NULL);il_dirs_poll();}
 CHECK(il_dirs.n==6); /* 6 folders, the bad UTF-8 name skipped */
 {char a[]="vim",k[]="Gvim",t[]="soubor %7C notes.txt";il_windows_begin();il_window_add("94",0,a,k,t);il_windows_end();}
 il_search(IL_MODE_ALL,"prohl",now);outlen=0;il_send(7,collect,NULL);
 CHECK(find("A|BEGIN|7|")&&find("|app:prohlizec.desktop|Prohlížeč|")&&find("A|END|7"));
 CHECK(!find("Skrytý"));                 /* NoDisplay=true */
 CHECK(!find("Systémová kopie"));        /* hidden by the user's copy */
 il_search(IL_MODE_ALL,"zápisník",now);outlen=0;il_send(8,collect,NULL);
 CHECK(find("|win:94|Zápisník|")); /* the app runs: Enter switches to its window */
 il_search(IL_MODE_ALL,"notes",now);outlen=0;il_send(9,collect,NULL);
 CHECK(find("A|R|w|")&&find("soubor %7C notes.txt"));
 il_search(IL_MODE_ALL,"mujprikaz",now);outlen=0;il_send(10,collect,NULL);
 CHECK(find("A|R|c|")&&find("|cmd:mujprikaz|"));
 /* clients: every word in the path, current folder first, Disk row last */
 il_search(IL_MODE_CLIENTS,"novak",now);outlen=0;il_send(11,collect,NULL);
 CHECK(row_of("Novák Jan|__Aktuálně")==0&&row_of("Novák Jan|Archiv")==1);
 il_search(IL_MODE_CLIENTS,"dvor smlouvy",now);outlen=0;il_send(12,collect,NULL);
 CHECK(row_of("|Smlouvy|")==0);
 /* the Google Drive row is always on the first screen */
 il_configure(NULL,NULL,NULL,"/x/island-client-search.py");
 il_search(IL_MODE_CLIENTS,"",now);outlen=0;il_send(18,collect,NULL);CHECK(row_of("|drive|")==6);
 il_search(IL_MODE_CLIENTS,"zzz",now);outlen=0;il_send(19,collect,NULL);CHECK(row_of("|drive|")==0);
 /* calculator, timer and shell rows */
 il_search(IL_MODE_ALL,"=2*21,5",now);outlen=0;il_send(13,collect,NULL);CHECK(find("A|R|=|")&&find("|= 43|"));
 il_search(IL_MODE_ALL,"t 25",now);outlen=0;il_send(14,collect,NULL);CHECK(row_of("act:casovac-25")==0);
 il_search(IL_MODE_ALL,">echo a|b",now);outlen=0;il_send(15,collect,NULL);CHECK(find("A|R|>|")&&find("echo a%7Cb"));
 il_search(IL_MODE_ALL,"vyp",now);outlen=0;il_send(16,collect,NULL);CHECK(row_of("act:vypnout")==0);
 CHECK(il_needs_confirm("act:vypnout")&&!il_needs_confirm("act:uspat"));
 /* running a command records context history; it then wins on that tag */
 il_search(IL_MODE_APPS,"mujprikaz",now);
 {char msg[200];CHECK(il_run(0,0,now,msg,sizeof msg)==NULL);}
 for(int i=0;i<50&&access("/tmp/il-test-ran",F_OK)!=0;i++){struct timespec t={0,20000000};nanosleep(&t,NULL);}
 CHECK(access("/tmp/il-test-ran",F_OK)==0);
 il_hist_loaded=0;il_hist_n=0;il_hist_load();
 CHECK(il_hist_n==1&&il_hist[0].count==1&&il_hist[0].tag[2]==1);
 CHECK(il_hist_score(&il_hist[0],now,2,il_hour_bucket(now))>il_hist_score(&il_hist[0],now,5,il_hour_bucket(now)));
 il_search(IL_MODE_ALL,"",now);outlen=0;il_send(17,collect,NULL);CHECK(row_of("cmd:mujprikaz")==0);
 /* 1.0.27: services by prefix */
 CHECK(il_service("y kočky",NULL)==IL_SVC_YT&&il_service("t shroud",NULL)==IL_SVC_TW);
 CHECK(il_service("t 25",NULL)==IL_SVC_NONE&&il_service("m x",NULL)==IL_SVC_MK&&il_service("yt",NULL)==IL_SVC_NONE);
 il_search(IL_MODE_ALL,"t shroud",now);outlen=0;il_send(20,collect,NULL);
 CHECK(find("A|BEGIN|20|")&&find("|2\n")&&row_of("|tw:shroud|twitch.tv/shroud|")==0&&row_of("|twsearch|Hledat na Twitchi: shroud|")==1);
 il_search(IL_MODE_ALL,"m Futurama s02e02",now);outlen=0;il_send(21,collect,NULL);
 CHECK(row_of("|mk:https://mrkaj.me/tv/futurama/S02E02|")==0);
 il_search(IL_MODE_ALL,"m futurama 3 4",now);outlen=0;il_send(22,collect,NULL);
 CHECK(find("mrkaj.me/tv/futurama/S03E04"));
 il_search(IL_MODE_ALL,"k novak",now);outlen=0;il_send(23,collect,NULL);
 CHECK(row_of("Novák Jan|__Aktuálně")==0);
 /* YouTube: a fake yt-dlp in PATH, results come back through the pipe */
 il_search(IL_MODE_ALL,"y kočky",now);outlen=0;il_send(24,collect,NULL);CHECK(find("|ytq:kočky|"));
 il_yt_start("kočky");il_seq=24;snprintf(il_last_query,sizeof il_last_query,"y kočky");
 il_search(IL_MODE_ALL,"y kočky",now);outlen=0;il_send(25,collect,NULL);CHECK(find("|ytwait|"));
 for(int i=0;i<200&&il_yt_fd>=0;i++){struct timespec t={0,20000000};nanosleep(&t,NULL);il_yt_poll();}
 CHECK(il_yt_state==2&&il_yt_query_active());
 il_search(IL_MODE_ALL,il_last_query,now);outlen=0;il_send(26,collect,NULL);
 CHECK(row_of("|video|Kočky %7C vtipné|Kanál A · 2:05")==0&&row_of("|video|Druhé video|YouTube")==1);
 il_search(IL_MODE_ALL,"y ",now);outlen=0;il_send(27,collect,NULL);CHECK(find("|ytq:kočky|kočky|hledal jsi dřív"));
 /* 1.0.30: Zen gets the tab typed in (xdotool), the UI focuses its window */
 {char a[]="Navigator",k[]="zen",ti[]="Zen",a2[]="st",k2[]="St",t2[]="term";
  il_configure_web("zen-browser","");
  il_windows_begin();il_window_add("11",0,a2,k2,t2);il_window_add("4242",3,a,k,ti);il_windows_end();
  il_focus_req[0]=0;CHECK(il_open_url("https://x.y/a b")==1&&!strcmp(il_focus_req,"4242"));
  il_windows_begin();il_windows_end();il_focus_req[0]=0;
  CHECK(il_open_url("https://x.y/c")==1&&!il_focus_req[0]);}
 return 0;}
'''

DESKTOP = """[Desktop Entry]
Type=Application
Name={name}
Name[cs]={cs}
GenericName=Web Browser
Exec={exec}
{extra}
"""


class LauncherTests(unittest.TestCase):
    def test_header_compiles_without_warnings_and_behaves(self):
        with tempfile.TemporaryDirectory() as tmp:
            t = Path(tmp)
            user = t / 'data/applications'
            system = t / 'sys/applications'
            bindir = t / 'bin'
            for d in (user, system, bindir, t / 'state'):
                d.mkdir(parents=True)
            (system / 'prohlizec.desktop').write_text(DESKTOP.format(
                name='Browser', cs='Prohlížeč', exec='prohlizec %U', extra=''))
            (system / 'skryty.desktop').write_text(DESKTOP.format(
                name='Hidden', cs='Skrytý', exec='skryty', extra='NoDisplay=true'))
            (system / 'kopie.desktop').write_text(DESKTOP.format(
                name='Copy', cs='Systémová kopie', exec='kopie', extra=''))
            (user / 'kopie.desktop').write_text(DESKTOP.format(
                name='Copy', cs='Uživatelská', exec='kopie', extra='Hidden=true'))
            (system / 'gvim.desktop').write_text(DESKTOP.format(
                name='Notes', cs='Zápisník', exec='gvim -f %F', extra='StartupWMClass=Gvim'))
            cmd = bindir / 'mujprikaz'
            cmd.write_text('#!/bin/sh\ntouch /tmp/il-test-ran\n')
            cmd.chmod(0o755)
            ytdlp = bindir / 'yt-dlp'
            ytdlp.write_text("#!/bin/sh\nprintf 'Kočky | vtipné\\tKanál A\\t125.0\\thttps://y.t/a\\n'\n"
                             "printf 'Druhé video\\tNA\\tNA\\thttps://y.t/b\\n'\n")
            ytdlp.chmod(0o755)
            for name in ('xdotool', 'zen-browser'):
                (bindir / name).write_text('#!/bin/sh\nexit 0\n')
                (bindir / name).chmod(0o755)
            clients = t / '_OVB'
            for d in ('__Aktuálně/Novák Jan', '__Aktuálně/Dvořáková Eva/Smlouvy',
                      'Archiv/Novák Jan'):
                (clients / d).mkdir(parents=True, exist_ok=True)
            os.mkdir(bytes(clients / 'Archiv') + b'/bad\xffname')
            Path('/tmp/il-test-ran').unlink(missing_ok=True)
            src = t / 't.c'
            src.write_text(CODE)
            exe = t / 't'
            build = subprocess.run(
                ['cc', '-std=c99', '-pedantic', '-Wall', '-Wextra', '-Werror', '-O2',
                 '-I', str(ROOT), '-o', str(exe), str(src)],
                capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            env = dict(os.environ, XDG_CACHE_HOME=str(t / 'cache'), XDG_DATA_HOME=str(t / 'data'), XDG_DATA_DIRS=str(t / 'sys'),
                       PATH=str(bindir) + ':/usr/bin:/bin', XDG_STATE_HOME=str(t / 'state'),
                       LANG='cs_CZ.UTF-8', HOME=tmp)
            (t / 'cache').mkdir()
            env.pop('LC_ALL', None)
            env.pop('LC_MESSAGES', None)
            env.pop('XDG_CURRENT_DESKTOP', None)
            run = subprocess.run([str(exe), tmp, str(clients)], env=env,
                                 capture_output=True, text=True, timeout=20)
            Path('/tmp/il-test-ran').unlink(missing_ok=True)
            self.assertEqual(run.returncode, 0, run.stderr + run.stdout)


class LauncherWiringTests(unittest.TestCase):
    def test_ui_and_helper_are_wired(self):
        ui = (ROOT / 'i3-island.c').read_text()
        helper = (ROOT / 'i3-helper.c').read_text()
        # UI: hotkey grab, keyboard grab, protocol, no programs started by the UI
        self.assertIn('XGrabKey(dpy,code,mods|locks[i],root', ui)
        self.assertIn('"C|L|OPEN|%d"', ui)
        self.assertIn('if(!strncmp(copy,"A|",2)){l_line(copy+2);return;}', ui)
        self.assertIn('if(panel==12){l_key(ke);return;}', ui)
        self.assertIn('!strcmp(f[0],"FOCUS")', ui)
        self.assertIn('"A|FOCUS|%s\\n",il_focus_req', helper)
        self.assertNotIn('il_spawn', ui)
        # helper: launcher commands, poll() instead of the 200 ms sleep
        self.assertIn('launcher_command(fd,rx)', helper)
        self.assertIn('(void)poll(pf,(nfds_t)np,timeout);', helper)
        self.assertNotIn('nanosleep(&sl,NULL)', helper)

    def test_launcher_section_in_island_conf(self):
        code = r'''
#include <stdio.h>
#include <string.h>
#include "island-conf.h"
int main(int c,char **v){IslandConf k;(void)c;island_conf_defaults(&k,70,85,60,85,100);
 if(strcmp(k.key,"super+f")||k.browser[0]||strcmp(k.terminal,"alacritty")||strcmp(k.clients,"~/Dokumenty/_OVB"))return 2;
 island_conf_load(&k,v[1]);
 printf("%s|%s|%s|%s|%s|%d\n",k.terminal,k.clients,k.key,k.clients_key,k.browser,k.errors);return 0;}
'''
        with tempfile.TemporaryDirectory() as tmp:
            conf = Path(tmp) / 'island.conf'
            conf.write_text('[launcher]\nterminal = kitty\nclients = ~/Klienti\n'
                            'key = super+space\nclients_key = super+shift+e\nbogus = 1\n'
                            'browser = qutebrowser\n')
            src = Path(tmp) / 'c.c'
            src.write_text(code)
            exe = Path(tmp) / 'c'
            build = subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-I', str(ROOT),
                                    '-o', str(exe), str(src)], capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe), str(conf)], capture_output=True, text=True)
            self.assertEqual(run.stdout.strip(), 'kitty|~/Klienti|super+space|super+shift+e|qutebrowser|1')

    def test_client_search_has_open_and_drive_flags(self):
        s = (ROOT / 'island-client-search.py').read_text()
        self.assertIn("parser.add_argument('--open'", s)
        self.assertIn("parser.add_argument('--drive'", s)
        self.assertIn('open_directory(Path(args.open))', s)


if __name__ == '__main__':
    unittest.main()
