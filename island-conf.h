/* island-conf.h – ~/.config/i3-island/island.conf (1.0.25)
 *
 * Which modules the island shows, in which capsule and in which order.
 * Shared by i3-island.c (layout + thresholds) and i3-helper.c (which data
 * sources run, error notices). Same format as dwm Island 3.5. No allocation, never fails: anything it
 * does not understand is skipped and counted, a missing file = defaults.
 *
 *   left   = tags
 *   center = layout timer notes title weather caffeine
 *   right  = net cpu ram | battery | date | time
 *   style  = single (1.1: one capsule) | classic (three capsules)
 *   animace = 1 | 0  (1.1: fast width animation of the capsule)
 *   tagfont = Family (1.2: workspace glyphs in that font; default: dial)
 *   tagznak = <glyph> (1.6: one font glyph per workspace; 1.8.1: default
 *             U+F0BAF, "-" = blobs)
 *   tagostatni = tecky | znak (1.7: the other workspaces as big dots)
 *   skryvani = 0 | 1, skryt_klavesa = alt+space (4.8 / 1.9: auto-hide)
 *   [tagy] aktivni = <glyph|tecka|blob>  ostatni = …  barva_aktivni = #rrggbb
 *          barva_ostatni = #rrggbb  1..9 = <shown> [<other>] (4.8 / 1.9)
 *   [ram]  warn = 70  crit = 85
 *   [cpu]  warn = 60  crit = 85
 *   [net]  max_mbit = 100
 *   [launcher] terminal = alacritty   clients = ~/Dokumenty/_OVB
 *              current = __Aktuálně  key = super+f (i3)  clients_key =
 *              browser = (zen-browser, firefox, … xdg-open)
 *              player = (mpv-history / mpv)
 *
 * A capsule line that is missing keeps its default; "left =" (empty) hides
 * that capsule. '|' is a thin separator.
 */
#ifndef ISLAND_CONF_H
#define ISLAND_CONF_H

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
  IM_TAGS, IM_LAYOUT, IM_TIMER, IM_NOTES, IM_TITLE, IM_WEATHER, IM_CAFFEINE,
  IM_NET, IM_CPU, IM_RAM, IM_BATTERY, IM_DATE, IM_TIME, IM_COUNT,
  IM_SEP = 99 /* '|' */
};
static const char *const island_module_names[IM_COUNT] = {
    "tags", "layout", "timer", "notes",   "title", "weather", "caffeine",
    "net",  "cpu",    "ram",   "battery", "date",  "time"};

#define ISLAND_CAPS 3 /* 0 left, 1 center, 2 right */
#define ISLAND_CAP_ITEMS 24
static const char *const island_cap_names[ISLAND_CAPS] = {"left", "center",
                                                          "right"};

typedef struct {
  unsigned char item[ISLAND_CAPS][ISLAND_CAP_ITEMS];
  int n[ISLAND_CAPS];
  int ram_warn, ram_crit, cpu_warn, cpu_crit, net_max_mbit;
  int single; /* 1.1: style = single (one capsule) / classic */
  int anim;   /* 1.1: animace = 1/0, the capsule glides to its new width */
  char tagfont[64]; /* 1.2: tagfont = font family for the workspace glyphs */
  char tagglyph[16]; /* 1.6: tagznak = one Nerd Font glyph per workspace */
  int tagdots;       /* 1.7: tagostatni = tecky: glyph only on the shown one */
  /* [tagy] (dwm 4.8 / i3 1.9): look of each tag, [0] shown, [1] other.
   * Value: a glyph, "tecka", "blob" or "-"/empty = inherit. */
  char tag_def[2][16];
  char tag_one[9][2][16];
  unsigned long tag_col[2]; /* 0 = default, else 0xffRRGGBB */
  /* autohide (dwm 4.8 / i3 1.9): skryvani = 1 starts hidden,
   * skryt_klavesa = alt+space toggles pinned / auto-hidden */
  int autohide;
  char hide_key[48];
  /* [launcher] (v3.6 / 1.0.26): Alt+Space search */
  char terminal[128], clients[512], clients_current[128], key[48],
      clients_key[48], browser[256], player[256];
  int errors;      /* skipped lines / words */
  char first[120]; /* first problem, for the notice */
} IslandConf;

static inline void island_conf_defaults(IslandConf *c, int ram_warn, int ram_crit,
                                 int cpu_warn, int cpu_crit, int net_mbit) {
  static const unsigned char left[] = {IM_TAGS},
                             center[] = {IM_LAYOUT, IM_TIMER,   IM_NOTES,
                                         IM_TITLE,  IM_WEATHER, IM_CAFFEINE},
                             right[] = {IM_NET,  IM_CPU, IM_RAM,  IM_SEP,
                                        IM_BATTERY, IM_SEP, IM_DATE, IM_SEP,
                                        IM_TIME};
  memset(c, 0, sizeof *c);
  memcpy(c->item[0], left, sizeof left);
  c->n[0] = (int)sizeof left;
  memcpy(c->item[1], center, sizeof center);
  c->n[1] = (int)sizeof center;
  memcpy(c->item[2], right, sizeof right);
  c->n[2] = (int)sizeof right;
  c->ram_warn = ram_warn;
  c->ram_crit = ram_crit;
  c->cpu_warn = cpu_warn;
  c->cpu_crit = cpu_crit;
  c->net_max_mbit = net_mbit;
  c->single = 1;
  c->anim = 1;
  snprintf(c->terminal, sizeof c->terminal, "alacritty");
  snprintf(c->clients, sizeof c->clients, "~/Dokumenty/_OVB");
  snprintf(c->clients_current, sizeof c->clients_current, "__Aktuálně");
  snprintf(c->key, sizeof c->key, "super+f");
  /* 1.8.1: the glyph + dots are the default, even without the conf lines;
   * "tagznak = -" = blobs, "tagostatni = znak" = the glyph everywhere */
  snprintf(c->tagglyph, sizeof c->tagglyph, "%s", "\xf3\xb0\xae\xaf");
  c->tagdots = 1;
  snprintf(c->hide_key, sizeof c->hide_key, "alt+space");
  c->tagfont[0] = 0; /* 1.2.1: the dial; a font family here = glyphs */
}

static inline void island_conf_path(char *dst, size_t cap) {
  const char *cfg = getenv("XDG_CONFIG_HOME"), *home = getenv("HOME");
  if (cfg && *cfg)
    snprintf(dst, cap, "%s/i3-island/island.conf", cfg);
  else
    snprintf(dst, cap, "%s/.config/i3-island/island.conf",
             home && *home ? home : "/tmp");
}

static inline void island_conf_problem(IslandConf *c, int line, const char *what,
                                const char *word) {
  if (!c->errors++)
    snprintf(c->first, sizeof c->first, "%s „%.40s“ (řádek %d)", what, word,
             line);
}

/* Which capsule a module sits in, -1 = not shown. */
static inline int island_conf_cap_of(const IslandConf *c, int module) {
  for (int k = 0; k < ISLAND_CAPS; k++)
    for (int i = 0; i < c->n[k]; i++)
      if (c->item[k][i] == module)
        return k;
  return -1;
}
static inline int island_conf_has(const IslandConf *c, int module) {
  return island_conf_cap_of(c, module) >= 0;
}

static inline void island_conf_capsule(IslandConf *c, int cap, char *value,
                                int line) {
  char *w, *next;
  int n = 0;
  /* '|' may touch its neighbours: "cpu|ram" == "cpu | ram". */
  char spaced[1024];
  size_t o = 0;
  for (const char *p = value; *p && o + 4 < sizeof spaced; p++) {
    if (*p == '|') {
      spaced[o++] = ' ';
      spaced[o++] = '|';
      spaced[o++] = ' ';
    } else
      spaced[o++] = *p;
  }
  spaced[o] = 0;
  /* A module listed earlier in another capsule wins; drop it from here. */
  /* Split on blanks by hand: strtok_r is not in strict C11. */
  for (w = spaced; *w; w = next) {
    int id = -1, k;
    while (*w == ' ' || *w == '\t')
      w++;
    if (!*w)
      break;
    next = w;
    while (*next && *next != ' ' && *next != '\t')
      next++;
    if (*next)
      *next++ = 0;
    for (char *q = w; *q; q++)
      *q = (char)tolower((unsigned char)*q);
    if (!strcmp(w, "|")) {
      if (n && c->item[cap][n - 1] != IM_SEP && n < ISLAND_CAP_ITEMS)
        c->item[cap][n++] = IM_SEP;
      continue;
    }
    for (k = 0; k < IM_COUNT; k++)
      if (!strcmp(w, island_module_names[k]))
        id = k;
    if (id < 0) {
      island_conf_problem(c, line, "neznámý modul", w);
      continue;
    }
    if (id == IM_TITLE && cap != 1) {
      island_conf_problem(c, line, "title jde jen do center:", w);
      continue;
    }
    {
      int dup = 0;
      for (k = 0; k < ISLAND_CAPS && !dup; k++)
        for (int i = 0; i < (k == cap ? n : c->n[k]); i++)
          if (c->item[k][i] == id)
            dup = 1;
      if (dup) {
        island_conf_problem(c, line, "modul je tu dvakrát:", w);
        continue;
      }
    }
    if (n < ISLAND_CAP_ITEMS)
      c->item[cap][n++] = (unsigned char)id;
  }
  while (n && c->item[cap][n - 1] == IM_SEP)
    n--;
  c->n[cap] = n;
}

static inline int island_conf_int(IslandConf *c, int line, const char *key,
                           const char *value, int lo, int hi, int *out) {
  char *end;
  long v = strtol(value, &end, 10);
  while (*end == ' ' || *end == '\t' || *end == '%')
    end++;
  if (!*value || *end || v < lo || v > hi) {
    island_conf_problem(c, line, "špatná hodnota", key);
    return 0;
  }
  *out = (int)v;
  return 1;
}

static inline char *island_conf_trim(char *s) {
  char *e;
  while (*s == ' ' || *s == '\t')
    s++;
  e = s + strlen(s);
  while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\n' ||
                   e[-1] == '\r'))
    *--e = 0;
  return s;
}

/* ---- [tagy] helpers (dwm 4.8 / i3 1.9) ---------------------------------- */
enum { ISLAND_TK_BLOB, ISLAND_TK_DOT, ISLAND_TK_GLYPH };
/* One UTF-8 code point, the whole string; 0 = not a single character. */
static inline unsigned island_utf8_one(const char *s) {
  const unsigned char *u = (const unsigned char *)s;
  unsigned cp;
  int n;
  if (!u[0])
    return 0;
  if (u[0] < 0x80)
    cp = u[0], n = 1;
  else if ((u[0] & 0xe0) == 0xc0)
    cp = u[0] & 0x1f, n = 2;
  else if ((u[0] & 0xf0) == 0xe0)
    cp = u[0] & 0x0f, n = 3;
  else if ((u[0] & 0xf8) == 0xf0)
    cp = u[0] & 0x07, n = 4;
  else
    return 0;
  for (int i = 1; i < n; i++) {
    if ((u[i] & 0xc0) != 0x80)
      return 0;
    cp = cp << 6 | (u[i] & 0x3f);
  }
  return u[n] ? 0 : cp;
}
static inline int island_tag_word(const char *v) {
  return !strcmp(v, "tecka") || !strcmp(v, "tecky") || !strcmp(v, "dot") ||
         !strcmp(v, "blob") || !strcmp(v, "-") ||
         (strlen(v) < 16 && island_utf8_one(v));
}
/* What tag i (0..8) shows; *cp = the glyph for ISLAND_TK_GLYPH. */
static inline int island_tag_look(const IslandConf *c, int i, int on,
                                  unsigned *cp) {
  const char *v = c->tag_one[i][on ? 0 : 1];
  if (!*v || !strcmp(v, "-"))
    v = c->tag_def[on ? 0 : 1];
  if (!*v || !strcmp(v, "-")) /* tagznak / tagostatni (4.5–4.7, 1.6–1.8) */
    v = !on && c->tagdots ? "tecka" : *c->tagglyph ? c->tagglyph : "blob";
  *cp = 0;
  if (!strcmp(v, "blob"))
    return ISLAND_TK_BLOB;
  if (!strcmp(v, "tecka") || !strcmp(v, "tecky") || !strcmp(v, "dot"))
    return ISLAND_TK_DOT;
  *cp = island_utf8_one(v);
  return *cp ? ISLAND_TK_GLYPH : ISLAND_TK_BLOB;
}
static inline int island_conf_tags(IslandConf *c, int line, const char *key,
                                   char *value) {
  int which = !strcmp(key, "aktivni") || !strcmp(key, "active") ? 0
              : !strcmp(key, "ostatni") || !strcmp(key, "other") ? 1
                                                                  : -1;
  if (which >= 0) {
    if (!island_tag_word(value))
      island_conf_problem(c, line, "špatný znak", value);
    else
      snprintf(c->tag_def[which], sizeof c->tag_def[which], "%s", value);
    return 1;
  }
  if (!strncmp(key, "barva_", 6) || !strncmp(key, "color_", 6)) {
    unsigned r, g, b;
    which = !strcmp(key + 6, "aktivni") || !strcmp(key + 6, "active") ? 0
            : !strcmp(key + 6, "ostatni") || !strcmp(key + 6, "other") ? 1
                                                                        : -1;
    if (which < 0)
      return 0;
    if (!strcmp(value, "-"))
      c->tag_col[which] = 0;
    else if (value[0] == '#' && strlen(value) == 7 &&
             sscanf(value + 1, "%2x%2x%2x", &r, &g, &b) == 3)
      c->tag_col[which] = 0xff000000UL | r << 16 | g << 8 | b;
    else
      island_conf_problem(c, line, "špatná barva", value);
    return 1;
  }
  if (key[0] >= '1' && key[0] <= '9' && !key[1]) {
    int t = key[0] - '1', n = 0;
    char *w[3], *q = value;
    while (*q && n < 3) { /* split on blanks (no strtok_r in c99) */
      while (*q == ' ' || *q == '\t')
        *q++ = 0;
      if (!*q)
        break;
      w[n++] = q;
      while (*q && *q != ' ' && *q != '\t')
        q++;
    }
    if (n < 1 || n > 2 || !island_tag_word(w[0]) ||
        (n == 2 && !island_tag_word(w[n - 1]))) {
      island_conf_problem(c, line, "špatný znak u tagu", key);
      return 1;
    }
    snprintf(c->tag_one[t][0], sizeof c->tag_one[t][0], "%s", w[0]);
    snprintf(c->tag_one[t][1], sizeof c->tag_one[t][1], "%s", w[n - 1]);
    return 1;
  }
  return 0;
}
/* '#' starts a comment, except a colour like #fe8019 (6 hex digits). */
static inline void island_conf_cut_comment(char *buf) {
  for (char *h = strchr(buf, '#'); h; h = strchr(h + 1, '#')) {
    int hex = 1;
    for (int i = 1; i <= 6; i++)
      if (!isxdigit((unsigned char)h[i]))
        hex = 0;
    if (hex && h > buf && (h[-1] == ' ' || h[-1] == '\t' || h[-1] == '=') &&
        (!h[7] || isspace((unsigned char)h[7])))
      continue;
    *h = 0;
    return;
  }
}

/* Returns 1 when the file exists (it may still have had errors). */
static inline int island_conf_load(IslandConf *c, const char *path) {
  FILE *f = fopen(path, "r");
  char buf[1024], section[16] = "";
  int line = 0, seen[ISLAND_CAPS] = {0, 0, 0};
  IslandConf def = *c; /* caller filled defaults */
  if (!f)
    return 0;
  /* Capsules are parsed in file order but a module must appear once in
   * total, so start from empty capsules and restore untouched defaults at
   * the end. */
  c->n[0] = c->n[1] = c->n[2] = 0;
  while (fgets(buf, sizeof buf, f)) {
    char *s, *eq, *key, *value, *hash;
    line++;
    (void)hash;
    island_conf_cut_comment(buf);
    s = island_conf_trim(buf);
    if (!*s)
      continue;
    if (*s == '[') {
      char *close = strchr(s, ']');
      if (!close) {
        island_conf_problem(c, line, "chybí ]", s);
        section[0] = 0;
        continue;
      }
      *close = 0;
      snprintf(section, sizeof section, "%s", island_conf_trim(s + 1));
      for (char *q = section; *q; q++)
        *q = (char)tolower((unsigned char)*q);
      if (strcmp(section, "ram") && strcmp(section, "cpu") &&
          strcmp(section, "net") && strcmp(section, "launcher") &&
          strcmp(section, "tagy")) {
        island_conf_problem(c, line, "neznámá sekce", section);
        section[0] = '?';
        section[1] = 0;
      }
      continue;
    }
    if (!(eq = strchr(s, '='))) {
      island_conf_problem(c, line, "chybí =", s);
      continue;
    }
    *eq = 0;
    key = island_conf_trim(s);
    value = island_conf_trim(eq + 1);
    for (char *q = key; *q; q++)
      *q = (char)tolower((unsigned char)*q);
    if (section[0] == '?')
      continue; /* already reported the section */
    if (!section[0]) {
      int cap = -1;
      for (int k = 0; k < ISLAND_CAPS; k++)
        if (!strcmp(key, island_cap_names[k]))
          cap = k;
      if (!strcmp(key, "animace") || !strcmp(key, "animation")) {
        if (!strcmp(value, "1") || !strcmp(value, "ano"))
          c->anim = 1;
        else if (!strcmp(value, "0") || !strcmp(value, "ne"))
          c->anim = 0;
        else
          island_conf_problem(c, line, "špatná hodnota", key);
      } else if (!strcmp(key, "tagznak") || !strcmp(key, "tagglyph")) {
        if (strlen(value) < sizeof c->tagglyph)
          snprintf(c->tagglyph, sizeof c->tagglyph, "%s",
                   strcmp(value, "-") ? value : "");
        else
          island_conf_problem(c, line, "moc dlouhý znak", key);
      } else if (!strcmp(key, "tagostatni") || !strcmp(key, "tagothers")) {
        if (!strcmp(value, "tecky") || !strcmp(value, "dots"))
          c->tagdots = 1;
        else if (!strcmp(value, "znak") || !strcmp(value, "glyph"))
          c->tagdots = 0;
        else
          island_conf_problem(c, line, "špatná hodnota", key);
      } else if (!strcmp(key, "tagfont")) {
        /* "tagfont = -" turns the glyphs off: plain page dots */
        snprintf(c->tagfont, sizeof c->tagfont, "%s",
                 strcmp(value, "-") ? value : "");
      } else if (!strcmp(key, "skryvani") || !strcmp(key, "autohide")) {
        if (!strcmp(value, "1") || !strcmp(value, "ano"))
          c->autohide = 1;
        else if (!strcmp(value, "0") || !strcmp(value, "ne"))
          c->autohide = 0;
        else
          island_conf_problem(c, line, "špatná hodnota", key);
      } else if (!strcmp(key, "skryt_klavesa") || !strcmp(key, "hide_key")) {
        if (strlen(value) < sizeof c->hide_key)
          snprintf(c->hide_key, sizeof c->hide_key, "%s",
                   strcmp(value, "-") ? value : "");
        else
          island_conf_problem(c, line, "špatná hodnota", key);
      } else if (!strcmp(key, "style")) {
        if (!strcmp(value, "single") || !strcmp(value, "kapsle"))
          c->single = 1;
        else if (!strcmp(value, "classic") || !strcmp(value, "klasicky"))
          c->single = 0;
        else
          island_conf_problem(c, line, "špatná hodnota", key);
      } else if (cap < 0)
        island_conf_problem(c, line, "neznámý klíč", key);
      else if (seen[cap])
        island_conf_problem(c, line, "řádek je tu dvakrát:", key);
      else {
        seen[cap] = 1;
        island_conf_capsule(c, cap, value, line);
      }
    } else if (!strcmp(section, "tagy")) {
      if (!island_conf_tags(c, line, key, value))
        island_conf_problem(c, line, "neznámý klíč", key);
    } else if (!strcmp(section, "launcher")) {
      char *dst = !strcmp(key, "terminal")      ? c->terminal
                  : !strcmp(key, "clients")     ? c->clients
                  : !strcmp(key, "current")     ? c->clients_current
                  : !strcmp(key, "key")         ? c->key
                  : !strcmp(key, "clients_key") ? c->clients_key
                  : !strcmp(key, "browser")     ? c->browser
                  : !strcmp(key, "player")      ? c->player
                                                : NULL;
      size_t cap = dst == c->terminal          ? sizeof c->terminal
                   : dst == c->clients         ? sizeof c->clients
                   : dst == c->clients_current ? sizeof c->clients_current
                   : dst == c->key             ? sizeof c->key
                   : dst == c->browser         ? sizeof c->browser
                   : dst == c->player          ? sizeof c->player
                                               : sizeof c->clients_key;
      if (!dst)
        island_conf_problem(c, line, "neznámý klíč", key);
      else if (strlen(value) >= cap ||
               (dst == c->terminal && !*value))
        island_conf_problem(c, line, "špatná hodnota", key);
      else
        snprintf(dst, cap, "%s", value);
    } else if (!strcmp(key, "warn") && strcmp(section, "net"))
      island_conf_int(c, line, key, value, 1, 100,
                      section[0] == 'r' ? &c->ram_warn : &c->cpu_warn);
    else if (!strcmp(key, "crit") && strcmp(section, "net"))
      island_conf_int(c, line, key, value, 1, 100,
                      section[0] == 'r' ? &c->ram_crit : &c->cpu_crit);
    else if (!strcmp(key, "max_mbit") && !strcmp(section, "net"))
      island_conf_int(c, line, key, value, 1, 100000, &c->net_max_mbit);
    else
      island_conf_problem(c, line, "neznámý klíč", key);
  }
  fclose(f);
  /* Missing capsule lines keep their default modules, minus any module the
   * file already placed elsewhere. */
  for (int k = 0; k < ISLAND_CAPS; k++) {
    if (seen[k])
      continue;
    int n = 0;
    for (int i = 0; i < def.n[k]; i++) {
      int id = def.item[k][i];
      if (id == IM_SEP) {
        if (n && c->item[k][n - 1] != IM_SEP)
          c->item[k][n++] = IM_SEP;
        continue;
      }
      if (island_conf_has(c, id))
        continue;
      c->item[k][n++] = (unsigned char)id;
    }
    while (n && c->item[k][n - 1] == IM_SEP)
      n--;
    c->n[k] = n;
  }
  return 1;
}

#endif
