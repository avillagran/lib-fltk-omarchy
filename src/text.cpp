#include "fltk-omarchy/text.h"

#include "fltk-omarchy/theme.h"

#include <FL/Fl.H>
#include <FL/Fl_Graphics_Driver.H>
#include <FL/fl_draw.H>
#include <FL/fl_utf8.h>

#include <cmath>
#include <cstdint>
#include <list>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#if defined(FO_HAVE_FONTCONFIG)
#include <fontconfig/fontconfig.h>
#endif

#if defined(FO_HAVE_PANGOCAIRO) && defined(FO_HAVE_CAIRO) && FLTK_USE_CAIRO
#include <FL/platform.H>
#ifdef None
#undef None
#endif
#include <cairo.h>
#include <pango/pangocairo.h>
#define FO_TEXT_CAIRO 1
#if FLTK_USE_WAYLAND
struct wl_display;
FL_EXPORT struct wl_display *fl_wl_display();
FL_EXPORT cairo_t *fl_wl_gc();
#endif
#endif

namespace fo {
namespace text {

#if defined(FO_HAVE_FONTCONFIG)
static std::string fc_family(const char *pattern) {
  std::string out;
  FcPattern *p = FcNameParse(reinterpret_cast<const FcChar8 *>(pattern));
  if (!p)
    return out;
  FcConfigSubstitute(nullptr, p, FcMatchPattern);
  FcDefaultSubstitute(p);
  FcResult r = FcResultNoMatch;
  if (FcPattern *m = FcFontMatch(nullptr, p, &r)) {
    FcChar8 *fam = nullptr;
    if (FcPatternGetString(m, FC_FAMILY, 0, &fam) == FcResultMatch && fam)
      out = reinterpret_cast<const char *>(fam);
    FcPatternDestroy(m);
  }
  FcPatternDestroy(p);
  return out;
}
#endif

std::string ui_family(bool &nerd) {
  nerd = false;
#if defined(FO_HAVE_FONTCONFIG)
  if (!FcInit())
    return "monospace";
  std::string mono = fc_family("monospace");
  if (mono.find("Nerd") != std::string::npos) {
    nerd = true;
    return mono;
  }
  for (const char *candidate : {"JetBrainsMono Nerd Font", "FiraCode Nerd Font"}) {
    std::string f = fc_family(candidate);
    if (f.find("Nerd") != std::string::npos) {
      nerd = true;
      return f;
    }
  }
#endif
  return "monospace";
}

namespace {
uint64_t g_font_gen = 1;
} // namespace

void apply_fonts(const std::string &family) {
  // Fl::set_font keeps the pointer: keep the strings alive for good.
  static std::string names[12];
  const char *suffix[12] = {"", " Bold", " Italic", " Bold Italic", "", " Bold", " Italic",
                            " Bold Italic", " Medium", " SemiBold", " Medium Italic", " SemiBold Italic"};
  const Fl_Font faces[12] = {FL_HELVETICA, FL_HELVETICA_BOLD, FL_HELVETICA_ITALIC, FL_HELVETICA_BOLD_ITALIC,
                             FL_COURIER, FL_COURIER_BOLD, FL_COURIER_ITALIC, FL_COURIER_BOLD_ITALIC,
                             FL_TIMES, FL_TIMES_BOLD, FL_TIMES_ITALIC, FL_TIMES_BOLD_ITALIC};
  bool changed = false;
  for (int i = 0; i < 12; ++i) {
    std::string n = family + suffix[i];
    if (names[i] == n)
      continue;
    names[i] = n;
    Fl::set_font(faces[i], names[i].c_str());
    changed = true;
  }
  if (changed)
    ++g_font_gen;
  FL_NORMAL_SIZE = size::BODY;
}

Measure fltk_measure(Fl_Font font, int sz) {
  return [font, sz](const char *t, int n) {
    fl_font(font, sz);
    return fl_width(t, n);
  };
}

std::vector<int> utf8_offsets(const std::string &s) {
  std::vector<int> o;
  o.reserve(s.size() + 1);
  for (size_t i = 0; i < s.size(); ++i)
    if ((static_cast<unsigned char>(s[i]) & 0xC0) != 0x80)
      o.push_back(int(i));
  o.push_back(int(s.size()));
  return o;
}

static const char kEllipsis[] = "\xE2\x80\xA6"; // …

std::string elide_end(const std::string &s, double max_w, const Measure &m) {
  if (m(s.c_str(), int(s.size())) <= max_w)
    return s;
  std::vector<int> o = utf8_offsets(s);
  int chars = int(o.size()) - 1;
  double ew = m(kEllipsis, 3);
  // Largest prefix whose width plus the ellipsis fits.
  int lo = 0, hi = chars;
  while (lo < hi) {
    int mid = (lo + hi + 1) / 2;
    if (m(s.c_str(), o[size_t(mid)]) + ew <= max_w)
      lo = mid;
    else
      hi = mid - 1;
  }
  std::string head = s.substr(0, size_t(o[size_t(lo)]));
  while (!head.empty() && head.back() == ' ')
    head.pop_back();
  return head + kEllipsis;
}

std::string elide_middle(const std::string &s, double max_w, const Measure &m) {
  if (m(s.c_str(), int(s.size())) <= max_w)
    return s;
  std::vector<int> o = utf8_offsets(s);
  int chars = int(o.size()) - 1;
  // Keep a short extension (".jpg", ".tar.gz" counts its last part) whole.
  int ext = 0;
  size_t dot = s.rfind('.');
  if (dot != std::string::npos && dot > 0 && s.size() - dot <= 6) {
    for (size_t i = 0; i + 1 < o.size(); ++i)
      if (size_t(o[i]) >= dot)
        ++ext;
  }
  double ew = m(kEllipsis, 3);
  auto fits = [&](int head, int tail) {
    std::string t = s.substr(0, size_t(o[size_t(head)])) + kEllipsis +
                    s.substr(size_t(o[size_t(chars - tail)]));
    return m(t.c_str(), int(t.size())) <= max_w;
  };
  (void)ew;
  // Total kept characters k: tail gets the extension plus ~1/3 of the rest.
  auto split = [&](int k, int &head, int &tail) {
    int rest = k - ext;
    if (rest < 0) {
      tail = k;
      head = 0;
      return;
    }
    tail = ext + rest / 3;
    head = k - tail;
  };
  int lo = 0, hi = chars - 1, best = -1;
  while (lo <= hi) {
    int mid = (lo + hi) / 2, h, t;
    split(mid, h, t);
    if (fits(h, t)) {
      best = mid;
      lo = mid + 1;
    } else {
      hi = mid - 1;
    }
  }
  if (best < 0)
    return elide_end(s, max_w, m);
  int h, t;
  split(best, h, t);
  if (h == 0)
    return elide_end(s, max_w, m);
  return s.substr(0, size_t(o[size_t(h)])) + kEllipsis + s.substr(size_t(o[size_t(chars - t)]));
}

namespace {
// Wraps one paragraph (no '\n') into `lines`, up to `max_lines` in total.
void wrap_paragraph(const std::string &s, double max_w, const Measure &m, int max_lines,
                    std::vector<std::string> &lines) {
  std::string rest = s;
  while (!rest.empty() && int(lines.size()) < max_lines) {
    if (int(lines.size()) == max_lines - 1 || m(rest.c_str(), int(rest.size())) <= max_w) {
      lines.push_back(elide_end(rest, max_w, m));
      break;
    }
    std::vector<int> o = utf8_offsets(rest);
    int chars = int(o.size()) - 1;
    int lo = 1, hi = chars;
    while (lo < hi) {
      int mid = (lo + hi + 1) / 2;
      if (m(rest.c_str(), o[size_t(mid)]) <= max_w)
        lo = mid;
      else
        hi = mid - 1;
    }
    int cut = o[size_t(lo)];
    // Prefer breaking after a space or punctuation in the last 60 %.
    bool at_space = size_t(cut) < rest.size() && rest[size_t(cut)] == ' ';
    for (int i = lo; !at_space && i > lo * 2 / 5; --i) {
      char c = rest[size_t(o[size_t(i)] - 1)];
      if (c == ' ' || c == '-' || c == '_' || c == '.') {
        cut = o[size_t(i)];
        break;
      }
    }
    std::string line = rest.substr(0, size_t(cut));
    while (!line.empty() && line.back() == ' ')
      line.pop_back();
    lines.push_back(line);
    rest = rest.substr(size_t(cut));
    while (!rest.empty() && rest[0] == ' ')
      rest.erase(0, 1);
  }
}
} // namespace

std::vector<std::string> wrap(const std::string &s, double max_w, const Measure &m, int max_lines) {
  std::vector<std::string> lines;
  size_t start = 0;
  while (start <= s.size() && int(lines.size()) < max_lines) {
    size_t nl = s.find('\n', start);
    std::string para = s.substr(start, nl == std::string::npos ? std::string::npos : nl - start);
    if (!para.empty() && para.back() == '\r')
      para.pop_back();
    if (para.empty())
      lines.emplace_back(); // a blank line between paragraphs
    else
      wrap_paragraph(para, max_w, m, max_lines, lines);
    if (nl == std::string::npos) {
      start = std::string::npos;
      break;
    }
    start = nl + 1;
  }
  // More text than lines: mark the cut on the last line.
  if (!lines.empty() && start < s.size()) {
    std::string &last = lines.back();
    std::string marked = last + kEllipsis;
    // elide_end only shortens text that does not fit, and then ends it in "…".
    last = m(marked.c_str(), int(marked.size())) <= max_w ? marked : elide_end(marked, max_w, m);
  }
  while (!lines.empty() && lines.back().empty())
    lines.pop_back();
  return lines;
}

std::string upper(const std::string &s) {
  std::string out;
  out.reserve(s.size());
  const char *p = s.c_str(), *end = p + s.size();
  while (p < end) {
    int len = 0;
    unsigned cp = fl_utf8decode(p, end, &len);
    if (len <= 0)
      len = 1;
    char buf[8];
    int n = fl_utf8encode(unsigned(fl_toupper(cp)), buf);
    out.append(buf, size_t(n));
    p += len;
  }
  return out;
}

#ifdef FO_TEXT_CAIRO
namespace {

// The context a window is being drawn with. Only valid inside draw(): the
// window it belongs to may be gone afterwards. Another surface (a drag
// image) has its own driver, and goes through fl_draw().
cairo_t *text_cr() {
  if (!fl_graphics_driver || fl_graphics_driver != &Fl_Graphics_Driver::default_driver())
    return nullptr;
#if FLTK_USE_WAYLAND
  if (fl_wl_display())
    return fl_wl_gc();
#endif
#if FLTK_USE_X11
  if (fl_x11_display())
    return fl_cairo_gc();
#endif
  return nullptr;
}

struct FontMetrics {
  PangoFontDescription *desc = nullptr;
  int height = 0;
  int descent = 0;
  double rise = 0; // baseline to the top of the line, not rounded
  ~FontMetrics() {
    if (desc)
      pango_font_description_free(desc);
  }
  FontMetrics() = default;
  FontMetrics(const FontMetrics &) = delete;
  FontMetrics &operator=(const FontMetrics &) = delete;
  FontMetrics(FontMetrics &&o) noexcept : desc(o.desc), height(o.height), descent(o.descent), rise(o.rise) { o.desc = nullptr; }
  FontMetrics &operator=(FontMetrics &&o) noexcept {
    if (this != &o) {
      if (desc)
        pango_font_description_free(desc);
      desc = o.desc;
      height = o.height;
      descent = o.descent;
      rise = o.rise;
      o.desc = nullptr;
    }
    return *this;
  }
};

struct GlyphRun {
  cairo_scaled_font_t *sf = nullptr;
  std::vector<cairo_glyph_t> glyphs;
  ~GlyphRun() {
    if (sf)
      cairo_scaled_font_destroy(sf);
  }
  GlyphRun() = default;
  GlyphRun(const GlyphRun &) = delete;
  GlyphRun &operator=(const GlyphRun &) = delete;
  GlyphRun(GlyphRun &&o) noexcept : sf(o.sf), glyphs(std::move(o.glyphs)) { o.sf = nullptr; }
  GlyphRun &operator=(GlyphRun &&o) noexcept {
    if (this != &o) {
      if (sf)
        cairo_scaled_font_destroy(sf);
      sf = o.sf;
      glyphs = std::move(o.glyphs);
      o.sf = nullptr;
    }
    return *this;
  }
};

struct ShapeKey {
  Fl_Font font;
  int sz;
  std::string text;
  bool operator==(const ShapeKey &o) const { return font == o.font && sz == o.sz && text == o.text; }
};

struct ShapeKeyHash {
  size_t operator()(const ShapeKey &k) const {
    size_t h = std::hash<std::string>{}(k.text);
    h ^= size_t(k.font) * 2654435761u + 0x9e3779b9u + (h << 6) + (h >> 2);
    h ^= size_t(k.sz) * 2246822519u + 0x9e3779b9u + (h << 6) + (h >> 2);
    return h;
  }
};

struct ShapedText {
  ShapeKey key;
  double width = 0;
  double baseline = 0;
  std::vector<GlyphRun> runs;
  bool fallback = false;
};

struct ElideKey {
  Fl_Font font;
  int sz;
  int elide;
  int max_w;
  std::string text;
  bool operator==(const ElideKey &o) const {
    return font == o.font && sz == o.sz && elide == o.elide && max_w == o.max_w && text == o.text;
  }
};

struct ElideKeyHash {
  size_t operator()(const ElideKey &k) const {
    size_t h = std::hash<std::string>{}(k.text);
    h ^= (size_t(k.font) << 16) ^ (size_t(k.sz) << 8) ^ size_t(k.elide) ^ (size_t(k.max_w) * 2654435761u);
    return h;
  }
};

// Shaping text (Pango and HarfBuzz) costs far more than painting its
// glyphs, and a list draws the same strings frame after frame. This keeps
// the glyphs of the last strings drawn, by font, size and text, unscaled
// (cairo scales them as it paints); it is emptied when the fonts change.
// Drawing from it gives the pixels fl_draw() gives; what it can't hold
// (unknown glyphs, tabs, several lines) goes through fl_draw().
struct TextCache {
  static constexpr size_t kShapeLimit = 512;
  static constexpr size_t kElideLimit = 256;

  uint64_t gen = 0;
  PangoLayout *layout = nullptr;
  std::unordered_map<uint64_t, FontMetrics> fonts;

  std::list<ShapedText> shapes;
  std::unordered_map<ShapeKey, std::list<ShapedText>::iterator, ShapeKeyHash> shape_map;

  std::list<std::pair<ElideKey, std::string>> elides;
  std::unordered_map<ElideKey, std::list<std::pair<ElideKey, std::string>>::iterator, ElideKeyHash> elide_map;

  ~TextCache() { clear(); }

  void clear() {
    shapes.clear();
    shape_map.clear();
    elides.clear();
    elide_map.clear();
    fonts.clear();
    if (layout) {
      g_object_unref(layout);
      layout = nullptr;
    }
  }

  bool sync() {
    if (gen != g_font_gen || !layout) {
      clear();
      gen = g_font_gen;
      // Like FLTK's: a context that knows nothing of the scale, or hinting
      // and advances would differ from fl_draw() on HiDPI screens.
      PangoContext *ctx = pango_font_map_create_context(pango_cairo_font_map_get_default());
      if (!ctx)
        return false;
      layout = pango_layout_new(ctx);
      g_object_unref(ctx);
      if (!layout)
        return false;
    }
    return true;
  }

  const FontMetrics *metrics(Fl_Font font, int sz) {
    uint64_t fk = (uint64_t(uint32_t(font)) << 32) | uint32_t(sz);
    auto it = fonts.find(fk);
    if (it != fonts.end())
      return &it->second;
    fl_font(font, sz);
    PangoFontDescription *pfd = fl_graphics_driver ? fl_graphics_driver->pango_font_description() : nullptr;
    if (!pfd)
      return nullptr;
    FontMetrics fm;
    fm.desc = pango_font_description_copy(pfd);
    fm.height = fl_height();
    fm.descent = fl_descent();
    // The line height and descent as Fl_Cairo_Font_Descriptor reads them.
    PangoFontset *set = pango_font_map_load_fontset(pango_cairo_font_map_get_default(),
                                                    pango_layout_get_context(layout), fm.desc,
                                                    pango_language_get_default());
    if (!set)
      return nullptr;
    PangoFontMetrics *pm = pango_fontset_get_metrics(set);
#if PANGO_VERSION_CHECK(1, 50, 6)
    int line_height = pango_font_metrics_get_height(pm);
#else
    int line_height = int((pango_font_metrics_get_ascent(pm) + pango_font_metrics_get_descent(pm)) * 1.025 + 0.5);
#endif
    fm.rise = double(line_height - pango_font_metrics_get_descent(pm)) / double(PANGO_SCALE);
    pango_font_metrics_unref(pm);
    g_object_unref(set);
    auto res = fonts.emplace(fk, std::move(fm));
    return &res.first->second;
  }

  const ShapedText *shape(Fl_Font font, int sz, const std::string &s, const FontMetrics &fm) {
    ShapeKey key{font, sz, s};
    auto it = shape_map.find(key);
    if (it != shape_map.end()) {
      shapes.splice(shapes.begin(), shapes, it->second);
      return &(*it->second);
    }
    ShapedText st;
    st.key = key;
    // FLTK reads bytes that are not UTF-8 as CP1252; leave those names to it.
    if (!g_utf8_validate(s.data(), gssize(s.size()), nullptr)) {
      fl_font(font, sz);
      st.width = fl_width(s.c_str(), int(s.size()));
      st.fallback = true;
      return store(std::move(st));
    }
    pango_layout_set_font_description(layout, fm.desc);
    pango_layout_set_text(layout, s.data(), int(s.size()));
    PangoRectangle logical{};
    pango_layout_get_extents(layout, nullptr, &logical);
    st.width = double(logical.width) / double(PANGO_SCALE);
    st.baseline = double(pango_layout_get_baseline(layout)) / double(PANGO_SCALE);

    PangoLayoutLine *line = pango_layout_get_line_readonly(layout, 0);
    if (!line || pango_layout_get_line_count(layout) != 1 || s.find('\n') != std::string::npos ||
        s.find('\t') != std::string::npos) {
      st.fallback = true;
    } else {
      double gx = 0.0;
      for (GSList *node = line->runs; node; node = node->next) {
        auto *gi = static_cast<PangoGlyphItem *>(node->data);
        PangoFont *pf = gi && gi->item ? gi->item->analysis.font : nullptr;
        if (!pf || !PANGO_IS_CAIRO_FONT(pf)) {
          st.fallback = true;
          break;
        }
        cairo_scaled_font_t *sf = pango_cairo_font_get_scaled_font(PANGO_CAIRO_FONT(pf));
        if (!sf) {
          st.fallback = true;
          break;
        }
        double lift = 0; // runs in another script sit on a shifted baseline
#if PANGO_VERSION_CHECK(1, 50, 0)
        if (gi->start_x_offset || gi->end_x_offset) {
          st.fallback = true;
          break;
        }
        lift = double(gi->y_offset) / double(PANGO_SCALE);
#endif
        GlyphRun run;
        run.sf = cairo_scaled_font_reference(sf);
        const int ng = gi->glyphs->num_glyphs;
        run.glyphs.reserve(size_t(ng));
        for (int k = 0; k < ng; ++k) {
          const PangoGlyphInfo &g = gi->glyphs->glyphs[k];
          if (g.glyph == PANGO_GLYPH_EMPTY) {
            gx += double(g.geometry.width) / double(PANGO_SCALE);
            continue;
          }
          if (g.glyph & PANGO_GLYPH_UNKNOWN_FLAG) {
            st.fallback = true;
            break;
          }
          cairo_glyph_t cg;
          cg.index = g.glyph;
          cg.x = gx + double(g.geometry.x_offset) / double(PANGO_SCALE);
          cg.y = double(g.geometry.y_offset) / double(PANGO_SCALE) - lift;
          run.glyphs.push_back(cg);
          gx += double(g.geometry.width) / double(PANGO_SCALE);
        }
        if (st.fallback)
          break;
        if (!run.glyphs.empty())
          st.runs.push_back(std::move(run));
      }
      if (st.fallback)
        st.runs.clear();
    }

    return store(std::move(st));
  }

  const ShapedText *store(ShapedText st) {
    shapes.push_front(std::move(st));
    shape_map[shapes.front().key] = shapes.begin();
    while (shapes.size() > kShapeLimit) {
      shape_map.erase(shapes.back().key);
      shapes.pop_back();
    }
    return &shapes.front();
  }

  const std::string *find_elided(const ElideKey &ek) {
    auto it = elide_map.find(ek);
    if (it == elide_map.end())
      return nullptr;
    elides.splice(elides.begin(), elides, it->second);
    return &it->second->second;
  }

  void put_elided(ElideKey ek, std::string val) {
    elides.emplace_front(std::move(ek), std::move(val));
    elide_map[elides.front().first] = elides.begin();
    while (elides.size() > kElideLimit) {
      elide_map.erase(elides.back().first);
      elides.pop_back();
    }
  }
};

TextCache &text_cache() {
  // Never destroyed: Pango and cairo may be gone by the time statics are.
  static TextCache *c = new TextCache;
  return *c;
}

} // namespace
#endif

double width(const std::string &s, Fl_Font font, int sz) {
  if (s.empty())
    return 0.0;
#ifdef FO_TEXT_CAIRO
  TextCache &tc = text_cache();
  if (tc.sync())
    if (const FontMetrics *fm = tc.metrics(font, sz))
      return tc.shape(font, sz, s, *fm)->width;
#endif
  fl_font(font, sz);
  return fl_width(s.c_str(), int(s.size()));
}

void draw(const std::string &s, int x, int y, int w, int h, Rgb color, Fl_Font font, int sz, Fl_Align align,
          Elide elide) {
  if (w <= 0 || s.empty())
    return;
#ifdef FO_TEXT_CAIRO
  if (cairo_t *cr = text_cr()) {
    TextCache &tc = text_cache();
    if (tc.sync()) {
      if (const FontMetrics *fm = tc.metrics(font, sz)) {
        const ShapedText *st = nullptr;
        const std::string *draw_str = &s;
        std::string elided_storage;
        st = tc.shape(font, sz, s, *fm);
        if (elide != Elide::None && st->width > double(w)) {
          ElideKey ek{font, sz, int(elide), w, s};
          if (const std::string *cached = tc.find_elided(ek)) {
            draw_str = cached;
          } else {
            fl_font(font, sz);
            Measure m = [](const char *p, int n) { return fl_width(p, n); };
            elided_storage = elide == Elide::End ? elide_end(s, w, m) : elide_middle(s, w, m);
            tc.put_elided(std::move(ek), elided_storage);
            draw_str = &elided_storage;
          }
          st = tc.shape(font, sz, *draw_str, *fm);
        }
        if (st && !st->fallback) {
          int tx = x;
          if (align & FL_ALIGN_RIGHT)
            tx = x + w - int(st->width + 0.5);
          else if (!(align & FL_ALIGN_LEFT))
            tx = x + (w - int(st->width + 0.5)) / 2;
          int base = y + (h + fm->height) / 2 - fm->descent;
          double dy = double(base) - fm->rise + st->baseline - 0.5;
          fl_font(font, sz); // callers may measure with it afterwards
          fl_color(color.fl());
          cairo_save(cr);
          cairo_translate(cr, double(tx) - 0.5, dy);
          for (const GlyphRun &r : st->runs) {
            cairo_set_scaled_font(cr, r.sf);
            cairo_show_glyphs(cr, r.glyphs.data(), int(r.glyphs.size()));
          }
          cairo_restore(cr);
          return;
        }
      }
    }
  }
#endif
  fl_font(font, sz);
  const std::string *tp = &s;
  std::string elided;
  double tw = -1.0;
  if (elide != Elide::None) {
    double sw = fl_width(s.c_str(), int(s.size()));
    if (sw <= double(w)) {
      tw = sw;
    } else {
      Measure m = [](const char *p, int n) { return fl_width(p, n); };
      elided = elide == Elide::End ? elide_end(s, w, m) : elide_middle(s, w, m);
      tp = &elided;
    }
  }
  int tx = x;
  if (!(align & FL_ALIGN_LEFT)) {
    if (tw < 0.0)
      tw = fl_width(tp->c_str(), int(tp->size()));
    if (align & FL_ALIGN_RIGHT)
      tx = x + w - int(tw + 0.5);
    else
      tx = x + (w - int(tw + 0.5)) / 2;
  }
  int base = y + (h + fl_height()) / 2 - fl_descent();
  fl_color(color.fl());
  fl_draw(tp->c_str(), int(tp->size()), tx, base);
}

int width_spaced(const std::string &s, double spacing, Fl_Font font, int sz) {
  fl_font(font, sz);
  std::vector<int> o = utf8_offsets(s);
  double w = 0;
  for (size_t i = 0; i + 1 < o.size(); ++i)
    w += fl_width(s.c_str() + o[i], o[i + 1] - o[i]) + (i + 2 < o.size() ? spacing : 0);
  return int(w + 0.5);
}

int draw_spaced(const std::string &s, int x, int baseline, double spacing, Rgb color, Fl_Font font, int sz) {
  fl_font(font, sz);
  fl_color(color.fl());
  std::vector<int> o = utf8_offsets(s);
  double cx = x;
  for (size_t i = 0; i + 1 < o.size(); ++i) {
    int n = o[i + 1] - o[i];
    fl_draw(s.c_str() + o[i], n, float(cx), float(baseline));
    cx += fl_width(s.c_str() + o[i], n) + spacing;
  }
  return int(cx - spacing - x + 0.5);
}

} // namespace text
} // namespace fo
