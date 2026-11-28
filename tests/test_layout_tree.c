/* Include the actual implementation and rename the application's main so
 * focused_parent_layout can be checked against representative i3 tree JSON. */
#define main i3_island_program_main
#include "../i3-island.c"
#undef main
#include <assert.h>
int main(void){
 char result[24]="";
 json_object *tree=json_tokener_parse(
  "{\"type\":\"workspace\",\"layout\":\"splith\",\"nodes\":[{\"type\":\"con\",\"layout\":\"stacked\",\"nodes\":[{\"type\":\"con\",\"focused\":true,\"name\":\"Window\"}]}]}");
 assert(tree);
 assert(focused_parent_layout(tree,NULL,result,sizeof result,0));
 assert(!strcmp(result,"stacked"));
 json_object_put(tree);
 tree=json_tokener_parse("{\"type\":\"workspace\",\"layout\":\"splith\",\"nodes\":[{\"type\":\"con\",\"focused\":true,\"name\":\"Window\"}]}");
 assert(tree);
 assert(focused_parent_layout(tree,NULL,result,sizeof result,0));
 assert(!strcmp(result,"splith"));
 json_object_put(tree);
 return 0;
}
