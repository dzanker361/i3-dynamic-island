"""Czech header clock date and X11 stopwatch structure checks."""
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT=Path(__file__).resolve().parents[1]

class CzechDateAndTimer(unittest.TestCase):
    def test_weekdays_are_czech_regardless_of_locale(self):
        code=r'''#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <locale.h>
#include <time.h>
#include "island-czech-date.h"
int main(void){
 const char* expect[]={"Ne 18.10.","Po 18.10.","Út 18.10.","St 18.10.","Čt 18.10.","Pá 18.10.","So 18.10."};
 setlocale(LC_TIME,"C");
 for(int i=0;i<7;i++){
  struct tm d={.tm_wday=i,.tm_mday=18,.tm_mon=9};
  char out[40];island_czech_day_date(&d,out,sizeof out);
  if(strcmp(out,expect[i])){fprintf(stderr,"%d: %s != %s\n",i,out,expect[i]);return 1;}
 }
 struct tm d={.tm_wday=0,.tm_mday=0,.tm_mon=0};
 char out[40];island_czech_day_date(&d,out,sizeof out);
 if(strcmp(out,"-- --.--."))return 2;
 char shortout[4];island_czech_day_date(&d,shortout,sizeof shortout);
 if(shortout[3])return 3;
 return 0;
}'''
        with tempfile.TemporaryDirectory() as tmp:
            f=Path(tmp,'test.c'); exe=Path(tmp,'test');f.write_text(code)
            r=subprocess.run(['cc','-std=c11','-Wall','-Wextra','-Werror','-I',str(ROOT),str(f),'-o',str(exe)],capture_output=True,text=True)
            self.assertEqual(r.returncode,0,r.stderr)
            run=subprocess.run([str(exe)],capture_output=True,text=True)
            self.assertEqual(run.returncode,0,run.stderr)
    def test_timer_uses_vector_stopwatch_and_keeps_existing_hitbox(self):
        source=(ROOT/'i3-island.c').read_text()
        self.assertIn('static void stopwatch_icon(',source)
        # 1.0.25: the stopwatch is centred in its slot wherever island.conf
        # puts it; the click target is the slot plus half of each gap.
        self.assertIn('stopwatch_icon(pix,x+(timer_slot-stopwatch_d)/2',source)
        self.assertIn('timer_slot=bar_px(18)',source)
        self.assertIn('case IM_TIMER:\n  if(opened_family==3)close_panel();',source)
        self.assertNotIn('clock_icon(',source)
        self.assertNotIn('strftime(d,dc,"%a',source)
        self.assertIn('island_czech_day_date(&a,d,dc);',source)

if __name__=='__main__': unittest.main()
