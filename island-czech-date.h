#ifndef ISLAND_CZECH_DATE_H
#define ISLAND_CZECH_DATE_H
#include <stdio.h>
#include <time.h>

/* The small header date must remain Czech even when LC_TIME=C/en_US.
 * tm_wday follows the C convention: Sunday=0, Saturday=6. */
static inline void island_czech_day_date(const struct tm *day,char *dst,size_t cap){
 static const char *const weekday[] = {"Ne","Po","Út","St","Čt","Pá","So"};
 if(!cap)return;
 if(!day||day->tm_wday<0||day->tm_wday>6||
    day->tm_mon<0||day->tm_mon>11||day->tm_mday<1||day->tm_mday>31){
  snprintf(dst,cap,"-- --.--.");return;
 }
 snprintf(dst,cap,"%s %02d.%02d.",weekday[day->tm_wday],
          day->tm_mday,day->tm_mon+1);
}
#endif
