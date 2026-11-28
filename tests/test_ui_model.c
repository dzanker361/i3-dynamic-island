#include <assert.h>
#include <string.h>
#include "../island-ui-model.h"
int main(void){
 IslandForecast a={0};
 assert(island_parse_forecast("2026-10-17,5,13,45,3",&a));
 assert(a.low==5&&a.high==13&&a.rain==45&&a.code==3&&a.valid);
 assert(!island_parse_forecast("0000-00-00,0,0,0,-1",&a));
 assert(!island_parse_forecast("2026-10-17,5,13,145,3",&a));
 assert(!island_parse_forecast("2026-10-17,5,13,45,3,hello",&a));
 assert(!strcmp(island_next_layout_command("splith"),"layout splitv"));
 assert(!strcmp(island_next_layout_command("splitv"),"layout stacking"));
 assert(!strcmp(island_next_layout_command("stacked"),"layout splith"));
 assert(!strcmp(island_next_layout_command("tabbed"),"layout splith"));
 /* Small titles produce small pills, larger titles enlarge them. */
 IslandCenterGeometry small=island_center_geometry(2560,300,2150,24,25,12,9);
 IslandCenterGeometry medium=island_center_geometry(2560,300,2150,350,25,12,9);
 assert(small.width<220);
 assert(medium.width>small.width+300);
 assert(small.x>=300&&small.x+small.width<=2150);
 assert(medium.x>=300&&medium.x+medium.width<=2150);
 assert(small.title_width==30);
 /* Long text is clipped only at the edge of the corridor. */
 IslandCenterGeometry longname=island_center_geometry(1920,320,1600,5000,25,10,7);
 assert(longname.width==1280);
 assert(longname.title_width<longname.width);
 assert(longname.x==320);
 /* Asymmetric outer pills should push the center away rather than overlap. */
 IslandCenterGeometry shifted=island_center_geometry(1920,800,1620,350,25,10,7);
 assert(shifted.x>=800);
 assert(shifted.x+shifted.width<=1620);
 /* Increasing weather text must also change the capsule width. */
 IslandCenterGeometry warm=island_center_geometry(2560,300,2150,24,55,12,9);
 assert(warm.width==small.width+30);

 /* Scaled panel has wider interactive slots and still fits the corridor. */
 IslandCenterGeometry scaled=island_center_geometry_sized(2560,300,2150,24,25,16,12,59,24,19,24);
 assert(scaled.width>small.width);
 assert(scaled.title_width>=24);
 assert(scaled.x>=300&&scaled.x+scaled.width<=2150);
 IslandCenterGeometry scaled_long=island_center_geometry_sized(1920,420,1540,9999,30,13,9,59,24,19,24);
 assert(scaled_long.width==1120);
 assert(scaled_long.x==420);
 return 0;
}
