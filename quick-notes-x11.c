/* i3 Island v2.6: local UTF-8 plain-text editor, native Xlib/Xft.
 * No Tk, browser or additional runtime packages. Notes remain in the
 * v2.4 JSON file; compatible with already saved user edits.
 */
#define _POSIX_C_SOURCE 200809L
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/Xutil.h>
#if defined(__has_include) && __has_include(<X11/Xft/Xft.h>)
#include <X11/Xft/Xft.h>
#else
/* Build-only declarations when the test container lacks Xft -dev headers.
   The Arch target uses its installed Xft.h. */
typedef unsigned char FcChar8;
typedef struct _XftDraw XftDraw;
typedef struct _XftFont XftFont;
typedef struct { unsigned short red,green,blue,alpha; } XRenderColor;
typedef struct { unsigned short width,height;short x,y,xOff,yOff; } XGlyphInfo;
typedef struct { unsigned long pixel;XRenderColor color; } XftColor;
extern XftDraw *XftDrawCreate(Display *,Drawable,Visual *,Colormap);
extern void XftDrawDestroy(XftDraw *);
extern XftFont *XftFontOpenName(Display *,int,const char *);
extern int XftColorAllocName(Display *,const Visual *,Colormap,const char *,XftColor *);
extern void XftTextExtentsUtf8(Display *,XftFont *,const FcChar8 *,int,XGlyphInfo *);
extern void XftDrawStringUtf8(XftDraw *,const XftColor *,XftFont *,int,int,const FcChar8 *,int);
#endif
#include <X11/keysym.h>
#include <errno.h>
#include <fcntl.h>
#include <locale.h>
#include <wchar.h>
#include <wctype.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

#define MAX_NOTES 100
#define MAX_TEXT 100000
#define MAX_TITLE 160
#define MAX_LINES 8192
#define PAD 22
#define TOP 62
#define BOTTOM 30

static const char *initial_title="Snaprime úvěry - postup";
static const char *initial_text=
"Dobrý den pane/í ..., tady David Luža.\n\n"
"Volám kvůli tomu krátkému dotazníku ohledně financování, který jste na sociálních sítích vyplnil/a.\n\n"
"Nebudu vás zdržovat — jen si rychle ověřím pár věcí, abych věděl, jestli má smysl něco řešit:\n\n"
"Vy jste z  ...?\n\n"
"0) Máte příjem ze zaměstnání a nebo podnikáte? Máte nebo měl jste splátku úvěru po splatnosti o jeden den třeba jenom??\n"
"1) Co byste chtěl financovat a jakým způsobem?\n"
"2) Je možné že to nevyřešíme najednou, bude to třeba několik etap a vším Vás provedu\n"
"3) Jaký máte věk, příjem (výdaje) a pracovní pozici?\n"
"4) Žijete sám a nebo máte partnerku?\n"
"5) Máte děti? Jméno a věk\n"
"6) Máte ve vlastnictví nějakou nemovitost? Jakou má hodnotu?\n"
"7) Pokud má dluh na hraně tak mu to přesně popíšu a řeším rovnou další postup\n"
"8) Je někdo kdo by mohl pomoct se splácením?\n"
"9) Ještě nějaká fakta, která považujete za důležité a měli bychom si to říct?\n"
"10) Máte nějaké úspory?\n"
"11) Máte nějaký nápad jak tu Vaší situaci vyřešit?\n"
"12) Kdyby se vám něco stalo tak myslel jste na tuhle situaci? (dotazy ohledně životka pokud projeví zájem)\n"
"13) Byla to dnes nuda nebo super, jaké to vlastně bylo?";

typedef struct { char id[64], title[MAX_TITLE]; char *text; } Note;
typedef struct { size_t a,b; } Line;
static Note notes[MAX_NOTES]; static int count=0,selected=0;
static char path[2048],dir[2048],lockpath[2048]; static int lockfd=-1;
static Display *d;static Window w;static GC gc;static XftFont *font;static XftDraw *xdraw;static XftColor cf,cm,cg,cr;
static XIM im;static XIC ic;
static Atom wm_delete,clipboard,utf8,selection_property,targets;
static unsigned long bg,surface,fg,muted,gold,red,highlight,hoverbg;
static int width=1060,height=780,lh=26,ascent=18;
static int scrolltop=0, dirty=0,title_mode=0,confirm_delete=0,select_all=0;
static int nav_next_x=0;
/* Selection uses UTF-8 byte offsets, always aligned to a code point. */
static size_t mark_a=0,mark_b=0,drag_anchor=0;
static int dragging=0,hover_button=0,pressed_button=0,click_count=0;
static Time last_click_time=0;
static int last_click_x=-100,last_click_y=-100;
static Atom primary_selection;

static char edit_title[MAX_TITLE],*clip_text=NULL;
static size_t caret=0,title_caret=0;
static Line lines[MAX_LINES];static int linecount=0;


static void fatal(const char *msg) {fprintf(stderr,"quick-notes-x11: %s\n",msg);exit(1);}
static void notify(const char *fmt,...) {va_list ap;va_start(ap,fmt);fprintf(stderr,"quick-notes-x11: ");vfprintf(stderr,fmt,ap);fprintf(stderr,"\n");va_end(ap);}
static void skipws(const char **p){while(**p==' '||**p=='\n'||**p=='\r'||**p=='\t')(*p)++;}
static int mkdirs(const char *p){char b[2048];size_t i,n=strlen(p);if(n>=sizeof b)return -1;strcpy(b,p);for(i=1;i<n;i++)if(b[i]=='/'){b[i]=0;if(mkdir(b,0700)<0&&errno!=EEXIST)return -1;b[i]='/';}if(mkdir(b,0700)<0&&errno!=EEXIST)return -1;return 0;}
static char *readall(const char *name){FILE *f=fopen(name,"rb");long l;char *b;if(!f)return NULL;if(fseek(f,0,SEEK_END)!=0||(l=ftell(f))<0||l>2000000||fseek(f,0,SEEK_SET)!=0){fclose(f);return NULL;}b=malloc((size_t)l+1);if(!b){fclose(f);return NULL;}if(fread(b,1,(size_t)l,f)!=(size_t)l){free(b);fclose(f);return NULL;}b[l]=0;fclose(f);return b;}
static int utf8_put(char *out,size_t cap,size_t *n,unsigned u){if(u>0x10ffff||(u>=0xd800&&u<=0xdfff))return -1;unsigned char v[4];int bytes=0;if(u<0x80){v[0]=u;bytes=1;}else if(u<0x800){v[0]=0xc0|(u>>6);v[1]=0x80|(u&63);bytes=2;}else if(u<0x10000){v[0]=0xe0|(u>>12);v[1]=0x80|((u>>6)&63);v[2]=0x80|(u&63);bytes=3;}else{v[0]=0xf0|(u>>18);v[1]=0x80|((u>>12)&63);v[2]=0x80|((u>>6)&63);v[3]=0x80|(u&63);bytes=4;}if(*n+(size_t)bytes>=cap)return -1;memcpy(out+*n,v,bytes);*n+=bytes;return 0;}
static int hex4(const char **p,unsigned *u){int j;*u=0;for(j=0;j<4;j++){char c=*(*p)++;unsigned v;if(c>='0'&&c<='9')v=(unsigned)(c-'0');else if(c>='a'&&c<='f')v=(unsigned)(c-'a'+10);else if(c>='A'&&c<='F')v=(unsigned)(c-'A'+10);else return -1;*u=*u*16+v;}return 0;}
static char *jsonstring(const char **p){size_t n=0,cap=MAX_TEXT+MAX_TITLE+512;char *out=malloc(cap);if(!out)return NULL;if(*(*p)++!='"')goto bad;while(**p&&**p!='"'){unsigned char c=(unsigned char)*(*p)++;if(c<32)goto bad;if(c=='\\'){unsigned u,v;c=(unsigned char)*(*p)++;switch(c){case 'n':c='\n';break;case 'r':c='\r';break;case 't':c='\t';break;case 'b':c='\b';break;case 'f':c='\f';break;case '/':case '"':case '\\':break;case 'u':if(hex4(p,&u))goto bad;if(u>=0xd800&&u<=0xdbff){if((*p)[0]!='\\'||(*p)[1]!='u')goto bad;*p+=2;if(hex4(p,&v)||v<0xdc00||v>0xdfff)goto bad;u=0x10000+((u-0xd800)<<10)+(v-0xdc00);}if(utf8_put(out,cap,&n,u))goto bad;continue;default:goto bad;}}if(n+1>=cap)goto bad;out[n++]=(char)c;}if(**p!='"')goto bad;(*p)++;out[n]=0;return out;bad:free(out);return NULL;}
static int expect(const char **p,char c){skipws(p);if(**p!=c)return -1;(*p)++;return 0;}
static int parse_notes(const char *buf){const char *p=buf;int version=0,saw_items=0;char *key=NULL;
if(expect(&p,'{'))return -1;
while(1){skipws(&p);if(*p=='}'){p++;break;}key=jsonstring(&p);if(!key||expect(&p,':'))goto bad;
if(!strcmp(key,"version")){skipws(&p);if(*p!='1')goto bad;p++;version=1;}
else if(!strcmp(key,"items")){if(expect(&p,'['))goto bad;saw_items=1;while(1){Note a={0};skipws(&p);if(*p==']'){p++;break;}if(count>=MAX_NOTES||expect(&p,'{'))goto bad;
while(1){char *k,*v;skipws(&p);if(*p=='}'){p++;break;}k=jsonstring(&p);if(!k||expect(&p,':')){free(k);free(a.text);goto bad;}skipws(&p);v=jsonstring(&p);if(!v){free(k);free(a.text);goto bad;}
if(!strcmp(k,"id")){if(strlen(v)>=sizeof a.id){free(k);free(v);free(a.text);goto bad;}strcpy(a.id,v);}
else if(!strcmp(k,"title")){if(strlen(v)>=sizeof a.title){free(k);free(v);free(a.text);goto bad;}strcpy(a.title,v);}
else if(!strcmp(k,"text")){free(a.text);a.text=v;v=NULL;}
free(k);free(v);skipws(&p);if(*p==','){p++;continue;}if(*p=='}')continue;free(a.text);goto bad;}
if(!a.id[0]||!a.title[0]||!a.text||strlen(a.text)>MAX_TEXT){free(a.text);goto bad;}
for(int j=0;j<count;j++)if(!strcmp(notes[j].id,a.id)){free(a.text);goto bad;}
notes[count++]=a;skipws(&p);if(*p==','){p++;continue;}if(*p==']')continue;goto bad;
}}
else goto bad;
free(key);key=NULL;skipws(&p);if(*p==','){p++;continue;}if(*p=='}')continue;goto bad;}
skipws(&p);return version&&saw_items&&!*p?0:-1;
bad:free(key);return -1;}
static int jsonwrite(FILE *f,const char *s){if(fputc('"',f)==EOF)return -1;for(const unsigned char *p=(const unsigned char*)s;*p;p++){if(*p=='"'||*p=='\\'){if(fputc('\\',f)==EOF||fputc(*p,f)==EOF)return -1;}else if(*p=='\n'){if(fputs("\\n",f)==EOF)return -1;}else if(*p=='\r'){if(fputs("\\r",f)==EOF)return -1;}else if(*p=='\t'){if(fputs("\\t",f)==EOF)return -1;}else if(*p<32){if(fprintf(f,"\\u%04x",*p)<0)return -1;}else if(fputc(*p,f)==EOF)return -1;}return fputc('"',f)==EOF?-1:0;}
static int save(void){char tmp[2100];int fd;FILE *f;int fail=0;
if(!dirty)return 0;
snprintf(tmp,sizeof tmp,"%s/.notes-XXXXXX",dir);fd=mkstemp(tmp);if(fd<0)return -1;fchmod(fd,0600);f=fdopen(fd,"wb");if(!f){close(fd);unlink(tmp);return -1;}
if(fputs("{\n  \"version\": 1,\n  \"items\": [\n",f)==EOF)fail=1;
for(int i=0;i<count&&!fail;i++){Note *n=&notes[i];if(fputs("    {\"id\": ",f)==EOF||jsonwrite(f,n->id)||fputs(", \"title\": ",f)==EOF||jsonwrite(f,n->title)||fputs(", \"text\": ",f)==EOF||jsonwrite(f,n->text)||fputs(i==count-1?"}\n":"},\n",f)==EOF)fail=1;}
if(fputs("  ]\n}\n",f)==EOF)fail=1;
if(fflush(f)||fsync(fd))fail=1;
if(fclose(f))fail=1;
if(fail||rename(tmp,path)<0){unlink(tmp);return -1;}dirty=0;return 0;}
static void new_note(void){Note *n;static unsigned seq=0;if(count>=MAX_NOTES)return;n=&notes[count++];snprintf(n->id,sizeof n->id,"local-%ld-%ld-%u",(long)time(NULL),(long)getpid(),++seq);snprintf(n->title,sizeof n->title,"Nový postup");n->text=strdup("");selected=count-1;caret=0;scrolltop=0;dirty=1;}
static void init_storage(void){const char *home=getenv("HOME"),*xdg=getenv("XDG_STATE_HOME");char *b;if(!home)fatal("Chybí HOME.");if(xdg&&*xdg)snprintf(dir,sizeof dir,"%s/i3-island/quick-notes",xdg);else snprintf(dir,sizeof dir,"%s/.local/state/i3-island/quick-notes",home);
if(mkdirs(dir))fatal("Nelze vytvořit adresář pro taháky.");
if(strlen(dir)+sizeof("/notes.json")>=sizeof path)fatal("Příliš dlouhá cesta k poznámkám.");
strcpy(path,dir);strcat(path,"/notes.json");
strcpy(lockpath,dir);strcat(lockpath,"/.native-editor.lock");lockfd=open(lockpath,O_CREAT|O_RDWR,0600);if(lockfd<0||flock(lockfd,LOCK_EX|LOCK_NB)<0)fatal("Editor už běží nebo soubor nelze zamknout.");b=readall(path);
if(b){int ok=parse_notes(b);free(b);if(ok)fatal("Soubor notes.json je poškozen nebo v jiném formátu; žádná data se nepřepíší.");}
else if(errno==ENOENT){new_note();snprintf(notes[0].title,sizeof notes[0].title,"%s",initial_title);free(notes[0].text);notes[0].text=strdup(initial_text);if(save())fatal("Nelze vytvořit počáteční postup.");}else fatal("Nelze číst stávající notes.json.");}
static unsigned long color(const char *hex){XColor c;Colormap cm=DefaultColormap(d,DefaultScreen(d));if(!XParseColor(d,cm,hex,&c)||!XAllocColor(d,cm,&c))fatal("Nelze nastavit barvy.");return c.pixel;}
static void box(int x,int y,int ww,int hh,unsigned long c){XSetForeground(d,gc,c);XFillRectangle(d,w,gc,x,y,(unsigned)ww,(unsigned)hh);}
static void drawtext(int x,int y,const char *s,size_t n,unsigned long c){if(!s||!n)return;const XftColor *cl=c==gold?&cg:c==red?&cr:c==muted?&cm:&cf;XftDrawStringUtf8(xdraw,cl,font,x,y,(const FcChar8*)s,(int)n);}
static int tw(const char *s,size_t n){XGlyphInfo ext={0};if(!n)return 0;XftTextExtentsUtf8(d,font,(const FcChar8*)s,(int)n,&ext);return ext.xOff;}
static int nextutf(const char *s,size_t len,size_t pos){if(pos>=len)return (int)len;pos++;while(pos<len&&((unsigned char)s[pos]&0xc0)==0x80)pos++;return (int)pos;}
static size_t prevutf(const char *s,size_t pos){if(!pos)return 0;--pos;while(pos&&((unsigned char)s[pos]&0xc0)==0x80)--pos;return pos;}
static Note *cur(void){return count?&notes[selected]:NULL;}
static size_t sel_lo(void){return mark_a<mark_b?mark_a:mark_b;}
static size_t sel_hi(void){return mark_a>mark_b?mark_a:mark_b;}
static int has_selection(void){return select_all||(mark_a!=mark_b);}
static void clear_selection(void){select_all=0;mark_a=mark_b=caret;}
static int erase_selection(Note *n){
  if(!n||!has_selection())return 0;
  size_t len=strlen(n->text),a=select_all?0:sel_lo(),b=select_all?len:sel_hi();
  if(a>len)a=len;
  if(b>len)b=len;
  memmove(n->text+a,n->text+b,len-b+1);
  caret=a;mark_a=mark_b=a;select_all=0;dirty=1;return 1;
}
static int char_class(const char *s,size_t len,size_t pos){
  if(pos>=len)return -1;
  mbstate_t state={0};wchar_t wc=0;
  size_t sz=mbrtowc(&wc,s+pos,len-pos,&state);
  if(sz==(size_t)-1||sz==(size_t)-2||sz==0)wc=(unsigned char)s[pos];
  if(iswalnum(wc)||wc==L'_')return 1;
  if(iswspace(wc))return 0;
  return 2;
}
static void select_word(size_t pos){
  Note *n=cur();if(!n)return;const char *s=n->text;size_t len=strlen(s);
  if(!len){clear_selection();return;}
  if(pos>=len)pos=prevutf(s,len);
  int kind=char_class(s,len,pos);
  size_t a=pos,b=(size_t)nextutf(s,len,pos);
  while(a>0){size_t old=prevutf(s,a);if(char_class(s,len,old)!=kind)break;a=old;}
  while(b<len&&char_class(s,len,b)==kind)b=(size_t)nextutf(s,len,b);
  mark_a=a;mark_b=b;caret=b;select_all=0;
}
/* A sentence ends at .!? or a line break; consecutive punctuation belongs
   to the same sentence. Text stays in its original UTF-8 encoding. */
static int sentence_boundary(unsigned char c){return c=='.'||c=='!'||c=='?'||c=='\n';}
static void select_sentence(size_t pos){
  Note *n=cur();if(!n)return;const char *s=n->text;size_t len=strlen(s);
  if(!len){clear_selection();return;}
  if(pos>=len)pos=prevutf(s,len);
  size_t a=pos,b=pos;
  while(a>0){size_t prev=prevutf(s,a);if(sentence_boundary((unsigned char)s[prev]))break;a=prev;}
  while(a<pos&&((unsigned char)s[a]==' '||(unsigned char)s[a]=='\t'))a++;
  while(b<len&&!sentence_boundary((unsigned char)s[b]))b=(size_t)nextutf(s,len,b);
  if(b<len&&s[b]!='\n'){
    do {b=(size_t)nextutf(s,len,b);} while(b<len&&(s[b]=='.'||s[b]=='!'||s[b]=='?'));
  }
  mark_a=a;mark_b=b;caret=b;select_all=0;
}

static void commit_title(void){
  Note *n=cur();
  if(title_mode&&n&&edit_title[0]&&strcmp(n->title,edit_title)){
    snprintf(n->title,sizeof n->title,"%s",edit_title);
    dirty=1;
  }
  title_mode=0;
}
static void make_lines(void){Note *n=cur();size_t len;int maxw=width-2*PAD-12;linecount=0;if(!n)return;const char *s=n->text;len=strlen(s);size_t start=0,pos=0;while(pos<len&&linecount<MAX_LINES-2){if(s[pos]=='\n'){lines[linecount++]=(Line){start,pos};start=++pos;continue;}size_t next=(size_t)nextutf(s,len,pos);if(tw(s+start,next-start)>maxw&&pos>start){lines[linecount++]=(Line){start,pos};start=pos;continue;}pos=next;}if(linecount<MAX_LINES)lines[linecount++]=(Line){start,len};if(linecount<1)lines[linecount++]=(Line){0,0};if(getenv("ISLAND_NOTES_DEBUG")){fprintf(stderr,"lines=%d maxw=%d ",linecount,maxw);for(int i=0;i<3&&i<linecount;i++)fprintf(stderr,"%zu-%zu ",lines[i].a,lines[i].b);fprintf(stderr,"\n");}}
static int line_for_caret(void){for(int j=0;j<linecount;j++){if(caret>=lines[j].a&&caret<=lines[j].b)return j;}return linecount-1;}
static void keep_caret_visible(void){int row=line_for_caret(),visible=(height-TOP-BOTTOM-2*PAD)/lh;if(visible<1)visible=1;if(row<scrolltop)scrolltop=row;if(row>=scrolltop+visible)scrolltop=row-visible+1;if(scrolltop<0)scrolltop=0;}
static void redraw(void){char hdr[400],footer[200];Note *n=cur();int row,visible;
box(0,0,width,height,bg);box(0,0,width,TOP,surface);box(0,height-BOTTOM,width,BOTTOM,surface);
if(!n){drawtext(PAD,40,"Žádné postupy. Klikni +",strlen("Žádné postupy. Klikni +"),fg);}
else if(title_mode){snprintf(hdr,sizeof hdr,"Název: %s",edit_title);drawtext(PAD,40,hdr,strlen(hdr),gold);}
else{
 snprintf(hdr,sizeof hdr,"%d/%d  %s",selected+1,count,n->title);
 size_t l=strlen(hdr);while(l&&tw(hdr,l)>width-390){l=prevutf(hdr,l);}
 drawtext(PAD,40,"‹",strlen("‹"),gold);
 drawtext(PAD+26,40,hdr,l,gold);
 nav_next_x=PAD+34+tw(hdr,l);
 drawtext(nav_next_x,40,"›",strlen("›"),gold);
}
/* Hover and active-press feedback is visible even before a click completes. */
box(width-278,12,52,38,pressed_button==1?gold:hover_button==1?hoverbg:highlight);
box(width-220,12,46,38,pressed_button==2?gold:hover_button==2?hoverbg:highlight);
box(width-168,12,74,38,pressed_button==3?gold:hover_button==3?hoverbg:highlight);
box(width-88,12,76,38,pressed_button==4?gold:hover_button==4?hoverbg:highlight);
drawtext(width-258,37,"+",1,pressed_button==1?bg:gold);
drawtext(width-204,37,"×",strlen("×"),pressed_button==2?bg:red);
drawtext(width-158,37,"Uložit",strlen("Uložit"),pressed_button==3?bg:fg);
drawtext(width-80,37,"Zavřít",strlen("Zavřít"),pressed_button==4?bg:fg);
if(!n){XFlush(d);return;}make_lines();visible=(height-TOP-BOTTOM-2*PAD)/lh;int y0=TOP+PAD+ascent;
for(row=scrolltop;row<linecount&&row<scrolltop+visible;row++){
 Line l=lines[row];int y=y0+(row-scrolltop)*lh;if(has_selection()){
   size_t a=select_all?0:sel_lo(),b=select_all?strlen(n->text):sel_hi();
   if(b>l.a&&a<l.b){
     if(a<l.a)a=l.a;
     if(b>l.b)b=l.b;
     int sx=PAD+tw(n->text+l.a,a-l.a);
     int ex=PAD+tw(n->text+l.a,b-l.a);
     if(ex>sx)box(sx,y-ascent-3,ex-sx,lh,highlight);
   }
 }
 drawtext(PAD,y,n->text+l.a,l.b-l.a,fg);
 if(!title_mode&&!has_selection()&&caret>=l.a&&caret<=l.b){int x=PAD+tw(n->text+l.a,caret-l.a);box(x,y-ascent,2,lh-4,gold);}
}
snprintf(footer,sizeof footer,"Ctrl+S uložit · Ctrl+N nový · F2 název · Ctrl+C kopírovat · Ctrl+V vložit · Ctrl+Del smazat%s",dirty?"   • neuloženo":"");drawtext(PAD,height-9,footer,strlen(footer),muted);
if(confirm_delete){box(0,TOP,width,44,red);const char *str="Opravdu smazat? Klikni znovu na ×. (Esc zruší)";drawtext(PAD,TOP+30,str,strlen(str),bg);}XFlush(d);
}
static int text_insert(Note *n,const char *s,size_t nbytes){size_t len=strlen(n->text);char *p;size_t removed=has_selection()?(select_all?len:sel_hi()-sel_lo()):0;if(nbytes>MAX_TEXT||len-removed+nbytes>MAX_TEXT)return -1;if(removed)erase_selection(n);len=strlen(n->text);p=realloc(n->text,len+nbytes+1);if(!p)return -1;n->text=p;memmove(p+caret+nbytes,p+caret,len-caret+1);memcpy(p+caret,s,nbytes);caret+=nbytes;dirty=1;clear_selection();return 0;}
static void copy_clipboard(void){
  Note *n=cur();free(clip_text);clip_text=NULL;
  if(!n)clip_text=strdup("");
  else if(has_selection()){
    size_t a=select_all?0:sel_lo(),b=select_all?strlen(n->text):sel_hi();
    clip_text=strndup(n->text+a,b-a);
  }else clip_text=strdup(n->text);
  XSetSelectionOwner(d,clipboard,w,CurrentTime);
}
static void clipboard_request(XSelectionRequestEvent *e){XEvent reply={0};Atom prop=e->property?e->property:e->target;reply.xselection.type=SelectionNotify;reply.xselection.display=e->display;reply.xselection.requestor=e->requestor;reply.xselection.selection=e->selection;reply.xselection.target=e->target;reply.xselection.time=e->time;reply.xselection.property=None;
if(e->target==utf8||e->target==XA_STRING){
 const char *s=clip_text?clip_text:"";size_t sz=strlen(s);
 Note *n=cur();
 if(e->selection==primary_selection){
   s="";sz=0;
   if(n&&has_selection()){
     size_t a=select_all?0:sel_lo(),b=select_all?strlen(n->text):sel_hi();
     s=n->text+a;sz=b-a;
   }
 }
 XChangeProperty(d,e->requestor,prop,e->target,8,PropModeReplace,(unsigned char*)s,(int)sz);
 reply.xselection.property=prop;
}
else if(e->target==targets){Atom types[]={targets,utf8,XA_STRING};XChangeProperty(d,e->requestor,prop,XA_ATOM,32,PropModeReplace,(unsigned char*)types,3);reply.xselection.property=prop;}
XSendEvent(d,e->requestor,False,0,&reply);XFlush(d);}
static void paste_notify(XSelectionEvent *e){Atom actual;int fmt;unsigned long items,after;unsigned char *out=NULL;Note *n=cur();if(e->property==None||!n)return;
if(XGetWindowProperty(d,w,selection_property,0,MAX_TEXT/4,True,AnyPropertyType,&actual,&fmt,&items,&after,&out)==Success&&out&&fmt==8){size_t len=(size_t)items;char *text=malloc(len+1);if(text){memcpy(text,out,len);text[len]=0;if(title_mode){/* Paste into title field only if short and single-line. */for(size_t i=0;i<len;i++)if(text[i]=='\n'||text[i]=='\r')text[i]=' ';len=strlen(text);size_t old=strlen(edit_title);if(old+len<MAX_TITLE){memmove(edit_title+title_caret+len,edit_title+title_caret,old-title_caret+1);memcpy(edit_title+title_caret,text,len);title_caret+=len;}}else if(text_insert(n,text,len))notify("Příliš dlouhý text.");free(text);}}
if(out)XFree(out);
make_lines();keep_caret_visible();redraw();}
static void switch_note(int delta){commit_title();if(count<1)return;selected=(selected+delta+count)%count;caret=0;scrolltop=0;clear_selection();confirm_delete=0;redraw();}
static void delete_current(void){if(count<1)return;if(!confirm_delete){confirm_delete=1;redraw();return;}free(notes[selected].text);for(int j=selected;j<count-1;j++)notes[j]=notes[j+1];count--;if(selected>=count)selected=count-1;if(count<1){selected=0;}title_mode=0;dirty=1;caret=0;scrolltop=0;clear_selection();confirm_delete=0;if(save())notify("Uložení po smazání selhalo.");redraw();}
static void edit_key(KeySym sym,const char *buf,int n,unsigned state){Note *note=cur();int ctrl=(state&ControlMask)!=0;
if(!note){if(ctrl&&(sym==XK_n||sym==XK_N)){new_note();edit_title[0]=0;title_caret=0;title_mode=1;redraw();}return;}
if(sym==XK_Escape){confirm_delete=0;if(title_mode)title_mode=0;redraw();return;}
if(ctrl&&(sym==XK_s||sym==XK_S)){commit_title();if(save())notify("Uložení selhalo.");redraw();return;}
if(ctrl&&(sym==XK_n||sym==XK_N)){if(count>=MAX_NOTES)return;commit_title();new_note();edit_title[0]=0;title_caret=0;title_mode=1;redraw();return;}
if(ctrl&&(sym==XK_c||sym==XK_C)){copy_clipboard();return;}
if(ctrl&&(sym==XK_v||sym==XK_V)){XConvertSelection(d,clipboard,utf8,selection_property,w,CurrentTime);return;}
if(ctrl&&(sym==XK_Delete||sym==XK_BackSpace)){delete_current();return;}
if(ctrl&&(sym==XK_a||sym==XK_A)){if(title_mode){title_caret=0;edit_title[0]=0;}else{select_all=1;mark_a=0;mark_b=caret=strlen(note->text);}redraw();return;}
if(sym==XK_F2){title_mode=1;snprintf(edit_title,sizeof edit_title,"%s",note->title);title_caret=strlen(edit_title);redraw();return;}
if(ctrl&&(sym==XK_Tab||sym==XK_Right)){switch_note(1);return;}
if(ctrl&&sym==XK_Left){switch_note(-1);return;}
if(title_mode){size_t len=strlen(edit_title);if(sym==XK_Return||sym==XK_KP_Enter){if(edit_title[0]){snprintf(note->title,MAX_TITLE,"%s",edit_title);note->title[MAX_TITLE-1]=0;dirty=1;}title_mode=0;redraw();return;}
if(sym==XK_BackSpace&&title_caret){size_t a=prevutf(edit_title,title_caret);memmove(edit_title+a,edit_title+title_caret,len-title_caret+1);title_caret=a;}
else if(sym==XK_Delete&&title_caret<len){size_t b=nextutf(edit_title,len,title_caret);memmove(edit_title+title_caret,edit_title+b,len-b+1);}
else if(sym==XK_Left&&title_caret)title_caret=prevutf(edit_title,title_caret);
else if(sym==XK_Right&&title_caret<len)title_caret=(size_t)nextutf(edit_title,len,title_caret);
else if(sym==XK_Home)title_caret=0;else if(sym==XK_End)title_caret=len;
else if(n>0&&!ctrl&&buf[0]>=32&&len+(size_t)n<MAX_TITLE){memmove(edit_title+title_caret+n,edit_title+title_caret,len-title_caret+1);memcpy(edit_title+title_caret,buf,(size_t)n);title_caret+=(size_t)n;}
redraw();return;}
size_t len=strlen(note->text);
if(sym==XK_Left&&has_selection()){caret=sel_lo();clear_selection();}
else if(sym==XK_Left&&caret){caret=prevutf(note->text,caret);clear_selection();}
else if(sym==XK_Right&&has_selection()){caret=sel_hi();clear_selection();}
else if(sym==XK_Right&&caret<len){caret=(size_t)nextutf(note->text,len,caret);clear_selection();}
else if(sym==XK_BackSpace){if(erase_selection(note)){}else if(caret){size_t a=prevutf(note->text,caret);memmove(note->text+a,note->text+caret,len-caret+1);caret=a;dirty=1;}clear_selection();}
else if(sym==XK_Delete){if(erase_selection(note)){}else if(caret<len){size_t b=nextutf(note->text,len,caret);memmove(note->text+caret,note->text+b,len-b+1);dirty=1;}clear_selection();}
else if(sym==XK_Return||sym==XK_KP_Enter){text_insert(note,"\n",1);}
else if(sym==XK_Tab){text_insert(note,"    ",4);}
else if(sym==XK_Home){make_lines();int j=line_for_caret();caret=lines[j].a;clear_selection();}
else if(sym==XK_End){make_lines();int j=line_for_caret();caret=lines[j].b;clear_selection();}
else if(sym==XK_Up||sym==XK_Down){make_lines();int j=line_for_caret(),newj=j+(sym==XK_Up?-1:1);if(newj>=0&&newj<linecount){size_t col=caret-lines[j].a;caret=lines[newj].a+col;if(caret>lines[newj].b)caret=lines[newj].b;}clear_selection();}
else if(sym==XK_Page_Up||sym==XK_Page_Down){int visible=(height-TOP-BOTTOM-2*PAD)/lh;scrolltop+=sym==XK_Page_Up?-visible:visible;if(scrolltop<0)scrolltop=0;if(scrolltop>=linecount)scrolltop=linecount-1;redraw();return;}
else if(n>0&&!ctrl&&(unsigned char)buf[0]>=32){if(text_insert(note,buf,(size_t)n))notify("Dosažen limit textu.");}
make_lines();keep_caret_visible();redraw();}
/* All hit testing is computed from the live window size. */
static int toolbar_hit(int x,int y){
  if(y<12||y>=50)return 0;
  if(x>=width-278&&x<width-226)return 1;
  if(x>=width-220&&x<width-174)return 2;
  if(x>=width-168&&x<width-94)return 3;
  if(x>=width-88&&x<width-12)return 4;
  return 0;
}
static size_t hit_text(int x,int y){
  Note *n=cur();if(!n)return 0;make_lines();
  int row=scrolltop+(y-(TOP+PAD))/lh;
  if(row<0)row=0;
  if(row>=linecount)row=linecount-1;
  Line l=lines[row];int target=x-PAD;size_t pos=l.a;
  if(target<=0)return pos;
  while(pos<l.b){
    size_t next=(size_t)nextutf(n->text,l.b,pos);
    int left=tw(n->text+l.a,pos-l.a);
    int right=tw(n->text+l.a,next-l.a);
    if(target<(left+right)/2)break;
    pos=next;
  }
  return pos;
}
static void primary_own(void){XSetSelectionOwner(d,primary_selection,w,CurrentTime);}
static void mouse_press(XButtonEvent *e){
 if(getenv("ISLAND_NOTES_DEBUG"))fprintf(stderr,"PRESS %d %d t=%lu\n", e->x,e->y,(unsigned long)e->time);
 if(e->button==Button4||e->button==Button5){
   make_lines();scrolltop+=e->button==Button4?-3:3;
   if(scrolltop<0)scrolltop=0;
   if(scrolltop>linecount-1)scrolltop=linecount-1;
   redraw();return;
 }
 if(e->button!=Button1)return;
 pressed_button=toolbar_hit(e->x,e->y);
 if(pressed_button){dragging=0;hover_button=pressed_button;redraw();return;}
 if(e->y<TOP){click_count=0;
   if(e->x<PAD+32){switch_note(-1);return;}
   if(e->x<width-315){
     if(!cur())return;
     if(e->x>=nav_next_x-8&&e->x<=nav_next_x+26&&!title_mode)switch_note(1);
     else if(e->x<PAD+25&&!title_mode)switch_note(-1);
     else{title_mode=1;snprintf(edit_title,sizeof edit_title,"%s",cur()->title);title_caret=strlen(edit_title);redraw();}
   }
   return;
 }
 if(e->y>=TOP+PAD&&e->y<height-BOTTOM&&cur()){
   size_t pos=hit_text(e->x,e->y);
   if(last_click_time&&e->time>=last_click_time&&e->time-last_click_time<=400&&
      abs(e->x-last_click_x)<=5&&abs(e->y-last_click_y)<=5){click_count++;}
   else click_count=1;
   if(click_count>3)click_count=1;
   last_click_time=e->time;last_click_x=e->x;last_click_y=e->y;
   caret=pos;title_mode=0;confirm_delete=0;select_all=0;
   if(click_count==2){select_word(pos);primary_own();dragging=0;if(getenv("ISLAND_NOTES_DEBUG"))fprintf(stderr,"DOUBLE %zu-%zu\n", mark_a,mark_b);}
   else if(click_count==3){select_sentence(pos);primary_own();dragging=0;}
   else{mark_a=mark_b=drag_anchor=pos;dragging=1;}
   keep_caret_visible();redraw();
 }
}
static void mouse_release(XButtonEvent *e){
 if(e->button!=Button1)return;
 if(dragging){
   dragging=0;size_t pos=hit_text(e->x,e->y);
   mark_a=drag_anchor;mark_b=caret=pos;
   if(has_selection())primary_own();
   keep_caret_visible();redraw();return;
 }
 int button=pressed_button;pressed_button=0;
 hover_button=toolbar_hit(e->x,e->y);
 if(!button||button!=hover_button){redraw();return;}
 if(button==1){if(count<MAX_NOTES){commit_title();new_note();edit_title[0]=0;title_caret=0;title_mode=1;}}
 else if(button==2)delete_current();
 else if(button==3){commit_title();if(save())notify("Nelze uložit změny.");}
 else if(button==4){commit_title();if(save())notify("Nelze uložit změny.");else{XDestroyWindow(d,w);w=0;return;}}
 redraw();
}
static void mouse_motion(XMotionEvent *e){
 int hover=toolbar_hit(e->x,e->y);
 if(hover!=hover_button){hover_button=hover;if(!dragging)redraw();}
 if(dragging&&(e->state&Button1Mask)&&cur()){
   size_t pos=hit_text(e->x,e->y);
   if(mark_b!=pos){mark_a=drag_anchor;mark_b=caret=pos;select_all=0;
     if(has_selection())primary_own();
     keep_caret_visible();redraw();}
 }
}
static void setup_x(void){
XSetWindowAttributes a={0};int scr;
setlocale(LC_ALL,"");d=XOpenDisplay(NULL);if(!d)fatal("Nelze otevřít X11 displej.");scr=DefaultScreen(d);
font=XftFontOpenName(d,scr,"DejaVu Sans:size=14");
if(!font)font=XftFontOpenName(d,scr,"sans:size=14");
if(!font)fatal("Nelze načíst systémové Xft fonty.");
/* The widget has fixed, comfortable line metrics; Xft supplies the correct UTF-8 widths. */
lh=30;ascent=23;
int screenw=DisplayWidth(d,scr),screenh=DisplayHeight(d,scr);
if(width>screenw-70)width=screenw-70;
if(height>screenh-70)height=screenh-70;
if(width<500)width=500;
if(height<420)height=420;
a.background_pixel=BlackPixel(d,scr);
a.event_mask=ExposureMask|KeyPressMask|ButtonPressMask|ButtonReleaseMask|PointerMotionMask|LeaveWindowMask|StructureNotifyMask|FocusChangeMask;
w=XCreateWindow(d,RootWindow(d,scr),(screenw-width)/2,(screenh-height)/2,(unsigned)width,(unsigned)height,0,CopyFromParent,InputOutput,CopyFromParent,CWBackPixel|CWEventMask,&a);
XStoreName(d,w,"Obchodní taháky — i3 Island");XClassHint ch={"i3-island-notes","i3-island-notes"};XSetClassHint(d,w,&ch);
wm_delete=XInternAtom(d,"WM_DELETE_WINDOW",False);XSetWMProtocols(d,w,&wm_delete,1);
clipboard=XInternAtom(d,"CLIPBOARD",False);primary_selection=XA_PRIMARY;utf8=XInternAtom(d,"UTF8_STRING",False);
targets=XInternAtom(d,"TARGETS",False);selection_property=XInternAtom(d,"_I3_ISLAND_NOTES_PASTE",False);
gc=XCreateGC(d,w,0,NULL);xdraw=XftDrawCreate(d,w,DefaultVisual(d,scr),DefaultColormap(d,scr));
if(!xdraw)fatal("Nelze vytvořit Xft vykreslování.");
bg=color("#282828");surface=color("#3c3836");fg=color("#ebdbb2");muted=color("#a89984");gold=color("#fabd2f");red=color("#fb4934");highlight=color("#504945");hoverbg=color("#665c54");
if(!XftColorAllocName(d,DefaultVisual(d,scr),DefaultColormap(d,scr),"#ebdbb2",&cf)||
   !XftColorAllocName(d,DefaultVisual(d,scr),DefaultColormap(d,scr),"#a89984",&cm)||
   !XftColorAllocName(d,DefaultVisual(d,scr),DefaultColormap(d,scr),"#fabd2f",&cg)||
   !XftColorAllocName(d,DefaultVisual(d,scr),DefaultColormap(d,scr),"#fb4934",&cr))fatal("Xft barvy nejsou dostupné.");
im=XOpenIM(d,NULL,NULL,NULL);
if(im)ic=XCreateIC(im,XNInputStyle,XIMPreeditNothing|XIMStatusNothing,XNClientWindow,w,XNFocusWindow,w,NULL);
/* Do not call XSetInputFocus before the window becomes viewable.
 * The old startup caused BadMatch and terminated the process on X11.
 * dwm (or another window manager) sets focus when it maps this window;
 * our FocusIn handler takes care of the input context. */
XMapRaised(d,w);XFlush(d);
}
int main(void){XEvent e;init_storage();setup_x();redraw();while(w){XNextEvent(d,&e);if(XFilterEvent(&e,w))continue;
switch(e.type){case Expose:if(!e.xexpose.count)redraw();break;
case ConfigureNotify:if(width!=e.xconfigure.width||height!=e.xconfigure.height){width=e.xconfigure.width;height=e.xconfigure.height;make_lines();keep_caret_visible();redraw();}break;
case FocusIn:if(ic)XSetICFocus(ic);redraw();break;case FocusOut:if(ic)XUnsetICFocus(ic);commit_title();if(dirty&&save())notify("Automatické uložení při ztrátě fokusu selhalo.");break;
case KeyPress:{KeySym sym=NoSymbol;char buf[1024]={0};int n=0;if(ic){Status st;n=Xutf8LookupString(ic,&e.xkey,buf,sizeof(buf)-1,&sym,&st);if(st==XBufferOverflow)n=0;}else n=XLookupString(&e.xkey,buf,sizeof(buf)-1,&sym,NULL);if(n<0)n=0;buf[n]=0;edit_key(sym,buf,n,e.xkey.state);break;}
case ButtonPress:mouse_press(&e.xbutton);break;
case ButtonRelease:mouse_release(&e.xbutton);break;
case MotionNotify:mouse_motion(&e.xmotion);break;
case LeaveNotify:if(hover_button){hover_button=0;redraw();}break;
case ClientMessage:if((Atom)e.xclient.data.l[0]==wm_delete){commit_title();if(save())notify("Uložení před zavřením selhalo.");else {XDestroyWindow(d,w);w=0;}}break;
case SelectionRequest:clipboard_request(&e.xselectionrequest);break;
case SelectionNotify:paste_notify(&e.xselection);break;
case DestroyNotify:w=0;break;default:break;}}
/* Xft draw wraps the already-destroyed window; display close frees resources. */
if(d)XCloseDisplay(d);
for(int i=0;i<count;i++)free(notes[i].text);
free(clip_text);if(lockfd>=0)close(lockfd);return 0;}
