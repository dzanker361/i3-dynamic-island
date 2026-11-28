#ifndef I3_NOTES_TARGET_H
#define I3_NOTES_TARGET_H
/* Choose the nearest *unoccupied* workspace on the current output.
 * Prefer the next higher number in a tie, then the lower number.
 * Never use a workspace assigned to another output; if none is free,
 * retain the current workspace rather than steal an occupied one.
 */
static int i3_notes_workspace(const int used[10],int current,int lo,int hi){
 if(lo<1||hi>9||lo>hi)return current;
 if(current<lo||current>hi)current=lo;
 for(int d=1;d<=hi-lo;d++){
  if(current+d<=hi&&!used[current+d])return current+d;
  if(current-d>=lo&&!used[current-d])return current-d;
 }
 return current;
}
#endif
