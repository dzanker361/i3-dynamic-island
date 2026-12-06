/* island-launcher.h – spouštěč programů ostrůvku (Alt+Space).
 *
 * Shared by dwm Island (island.c + island-helper.c) and i3 Island
 * (i3-island.c + i3-helper.c). libc/POSIX only, no X11, so the tests can
 * compile it directly.
 *
 *   #define IL_UI_ONLY   before including: only the small part the UI needs
 *                        (keysym -> Unicode, UTF-8 editing, mode names).
 *   otherwise            the helper part: indexes, fuzzy search, ranking,
 *                        history, calculator, launching. Define IL_APPNAME
 *                        ("dwm-island" / "i3-island") and IL_PLATFORM
 *                        (1 dwm, 2 i3) first.
 *
 * The WM process never scans directories, parses files or runs programs:
 * the helper does all of it and sends only the visible results.
 *
 * Wire protocol (newline-terminated, '|' separated):
 *   UI -> helper  C|L|OPEN|<tag>              launcher opened, tag 0..8
 *                 C|L|WIN|<id>|<tag>|<instance>|<class>|<title>
 *                 C|L|WEND                    end of the window list
 *                 C|L|Q|<seq>|<mode>|<query>  search (query may contain '|')
 *                 C|L|RUN|<seq>|<idx>|<alt>   run result idx (alt = Shift)
 *                 C|L|HIT|<seq>|<idx>         UI handled it itself (history)
 *                 C|L|CLOSE
 *   helper -> UI  A|BEGIN|<seq>|<total>|<note>
 *                 A|R|<kind>|<glyph>|<key>|<name>|<detail>
 *                 A|END|<seq>
 *                 A|FOCUS|<window id>         focus it (Zen tab via xdotool)
 * Result keys the UI acts on itself: "win:<id>" focus a window,
 * "act:<id>" island action. Everything else goes back as RUN.
 */
#ifndef ISLAND_LAUNCHER_H
#define ISLAND_LAUNCHER_H

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { IL_MODE_ALL, IL_MODE_APPS, IL_MODE_WINS, IL_MODE_CLIENTS, IL_MODE_FILES,
       IL_MODES };
static const char *const il_mode_names[IL_MODES] = {"Vše", "Aplikace", "Okna",
                                                    "Klienti", "Soubory"};
#define IL_MAX_RESULTS 40
#define IL_QUERY_MAX 200

/* ---- UTF-8 editing (UI) ------------------------------------------------ */

/* X11 keysym -> Unicode code point, 0 = not a character. Covers Latin-1,
 * Latin-2 (Czech ě š č ř ž ů ...) and the 0x01xxxxxx Unicode keysyms. */
static inline unsigned long il_keysym_ucs(unsigned long ks) {
  static const unsigned short latin2[95] = {
      0x0104, 0x02d8, 0x0141, 0x0000, 0x013d, 0x015a, 0x0000, 0x0000, 0x0160,
      0x015e, 0x0164, 0x0179, 0x0000, 0x017d, 0x017b, 0x0000, 0x0105, 0x02db,
      0x0142, 0x0000, 0x013e, 0x015b, 0x02c7, 0x0000, 0x0161, 0x015f, 0x0165,
      0x017a, 0x02dd, 0x017e, 0x017c, 0x0154, 0x0000, 0x0000, 0x0102, 0x0000,
      0x0139, 0x0106, 0x0000, 0x010c, 0x0000, 0x0118, 0x0000, 0x011a, 0x0000,
      0x0000, 0x010e, 0x0110, 0x0143, 0x0147, 0x0000, 0x0000, 0x0150, 0x0000,
      0x0000, 0x0158, 0x016e, 0x0000, 0x0170, 0x0000, 0x0000, 0x0162, 0x0000,
      0x0155, 0x0000, 0x0000, 0x0103, 0x0000, 0x013a, 0x0107, 0x0000, 0x010d,
      0x0000, 0x0119, 0x0000, 0x011b, 0x0000, 0x0000, 0x010f, 0x0111, 0x0144,
      0x0148, 0x0000, 0x0000, 0x0151, 0x0000, 0x0000, 0x0159, 0x016f, 0x0000,
      0x0171, 0x0000, 0x0000, 0x0163, 0x02d9};
  if ((ks >= 0x20 && ks <= 0x7e) || (ks >= 0xa0 && ks <= 0xff))
    return ks;
  if (ks >= 0x1a1 && ks <= 0x1ff)
    return latin2[ks - 0x1a1];
  if (ks >= 0x01000100UL && ks <= 0x0110ffffUL)
    return ks - 0x01000000UL;
  return 0;
}

/* Append one code point; returns 0 when it does not fit. */
static inline int il_utf8_put(char *s, size_t cap, unsigned long cp) {
  size_t n = strlen(s);
  char b[4];
  int k;
  if (!cp || cp == '\n' || cp == '\r' || cp > 0x10ffff)
    return 0;
  if (cp < 0x80) {
    b[0] = (char)cp;
    k = 1;
  } else if (cp < 0x800) {
    b[0] = (char)(0xc0 | (cp >> 6));
    b[1] = (char)(0x80 | (cp & 0x3f));
    k = 2;
  } else if (cp < 0x10000) {
    b[0] = (char)(0xe0 | (cp >> 12));
    b[1] = (char)(0x80 | ((cp >> 6) & 0x3f));
    b[2] = (char)(0x80 | (cp & 0x3f));
    k = 3;
  } else {
    b[0] = (char)(0xf0 | (cp >> 18));
    b[1] = (char)(0x80 | ((cp >> 12) & 0x3f));
    b[2] = (char)(0x80 | ((cp >> 6) & 0x3f));
    b[3] = (char)(0x80 | (cp & 0x3f));
    k = 4;
  }
  if (n + (size_t)k + 1 > cap)
    return 0;
  memcpy(s + n, b, (size_t)k);
  s[n + (size_t)k] = 0;
  return 1;
}
/* Backspace: drop the last code point. */
static inline void il_utf8_pop(char *s) {
  size_t n = strlen(s);
  while (n > 0 && ((unsigned char)s[n - 1] & 0xc0) == 0x80)
    n--;
  if (n > 0)
    n--;
  s[n] = 0;
}
/* Ctrl+W / Ctrl+Backspace: drop the last word (and spaces before it). */
static inline void il_utf8_pop_word(char *s) {
  size_t n = strlen(s);
  while (n > 0 && s[n - 1] == ' ')
    n--;
  while (n > 0 && s[n - 1] != ' ')
    n--;
  s[n] = 0;
}
/* Text inside one '|' field: '|' -> %7C, '%' -> %25 (as the Google lines),
 * control characters -> space. Never cuts a UTF-8 sequence in half. */
static inline void il_wire(char *dst, size_t cap, const char *src) {
  size_t n = 0;
  if (!cap)
    return;
  while (src && *src) {
    unsigned char c = (unsigned char)*src;
    size_t len = c < 0x80 ? 1 : (c & 0xe0) == 0xc0 ? 2 : (c & 0xf0) == 0xe0 ? 3 : 4;
    size_t i;
    if (c == '|' || c == '%') {
      if (n + 4 > cap)
        break;
      memcpy(dst + n, c == '|' ? "%7C" : "%25", 3);
      n += 3;
      src++;
      continue;
    }
    if (n + len + 1 > cap)
      break;
    for (i = 0; i < len && src[i]; i++)
      dst[n + i] = (unsigned char)src[i] < 0x20 ? ' ' : src[i];
    if (i < len) /* truncated sequence at the end of the input */
      break;
    n += len;
    src += len;
  }
  dst[n] = 0;
}
/* Inverse of il_wire, in place. */
static inline void il_unwire(char *s) {
  char *w = s;
  for (; *s; s++) {
    if (s[0] == '%' && s[1] == '7' && s[2] == 'C') {
      *w++ = '|';
      s += 2;
    } else if (s[0] == '%' && s[1] == '2' && s[2] == '5') {
      *w++ = '%';
      s += 2;
    } else
      *w++ = *s;
  }
  *w = 0;
}
/* Online services by a one-letter prefix (3.7 / 1.0.27): "y kočky" YouTube,
 * "t shroud" Twitch ("t 25" stays the timer), "m futurama" mrkaj.me,
 * "k novák" client folders. Returns the service and where its text starts. */
enum { IL_SVC_NONE, IL_SVC_YT, IL_SVC_TW, IL_SVC_MK, IL_SVC_KL, IL_SVCS };
static const char *const il_svc_names[IL_SVCS] = {"", "YouTube", "Twitch",
                                                  "Filmy", "Klienti"};
static inline int il_service(const char *raw, const char **rest) {
  const char *r;
  int all_digits = 1;
  char c;
  while (*raw == ' ')
    raw++;
  c = raw[0] >= 'A' && raw[0] <= 'Z' ? (char)(raw[0] + 32) : raw[0];
  if (!c || raw[1] != ' ')
    return IL_SVC_NONE;
  for (r = raw + 2; *r == ' '; r++) {
  }
  if (rest)
    *rest = r;
  if (c == 'y')
    return IL_SVC_YT;
  if (c == 'm')
    return IL_SVC_MK;
  if (c == 'k')
    return IL_SVC_KL;
  if (c == 't') { /* "t 25", "t 25 min": the timer */
    for (const char *p = r; *p && *p != ' '; p++)
      if (*p < '0' || *p > '9')
        all_digits = 0;
    return *r && all_digits ? IL_SVC_NONE : IL_SVC_TW;
  }
  return IL_SVC_NONE;
}
/* Keys that need a second Enter (UI shows "Opravdu?"). */
static inline int il_needs_confirm(const char *key) {
  return !strcmp(key, "act:vypnout") || !strcmp(key, "act:restart") ||
         !strcmp(key, "act:odhlasit");
}

#ifndef IL_UI_ONLY
/* ====================================================================== */
/*                               helper part                              */
/* ====================================================================== */
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#ifndef IL_APPNAME
#define IL_APPNAME "dwm-island"
#endif
#ifndef IL_PLATFORM
#define IL_PLATFORM 1
#endif

/* Nerd Font glyphs (Font Awesome range, present in every Nerd Font). */
#define IL_G_APP ""
#define IL_G_CMD ""
#define IL_G_WIN ""
#define IL_G_DIR ""
#define IL_G_FILE ""
#define IL_G_CALC ""
#define IL_G_SHELL ""
#define IL_G_CLOUD ""
#define IL_G_TIMER ""
#define IL_G_YT ""
#define IL_G_TW ""
#define IL_G_FILM ""
#define IL_G_HIST ""
#define IL_G_WAIT ""
#define IL_G_WEB ""

/* ---- folding: lower case, no diacritics ------------------------------- */
/* U+00C0..U+017F -> ASCII base letter. */
static const char il_fold_tab[] =
    "aaaaaaaceeeeiiiidnooooo*ouuuuytsaaaaaaaceeeeiiiidnooooo/ouuuuyty"
    "aaaaaaccccccccddddeeeeeeeeeegggggggghhhhiiiiiiiiiiiijjkkkllllllllll"
    "nnnnnnnnnoooooooorrrrrrssssssssttttttuuuuuuuuuuuuwwyyyzzzzzzs";

static inline unsigned long il_utf8_next(const char **p) {
  const unsigned char *s = (const unsigned char *)*p;
  unsigned long cp;
  int extra, i;
  if (!*s)
    return 0;
  if (s[0] < 0x80) {
    *p += 1;
    return s[0];
  }
  if ((s[0] & 0xe0) == 0xc0) {
    cp = s[0] & 0x1f;
    extra = 1;
  } else if ((s[0] & 0xf0) == 0xe0) {
    cp = s[0] & 0x0f;
    extra = 2;
  } else if ((s[0] & 0xf8) == 0xf0) {
    cp = s[0] & 0x07;
    extra = 3;
  } else {
    *p += 1;
    return 0xfffd;
  }
  for (i = 1; i <= extra; i++) {
    if ((s[i] & 0xc0) != 0x80) {
      *p += i;
      return 0xfffd;
    }
    cp = (cp << 6) | (s[i] & 0x3f);
  }
  *p += extra + 1;
  return cp;
}
static inline int il_utf8_valid(const char *s) {
  while (*s) {
    unsigned long cp = il_utf8_next(&s);
    if (cp == 0xfffd)
      return 0;
  }
  return 1;
}
/* "Prohlížeč WWW" -> "prohlizec www". Other scripts are kept as they are. */
static inline void il_fold(const char *src, char *dst, size_t cap) {
  size_t n = 0;
  const char *p = src ? src : "";
  if (!cap)
    return;
  while (*p && n + 5 < cap) {
    const char *start = p;
    unsigned long cp = il_utf8_next(&p);
    if (cp < 0x80)
      dst[n++] = (char)tolower((int)cp);
    else if (cp >= 0xc0 && cp <= 0x17f)
      dst[n++] = il_fold_tab[cp - 0xc0];
    else if (cp == 0xa0)
      dst[n++] = ' ';
    else
      while (start < p)
        dst[n++] = *start++;
  }
  dst[n] = 0;
}
static inline char *il_strdup(const char *s) {
  size_t n = strlen(s ? s : "") + 1;
  char *d = malloc(n);
  if (d)
    memcpy(d, s ? s : "", n);
  return d;
}
static inline char *il_folddup(const char *s) {
  char buf[1024];
  il_fold(s, buf, sizeof buf);
  return il_strdup(buf);
}
/* ---- fuzzy matching ---------------------------------------------------- */
static inline int il_word_start(const char *text, size_t i) {
  return i == 0 || !isalnum((unsigned char)text[i - 1]);
}
/* Score of one query token in a folded text; -1 = no match.
 * substring: exact prefix > word start > anywhere; then (fuzzy only)
 * letters in order, rewarding word starts and runs. */
static inline int il_token_score(const char *tok, size_t tl, const char *text,
                                 int fuzzy) {
  const char *hit;
  size_t len = strlen(text);
  int best = -1;
  if (!tl)
    return 0;
  for (hit = strstr(text, tok); hit; hit = strstr(hit + 1, tok)) {
    size_t at = (size_t)(hit - text);
    int s = at == 0 ? 100 : il_word_start(text, at) ? 85 : 60;
    if (at == 0 && tl == len)
      s += 30;
    if (s > best)
      best = s;
    if (at == 0)
      break;
  }
  if (best >= 0 || !fuzzy || tl < 2)
    return best;
  {
    /* Try every start of the first letter; keep the best greedy walk. */
    size_t start;
    for (start = 0; start < len; start++) {
      size_t i = start, k = 0, last = 0;
      int s = 30, gaps = 0;
      if (text[start] != tok[0])
        continue;
      for (; i < len && k < tl; i++) {
        if (text[i] != tok[k])
          continue;
        if (il_word_start(text, i))
          s += 8;
        if (k && i == last + 1)
          s += 5;
        else if (k)
          gaps += (int)(i - last - 1);
        last = i;
        k++;
      }
      if (k < tl)
        break; /* later starts cannot match either */
      s -= gaps > 20 ? 20 : gaps;
      if (il_word_start(text, start))
        s += 6;
      if (s > best)
        best = s;
    }
  }
  return best;
}
/* All blank separated tokens must match name (or, weaker, extra). */
static inline int il_match(const char *q, const char *name, const char *extra,
                           int fuzzy) {
  int total = 0, ntok = 0;
  const char *p = q;
  while (*p) {
    size_t tl;
    int s;
    char tok[IL_QUERY_MAX + 1];
    while (*p == ' ')
      p++;
    if (!*p)
      break;
    for (tl = 0; p[tl] && p[tl] != ' ' && tl < IL_QUERY_MAX; tl++)
      tok[tl] = p[tl];
    tok[tl] = 0;
    p += tl;
    while (*p && *p != ' ')
      p++;
    s = il_token_score(tok, tl, name, fuzzy);
    if (s < 0 && extra && *extra) { /* keywords etc.: whole words only */
      int e = il_token_score(tok, tl, extra, 0);
      s = e < 0 ? -1 : e * 3 / 5;
    }
    if (s < 0)
      return -1;
    total += s;
    ntok++;
  }
  if (!ntok)
    return 0;
  {
    int len = (int)strlen(name);
    total -= (len > 80 ? 80 : len) / 6; /* short names first */
  }
  return total;
}

/* ---- calculator: + - * / : × ÷ ^ % ( ), decimal comma ------------------ */
typedef struct {
  const char *p;
  int err;
} IlCalc;
static inline double il_calc_expr(IlCalc *c);
static inline void il_calc_ws(IlCalc *c) {
  while (*c->p == ' ')
    c->p++;
}
static inline double il_calc_pow(double b, double e) {
  double r = 1;
  long n = (long)e;
  if ((double)n != e || n > 1000 || n < -1000 || (n < 0 && b == 0))
    return 0.0 / 0.0; /* NaN: only (sane) integer powers */
  if (n < 0) {
    b = 1 / b;
    n = -n;
  }
  while (n--)
    r *= b;
  return r;
}
static inline double il_calc_primary(IlCalc *c) {
  double v = 0;
  il_calc_ws(c);
  if (*c->p == '(') {
    c->p++;
    v = il_calc_expr(c);
    il_calc_ws(c);
    if (*c->p == ')')
      c->p++;
    else
      c->err = 1;
  } else if ((*c->p >= '0' && *c->p <= '9') || *c->p == '.' || *c->p == ',') {
    double frac = 0.1;
    int digits = 0, point = 0;
    while ((*c->p >= '0' && *c->p <= '9') || *c->p == '.' || *c->p == ',') {
      if (*c->p == '.' || *c->p == ',') {
        if (point++)
          c->err = 1;
      } else if (point) {
        v += (*c->p - '0') * frac;
        frac /= 10;
        digits++;
      } else {
        v = v * 10 + (*c->p - '0');
        digits++;
      }
      c->p++;
    }
    if (!digits)
      c->err = 1;
  } else
    c->err = 1;
  il_calc_ws(c);
  while (*c->p == '%') { /* 15% = 0.15 */
    v /= 100;
    c->p++;
    il_calc_ws(c);
  }
  return v;
}
static inline double il_calc_unary(IlCalc *c) {
  il_calc_ws(c);
  if (*c->p == '-') {
    c->p++;
    return -il_calc_unary(c);
  }
  if (*c->p == '+') {
    c->p++;
    return il_calc_unary(c);
  }
  {
    double b = il_calc_primary(c);
    il_calc_ws(c);
    if (*c->p == '^') {
      c->p++;
      return il_calc_pow(b, il_calc_unary(c));
    }
    return b;
  }
}
static inline int il_calc_mulop(IlCalc *c) {
  il_calc_ws(c);
  if (*c->p == '*' || *c->p == 'x' || *c->p == '/' || *c->p == ':') {
    int op = *c->p == '/' || *c->p == ':' ? '/' : '*';
    c->p++;
    return op;
  }
  if (!strncmp(c->p, "\xc3\x97", 2) || !strncmp(c->p, "\xc3\xb7", 2)) {
    int op = c->p[1] == '\x97' ? '*' : '/';
    c->p += 2;
    return op;
  }
  return 0;
}
static inline double il_calc_term(IlCalc *c) {
  double v = il_calc_unary(c);
  int op;
  while (!c->err && (op = il_calc_mulop(c))) {
    double r = il_calc_unary(c);
    v = op == '*' ? v * r : v / r;
  }
  return v;
}
static inline double il_calc_expr(IlCalc *c) {
  double v = il_calc_term(c);
  for (;;) {
    il_calc_ws(c);
    if (*c->p == '+') {
      c->p++;
      v += il_calc_term(c);
    } else if (*c->p == '-') {
      c->p++;
      v -= il_calc_term(c);
    } else
      break;
  }
  return v;
}
/* Returns 1 and the value when the whole text is an expression. */
static inline int il_calc(const char *text, double *out) {
  IlCalc c = {text, 0};
  double v = il_calc_expr(&c);
  il_calc_ws(&c);
  if (c.err || *c.p || v != v || v - v != 0) /* error, rest, NaN, inf */
    return 0;
  *out = v;
  return 1;
}
/* Does the query look like arithmetic (digits + an operator)? */
static inline int il_calc_like(const char *q) {
  int digit = 0, op = 0;
  const char *p;
  for (p = q; *p; p++) {
    if (*p >= '0' && *p <= '9')
      digit = 1;
    else if (!strncmp(p, "\xc3\x97", 2) || !strncmp(p, "\xc3\xb7", 2)) {
      op = 1;
      p++;
    } else if (strchr("+-*/:^%x", *p) && p != q)
      op = 1;
    else if (!strchr(" .,()-", *p))
      return 0;
  }
  return digit && op;
}
/* 1234.5 -> "1234,5" (decimal comma, no exponent for normal numbers). */
static inline void il_calc_format(double v, char *dst, size_t cap) {
  char *dot;
  if (v > -1e15 && v < 1e15 && v == (double)(long long)v)
    snprintf(dst, cap, "%lld", (long long)v);
  else {
    snprintf(dst, cap, "%.10g", v);
    if (!strchr(dst, 'e') && strchr(dst, '.')) {
      size_t n = strlen(dst);
      while (n && dst[n - 1] == '0')
        dst[--n] = 0;
    }
  }
  if ((dot = strchr(dst, '.')))
    *dot = ',';
}

/* ---- .desktop files ----------------------------------------------------- */
typedef struct {
  char name[160], generic[160], comment[200], keywords[300], exec[1024],
      tryexec[256], wmclass[96], onlyshow[128], notshow[128];
  int terminal, nodisplay, hidden, app;
  int prio_name, prio_generic, prio_comment, prio_keywords; /* locale match */
} IlDesktop;
static inline void il_unescape(char *s) {
  char *w = s;
  for (; *s; s++) {
    if (*s == '\\' && s[1]) {
      s++;
      *w++ = *s == 's' ? ' ' : *s == 'n' || *s == 't' || *s == 'r' ? ' ' : *s;
    } else
      *w++ = *s;
  }
  *w = 0;
}
/* Key[cs_CZ] beats Key[cs] beats Key. Returns priority, -1 = other key. */
static inline int il_locale_key(const char *key, const char *want,
                                const char *lang, const char *lang2) {
  size_t n = strlen(want);
  if (strncmp(key, want, n))
    return -1;
  if (!key[n])
    return 1;
  if (key[n] != '[')
    return -1;
  if (*lang && !strncmp(key + n + 1, lang, strlen(lang)) &&
      key[n + 1 + strlen(lang)] == ']')
    return 3;
  if (*lang2 && !strncmp(key + n + 1, lang2, strlen(lang2)) &&
      key[n + 1 + strlen(lang2)] == ']')
    return 2;
  return -1;
}
static inline void il_lang(char *lang, size_t a, char *lang2, size_t b) {
  const char *env = getenv("LC_ALL");
  char *cut;
  if (!env || !*env)
    env = getenv("LC_MESSAGES");
  if (!env || !*env)
    env = getenv("LANG");
  snprintf(lang, a, "%s", env && *env && strcmp(env, "C") && strcmp(env, "POSIX")
                              ? env
                              : "");
  if ((cut = strpbrk(lang, ".@")))
    *cut = 0;
  snprintf(lang2, b, "%s", lang);
  if ((cut = strchr(lang2, '_')))
    *cut = 0;
  else
    lang[0] = 0; /* "cs" only: one level */
}
static inline int il_desktop_read(const char *path, IlDesktop *d) {
  FILE *f = fopen(path, "r");
  char line[2048], lang[32], lang2[32];
  int in_entry = 0, seen_entry = 0;
  memset(d, 0, sizeof *d);
  if (!f)
    return 0;
  il_lang(lang, sizeof lang, lang2, sizeof lang2);
  while (fgets(line, sizeof line, f)) {
    char *eq, *key, *val, *e;
    size_t n = strlen(line);
    while (n && (line[n - 1] == '\n' || line[n - 1] == '\r'))
      line[--n] = 0;
    if (line[0] == '[') {
      in_entry = !strcmp(line, "[Desktop Entry]");
      if (in_entry)
        seen_entry = 1;
      else if (seen_entry)
        break; /* actions etc. follow the main group */
      continue;
    }
    if (!in_entry || line[0] == '#' || !(eq = strchr(line, '=')))
      continue;
    *eq = 0;
    key = line;
    val = eq + 1;
    for (e = eq; e > key && (e[-1] == ' ' || e[-1] == '\t'); e--)
      e[-1] = 0;
    while (*val == ' ' || *val == '\t')
      val++;
#define IL_LOC(field, prio, name)                                              \
  {                                                                            \
    int pr = il_locale_key(key, name, lang, lang2);                            \
    if (pr > d->prio) {                                                        \
      d->prio = pr;                                                            \
      snprintf(d->field, sizeof d->field, "%s", val);                          \
      il_unescape(d->field);                                                   \
      continue;                                                                \
    }                                                                          \
    if (pr >= 0)                                                               \
      continue;                                                                \
  }
    IL_LOC(name, prio_name, "Name")
    IL_LOC(generic, prio_generic, "GenericName")
    IL_LOC(comment, prio_comment, "Comment")
    IL_LOC(keywords, prio_keywords, "Keywords")
#undef IL_LOC
    if (!strcmp(key, "Type"))
      d->app = !strcmp(val, "Application");
    else if (!strcmp(key, "Exec"))
      snprintf(d->exec, sizeof d->exec, "%s", val);
    else if (!strcmp(key, "TryExec"))
      snprintf(d->tryexec, sizeof d->tryexec, "%s", val);
    else if (!strcmp(key, "StartupWMClass"))
      snprintf(d->wmclass, sizeof d->wmclass, "%s", val);
    else if (!strcmp(key, "Terminal"))
      d->terminal = !strcmp(val, "true");
    else if (!strcmp(key, "NoDisplay"))
      d->nodisplay = !strcmp(val, "true");
    else if (!strcmp(key, "Hidden"))
      d->hidden = !strcmp(val, "true");
    else if (!strcmp(key, "OnlyShowIn"))
      snprintf(d->onlyshow, sizeof d->onlyshow, "%s", val);
    else if (!strcmp(key, "NotShowIn"))
      snprintf(d->notshow, sizeof d->notshow, "%s", val);
  }
  fclose(f);
  for (char *k = d->keywords; *k; k++)
    if (*k == ';')
      *k = ' ';
  return seen_entry;
}
/* XDG_CURRENT_DESKTOP "a:b" against "a;c;" lists. */
static inline int il_desktop_listed(const char *list, const char *current) {
  char cur[128], *tok, *save = NULL;
  snprintf(cur, sizeof cur, "%s", current);
  for (tok = strtok_r(cur, ":", &save); tok; tok = strtok_r(NULL, ":", &save)) {
    const char *p = list;
    size_t n = strlen(tok);
    while ((p = strstr(p, tok))) {
      if ((p == list || p[-1] == ';') && (p[n] == ';' || !p[n]))
        return 1;
      p += n;
    }
  }
  return 0;
}
static inline int il_in_path(const char *cmd) {
  const char *path = getenv("PATH");
  char buf[1024], full[1300], *dir, *save = NULL;
  if (!cmd || !*cmd)
    return 0;
  if (strchr(cmd, '/'))
    return access(cmd, X_OK) == 0;
  snprintf(buf, sizeof buf, "%s", path && *path ? path : "/usr/local/bin:/usr/bin:/bin");
  for (dir = strtok_r(buf, ":", &save); dir; dir = strtok_r(NULL, ":", &save)) {
    snprintf(full, sizeof full, "%s/%s", dir, cmd);
    if (access(full, X_OK) == 0)
      return 1;
  }
  return 0;
}

/* Exec= value -> argv (Desktop Entry spec quoting, field codes removed).
 * buf receives the strings. Returns argc, 0 = nothing to run. */
static inline int il_exec_split(const char *exec, const char *name,
                                const char *path, char *buf, size_t cap,
                                char **argv, int max) {
  size_t o = 0;
  int argc = 0, inq = 0, have = 0;
  const char *p = exec;
  char *start = buf;
  if (!cap || max < 2)
    return 0;
  for (;; p++) {
    char ch = *p;
    if (!ch || (!inq && (ch == ' ' || ch == '\t'))) {
      if (have && argc < max - 1 && o < cap) {
        buf[o++] = 0;
        argv[argc++] = start;
        start = buf + o;
      } else if (!have)
        o = (size_t)(start - buf);
      have = 0;
      if (!ch)
        break;
      continue;
    }
    if (ch == '"') {
      inq = !inq;
      have = 1; /* "" is an (empty) argument */
      continue;
    }
    if (inq && ch == '\\' && p[1] && strchr("\"`$\\", p[1])) {
      p++;
      ch = *p;
    } else if (ch == '%' && p[1]) {
      const char *ins = NULL;
      p++;
      if (*p == '%')
        ch = '%';
      else {
        if (*p == 'c')
          ins = name;
        else if (*p == 'k')
          ins = path;
        for (; ins && *ins && o + 1 < cap; ins++) {
          buf[o++] = *ins;
          have = 1;
        }
        continue; /* %f %u %i ... expand to nothing */
      }
    }
    if (o + 1 < cap) {
      buf[o++] = ch;
      have = 1;
    }
  }
  argv[argc] = NULL;
  return argc;
}

/* ---- items -------------------------------------------------------------- */
enum { IL_K_APP = 'a', IL_K_CMD = 'c', IL_K_WIN = 'w', IL_K_DIR = 'k',
       IL_K_FILE = 'f', IL_K_ACT = 'x', IL_K_CALC = '=', IL_K_SHELL = '>',
       IL_K_DRIVE = 'g',
       /* 3.7 / 1.0.27 */
       IL_K_YTQ = 'Y',   /* YouTube search to run (UI: key ytq:<text>) */
       IL_K_VIDEO = 'v', /* YouTube result: player, Shift = browser */
       IL_K_TW = 'T',    /* Twitch channel or search, browser */
       IL_K_MK = 'M',    /* mrkaj.me, browser */
       IL_K_WEB = 'W' }; /* any other web page, browser */
typedef struct {
  char kind, terminal, current;
  int depth;
  long long stamp;
  char *key, *name, *detail, *fold, *extra, *run, *wmclass;
} IlItem;
typedef struct {
  IlItem *v;
  int n, cap;
} IlList;
static inline void il_list_free(IlList *l) {
  for (int i = 0; i < l->n; i++) {
    IlItem *it = &l->v[i];
    free(it->key);
    free(it->name);
    free(it->detail);
    free(it->fold);
    free(it->extra);
    free(it->run);
    free(it->wmclass);
  }
  free(l->v);
  l->v = NULL;
  l->n = l->cap = 0;
}
static inline IlItem *il_list_add(IlList *l) {
  if (l->n == l->cap) {
    int cap = l->cap ? l->cap * 2 : 256;
    IlItem *v = realloc(l->v, (size_t)cap * sizeof *v);
    if (!v)
      return NULL;
    l->v = v;
    l->cap = cap;
  }
  memset(&l->v[l->n], 0, sizeof l->v[0]);
  return &l->v[l->n++];
}

/* ---- history: what was launched, how often, on which tag and when -------- */
#define IL_HIST_MAX 1500
typedef struct {
  char *key;
  unsigned count;
  long long last;
  unsigned short tag[9], hour[4];
} IlHist;
static IlHist *il_hist;
static int il_hist_n, il_hist_loaded;
static inline void il_state_path(char *dst, size_t cap, const char *file) {
  const char *st = getenv("XDG_STATE_HOME"), *home = getenv("HOME");
  if (st && *st)
    snprintf(dst, cap, "%s/%s/%s", st, IL_APPNAME, file);
  else
    snprintf(dst, cap, "%s/.local/state/%s/%s", home && *home ? home : "/tmp",
             IL_APPNAME, file);
}
/* Hash index over the history keys: the search asks for every item. */
#define IL_HIST_SLOTS 4096 /* > 2 x IL_HIST_MAX, power of two */
static int il_hist_slot[IL_HIST_SLOTS]; /* index + 1, 0 = empty */
static inline unsigned il_hash(const char *s) {
  unsigned h = 2166136261u;
  while (*s)
    h = (h ^ (unsigned char)*s++) * 16777619u;
  return h;
}
static inline void il_hist_reindex(void) {
  memset(il_hist_slot, 0, sizeof il_hist_slot);
  for (int i = 0; i < il_hist_n; i++) {
    unsigned k = il_hash(il_hist[i].key) & (IL_HIST_SLOTS - 1);
    while (il_hist_slot[k])
      k = (k + 1) & (IL_HIST_SLOTS - 1);
    il_hist_slot[k] = i + 1;
  }
}
static inline IlHist *il_hist_find(const char *key) {
  unsigned k;
  if (!il_hist_n)
    return NULL;
  for (k = il_hash(key) & (IL_HIST_SLOTS - 1); il_hist_slot[k];
       k = (k + 1) & (IL_HIST_SLOTS - 1))
    if (!strcmp(il_hist[il_hist_slot[k] - 1].key, key))
      return &il_hist[il_hist_slot[k] - 1];
  return NULL;
}
static inline void il_hist_load(void) {
  char path[4096], line[4096];
  FILE *f;
  il_hist_loaded = 1;
  il_state_path(path, sizeof path, "launcher-history.tsv");
  if (!(f = fopen(path, "r")))
    return;
  free(il_hist);
  il_hist = calloc(IL_HIST_MAX, sizeof *il_hist);
  il_hist_n = 0;
  while (il_hist && il_hist_n < IL_HIST_MAX && fgets(line, sizeof line, f)) {
    char *tab = strchr(line, '\t');
    IlHist h;
    unsigned t[9] = {0}, hr[4] = {0}, c = 0;
    long long last = 0;
    if (!tab)
      continue;
    *tab = 0;
    memset(&h, 0, sizeof h);
    if (sscanf(tab + 1, "%u\t%lld\t%u,%u,%u,%u,%u,%u,%u,%u,%u\t%u,%u,%u,%u", &c,
               &last, &t[0], &t[1], &t[2], &t[3], &t[4], &t[5], &t[6], &t[7],
               &t[8], &hr[0], &hr[1], &hr[2], &hr[3]) < 2 ||
        !c)
      continue;
    h.key = il_strdup(line);
    h.count = c;
    h.last = last;
    for (int i = 0; i < 9; i++)
      h.tag[i] = (unsigned short)(t[i] > 65535 ? 65535 : t[i]);
    for (int i = 0; i < 4; i++)
      h.hour[i] = (unsigned short)(hr[i] > 65535 ? 65535 : hr[i]);
    il_hist[il_hist_n++] = h;
  }
  fclose(f);
  il_hist_reindex();
}
static inline int il_hist_save(void) {
  char path[4096], tmp[4200], dir[4096], *slash;
  FILE *f;
  il_state_path(path, sizeof path, "launcher-history.tsv");
  snprintf(dir, sizeof dir, "%s", path);
  if ((slash = strrchr(dir, '/'))) {
    *slash = 0;
    for (char *q = dir + 1; *q; q++) /* mkdir -p */
      if (*q == '/') {
        *q = 0;
        mkdir(dir, 0700);
        *q = '/';
      }
    mkdir(dir, 0700);
  }
  snprintf(tmp, sizeof tmp, "%s.tmp", path);
  if (!(f = fopen(tmp, "w")))
    return 0;
  for (int i = 0; i < il_hist_n; i++) {
    IlHist *h = &il_hist[i];
    fprintf(f, "%s\t%u\t%lld\t%u,%u,%u,%u,%u,%u,%u,%u,%u\t%u,%u,%u,%u\n",
            h->key, h->count, h->last, h->tag[0], h->tag[1], h->tag[2],
            h->tag[3], h->tag[4], h->tag[5], h->tag[6], h->tag[7], h->tag[8],
            h->hour[0], h->hour[1], h->hour[2], h->hour[3]);
  }
  if (fclose(f) != 0)
    return 0;
  return rename(tmp, path) == 0;
}
static inline int il_hour_bucket(long long wall) {
  time_t t = (time_t)wall;
  struct tm tm;
  localtime_r(&t, &tm);
  return tm.tm_hour < 6 ? 0 : tm.tm_hour < 12 ? 1 : tm.tm_hour < 18 ? 2 : 3;
}
/* Integer-ish log2 without libm (good to ~0.1). */
static inline double il_log2(double x) {
  int e = 0;
  if (x <= 1)
    return 0;
  while (x >= 2) {
    x /= 2;
    e++;
  }
  return e + (x - 1);
}
/* Frequency (log), recency (decay over weeks, never to zero) and context:
 * share of launches on this tag and in this part of the day. */
static inline int il_hist_score(const IlHist *h, long long now, int tag,
                                int bucket) {
  double days, f;
  if (!h || !h->count)
    return 0;
  days = (double)(now - h->last) / 86400.0;
  if (days < 0)
    days = 0;
  f = 25 * il_log2(1 + h->count) * (0.4 + 0.6 / (1 + days / 7));
  if (tag >= 0 && tag < 9)
    f += 35.0 * h->tag[tag] / h->count;
  if (bucket >= 0 && bucket < 4)
    f += 20.0 * h->hour[bucket] / h->count;
  return (int)(f + 0.5);
}
static inline void il_hist_record(const char *key, long long now, int tag) {
  IlHist *h;
  if (!key || !*key)
    return;
  if (!il_hist_loaded)
    il_hist_load();
  if (!il_hist && !(il_hist = calloc(IL_HIST_MAX, sizeof *il_hist)))
    return;
  if (!(h = il_hist_find(key))) {
    if (il_hist_n == IL_HIST_MAX) { /* forget the weakest entry */
      int worst = 0, ws = 1 << 30;
      for (int i = 0; i < il_hist_n; i++) {
        int s = il_hist_score(&il_hist[i], now, -1, -1);
        if (s < ws) {
          ws = s;
          worst = i;
        }
      }
      free(il_hist[worst].key);
      il_hist[worst] = il_hist[--il_hist_n];
    }
    h = &il_hist[il_hist_n++];
    memset(h, 0, sizeof *h);
    h->key = il_strdup(key);
    il_hist_reindex();
  }
  h->count++;
  h->last = now;
  if (tag >= 0 && tag < 9 && h->tag[tag] < 65535)
    h->tag[tag]++;
  {
    int b = il_hour_bucket(now);
    if (h->hour[b] < 65535)
      h->hour[b]++;
  }
  (void)il_hist_save();
}

/* ---- island actions ------------------------------------------------------ */
typedef struct {
  const char *id, *name, *words, *glyph;
  int where; /* 1 dwm, 2 i3, 3 both */
} IlAction;
static const IlAction il_actions[] = {
    {"kalendar", "Kalendář", "kalendar calendar datum google udalosti",
     "", 3},
    {"pocasi", "Počasí", "pocasi weather predpoved teplota", "", 3},
    {"casovac", "Časovače", "casovac timer pomodoro prace stopky", "",
     3},
    {"casovac-pauza", "Časovač: pozastavit / pokračovat",
     "casovac pauza pozastavit pokracovat timer", "", 3},
    {"poznamky", "Poznámky", "poznamky notes zapisky", "", 3},
    {"caffeine", "Caffeine: zapnout / vypnout",
     "caffeine kava nespat uspani obrazovka", "", 3},
    {"media", "Média: přehrát / pozastavit",
     "media hudba prehrat pauza mpd play pause", "", 1},
    {"ram", "RAM – podrobnosti", "ram pamet memory", "", 3},
    {"cpu", "CPU – podrobnosti", "cpu procesor vytizeni", "", 3},
    {"sit", "Síť – podrobnosti", "sit net internet rychlost", "", 3},
    {"uspat", "Uspat počítač", "uspat suspend spanek", "", 3},
    {"odhlasit", "Odhlásit se", "odhlasit logout konec relace", "", 3},
    {"restart", "Restartovat počítač", "restartovat reboot", "", 3},
    {"vypnout", "Vypnout počítač", "vypnout poweroff shutdown", "", 3},
};
#define IL_NACTIONS ((int)(sizeof il_actions / sizeof il_actions[0]))

/* ---- global state of the helper ------------------------------------------ */
typedef struct {
  char kind, terminal;
  int score;
  char glyph[8], key[512], name[256], detail[320], run[1024], hist[512],
      sortname[96];
} IlResult;
static IlList il_progs, il_wins, il_wins_new, il_dirs, il_files;
static IlResult il_res[IL_MAX_RESULTS];
static int il_nres, il_total, il_seq = -1, il_tag;
static char il_terminal[128] = "alacritty";
static char il_clients_root[1024] = ""; /* "" = clients off */
static char il_clients_current[128] = ""; /* subfolder ranked first */
static char il_search_script[4096] = "";  /* island-client-search.py */
static char il_note[160] = "";
static char il_browser[256] = ""; /* "" = zen-browser, firefox, … xdg-open */
static char il_player[512] = ""; /* "" = mpv-history if installed, else mpv */
static int il_svc;               /* service of the last query (BEGIN line) */
/* when the indexes were built; dir mtimes detect installs/removals */
static long long il_progs_built, il_files_mtime = -1, il_dirs_built;
static unsigned long il_progs_sig;
static pid_t il_dirs_pid;
static int il_dirs_fd = -1;
static char *il_dirs_buf;
static size_t il_dirs_len, il_dirs_cap;
static int il_last_mode;
static char il_last_query[IL_QUERY_MAX + 1];

static inline void il_configure_web(const char *browser, const char *player) {
  if (browser)
    snprintf(il_browser, sizeof il_browser, "%s", browser);
  if (player)
    snprintf(il_player, sizeof il_player, "%s", player);
}
static inline void il_configure(const char *terminal, const char *clients_root,
                                const char *clients_current,
                                const char *search_script) {
  const char *home = getenv("HOME");
  if (terminal && *terminal)
    snprintf(il_terminal, sizeof il_terminal, "%s", terminal);
  if (clients_root) {
    if (clients_root[0] == '~' && home) {
      if (snprintf(il_clients_root, sizeof il_clients_root, "%s%s", home,
                   clients_root + 1) >= (int)sizeof il_clients_root)
        il_clients_root[0] = 0; /* too long: off */
    } else
      snprintf(il_clients_root, sizeof il_clients_root, "%s", clients_root);
    while (strlen(il_clients_root) > 1 &&
           il_clients_root[strlen(il_clients_root) - 1] == '/')
      il_clients_root[strlen(il_clients_root) - 1] = 0;
  }
  if (clients_current)
    snprintf(il_clients_current, sizeof il_clients_current, "%s",
             clients_current);
  if (search_script)
    snprintf(il_search_script, sizeof il_search_script, "%s", search_script);
}

/* ---- program index: .desktop applications + commands in $PATH ----------- */
static inline unsigned long il_mix(unsigned long h, long long v) {
  return (h ^ (unsigned long)v) * 1099511628211UL + 7;
}
static inline int il_progs_seen(const char *key) {
  for (int i = 0; i < il_progs.n; i++)
    if (!strcmp(il_progs.v[i].key, key))
      return 1;
  return 0;
}
static inline void il_scan_apps(const char *dir, const char *prefix,
                                unsigned long *sig, int depth) {
  DIR *d = opendir(dir);
  struct dirent *e;
  struct stat st;
  const char *cur = getenv("XDG_CURRENT_DESKTOP");
  if (!d)
    return;
  if (stat(dir, &st) == 0)
    *sig = il_mix(il_mix(*sig, (long long)st.st_mtime), (long long)st.st_ino);
  while ((e = readdir(d))) {
    char path[4096], id[512];
    size_t n = strlen(e->d_name);
    IlDesktop de;
    IlItem *it;
    if (e->d_name[0] == '.')
      continue;
    snprintf(path, sizeof path, "%s/%s", dir, e->d_name);
    if (n < 9 || strcmp(e->d_name + n - 8, ".desktop")) {
      if (depth < 3 && stat(path, &st) == 0 && S_ISDIR(st.st_mode)) {
        char sub[512];
        snprintf(sub, sizeof sub, "%s%s-", prefix, e->d_name);
        il_scan_apps(path, sub, sig, depth + 1);
      }
      continue;
    }
    snprintf(id, sizeof id, "app:%s%s", prefix, e->d_name);
    if (il_progs_seen(id))
      continue; /* user's copy (scanned first) wins, even if hidden */
    if (!il_desktop_read(path, &de))
      continue;
    it = il_list_add(&il_progs);
    if (!it)
      break;
    it->kind = IL_K_APP;
    it->key = il_strdup(id);
    if (!de.app || de.hidden || de.nodisplay || !de.exec[0] || !de.name[0] ||
        (de.tryexec[0] && !il_in_path(de.tryexec)) ||
        (cur && *cur && de.onlyshow[0] && !il_desktop_listed(de.onlyshow, cur)) ||
        (cur && *cur && de.notshow[0] && il_desktop_listed(de.notshow, cur))) {
      it->kind = 0; /* placeholder: hides the same id further down */
      continue;
    }
    it->terminal = (char)de.terminal;
    it->name = il_strdup(de.name);
    it->detail = il_strdup(de.generic[0] ? de.generic : de.comment);
    it->fold = il_folddup(de.name);
    {
      char extra[2600], base[1024];
      const char *b = de.exec, *sp;
      /* first word of Exec without path: "zen-browser" */
      sp = strchr(b, ' ');
      snprintf(base, sizeof base, "%.*s", (int)(sp ? (size_t)(sp - b) : strlen(b)), b);
      if (strrchr(base, '/'))
        memmove(base, strrchr(base, '/') + 1, strlen(strrchr(base, '/')));
      snprintf(extra, sizeof extra, "%s %s %s %s", de.generic, de.keywords,
               base, de.comment);
      it->extra = il_folddup(extra);
      if (de.wmclass[0])
        it->wmclass = il_folddup(de.wmclass);
      else {
        char stem[512];
        snprintf(stem, sizeof stem, "%s", id + 4);
        stem[strlen(stem) - 8] = 0; /* .desktop */
        /* "org.gnome.Nautilus" -> also try the last component */
        it->wmclass = il_folddup(stem);
      }
    }
    it->run = il_strdup(de.exec);
  }
  closedir(d);
}
static inline int il_cmp_str(const void *a, const void *b) {
  return strcmp(*(char *const *)a, *(char *const *)b);
}
static inline void il_scan_path(unsigned long *sig) {
  const char *path = getenv("PATH");
  char buf[2048], *dir, *save = NULL;
  char **names = NULL;
  size_t n = 0, cap = 0;
  snprintf(buf, sizeof buf, "%s", path && *path ? path : "/usr/local/bin:/usr/bin");
  for (dir = strtok_r(buf, ":", &save); dir; dir = strtok_r(NULL, ":", &save)) {
    DIR *d = opendir(dir);
    struct dirent *e;
    struct stat st;
    int dfd;
    if (!d)
      continue;
    if (stat(dir, &st) == 0)
      *sig = il_mix(il_mix(*sig, (long long)st.st_mtime), (long long)st.st_ino);
    dfd = dirfd(d);
    while ((e = readdir(d))) {
      if (e->d_name[0] == '.' || strlen(e->d_name) > 80)
        continue;
      if (e->d_type == DT_DIR)
        continue;
      if (faccessat(dfd, e->d_name, X_OK, 0) != 0)
        continue;
      if (e->d_type != DT_REG &&
          (fstatat(dfd, e->d_name, &st, 0) != 0 || !S_ISREG(st.st_mode)))
        continue;
      if (n == cap) {
        size_t nc = cap ? cap * 2 : 1024;
        char **v = realloc(names, nc * sizeof *v);
        if (!v)
          break;
        names = v;
        cap = nc;
      }
      names[n++] = il_strdup(e->d_name);
    }
    closedir(d);
  }
  if (names)
    qsort(names, n, sizeof *names, il_cmp_str);
  for (size_t i = 0, kept = 0; i < n; i++) {
    IlItem *it;
    if (i && !strcmp(names[i], names[kept])) { /* same name in two dirs */
      free(names[i]);
      continue;
    }
    kept = i;
    if ((it = il_list_add(&il_progs))) {
      char key[128];
      snprintf(key, sizeof key, "cmd:%s", names[i]);
      it->kind = IL_K_CMD;
      it->key = il_strdup(key);
      it->name = names[i];
      it->detail = il_strdup("příkaz");
      it->fold = il_folddup(names[i]);
      it->extra = il_strdup("");
      it->run = il_strdup(names[i]);
    } else
      free(names[i]);
  }
  free(names);
}
static inline unsigned long il_progs_signature(void) {
  /* cheap: stat of the directories only */
  const char *home = getenv("HOME"), *dd = getenv("XDG_DATA_DIRS"),
             *dh = getenv("XDG_DATA_HOME"), *path = getenv("PATH");
  char buf[4096], d[4200], *dir, *save = NULL;
  unsigned long sig = 1469598103934665603UL;
  struct stat st;
  if (dh && *dh)
    snprintf(d, sizeof d, "%s/applications", dh);
  else
    snprintf(d, sizeof d, "%s/.local/share/applications", home ? home : "");
  if (stat(d, &st) == 0)
    sig = il_mix(il_mix(sig, (long long)st.st_mtime), (long long)st.st_ino);
  snprintf(buf, sizeof buf, "%s", dd && *dd ? dd : "/usr/local/share:/usr/share");
  for (dir = strtok_r(buf, ":", &save); dir; dir = strtok_r(NULL, ":", &save)) {
    snprintf(d, sizeof d, "%s/applications", dir);
    if (stat(d, &st) == 0)
      sig = il_mix(il_mix(sig, (long long)st.st_mtime), (long long)st.st_ino);
  }
  save = NULL;
  snprintf(buf, sizeof buf, "%s", path && *path ? path : "/usr/local/bin:/usr/bin");
  for (dir = strtok_r(buf, ":", &save); dir; dir = strtok_r(NULL, ":", &save))
    if (stat(dir, &st) == 0)
      sig = il_mix(il_mix(sig, (long long)st.st_mtime), (long long)st.st_ino);
  return sig;
}
static inline void il_build_progs(long long now) {
  const char *home = getenv("HOME"), *dd = getenv("XDG_DATA_DIRS"),
             *dh = getenv("XDG_DATA_HOME");
  char buf[4096], d[4200], *dir, *save = NULL;
  unsigned long sig = 0;
  il_list_free(&il_progs);
  if (dh && *dh)
    snprintf(d, sizeof d, "%s/applications", dh);
  else
    snprintf(d, sizeof d, "%s/.local/share/applications", home ? home : "");
  il_scan_apps(d, "", &sig, 0);
  snprintf(buf, sizeof buf, "%s", dd && *dd ? dd : "/usr/local/share:/usr/share");
  for (dir = strtok_r(buf, ":", &save); dir; dir = strtok_r(NULL, ":", &save)) {
    snprintf(d, sizeof d, "%s/applications", dir);
    il_scan_apps(d, "", &sig, 0);
  }
  il_scan_path(&sig);
  il_progs_built = now;
  il_progs_sig = il_progs_signature();
}

/* ---- recently used files (~/.local/share/recently-used.xbel) ------------- */
static inline int il_hexval(int c) {
  return c >= '0' && c <= '9'   ? c - '0'
         : c >= 'a' && c <= 'f' ? c - 'a' + 10
         : c >= 'A' && c <= 'F' ? c - 'A' + 10
                                : -1;
}
static inline void il_uri_path(const char *uri, char *dst, size_t cap) {
  size_t n = 0;
  if (strncmp(uri, "file://", 7)) {
    dst[0] = 0;
    return;
  }
  uri += 7;
  for (; *uri && *uri != '"' && n + 1 < cap; uri++) {
    if (*uri == '%' && il_hexval(uri[1]) >= 0 && il_hexval(uri[2]) >= 0) {
      dst[n++] = (char)(il_hexval(uri[1]) * 16 + il_hexval(uri[2]));
      uri += 2;
    } else if (!strncmp(uri, "&amp;", 5)) {
      dst[n++] = '&';
      uri += 4;
    } else
      dst[n++] = *uri;
  }
  dst[n] = 0;
}
static inline long long il_iso_time(const char *s) {
  struct tm tm;
  memset(&tm, 0, sizeof tm);
  if (sscanf(s, "%d-%d-%dT%d:%d:%d", &tm.tm_year, &tm.tm_mon, &tm.tm_mday,
             &tm.tm_hour, &tm.tm_min, &tm.tm_sec) != 6)
    return 0;
  tm.tm_year -= 1900;
  tm.tm_mon -= 1;
  tm.tm_isdst = -1;
  return (long long)mktime(&tm); /* UTC vs local: only the order matters */
}
static inline int il_cmp_stamp(const void *a, const void *b) {
  const IlItem *x = a, *y = b;
  return x->stamp < y->stamp ? 1 : x->stamp > y->stamp ? -1 : 0;
}
static inline void il_build_files(void) {
  const char *home = getenv("HOME"), *dh = getenv("XDG_DATA_HOME");
  char path[4096];
  struct stat st;
  FILE *f;
  char *data, *p;
  long size;
  if (dh && *dh)
    snprintf(path, sizeof path, "%s/recently-used.xbel", dh);
  else
    snprintf(path, sizeof path, "%s/.local/share/recently-used.xbel",
             home ? home : "");
  if (stat(path, &st) != 0) {
    il_list_free(&il_files);
    il_files_mtime = 0;
    return;
  }
  if ((long long)st.st_mtime == il_files_mtime)
    return;
  il_files_mtime = (long long)st.st_mtime;
  il_list_free(&il_files);
  if (!(f = fopen(path, "r")))
    return;
  size = st.st_size > 8 * 1024 * 1024 ? 8 * 1024 * 1024 : (long)st.st_size;
  data = malloc((size_t)size + 1);
  if (!data) {
    fclose(f);
    return;
  }
  size = (long)fread(data, 1, (size_t)size, f);
  data[size] = 0;
  fclose(f);
  for (p = strstr(data, "<bookmark "); p; p = strstr(p + 1, "<bookmark ")) {
    char *end = strchr(p, '>'), *href, *mod, file[4096];
    IlItem *it;
    if (!end)
      break;
    *end = 0;
    href = strstr(p, "href=\"");
    mod = strstr(p, "modified=\"");
    if (!href) {
      *end = '>';
      continue;
    }
    il_uri_path(href + 6, file, sizeof file);
    if (file[0] == '/' && il_utf8_valid(file) && (it = il_list_add(&il_files))) {
      char key[4200];
      const char *base = strrchr(file, '/') + 1;
      snprintf(key, sizeof key, "file:%s", file);
      it->kind = IL_K_FILE;
      it->key = il_strdup(key);
      it->name = il_strdup(*base ? base : file);
      it->fold = il_folddup(it->name);
      {
        char dir[4096];
        snprintf(dir, sizeof dir, "%s", file);
        *strrchr(dir, '/') = 0;
        if (home && !strncmp(dir, home, strlen(home))) {
          char tmp[4096];
          snprintf(tmp, sizeof tmp, "~%s", dir + strlen(home));
          snprintf(dir, sizeof dir, "%s", tmp);
        }
        it->detail = il_strdup(dir);
        it->extra = il_folddup(dir);
      }
      it->run = il_strdup(file);
      it->stamp = mod ? il_iso_time(mod + 10) : 0;
    }
    *end = '>';
  }
  free(data);
  if (il_files.n)
    qsort(il_files.v, (size_t)il_files.n, sizeof *il_files.v, il_cmp_stamp);
  /* keep the 300 newest */
  while (il_files.n > 300) {
    IlItem *it = &il_files.v[--il_files.n];
    free(it->key);
    free(it->name);
    free(it->detail);
    free(it->fold);
    free(it->extra);
    free(it->run);
    free(it->wmclass);
  }
}

/* ---- client folders: a child walks the tree, the helper reads a pipe ----- */
static inline void il_walk(const char *root, const char *rel, int depth,
                           FILE *out, int *count) {
  char path[4096];
  DIR *d;
  struct dirent *e;
  if (depth > 12 || *count > 100000)
    return;
  if (snprintf(path, sizeof path, "%s%s%s", root, *rel ? "/" : "", rel) >=
      (int)sizeof path)
    return;
  if (!(d = opendir(path)))
    return;
  while ((e = readdir(d))) {
    char sub[4096];
    struct stat st;
    if (e->d_name[0] == '.')
      continue;
    if (e->d_type == DT_LNK)
      continue;
    if (e->d_type != DT_DIR) {
      char full[4400];
      if (e->d_type != DT_UNKNOWN)
        continue;
      if (snprintf(full, sizeof full, "%s/%s", path, e->d_name) >=
              (int)sizeof full ||
          lstat(full, &st) != 0 || !S_ISDIR(st.st_mode))
        continue;
    }
    if (!il_utf8_valid(e->d_name))
      continue; /* old archives with non-UTF-8 names */
    if (snprintf(sub, sizeof sub, "%s%s%s", rel, *rel ? "/" : "", e->d_name) >=
        (int)sizeof sub)
      continue;
    fprintf(out, "%d\t%s\n", depth, sub);
    (*count)++;
    il_walk(root, sub, depth + 1, out, count);
  }
  closedir(d);
}
static inline void il_dirs_start(long long now) {
  int fds[2];
  pid_t pid;
  if (!il_clients_root[0] || il_dirs_pid > 0 || pipe(fds) < 0)
    return;
  pid = fork();
  if (pid < 0) {
    close(fds[0]);
    close(fds[1]);
    return;
  }
  if (pid == 0) {
    FILE *out;
    int count = 0;
    for (int fd = 3; fd < 1024; fd++) /* not the island socket etc. */
      if (fd != fds[1])
        close(fd);
    out = fdopen(fds[1], "w");
    if (!out)
      _exit(1);
    if (nice(10) < 0) {
    }
    il_walk(il_clients_root, "", 0, out, &count);
    fclose(out);
    _exit(0);
  }
  close(fds[1]);
  fcntl(fds[0], F_SETFL, fcntl(fds[0], F_GETFL, 0) | O_NONBLOCK);
  fcntl(fds[0], F_SETFD, FD_CLOEXEC);
  il_dirs_pid = pid;
  il_dirs_fd = fds[0];
  il_dirs_len = 0;
  il_dirs_built = now;
}
static inline int il_dirs_ready(void) { return il_dirs.n > 0; }
/* Called when il_dirs_fd is readable. Returns 1 when a new index is ready. */
static inline int il_dirs_poll(void) {
  char buf[16384];
  ssize_t n;
  if (il_dirs_fd < 0)
    return 0;
  while ((n = read(il_dirs_fd, buf, sizeof buf)) > 0) {
    if (il_dirs_len + (size_t)n + 1 > il_dirs_cap) {
      size_t cap = il_dirs_cap ? il_dirs_cap * 2 : 65536;
      char *b;
      while (cap < il_dirs_len + (size_t)n + 1)
        cap *= 2;
      if (cap > 64 * 1024 * 1024 || !(b = realloc(il_dirs_buf, cap)))
        break;
      il_dirs_buf = b;
      il_dirs_cap = cap;
    }
    memcpy(il_dirs_buf + il_dirs_len, buf, (size_t)n);
    il_dirs_len += (size_t)n;
  }
  if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR))
    return 0;
  /* EOF: the walk is complete */
  close(il_dirs_fd);
  il_dirs_fd = -1;
  if (il_dirs_pid > 0)
    waitpid(il_dirs_pid, NULL, 0);
  il_dirs_pid = 0;
  {
    IlList fresh = {NULL, 0, 0};
    char *p = il_dirs_buf, *end = il_dirs_buf ? il_dirs_buf + il_dirs_len : NULL;
    size_t curlen = strlen(il_clients_current);
    while (p && p < end) {
      char *nl = memchr(p, '\n', (size_t)(end - p)), *tab;
      IlItem *it;
      if (!nl)
        break;
      *nl = 0;
      tab = strchr(p, '\t');
      if (tab && (it = il_list_add(&fresh))) {
        const char *rel = tab + 1, *base = strrchr(rel, '/');
        char key[4300], abs[4200];
        it->kind = IL_K_DIR;
        it->depth = atoi(p);
        snprintf(abs, sizeof abs, "%s/%s", il_clients_root, rel);
        snprintf(key, sizeof key, "dir:%s", abs);
        it->key = il_strdup(key);
        it->name = il_strdup(base ? base + 1 : rel);
        it->detail = il_strdup(rel);
        it->fold = il_folddup(it->name);
        it->extra = il_folddup(rel);
        it->run = il_strdup(abs);
        it->current = (char)(curlen && !strncmp(rel, il_clients_current, curlen) &&
                             (rel[curlen] == '/' || !rel[curlen]));
      }
      p = nl + 1;
    }
    il_list_free(&il_dirs);
    il_dirs = fresh;
  }
  il_dirs_len = 0;
  return 1;
}

/* ---- windows (sent by the UI on every open) ------------------------------ */
static inline void il_windows_begin(void) { il_list_free(&il_wins_new); }
static inline void il_window_add(const char *id, int tag, char *instance,
                                 char *klass, char *title) {
  IlItem *it = il_list_add(&il_wins_new);
  il_unwire(instance);
  il_unwire(klass);
  il_unwire(title);
  char key[64], detail[300], extra[600];
  if (!it)
    return;
  snprintf(key, sizeof key, "win:%.40s", id);
  if (tag >= 0)
    snprintf(detail, sizeof detail, "%s · plocha %d", *klass ? klass : instance,
             tag + 1);
  else
    snprintf(detail, sizeof detail, "%s", *klass ? klass : instance);
  snprintf(extra, sizeof extra, "%s %s", klass, instance);
  it->kind = IL_K_WIN;
  it->depth = tag;
  it->key = il_strdup(key);
  it->name = il_strdup(*title ? title : *klass ? klass : instance);
  it->detail = il_strdup(detail);
  it->fold = il_folddup(it->name);
  it->extra = il_folddup(extra);
  it->run = il_strdup(id);
  it->wmclass = il_folddup(extra);
}
static inline void il_windows_end(void) {
  il_list_free(&il_wins);
  il_wins = il_wins_new;
  memset(&il_wins_new, 0, sizeof il_wins_new);
}
/* A running window of this application? (class/instance == wmclass) */
static inline const IlItem *il_app_window(const IlItem *app) {
  if (!app->wmclass || !*app->wmclass)
    return NULL;
  for (int i = 0; i < il_wins.n; i++) {
    const char *w = il_wins.v[i].wmclass, *dot;
    char klass[300], *sp;
    snprintf(klass, sizeof klass, "%s", w);
    if ((sp = strchr(klass, ' ')))
      *sp = 0;
    if (!strcmp(klass, app->wmclass) || (sp && !strcmp(sp + 1, app->wmclass)))
      return &il_wins.v[i];
    /* org.mozilla.firefox.desktop vs class "firefox" */
    if ((dot = strrchr(app->wmclass, '.')) && !strcmp(klass, dot + 1))
      return &il_wins.v[i];
  }
  return NULL;
}

/* ---- opening the launcher -------------------------------------------------- */
static inline void il_open(int tag, long long now) {
  il_tag = tag;
  if (!il_hist_loaded)
    il_hist_load();
  /* .desktop/PATH: rebuild when a directory changed or after 10 minutes */
  if (!il_progs.n || il_progs_signature() != il_progs_sig ||
      now - il_progs_built > 600)
    il_build_progs(now);
  il_build_files();
  if (il_clients_root[0] && il_dirs_pid <= 0 && now - il_dirs_built > 120)
    il_dirs_start(now);
}
static inline void il_close(void) {
  il_seq = -1;
  il_nres = 0;
}

/* ---- online services (3.7 / 1.0.27) -------------------------------------------- */
static inline void il_urlenc(const char *src, char *dst, size_t cap) {
  static const char hex[] = "0123456789ABCDEF";
  size_t n = 0;
  for (; *src && n + 4 < cap; src++) {
    unsigned char c = (unsigned char)*src;
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
        (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~')
      dst[n++] = (char)c;
    else if (c == ' ')
      dst[n++] = '+';
    else {
      dst[n++] = '%';
      dst[n++] = hex[c >> 4];
      dst[n++] = hex[c & 15];
    }
  }
  dst[n] = 0;
}
/* "Futurama (1999)!" -> "futurama-1999" */
static inline void il_slug(const char *src, char *dst, size_t cap) {
  char f[512];
  size_t n = 0;
  il_fold(src, f, sizeof f);
  for (const char *p = f; *p && n + 2 < cap; p++) {
    if ((*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9'))
      dst[n++] = *p;
    else if (n && dst[n - 1] != '-')
      dst[n++] = '-';
  }
  while (n && dst[n - 1] == '-')
    n--;
  dst[n] = 0;
}
static inline void il_trimmed_fold(const char *src, char *dst, size_t cap) {
  size_t n;
  while (*src == ' ')
    src++;
  il_fold(src, dst, cap);
  n = strlen(dst);
  while (n && dst[n - 1] == ' ')
    dst[--n] = 0;
}

/* YouTube: yt-dlp runs as a child of the helper, the results come through a
 * pipe. The search history is shared with youtube-rofi.sh. */
static pid_t il_yt_pid;
static int il_yt_fd = -1, il_yt_state; /* 0 none, 1 running, 2 done, 3 failed */
static char il_yt_q[IL_QUERY_MAX * 2 + 8]; /* folded query of the results */
static char *il_yt_buf;
static size_t il_yt_len, il_yt_cap;
static IlList il_yt;
static inline void il_yt_hist_path(char *dst, size_t cap) {
  const char *c = getenv("XDG_CACHE_HOME"), *home = getenv("HOME");
  if (c && *c)
    snprintf(dst, cap, "%s/youtube-rofi-history", c);
  else
    snprintf(dst, cap, "%s/.cache/youtube-rofi-history", home ? home : "/tmp");
}
/* Up to max lines, newest first. Returns the count. */
static inline int il_yt_hist(char lines[][IL_QUERY_MAX + 1], int max) {
  char path[4096], buf[1024];
  FILE *f;
  int n = 0;
  il_yt_hist_path(path, sizeof path);
  if (!(f = fopen(path, "r")))
    return 0;
  while (n < max && fgets(buf, sizeof buf, f)) {
    size_t l = strcspn(buf, "\r\n");
    buf[l] = 0;
    if (l)
      snprintf(lines[n++], IL_QUERY_MAX + 1, "%.200s", buf);
  }
  fclose(f);
  return n;
}
static inline void il_yt_hist_add(const char *q) {
  char lines[50][IL_QUERY_MAX + 1], path[4096], tmp[4200];
  int n = il_yt_hist(lines, 50);
  FILE *f;
  il_yt_hist_path(path, sizeof path);
  if (snprintf(tmp, sizeof tmp, "%s.tmp", path) >= (int)sizeof tmp)
    return;
  {
    char dir[4096], *slash;
    snprintf(dir, sizeof dir, "%s", path);
    if ((slash = strrchr(dir, '/'))) {
      *slash = 0;
      mkdir(dir, 0700); /* ~/.cache on a fresh account */
    }
  }
  if (!(f = fopen(tmp, "w")))
    return;
  fprintf(f, "%s\n", q);
  for (int i = 0, k = 1; i < n && k < 50; i++)
    if (strcmp(lines[i], q)) {
      fprintf(f, "%s\n", lines[i]);
      k++;
    }
  if (fclose(f) == 0)
    rename(tmp, path);
}
static inline void il_yt_stop(void) {
  if (il_yt_pid > 0) {
    kill(il_yt_pid, SIGTERM);
    waitpid(il_yt_pid, NULL, 0);
  }
  if (il_yt_fd >= 0)
    close(il_yt_fd);
  il_yt_pid = 0;
  il_yt_fd = -1;
}
static inline void il_yt_start(const char *text) {
  int fds[2];
  pid_t pid;
  char arg[IL_QUERY_MAX + 32];
  il_yt_stop();
  while (*text == ' ')
    text++;
  if (!*text)
    return;
  il_trimmed_fold(text, il_yt_q, sizeof il_yt_q);
  il_yt_hist_add(text);
  il_list_free(&il_yt);
  il_yt_len = 0;
  il_yt_state = 3;
  snprintf(arg, sizeof arg, "ytsearch20:%.200s", text);
  if (pipe(fds) < 0)
    return;
  pid = fork();
  if (pid < 0) {
    close(fds[0]);
    close(fds[1]);
    return;
  }
  if (pid == 0) {
    int null = open("/dev/null", O_RDWR);
    dup2(fds[1], 1);
    if (null >= 0) {
      dup2(null, 0);
      dup2(null, 2);
    }
    for (int fd = 3; fd < 1024; fd++)
      close(fd);
    signal(SIGPIPE, SIG_DFL);
    setsid();
    execlp("yt-dlp", "yt-dlp", arg, "--flat-playlist", "--no-warnings",
           "--print", "%(title)s\t%(channel,uploader)s\t%(duration)s\t%(url)s",
           (char *)NULL);
    { /* pip install --user puts it in ~/.local/bin, often not in PATH */
      const char *home = getenv("HOME");
      char local[1024];
      snprintf(local, sizeof local, "%s/.local/bin/yt-dlp", home ? home : "");
      execl(local, "yt-dlp", arg, "--flat-playlist", "--no-warnings",
            "--print", "%(title)s\t%(channel,uploader)s\t%(duration)s\t%(url)s",
            (char *)NULL);
    }
    _exit(127);
  }
  close(fds[1]);
  fcntl(fds[0], F_SETFL, fcntl(fds[0], F_GETFL, 0) | O_NONBLOCK);
  fcntl(fds[0], F_SETFD, FD_CLOEXEC);
  il_yt_pid = pid;
  il_yt_fd = fds[0];
  il_yt_state = 1;
}
static inline void il_duration(const char *secs, char *dst, size_t cap) {
  long s = strcmp(secs, "NA") ? (long)atof(secs) : 0;
  if (s <= 0)
    dst[0] = 0;
  else if (s >= 3600)
    snprintf(dst, cap, "%ld:%02ld:%02ld", s / 3600, s / 60 % 60, s % 60);
  else
    snprintf(dst, cap, "%ld:%02ld", s / 60, s % 60);
}
/* Called when il_yt_fd is readable. Returns 1 when the search finished. */
static inline int il_yt_poll(void) {
  char buf[8192];
  ssize_t n;
  int status = 0;
  if (il_yt_fd < 0)
    return 0;
  while ((n = read(il_yt_fd, buf, sizeof buf)) > 0) {
    if (il_yt_len + (size_t)n + 1 > il_yt_cap) {
      size_t cap = il_yt_cap ? il_yt_cap * 2 : 16384;
      char *b;
      while (cap < il_yt_len + (size_t)n + 1)
        cap *= 2;
      if (cap > 4 * 1024 * 1024 || !(b = realloc(il_yt_buf, cap)))
        break;
      il_yt_buf = b;
      il_yt_cap = cap;
    }
    memcpy(il_yt_buf + il_yt_len, buf, (size_t)n);
    il_yt_len += (size_t)n;
  }
  if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR))
    return 0;
  close(il_yt_fd);
  il_yt_fd = -1;
  if (il_yt_pid > 0)
    waitpid(il_yt_pid, &status, 0);
  il_yt_pid = 0;
  {
    char *p = il_yt_buf, *end = il_yt_buf ? il_yt_buf + il_yt_len : NULL;
    while (p && p < end) {
      char *nl = memchr(p, '\n', (size_t)(end - p)), *f[4];
      int k = 0;
      IlItem *it;
      if (!nl)
        break;
      *nl = 0;
      f[k++] = p;
      while (k < 4 && (p = strchr(p, '\t'))) {
        *p++ = 0;
        f[k++] = p;
      }
      if (k == 4 && !strncmp(f[3], "http", 4) && (it = il_list_add(&il_yt))) {
        char dur[32], detail[400];
        il_duration(f[2], dur, sizeof dur);
        snprintf(detail, sizeof detail, "%.300s%s%s",
                 strcmp(f[1], "NA") ? f[1] : "YouTube", *dur ? " · " : "", dur);
        it->kind = IL_K_VIDEO;
        it->key = il_strdup("video");
        it->name = il_strdup(f[0]);
        it->detail = il_strdup(detail);
        it->fold = il_folddup(f[0]);
        it->extra = il_strdup("");
        it->run = il_strdup(f[3]);
      }
      p = nl + 1;
    }
  }
  il_yt_state = il_yt.n ? 2 : 3;
  return 1;
}
/* The browser for web rows: [launcher] browser, else the first one installed.
 * xdg-open is the last resort: without a default browser it does nothing. */
static inline char *il_browser_cmd(void) {
  static char *const known[] = {"zen-browser", "zen", "firefox", "librewolf",
                                "chromium", "google-chrome-stable", "brave",
                                "qutebrowser", "xdg-open"};
  if (il_browser[0] && strcmp(il_browser, "auto"))
    return il_browser;
  for (size_t i = 0; i < sizeof known / sizeof known[0]; i++)
    if (il_in_path(known[i]))
      return known[i];
  return known[sizeof known / sizeof known[0] - 1];
}
static inline int il_spawn(char *const argv[]);
/* Environment the next il_spawn() child gets on top of the helper's own
 * (used to reach a running browser over D-Bus). "NAME=value" strings. */
static char il_env_extra[12][1024];
static int il_env_n;
/* A running browser of this family: copy the variables its remote control
 * needs. The helper may have started before the session had D-Bus set, and
 * Zen/Firefox then cannot find the open window and start a new one. */
static inline void il_env_from_browser(const char *base) {
  static const char *const want[] = {"DBUS_SESSION_BUS_ADDRESS", "DISPLAY",
                                     "XAUTHORITY", "WAYLAND_DISPLAY",
                                     "XDG_RUNTIME_DIR", "MOZ_DBUS_REMOTE",
                                     "MOZ_ENABLE_WAYLAND", "XDG_SESSION_TYPE"};
  DIR *d = opendir("/proc");
  struct dirent *e;
  char fam[32];
  il_env_n = 0;
  if (!d)
    return;
  snprintf(fam, sizeof fam, "%.8s", base); /* "zen-brow" -> "zen", "firefox" */
  if (!strncmp(fam, "zen", 3))
    fam[3] = 0;
  while ((e = readdir(d))) {
    char path[300], comm[64] = "", *buf;
    FILE *f;
    size_t n;
    struct stat st;
    if (e->d_name[0] < '0' || e->d_name[0] > '9')
      continue;
    snprintf(path, sizeof path, "/proc/%.20s/comm", e->d_name);
    if (!(f = fopen(path, "r")))
      continue;
    if (!fgets(comm, sizeof comm, f))
      comm[0] = 0;
    fclose(f);
    if (strncmp(comm, fam, strlen(fam)))
      continue;
    snprintf(path, sizeof path, "/proc/%.20s/environ", e->d_name);
    if (stat(path, &st) != 0 || st.st_uid != getuid() || !(f = fopen(path, "r")))
      continue;
    buf = malloc(262144);
    n = buf ? fread(buf, 1, 262143, f) : 0;
    fclose(f);
    if (!buf)
      break;
    buf[n] = 0;
    for (size_t i = 0; i < n && il_env_n < 12; i += strlen(buf + i) + 1)
      for (size_t k = 0; k < sizeof want / sizeof want[0]; k++) {
        size_t l = strlen(want[k]);
        if (!strncmp(buf + i, want[k], l) && buf[i + l] == '=')
          snprintf(il_env_extra[il_env_n++], sizeof il_env_extra[0], "%.1000s",
                   buf + i);
      }
    free(buf);
    if (il_env_n)
      break;
  }
  closedir(d);
}
/* Window the UI should focus after RUN ("A|FOCUS|<id>"), "" = none. */
static char il_focus_req[64];
/* An open Zen window: the one on the current tag first. */
static inline const IlItem *il_zen_window(void) {
  const IlItem *any = NULL;
  for (int i = 0; i < il_wins.n; i++) {
    const IlItem *w = &il_wins.v[i];
    if (!w->wmclass || !strstr(w->wmclass, "zen"))
      continue;
    if (w->depth == il_tag)
      return w;
    if (!any)
      any = w;
  }
  return any;
}
/* Zen 1.25 opens every command-line URL in a new window, whatever
 * browser.link.open_newwindow says. So: the UI focuses the open Zen window
 * and xdotool types Ctrl+T, the address and Enter into it. */
static inline int il_open_url_zen(const char *url) {
  const IlItem *w;
  static const char script[] =
      "i=0; while [ $i -lt 60 ]; do "
      "c=$(xdotool getactivewindow getwindowclassname 2>/dev/null); "
      "case \"$c\" in *[Zz]en*) break;; esac; sleep 0.05; i=$((i+1)); done; "
      "[ $i -lt 60 ] || exit 1; sleep 0.12; "
      "xdotool key --clearmodifiers ctrl+t && sleep 0.15 && "
      "xdotool type --clearmodifiers --delay 3 -- \"$1\" && "
      "xdotool key --clearmodifiers Return";
  if (!il_in_path("xdotool") || !(w = il_zen_window()) || !w->run)
    return -1;
  {
    char *v[6] = {"sh", "-c", (char *)script, "sh", (char *)url, NULL};
    int ok;
    il_env_from_browser("zen"); /* DISPLAY of the running Zen for xdotool */
    ok = il_spawn(v);
    il_env_n = 0;
    if (!ok)
      return 0;
  }
  snprintf(il_focus_req, sizeof il_focus_req, "%.60s", w->run);
  return 1;
}
/* Open a web page as a new tab of the running browser (not a new window). */
static inline int il_open_url(const char *url) {
  char *b = il_browser_cmd(), *v[5];
  const char *base = strrchr(b, '/') ? strrchr(b, '/') + 1 : b;
  int n = 0;
  if (!strncmp(base, "zen", 3)) {
    int z = il_open_url_zen(url);
    if (z >= 0)
      return z;
  }
  v[n++] = b;
  if (!strncmp(base, "zen", 3) || !strcmp(base, "firefox") ||
      !strcmp(base, "librewolf") || !strncmp(base, "firefox-", 8)) {
    v[n++] = "--new-tab";
    il_env_from_browser(base);
  }
  else if (!strcmp(base, "qutebrowser")) {
    v[n++] = "--target";
    v[n++] = "tab";
  }
  v[n++] = (char *)url;
  v[n] = NULL;
  {
    int ok = il_spawn(v);
    il_env_n = 0;
    return ok;
  }
}
static inline const char *il_player_cmd(void) {
  if (il_player[0])
    return il_player;
  return access("/usr/local/bin/mpv-history", X_OK) == 0
             ? "/usr/local/bin/mpv-history"
             : "mpv";
}
/* The query shows YouTube results of an earlier search: refresh on finish. */
static inline int il_yt_query_active(void) {
  const char *rest;
  char q[IL_QUERY_MAX * 2 + 8];
  if (il_seq < 0 || il_service(il_last_query, &rest) != IL_SVC_YT)
    return 0;
  il_trimmed_fold(rest, q, sizeof q);
  return !strcmp(q, il_yt_q);
}

/* ---- search ---------------------------------------------------------------- */
typedef struct {
  int score;
  const IlItem *it;
  const char *sortname;
  int dyn; /* index into il_dyn, -1 = item */
} IlCand;
static IlResult il_dyn[IL_MAX_RESULTS];
static int il_ndyn;
static IlCand il_top[IL_MAX_RESULTS];
static int il_ntop;
static inline int il_cand_better(int s, const char *name, const IlCand *c) {
  if (s != c->score)
    return s > c->score;
  return strcmp(name ? name : "", c->sortname ? c->sortname : "") < 0;
}
static inline void il_offer(int score, const IlItem *it, int dyn) {
  const char *name = it ? it->fold : il_dyn[dyn].sortname;
  int pos;
  il_total++;
  if (il_ntop == IL_MAX_RESULTS &&
      !il_cand_better(score, name, &il_top[IL_MAX_RESULTS - 1]))
    return;
  pos = il_ntop < IL_MAX_RESULTS ? il_ntop++ : IL_MAX_RESULTS - 1;
  while (pos > 0 && il_cand_better(score, name, &il_top[pos - 1])) {
    il_top[pos] = il_top[pos - 1];
    pos--;
  }
  il_top[pos].score = score;
  il_top[pos].it = it;
  il_top[pos].sortname = name;
  il_top[pos].dyn = dyn;
}
static inline IlResult *il_dyn_new(char kind, const char *glyph, int score) {
  IlResult *r;
  if (il_ndyn >= (int)(sizeof il_dyn / sizeof il_dyn[0]))
    return NULL;
  r = &il_dyn[il_ndyn];
  memset(r, 0, sizeof *r);
  r->kind = kind;
  snprintf(r->glyph, sizeof r->glyph, "%s", glyph);
  r->score = score;
  il_offer(score, NULL, il_ndyn);
  il_ndyn++;
  return r;
}
static inline int il_hscore(const char *key, long long now) {
  return il_hist_score(il_hist_find(key), now, il_tag, il_hour_bucket(now));
}
/* "t 25", "časovač 10", "25 min" -> minutes, else 0 */
static inline int il_timer_minutes(const char *f) {
  int m = 0, used = 0;
  char w[32];
  if (sscanf(f, "%31s %d%n", w, &m, &used) == 2 && used && !f[used] &&
      (!strcmp(w, "t") || !strcmp(w, "c") || !strncmp(w, "cas", 3) ||
       !strcmp(w, "timer")))
    return m >= 1 && m <= 720 ? m : 0;
  used = 0;
  if (sscanf(f, "%d %31s%n", &m, w, &used) == 2 && used && !f[used] &&
      (!strcmp(w, "m") || !strcmp(w, "min") || !strncmp(w, "minut", 5)))
    return m >= 1 && m <= 720 ? m : 0;
  used = 0;
  if (sscanf(f, "%dm%n", &m, &used) == 1 && used > 1 && !f[used])
    return m >= 1 && m <= 720 ? m : 0;
  return 0;
}
/* Rows for "y …" (YouTube), "t …" (Twitch) and "m …" (mrkaj.me). */
static inline void il_search_web(int svc, const char *text, long long now) {
  char q[IL_QUERY_MAX * 2 + 8], enc[IL_QUERY_MAX * 3 + 8];
  IlResult *r;
  il_trimmed_fold(text, q, sizeof q);
  il_urlenc(text, enc, sizeof enc);
  if (svc == IL_SVC_YT) {
    char hist[40][IL_QUERY_MAX + 1];
    int nh = il_yt_hist(hist, 40), same = q[0] && !strcmp(q, il_yt_q);
    if (same && il_yt_state == 1) {
      if ((r = il_dyn_new(IL_K_YTQ, IL_G_WAIT, 2000))) {
        snprintf(r->name, sizeof r->name, "Hledám na YouTube: %.200s…", text);
        snprintf(r->detail, sizeof r->detail, "yt-dlp – chvilku to trvá");
        snprintf(r->key, sizeof r->key, "ytwait");
      }
    } else if (same && il_yt_state == 2) {
      for (int i = 0; i < il_yt.n; i++)
        il_offer(1900 - i, &il_yt.v[i], -1);
    } else if (q[0] && (r = il_dyn_new(IL_K_YTQ, IL_G_YT, 2000))) {
      snprintf(r->name, sizeof r->name, "Hledat na YouTube: %.200s", text);
      snprintf(r->detail, sizeof r->detail, "%s",
               same && il_yt_state == 3
                   ? "nic nenalezeno nebo chybí yt-dlp · Enter zkusí znovu"
                   : "Enter hledá · výsledky se ukážou tady");
      snprintf(r->key, sizeof r->key, "ytq:%.200s", text);
    }
    for (int i = 0; i < nh; i++) { /* earlier searches */
      char f[IL_QUERY_MAX * 2 + 8];
      il_trimmed_fold(hist[i], f, sizeof f);
      if (!strcmp(f, q) || (q[0] && !strstr(f, q)))
        continue;
      if ((r = il_dyn_new(IL_K_YTQ, IL_G_HIST, 500 - i))) {
        snprintf(r->name, sizeof r->name, "%.200s", hist[i]);
        snprintf(r->detail, sizeof r->detail, "hledal jsi dřív");
        snprintf(r->key, sizeof r->key, "ytq:%.200s", hist[i]);
      }
    }
    if (!q[0] && !nh && (r = il_dyn_new(IL_K_YTQ, IL_G_YT, 0))) {
      snprintf(r->name, sizeof r->name, "Napiš, co hledat na YouTube");
      snprintf(r->detail, sizeof r->detail, "Enter hledá · výsledky se ukážou tady");
      snprintf(r->key, sizeof r->key, "ytnone");
    }
    return;
  }
  if (svc == IL_SVC_TW) {
    int channel = q[0] != 0;
    for (const char *p = q; *p; p++)
      if (!((*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') || *p == '_'))
        channel = 0;
    if (channel && (r = il_dyn_new(IL_K_TW, IL_G_TW, 2000))) {
      snprintf(r->name, sizeof r->name, "twitch.tv/%.200s", q);
      snprintf(r->detail, sizeof r->detail, "otevřít kanál v prohlížeči");
      snprintf(r->run, sizeof r->run, "https://www.twitch.tv/%.200s", q);
      snprintf(r->key, sizeof r->key, "tw:%.200s", q);
      snprintf(r->hist, sizeof r->hist, "tw:%.200s", q);
    }
    if (q[0] && (r = il_dyn_new(IL_K_TW, IL_G_TW, 1900))) {
      snprintf(r->name, sizeof r->name, "Hledat na Twitchi: %.200s", text);
      snprintf(r->detail, sizeof r->detail, "kanály, hry, videa · v prohlížeči");
      snprintf(r->run, sizeof r->run, "https://www.twitch.tv/search?term=%s", enc);
      snprintf(r->key, sizeof r->key, "twsearch");
    }
    for (int i = 0; i < il_hist_n; i++) { /* channels opened before */
      const char *k = il_hist[i].key;
      if (strncmp(k, "tw:", 3) || (q[0] && (!strstr(k + 3, q) || !strcmp(k + 3, q))))
        continue;
      if ((r = il_dyn_new(IL_K_TW, IL_G_TW,
                          1000 + il_hist_score(&il_hist[i], now, il_tag,
                                               il_hour_bucket(now))))) {
        snprintf(r->name, sizeof r->name, "%.200s", k + 3);
        snprintf(r->detail, sizeof r->detail, "twitch.tv/%.200s · sleduješ", k + 3);
        snprintf(r->run, sizeof r->run, "https://www.twitch.tv/%.200s", k + 3);
        snprintf(r->key, sizeof r->key, "%.300s", k);
        snprintf(r->hist, sizeof r->hist, "%.300s", k);
        il_fold(k + 3, r->sortname, sizeof r->sortname);
      }
    }
    if (!q[0] && (r = il_dyn_new(IL_K_TW, IL_G_TW, 10))) {
      snprintf(r->name, sizeof r->name, "Twitch");
      snprintf(r->detail, sizeof r->detail, "úvodní stránka · napiš kanál nebo co hledat");
      snprintf(r->run, sizeof r->run, "https://www.twitch.tv/");
      snprintf(r->key, sizeof r->key, "twhome");
    }
    return;
  }
  if (svc == IL_SVC_MK) {
    /* "futurama s02e02" or "futurama 2 2" -> /tv/futurama/S02E02 */
    char title[IL_QUERY_MAX * 2 + 8], slug[300], url[600] = "";
    int season = 0, episode = 0, used = 0;
    char *last;
    snprintf(title, sizeof title, "%s", q);
    last = strrchr(title, ' ');
    if (last && sscanf(last + 1, "s%de%d%n", &season, &episode, &used) == 2 &&
        !last[1 + used])
      *last = 0;
    else {
      season = episode = 0;
      if (last) {
        char *prev;
        int e = 0, s2 = 0, u1 = 0, u2 = 0;
        *last = 0;
        prev = strrchr(title, ' ');
        if (prev && sscanf(prev + 1, "%d%n", &s2, &u1) == 1 && !prev[1 + u1] &&
            sscanf(last + 1, "%d%n", &e, &u2) == 1 && !last[1 + u2]) {
          *prev = 0;
          season = s2;
          episode = e;
        } else
          *last = ' ';
      }
    }
    il_slug(title, slug, sizeof slug);
    if (slug[0]) {
      if (season > 0 && episode > 0) {
        snprintf(url, sizeof url, "https://mrkaj.me/tv/%s/S%02dE%02d", slug,
                 season, episode);
      } else {
        snprintf(url, sizeof url, "https://mrkaj.me/tv/%s", slug);
      }
      if ((r = il_dyn_new(IL_K_MK, IL_G_FILM, 2000))) {
        snprintf(r->name, sizeof r->name, "Seriál: %.200s", text);
        snprintf(r->detail, sizeof r->detail, "%.300s", url + 8);
        snprintf(r->run, sizeof r->run, "%s", url);
        snprintf(r->key, sizeof r->key, "mk:%.400s", url);
        snprintf(r->hist, sizeof r->hist, "mk:%.400s", url);
      }
    }
    if (q[0] && (r = il_dyn_new(IL_K_WEB, IL_G_WEB, 1900))) {
      snprintf(r->name, sizeof r->name, "Hledat na mrkaj.me: %.200s", text);
      snprintf(r->detail, sizeof r->detail, "filmy i seriály · přes DuckDuckGo");
      snprintf(r->run, sizeof r->run,
               "https://duckduckgo.com/?q=site%%3Amrkaj.me+%s", enc);
      snprintf(r->key, sizeof r->key, "mksearch");
    }
    for (int i = 0; i < il_hist_n; i++) { /* what you watched before */
      const char *k = il_hist[i].key, *path;
      char shown[400], f[400];
      if (strncmp(k, "mk:", 3) || !strcmp(k + 3, url))
        continue;
      path = !strncmp(k + 3, "https://mrkaj.me/tv/", 20) ? k + 23 : k + 3;
      snprintf(shown, sizeof shown, "%.300s", path);
      for (char *c = shown; *c; c++)
        if (*c == '-' || *c == '/')
          *c = ' ';
      il_fold(shown, f, sizeof f);
      if (title[0] && !strstr(f, title))
        continue;
      if ((r = il_dyn_new(IL_K_MK, IL_G_HIST,
                          1000 + il_hist_score(&il_hist[i], now, il_tag,
                                               il_hour_bucket(now))))) {
        snprintf(r->name, sizeof r->name, "%.200s", shown);
        snprintf(r->detail, sizeof r->detail, "%.300s · díval ses",
                 strncmp(k + 3, "https://", 8) ? k + 3 : k + 11);
        snprintf(r->run, sizeof r->run, "%.900s", k + 3);
        snprintf(r->key, sizeof r->key, "%.400s", k);
        snprintf(r->hist, sizeof r->hist, "%.400s", k);
      }
    }
    if (!q[0] && (r = il_dyn_new(IL_K_MK, IL_G_FILM, 10))) {
      snprintf(r->name, sizeof r->name, "mrkaj.me");
      snprintf(r->detail, sizeof r->detail, "úvodní stránka · napiš např. futurama s02e02");
      snprintf(r->run, sizeof r->run, "https://mrkaj.me/");
      snprintf(r->key, sizeof r->key, "mkhome");
    }
  }
}
static inline void il_search(int mode, const char *query_in, long long now) {
  char q[IL_QUERY_MAX * 2 + 8], query[IL_QUERY_MAX + 1];
  const char *raw = query;
  int empty, qlen, want_drive;
  /* callers may pass il_last_query itself: copy before overwriting it */
  snprintf(query, sizeof query, "%s", query_in);
  while (*raw == ' ')
    raw++;
  il_fold(raw, q, sizeof q);
  {
    size_t n = strlen(q);
    while (n && q[n - 1] == ' ')
      q[--n] = 0;
  }
  empty = !q[0];
  qlen = (int)strlen(q);
  want_drive = 0;
  il_ntop = il_ndyn = il_total = 0;
  il_note[0] = 0;
  il_last_mode = mode;
  snprintf(il_last_query, sizeof il_last_query, "%s", query);
  {
    const char *rest = raw;
    il_svc = il_service(raw, &rest);
    if (il_svc == IL_SVC_KL) { /* "k novák" = the client folders */
      mode = IL_MODE_CLIENTS;
      raw = rest;
      il_trimmed_fold(raw, q, sizeof q);
      empty = !q[0];
      qlen = (int)strlen(q);
    } else if (il_svc != IL_SVC_NONE) {
      il_search_web(il_svc, rest, now);
      goto done;
    }
  }

  /* ---- special rows: shell, calculator, timer ---- */
  if (raw[0] == '>' && mode != IL_MODE_CLIENTS) {
    const char *cmd = raw + 1;
    IlResult *r;
    while (*cmd == ' ')
      cmd++;
    if ((r = il_dyn_new(IL_K_SHELL, IL_G_SHELL, 1000))) {
      snprintf(r->name, sizeof r->name, "%s", *cmd ? cmd : "Napiš příkaz…");
      snprintf(r->detail, sizeof r->detail,
               "příkaz v shellu · Shift+Enter v terminálu");
      snprintf(r->run, sizeof r->run, "%s", cmd);
      snprintf(r->key, sizeof r->key, "sh");
      snprintf(r->hist, sizeof r->hist, "sh:%.500s", cmd);
    }
    goto done;
  }
  {
    const char *expr = raw[0] == '=' ? raw + 1 : raw;
    double v;
    if ((raw[0] == '=' || il_calc_like(raw)) && il_calc(expr, &v)) {
      IlResult *r = il_dyn_new(IL_K_CALC, IL_G_CALC, 1000);
      if (r) {
        char num[64];
        il_calc_format(v, num, sizeof num);
        snprintf(r->name, sizeof r->name, "= %s", num);
        snprintf(r->detail, sizeof r->detail, "%s · Enter zkopíruje", expr);
        snprintf(r->run, sizeof r->run, "%s", num);
        snprintf(r->key, sizeof r->key, "calc");
      }
    } else if (raw[0] == '=') {
      IlResult *r = il_dyn_new(IL_K_CALC, IL_G_CALC, 1000);
      if (r) {
        snprintf(r->name, sizeof r->name, "Kalkulačka");
        snprintf(r->detail, sizeof r->detail, "+ − * / : ^ %% ( ), desetinná čárka");
        snprintf(r->key, sizeof r->key, "calc");
      }
      goto done;
    }
  }
  if (mode == IL_MODE_ALL) {
    int m = il_timer_minutes(q);
    if (m) {
      IlResult *r = il_dyn_new(IL_K_ACT, IL_G_TIMER, 900);
      if (r) {
        snprintf(r->name, sizeof r->name, "Spustit časovač %d min", m);
        snprintf(r->detail, sizeof r->detail, "vlastní časovač");
        snprintf(r->key, sizeof r->key, "act:casovac-%d", m);
      }
    }
  }

  /* ---- programs: applications always, commands from 2 letters ---- */
  if (mode == IL_MODE_ALL || mode == IL_MODE_APPS) {
    for (int i = 0; i < il_progs.n; i++) {
      const IlItem *it = &il_progs.v[i];
      int s, h;
      if (!it->kind || (it->kind == IL_K_CMD && !empty && qlen < 2))
        continue;
      h = il_hscore(it->key, now);
      if (empty) { /* suggestions: what you use here and now */
        if ((mode == IL_MODE_ALL || it->kind == IL_K_CMD) && !h)
          continue;
        il_offer(h + (it->kind == IL_K_APP ? 10 : 0), it, -1);
        continue;
      }
      s = il_match(q, it->fold, it->extra, 1);
      if (s < 0)
        continue;
      il_offer(s + h + (it->kind == IL_K_APP ? 25 : -15), it, -1);
    }
  }
  /* ---- open windows ---- */
  if (mode == IL_MODE_ALL || mode == IL_MODE_WINS) {
    for (int i = 0; i < il_wins.n; i++) {
      const IlItem *it = &il_wins.v[i];
      int s;
      if (empty) {
        /* all windows: this tag first */
        il_offer(mode == IL_MODE_WINS ? 50 + (it->depth == il_tag ? 20 : 0)
                                      : 5 + (it->depth == il_tag ? 3 : 0),
                 it, -1);
        continue;
      }
      s = il_match(q, it->fold, it->extra, 1);
      if (s >= 0)
        il_offer(s + (mode == IL_MODE_WINS ? 20 : 5), it, -1);
    }
  }
  /* ---- island actions ---- */
  if (mode == IL_MODE_ALL && !empty) {
    for (int i = 0; i < IL_NACTIONS; i++) {
      const IlAction *a = &il_actions[i];
      char fold[256], key[64];
      int s;
      if (!(a->where & IL_PLATFORM))
        continue;
      il_fold(a->name, fold, sizeof fold);
      s = il_match(q, fold, a->words, 1);
      if (s < 0)
        continue;
      snprintf(key, sizeof key, "act:%s", a->id);
      {
        IlResult *r = il_dyn_new(IL_K_ACT, a->glyph, s + 10 + il_hscore(key, now));
        if (r) {
          snprintf(r->name, sizeof r->name, "%s", a->name);
          snprintf(r->detail, sizeof r->detail, "ostrůvek");
          snprintf(r->key, sizeof r->key, "%s", key);
          snprintf(r->hist, sizeof r->hist, "%s", key);
          il_fold(a->name, r->sortname, sizeof r->sortname);
        }
      }
    }
  }
  /* ---- client folders: every word must be in the path (no fuzzy) ---- */
  if (mode == IL_MODE_CLIENTS || (mode == IL_MODE_ALL && qlen >= 3)) {
    if (!il_clients_root[0]) {
      if (mode == IL_MODE_CLIENTS)
        snprintf(il_note, sizeof il_note,
                 "Klientské složky nejsou nastavené ([launcher] clients)");
    } else if (!il_dirs.n && il_dirs_pid > 0)
      snprintf(il_note, sizeof il_note, "Načítám klientské složky…");
    for (int i = 0; i < il_dirs.n; i++) {
      const IlItem *it = &il_dirs.v[i];
      int s, h = il_hscore(it->key, now);
      if (empty) {
        if (mode != IL_MODE_CLIENTS)
          continue;
        il_offer(100 - 8 * it->depth + (it->current ? 30 : 0) + h, it, -1);
        continue;
      }
      s = il_match(q, it->extra, NULL, 0);
      if (s < 0)
        continue;
      {
        int in_name = il_match(q, it->fold, NULL, 0) >= 0;
        int starts = !strncmp(it->fold, q, strcspn(q, " "));
        s = 150 + (in_name ? 60 : 0) + (starts ? 40 : 0) - 8 * it->depth +
            (it->current ? 30 : 0) + h;
      }
      il_offer(mode == IL_MODE_ALL ? s - 120 : s, it, -1);
    }
    want_drive = mode == IL_MODE_CLIENTS && il_search_script[0];
  }
  /* ---- recent files ---- */
  if (mode == IL_MODE_FILES || (mode == IL_MODE_ALL && qlen >= 3)) {
    for (int i = 0; i < il_files.n; i++) {
      const IlItem *it = &il_files.v[i];
      int s;
      if (empty) {
        if (mode == IL_MODE_FILES)
          il_offer(300 - i, it, -1); /* newest first */
        continue;
      }
      s = il_match(q, it->fold, it->extra, 1);
      if (s >= 0)
        il_offer(s + il_hscore(it->key, now) - (mode == IL_MODE_ALL ? 10 : 0) -
                     i / 10,
                 it, -1);
    }
  }
done:
  /* ---- materialise the visible rows ---- */
  il_nres = 0;
  for (int i = 0; i < il_ntop; i++) {
    IlResult *r = &il_res[il_nres++];
    if (il_top[i].dyn >= 0) {
      *r = il_dyn[il_top[i].dyn];
      continue;
    }
    {
      const IlItem *it = il_top[i].it;
      memset(r, 0, sizeof *r);
      r->kind = it->kind;
      r->terminal = it->terminal;
      r->score = il_top[i].score;
      snprintf(r->name, sizeof r->name, "%s", it->name);
      snprintf(r->detail, sizeof r->detail, "%s", it->detail ? it->detail : "");
      snprintf(r->run, sizeof r->run, "%s", it->run ? it->run : "");
      snprintf(r->key, sizeof r->key, "%s", it->key);
      snprintf(r->hist, sizeof r->hist, "%s",
               it->kind == IL_K_WIN || it->kind == IL_K_VIDEO ? "" : it->key);
      snprintf(r->glyph, sizeof r->glyph, "%s",
               it->kind == IL_K_VIDEO  ? IL_G_YT
               : it->kind == IL_K_APP  ? IL_G_APP
               : it->kind == IL_K_CMD  ? IL_G_CMD
               : it->kind == IL_K_WIN  ? IL_G_WIN
               : it->kind == IL_K_DIR  ? IL_G_DIR
                                       : IL_G_FILE);
      if (it->kind == IL_K_APP) {
        const IlItem *w = il_app_window(it);
        if (w) { /* Enter switches to it, Shift+Enter starts another one */
          snprintf(r->key, sizeof r->key, "%s", w->key);
          snprintf(r->detail, sizeof r->detail, "běží · %.200s",
                   w->detail ? w->detail : "");
        }
      }
    }
  }
  if (want_drive) {
    /* Google Drive keeps its place on the first screen (8 rows) */
    int at = il_nres < 7 ? il_nres : 7;
    if (il_nres == IL_MAX_RESULTS)
      il_nres--;
    memmove(&il_res[at + 1], &il_res[at],
            (size_t)(il_nres - at) * sizeof il_res[0]);
    il_nres++;
    memset(&il_res[at], 0, sizeof il_res[at]);
    il_res[at].kind = IL_K_DRIVE;
    snprintf(il_res[at].glyph, sizeof il_res[at].glyph, "%s", IL_G_CLOUD);
    snprintf(il_res[at].name, sizeof il_res[at].name, "Hledat na Disku Google…");
    snprintf(il_res[at].detail, sizeof il_res[at].detail,
             "původní okno vyhledávače");
    snprintf(il_res[at].run, sizeof il_res[at].run, "%s", raw);
    snprintf(il_res[at].key, sizeof il_res[at].key, "drive");
  }
}
/* "A|..." lines for the UI. send(line) must add nothing. */
static inline void il_send(int seq, void (*send)(void *ctx, const char *line),
                           void *ctx) {
  char line[2048], name[400], detail[400], key[600], note[200];
  il_wire(note, sizeof note, il_note);
  snprintf(line, sizeof line, "A|BEGIN|%d|%d|%s|%d\n", seq, il_total, note, il_svc);
  send(ctx, line);
  for (int i = 0; i < il_nres; i++) {
    il_wire(name, sizeof name, il_res[i].name);
    il_wire(detail, sizeof detail, il_res[i].detail);
    il_wire(key, sizeof key, il_res[i].key);
    snprintf(line, sizeof line, "A|R|%c|%s|%.300s|%.360s|%.360s\n",
             il_res[i].kind, il_res[i].glyph, key, name, detail);
    send(ctx, line);
  }
  snprintf(line, sizeof line, "A|END|%d\n", seq);
  send(ctx, line);
}

/* ---- running things ----------------------------------------------------------- */
/* Fully detached: double fork, own session, no inherited descriptors, cwd
 * $HOME. Returns 0 when the program could not be started. */
static inline int il_spawn(char *const argv[]) {
  pid_t pid;
  int status = 0, pfd[2];
  if (!argv || !argv[0] || pipe(pfd) < 0)
    return 0;
  pid = fork();
  if (pid < 0) {
    close(pfd[0]);
    close(pfd[1]);
    return 0;
  }
  if (pid == 0) {
    pid_t grand;
    const char *home = getenv("HOME");
    int null = open("/dev/null", O_RDWR);
    setsid();
    grand = fork();
    if (grand != 0)
      _exit(grand < 0 ? 1 : 0);
    signal(SIGPIPE, SIG_DFL);
    signal(SIGCHLD, SIG_DFL);
    signal(SIGINT, SIG_DFL);
    signal(SIGTERM, SIG_DFL);
    if (null >= 0) {
      dup2(null, 0);
      dup2(null, 1);
      dup2(null, 2);
    }
    for (int fd = 3; fd < 1024; fd++)
      if (fd != pfd[1])
        close(fd);
    fcntl(pfd[1], F_SETFD, FD_CLOEXEC);
    if (home && *home && chdir(home) != 0) {
    }
    for (int i = 0; i < il_env_n; i++) {
      char *eq = strchr(il_env_extra[i], '=');
      if (eq) {
        *eq = 0;
        setenv(il_env_extra[i], eq + 1, 1);
      }
    }
    execvp(argv[0], argv);
    {
      char failed = 1;
      if (write(pfd[1], &failed, 1) < 0) {
      }
    }
    _exit(127);
  }
  close(pfd[1]);
  waitpid(pid, &status, 0);
  {
    char failed = 0;
    /* exec succeeded = the CLOEXEC pipe closed without a byte */
    ssize_t n = read(pfd[0], &failed, 1);
    close(pfd[0]);
    return !(n == 1 && failed);
  }
}
/* Terminal wrapper. hold = keep it open after the command ends. */
static inline int il_spawn_terminal(char *const argv[], int hold) {
  char *v[80];
  int n = 0;
  v[n++] = il_terminal;
  v[n++] = "-e";
  if (hold) { /* sh -c '"$@"; ...' sh argv...: no quoting problems */
    v[n++] = "sh";
    v[n++] = "-c";
    v[n++] = "\"$@\"; printf '\\n[hotovo – Enter zavře]'; read -r _";
    v[n++] = "sh";
  }
  for (int i = 0; argv[i] && n < 78; i++)
    v[n++] = argv[i];
  v[n] = NULL;
  return il_spawn(v);
}
/* Text to the clipboard through xclip (or xsel), fully detached. */
static inline int il_clipboard(const char *text) {
  int pfd[2], status = 0;
  pid_t pid;
  if (pipe(pfd) < 0)
    return 0;
  pid = fork();
  if (pid < 0) {
    close(pfd[0]);
    close(pfd[1]);
    return 0;
  }
  if (pid == 0) {
    int null = open("/dev/null", O_WRONLY);
    setsid();
    if (fork() != 0)
      _exit(0);
    signal(SIGPIPE, SIG_DFL);
    dup2(pfd[0], 0);
    if (null >= 0) {
      dup2(null, 1);
      dup2(null, 2);
    }
    for (int fd = 3; fd < 1024; fd++)
      close(fd);
    execlp("xclip", "xclip", "-selection", "clipboard", (char *)NULL);
    execlp("xsel", "xsel", "--clipboard", "--input", (char *)NULL);
    _exit(127);
  }
  close(pfd[0]);
  waitpid(pid, &status, 0);
  {
    int ok = write(pfd[1], text, strlen(text)) == (ssize_t)strlen(text);
    close(pfd[1]);
    return ok;
  }
}
/* Runs result idx of the current results. Returns NULL on success or a
 * Czech message for a notice. Some kinds want a notice either way. */
static inline const char *il_run(int idx, int alt, long long now,
                                 char *msg, size_t cap) {
  IlResult *r;
  char buf[4096], *argv[64];
  int ok = 0;
  msg[0] = 0;
  if (idx < 0 || idx >= il_nres)
    return "Výsledek už neplatí";
  r = &il_res[idx];
  switch (r->kind) {
  case IL_K_APP: {
    int argc = il_exec_split(r->run, r->name, "", buf, sizeof buf, argv, 63);
    if (!argc)
      return "Aplikace nemá platný Exec";
    ok = r->terminal ? il_spawn_terminal(argv, 0) : il_spawn(argv);
    break;
  }
  case IL_K_CMD: {
    char *v[2] = {r->run, NULL};
    ok = alt ? il_spawn_terminal(v, 1) : il_spawn(v);
    break;
  }
  case IL_K_SHELL: {
    char *v[4] = {"sh", "-c", r->run, NULL};
    if (!r->run[0])
      return "Napiš příkaz za >";
    ok = alt ? il_spawn_terminal(v, 1) : il_spawn(v);
    break;
  }
  case IL_K_DIR: {
    if (alt || !il_search_script[0] || access(il_search_script, R_OK) != 0) {
      char *v[3] = {"xdg-open", r->run, NULL};
      ok = il_spawn(v);
    } else {
      char *v[5] = {"python3", il_search_script, "--open", r->run, NULL};
      ok = il_spawn(v);
    }
    break;
  }
  case IL_K_FILE: {
    char dir[1024];
    char *v[3] = {"xdg-open", r->run, NULL};
    if (alt) {
      snprintf(dir, sizeof dir, "%s", r->run);
      if (strrchr(dir, '/') && strrchr(dir, '/') != dir)
        *strrchr(dir, '/') = 0;
      v[1] = dir;
    }
    ok = il_spawn(v);
    break;
  }
  case IL_K_CALC:
    if (!r->run[0])
      return NULL;
    if (!il_clipboard(r->run))
      return "Schránku nelze použít (chybí xclip?)";
    snprintf(msg, cap, "Zkopírováno: %.150s", r->run);
    return msg;
  case IL_K_DRIVE: {
    char *v[6] = {"python3", il_search_script, "--drive", NULL, NULL, NULL};
    if (r->run[0]) {
      v[3] = "--query";
      v[4] = r->run;
    }
    ok = il_spawn(v);
    break;
  }
  case IL_K_VIDEO: {
    /* Enter = new tab in the browser, Shift+Enter = mpv(-history) */
    char *v[3] = {(char *)il_player_cmd(), r->run, NULL};
    ok = alt ? il_spawn(v) : il_open_url(r->run);
    break;
  }
  case IL_K_TW:
  case IL_K_MK:
  case IL_K_WEB: {
    if (!r->run[0])
      return NULL;
    ok = il_open_url(r->run);
    break;
  }
  case IL_K_YTQ:
    return NULL; /* the UI sends C|L|YT|<text> itself */
  case IL_K_ACT:
    if (!strcmp(r->key, "act:uspat")) {
      char *v[3] = {"systemctl", "suspend", NULL};
      ok = il_spawn(v);
    } else if (!strcmp(r->key, "act:restart")) {
      char *v[3] = {"systemctl", "reboot", NULL};
      ok = il_spawn(v);
    } else if (!strcmp(r->key, "act:vypnout")) {
      char *v[3] = {"systemctl", "poweroff", NULL};
      ok = il_spawn(v);
    } else
      return NULL; /* the UI runs island actions itself */
    break;
  default:
    return NULL;
  }
  if (!ok) {
    snprintf(msg, cap, "Nelze spustit: %.120s", r->name);
    return msg;
  }
  if (r->hist[0])
    il_hist_record(r->hist, now, il_tag);
  return NULL;
}
static inline void il_hit(int idx, long long now) {
  if (idx >= 0 && idx < il_nres && il_res[idx].hist[0])
    il_hist_record(il_res[idx].hist, now, il_tag);
}
/* Re-run the last query (e.g. the client index just finished). */
static inline int il_active(void) { return il_seq >= 0; }

#endif /* IL_UI_ONLY */
#endif /* ISLAND_LAUNCHER_H */
