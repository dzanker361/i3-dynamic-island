#ifndef I3_ISLAND_UI_MODEL_H
#define I3_ISLAND_UI_MODEL_H
/* Pure, independently testable helpers for UI data. */
#include <stdio.h>
#include <string.h>

typedef struct {
 char date[11];
 int low,high,rain,code,valid;
} IslandForecast;

static inline int island_parse_forecast(const char *field,IslandForecast *out){
 if(!out)return 0;
 memset(out,0,sizeof *out);
 if(!field)return 0;
 char date[12]={0},extra='\0';
 int low=0,high=0,rain=0,code=-1;
 int n=sscanf(field,"%10[0-9-],%d,%d,%d,%d%c",date,&low,&high,&rain,&code,&extra);
 if(n!=5||strlen(date)!=10||date[4]!='-'||date[7]!='-'||
    !strcmp(date,"0000-00-00")||low < -100||low>90||high < -100||
    high>90||rain<0||rain>100||code<0||code>99)return 0;
 int yy=0,mm=0,dd=0;
 if(sscanf(date,"%4d-%2d-%2d",&yy,&mm,&dd)!=3||yy<2000||mm<1||mm>12||dd<1||dd>31)return 0;
 strcpy(out->date,date);out->low=low;out->high=high;
 out->rain=rain;out->code=code;out->valid=1;return 1;
}

/* Center pill widths are computed from rendered text, never from a fixed
 * 480/388px canvas. The pill remains centered when possible and stays in the
 * corridor between the two outer pills when space gets tight.
 *
 * Layout from left to right:
 *   padding | layout (44) | timer (18) | title | gap | weather (14 + text)
 *   | padding. The textdraw() slots include 6px for its 4px left inset. */
typedef struct {
 int x, width, title_width;
} IslandCenterGeometry;

static inline IslandCenterGeometry island_center_geometry_sized(
 int screen_width,int left_limit,int right_limit,
 int title_pixels,int temperature_pixels,int padding,int weather_gap,
 int layout_slot,int timer_slot,int weather_slot,int minimum_title){
 IslandCenterGeometry g={0};
 int available=right_limit-left_limit;
 if(available<1)return g;
 if(title_pixels<0)title_pixels=0;
 if(temperature_pixels<0)temperature_pixels=0;
 int fixed=2*padding+layout_slot+timer_slot+weather_gap+weather_slot+temperature_pixels+6;
 int title_w=title_pixels+6;
 if(title_w<minimum_title)title_w=minimum_title;
 int desired=fixed+title_w;
 g.width=desired<available?desired:available;
 g.title_width=g.width-fixed;
 if(g.title_width<0)g.title_width=0;
 g.x=(screen_width-g.width)/2;
 if(g.x<left_limit)g.x=left_limit;
 if(g.x+g.width>right_limit)g.x=right_limit-g.width;
 return g;
}
static inline IslandCenterGeometry island_center_geometry(
 int screen_width,int left_limit,int right_limit,
 int title_pixels,int temperature_pixels,int padding,int weather_gap){
 return island_center_geometry_sized(screen_width,left_limit,right_limit,
  title_pixels,temperature_pixels,padding,weather_gap,44,18,14,18);
}

static inline const char *island_next_layout_command(const char *layout){
 if(layout&&!strcmp(layout,"splith"))return "layout splitv";
 if(layout&&!strcmp(layout,"splitv"))return "layout stacking";
 return "layout splith"; /* stacked / tabbed / unknown */
}
#endif
